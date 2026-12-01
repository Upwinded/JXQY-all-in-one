#include "../Engine/Engine.h"
#include "../Engine/AspectFitLayout.h"
#include "../Engine/AudioDecodeSafety.h"
#include "../Component/Button.h"
#include "../Component/Label.h"
#include "../Component/Panel.h"
#include "../Component/VideoPlayer.h"
#include "../File/File.h"
#include "../Game/Data/ColorStyle.h"
#include "../Game/Data/GameElement.h"
#include "../Game/Data/MediaPathResolver.h"
#include "../Game/Data/Effect.h"
#include "../Game/Data/EffectManager.h"
#include "../Game/Data/NPCManager.h"
#include "../Game/Data/Player.h"
#include "../Game/GameManager/GameManager.h"
#include "../Resource/ResourceManager.h"
#include "../Game/Script/ScriptAPI.h"
#include "../Image/IMP.h"
#include "../Image/PngImageEncoder.h"
#include "../Image/SafeImageDecoder.h"
#include "TestTemporaryDirectory.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <memory>
#include <thread>
#include <vector>

namespace
{
class TestVideoPlayer : public VideoPlayer
{
public:
	using VideoPlayer::onExit;
	using VideoPlayer::onRun;
};

class TestButton : public Button
{
public:
	using Button::playSound;
};

bool check(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

void writeAudioUint16(std::vector<uint8_t>& data, size_t offset, uint16_t value)
{
	data[offset] = static_cast<uint8_t>(value & 0xFF);
	data[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

void writeAudioUint32(std::vector<uint8_t>& data, size_t offset, uint32_t value)
{
	for (size_t byteIndex = 0; byteIndex < 4; byteIndex++)
	{
		data[offset + byteIndex] = static_cast<uint8_t>(value >> (byteIndex * 8));
	}
}

std::vector<uint8_t> makeTestPcmWave(std::size_t monoSampleCount)
{
	const uint32_t sampleBytes =
		static_cast<uint32_t>(monoSampleCount * sizeof(std::int16_t));
	std::vector<uint8_t> wave(44 + sampleBytes, 0);
	std::memcpy(wave.data(), "RIFF", 4);
	writeAudioUint32(wave, 4, 36 + sampleBytes);
	std::memcpy(wave.data() + 8, "WAVEfmt ", 8);
	writeAudioUint32(wave, 16, 16);
	writeAudioUint16(wave, 20, 1);
	writeAudioUint16(wave, 22, 1);
	writeAudioUint32(wave, 24, 8000);
	writeAudioUint32(wave, 28, 16000);
	writeAudioUint16(wave, 32, 2);
	writeAudioUint16(wave, 34, 16);
	std::memcpy(wave.data() + 36, "data", 4);
	writeAudioUint32(wave, 40, sampleBytes);
	return wave;
}

bool runAudioDecodeSafetyTests()
{
	bool ok = true;
	uint8_t bytes[16] = {};
	AudioDecodeSafety::MemoryReader reader{ bytes, 16, 8 };
	ok = check(AudioDecodeSafety::seekPacket(&reader, INT64_MAX, SEEK_CUR) == -1 &&
		reader.position == 8,
		"audio memory seek rejects positive signed overflow") && ok;
	ok = check(AudioDecodeSafety::seekPacket(&reader, INT64_MIN, SEEK_CUR) == -1 &&
		reader.position == 8,
		"audio memory seek rejects negative signed overflow") && ok;
	ok = check(AudioDecodeSafety::seekPacket(&reader, INT64_MAX, SEEK_END) == -1 &&
		reader.position == 8,
		"audio memory end-relative seek rejects signed overflow") && ok;
	ok = check(AudioDecodeSafety::seekPacket(&reader, 16, SEEK_SET) == 16 &&
		AudioDecodeSafety::readPacket(&reader, bytes, 1) < 0,
		"audio memory reader reports EOF at the validated boundary") && ok;
	reader.position = 17;
	ok = check(AudioDecodeSafety::readPacket(&reader, bytes, 1) < 0 &&
		AudioDecodeSafety::seekPacket(&reader, 0, SEEK_SET) == -1,
		"audio memory callbacks reject corrupt reader state") && ok;
	ok = check(AudioDecodeSafety::canAppendDecodedBytes(
		AudioDecodeSafety::MaxDecodedAudioBytes - 1, 1) &&
		!AudioDecodeSafety::canAppendDecodedBytes(
			AudioDecodeSafety::MaxDecodedAudioBytes, 1) &&
		!AudioDecodeSafety::canAppendDecodedBytes(
			AudioDecodeSafety::MaxDecodedAudioBytes + 1, 0),
		"decoded audio budget uses checked cumulative addition") && ok;

	std::vector<uint8_t> wave = makeTestPcmWave(1);
	AudioBuffer decodedWave;
	ok = check(AudioDecodeSafety::decodeFromMemory(wave.data(),
		static_cast<int>(wave.size()), false, true, decodedWave) &&
		decodedWave.spec.freq == 8000 && decodedWave.spec.channels == 2 &&
		decodedWave.data.size() == 4,
		"bounded audio decoder converts a minimal PCM wave to stereo S16") && ok;

	namespace fs = std::filesystem;
	fs::path repositoryRoot = fs::path(__FILE__).parent_path().parent_path().parent_path();
	const std::vector<fs::path> compressedAudioPaths = {
		repositoryRoot / "assets" / "xjxqy" / "music" / fs::u8path(u8"满江红.ogg"),
		repositoryRoot / "assets" / "jxqy2" / "music" / "ks69.mp3",
	};
	for (const auto& compressedAudioPath : compressedAudioPaths)
	{
		if (!fs::exists(compressedAudioPath))
		{
			continue;
		}
		std::ifstream input(compressedAudioPath, std::ios::binary);
		std::vector<uint8_t> compressedAudio(
			(std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		AudioBuffer decodedCompressedAudio;
		ok = check(!compressedAudio.empty() &&
			AudioDecodeSafety::decodeFromMemory(compressedAudio.data(),
				static_cast<int>(compressedAudio.size()), true, false,
				decodedCompressedAudio) &&
			!decodedCompressedAudio.data.empty() &&
			decodedCompressedAudio.data.size() <= AudioDecodeSafety::MaxDecodedAudioBytes,
			"custom AVIO decoder loads representative OGG and MP3 resources within budget") && ok;
	}
	return ok;
}

void writeInt32(std::vector<uint8_t>& data, size_t offset, int32_t value)
{
	data[offset + 0] = static_cast<uint8_t>(value & 0xFF);
	data[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
	data[offset + 2] = static_cast<uint8_t>((value >> 16) & 0xFF);
	data[offset + 3] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

std::vector<uint8_t> makePngDimensionHeader(uint32_t width, uint32_t height)
{
	std::vector<uint8_t> data(24, 0);
	const uint8_t signature[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
	std::memcpy(data.data(), signature, sizeof(signature));
	data[11] = 13;
	std::memcpy(data.data() + 12, "IHDR", 4);
	for (size_t index = 0; index < 4; index++)
	{
		data[16 + index] = static_cast<uint8_t>(width >> ((3 - index) * 8));
		data[20 + index] = static_cast<uint8_t>(height >> ((3 - index) * 8));
	}
	return data;
}

std::unique_ptr<char[]> copyBytes(const std::vector<uint8_t>& bytes)
{
	auto data = std::make_unique<char[]>(bytes.size());
	std::memcpy(data.get(), bytes.data(), bytes.size());
	return data;
}

std::vector<uint8_t> makeEmbeddedImageContainer(const std::vector<uint8_t>& frameBytes)
{
	std::vector<uint8_t> image(48 + 16 + frameBytes.size(), 0);
	std::memcpy(image.data(), "IMG File Ver1.0", 16);
	writeInt32(image, 16, 1);
	writeInt32(image, 20, 1);
	writeInt32(image, 48, static_cast<int32_t>(frameBytes.size()));
	std::memcpy(image.data() + 64, frameBytes.data(), frameBytes.size());
	return image;
}

std::unique_ptr<char[]> makeOnePixelMpc(int& size)
{
	constexpr size_t HeaderSize = 128;
	constexpr size_t PaletteSize = 4;
	constexpr size_t OffsetTableSize = 4;
	constexpr size_t PictureHeaderSize = 20;
	const std::vector<uint8_t> payload = { 1, 0 };
	size = static_cast<int>(HeaderSize + PaletteSize + OffsetTableSize +
		PictureHeaderSize + payload.size());
	auto data = std::make_unique<char[]>(size);
	std::memset(data.get(), 0, size);
	auto bytes = reinterpret_cast<uint8_t*>(data.get());
	std::memcpy(bytes, "MPC File Ver2.0", 16);
	std::vector<uint8_t> header(bytes, bytes + size);
	writeInt32(header, 68, 1);
	writeInt32(header, 72, 1);
	writeInt32(header, 76, 1);
	writeInt32(header, 80, 8);
	writeInt32(header, 84, 1);
	writeInt32(header, 88, 66);
	const size_t frameOffset = HeaderSize + PaletteSize + OffsetTableSize;
	writeInt32(header, HeaderSize + PaletteSize, 0);
	writeInt32(header, frameOffset, static_cast<int32_t>(PictureHeaderSize + payload.size()));
	writeInt32(header, frameOffset + 4, 1);
	writeInt32(header, frameOffset + 8, 1);
	std::copy(payload.begin(), payload.end(), header.begin() + frameOffset + PictureHeaderSize);
	std::memcpy(data.get(), header.data(), header.size());
	return data;
}

bool runAnimationLayoutTests()
{
	bool ok = true;
	auto singleFrame = std::make_shared<IMPImage>();
	singleFrame->directions = 8;
	singleFrame->interval = 66;
	singleFrame->frame.resize(1);
	singleFrame->frame[0].xOffset = 17;
	ok = check(IMP::getIMPImageActionTime(singleFrame) == 66,
		"one-frame/eight-direction asset keeps one real frame interval") && ok;
	int xOffset = 0;
	IMP::loadImageForDirection(singleFrame, 7, 0, &xOffset);
	ok = check(xOffset == 17,
		"one-frame/eight-direction asset normalizes to one effective direction") && ok;

	auto zeroInterval = std::make_shared<IMPImage>();
	zeroInterval->directions = 1;
	zeroInterval->interval = 0;
	zeroInterval->frame.resize(15);
	for (int index = 0; index < 15; index++)
	{
		zeroInterval->frame[index].xOffset = index;
	}
	ok = check(IMP::getIMPImageActionTime(zeroInterval) == 240,
		"legacy zero-interval animation uses the reference 60 Hz cadence") && ok;
	IMP::loadImageForDirection(zeroInterval, 0, 15, &xOffset);
	ok = check(xOffset == 0, "zero-interval animation stays on its first frame before one legacy tick") && ok;
	IMP::loadImageForDirection(zeroInterval, 0, 16, &xOffset);
	ok = check(xOffset == 1, "zero-interval animation advances after one legacy tick") && ok;
	IMP::loadImageForDirection(zeroInterval, 0, 240, &xOffset, nullptr, true);
	ok = check(xOffset == 14, "once animation clamps to the last frame") && ok;
	IMP::loadImageForDirection(zeroInterval, 0, 0, &xOffset, nullptr, false, true);
	ok = check(xOffset == 14, "reverse animation starts at the last frame") && ok;

	auto oneFrameDirections = std::make_shared<IMPImage>();
	oneFrameDirections->directions = 8;
	oneFrameDirections->interval = 0;
	oneFrameDirections->frame.resize(8);
	for (int index = 0; index < 8; index++)
	{
		oneFrameDirections->frame[index].xOffset = index;
	}
	ok = check(IMP::getIMPImageActionTime(oneFrameDirections) == 16,
		"one-frame-per-direction zero interval has a nonzero action duration") && ok;
	IMP::loadImageForDirection(oneFrameDirections, 5, 200, &xOffset);
	ok = check(xOffset == 5, "direction selection remains stable with one frame per direction") && ok;

	auto overflowingDuration = std::make_shared<IMPImage>();
	overflowingDuration->directions = 1;
	overflowingDuration->interval = INT_MAX;
	overflowingDuration->frame.resize(3);
	ok = check(IMP::getIMPImageActionTime(overflowingDuration) == UINT_MAX,
		"animation duration multiplication saturates instead of wrapping") && ok;

	namespace fs = std::filesystem;
	fs::path repositoryRoot = fs::path(__FILE__).parent_path().parent_path().parent_path();
	fs::path realZeroIntervalPath = repositoryRoot / "assets" / "xjxqy" / "asf" /
		"character" / fs::u8path(u8"npc067_wlk.asf");
	if (fs::exists(realZeroIntervalPath))
	{
		std::ifstream input(realZeroIntervalPath, std::ios::binary);
		std::vector<char> bytes((std::istreambuf_iterator<char>(input)),
			std::istreambuf_iterator<char>());
		auto data = std::make_unique<char[]>(bytes.size());
		if (!bytes.empty())
		{
			std::memcpy(data.get(), bytes.data(), bytes.size());
		}
		auto realZeroInterval = IMP::createIMPImageFromMem(data,
			static_cast<int>(bytes.size()), false);
		ok = check(realZeroInterval != nullptr &&
			realZeroInterval->frame.size() == 232 &&
			realZeroInterval->directions == 8 &&
			realZeroInterval->interval == 0 &&
			IMP::getIMPImageActionTime(realZeroInterval) == 29 * 16,
			"production zero-interval character preserves its 8 direction groups and 60 Hz duration") && ok;
		if (realZeroInterval != nullptr)
		{
			bool hasDistinctOffsets = false;
			for (size_t index = 1; index < realZeroInterval->frame.size(); index++)
			{
				if (realZeroInterval->frame[index].xOffset != realZeroInterval->frame[0].xOffset ||
					realZeroInterval->frame[index].yOffset != realZeroInterval->frame[0].yOffset)
				{
					hasDistinctOffsets = true;
					break;
				}
			}
			ok = check(hasDistinctOffsets,
				"production zero-interval character retains per-frame anchor offsets") && ok;
		}
	}
	return ok;
}

bool runPanelLayoutTests()
{
	bool ok = true;

	const std::string scaledPanelText =
		"[Init]\nLeft=0\nTop=0\nWidth=285\nHeight=27\nScale=2\n";
	auto scaledPanelData = std::make_unique<char[]>(scaledPanelText.size() + 1);
	std::memcpy(scaledPanelData.get(), scaledPanelText.c_str(),
		scaledPanelText.size() + 1);
	INIReader scaledPanelIni(scaledPanelData);
	auto scaledPanel = std::make_shared<Panel>();
	scaledPanel->initFromIni(scaledPanelIni);
	auto scaledChild = std::make_shared<Panel>();
	scaledChild->rect = { 52, 0, 19, 19 };
	scaledPanel->addChild(scaledChild);
	scaledPanel->setChildRectReferToParent();
	ok = check(scaledPanel->rect.w == 570 && scaledPanel->rect.h == 54 &&
		scaledPanel->baseWidth == 285 && scaledPanel->baseHeight == 27 &&
		scaledChild->rect.x == 104 && scaledChild->rect.y == 0 &&
		scaledChild->rect.w == 38 && scaledChild->rect.h == 38,
		"panel Scale enlarges the panel and its child layout from the source geometry") && ok;

	const std::string overflowPanelText =
		"[Init]\nWidth=640\nHeight=480\nScale=100000000\n";
	auto overflowPanelData = std::make_unique<char[]>(overflowPanelText.size() + 1);
	std::memcpy(overflowPanelData.get(), overflowPanelText.c_str(),
		overflowPanelText.size() + 1);
	INIReader overflowPanelIni(overflowPanelData);
	auto overflowPanel = std::make_shared<Panel>();
	overflowPanel->initFromIni(overflowPanelIni);
	ok = check(overflowPanel->scale == 1.0f &&
		overflowPanel->rect.w == 640 && overflowPanel->rect.h == 480,
		"panel ignores a Scale value that would overflow its geometry") && ok;

	const std::string aspectPanelText =
		"[Init]\nWidth=640\nHeight=480\nKeepAspect=true\n"
		"FadeMirroredBars=true\n";
	auto aspectPanelData = std::make_unique<char[]>(aspectPanelText.size() + 1);
	std::memcpy(aspectPanelData.get(), aspectPanelText.c_str(),
		aspectPanelText.size() + 1);
	INIReader aspectPanelIni(aspectPanelData);
	auto aspectPanel = std::make_shared<Panel>();
	aspectPanel->initFromIni(aspectPanelIni);
	aspectPanel->rect = { 0, 0, 1280, 720 };
	auto aspectChild = std::make_shared<Panel>();
	aspectChild->rect = { 327, 112, 81, 66 };
	aspectPanel->addChild(aspectChild);
	aspectPanel->setChildRectReferToParent();
	ok = check(aspectPanel->keepAspect &&
		aspectPanel->fadeMirroredBars &&
		aspectChild->rect.x == 650 && aspectChild->rect.y == 168 &&
		aspectChild->rect.w == 121 && aspectChild->rect.h == 99,
		"aspect-fit panel applies one centered 640x480 transform to its children") && ok;

	auto tallAspectPanelData = std::make_unique<char[]>(aspectPanelText.size() + 1);
	std::memcpy(tallAspectPanelData.get(), aspectPanelText.c_str(),
		aspectPanelText.size() + 1);
	INIReader tallAspectPanelIni(tallAspectPanelData);
	auto tallAspectPanel = std::make_shared<Panel>();
	tallAspectPanel->initFromIni(tallAspectPanelIni);
	tallAspectPanel->rect = { 0, 0, 720, 1280 };
	auto tallAspectChild = std::make_shared<Panel>();
	tallAspectChild->rect = { 0, 0, 640, 480 };
	tallAspectPanel->addChild(tallAspectChild);
	tallAspectPanel->setChildRectReferToParent();
	ok = check(tallAspectChild->rect.x == 0 &&
		tallAspectChild->rect.y == 370 &&
		tallAspectChild->rect.w == 720 &&
		tallAspectChild->rect.h == 540,
		"aspect-fit panel centers its complete composition vertically") && ok;

	return ok;
}

bool runLazyRawImageTest()
{
	int size = 0;
	auto data = makeOnePixelMpc(size);
	auto image = IMP::createIMPImageFromMem(data, size, false);
	bool ok = true;
	ok = check(image != nullptr && image->frame.size() == 1,
		"raw MPC fixture creates an IMP image") && ok;
	if (image == nullptr || image->frame.empty())
	{
		return false;
	}
	ok = check(image->frame[0].image == nullptr,
		"lazy raw MPC load does not create an SDL texture on the loading thread") && ok;
	ok = check(image->frame[0].pixelWidth == 1 && image->frame[0].pixelHeight == 1 &&
		image->frame[0].pixelData.size() == 4,
		"lazy raw MPC load retains decoded pixels for first render") && ok;
	auto frameCopy = IMP::createIMPImageFromFrame(image, 0);
	ok = check(frameCopy != nullptr && frameCopy->frame[0].pixelData.size() == 4,
		"frame extraction preserves lazy decoded pixels") && ok;

	auto oversizedPngBytes = makePngDimensionHeader(100000, 100000);
	auto oversizedPng = copyBytes(oversizedPngBytes);
	ok = check(IMP::createIMPImageFromMem(oversizedPng,
		static_cast<int>(oversizedPngBytes.size()), false) == nullptr,
		"lazy common image rejects oversized PNG dimensions before decode") && ok;
	std::vector<uint8_t> oversizedGifBytes(26, 0);
	std::memcpy(oversizedGifBytes.data(), "GIF89a", 6);
	oversizedGifBytes[6] = 1;
	oversizedGifBytes[8] = 1;
	oversizedGifBytes[13] = 0x2C;
	oversizedGifBytes[18] = 0x20;
	oversizedGifBytes[19] = 0x4E;
	oversizedGifBytes[20] = 0x20;
	oversizedGifBytes[21] = 0x4E;
	oversizedGifBytes[23] = 2;
	oversizedGifBytes[25] = 0x3B;
	auto oversizedGif = copyBytes(oversizedGifBytes);
	ok = check(IMP::createIMPImageFromMem(oversizedGif,
		static_cast<int>(oversizedGifBytes.size()), false) == nullptr,
		"lazy GIF uses image-descriptor dimensions rather than logical screen only") && ok;
	std::vector<uint8_t> oversizedQoiBytes(14, 0);
	std::memcpy(oversizedQoiBytes.data(), "qoif", 4);
	for (size_t index = 0; index < 4; index++)
	{
		oversizedQoiBytes[4 + index] = static_cast<uint8_t>(100000U >> ((3 - index) * 8));
		oversizedQoiBytes[8 + index] = static_cast<uint8_t>(100000U >> ((3 - index) * 8));
	}
	oversizedQoiBytes[12] = 4;
	auto oversizedQoi = copyBytes(oversizedQoiBytes);
	ok = check(Engine::getInstance()->loadImageFromMem(oversizedQoi,
		static_cast<int>(oversizedQoiBytes.size())) == nullptr,
		"direct texture load rejects oversized QOI before renderer allocation") && ok;
	std::vector<uint8_t> jpegSvgPolyglot(261, ' ');
	const uint8_t jpegPrefix[] =
		{ 0xFF, 0xD8, 0xFF, 0xC0, 0x01, 0x01, 0x08, 0x01, 0x01, 0x01, 0x01 };
	std::memcpy(jpegSvgPolyglot.data(), jpegPrefix, sizeof(jpegPrefix));
	const char svgPayload[] = "<svg width='300' height='200'></svg>";
	std::memcpy(jpegSvgPolyglot.data() + sizeof(jpegPrefix), svgPayload,
		sizeof(svgPayload) - 1);
	auto polyglotData = copyBytes(jpegSvgPolyglot);
	ok = check(Engine::getInstance()->loadImageFromMem(polyglotData,
		static_cast<int>(jpegSvgPolyglot.size())) == nullptr,
		"direct image load binds JPEG preflight to JPEG decoder instead of SVG auto-detect") && ok;
	auto lazyPolyglotData = copyBytes(jpegSvgPolyglot);
	auto lazyPolyglot = IMP::createIMPImageFromMem(lazyPolyglotData,
		static_cast<int>(jpegSvgPolyglot.size()), false);
	ok = check(lazyPolyglot != nullptr &&
		lazyPolyglot->frame.size() == 1 &&
		lazyPolyglot->frame[0].dataLen ==
			static_cast<int>(jpegSvgPolyglot.size()),
		"lazy common image accepts bounded encoded bytes without decoding them") && ok;
	ok = check(lazyPolyglot != nullptr &&
		IMP::loadImage(lazyPolyglot, 0) == nullptr &&
		lazyPolyglot->frame[0].data == nullptr &&
		lazyPolyglot->frame[0].dataLen == 0,
		"invalid lazy common image becomes an empty resource on first use without repeated decode") && ok;
	std::vector<uint8_t> validTgaBytes(21, 0);
	validTgaBytes[2] = 2;
	validTgaBytes[12] = 1;
	validTgaBytes[14] = 1;
	validTgaBytes[16] = 24;
	auto validTga = copyBytes(validTgaBytes);
	auto lazyTgaImage = IMP::createIMPImageFromMem(validTga,
		static_cast<int>(validTgaBytes.size()), false);
	ok = check(lazyTgaImage != nullptr && lazyTgaImage->frame.size() == 1 &&
		lazyTgaImage->frame[0].dataLen == static_cast<int>(validTgaBytes.size()),
		"advertised TGA resources remain supported through the TGA-specific decoder") && ok;

	auto maximumFramePng = makePngDimensionHeader(8192, 8192);
	std::vector<uint8_t> aggregateImg(48 + 2 * (16 + maximumFramePng.size()), 0);
	std::memcpy(aggregateImg.data(), "IMG File Ver1.0", 16);
	writeInt32(aggregateImg, 16, 2);
	writeInt32(aggregateImg, 20, 1);
	size_t frameOffset = 48;
	for (int frameIndex = 0; frameIndex < 2; frameIndex++)
	{
		writeInt32(aggregateImg, frameOffset,
			static_cast<int32_t>(maximumFramePng.size()));
		std::memcpy(aggregateImg.data() + frameOffset + 16,
			maximumFramePng.data(), maximumFramePng.size());
		frameOffset += 16 + maximumFramePng.size();
	}
	auto aggregateImgData = copyBytes(aggregateImg);
	ok = check(IMP::createIMPImageFromMem(aggregateImgData,
		static_cast<int>(aggregateImg.size()), false) == nullptr,
		"IMG embedded-frame dimensions use a checked aggregate pixel budget") && ok;

	const uint8_t snapshotPixels[] =
	{
		0x00, 0x00, 0xFF, 0xFF,
		0x00, 0xFF, 0x00, 0x80,
		0xFF, 0x00, 0x00, 0x00,
	};
	std::unique_ptr<char[]> encodedSnapshot;
	int encodedSnapshotSize = PngImageEncoder::encodeBgra8888(snapshotPixels,
		3, 1, static_cast<int>(sizeof(snapshotPixels)), encodedSnapshot);
	const uint8_t pngSignature[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
	ok = check(encodedSnapshotSize > static_cast<int>(sizeof(pngSignature)) &&
		encodedSnapshot != nullptr &&
		std::memcmp(encodedSnapshot.get(), pngSignature, sizeof(pngSignature)) == 0,
		"save snapshot encoder writes a standard PNG stream") && ok;
	SDL_Surface* decodedSnapshot = SafeImageDecoder::loadSurface(
		encodedSnapshot.get(), encodedSnapshotSize);
	ok = check(decodedSnapshot != nullptr &&
		decodedSnapshot->w == 3 && decodedSnapshot->h == 1,
		"standard PNG save snapshot round-trips through the bounded runtime decoder") && ok;
	Uint8 red0 = 0;
	Uint8 green0 = 0;
	Uint8 blue0 = 0;
	Uint8 alpha0 = 0;
	Uint8 red1 = 0;
	Uint8 green1 = 0;
	Uint8 blue1 = 0;
	Uint8 alpha1 = 0;
	ok = check(decodedSnapshot != nullptr &&
		SDL_ReadSurfacePixel(decodedSnapshot, 0, 0,
			&red0, &green0, &blue0, &alpha0) &&
		SDL_ReadSurfacePixel(decodedSnapshot, 1, 0,
			&red1, &green1, &blue1, &alpha1) &&
		red0 == 0xFF && green0 == 0 && blue0 == 0 && alpha0 == 0xFF &&
		red1 == 0 && green1 == 0xFF && blue1 == 0 && alpha1 == 0x80,
		"standard PNG save snapshot preserves BGRA colors and partial transparency") && ok;
	ok = check(decodedSnapshot != nullptr &&
		SDL_ReadSurfacePixel(decodedSnapshot, 2, 0,
			&red1, &green1, &blue1, &alpha1) && alpha1 == 0,
		"standard PNG save snapshot preserves fully transparent pixels") && ok;
	if (decodedSnapshot != nullptr)
	{
		SDL_DestroySurface(decodedSnapshot);
	}
	const uint8_t transparentGif[] =
	{
		0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x03, 0x00, 0x01, 0x00,
		0x81, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00,
		0xFF, 0x00, 0x00, 0x00, 0x00, 0x21, 0xF9, 0x04, 0x01, 0x00,
		0x00, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00,
		0x01, 0x00, 0x00, 0x08, 0x06, 0x00, 0x01, 0x04, 0x10, 0x10,
		0x10, 0x00, 0x3B,
	};
	SDL_Surface* decodedGif = SafeImageDecoder::loadSurface(
		transparentGif, static_cast<int>(sizeof(transparentGif)));
	SDL_Surface* rgbaGif = decodedGif != nullptr
		? SDL_ConvertSurface(decodedGif, SDL_PIXELFORMAT_RGBA32) : nullptr;
	ok = check(rgbaGif != nullptr && rgbaGif->w == 3 && rgbaGif->h == 1 &&
		SDL_ReadSurfacePixel(rgbaGif, 0, 0,
			&red0, &green0, &blue0, &alpha0) && alpha0 == 0 &&
		SDL_ReadSurfacePixel(rgbaGif, 1, 0,
			&red1, &green1, &blue1, &alpha1) &&
		red1 == 0xFF && green1 == 0 && blue1 == 0 && alpha1 == 0xFF &&
		SDL_ReadSurfacePixel(rgbaGif, 2, 0,
			&red1, &green1, &blue1, &alpha1) &&
		red1 == 0 && green1 == 0xFF && blue1 == 0 && alpha1 == 0xFF,
		"indexed GIF preserves its transparent color key and palette through RGBA conversion") && ok;
	SDL_DestroySurface(rgbaGif);
	SDL_DestroySurface(decodedGif);

	namespace fs = std::filesystem;
	fs::path root = makeUniqueTestDirectory("jxqy-image-candidate-runtime-tests");
	fs::path activeRoot = root / "active";
	fs::path parentRoot = root / "parent";
	std::error_code errorCode;
	fs::remove_all(root, errorCode);
	auto writeBinary = [&](const fs::path& path, const char* bytes, int length)
	{
		fs::create_directories(path.parent_path(), errorCode);
		std::ofstream output(path, std::ios::binary);
		output.write(bytes, length);
	};
	writeBinary(activeRoot / "mpc" / "character" / "fallback.mpc", "corrupt", 7);
	writeBinary(activeRoot / "asf" / "character" / "fallback.asf", data.get(), size);
	writeBinary(activeRoot / "mpc" / "character" / "parent-fallback.mpc", "corrupt", 7);
	writeBinary(parentRoot / "mpc" / "character" / "parent-fallback.mpc", data.get(), size);
	auto truncatedEmbeddedPng = makeEmbeddedImageContainer(makePngDimensionHeader(1, 1));
	writeBinary(activeRoot / "mpc" / "character" / "embedded-fallback.mpc",
		reinterpret_cast<const char*>(truncatedEmbeddedPng.data()),
		static_cast<int>(truncatedEmbeddedPng.size()));
	writeBinary(activeRoot / "asf" / "character" / "embedded-fallback.asf", data.get(), size);
	File::setActiveResourceRoot(activeRoot.string());
	File::setResourceFallbackRoots({ parentRoot.string() });
	auto sameRootFallback = IMP::createIMPImage("mpc/character/fallback.mpc", false);
	ok = check(sameRootFallback != nullptr &&
		!sameRootFallback->frame.empty() && sameRootFallback->frame[0].pixelData.size() == 4,
		"corrupt exact image falls through to a valid same-root format alternate") && ok;
	auto parentFallback = IMP::createIMPImage("mpc/character/parent-fallback.mpc", false);
	ok = check(parentFallback != nullptr &&
		!parentFallback->frame.empty() && parentFallback->frame[0].pixelData.size() == 4,
		"corrupt active image exhausts local candidates before dependency fallback") && ok;
	auto embeddedFallback = IMP::createIMPImage(
		"mpc/character/embedded-fallback.mpc", false);
	ok = check(embeddedFallback != nullptr &&
		!embeddedFallback->frame.empty() &&
		embeddedFallback->frame[0].data != nullptr &&
		embeddedFallback->frame[0].dataLen ==
			static_cast<int>(makePngDimensionHeader(1, 1).size()) &&
		embeddedFallback->frame[0].pixelData.empty(),
		"bounded lazy IMG retains its selected embedded frame without eager decode or resource substitution") && ok;
	ok = check(embeddedFallback != nullptr &&
		IMP::loadImage(embeddedFallback, 0) == nullptr &&
		embeddedFallback->frame[0].data == nullptr &&
		embeddedFallback->frame[0].dataLen == 0,
		"invalid lazy IMG frame becomes empty on first use without repeated decode") && ok;
	auto directEmbeddedData = copyBytes(truncatedEmbeddedPng);
	ok = check(IMP::createIMPImageFromMem(
		directEmbeddedData,
		static_cast<int>(truncatedEmbeddedPng.size()),
		true) == nullptr,
		"direct IMG loading still rejects an invalid embedded frame while materializing it") && ok;
	fs::remove_all(root, errorCode);
	return ok;
}

bool runVideoLifecycleTests()
{
	bool ok = true;
	ScriptAPI nullManagerApi(nullptr);
	nullManagerApi.stopMovie();

	VideoStruct stoppedVideo;
	stoppedVideo.time.paused = false;
	Engine* engine = Engine::getInstance();
	engine->stopVideo(&stoppedVideo);
	ok = check(engine->getVideoStopped(&stoppedVideo),
		"StopMovie engine state remains stopped instead of resetting to playing") && ok;
	VideoStruct dynamicAudioVideo;
	dynamicAudioVideo.audioBuffer.resize(192001);
	ok = check(dynamicAudioVideo.audioBuffer.size() == 192001,
		"video audio output uses a dynamic buffer beyond the removed fixed boundary") && ok;
	ok = check(VideoStruct::MaxAudioBufferBytes > 192000 &&
		VideoStruct::MaxAudioFrameSamples > 0,
		"video audio conversion limits are explicit and bounded") && ok;

	VideoStruct focusPausedVideo;
	focusPausedVideo.time.beginTime = static_cast<float>(SDL_GetTicks()) - 100.0f;
	focusPausedVideo.time.paused = false;
	engine->pauseVideo(&focusPausedVideo);
	const float frozenVideoTime = engine->getVideoTime(&focusPausedVideo);
	SDL_Delay(20);
	ok = check(engine->getVideoTime(&focusPausedVideo) == frozenVideoTime,
		"focus-style video pause freezes the media timeline") && ok;
	engine->resumeVideo(&focusPausedVideo);
	SDL_Delay(20);
	ok = check(engine->getVideoTime(&focusPausedVideo) > frozenVideoTime,
		"focus-style video resume advances from the frozen timeline") && ok;

	const bool cursorWasVisibleBeforeTest = engine->getCursorVisible();
	engine->hideCursor();
	VideoStruct hiddenCursorVideo;
	{
		TestVideoPlayer videoPlayer;
		videoPlayer.v = &hiddenCursorVideo;
		videoPlayer.onRun();
		ok = check(engine->getCursorVisible(),
			"video playback shows a cursor that was previously hidden") && ok;
		videoPlayer.onExit();
		ok = check(!engine->getCursorVisible(),
			"video playback restores a previously hidden cursor on exit") && ok;
		videoPlayer.v = nullptr;
	}
	engine->showCursor();
	VideoStruct visibleCursorVideo;
	{
		TestVideoPlayer videoPlayer;
		videoPlayer.v = &visibleCursorVideo;
		videoPlayer.onRun();
		videoPlayer.onExit();
		ok = check(engine->getCursorVisible(),
			"video playback preserves a previously visible cursor on exit") && ok;
		videoPlayer.v = nullptr;
	}
	if (!cursorWasVisibleBeforeTest)
	{
		engine->hideCursor();
	}

	VideoStruct skippedVideo;
	{
		TestVideoPlayer videoPlayer;
		ok = check(videoPlayer.skipLabel != nullptr &&
			videoPlayer.skipLabel->parent == &videoPlayer &&
			videoPlayer.skipLabel->visible &&
			videoPlayer.skipLabel->coverMouse &&
			videoPlayer.skipLabel->rect.x == 30 &&
			videoPlayer.skipLabel->rect.y == 20 &&
			videoPlayer.skipLabel->rect.w == 70 &&
			videoPlayer.skipLabel->rect.h == 35,
			"video playback always exposes the top-left skip control") && ok;
		videoPlayer.v = &skippedVideo;
		videoPlayer.setRunning(true);
		videoPlayer.skipLabel->result = erMouseLDown;
		videoPlayer.onChildCallBack(videoPlayer.skipLabel);
		ok = check(engine->getVideoStopped(&skippedVideo) &&
			(videoPlayer.getResult() & erVideoStopped) != 0,
			"the cross-platform skip control stops video playback") && ok;
		videoPlayer.skipLabel->result = erNone;
		videoPlayer.v = nullptr;
	}

	namespace fs = std::filesystem;
	fs::path root = makeUniqueTestDirectory("jxqy-media-runtime-tests");
	std::error_code errorCode;
	fs::remove_all(root, errorCode);
	fs::create_directories(root / "video", errorCode);
	{
		std::ofstream corruptVideo(root / "video" / "corrupt.avi", std::ios::binary);
		corruptVideo << "not a video";
	}
	File::setActiveResourceRoot(root.string());
	File::setResourceFallbackRoots({});
	for (int attempt = 0; attempt < 3; attempt++)
	{
		mediaAssetResolutionCountForTests = 0;
		_video video = engine->loadVideo("video/corrupt.avi");
		ok = check(video == nullptr, "corrupt existing video fails closed") && ok;
		ok = check(mediaAssetResolutionCountForTests == 1,
			"each video load resolves its format candidates once") && ok;
		if (video != nullptr)
		{
			engine->freeVideo(video);
		}
	}
	fs::remove_all(root, errorCode);
	return ok;
}

bool runTransparentCharacterCropTests()
{
	bool ok = true;
	auto image = std::make_shared<IMPImage>();
	image->frame.resize(1);
	IMPFrame& frame = image->frame[0];
	frame.pixelWidth = 5;
	frame.pixelHeight = 6;
	frame.xOffset = 7;
	frame.yOffset = 11;
	frame.pixelData.assign(5 * 6 * 4, 0);
	auto setOpaque = [&frame](int x, int y, std::uint8_t value)
	{
		const std::size_t offset =
			(static_cast<std::size_t>(y) * frame.pixelWidth + x) * 4;
		frame.pixelData[offset + 0] = value;
		frame.pixelData[offset + 1] = value;
		frame.pixelData[offset + 2] = value;
		frame.pixelData[offset + 3] = 255;
	};
	setOpaque(1, 2, 40);
	setOpaque(3, 4, 90);

	IMP::cropTransparentEdges(image);
	ok = check(frame.pixelWidth == 3 && frame.pixelHeight == 3,
		"legacy character frame crops alpha-zero outer rows and columns") && ok;
	ok = check(frame.xOffset == 6 && frame.yOffset == 9,
		"legacy character crop compensates offsets by the removed left/top pixels") && ok;
	ok = check(frame.pixelData.size() == 3 * 3 * 4
		&& frame.pixelData[3] == 255
		&& frame.pixelData[(2 * 3 + 2) * 4 + 3] == 255,
		"cropped character frame preserves the visible corner pixels") && ok;
	const int anchorY = 300;
	const int originalVisibleTop = anchorY - 11 + 2;
	const int croppedVisibleTop = anchorY - frame.yOffset;
	ok = check(originalVisibleTop == croppedVisibleTop,
		"offset compensation keeps visible character pixels at the same world position") && ok;
	ok = check(anchorY - frame.yOffset - 8 == originalVisibleTop - 8,
		"head life bar is positioned above visible pixels instead of transparent padding") && ok;

	const std::vector<std::uint8_t> onceCroppedPixels = frame.pixelData;
	IMP::cropTransparentEdges(image);
	ok = check(frame.pixelWidth == 3 && frame.pixelHeight == 3
		&& frame.xOffset == 6 && frame.yOffset == 9
		&& frame.pixelData == onceCroppedPixels,
		"transparent character crop is idempotent") && ok;

	auto transparentImage = std::make_shared<IMPImage>();
	transparentImage->frame.resize(1);
	IMPFrame& transparentFrame = transparentImage->frame[0];
	transparentFrame.pixelWidth = 4;
	transparentFrame.pixelHeight = 3;
	transparentFrame.xOffset = -5;
	transparentFrame.yOffset = 12;
	transparentFrame.pixelData.assign(4 * 3 * 4, 0);
	IMP::cropTransparentEdges(transparentImage);
	ok = check(transparentFrame.pixelWidth == 1
		&& transparentFrame.pixelHeight == 1
		&& transparentFrame.pixelData.size() == 4
		&& transparentFrame.xOffset == -5
		&& transparentFrame.yOffset == 12,
		"fully transparent frame collapses safely without changing its anchor") && ok;
	return ok;
}
}

bool runMediaRuntimeTests()
{
	bool ok = true;
	const Rect wideFourByThreeVideo =
		EngineBase::calculateAspectFitVideoRect(640, 480, 1100, 500);
	ok = check(wideFourByThreeVideo.x == 216 && wideFourByThreeVideo.y == 0 &&
		wideFourByThreeVideo.w == 667 && wideFourByThreeVideo.h == 500,
		"full-screen 4:3 video is centered without horizontal stretching") && ok;
	const Rect wideTwoByOneVideo =
		EngineBase::calculateAspectFitVideoRect(1440, 720, 1100, 500);
	ok = check(wideTwoByOneVideo.x == 50 && wideTwoByOneVideo.y == 0 &&
		wideTwoByOneVideo.w == 1000 && wideTwoByOneVideo.h == 500,
		"full-screen 2:1 video is centered without horizontal stretching") && ok;
	const Rect tallFourByThreeVideo =
		EngineBase::calculateAspectFitVideoRect(640, 480, 500, 1100);
	ok = check(tallFourByThreeVideo.x == 0 && tallFourByThreeVideo.y == 362 &&
		tallFourByThreeVideo.w == 500 && tallFourByThreeVideo.h == 375,
		"full-screen video is centered vertically in a tall destination") && ok;
	const Rect invalidVideo =
		EngineBase::calculateAspectFitVideoRect(0, 480, 1100, 500);
	ok = check(invalidVideo.x == 0 && invalidVideo.y == 0 &&
		invalidVideo.w == 0 && invalidVideo.h == 0,
		"invalid video dimensions do not produce drawable geometry") && ok;
	const EngineBase::FullScreenVideoLayout croppedVideo =
		EngineBase::calculateFullScreenVideoLayout(640, 480, 1100, 500);
	ok = check(croppedVideo.source.x == 0 &&
		croppedVideo.source.y == 94 &&
		croppedVideo.source.w == 640 &&
		croppedVideo.source.h == 291 &&
		croppedVideo.destination.x == 0 &&
		croppedVideo.destination.y == 0 &&
		croppedVideo.destination.w == 1100 &&
		croppedVideo.destination.h == 500 &&
		!croppedVideo.needsBlackBackground,
		"full-screen video uses bounded center cropping without bars") && ok;
	const EngineBase::FullScreenVideoLayout fourByThreeOnTwentyOneByNine =
		EngineBase::calculateFullScreenVideoLayout(640, 480, 2520, 1080);
	ok = check(fourByThreeOnTwentyOneByNine.source.x == 0 &&
		fourByThreeOnTwentyOneByNine.source.y == 103 &&
		fourByThreeOnTwentyOneByNine.source.w == 640 &&
		fourByThreeOnTwentyOneByNine.source.h == 274 &&
		fourByThreeOnTwentyOneByNine.destination.x == 0 &&
		fourByThreeOnTwentyOneByNine.destination.y == 0 &&
		fourByThreeOnTwentyOneByNine.destination.w == 2520 &&
		fourByThreeOnTwentyOneByNine.destination.h == 1080 &&
		!fourByThreeOnTwentyOneByNine.needsBlackBackground,
		"4:3 full-screen video fills a 21:9 viewport within the crop limit") && ok;
	const EngineBase::FullScreenVideoLayout blackBarVideo =
		EngineBase::calculateFullScreenVideoLayout(640, 480, 500, 1100);
	ok = check(blackBarVideo.source.x == 0 &&
		blackBarVideo.source.y == 0 &&
		blackBarVideo.source.w == 640 &&
		blackBarVideo.source.h == 480 &&
		blackBarVideo.destination.x == 0 &&
		blackBarVideo.destination.y == 362 &&
		blackBarVideo.destination.w == 500 &&
		blackBarVideo.destination.h == 375 &&
		blackBarVideo.needsBlackBackground,
		"extreme full-screen video aspect ratios use black bars without mirrored fill") && ok;
	const EngineBase::FullScreenVideoLayout exactCropBoundaryVideo =
		EngineBase::calculateFullScreenVideoLayout(1000, 1000, 2000, 1000);
	ok = check(exactCropBoundaryVideo.source.x == 0 &&
		exactCropBoundaryVideo.source.y == 250 &&
		exactCropBoundaryVideo.source.w == 1000 &&
		exactCropBoundaryVideo.source.h == 500 &&
		exactCropBoundaryVideo.destination.x == 0 &&
		exactCropBoundaryVideo.destination.y == 0 &&
		exactCropBoundaryVideo.destination.w == 2000 &&
		exactCropBoundaryVideo.destination.h == 1000 &&
		!exactCropBoundaryVideo.needsBlackBackground,
		"full-screen video allows exactly 25 percent crop per side") && ok;
	const EngineBase::FullScreenVideoLayout overCropBoundaryVideo =
		EngineBase::calculateFullScreenVideoLayout(1000, 1000, 2001, 1000);
	ok = check(overCropBoundaryVideo.source.x == 0 &&
		overCropBoundaryVideo.source.y == 0 &&
		overCropBoundaryVideo.source.w == 1000 &&
		overCropBoundaryVideo.source.h == 1000 &&
		overCropBoundaryVideo.destination.x == 500 &&
		overCropBoundaryVideo.destination.y == 0 &&
		overCropBoundaryVideo.destination.w == 1000 &&
		overCropBoundaryVideo.destination.h == 1000 &&
		overCropBoundaryVideo.needsBlackBackground,
		"full-screen video uses black bars above 25 percent crop per side") && ok;
	const Rect mirrorSource = { 0, 0, 640, 480 };
	const Rect mirrorViewport = { 0, 0, 1100, 500 };
	const auto mirrorSlices =
		AspectFitLayout::calculateMirroredSlices(
			mirrorSource,
			mirrorViewport,
			wideFourByThreeVideo);
	ok = check(mirrorSlices.size() == 64,
		"wide aspect-fit layout creates bounded mirror slices for both sides") && ok;
	if (mirrorSlices.size() == 64)
	{
		const AspectFitMirrorSlice& leftSeam = mirrorSlices.front();
		const AspectFitMirrorSlice& leftOuter = mirrorSlices[31];
		const AspectFitMirrorSlice& rightSeam = mirrorSlices[32];
		ok = check(
			leftSeam.source.x == mirrorSource.x &&
			leftSeam.destination.x + leftSeam.destination.w ==
				wideFourByThreeVideo.x &&
			leftSeam.alpha == 220,
			"left fill preserves the original visible edge treatment") && ok;
		ok = check(
			rightSeam.source.x + rightSeam.source.w ==
				mirrorSource.x + mirrorSource.w &&
			rightSeam.destination.x ==
				wideFourByThreeVideo.x + wideFourByThreeVideo.w &&
			rightSeam.alpha == 220,
			"right fill preserves the original visible edge treatment") && ok;
		ok = check(leftOuter.alpha < leftSeam.alpha,
			"mirrored fill fades smoothly toward the outer edge") && ok;
		const float waveOffsetA =
			AspectFitLayout::calculateMirrorWaveNormalOffset(
				0.1f,
				0.5f,
				wideFourByThreeVideo.h,
				250,
				1U);
		const float waveOffsetB =
			AspectFitLayout::calculateMirrorWaveNormalOffset(
				0.1f,
				0.5f,
				wideFourByThreeVideo.h,
				1250,
				1U);
		const float disturbedOffset =
			AspectFitLayout::calculateMirrorWaveNormalOffset(
				0.55f,
				0.25f,
				wideFourByThreeVideo.h,
				1250,
				2U);
		ok = check(
			std::abs(waveOffsetA) <= 17.0f &&
			std::abs(waveOffsetB) <= 17.0f &&
			waveOffsetA != waveOffsetB &&
			disturbedOffset != waveOffsetB,
			"title mirror geometry uses bounded normal waves with spatial disturbance") && ok;
	}
	AspectFitPointerRipple pointerRipple;
	pointerRipple.normalizedX = 0.5f;
	pointerRipple.normalizedY = 0.5f;
	pointerRipple.startTimeMilliseconds = 1000;
	const AspectFitPointerRippleSample pointerRippleBeforeStart =
		AspectFitLayout::calculatePointerRippleSample(
			0.57f, 0.5f, 1100, 500, 500, 999, pointerRipple);
	const AspectFitPointerRippleSample pointerRippleActive =
		AspectFitLayout::calculatePointerRippleSample(
			0.57f, 0.5f, 1100, 500, 500, 1200, pointerRipple);
	const AspectFitPointerRippleSample pointerRippleNextFrame =
		AspectFitLayout::calculatePointerRippleSample(
			0.57f, 0.5f, 1100, 500, 500, 1240, pointerRipple);
	const AspectFitPointerRippleSample pointerRippleExpired =
		AspectFitLayout::calculatePointerRippleSample(
			0.57f,
			0.5f,
			1100,
			500,
			500,
			1000 + AspectFitLayout::PointerRippleDurationMilliseconds,
			pointerRipple);
	const AspectFitPointerRippleSample combinedPointerRipple =
		AspectFitLayout::calculateCombinedPointerRippleSample(
			0.57f,
			0.5f,
			1100,
			500,
			500,
			1200,
			{ pointerRipple, pointerRipple });
	ok = check(
		pointerRippleBeforeStart.offset.x == 0.0f &&
		pointerRippleBeforeStart.offset.y == 0.0f &&
		pointerRippleBeforeStart.brightness == 1.0f &&
		std::abs(pointerRippleActive.offset.x) > 0.5f &&
		std::abs(pointerRippleActive.offset.x) <= 9.0f &&
		std::abs(pointerRippleActive.offset.y) < 0.001f &&
		pointerRippleActive.brightness >=
			AspectFitLayout::PointerRippleMinimumBrightness &&
		pointerRippleActive.brightness < 1.0f &&
		pointerRippleActive.offset.x * pointerRippleNextFrame.offset.x > 0.0f &&
		std::abs(pointerRippleNextFrame.offset.x -
			pointerRippleActive.offset.x) < 1.5f &&
		pointerRippleExpired.offset.x == 0.0f &&
		pointerRippleExpired.offset.y == 0.0f &&
		pointerRippleExpired.brightness == 1.0f &&
		combinedPointerRipple.brightness >=
			AspectFitLayout::CombinedPointerRippleMinimumBrightness &&
		combinedPointerRipple.brightness <= pointerRippleActive.brightness,
		"title pointer ripple expands without a rapid frame-to-frame reversal"
		" while shared RGB lighting remains bounded and expires cleanly") && ok;
	const Rect portraitViewport = { 0, 0, 500, 1100 };
	const Rect portraitFit = AspectFitLayout::calculateFittedRect(
		mirrorSource.w,
		mirrorSource.h,
		portraitViewport.w,
		portraitViewport.h);
	const auto verticalMirrorSlices =
		AspectFitLayout::calculateMirroredSlices(
			mirrorSource,
			portraitViewport,
			portraitFit);
	ok = check(verticalMirrorSlices.size() == 64,
		"portrait aspect-fit layout creates bounded mirror slices vertically") && ok;
	if (verticalMirrorSlices.size() == 64)
	{
		const AspectFitMirrorSlice& topSeam = verticalMirrorSlices.front();
		const AspectFitMirrorSlice& bottomSeam = verticalMirrorSlices[32];
		ok = check(
			topSeam.source.y == mirrorSource.y &&
			topSeam.destination.y + topSeam.destination.h ==
				portraitFit.y &&
			topSeam.alpha == 220,
			"top fill preserves the original visible edge treatment") && ok;
		ok = check(
			bottomSeam.source.y + bottomSeam.source.h ==
				mirrorSource.y + mirrorSource.h &&
			bottomSeam.destination.y == portraitFit.y + portraitFit.h &&
			bottomSeam.alpha == 220,
			"bottom fill preserves the original visible edge treatment") && ok;
	}
	ok = runAudioDecodeSafetyTests() && ok;
	ok = runAnimationLayoutTests() && ok;
	ok = runPanelLayoutTests() && ok;
	ok = runLazyRawImageTest() && ok;
	ok = runTransparentCharacterCropTests() && ok;
	ok = runVideoLifecycleTests() && ok;

	Engine* engine = Engine::getInstance();
#ifdef SHF_USE_AUDIO
	EngineBase* audioEngineBase = static_cast<EngineBase*>(engine);
	auto createTestAudioChannel = [audioEngineBase](float volume, bool playing = true)
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		auto channel = std::make_unique<Channel_t>();
		channel->volume = volume;
		channel->playing = playing;
		channel->stopped = !playing;
		return audioEngineBase->registerAudioChannel(std::move(channel));
	};
	auto countActiveAudioChannels = [audioEngineBase]()
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		return static_cast<std::size_t>(std::count_if(
			audioEngineBase->channelSlots.begin(), audioEngineBase->channelSlots.end(),
			[](const EngineBase::AudioChannelSlot& slot)
			{
				return slot.channel != nullptr;
			}));
	};
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		audioEngineBase->clearAudioChannels();
		audioEngineBase->clearSoundCache();
	}
	const bool audioWasInitialized = SDL_WasInit(SDL_INIT_AUDIO) != 0;
	if (!audioWasInitialized)
	{
		SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
	}
	const bool audioSubsystemReady = audioWasInitialized ||
		SDL_InitSubSystem(SDL_INIT_AUDIO);
	ok = check(audioSubsystemReady,
		"sound cache test initializes the SDL audio subsystem") && ok;
	if (audioSubsystemReady)
	{
		const bool mixerReady = audioEngineBase->initSoundSystem() == 0;
		ok = check(mixerReady,
			"sound cache test initializes the SDL mixer") && ok;
		if (mixerReady)
		{
			SDL_AudioSpec stereoSpec = {};
			stereoSpec.format = SDL_AUDIO_F32;
			stereoSpec.channels = 2;
			stereoSpec.freq = 8000;
			MIX_Mixer* positionalMixer = MIX_CreateMixer(&stereoSpec);
			ok = check(positionalMixer != nullptr,
				"positional audio test creates an offline stereo mixer") && ok;
			if (positionalMixer != nullptr)
			{
				for (bool positional : { true, false })
				{
					std::array<float, 1024> inputSamples;
					for (std::size_t index = 0; index < inputSamples.size(); ++index)
					{
						inputSamples[index] = !positional && index % 2 == 0 ? 0.125f : 0.25f;
					}
					AudioBuffer sourceAudio;
					sourceAudio.positional = positional;
					sourceAudio.audio = MIX_LoadRawAudio(positionalMixer,
						inputSamples.data(), sizeof(inputSamples), &stereoSpec);
					MIX_Track* track = MIX_CreateTrack(positionalMixer);
					const bool trackReady = sourceAudio.audio != nullptr && track != nullptr &&
						MIX_SetTrackAudio(track, sourceAudio.audio);
					ok = check(trackReady,
						"positional audio test attaches stereo PCM to a track") && ok;
					if (trackReady)
					{
						auto channel = std::make_unique<Channel_t>();
						channel->music = &sourceAudio;
						channel->track = track;
						channel->volume = 0.5f;
						const _channel handle = audioEngineBase->registerAudioChannel(std::move(channel));
						auto renderEnergy = [&](float x, float y)
						{
							engine->setMusicPosition(handle, x, y);
							std::array<float, 256> outputSamples = {};
							ok = check(MIX_PlayTrack(track, 0) &&
								MIX_Generate(positionalMixer, outputSamples.data(),
									static_cast<int>(sizeof(outputSamples))) == static_cast<int>(sizeof(outputSamples)),
								"positional audio test renders actual stereo output") && ok;
							std::array<double, 2> energy = {};
							for (std::size_t index = 0; index < outputSamples.size(); ++index)
							{
								energy[index % 2] += outputSamples[index] * outputSamples[index];
							}
							return energy;
						};
						const auto centered = renderEnergy(0.0f, 0.0f);
						const auto left = renderEnergy(-3.0f, 4.0f);
						const auto right = renderEnergy(3.0f, 4.0f);
						if (positional)
						{
							ok = check(std::abs(centered[0] - 0.5) < 0.0001 &&
								std::abs(centered[1] - 0.5) < 0.0001,
								"centered positional sound preserves its previous stereo level") && ok;
							ok = check(left[0] > left[1] && right[1] > right[0] &&
								std::abs(left[0] - right[1]) < 0.0001 &&
								std::abs(left[1] - right[0]) < 0.0001,
								"mirrored source positions pan the rendered sound to the correct speakers") && ok;
							const auto forward = renderEnergy(0.0f, 5.0f);
							ok = check(std::abs(forward[0] - forward[1]) < 0.0001 &&
								std::abs(left[0] + left[1] - forward[0] - forward[1]) < 0.0001,
								"panning preserves total power at the same distance") && ok;
							const Sint64 playbackPosition = MIX_GetTrackPlaybackPosition(track);
							engine->setMusicPosition(handle, -3.0f, 4.0f);
							engine->setMusicVolume(handle, 0.25f);
							ok = check(MIX_GetTrackPlaybackPosition(track) == playbackPosition,
								"position and volume updates preserve playback progress") && ok;
							const auto quieter = renderEnergy(-3.0f, 4.0f);
							ok = check(std::abs(quieter[0] * 4.0 - left[0]) < 0.0001 &&
								std::abs(quieter[1] * 4.0 - left[1]) < 0.0001,
								"volume updates preserve positional stereo balance") && ok;
							engine->setMusicVolume(handle, 0.0f);
							const auto muted = renderEnergy(3.0f, 4.0f);
							ok = check(muted[0] == 0.0 && muted[1] == 0.0,
								"muted positional sounds are silent on both speakers") && ok;
						}
						else
						{
							ok = check(centered[0] > 0.0 && centered[1] > 0.0 &&
								std::abs(centered[1] - centered[0] * 4.0) < 0.0001 &&
								left == centered && right == centered,
								"non-positional stereo music preserves its original channels at every position") && ok;
						}
						engine->stopMusic(handle);
					}
					else if (track != nullptr)
					{
						MIX_DestroyTrack(track);
					}
					if (sourceAudio.audio != nullptr)
					{
						MIX_DestroyAudio(sourceAudio.audio);
					}
				}
				MIX_DestroyMixer(positionalMixer);
			}
			namespace fs = std::filesystem;
			fs::path cacheTestRoot =
				makeUniqueTestDirectory("jxqy-sound-cache-tests");
			File::setPlatformStateParentForTests(cacheTestRoot.generic_string());
			File::setSharedApplicationRootForTests((cacheTestRoot / "application").generic_string());
			fs::path resourceRootA = cacheTestRoot / "resource-a";
			fs::path resourceRootB = cacheTestRoot / "resource-b";
			std::error_code cacheTestError;
			fs::create_directories(resourceRootA / "sound", cacheTestError);
			fs::create_directories(resourceRootB / "sound", cacheTestError);
			const std::vector<uint8_t> cachedWave = makeTestPcmWave(800);
			for (const fs::path& resourceRoot :
				{ resourceRootA, resourceRootB })
			{
				std::ofstream output(
					resourceRoot / "sound" / "cached.wav", std::ios::binary);
				output.write(
					reinterpret_cast<const char*>(cachedWave.data()),
					static_cast<std::streamsize>(cachedWave.size()));
			}

			File::setActiveResourceRoot(resourceRootA.string());
			File::setActiveSaveNamespace("sound-cache-a");
			File::setResourceFallbackRoots({});
			{
				const float previousSoundVolume = engine->getSoundVolume();
				engine->setSoundVolume(0.75f);
				const auto checkScriptSound = [&](ScriptAPI& script, const char* description)
				{
					script.playSound("cached.wav");
					{
						std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
						const auto& sounds = audioEngineBase->soundList;
						const auto* channel = sounds.empty() ? nullptr
							: audioEngineBase->resolveAudioChannel(sounds.back().c);
						ok = check(channel != nullptr && channel->track != nullptr &&
							channel->music != nullptr && !channel->music->positional &&
							MIX_GetTrackGain(channel->track) == 0.75f, description) && ok;
					}
					script.stopSound();
					audioEngineBase->checkSoundRelease();
				};
				ScriptAPI unownedScript(nullptr);
				checkScriptSound(unownedScript, "a script sound without a source uses the configured volume");

				GameManager scriptGame;
				scriptGame.camera->position = { 0, 0 };
				scriptGame.scriptType = stNPCDeath;
				scriptGame.scriptNPC = std::make_shared<NPC>();
				scriptGame.scriptNPC->setPosition({ 300, 300 }, false);
				checkScriptSound(scriptGame.scriptAPI, "a distant NPC death script sound is non-positional");
				ok = check(scriptGame.lastScriptSoundSourceType == 1 &&
					scriptGame.lastScriptSoundHasPosition == 0 &&
					scriptGame.lastScriptSoundMapX == 300,
					"the NPC script source is still available for diagnostics") && ok;

				scriptGame.scriptType = stObject;
				scriptGame.scriptObj = std::make_shared<Object>();
				scriptGame.scriptObj->position = { 200, 250 };
				checkScriptSound(scriptGame.scriptAPI, "a distant object script sound is non-positional");
				ok = check(scriptGame.lastScriptSoundSourceType == 2 &&
					scriptGame.lastScriptSoundHasPosition == 0 &&
					scriptGame.lastScriptSoundMapY == 250,
					"the object script source is still available for diagnostics") && ok;
				engine->setSoundVolume(previousSoundVolume);
			}
			audioEngineBase->clearSoundCache();
			engine->cachedSoundDecodeCountForTests = 0;
			mediaAssetResolutionCountForTests = 0;
			TestButton cachedSoundButtonA;
			TestButton cachedSoundButtonB;
			cachedSoundButtonA.loadSound("cached.wav", 1);
			cachedSoundButtonB.loadSound("sound/cached.wav", 2);
			ok = check(engine->cachedSoundDecodeCountForTests == 1 &&
				mediaAssetResolutionCountForTests == 1 &&
				audioEngineBase->soundCache.size() == 1,
				"button sound loading prewarms the shared cache once") && ok;
			const std::size_t channelCountBeforeButtonSound =
				countActiveAudioChannels();
			cachedSoundButtonA.playSound(1);
			ok = check(engine->cachedSoundDecodeCountForTests == 1 &&
				mediaAssetResolutionCountForTests == 1 &&
				countActiveAudioChannels() == channelCountBeforeButtonSound + 1,
				"button sound playback reuses the prewarmed cache") && ok;
			_channel cachedSoundHandleA = engine->playCachedSoundFile(
				"sound\\cached.wav", 10.0f, 20.0f, 0.25f);
			_channel cachedSoundHandleB = engine->playCachedSoundFile(
				"sound/cached.wav", 120.0f, 240.0f, 0.75f);
			GameElement soundActor;
			_channel actorSound = soundActor.playSoundFile("cached.wav", 0.0f, 0.0f, 0.5f);
			ok = check(actorSound != nullptr && mediaAssetResolutionCountForTests == 1,
				"cached action sound bypasses filesystem path resolution") && ok;
			engine->stopMusic(actorSound);
			_music cachedSound = nullptr;
			{
				std::lock_guard<std::recursive_mutex> locker(
					audioEngineBase->soundMutex);
				auto* cachedChannelA =
					audioEngineBase->resolveAudioChannel(cachedSoundHandleA);
				auto* cachedChannelB =
					audioEngineBase->resolveAudioChannel(cachedSoundHandleB);
				if (cachedChannelA != nullptr)
				{
					cachedSound = cachedChannelA->music;
				}
				ok = check(cachedChannelA != nullptr &&
					cachedChannelB != nullptr && cachedSound != nullptr &&
					cachedChannelB->music == cachedSound &&
					cachedChannelA->volume == 0.25f &&
					cachedChannelA->positionX == 10.0f &&
					cachedChannelA->positionY == 20.0f &&
					cachedChannelB->volume == 0.75f &&
					cachedChannelB->positionX == 120.0f &&
					cachedChannelB->positionY == 240.0f &&
					engine->cachedSoundDecodeCountForTests == 1 &&
					audioEngineBase->soundCache.size() == 1 &&
					audioEngineBase->soundCacheBytes > 0 &&
					audioEngineBase->soundCacheBytes <=
						EngineBase::CachedSoundLimitBytes,
					"repeated action sound playback decodes once and uses independent channels") && ok;
				if (cachedChannelA != nullptr && cachedChannelA->track != nullptr)
				{
					engine->setMusicPosition(cachedSoundHandleA, 0.0f, 0.0f);
					ok = check(std::abs(MIX_GetTrackGain(cachedChannelA->track) - 0.125f) < 0.0001f,
						"positional sound preserves the legacy listener height and near gain") && ok;
					engine->setMusicPosition(cachedSoundHandleA, 3.0f, 4.0f);
					const float nearbyGain = MIX_GetTrackGain(cachedChannelA->track);
					ok = check(nearbyGain > 0.024f && nearbyGain < 0.025f,
						"five-unit positional sounds attenuate instead of mixing at full volume") && ok;
					engine->setMusicPosition(cachedSoundHandleA, 10000.0f, 10000.0f);
					ok = check(MIX_GetTrackGain(cachedChannelA->track) <= 0.000026f,
						"offscreen ambient sources are effectively inaudible") && ok;
				}
			}
			engine->stopMusic(cachedSoundHandleA);
			{
				std::lock_guard<std::recursive_mutex> locker(
					audioEngineBase->soundMutex);
				auto* cachedChannelB =
					audioEngineBase->resolveAudioChannel(cachedSoundHandleB);
				ok = check(
					audioEngineBase->resolveAudioChannel(cachedSoundHandleA) ==
						nullptr &&
					cachedChannelB != nullptr && cachedChannelB->music == cachedSound &&
					audioEngineBase->soundCache.size() == 1,
					"stopping one cached sound channel preserves the other channel and buffer") && ok;
			}

			File::setActiveResourceRoot(resourceRootB.string());
			File::setActiveSaveNamespace("sound-cache-b");
			_channel switchedResourceHandle = engine->playCachedSoundFile(
				"sound/cached.wav", 1.0f, 2.0f, 0.5f);
			ok = check(switchedResourceHandle != nullptr &&
				!engine->getMusicPlaying(cachedSoundHandleB) &&
				engine->cachedSoundDecodeCountForTests == 2 &&
				audioEngineBase->soundCache.size() == 1,
				"resource switch clears old cached sounds before decoding the new scope") && ok;
			const std::size_t decodeCountBeforeInvalidFile =
				engine->cachedSoundDecodeCountForTests;
			ok = check(engine->playCachedSoundFile(
					"sound/missing.wav", 1.0f, 2.0f, 0.5f) == nullptr &&
				engine->cachedSoundDecodeCountForTests ==
					decodeCountBeforeInvalidFile &&
				audioEngineBase->soundCache.size() == 1,
				"invalid action sound preserves cache and decode accounting") && ok;
			engine->stopMusic(switchedResourceHandle);
			audioEngineBase->clearSoundCache();

			const float previousSoundVolume = engine->getSoundVolume();
			const auto magicWave = makeTestPcmWave(80000);
			for (const auto& resourceRoot : { resourceRootA, resourceRootB })
			{
				for (const char* name : { "magic.wav", "impact.wav" })
				{
					std::ofstream output(resourceRoot / "sound" / name, std::ios::binary);
					output.write(reinterpret_cast<const char*>(magicWave.data()),
						static_cast<std::streamsize>(magicWave.size()));
				}
			}
			auto clearTestSounds = [&]()
			{
				engine->stopAllSounds();
				audioEngineBase->checkSoundRelease();
			};
			engine->setSoundVolume(1.0f);
			_channel magicSoundA = engine->playMagicSoundFile("magic.wav", 3.0f, 4.0f);
			_channel magicSoundB = engine->playMagicSoundFile("sound\\magic.wav", 0.0f, 0.0f);
			_channel magicSoundC = engine->playMagicSoundFile("sound/magic.wav", 0.0f, 0.0f);
			for (_channel handle : { magicSoundA, magicSoundB, magicSoundC })
			{
				engine->pauseMusic(handle);
			}
			const auto decodeCountBeforeLimit = engine->cachedSoundDecodeCountForTests;
			ok = check(magicSoundA != nullptr && magicSoundB != nullptr && magicSoundC != nullptr
				&& engine->playMagicSoundFile("SOUND/MAGIC.WAV", 0.0f, 0.0f) == nullptr
				&& engine->cachedSoundDecodeCountForTests == decodeCountBeforeLimit,
				"three paused magic sounds reserve their slots and reject an alias before decoding") && ok;
			_channel otherMagicSound = engine->playMagicSoundFile("impact.wav", 0.0f, 0.0f);
			_channel ordinarySound = engine->playCachedSoundFile("magic.wav", 0.0f, 0.0f, 0.25f);
			ok = check(otherMagicSound != nullptr && ordinarySound != nullptr,
				"different magic sounds and ordinary cached sounds remain independent of the limit") && ok;
			for (float volume : { 0.5f, 0.0f, 1.0f })
			{
				engine->setSoundVolume(volume);
				auto* pausedChannel = audioEngineBase->resolveAudioChannel(magicSoundA);
				auto* unmarkedChannel = audioEngineBase->resolveAudioChannel(ordinarySound);
				ok = check(pausedChannel != nullptr && pausedChannel->volume == volume
					&& std::abs(MIX_GetTrackGain(pausedChannel->track)
						- volume * 0.5f / std::sqrt(26.0f)) < 0.0001f
					&& unmarkedChannel != nullptr && unmarkedChannel->volume == 0.25f,
					"master sound volume updates paused magic tracks with unchanged distance rolloff") && ok;
			}
			engine->stopMusic(magicSoundB);
			_channel replacementMagicSound = engine->playMagicSoundFile("magic.wav", 0.0f, 0.0f);
			ok = check(replacementMagicSound != nullptr && !engine->getMusicPlaying(magicSoundB),
				"stopping one sound immediately frees its quota without reviving its old handle") && ok;
			if (auto* finishedChannel = audioEngineBase->resolveAudioChannel(magicSoundA))
			{
				MIX_StopTrack(finishedChannel->track, 0);
			}
			ok = check(engine->playMagicSoundFile("magic.wav", 0.0f, 0.0f) != nullptr
				&& !engine->getMusicPlaying(magicSoundA),
				"a finished mixer track frees its quota before the next engine frame") && ok;
			File::setActiveResourceRoot(resourceRootA.string());
			File::setActiveSaveNamespace("sound-cache-a");
			ok = check(engine->playMagicSoundFile("magic.wav", 0.0f, 0.0f) != nullptr
				&& !engine->getMusicPlaying(magicSoundC),
				"a new resource scope has its own quota and releases old cached playback") && ok;
			clearTestSounds();
			File::setActiveResourceRoot(resourceRootB.string());
			File::setActiveSaveNamespace("sound-cache-b");
			const auto channelCountBeforeMissingSound = countActiveAudioChannels();
			ok = check(engine->playMagicSoundFile("missing.wav", 0.0f, 0.0f) == nullptr
				&& countActiveAudioChannels() == channelCountBeforeMissingSound,
				"a missing magic sound consumes no playback quota") && ok;

			{
				const std::string previousCollectionRoot = File::getAssetsCollectionRoot();
				fs::create_directories(resourceRootB / "ini/magic", cacheTestError);
				std::ofstream(resourceRootB / "game_profile.ini", std::ios::binary)
					<< "[Game]\nId=MAGIC_SOUND_TEST\nType=1\n"
					<< "[LevelUp]\nEffectMode=Replace\nMaleEffect=level-up.ini\n"
					<< "FemaleEffect=level-up.ini\nMessage=\n";
				std::ofstream(resourceRootB / "ini/magic/level-up.ini", std::ios::binary)
					<< "[Init]\nMoveKind=13\nWaitFrame=4\nFlyingSound=magic.wav\n";
				auto& resources = ResourceManager::instance();
				const bool profileReady = resources.initialize(resourceRootB.string())
					&& resources.setActiveResourcePackById("MAGIC_SOUND_TEST");
				ok = check(profileReady, "activate an isolated profile with a delayed level-up sound") && ok;
				if (profileReady)
				{
					GameManager gameManager;
					{
						clearTestSounds();
						auto& objects = *gameManager.objectManager;
						gameManager.camera->position = { 20, 20 };
						gameManager.camera->offset = { 0.0f, 0.0f };
						auto addSoundObject = [&](const std::string& fileName, int kind, int x)
						{
							auto object = std::make_shared<Object>();
							object->wavFile = fileName;
							object->position = { x, 20 };
							object->setKind(kind);
							object->randSoundTime = 0;
							object->setTime(SOUND_RAND_INTERVAL + 1);
							objects.objectList.push_back(object);
							objects.addChild(object);
							return object;
						};
						auto left = addSoundObject("magic.wav", okSound, 19);
						auto right = addSoundObject("SOUND\\MAGIC.WAV", okSound, 21);
						auto intermittent = addSoundObject("magic.wav", okRndSound, 20);
						objects.onUpdate();
						const _channel waveVoice = left->channel;
						ok = check(waveVoice != nullptr && countActiveAudioChannels() == 1 &&
							right->channel == nullptr && intermittent->channel == nullptr,
							"same-WAV loop and intermittent objects share one playing voice") && ok;
						engine->pauseMusic(waveVoice);
						auto* waveChannel = audioEngineBase->resolveAudioChannel(waveVoice);
						const Sint64 playbackPosition = waveChannel != nullptr
							? MIX_GetTrackPlaybackPosition(waveChannel->track) : -1;
						const auto resolutionsBeforeUpdates = mediaAssetResolutionCountForTests.load();
						gameManager.camera->position = { 21, 20 };
						for (int repeat = 0; repeat < 5; ++repeat)
						{
							objects.onUpdate();
						}
						ok = check(waveChannel != nullptr && left->channel == waveVoice &&
							waveChannel->positionX == 0.0f && waveChannel->positionY == 0.0f &&
							MIX_GetTrackPlaybackPosition(waveChannel->track) == playbackPosition &&
							countActiveAudioChannels() == 1 &&
							mediaAssetResolutionCountForTests == resolutionsBeforeUpdates,
							"OBJ sound follows the nearest emitter without replaying or resolving files") && ok;
						const float previousVolume = engine->getSoundVolume();
						gameManager.camera->position = { 500, 500 };
						engine->setSoundVolume(0.0f);
						objects.onUpdate();
						ok = check(waveChannel != nullptr && waveChannel->volume == 0.0f &&
							waveChannel->positionX == SOUND_FAREST &&
							waveChannel->positionY == SOUND_FAREST,
							"offscreen OBJ sound preserves its voice and responds to mute") && ok;
						engine->setSoundVolume(previousVolume);
						gameManager.camera->position = { 20, 20 };
						auto differentSound = addSoundObject("impact.wav", okSound, 20);
						objects.onUpdate();
						ok = check(countActiveAudioChannels() == 2,
							"different OBJ sound files remain independently audible") && ok;
						objects.deleteObject(differentSound);
						ok = check(countActiveAudioChannels() == 1 && differentSound->channel == nullptr,
							"removing an OBJ stops its voice even while another owner retains the object") && ok;
						objects.deleteObject(left);
						objects.onUpdate();
						ok = check(countActiveAudioChannels() == 1 && right->channel != nullptr &&
							!engine->getMusicPlaying(waveVoice),
							"remaining sound objects can play after the previous voice owner is removed") && ok;
						objects.freeResource();
						ok = check(countActiveAudioChannels() == 0,
							"clearing the object list stops every OBJ sound") && ok;
						auto randomA = addSoundObject("magic.wav", okRndSound, 19);
						auto randomB = addSoundObject("magic.wav", okRndSound, 21);
						objects.onUpdate();
						const _channel randomVoice = randomA->channel;
						ok = check(randomVoice != nullptr && randomB->channel == nullptr &&
							countActiveAudioChannels() == 1,
							"same-WAV intermittent objects cannot overlap") && ok;
						if (auto* randomChannel = audioEngineBase->resolveAudioChannel(randomVoice))
						{
							MIX_StopTrack(randomChannel->track, 0);
						}
						randomA->setTime(2 * SOUND_RAND_INTERVAL + 2);
						objects.onUpdate();
						ok = check(randomA->channel != nullptr &&
							!engine->getMusicPlaying(randomVoice) && countActiveAudioChannels() == 1,
							"intermittent OBJ sound can play again after completion and its interval") && ok;
						objects.freeResource();
						ok = check(countActiveAudioChannels() == 0,
							"clearing intermittent objects releases their voice") && ok;
					}
					{
						clearTestSounds();
						NPC standingNpc;
						standingNpc.res.stand.soundFile = "magic.wav";
						standingNpc.res.stand1.soundFile = "magic.wav";
						standingNpc.res.astand.soundFile = "magic.wav";
						standingNpc.res.attack.soundFile = "impact.wav";
						standingNpc.playSound(acStand);
						ok = check(countActiveAudioChannels() == 1,
							"NPC standing sound starts one mixer channel") && ok;
						Channel_t* standingChannel = nullptr;
						for (const auto& slot : audioEngineBase->channelSlots)
						{
							if (slot.channel != nullptr)
							{
								standingChannel = slot.channel.get();
								break;
							}
						}
						const auto decodeCountBeforeStandingRepeat = engine->cachedSoundDecodeCountForTests;
						for (int repeat = 0; repeat < 20; ++repeat)
						{
							standingNpc.playSound(acStand);
							standingNpc.playSound(acStand1);
							standingNpc.playSound(acAStand);
						}
						ok = check(countActiveAudioChannels() == 1
							&& engine->cachedSoundDecodeCountForTests == decodeCountBeforeStandingRepeat,
							"repeated NPC standing variants preserve one unfinished voice") && ok;
						if (standingChannel != nullptr && standingChannel->track != nullptr)
						{
							MIX_PauseTrack(standingChannel->track);
							standingNpc.playSound(acStand1);
							ok = check(countActiveAudioChannels() == 1,
								"paused NPC standing voice still prevents overlapping playback") && ok;
							MIX_StopTrack(standingChannel->track, 0);
							standingNpc.playSound(acStand);
							ok = check(countActiveAudioChannels() == 1,
								"NPC standing voice can restart after its mixer track finishes") && ok;
						}
						NPC otherStandingNpc;
						otherStandingNpc.res.stand.soundFile = "magic.wav";
						otherStandingNpc.playSound(acStand);
						standingNpc.playSound(acAttack);
						ok = check(countActiveAudioChannels() == 3,
							"other NPCs and attack sounds retain independent playback") && ok;
						standingNpc.freeResource();
						ok = check(countActiveAudioChannels() == 2,
							"releasing an NPC stops only its own standing voice") && ok;
						otherStandingNpc.freeResource();
						ok = check(countActiveAudioChannels() == 1,
							"releasing the other NPC preserves the independent attack sound") && ok;
						clearTestSounds();
					}
					gameManager.player->life = gameManager.player->info.lifeMax = 100;
					auto spell = std::make_shared<Magic>();
					spell->iniName = "shield.ini";
					spell->loadSucceeded = true;
					spell->flyingSound = "magic.wav";
					spell->level[1].moveKind = mmkSelf;
					spell->level[1].specialKind = mskAddDamageReduceShield;
					auto cast = [&](const std::shared_ptr<Magic>& magic,
						std::shared_ptr<MagicDispatchContext> context = nullptr)
					{
						return Magic::addEffect(magic, gameManager.player, { 0, 0 }, { 0, 0 },
							1, 0, 0, lkSelf, nullptr, context);
					};
					clearTestSounds();
					auto effects = cast(spell);
					ok = check(effects.size() == 1 && effects.front()->waitTime == 0
						&& countActiveAudioChannels() == 1,
						"a zero-wait damage-reduction shield requests its cast sound") && ok;
					spell->level[1].waitFrame = 4;
					spell->iniName = "healing.ini";
					spell->level[1].specialKind = mskAddLife;
					clearTestSounds();
					effects = cast(spell);
					if (!effects.empty())
					{
						effects.front()->setTime(effects.front()->beginTime + effects.front()->waitTime);
						effects.front()->onUpdate();
					}
					ok = check(effects.size() == 1 && effects.front()->waitTime == 0
						&& countActiveAudioChannels() == 1,
						"a delayed self effect does not replay the cast sound when it activates") && ok;
					spell->level[1].moveKind = mmkCircle;
					spell->level[1].waitFrame = 0;
					clearTestSounds();
					effects = cast(spell);
					for (auto& effect : effects)
					{
						effect->beginFly();
					}
					ok = check(effects.size() == MAGIC_CIRCLE_COUNT && countActiveAudioChannels() == 1,
						"a complete circle and projectile restarts share one unattenuated cast sound") && ok;
					for (const auto& slot : audioEngineBase->channelSlots)
					{
						if (slot.channel != nullptr)
						{
							ok = check(slot.channel->volume == 1.0f,
								"multi-projectile casts no longer use a type-dependent volume multiplier") && ok;
						}
					}
					clearTestSounds();
					auto context = Magic::createRootDispatchContext(spell);
					cast(spell, context);
					cast(spell, context);
					ok = check(countActiveAudioChannels() == 1,
						"re-entering one dispatch context does not repeat the cast sound") && ok;
					auto child = std::make_shared<Magic>();
					child->copy(*spell);
					child->iniName = "child.ini";
					child->loadSucceeded = true;
					cast(child, Magic::createDerivedDispatchContext(context, child, "SecondMagic"));
					ok = check(countActiveAudioChannels() == 2,
						"an independently triggered child spell requests its own cast sound") && ok;
					cast(child, Magic::createDerivedDispatchContext(context, child, "ChangeMagic"));
					ok = check(countActiveAudioChannels() == 2,
						"a replacement within an already handled cast does not add another sound") && ok;
					clearTestSounds();
					for (int sex : { 0, 2 })
					{
						gameManager.player->sex = sex;
						const auto previousEffectCount = gameManager.effectManager->effectList.size();
						gameManager.player->levelUp();
						const bool effectCreated = gameManager.effectManager->effectList.size()
							== previousEffectCount + 1;
						ok = check(effectCreated && countActiveAudioChannels() == 1,
							"the production level-up path starts its sound before the visual wait") && ok;
						if (effectCreated)
						{
							auto levelUpEffect = gameManager.effectManager->effectList.back();
							levelUpEffect->setTime(levelUpEffect->beginTime + levelUpEffect->waitTime);
							levelUpEffect->onUpdate();
						}
						ok = check(countActiveAudioChannels() == 1,
							"male and female level-up paths play once before and after delayed activation") && ok;
						clearTestSounds();
					}
					Effect impact;
					impact.magic.level[1].moveKind = mmkFullScreen;
					impact.magic.vanishSound = "impact.wav";
					impact.playSound(ekExploding);
					engine->setSoundVolume(0.5f);
					impact.updateSound();
					auto* impactChannel = audioEngineBase->resolveAudioChannel(impact.channel);
					ok = check(impactChannel != nullptr && impactChannel->volume == 0.5f,
						"full-screen impacts follow master volume without the old 0.2 multiplier") && ok;
					clearTestSounds();
					engine->setSoundVolume(1.0f);
				}
				const auto emptyCollection = cacheTestRoot / "empty-collection";
				fs::create_directories(emptyCollection, cacheTestError);
				resources.initialize(emptyCollection.string());
				File::setAssetsCollectionRoot(previousCollectionRoot);
				File::setActiveResourceRoot(resourceRootB.string());
				File::setActiveSaveNamespace("sound-cache-b");
				engine->preloadCachedSoundFile("magic.wav");
				audioEngineBase->clearSoundCache();
			}

			auto* fullCacheSound = new AudioBuffer;
			fullCacheSound->decodedByteCount =
				EngineBase::CachedSoundLimitBytes;
			_music retainedFullCacheSound = audioEngineBase->cacheSound(
				"full-cache-placeholder", fullCacheSound);
			const std::size_t decodeCountBeforeCapacityFallback =
				engine->cachedSoundDecodeCountForTests;
			_channel capacityFallbackHandle = engine->playCachedSoundFile(
				"sound/cached.wav", 3.0f, 4.0f, 0.6f);
			ok = check(retainedFullCacheSound == fullCacheSound &&
				capacityFallbackHandle != nullptr &&
				engine->cachedSoundDecodeCountForTests ==
					decodeCountBeforeCapacityFallback + 1 &&
				audioEngineBase->soundCache.size() == 1 &&
				audioEngineBase->soundCacheBytes ==
					EngineBase::CachedSoundLimitBytes &&
				EngineBase::soundList.size() == 1 &&
				EngineBase::soundList.front().c == capacityFallbackHandle,
				"full sound cache falls back to auto-released playback") && ok;
			engine->stopMusic(capacityFallbackHandle);
			audioEngineBase->checkSoundRelease();
			ok = check(EngineBase::soundList.empty(),
				"capacity fallback sound releases after its channel stops") && ok;
			std::vector<_channel> fallbackMagicSounds;
			for (int index = 0; index < 3; index++)
			{
				auto handle = engine->playMagicSoundFile("magic.wav", 0.0f, 0.0f);
				fallbackMagicSounds.push_back(handle);
				engine->pauseMusic(handle);
			}
			const auto fallbackDecodeCount = engine->cachedSoundDecodeCountForTests;
			ok = check(std::all_of(fallbackMagicSounds.begin(), fallbackMagicSounds.end(),
				[](_channel handle) { return handle != nullptr; })
				&& engine->playMagicSoundFile("sound\\magic.wav", 0.0f, 0.0f) == nullptr
				&& engine->cachedSoundDecodeCountForTests == fallbackDecodeCount
				&& EngineBase::soundList.size() == 3,
				"uncached fallback instances share the same limit and reject the fourth before decoding") && ok;
			engine->setSoundVolume(0.0f);
			engine->setSoundVolume(0.75f);
			for (auto handle : fallbackMagicSounds)
			{
				auto* channel = audioEngineBase->resolveAudioChannel(handle);
				ok = check(channel != nullptr && channel->volume == 0.75f,
					"uncached magic sounds retain master-volume updates across mute and restore") && ok;
			}
			clearTestSounds();
			ok = check(EngineBase::soundList.empty(), "all fallback magic buffers are released") && ok;
			engine->setSoundVolume(previousSoundVolume);
			if (retainedFullCacheSound == nullptr)
			{
				audioEngineBase->freeMusic(fullCacheSound);
			}
			audioEngineBase->clearSoundCache();
			File::setSharedApplicationRootForTests("");
			File::setPlatformStateParentForTests("");
			fs::remove_all(cacheTestRoot, cacheTestError);
			audioEngineBase->destroySoundSystem();
		}
	}
	if (!audioWasInitialized)
	{
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
	}
	audioEngineBase->setSoundCacheScope("capacity-test");

	auto* nearlyFullSound = new AudioBuffer;
	nearlyFullSound->decodedByteCount =
		EngineBase::CachedSoundLimitBytes - 1;
	auto* finalCacheByteSound = new AudioBuffer;
	finalCacheByteSound->decodedByteCount = 1;
	auto* overflowSound = new AudioBuffer;
	overflowSound->decodedByteCount = 1;
	_music retainedNearlyFullSound = audioEngineBase->cacheSound(
		"capacity-test\nsound/nearly-full.wav", nearlyFullSound);
	_music retainedFinalCacheByteSound = audioEngineBase->cacheSound(
		"capacity-test\nsound/final-byte.wav", finalCacheByteSound);
	_music retainedOverflowSound = audioEngineBase->cacheSound(
		"capacity-test\nsound/overflow.wav", overflowSound);
	ok = check(retainedNearlyFullSound == nearlyFullSound &&
		retainedFinalCacheByteSound == finalCacheByteSound &&
		retainedOverflowSound == nullptr &&
		audioEngineBase->soundCacheBytes ==
			EngineBase::CachedSoundLimitBytes &&
		audioEngineBase->soundCache.size() == 2,
		"sound cache accepts exactly 16 MiB and rejects overflow") && ok;
	if (retainedNearlyFullSound == nullptr)
	{
		audioEngineBase->freeMusic(nearlyFullSound);
	}
	if (retainedFinalCacheByteSound == nullptr)
	{
		audioEngineBase->freeMusic(finalCacheByteSound);
	}
	audioEngineBase->freeMusic(overflowSound);
	audioEngineBase->clearSoundCache();
	ok = check(engine->playCachedSoundFile("", 1.0f, 2.0f, 0.5f) == nullptr &&
		audioEngineBase->soundCache.empty() &&
		audioEngineBase->soundCacheBytes == 0,
		"invalid cached sound input fails without changing cache state") && ok;

	_channel stoppedHandle = createTestAudioChannel(0.5f);
	const std::size_t singleChannelHighWater = audioEngineBase->channelSlots.size();
	engine->stopMusic(stoppedHandle);
	ok = check(!engine->getMusicPlaying(stoppedHandle) && countActiveAudioChannels() == 0,
		"stopped audio handle becomes stale without retaining an active channel") && ok;

	_channel reusedHandle = createTestAudioChannel(0.75f);
	ok = check(reusedHandle != stoppedHandle &&
		audioEngineBase->channelSlots.size() == singleChannelHighWater,
		"released audio slot is reused with a different generation") && ok;
	engine->setMusicVolume(stoppedHandle, 0.1f);
	engine->setMusicPosition(stoppedHandle, 100.0f, 200.0f);
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		auto* reusedChannel = audioEngineBase->resolveAudioChannel(reusedHandle);
		ok = check(reusedChannel != nullptr && reusedChannel->volume == 0.75f &&
			reusedChannel->positionX == 0.0f && reusedChannel->positionY == 0.0f,
			"stale audio handle cannot mutate a reused slot") && ok;
		if (reusedChannel != nullptr)
		{
			reusedChannel->playing = false;
			reusedChannel->stopped = true;
		}
	}
	audioEngineBase->updateSoundSystem();
	ok = check(!engine->getMusicPlaying(reusedHandle) && countActiveAudioChannels() == 0,
		"audio update reclaims a naturally completed channel") && ok;

	_channel keptHandle = createTestAudioChannel(0.45f);
	_channel stoppedByGroupHandle = createTestAudioChannel(0.55f);
	audioEngineBase->stopSoundsExcept(keptHandle, nullptr);
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		ok = check(audioEngineBase->resolveAudioChannel(keptHandle) != nullptr &&
			audioEngineBase->resolveAudioChannel(stoppedByGroupHandle) == nullptr,
			"group stop preserves only the requested live generation") && ok;
	}
	engine->stopMusic(keptHandle);

	auto* autoReleaseMusic = new AudioBuffer;
	_channel autoReleaseHandle = createTestAudioChannel(1.0f);
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		auto* autoReleaseChannel = audioEngineBase->resolveAudioChannel(autoReleaseHandle);
		if (autoReleaseChannel != nullptr)
		{
			autoReleaseChannel->music = autoReleaseMusic;
		}
	}
	ok = check(engine->soundAutoRelease(autoReleaseMusic, autoReleaseHandle),
		"auto-release accepts a live generation handle") && ok;
	audioEngineBase->updateSoundSystem();
	audioEngineBase->checkSoundRelease();
	ok = check(!engine->getMusicPlaying(autoReleaseHandle) &&
		EngineBase::soundList.empty() && countActiveAudioChannels() == 0,
		"natural completion releases both the channel slot and owned sound buffer") && ok;

	_channel clearHandleA = createTestAudioChannel(0.4f);
	_channel clearHandleB = createTestAudioChannel(0.6f);
	const std::size_t twoChannelHighWater = audioEngineBase->channelSlots.size();
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		audioEngineBase->clearAudioChannels();
	}
	ok = check(!engine->getMusicPlaying(clearHandleA) &&
		!engine->getMusicPlaying(clearHandleB) && countActiveAudioChannels() == 0,
		"clearing audio channels invalidates every outstanding generation") && ok;

	for (int iteration = 0; iteration < 10000; iteration++)
	{
		_channel handle = createTestAudioChannel(0.5f);
		engine->stopMusic(handle);
	}
	ok = check(countActiveAudioChannels() == 0 &&
		audioEngineBase->channelSlots.size() == twoChannelHighWater,
		"long sequential playback stress remains bounded by peak concurrency") && ok;

	_channel staleConcurrentHandle = createTestAudioChannel(0.25f);
	engine->stopMusic(staleConcurrentHandle);
	_channel protectedLiveHandle = createTestAudioChannel(0.875f);
	std::atomic<bool> beginConcurrentAccess = false;
	std::vector<std::thread> staleHandleThreads;
	for (int threadIndex = 0; threadIndex < 4; threadIndex++)
	{
		staleHandleThreads.emplace_back([&]()
		{
			while (!beginConcurrentAccess.load())
			{
				std::this_thread::yield();
			}
			for (int iteration = 0; iteration < 5000; iteration++)
			{
				engine->setMusicVolume(staleConcurrentHandle, 0.1f);
				engine->setMusicPosition(staleConcurrentHandle, 10.0f, 20.0f);
				engine->pauseMusic(staleConcurrentHandle);
				engine->resumeMusic(staleConcurrentHandle);
				engine->getMusicPlaying(staleConcurrentHandle);
			}
		});
	}
	beginConcurrentAccess.store(true);
	for (int iteration = 0; iteration < 5000; iteration++)
	{
		_channel temporaryHandle = createTestAudioChannel(0.3f);
		engine->stopMusic(temporaryHandle);
	}
	for (auto& staleHandleThread : staleHandleThreads)
	{
		staleHandleThread.join();
	}
	{
		std::lock_guard<std::recursive_mutex> locker(audioEngineBase->soundMutex);
		auto* protectedLiveChannel = audioEngineBase->resolveAudioChannel(protectedLiveHandle);
		ok = check(protectedLiveChannel != nullptr &&
			protectedLiveChannel->volume == 0.875f &&
			protectedLiveChannel->positionX == 0.0f &&
			protectedLiveChannel->positionY == 0.0f,
			"concurrent stale-handle access cannot affect a reused live channel") && ok;
	}
	ok = check(audioEngineBase->channelSlots.size() == twoChannelHighWater,
		"concurrent playback churn reuses the bounded slot pool") && ok;
	engine->stopMusic(protectedLiveHandle);
	ok = check(countActiveAudioChannels() == 0,
		"concurrent handle fixture releases its final live channel") && ok;
#endif

	bool previousMultiThreadedMode = EngineBase::multiThreadedMode.exchange(true);
	ok = check(!engine->beginDrawTalk(0, 16),
		"talk drawing rejects invalid dimensions") && ok;
	bool invalidFailureReleasedLock = EngineBase::_mutex.try_lock();
	if (invalidFailureReleasedLock)
	{
		EngineBase::_mutex.unlock();
	}
	ok = check(invalidFailureReleasedLock,
		"failed talk drawing releases the lock acquired at begin") && ok;
	ok = check(engine->endDrawTalk() == nullptr,
		"ending a failed talk drawing is a no-op") && ok;

	SDL_Surface* talkSurface = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_ARGB8888);
	SDL_Renderer* talkRenderer = talkSurface != nullptr
		? SDL_CreateSoftwareRenderer(talkSurface)
		: nullptr;
	ok = check(talkSurface != nullptr && talkRenderer != nullptr,
		"talk drawing fixture creates a software render target") && ok;
	if (talkRenderer != nullptr)
	{
		SDL_Renderer* previousRenderer = EngineBase::renderer.exchange(talkRenderer);
		{
			GameManager gameManager;
			auto player = gameManager.player;
			player->npcName = u8"杨影枫";
			player->setPosition({ 0, 0 }, false);
			const std::uint32_t bodyPixel = 0xFFFF0000;
			const std::uint32_t shadowPixel = 0xFF00FF00;
			auto* engineBase = static_cast<EngineBase*>(engine);
			player->res.stand.imagePackage = IMP::createIMPImageFromImage(
				engineBase->createImageFromPixelData(
					reinterpret_cast<const std::uint8_t*>(&bodyPixel), 1, 1));
			player->res.stand.shadowPackage = IMP::createIMPImageFromImage(
				engineBase->createImageFromPixelData(
					reinterpret_cast<const std::uint8_t*>(&shadowPixel), 1, 1));
			const bool playerImagesReady = !player->res.stand.imagePackage->frame.empty()
				&& !player->res.stand.shadowPackage->frame.empty();
			ok = check(playerImagesReady, "create player body and shadow rendering fixtures") && ok;
			if (playerImagesReady)
			{
				player->res.stand.shadowPackage->frame[0].xOffset = -2;
				for (const bool alpha : { false, true })
				{
					for (const bool hidden : { false, true, false })
					{
						const std::string source = hidden
							? u8"shownpc('杨影枫',0);" : u8"shownpc('杨影枫',1);";
						auto scriptData = std::make_unique<char[]>(source.size());
						std::memcpy(scriptData.get(), source.data(), source.size());
						ok = check(gameManager.script.runScript(scriptData, static_cast<int>(source.size())) == LUA_OK
							&& player->scriptHidden == hidden,
							"ShowNpc changes player visibility through Lua") && ok;
						SDL_SetRenderDrawColor(talkRenderer, 0, 0, 0, 255);
						SDL_RenderClear(talkRenderer);
						if (alpha)
						{
							player->drawAlpha({ 0, 0 }, { 4, 4 }, { 0, 0 }, ColorStyle::Normal);
						}
						else
						{
							player->draw({ 0, 0 }, { 4, 4 }, { 0, 0 }, ColorStyle::Normal);
						}
						auto pixels = make_shared_surface(SDL_RenderReadPixels(talkRenderer, nullptr));
						std::uint8_t red = 0, green = 0, blue = 0, opacity = 0;
						ok = check(pixels && SDL_ReadSurfacePixel(pixels.get(), 4, 4, &red, &green, &blue, &opacity)
							&& red == (hidden ? 0 : alpha ? 128 : 255) && green == 0 && blue == 0,
							"ShowNpc suppresses player body and translucent overlay, then restores them") && ok;
						ok = check(pixels && SDL_ReadSurfacePixel(pixels.get(), 6, 4, &red, &green, &blue, &opacity)
							&& green == (!hidden && !alpha ? 255 : 0) && red == 0 && blue == 0,
							"ShowNpc suppresses the player shadow and restores it with normal drawing") && ok;
					}
				}
			}
		}
		AVFrame* videoFrame = av_frame_alloc();
		ok = check(videoFrame != nullptr,
			"video timeline fixture allocates a decoded frame") && ok;
		if (videoFrame != nullptr)
		{
			videoFrame->format = AV_PIX_FMT_BGRA;
			videoFrame->width = 16;
			videoFrame->height = 16;
			const int frameBufferResult = av_frame_get_buffer(videoFrame, 0);
			ok = check(frameBufferResult >= 0,
				"video timeline fixture has pixel storage") && ok;
			if (frameBufferResult >= 0)
			{
				std::memset(videoFrame->data[0], 0,
					videoFrame->linesize[0] * videoFrame->height);
				VideoStruct timelineVideo;
				timelineVideo.videoStream.frame = videoFrame;
				timelineVideo.videoStream.timeBasePacket = 1.0f;
				timelineVideo.videoStream.timePerFrame = 40.0f;
				const int64_t timestamps[] =
					{ 1000, 1040, 1040, 1020, AV_NOPTS_VALUE, 1200 };
				for (std::size_t index = 0; index < std::size(timestamps); ++index)
				{
					videoFrame->best_effort_timestamp = timestamps[index];
					videoFrame->pts = timestamps[index];
					engine->enqueueDecodedVideoFrame(&timelineVideo);
					ok = check(timelineVideo.lastDecodedVideoTime == index * 40.0f &&
						timelineVideo.videoImage.size() == index + 1 &&
						timelineVideo.videoImage.back().t == index * 40.0f,
						"video timestamps advance across repeated, backward and missing values") && ok;
				}
				ok = check(timelineVideo.decodedVideoFrameCount == std::size(timestamps) &&
					timelineVideo.totalTime == 240.0f,
					"timestamp recovery retains every frame and its playback duration") && ok;

				VideoStruct boundedVideo;
				boundedVideo.videoStream.frame = videoFrame;
				boundedVideo.videoStream.timePerFrame = 40.0f;
				engine->initVideoTime(&boundedVideo);
				engine->setVideoTimePaused(&boundedVideo, true);
				videoFrame->best_effort_timestamp = AV_NOPTS_VALUE;
				videoFrame->pts = AV_NOPTS_VALUE;
				for (std::size_t index = 0; index < VideoStruct::MaxVideoTextureCount; ++index)
				{
					ok = check(engine->enqueueDecodedVideoFrame(&boundedVideo),
						"video queue admits frames up to its count limit") && ok;
				}
				ok = check(!engine->enqueueDecodedVideoFrame(&boundedVideo) &&
					boundedVideo.videoImage.size() == VideoStruct::MaxVideoTextureCount &&
					boundedVideo.decodedVideoFrameCount == VideoStruct::MaxVideoTextureCount &&
					boundedVideo.lastDecodedVideoTime == 600.0f,
					"full video queue preserves future frames and does not advance timestamps") && ok;
				engine->setVideoTime(&boundedVideo, 640.0f);
				ok = check(engine->enqueueDecodedVideoFrame(&boundedVideo) &&
					boundedVideo.videoImage.size() == VideoStruct::MaxVideoTextureCount &&
					boundedVideo.videoImage.back().t == 640.0f,
					"a due pending frame replaces an obsolete texture without shifting its timestamp") && ok;
				engine->drawVideoFrame(&boundedVideo);
				ok = check(boundedVideo.videoImage.size() == 1 &&
					boundedVideo.videoImage.front().t == 640.0f,
					"drawing releases all textures older than the displayed frame") && ok;

				// Restrict this isolated software renderer to force the actual SDL
				// creation error without exhausting the machine's memory.
				const SDL_PropertiesID rendererProperties = SDL_GetRendererProperties(talkRenderer);
				const Sint64 maximumTextureSize = SDL_GetNumberProperty(rendererProperties,
					SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
				SDL_SetNumberProperty(rendererProperties, SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 8);
				SDL_AudioSpec videoAudioSpec = { SDL_AUDIO_F32, 2, 48000 };
				boundedVideo.audioOutputStream = SDL_CreateAudioStream(&videoAudioSpec, &videoAudioSpec);
				const float audioSamples[128] = {};
				ok = check(boundedVideo.audioOutputStream &&
					SDL_PutAudioStreamData(boundedVideo.audioOutputStream, audioSamples, sizeof(audioSamples)),
					"video output failure fixture has queued audio") && ok;
				boundedVideo.loop = -1;
				engine->enqueueDecodedVideoFrame(&boundedVideo);
				engine->updateVideo(&boundedVideo);
				engine->runVideo(&boundedVideo);
				ok = check(boundedVideo.videoOutputFailed && boundedVideo.stopped &&
					!boundedVideo.running && boundedVideo.videoImage.empty() &&
					SDL_GetAudioStreamQueued(boundedVideo.audioOutputStream) == 0,
					"SDL texture creation failure stops playback, clears textures and cannot loop") && ok;
				SDL_DestroyAudioStream(boundedVideo.audioOutputStream);
				boundedVideo.audioOutputStream = nullptr;
				SDL_SetNumberProperty(rendererProperties, SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER,
					maximumTextureSize);
			}
		}
		av_frame_free(&videoFrame);
		AVFrame* budgetFrame = av_frame_alloc();
		if (budgetFrame != nullptr)
		{
			budgetFrame->format = AV_PIX_FMT_BGRA;
			budgetFrame->width = 2048;
			budgetFrame->height = 2048;
			const int allocated = av_frame_get_buffer(budgetFrame, 0);
			ok = check(allocated >= 0, "video byte budget fixture allocates") && ok;
			if (allocated >= 0)
			{
				std::memset(budgetFrame->data[0], 0, budgetFrame->linesize[0] * budgetFrame->height);
				VideoStruct budgetVideo;
				budgetVideo.videoStream.frame = budgetFrame;
				budgetVideo.videoStream.timePerFrame = 40.0f;
				engine->initVideoTime(&budgetVideo);
				engine->setVideoTimePaused(&budgetVideo, true);
				for (int index = 0; index < 4; ++index)
				{
					ok = check(engine->enqueueDecodedVideoFrame(&budgetVideo),
						"video textures fill the byte budget") && ok;
				}
				ok = check(budgetVideo.videoImage.size() == 4 &&
					budgetVideo.videoImage.front().textureBytes == 16ULL * 1024ULL * 1024ULL &&
					!engine->enqueueDecodedVideoFrame(&budgetVideo),
					"byte budget blocks allocation before the frame count limit is reached") && ok;
				engine->setVideoTime(&budgetVideo, 160.0f);
				ok = check(engine->enqueueDecodedVideoFrame(&budgetVideo) &&
					budgetVideo.videoImage.size() == 4 && budgetVideo.lastDecodedVideoTime == 160.0f,
					"byte budget resumes without discarding the pending frame") && ok;
				EngineBase::renderer.store(nullptr);
				engine->setVideoTime(&budgetVideo, 200.0f);
				engine->enqueueDecodedVideoFrame(&budgetVideo);
				ok = check(budgetVideo.videoOutputFailed && budgetVideo.stopped &&
					budgetVideo.videoImage.empty(), "missing renderer stops video output") && ok;
				EngineBase::renderer.store(talkRenderer);
			}
		}
		else
		{
			ok = check(false, "video byte budget fixture allocates a frame") && ok;
		}
		av_frame_free(&budgetFrame);
		auto originalRenderTarget = make_shared_image(
			SDL_CreateTexture(
				talkRenderer,
				SDL_PIXELFORMAT_ARGB8888,
				SDL_TEXTUREACCESS_TARGET,
				16,
				16));
		ok = check(
			originalRenderTarget != nullptr &&
				SDL_SetRenderTarget(
					talkRenderer,
					originalRenderTarget.get()),
			"render session fixture binds an explicit original target") &&
			ok;

		EngineBase* grayscaleEngineBase =
			static_cast<EngineBase*>(engine);
		const std::uint32_t flightPixels[] = {0xFFFF6000, 0xFFFF6000, 0xFFFF6000};
		auto flightImage = grayscaleEngineBase->createImageFromPixelData(
			reinterpret_cast<const std::uint8_t*>(flightPixels), 1, 3);
		const PointEx flightPivot = {0.5f, 1.5f};
		for (const std::uint32_t style : {ColorStyle::Normal, ColorStyle::Grayscale, std::uint32_t(0x0000FF00)})
		{
			SDL_SetRenderTarget(talkRenderer, originalRenderTarget.get());
			SDL_SetRenderDrawColor(talkRenderer, 0, 0, 0, 0);
			SDL_RenderClear(talkRenderer);
			ColorStyle::drawImage(engine, flightImage, 5, 5, style, 128,
				static_cast<float>(std::acos(-1.0) / 2.0), &flightPivot);
			auto pixels = make_shared_surface(SDL_RenderReadPixels(talkRenderer, nullptr));
			bool horizontal = pixels != nullptr;
			for (int x = 4; x <= 6; ++x)
			{
				std::uint8_t red = 0, green = 0, blue = 0, alpha = 0;
				horizontal = horizontal && SDL_ReadSurfacePixel(pixels.get(), x, 6, &red, &green, &blue, &alpha)
					&& alpha >= 127 && alpha <= 128;
				if (style == ColorStyle::Grayscale)
				{
					horizontal = horizontal && red == green && green == blue;
				}
				if (style == 0x0000FF00)
				{
					horizontal = horizontal && red == 0 && green > 0 && blue == 0;
				}
			}
			ok = check(horizontal, "rotation preserves the floating-point pivot, tint and translucent grayscale rendering") && ok;
		}
		if (flightImage != nullptr)
		{
			SDL_SetTextureBlendMode(flightImage.get(), SDL_BLENDMODE_ADD);
			SDL_SetTextureAlphaMod(flightImage.get(), 73);
			engine->drawImageWithBlendAlpha(flightImage, 5, 5, 255, SDL_BLENDMODE_BLEND,
				0.1f, &flightPivot);
			SDL_BlendMode restoredBlend = SDL_BLENDMODE_NONE;
			std::uint8_t restoredAlpha = 0;
			ok = check(SDL_GetTextureBlendMode(flightImage.get(), &restoredBlend)
				&& SDL_GetTextureAlphaMod(flightImage.get(), &restoredAlpha)
				&& restoredBlend == SDL_BLENDMODE_ADD && restoredAlpha == 73,
				"rotated additive images restore their original blend and alpha state") && ok;
		}
		flightImage.reset();
		grayscaleEngineBase->clearGrayscaleImageCache();
		const std::uint32_t redPixel = 0xFFFF0000;
		auto redImage = grayscaleEngineBase->createImageFromPixelData(
			reinterpret_cast<const std::uint8_t*>(&redPixel),
			1,
			1);
		auto grayscaleTarget = make_shared_image(
			SDL_CreateTexture(
				talkRenderer,
				SDL_PIXELFORMAT_ARGB8888,
				SDL_TEXTUREACCESS_TARGET,
				1,
				1));
		bool grayscaleTargetReady = redImage != nullptr &&
			grayscaleTarget != nullptr &&
			SDL_SetRenderTarget(
				talkRenderer,
				grayscaleTarget.get()) &&
			SDL_SetRenderDrawColor(talkRenderer, 0, 0, 0, 0) &&
			SDL_RenderClear(talkRenderer);
		if (grayscaleTargetReady)
		{
			ColorStyle::drawImage(
				engine,
				redImage,
				0,
				0,
				ColorStyle::Grayscale,
				128);
		}
		auto grayscaleSurface = make_shared_surface(
			grayscaleTargetReady
				? SDL_RenderReadPixels(talkRenderer, nullptr)
				: nullptr);
		std::uint8_t grayscaleRed = 0;
		std::uint8_t grayscaleGreen = 0;
		std::uint8_t grayscaleBlue = 0;
		std::uint8_t grayscaleAlpha = 0;
		const bool grayscalePixelRead = grayscaleSurface != nullptr &&
			SDL_ReadSurfacePixel(
				grayscaleSurface.get(),
				0,
				0,
				&grayscaleRed,
				&grayscaleGreen,
				&grayscaleBlue,
				&grayscaleAlpha);
		ok = check(
			grayscalePixelRead &&
				grayscaleRed == grayscaleGreen &&
				grayscaleGreen == grayscaleBlue &&
				grayscaleAlpha >= 127 &&
				grayscaleAlpha <= 128,
			"grayscale rendering removes hue while preserving the translucent player overlay alpha") &&
			ok;
		auto cachedGrayscaleImage =
			engine->getGrayscaleImage(redImage);
		std::uint8_t cachedAlpha = 0;
		std::uint8_t cachedRed = 0;
		std::uint8_t cachedGreen = 0;
		std::uint8_t cachedBlue = 0;
		const bool cachedModulationRestored =
			cachedGrayscaleImage != nullptr &&
			SDL_GetTextureAlphaMod(
				cachedGrayscaleImage.get(),
				&cachedAlpha) &&
			SDL_GetTextureColorMod(
				cachedGrayscaleImage.get(),
				&cachedRed,
				&cachedGreen,
				&cachedBlue);
		ok = check(
			cachedModulationRestored &&
				cachedAlpha == 255 &&
				cachedRed == 255 &&
				cachedGreen == 255 &&
				cachedBlue == 255,
			"grayscale rendering restores cached texture modulation after the translucent overlay") &&
			ok;
		std::vector<_shared_image> temporaryGrayscaleSources;
		std::vector<std::weak_ptr<Image_t>> temporaryGrayscaleImages;
		bool grayscaleLifetimeFixtureReady = true;
		for (int index = 0; index < 64; ++index)
		{
			auto source = grayscaleEngineBase->createImageFromPixelData(
				reinterpret_cast<const std::uint8_t*>(&redPixel), 1, 1);
			auto grayscale = engine->getGrayscaleImage(source);
			grayscaleLifetimeFixtureReady =
				grayscaleLifetimeFixtureReady && source != nullptr && grayscale != nullptr;
			temporaryGrayscaleSources.push_back(source);
			temporaryGrayscaleImages.push_back(grayscale);
		}
		ok = check(grayscaleLifetimeFixtureReady,
			"grayscale lifetime fixture creates every source and cached texture") && ok;
		temporaryGrayscaleSources.clear();
		// No grayscale lookup is needed for a normal frame to reclaim the
		// textures left behind when a scene releases its source images.
		engine->frameBegin();
		ok = check(std::all_of(
			temporaryGrayscaleImages.begin(), temporaryGrayscaleImages.end(),
			[](const std::weak_ptr<Image_t>& image) { return image.expired(); }) &&
			grayscaleEngineBase->grayscaleImageCache.size() == 1,
			"a normal frame releases all grayscale textures whose sources were freed") && ok;
		ok = check(cachedGrayscaleImage != nullptr &&
			engine->getGrayscaleImage(redImage) == cachedGrayscaleImage,
			"grayscale collection preserves the cached texture of a live source") && ok;
		std::weak_ptr<Image_t> releasedGrayscaleImage = cachedGrayscaleImage;
		cachedGrayscaleImage.reset();
		redImage.reset();
		engine->frameBegin();
		ok = check(releasedGrayscaleImage.expired() &&
			grayscaleEngineBase->grayscaleImageCache.empty(),
			"a later frame also releases the last grayscale texture without another grayscale draw") && ok;
		ok = check(
			SDL_SetRenderTarget(
				talkRenderer,
				originalRenderTarget.get()),
			"grayscale fixture restores the original render target") &&
			ok;
		cachedGrayscaleImage.reset();
		grayscaleSurface.reset();
		grayscaleEngineBase->clearGrayscaleImageCache();
		redImage.reset();
		grayscaleTarget.reset();

		EngineBase::multiThreadedMode.store(true);
		bool beganLockedTalk = engine->beginDrawTalk(8, 8);
		ok = check(beganLockedTalk,
			"valid talk drawing can begin after an invalid-size failure") && ok;
		if (beganLockedTalk)
		{
			ok = check(!engine->beginDrawTalk(8, 8),
				"repeated talk begin is rejected without relocking") && ok;
			bool crossThreadBegin = true;
			_shared_image crossThreadEnd;
			std::thread competingTalkThread([&]()
			{
				crossThreadBegin = engine->beginDrawTalk(8, 8);
				crossThreadEnd = engine->endDrawTalk();
			});
			competingTalkThread.join();
			ok = check(!crossThreadBegin && crossThreadEnd == nullptr,
				"talk drawing rejects begin/end from a competing thread") && ok;
			EngineBase::multiThreadedMode.store(false);
			auto lockedTalkImage = engine->endDrawTalk();
			ok = check(lockedTalkImage != nullptr,
				"talk end succeeds after the threading mode is disabled") && ok;
			ok = check(engine->endDrawTalk() == nullptr,
				"repeated talk end is rejected without unlocking again") && ok;
			lockedTalkImage.reset();
		}
		bool lockedBeginReleasedOriginalLock = EngineBase::_mutex.try_lock();
		if (lockedBeginReleasedOriginalLock)
		{
			EngineBase::_mutex.unlock();
		}
		ok = check(lockedBeginReleasedOriginalLock,
			"talk end releases a lock held by begin even after mode is disabled") && ok;

		EngineBase::multiThreadedMode.store(false);
		bool beganUnlockedTalk = engine->beginDrawTalk(8, 8);
		ok = check(beganUnlockedTalk,
			"talk drawing can begin without the global lock") && ok;
		if (beganUnlockedTalk)
		{
			EngineBase::multiThreadedMode.store(true);
			auto unlockedTalkImage = engine->endDrawTalk();
			ok = check(unlockedTalkImage != nullptr,
				"talk end does not unlock solely because the mode became enabled") && ok;
			unlockedTalkImage.reset();
		}
		bool unlockedBeginLeftMutexUsable = EngineBase::_mutex.try_lock();
		if (unlockedBeginLeftMutexUsable)
		{
			EngineBase::_mutex.unlock();
		}
		ok = check(unlockedBeginLeftMutexUsable,
			"mode switching preserves mutex usability for an unlocked begin") && ok;

		EngineBase* engineBase = static_cast<EngineBase*>(engine);
		EngineBase::multiThreadedMode.store(false);
		bool beganReusableTalk = engine->beginDrawTalk(4, 4);
		if (beganReusableTalk)
		{
			engine->fillRect(0, 0, 1, 1, 255, 0, 0, 255);
		}
		auto reusableTalkImage = beganReusableTalk
			? engine->endDrawTalk()
			: nullptr;
		bool beganTalkAppend = reusableTalkImage != nullptr &&
			engine->beginDrawTalk(reusableTalkImage);
		if (beganTalkAppend)
		{
			engine->fillRect(1, 0, 1, 1, 0, 255, 0, 255);
		}
		auto appendedTalkImage = beganTalkAppend
			? engine->endDrawTalk()
			: nullptr;
		const bool reusableTalkTargetBound =
			appendedTalkImage != nullptr &&
			SDL_SetRenderTarget(
				talkRenderer,
				appendedTalkImage.get());
		auto reusableTalkSurface = make_shared_surface(
			reusableTalkTargetBound
				? SDL_RenderReadPixels(talkRenderer, nullptr)
				: nullptr);
		const bool reusableTalkTargetRestored =
			SDL_SetRenderTarget(
				talkRenderer,
				originalRenderTarget.get());
		std::uint8_t firstRed = 0;
		std::uint8_t firstGreen = 0;
		std::uint8_t secondRed = 0;
		std::uint8_t secondGreen = 0;
		const bool readReusableTalkPixels =
			reusableTalkSurface != nullptr &&
			SDL_ReadSurfacePixel(
				reusableTalkSurface.get(),
				0,
				0,
				&firstRed,
				&firstGreen,
				nullptr,
				nullptr) &&
			SDL_ReadSurfacePixel(
				reusableTalkSurface.get(),
				1,
				0,
				&secondRed,
				&secondGreen,
				nullptr,
				nullptr);
		ok = check(
			beganReusableTalk &&
			beganTalkAppend &&
			appendedTalkImage != nullptr &&
			appendedTalkImage.get() == reusableTalkImage.get() &&
			reusableTalkTargetRestored &&
			readReusableTalkPixels &&
			firstRed == 255 && firstGreen == 0 &&
			secondRed == 0 && secondGreen == 255,
			"talk drawing appends to the same render target without losing earlier pixels") &&
			ok;
		reusableTalkSurface.reset();
		appendedTalkImage.reset();
		reusableTalkImage.reset();

		const bool initializedSdlThreadIdentity =
			SDL_Init(0) && SDL_IsMainThread();
		const int previousTtfInitCount = TTF_WasInit();
		const bool initializedTtfForFontCache =
			initializedSdlThreadIdentity &&
			(previousTtfInitCount > 0 || TTF_Init());
		const std::filesystem::path fontPath =
			std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
			"assets" / "engine" / "font" / "font.ttf";
		engine->setFontName(fontPath.string());
		_shared_image workerThreadText;
		std::promise<void> workerTextReturnedPromise;
		auto workerTextReturned = workerTextReturnedPromise.get_future();
		EngineBase::multiThreadedMode.store(true);
		EngineBase::_mutex.lock();
		std::thread workerTextThread([&]()
		{
			workerThreadText =
				engine->createText("worker", 16, 0xFFFFFFFF);
			workerTextReturnedPromise.set_value();
		});
		const bool workerTextReturnedWhileLocked =
			workerTextReturned.wait_for(std::chrono::seconds(1)) ==
			std::future_status::ready;
		EngineBase::_mutex.unlock();
		workerTextThread.join();
		ok = check(
			workerTextReturnedWhileLocked &&
			workerThreadText == nullptr &&
			engineBase->fontCache.count(16) == 0,
			"worker-thread text rendering is rejected before waiting for the global mutex or touching the font cache") &&
			ok;
		EngineBase::multiThreadedMode.store(false);
		auto mainThreadText = initializedTtfForFontCache
			? engine->createText("main", 16, 0xFFFFFFFF)
			: nullptr;
		ok = check(
			mainThreadText != nullptr &&
			engineBase->fontCache.count(16) == 1,
			"main-thread text rendering can populate the font cache") && ok;
		CachedTextTexture cachedTextTexture;
		auto firstTextTexture = initializedTtfForFontCache
			? cachedTextTexture.get(engine, "cached", 16, 0xFFFFFFFF)
			: nullptr;
		auto reusedTextTexture = firstTextTexture != nullptr
			? cachedTextTexture.get(engine, "cached", 16, 0xFFFFFFFF)
			: nullptr;
		auto changedTextTexture = reusedTextTexture != nullptr
			? cachedTextTexture.get(engine, "changed", 16, 0xFFFFFFFF)
			: nullptr;
		auto changedSizeTexture = changedTextTexture != nullptr
			? cachedTextTexture.get(engine, "changed", 14, 0xFFFFFFFF)
			: nullptr;
		auto changedColorTexture = changedSizeTexture != nullptr
			? cachedTextTexture.get(engine, "changed", 14, 0xFFFFCC88)
			: nullptr;
		cachedTextTexture.clear();
		auto clearedTextTexture = changedColorTexture != nullptr
			? cachedTextTexture.get(engine, "changed", 14, 0xFFFFCC88)
			: nullptr;
		ok = check(
			firstTextTexture != nullptr &&
			reusedTextTexture.get() == firstTextTexture.get() &&
			changedTextTexture != nullptr &&
			changedTextTexture.get() != reusedTextTexture.get() &&
			changedSizeTexture != nullptr &&
			changedSizeTexture.get() != changedTextTexture.get() &&
			changedColorTexture != nullptr &&
			changedColorTexture.get() != changedSizeTexture.get() &&
			clearedTextTexture != nullptr &&
			clearedTextTexture.get() != changedColorTexture.get(),
			"component text textures are reused until text, size, color, or layout invalidation changes") && ok;
		auto firstCachedText = initializedTtfForFontCache
			? engine->createText("A", 12, 0xFFFFFFFF)
			: nullptr;
		TTF_Font* cachedTwelvePointFont =
			engineBase->fontCache.count(12) == 1
				? engineBase->fontCache.at(12)
				: nullptr;
		auto secondCachedText = firstCachedText != nullptr
			? engine->createText("B", 12, 0xFFFFFFFF)
			: nullptr;
		auto cachedDifferentSizeText = secondCachedText != nullptr
			? engine->createText("C", 14, 0xFFFFFFFF)
			: nullptr;
		ok = check(
			firstCachedText != nullptr &&
			secondCachedText != nullptr &&
			cachedDifferentSizeText != nullptr &&
			engineBase->fontCache.size() == 3 &&
			engineBase->fontCache.at(12) == cachedTwelvePointFont,
			"text rendering reuses one cached font per point size") && ok;
		engine->setFontName("");
		ok = check(engineBase->fontCache.empty(),
			"changing the font source releases cached fonts") && ok;
		cachedDifferentSizeText.reset();
		secondCachedText.reset();
		firstCachedText.reset();
		clearedTextTexture.reset();
		changedColorTexture.reset();
		changedSizeTexture.reset();
		changedTextTexture.reset();
		reusedTextTexture.reset();
		firstTextTexture.reset();
		mainThreadText.reset();
		if (previousTtfInitCount == 0 && initializedTtfForFontCache)
		{
			TTF_Quit();
		}

		const int renderSessionPreviousWidth =
			engineBase->width;
		const int renderSessionPreviousHeight =
			engineBase->height;
		engineBase->width = 16;
		engineBase->height = 16;
		EngineBase::multiThreadedMode.store(false);
		engine->resetApplicationQuitRequest();

		bool beganSuspendedTalk =
			engine->beginDrawTalk(8, 8);
		ok = check(
			beganSuspendedTalk &&
				!engine->beginDrawTalk(8, 8) &&
				!engine->beginSaveScreen() &&
				engine->endSaveScreen() == nullptr &&
				SDL_GetRenderTarget(talkRenderer) !=
					originalRenderTarget.get(),
			"an active talk session rejects reentry, cross-kind begin, and a mismatched end") &&
			ok;
		const bool sessionBackgroundState =
			EngineBase::isBackGround.exchange(true);
		auto suspendedTalkImage =
			engine->endDrawTalk();
		ok = check(
			suspendedTalkImage == nullptr &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"talk end restores the original target after background closes new render admission") &&
			ok;
		EngineBase::isBackGround.store(
			sessionBackgroundState);

		bool beganRecoveredTalk =
			engine->beginDrawTalk(8, 8);
		auto recoveredTalkImage =
			beganRecoveredTalk
				? engine->endDrawTalk()
				: nullptr;
		ok = check(
			beganRecoveredTalk &&
				recoveredTalkImage != nullptr &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"a completed suspended talk session permits a later foreground session") &&
			ok;

		bool beganTerminatingSave =
			engine->beginSaveScreen();
		ok = check(
			beganTerminatingSave &&
				!engine->beginSaveScreen() &&
				!engine->beginDrawTalk(8, 8) &&
				engine->endDrawTalk() == nullptr &&
				SDL_GetRenderTarget(talkRenderer) !=
					originalRenderTarget.get(),
			"an active save-screen session rejects reentry, cross-kind begin, and a mismatched end") &&
			ok;
		engine->requestApplicationQuit();
		auto terminatingSaveImage =
			engine->endSaveScreen();
		ok = check(
			terminatingSaveImage == nullptr &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"save-screen end restores the original target after termination closes new render admission") &&
			ok;
		engine->resetApplicationQuitRequest();
		bool beganRecoveredSave =
			engine->beginSaveScreen();
		auto recoveredSaveImage =
			beganRecoveredSave
				? engine->endSaveScreen()
				: nullptr;
		ok = check(
			beganRecoveredSave &&
				recoveredSaveImage != nullptr &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"a completed terminating save-screen session permits a later active session") &&
			ok;

		auto renderSessionPreviousLogicalScreen =
			engine->realScreen;
		const bool renderSessionPreviousPendingResize =
			engine->pendingLogicalScreenTextureResize;
		engine->realScreen = make_shared_image(
			SDL_CreateTexture(
				talkRenderer,
				SDL_PIXELFORMAT_ARGB8888,
				SDL_TEXTUREACCESS_TARGET,
				16,
				16));
		SDL_Texture* sessionLogicalScreen =
			engine->realScreen.get();
		const bool sessionLogicalScreenBound =
			sessionLogicalScreen != nullptr &&
			SDL_SetRenderTarget(
				talkRenderer,
				sessionLogicalScreen);
		bool beganResizeSave =
			sessionLogicalScreenBound &&
			engine->beginSaveScreen();
		bool resizeDeferredDuringSession =
			beganResizeSave &&
			engine->resizeLogicalScreen(
				800,
				600,
				false);
		ok = check(
			resizeDeferredDuringSession &&
				engine->pendingLogicalScreenTextureResize &&
				engine->realScreen.get() ==
					sessionLogicalScreen &&
				SDL_GetRenderTarget(talkRenderer) !=
					sessionLogicalScreen,
			"logical-screen recreation remains deferred while a persistent render-target session owns the old screen as its restore target") &&
			ok;
		auto resizeSaveImage =
			beganResizeSave
				? engine->endSaveScreen()
				: nullptr;
		ok = check(
			resizeSaveImage != nullptr &&
				SDL_GetRenderTarget(talkRenderer) ==
					sessionLogicalScreen,
			"ending a resized save-screen session restores the still-owned logical screen") &&
			ok;
		const bool recreatedAfterSession =
			engine->recreateLogicalScreenTexture();
		ok = check(
			recreatedAfterSession &&
				engine->realScreen.get() !=
					sessionLogicalScreen,
			"the deferred logical-screen recreation completes after the persistent session ends") &&
			ok;
		auto rebuiltSessionLogicalScreen =
			engine->realScreen;
		SDL_SetRenderTarget(
			talkRenderer,
			originalRenderTarget.get());
		engine->realScreen =
			renderSessionPreviousLogicalScreen;
		rebuiltSessionLogicalScreen.reset();
		engine->pendingLogicalScreenTextureResize =
			renderSessionPreviousPendingResize;
		engineBase->width = 16;
		engineBase->height = 16;

		const bool closedBeginBackgroundState =
			EngineBase::isBackGround.exchange(true);
		ok = check(
			!engine->beginDrawTalk(8, 8) &&
				!engine->beginSaveScreen() &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"a closed render gate rejects new target sessions without changing the current target") &&
			ok;
		EngineBase::isBackGround.store(
			closedBeginBackgroundState);

		auto acceptedOperationTarget =
			make_shared_image(
				SDL_CreateTexture(
					talkRenderer,
					SDL_PIXELFORMAT_ARGB8888,
					SDL_TEXTUREACCESS_TARGET,
					4,
					4));
		const bool acceptedOperationBound =
			acceptedOperationTarget != nullptr &&
			engine->setSharedImageAsRenderTarget(
				acceptedOperationTarget);
		const bool acceptedOperationBackgroundState =
			EngineBase::isBackGround.exchange(true);
		const bool acceptedOperationRestored =
			acceptedOperationBound &&
			engine->
				restoreImageRenderTargetAfterAcceptedOperation(
					originalRenderTarget.get(),
					acceptedOperationTarget);
		ok = check(
			acceptedOperationRestored &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"an accepted function-local target operation can restore its original target after lifecycle admission closes") &&
			ok;
		EngineBase::isBackGround.store(
			acceptedOperationBackgroundState);

		auto renderTargetProbe = make_shared_image(
			SDL_CreateTexture(
				talkRenderer,
				SDL_PIXELFORMAT_ARGB8888,
				SDL_TEXTUREACCESS_TARGET,
				4,
				4));
		const bool probeBound =
			renderTargetProbe != nullptr &&
			SDL_SetRenderTarget(
				talkRenderer,
				renderTargetProbe.get());
		const bool originalTargetRestored =
			probeBound &&
			SDL_SetRenderTarget(
				talkRenderer,
				originalRenderTarget.get());
		renderTargetProbe.reset();
		ok = check(
			probeBound &&
				originalTargetRestored &&
				SDL_GetRenderTarget(talkRenderer) ==
					originalRenderTarget.get(),
			"renderer target remains usable after suspended and terminating sessions release their temporary textures") &&
			ok;

		engineBase->width =
			renderSessionPreviousWidth;
		engineBase->height =
			renderSessionPreviousHeight;
		const int previousLogicalWidth = engineBase->width;
		const int previousLogicalHeight = engineBase->height;
		const bool previousPendingTextureResize = engine->pendingLogicalScreenTextureResize;
		auto previousLogicalScreen = engine->realScreen;
		const bool previousBackgroundState = EngineBase::isBackGround.exchange(true);
		SDL_Texture* backgroundTarget = SDL_GetRenderTarget(talkRenderer);
		bool backgroundResizeAccepted = engine->resizeLogicalScreen(12, 10, false);
		ok = check(backgroundResizeAccepted && engineBase->width == 640 && engineBase->height == 480,
			"logical resize clamps both dimensions to the 640x480 minimum") && ok;
		ok = check(engine->pendingLogicalScreenTextureResize,
			"background logical resize is recorded for foreground texture recreation") && ok;
		ok = check(engine->realScreen == previousLogicalScreen &&
			SDL_GetRenderTarget(talkRenderer) == backgroundTarget,
			"background logical resize does not call the renderer or replace its target") && ok;
		engineBase->currentFrameReady.store(true);
		engine->frameBegin();
		ok = check(!engine->isFrameReady(),
			"a background frame is not exposed to loading or element draw callers") && ok;

		EngineBase::isBackGround.store(false);
		engine->pendingLogicalScreenTextureResize = !engine->recreateLogicalScreenTexture();
		ok = check(!engine->pendingLogicalScreenTextureResize && engine->realScreen != nullptr,
			"foreground restoration recreates a deferred logical screen texture") && ok;
		SDL_ScaleMode logicalScreenScaleMode = SDL_SCALEMODE_INVALID;
		bool queriedLogicalScreenScaleMode = engine->realScreen != nullptr
			&& SDL_GetTextureScaleMode(engine->realScreen.get(), &logicalScreenScaleMode);
#if SDL_VERSION_ATLEAST(3, 4, 0)
		constexpr SDL_ScaleMode ExpectedLogicalScreenScaleMode = SDL_SCALEMODE_PIXELART;
#else
		constexpr SDL_ScaleMode ExpectedLogicalScreenScaleMode = SDL_SCALEMODE_NEAREST;
#endif
		ok = check(queriedLogicalScreenScaleMode
			&& logicalScreenScaleMode == ExpectedLogicalScreenScaleMode,
			"logical screen uses the highest-quality available pixel-art scale mode") && ok;
		engine->realScreen = previousLogicalScreen;
		engineBase->width = previousLogicalWidth;
		engineBase->height = previousLogicalHeight;
		engine->pendingLogicalScreenTextureResize = previousPendingTextureResize;
		EngineBase::isBackGround.store(previousBackgroundState);

		SDL_SetRenderTarget(talkRenderer, nullptr);
		originalRenderTarget.reset();
		EngineBase::renderer.store(previousRenderer);
		SDL_DestroyRenderer(talkRenderer);
	}
	if (talkSurface != nullptr)
	{
		SDL_DestroySurface(talkSurface);
	}
	EngineBase::multiThreadedMode.store(previousMultiThreadedMode);

	VideoStruct unsortedVideo;
	unsortedVideo.videoImage = { { nullptr, 30.0f }, { nullptr, 10.0f }, { nullptr, 20.0f } };
	engine->rearrangeVideoFrame(&unsortedVideo);
	ok = check(unsortedVideo.videoImage[0].t == 10.0f &&
		unsortedVideo.videoImage[1].t == 20.0f &&
		unsortedVideo.videoImage[2].t == 30.0f,
		"video frame rearrangement terminates and preserves sorted frame records") && ok;

	AVCodecContext* codecContext = avcodec_alloc_context3(nullptr);
	AVFrame* audioFrame = av_frame_alloc();
	ok = check(codecContext != nullptr && audioFrame != nullptr,
		"FFmpeg audio conversion fixture allocates") && ok;
	if (codecContext != nullptr && audioFrame != nullptr)
	{
		constexpr int SampleCount = 100000;
		codecContext->sample_rate = 44100;
		codecContext->sample_fmt = AV_SAMPLE_FMT_S16;
		audioFrame->format = AV_SAMPLE_FMT_S16;
		audioFrame->sample_rate = 44100;
		audioFrame->nb_samples = SampleCount;
#if defined(USE_FFMPEG4)
		codecContext->channels = 2;
		codecContext->channel_layout = AV_CH_LAYOUT_STEREO;
		audioFrame->channels = 2;
		audioFrame->channel_layout = AV_CH_LAYOUT_STEREO;
#else
		av_channel_layout_default(&codecContext->ch_layout, 2);
		av_channel_layout_default(&audioFrame->ch_layout, 2);
#endif
		int frameBufferResult = av_frame_get_buffer(audioFrame, 0);
		ok = check(frameBufferResult >= 0, "FFmpeg audio conversion fixture has sample storage") && ok;
		if (frameBufferResult >= 0)
		{
			std::vector<uint8_t> convertedAudio;
			int convertedLength = Engine::getInstance()->convert(codecContext, audioFrame,
				AV_SAMPLE_FMT_S16, 44100, 2, convertedAudio);
			ok = check(convertedLength == SampleCount * 2 * 2 &&
				convertedAudio.size() == static_cast<size_t>(convertedLength) &&
				convertedAudio.size() > 192000,
				"audio conversion safely grows beyond the removed fixed 192000-byte buffer") && ok;
			audioFrame->nb_samples = VideoStruct::MaxAudioFrameSamples + 1;
			convertedLength = Engine::getInstance()->convert(codecContext, audioFrame,
				AV_SAMPLE_FMT_S16, 44100, 2, convertedAudio);
			ok = check(convertedLength < 0 && convertedAudio.empty(),
				"oversized decoded audio frame is rejected before allocation or copy") && ok;
			av_frame_unref(audioFrame);
			audioFrame->format = AV_SAMPLE_FMT_S16;
			audioFrame->sample_rate = 44100;
			audioFrame->nb_samples = 128;
#if defined(USE_FFMPEG4)
			codecContext->channels = 1;
			codecContext->channel_layout = AV_CH_LAYOUT_MONO;
			audioFrame->channels = 1;
			audioFrame->channel_layout = AV_CH_LAYOUT_MONO;
#else
			av_channel_layout_uninit(&codecContext->ch_layout);
			av_channel_layout_default(&codecContext->ch_layout, 1);
			av_channel_layout_default(&audioFrame->ch_layout, 1);
#endif
			const int monoAllocated = av_frame_get_buffer(audioFrame, 0);
			ok = check(monoAllocated >= 0, "mono video audio fixture allocates") && ok;
			if (monoAllocated >= 0)
			{
				std::fill_n(reinterpret_cast<int16_t*>(audioFrame->data[0]), 128, 1000);
				convertedLength = engine->convert(codecContext, audioFrame,
					AV_SAMPLE_FMT_S16, 44100, 2, convertedAudio);
				ok = check(convertedLength == 128 * 2 * sizeof(int16_t),
					"mono video audio converts to stereo without losing its duration") && ok;
				if (convertedLength == 128 * 2 * sizeof(int16_t))
				{
					int16_t channels[2] = {};
					std::memcpy(channels, convertedAudio.data(), sizeof(channels));
					ok = check(channels[0] > 0 && channels[0] == channels[1],
						"mono video audio reaches both output channels") && ok;
				}
			}
		}
	}
	av_frame_free(&audioFrame);
	avcodec_free_context(&codecContext);

	namespace fs = std::filesystem;
	fs::path repositoryRoot = fs::path(__FILE__).parent_path().parent_path().parent_path();
	fs::path realPackRoot = repositoryRoot / "assets" / "jxqy2";
	fs::path delayedVideoPath = realPackRoot / "video" / "begin.avi";
	if (fs::exists(delayedVideoPath))
	{
		SDL_Surface* videoSurface = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_ARGB8888);
		SDL_Renderer* videoRenderer = videoSurface ? SDL_CreateSoftwareRenderer(videoSurface) : nullptr;
		ok = check(videoRenderer != nullptr, "real video fixture creates a renderer") && ok;
		SDL_Renderer* previousRenderer = EngineBase::renderer.exchange(videoRenderer);
		File::setActiveResourceRoot(realPackRoot.string());
		File::setResourceFallbackRoots({});
		_video delayedVideo = Engine::getInstance()->loadVideo("video/begin.avi");
		ok = check(delayedVideo != nullptr, "real H.264 video opens through runtime loader") && ok;
		if (delayedVideo != nullptr)
		{
			int decodeCalls = 0;
			bool resumedPendingFrame = false;
			while (!delayedVideo->videoStream.decodeEnd && decodeCalls < 2000)
			{
				if (delayedVideo->videoFramePending)
				{
					const auto decodedCount = delayedVideo->decodedVideoFrameCount;
					engine->decodeNextVideo(delayedVideo);
					ok = check(delayedVideo->videoFramePending &&
						delayedVideo->decodedVideoFrameCount == decodedCount,
						"full real-video queue retries the same frame without decoding ahead") && ok;
					delayedVideo->videoImage.clear();
					resumedPendingFrame = true;
				}
				Engine::getInstance()->decodeNextVideo(delayedVideo);
				decodeCalls++;
			}
			ok = check(delayedVideo->videoStream.decodeEnd && decodeCalls < 2000 && resumedPendingFrame,
				"real H.264 video reaches decoder EOF") && ok;
			ok = check(delayedVideo->decodedVideoFrameCount > 0 &&
				delayedVideo->drainedVideoFrameCount > 0,
				"runtime drains delayed H.264 tail frames") && ok;
			ok = check(delayedVideo->firstDecodedVideoTime >= 0.0f &&
				delayedVideo->lastDecodedVideoTime >= delayedVideo->firstDecodedVideoTime,
				"runtime normalizes best-effort frame timestamps to a monotonic media timeline") && ok;
			engine->resetVideo(delayedVideo);
			ok = check(!delayedVideo->videoFramePending && !delayedVideo->videoDecoderFlushed &&
				!delayedVideo->videoOutputFailed && delayedVideo->videoImage.empty(),
				"reset clears pending video and decoder drain state for replay") && ok;
			engine->runVideo(delayedVideo);
			ok = check(delayedVideo->running && !delayedVideo->stopped &&
				!delayedVideo->videoImage.empty(), "video restarts after decoder EOF") && ok;
			engine->pauseVideo(delayedVideo);
			const auto pausedDecodedCount = delayedVideo->decodedVideoFrameCount;
			const float pausedTime = engine->getVideoTime(delayedVideo);
			SDL_Delay(20);
			engine->updateVideo(delayedVideo);
			ok = check(delayedVideo->decodedVideoFrameCount == pausedDecodedCount &&
				engine->getVideoTime(delayedVideo) == pausedTime,
				"pausing real playback freezes the clock and video decoding") && ok;
			engine->resumeVideo(delayedVideo);
			SDL_Delay(20);
			ok = check(engine->getVideoTime(delayedVideo) > pausedTime,
				"resuming real playback advances the same media clock") && ok;
			Engine::getInstance()->freeVideo(delayedVideo);
		}
		EngineBase::renderer.store(previousRenderer);
		SDL_DestroyRenderer(videoRenderer);
		SDL_DestroySurface(videoSurface);
	}
	return ok;
}
