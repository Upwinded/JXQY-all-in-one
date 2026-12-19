#include "../../GameplayAutomation/GameplayAutomationSession.h"
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES 
#endif
#include <cmath>
#include "../../Engine/Engine.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <optional>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "Map.h"
#include "TileGeometry.h"
#include "../../File/Utf8.h"
#include "../../Types/MapTranslucency.h"
#include "ProjectedMovement.h"
#include "ColorStyle.h"
#include "../../Image/ImageAnimationPlayback.h"
#include "../GameManager/GameManager.h"
#include "../Config/Config.h"

// 定义节点结构体
struct MapNode
{
public:
	Point pos;
	float g;
	float h;
	float f;
	float priorityScore;
	float directionBias;
	int firstDir;
	MapNode* parent;

	MapNode(Point p, float g_val, float h_val, MapNode* par, int firstDirection = -1, float bias = 0.0f)
		: pos(p), g(g_val), h(h_val), f(g_val + h_val), priorityScore(g_val + h_val + bias * 0.001f), directionBias(bias), firstDir(firstDirection), parent(par)
	{
	}

	bool operator>(const MapNode& other) const
	{
		return f > other.f;
	}
	bool operator<(const MapNode& other) const
	{
		return f < other.f;
	}
	bool operator==(const MapNode& other) const
	{
		return f == other.f;
	}

	class Compare
	{
	public:
		bool operator()(MapNode* node1, MapNode* node2)
		{
			if (node1->priorityScore != node2->priorityScore)
			{
				return node1->priorityScore > node2->priorityScore;
			}
			if (node1->directionBias != node2->directionBias)
			{
				return node1->directionBias > node2->directionBias;
			}
			if (node1->h != node2->h)
			{
				return node1->h > node2->h;
			}
			return node1->g > node2->g;
		}
	};
};

static int getDirectionDistance8(int dir1, int dir2)
{
	int delta = std::abs(TileGeometry::normalizeDirection(dir1) - TileGeometry::normalizeDirection(dir2));
	return std::min(delta, 8 - delta);
}

static void drawFeatheredThumbnail(Engine* engine, const _shared_image& source,
	const Rect& sourceRect, int sourceWidth, int sourceHeight,
	int thumbnailWidth, int thumbnailHeight, float sourceScaleX, float sourceScaleY)
{
	if (engine == nullptr || source == nullptr || sourceWidth <= 0 || sourceHeight <= 0
		|| thumbnailWidth <= 0 || thumbnailHeight <= 0)
	{
		return;
	}

	const float feather = static_cast<float>(std::min({
		MapThumbnailStyle::FeatherPixels,
		thumbnailWidth / 2,
		thumbnailHeight / 2,
	}));
	const std::array<float, 4> positionsX = {
		0.0f,
		feather,
		static_cast<float>(thumbnailWidth) - feather,
		static_cast<float>(thumbnailWidth),
	};
	const std::array<float, 4> positionsY = {
		0.0f,
		feather,
		static_cast<float>(thumbnailHeight) - feather,
		static_cast<float>(thumbnailHeight),
	};

	std::vector<Vertex> vertices;
	vertices.reserve(16);
	for (int row = 0; row < 4; row++)
	{
		for (int column = 0; column < 4; column++)
		{
			const float x = positionsX[column];
			const float y = positionsY[row];
			const float sourceX = static_cast<float>(sourceRect.x)
				+ x / static_cast<float>(thumbnailWidth) * static_cast<float>(sourceRect.w);
			const float sourceY = static_cast<float>(sourceRect.y)
				+ y / static_cast<float>(thumbnailHeight) * static_cast<float>(sourceRect.h);

			Vertex vertex;
			vertex.position = { x, y };
			vertex.tex_coord = {
				sourceX * sourceScaleX / static_cast<float>(sourceWidth),
				sourceY * sourceScaleY / static_cast<float>(sourceHeight),
			};
			const bool atOuterEdge = row == 0 || row == 3 || column == 0 || column == 3;
			vertex.color = { 1.0f, 1.0f, 1.0f, atOuterEdge ? 0.0f : 1.0f };
			vertices.push_back(vertex);
		}
	}

	std::vector<int> indices;
	indices.reserve(54);
	for (int row = 0; row < 3; row++)
	{
		for (int column = 0; column < 3; column++)
		{
			const int topLeft = row * 4 + column;
			const int topRight = topLeft + 1;
			const int bottomLeft = topLeft + 4;
			const int bottomRight = bottomLeft + 1;
			indices.insert(indices.end(), {
				topLeft, topRight, bottomRight,
				topLeft, bottomRight, bottomLeft,
			});
		}
	}

	SDL_SetTextureBlendMode(source.get(), SDL_BLENDMODE_BLEND);
	engine->drawGeometry(source, vertices, indices);
}

static std::string toLowerAsciiPath(std::string value)
{
	for (char& ch : value)
	{
		if (ch >= 'A' && ch <= 'Z')
		{
			ch = static_cast<char>(ch + ('a' - 'A'));
		}
	}
	return value;
}

static bool isMapHeader(const char* head, const char* expected)
{
	return std::memcmp(head, expected, MAP_HEADSTR_LEN) == 0;
}

static int readMapInt32(const char* data)
{
	int value = 0;
	std::memcpy(&value, data, sizeof(value));
	return value;
}

static std::string readFixedMapString(const char* data, size_t capacity)
{
	size_t length = 0;
	while (length < capacity && data[length] != '\0')
	{
		length++;
	}
	return std::string(data, length);
}

static bool readUtf8MapString(const char* data, size_t capacity, std::string& text)
{
	text = readFixedMapString(data, capacity);
	return Utf8::isValid(text);
}

Map::Map()
{
	setPriority(epMap);
	waterEffect.applyPresetParams();
}

Map::~Map()
{
	freeResource();
}

bool Map::load(
	const std::string& fileName,
	const std::function<void()>& beforeMutation,
	const std::function<bool()>& preparationCheckpoint)
{
	GameLog::write("load map file %s\n", fileName.c_str());
	std::unique_ptr<char[]> s;
	int len = 0;
	if (File::readFile(fileName, s, len, MapSafety::MaximumFileBytes)
		&& s != nullptr && len > 0)
	{
		return load(
			s,
			len,
			beforeMutation,
			preparationCheckpoint);
	}
	GameLog::write("map file %s doesn't exist!\n", fileName.c_str());
	return false;
}

bool Map::load(
	std::unique_ptr<char[]>& temp_d,
	int len,
	const std::function<void()>& beforeMutation,
	const std::function<bool()>& preparationCheckpoint)
{
	PreparedLoadCandidate candidate;
	if (!prepareLoadCandidate(
			temp_d,
			len,
			candidate,
			preparationCheckpoint))
	{
		return false;
	}
	return commitPreparedLoadCandidate(
		std::move(candidate),
		beforeMutation,
		preparationCheckpoint);
}

bool Map::validate(const std::string& fileName)
{
	// Save-generation validation is structural only. Reading and decoding map
	// image packages belongs to an actual load preparation, never preflight.
	std::unique_ptr<char[]> sourceData;
	int length = 0;
	PreparedLoadCandidate candidate;
	return File::readFile(
			fileName,
			sourceData,
			length,
			MapSafety::MaximumFileBytes) &&
		sourceData != nullptr &&
		length > 0 &&
		parsePreparedLoadCandidate(
			sourceData,
			length,
		candidate,
		{},
		{},
		false);
}

bool Map::validate(
	std::unique_ptr<char[]>& data,
	int length)
{
	// Keep in-memory validation parse-only for the same reason as file-backed
	// validation above.
	PreparedLoadCandidate candidate;
	return parsePreparedLoadCandidate(
		data,
		length,
		candidate,
		{},
		{},
		false);
}

bool Map::prepareLoadCandidate(
	const std::string& fileName,
	PreparedLoadCandidate& candidate,
	const std::function<bool()>& preparationCheckpoint,
	const std::string& fallbackMpcFolder)
{
	candidate.parsedData.reset();
	candidate.preparedMapMpc.reset();
	candidate.mapMpcPrepared = false;
	std::unique_ptr<char[]> sourceData;
	int length = 0;
	return File::readFile(
			fileName,
			sourceData,
			length,
			MapSafety::MaximumFileBytes) &&
		sourceData != nullptr &&
		length > 0 &&
		prepareLoadCandidate(
			sourceData,
			length,
			candidate,
			preparationCheckpoint,
			fallbackMpcFolder);
}

bool Map::prepareLoadCandidate(
	std::unique_ptr<char[]>& sourceData,
	int length,
	PreparedLoadCandidate& candidate,
	const std::function<bool()>& preparationCheckpoint,
	const std::string& fallbackMpcFolder)
{
	candidate.parsedData.reset();
	candidate.preparedMapMpc.reset();
	candidate.mapMpcPrepared = false;
	return parsePreparedLoadCandidate(
		sourceData,
		length,
		candidate,
		preparationCheckpoint,
		fallbackMpcFolder,
		true);
}

bool Map::commitPreparedLoadCandidate(
	PreparedLoadCandidate candidate,
	const std::function<void()>& beforeMutation,
	const std::function<bool()>& preparationCheckpoint)
{
	if (!candidate.isValid() ||
		engine == nullptr)
	{
		return false;
	}
	if (!engine->isMainThread())
	{
		GameLog::write(
			"Map: prepared map commit must run on the SDL main thread\n");
		return false;
	}

	std::shared_ptr<MapMpc> preparedMapMpc;
	if (candidate.mapMpcPrepared)
	{
		preparedMapMpc = std::move(candidate.preparedMapMpc);
	}
	else
	{
		preparedMapMpc = createMapMpc(
			candidate.parsedData,
			preparationCheckpoint);
	}
	if (preparedMapMpc == nullptr)
	{
		return false;
	}
	if (beforeMutation)
	{
		beforeMutation();
	}
	if (gm != nullptr && gm->map.get() == this)
	{
		const auto clearMovement = [](const std::shared_ptr<NPC>& actor)
		{
			if (!actor) return;
			actor->cancelScriptMovement();
			actor->cancelPlannedMovement();
			actor->cancelExternalDisplacement();
			actor->removeFromDataMap();
		};
		clearMovement(gm->player);
		if (gm->npcManager) for (const auto& actor : gm->npcManager->npcList) clearMovement(actor);
	}
#if defined(JXQY_ENABLE_AUTOMATION_HOOKS)
	GameplayAutomationSession::worldChanged();
#endif
	data = std::move(candidate.parsedData);
	mapMpc = std::move(preparedMapMpc);
	spatialIndex = std::move(candidate.preparedSpatialIndex);
    if (gm != nullptr && gm->map.get() == this && gm->player)
    {
        spatialIndex.registerNPC(gm->player);
        gm->player->synchronizeSpatialFootprint();
    }
	initTime();
	generateThumbnail();
	return true;
}

bool Map::parsePreparedLoadCandidate(
	std::unique_ptr<char[]>& sourceData,
	int length,
	PreparedLoadCandidate& candidate,
	const std::function<bool()>& preparationCheckpoint,
	const std::string& fallbackMpcFolder,
	bool prepareMapImages)
{
	if (sourceData == nullptr ||
		length < MAP_HEAD_LEN ||
		length > MapSafety::MaximumFileBytes)
	{
		return false;
	}

	auto d = sourceData.get();
	auto parsedData = std::make_shared<MapData>();
#define mapReadData(_dst, _len) \
	if ((_len) < 0 || size < (int)(_len)) { return false; } \
	memcpy(_dst, d, _len);\
	d += _len;\
	size -= _len;

	int size = length;
	mapReadData(&parsedData->head, MAP_HEADSTR_LEN);

	if (!isMapHeader(parsedData->head.head, MAP_HEADSTR_V3))
	{
		GameLog::write("unsupported map format: MAP File Ver3.0 is required\n");
		return false;
	}

	mapReadData(parsedData->head.dataNil, MAP_nullptr);
	mapReadData(parsedData->head.path, MAP_PATH);
	mapReadData(&parsedData->head.dataLen, 4);
	mapReadData(&parsedData->head.width, 4);
	mapReadData(&parsedData->head.height, 4);
	mapReadData(&parsedData->head.infoLen, 4);
	mapReadData(&parsedData->head.nameLen, 4);
	mapReadData(parsedData->head.dataNil2, MAP_nullptr_2);

	int headerSize = readMapInt32(parsedData->head.dataNil2);
	int pathLen = readMapInt32(parsedData->head.dataNil2 + 4);
	int flags = readMapInt32(parsedData->head.dataNil2 + 8);
	int mpcCount = readMapInt32(parsedData->head.dataNil2 + 12);
	if (headerSize < MAP_HEAD_LEN ||
		pathLen < 0 ||
		pathLen > MapSafety::MaximumMetadataBytes ||
		static_cast<int64_t>(MAP_HEAD_LEN) + pathLen != headerSize ||
		mpcCount != MAP_MPC_COUNT ||
		(flags & MAP_V3_FLAG_UTF8) == 0)
	{
		return false;
	}
	if (pathLen > 0)
	{
		if (size < pathLen)
		{
			return false;
		}
		if (!readUtf8MapString(d, static_cast<size_t>(pathLen), parsedData->mpcPath))
		{
			return false;
		}
		d += pathLen;
		size -= pathLen;
	}
	else
	{
		if (!readUtf8MapString(parsedData->head.path, MAP_PATH, parsedData->mpcPath))
		{
			return false;
		}
	}
	parsedData->mpcPath = toLowerAsciiPath(std::move(parsedData->mpcPath));

	const int64_t tileCount = static_cast<int64_t>(parsedData->head.width) * parsedData->head.height;
	int64_t tileBytes = (int64_t)sizeof(MapTile) * tileCount;
	int64_t mpcBytes = (int64_t)MAP_MPC_COUNT * parsedData->head.infoLen;
	if (parsedData->head.width <= 0 || parsedData->head.height <= 0 ||
		parsedData->head.width > MapSafety::MaximumDimension ||
		parsedData->head.height > MapSafety::MaximumDimension ||
		tileCount <= 0 || tileCount > MapSafety::MaximumTileCount ||
		parsedData->head.nameLen <= 0 ||
		parsedData->head.nameLen > MapSafety::MaximumMetadataBytes ||
		parsedData->head.infoLen < parsedData->head.nameLen + 16 ||
		parsedData->head.infoLen > MapSafety::MaximumMetadataBytes ||
		tileBytes < 0 ||
		mpcBytes < 0 ||
		mpcBytes + tileBytes > size)
	{
		return false;
	}

	const size_t translucencyBytes = (flags & MapTranslucency::Flag) != 0
		? MapTranslucency::byteCount(static_cast<size_t>(tileCount)) : 0;
	if (translucencyBytes > static_cast<size_t>(size - mpcBytes - tileBytes))
	{
		return false;
	}

	for (size_t i = 0; i < MAP_MPC_COUNT; i++)
	{
		std::vector<char> rawName(static_cast<size_t>(parsedData->head.nameLen));
		mapReadData(rawName.data(), parsedData->head.nameLen);
		std::string utf8Name;
		if (!readUtf8MapString(rawName.data(), rawName.size(), utf8Name))
		{
			return false;
		}
		utf8Name = toLowerAsciiPath(std::move(utf8Name));
		parsedData->mpc.mpc[i].name = std::make_unique<char[]>(utf8Name.size() + 1);
		std::memset(parsedData->mpc.mpc[i].name.get(), 0, utf8Name.size() + 1);
		if (!utf8Name.empty())
		{
			std::memcpy(parsedData->mpc.mpc[i].name.get(), utf8Name.data(), utf8Name.size());
		}
		mapReadData(&parsedData->mpc.mpc[i].index, 4);
		mapReadData(&parsedData->mpc.mpc[i].dynamic, 4);
		mapReadData(&parsedData->mpc.mpc[i].obstacle, 4);
		mapReadData(&parsedData->mpc.mpc[i].nil, 4);
		int reservedLen = parsedData->head.infoLen - parsedData->head.nameLen - 16;
		if (reservedLen < 0 || size < reservedLen)
		{
			return false;
		}
		d += reservedLen;
		size -= reservedLen;
	}

	parsedData->tile.resize(parsedData->head.height);
	for (int i = 0; i < parsedData->head.height; i++)
	{
		parsedData->tile[i].resize(parsedData->head.width);
	}


	for (int i = 0; i < parsedData->head.height; i++)
	{
		if (preparationCheckpoint &&
			!preparationCheckpoint())
		{
			return false;
		}
		for (int j = 0; j < parsedData->head.width; j++)
		{
			for (size_t k = 0; k < MAP_TILE_LAYER; k++)
			{
				mapReadData(&parsedData->tile[i][j].layer[k].frame, 1);
				mapReadData(&parsedData->tile[i][j].layer[k].mpc, 1);
			}
			mapReadData(&parsedData->tile[i][j].obstacle, 1);
			mapReadData(&parsedData->tile[i][j].trap, 1);
			mapReadData(&parsedData->tile[i][j].end[0], 1);
			mapReadData(&parsedData->tile[i][j].end[1], 1);
		}
	}

	if (translucencyBytes != 0)
	{
		const auto* bits = reinterpret_cast<const std::uint8_t*>(d);
		parsedData->translucentTiles.assign(bits, bits + translucencyBytes);
	}

	MapSpatialIndex preparedSpatialIndex;
    preparedSpatialIndex.prepareDimensions(parsedData->head.width, parsedData->head.height);

	std::shared_ptr<MapMpc> preparedMapMpc;
	const bool canPrepareMapMpc =
		prepareMapImages &&
		(!parsedData->mpcPath.empty() ||
			!fallbackMpcFolder.empty());
	if (canPrepareMapMpc)
	{
		preparedMapMpc = prepareMapMpc(
			parsedData,
			fallbackMpcFolder,
			preparationCheckpoint);
		if (preparedMapMpc == nullptr)
		{
			return false;
		}
	}

	candidate.parsedData = std::move(parsedData);
	candidate.preparedSpatialIndex = std::move(preparedSpatialIndex);
	candidate.preparedMapMpc = std::move(preparedMapMpc);
	candidate.mapMpcPrepared = canPrepareMapMpc;
	return true;
#undef mapReadData
}

Point Map::getElementPosition(Point pos, Point cenTile, Point cenScreen, PointEx cenTileOffset)
{
	pos.y -= TILE_HEIGHT / 2;
	return getMousePosition(pos, cenTile, cenScreen, cenTileOffset);
}

Point Map::getMousePosition(Point mouse, Point cenTile, Point cenScreen, PointEx cenTileOffset)
{
	return getMousePositionEx({ static_cast<float>(mouse.x), static_cast<float>(mouse.y) },
		cenTile, cenScreen, cenTileOffset);
}

Point Map::getMousePositionEx(PointEx mouse, Point cenTile, Point cenScreen, PointEx cenTileOffset)
{
	Point point;
	int line = std::abs(cenTile.y % 2);
	cenScreen.x -= (int)round(cenTileOffset.x);
	cenScreen.y -= (int)round(cenTileOffset.y);
	float x = mouse.x - cenScreen.x;
	float y = mouse.y - cenScreen.y;
	float lx = y / TILE_HEIGHT - x / TILE_WIDTH;
	float ly = x / TILE_WIDTH + y / TILE_HEIGHT;
	int px = 0;
	int py = 0;
	if (lx < 0)
	{
		px = (int)lx;
	}
	else
	{
		px = (int)lx + 1;
	}
	if (ly < 0)
	{
		py = (int)ly;
	}
	else
	{
		py = (int)ly + 1;
	}
	point.y = px + py + cenTile.y;
	int line2 = std::abs(point.y % 2);
	if (line == line2)
	{
		point.x = (py - px) / 2 + cenTile.x;
	}
	else
	{
		if (line == 0)
		{
			if (py >= px)
			{
				point.x = (py - px) / 2 + cenTile.x;
			}
			else
			{
				point.x = (py - px) / 2 + cenTile.x - 1;
			}
		}
		else
		{
			if (py >= px)
			{
				point.x = (py - px) / 2 + cenTile.x + 1;
			}
			else
			{
				point.x = (py - px) / 2 + cenTile.x;
			}
		}
	}

	return point;
}

Point Map::getTilePosition(Point tile, Point cenTile, Point cenScreen, PointEx cenTileOffset)
{
	PointEx pointEx = getTilePositionEx(tile, cenTile, cenScreen, cenTileOffset);
	Point point;
	// Round half pixels in one direction so tiles stay adjacent across zero.
	point.x = static_cast<int>(std::clamp<double>(std::floor(static_cast<double>(pointEx.x) + 0.5), INT_MIN, INT_MAX));
	point.y = static_cast<int>(std::clamp<double>(std::floor(static_cast<double>(pointEx.y) + 0.5), INT_MIN, INT_MAX));
	return point;
}

PointEx Map::getTilePositionEx(Point tile, Point cenTile, Point cenScreen, PointEx cenTileOffset)
{
	PointEx point;
	int line = std::abs(cenTile.y % 2);
	float screenX = (float)cenScreen.x - cenTileOffset.x;
	float screenY = (float)cenScreen.y - cenTileOffset.y;
	int line2 = std::abs(tile.y % 2);
	const int64_t x = static_cast<int64_t>(tile.x) - cenTile.x;
	const int64_t y = static_cast<int64_t>(tile.y) - cenTile.y;
	if (line == line2)
	{
		point.x = static_cast<float>(static_cast<double>(x) * TILE_WIDTH + screenX);
		point.y = static_cast<float>(static_cast<double>(y) * TILE_HEIGHT / 2.0 + screenY);
	}
	else
	{
		point.y = static_cast<float>(static_cast<double>(y) * TILE_HEIGHT / 2.0 + screenY);
		if (line == 0)
		{
			point.x = static_cast<float>(static_cast<double>(x) * TILE_WIDTH + TILE_WIDTH / 2.0 + screenX);
		}
		else
		{
			point.x = static_cast<float>(static_cast<double>(x) * TILE_WIDTH - TILE_WIDTH / 2.0 + screenX);
		}
	}
	return point;
}

Point Map::getTileCenter(Point tile, Point cenTile, Point cenScreen, PointEx offset)
{
	Point pos = getTilePosition(tile, cenTile, cenScreen, offset);
	pos.y -= TILE_HEIGHT / 2;
	return pos;
}

//获得距离，从斜45度矫正为平视地图比例的菱形
float Map::getTileDistance(Point from, PointEx fromOffset, Point to, PointEx toOffset)
{
	auto pos = getTilePosition(to, from);
	PointEx delta =
	{
		(float)pos.x + toOffset.x - fromOffset.x,
		(float)pos.y + toOffset.y - fromOffset.y
	};
	return getProjectedTileUnitDistance(delta);
}

void Map::loadMapMpc()
{
	std::shared_ptr<MapMpc> loadedMapMpc =
		createMapMpc(data);
	mapMpc = std::move(loadedMapMpc);
}

std::shared_ptr<MapMpc> Map::createMapMpc(
	const std::shared_ptr<MapData>& mapData,
	const std::function<bool()>& preparationCheckpoint)
{
	std::string fallbackFolder;
	if (gm != nullptr)
	{
		fallbackFolder =
			"mpc\\map\\" + gm->mapFolderName + "\\";
	}
	return prepareMapMpc(
		mapData,
		fallbackFolder,
		preparationCheckpoint);
}

std::shared_ptr<MapMpc> Map::prepareMapMpc(
	const std::shared_ptr<MapData>& mapData,
	const std::string& fallbackFolder,
	const std::function<bool()>& preparationCheckpoint)
{
	if (mapData == nullptr)
	{
		return nullptr;
	}

	auto loadedMapMpc = std::make_shared<MapMpc>();
	std::unordered_map<std::string, _shared_imp> loadedImages;
	for (size_t i = 0; i < MAP_MPC_COUNT; i++)
	{
		if (preparationCheckpoint &&
			!preparationCheckpoint())
		{
			return nullptr;
		}
		const char* slotName = mapData->mpc.mpc[i].name.get();
		if (slotName == nullptr || slotName[0] == '\0')
		{
			continue;
		}

		std::string mpcName = mapData->mpcPath;
		if (mpcName.empty())
		{
			mpcName = fallbackFolder;
		}
		if (mpcName.length() > 1 &&
			mpcName.back() != '\\' &&
			mpcName.back() != '/')
		{
			mpcName += "\\";
		}
		mpcName += slotName;
		mpcName = toLowerAsciiPath(mpcName);

		std::string cacheKey = mpcName;
		std::replace(cacheKey.begin(), cacheKey.end(), '\\', '/');
		auto loadedImage = loadedImages.find(cacheKey);
		if (loadedImage == loadedImages.end())
		{
			loadedImage = loadedImages.emplace(
				cacheKey,
				IMP::createIMPImage(mpcName, false)).first;
		}
		loadedMapMpc->mpc[i].img = loadedImage->second;
	}
	return loadedMapMpc;
}

int Map::NormalizeDirection(int direction)
{
	return ((direction % 8) + 8) % 8;
}

std::deque<Point> Map::getPathAstar(Point from, Point to, int directionCount, int maxTryCount)
{
	std::deque<Point> path;
	if (to == from)
	{
		return path;
	}
	int w, h;
	if (data == nullptr)
	{
		return path;
	}

	w = data->head.width;
	h = data->head.height;
	if (w <= 0 || h <= 0)
	{
		return path;
	}

	if (!isInMap(from) || !isInMap(to))
	{
		return path;
	}

	// 开放列表，使用优先队列
	std::vector<MapNode> nodePool;
	const size_t tileCount = static_cast<size_t>(w) * h;
	nodePool.reserve(tileCount);
	const auto indexOf = [w](Point tile)
	{
		return static_cast<size_t>(tile.y) * w + tile.x;
	};

	std::priority_queue<MapNode*, std::vector<MapNode*>, MapNode::Compare> openList;
	std::vector<bool> closedList(tileCount, false);
	std::vector<MapNode*> mapNodes(tileCount, nullptr);
	int startPreferredDir = NPC::getDirection(from, to);

	nodePool.emplace_back(from, 0.0f, static_cast<float>(calDistance(from, to)), nullptr);
	MapNode* startMapNode = &nodePool.back();
	openList.push(startMapNode);
	mapNodes[indexOf(from)] = startMapNode;
	int count_times = 0;
	while (!openList.empty() && (maxTryCount < 0 || count_times++ <= maxTryCount))
	{
		MapNode* current = openList.top();
		openList.pop();

		if (current->pos == to)
		{
			MapNode* temp = current;
			while (temp->parent)
			{
				path.push_front(temp->pos);
				temp = temp->parent;
			}
			break;
		}

		closedList[indexOf(current->pos)] = true;

		int preferredDir = NPC::getDirection(current->pos, to);
		int dirList[8] = {
			preferredDir,
			(preferredDir + 1) % 8, (preferredDir + 7) % 8,
			(preferredDir + 2) % 8, (preferredDir + 6) % 8,
			(preferredDir + 3) % 8, (preferredDir + 5) % 8,
			(preferredDir + 4) % 8
		};

		for (int di = 0; di < 8; di++)
		{
			int i = dirList[di];
			if (!NPC::canMoveInDirection(i, directionCount))
			{
				continue;
			}
			auto neighbor = getSubPoint(current->pos, i);
			if (!isInMap(neighbor))
			{
				continue;
			}
			if ((!canWalk(neighbor) && (neighbor != to)) || closedList[indexOf(neighbor)])
			{
				continue;
			}

			if (i % 2 == 0)
			{
				if (!canPass(getSubPoint(current->pos, NormalizeDirection(i - 1))) || !canPass(getSubPoint(current->pos, NormalizeDirection(i + 1))))
				{
					continue;
				}
			}

			float temp_tentativeG = 1.0f;
			if (i % 2 == 0)
			{
				temp_tentativeG = 1.414f * temp_tentativeG;
			}
			float tentativeG = current->g + temp_tentativeG;
			int firstDir = (current->parent == nullptr) ? i : current->firstDir;
			float directionBias = (float)getDirectionDistance8(firstDir, startPreferredDir) * 8.0f +
				(float)getDirectionDistance8(i, preferredDir);
			float candidatePriorityScore = tentativeG + calDistance(neighbor, to) + directionBias * 0.001f;

			MapNode*& knownNode = mapNodes[indexOf(neighbor)];
			if (!knownNode)
			{
				nodePool.emplace_back(neighbor, tentativeG, static_cast<float>(calDistance(neighbor, to)), current, firstDir, directionBias);
				MapNode* newNode = &nodePool.back();
				openList.push(newNode);
				knownNode = newNode;
			}
			else if (tentativeG < knownNode->g ||
				(std::abs(tentativeG - knownNode->g) < 0.0001f &&
					candidatePriorityScore < knownNode->priorityScore))
			{
				knownNode->parent = current;
				knownNode->g = tentativeG;
				knownNode->f = tentativeG + knownNode->h;
				knownNode->firstDir = firstDir;
				knownNode->directionBias = directionBias;
				knownNode->priorityScore = candidatePriorityScore;
				openList.push(knownNode);
			}
		}
	}
	return path;
}

std::deque<Point> Map::getPathTraversal(Point from, Point to, int directionCount)
{
	(void)directionCount;
	std::deque<Point> path;
	if (to == from)
	{
		return path;
	}
	int w, h;
	if (data == nullptr)
	{
		return path;
	}
	w = data->head.width;
	h = data->head.height;
	if (w <= 0 || h <= 0)
	{
		return path;
	}

	PathMap pathMap;
	pathMap.map.resize(h);
	for (int i = 0; i < h; i++)
	{
		pathMap.map[i].resize(w);
	}
	pathMap.w = w;
	pathMap.h = h;

	if (!isInMap(&pathMap, from) || !isInMap(&pathMap, to))
	{
		return path;
	}
	/*
	if (!canWalk(to))
	{
		return path;
	}
	*/
	pathMap.map[from.y][from.x].index = 0;
	std::vector<Point> stepList;
	stepList.resize(0);
	stepList.push_back(from);
	int leftStep = MAX_STEP;

	bool found = false;
	while (leftStep--)
	{
		std::vector<Point> newList;
		newList.resize(0);
		for (size_t i = 0; i < stepList.size(); i++)
		{
			std::vector<Point> tempList = getSubStep(&pathMap, stepList[i], to, MAX_STEP - leftStep);
			if (pathMap.map[to.y][to.x].index >= 0)
			{
				found = true;
			}
			for (size_t i = 0; i < tempList.size(); i++)
			{
				newList.push_back(tempList[i]);
			}
		}
		if (found)
		{
			break;
		}
		if (newList.size() == 0)
		{
			break;
		}
		stepList = newList;
	}

	if (found)
	{
		Point step = to;
		path.insert(path.begin(), step);
		while (true)
		{
			step = pathMap.map[step.y][step.x].from;
			if (step == from)
			{
				break;
			}
			else
			{
				path.insert(path.begin(), step);
			}
		}
	}

	return path;
}

std::deque<Point> Map::findPath(Point from, Point to, int directionCount, int maxTryCount)
{
	return getPathAstar(from, to, directionCount, maxTryCount);
	//    return getPathTraversal(from, to);
}

std::deque<Point> Map::findSimplePath(Point from, Point to, int directionCount, int maxTryCount)
{
	std::deque<Point> path;
	if (to == from || data == nullptr)
	{
		return path;
	}

	int w = data->head.width;
	int h = data->head.height;
	if (w <= 0 || h <= 0 || !isInMap(from) || !isInMap(to))
	{
		return path;
	}

	std::vector<MapNode> nodePool;
	nodePool.reserve(static_cast<size_t>(w) * static_cast<size_t>(h));

	std::priority_queue<MapNode*, std::vector<MapNode*>, MapNode::Compare> frontier;
	std::vector<std::vector<bool>> visited(h, std::vector<bool>(w, false));
	std::vector<std::vector<MapNode*>> mapNodes(h, std::vector<MapNode*>(w, nullptr));

	nodePool.emplace_back(from, 0.0f, static_cast<float>(calDistance(from, to)), nullptr);
	MapNode* startMapNode = &nodePool.back();
	frontier.push(startMapNode);
	mapNodes[from.y][from.x] = startMapNode;

	int tryCount = 0;
	while (!frontier.empty())
	{
		if (maxTryCount >= 0 && tryCount++ > maxTryCount)
		{
			break;
		}

		MapNode* current = frontier.top();
		frontier.pop();
		if (visited[current->pos.y][current->pos.x])
		{
			continue;
		}
		visited[current->pos.y][current->pos.x] = true;
		if (current->pos == to)
		{
			MapNode* temp = current;
			while (temp->parent)
			{
				path.push_front(temp->pos);
				temp = temp->parent;
			}
			break;
		}
		if (current->pos != from && !canWalk(current->pos))
		{
			continue;
		}

		int preferredDir = NPC::getDirection(current->pos, to);
		int dirList[8] = {
			preferredDir,
			(preferredDir + 1) % 8, (preferredDir + 7) % 8,
			(preferredDir + 2) % 8, (preferredDir + 6) % 8,
			(preferredDir + 3) % 8, (preferredDir + 5) % 8,
			(preferredDir + 4) % 8
		};

		for (int di = 0; di < 8; di++)
		{
			int direction = dirList[di];
			if (!NPC::canMoveInDirection(direction, directionCount))
			{
				continue;
			}
			Point neighbor = getSubPoint(current->pos, direction);
			if (!isInMap(neighbor) || visited[neighbor.y][neighbor.x] || mapNodes[neighbor.y][neighbor.x] != nullptr)
			{
				continue;
			}
			if (!canWalk(neighbor) && neighbor != to)
			{
				continue;
			}
			if (direction % 2 == 0
				&& (!canPass(getSubPoint(current->pos, NormalizeDirection(direction - 1)))
					|| !canPass(getSubPoint(current->pos, NormalizeDirection(direction + 1)))))
			{
				continue;
			}

			float priority = static_cast<float>(calDistance(neighbor, to));
			nodePool.emplace_back(neighbor, 0.0f, priority, current, direction);
			MapNode* newNode = &nodePool.back();
			newNode->priorityScore = priority;
			frontier.push(newNode);
			mapNodes[neighbor.y][neighbor.x] = newNode;
		}
	}

	return path;
}

std::deque<Point> Map::getLinePath(Point from, Point to, int maxStep)
{
	std::deque<Point> path;
	if (from == to || maxStep <= 0)
	{
		return path;
	}
	if (!isInMap(from) || !isInMap(to))
	{
		return path;
	}

	Point current = from;
	while (current != to && maxStep-- > 0)
	{
		int direction = NPC::getDirection(current, to);
		Point next = getSubPoint(current, direction);
		if (next == current || !isInMap(next))
		{
			break;
		}
		path.push_back(next);
		current = next;
	}
	return path;
}

std::deque<Point> Map::findPartnerFollowPath(Point from, Point leader, int radius, int directionCount, Point previous)
{
	if (!isInMap(from) || !isInMap(leader) || radius <= 0 || calDistance(from, leader) <= radius)
	{
		return {};
	}

	// Search for a free tile in the follow area. The leader's own tile need
	// not be reachable, and a wall can separate two otherwise nearby tiles.
	const int width = data->head.width;
	auto index = [width](Point tile) { return tile.y * width + tile.x; };
	struct Visit
	{
		int cost = INT_MAX;
		int parent = -1;
	};
	std::unordered_map<int, Visit> visited;
	// Immutable queue entries allow a cheaper route to supersede an old one.
	using Entry = std::tuple<int, int, int>; // estimated total, cost so far, tile index
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> frontier;
	visited[index(from)] = { 0, -1 };
	frontier.emplace(0, 0, index(from));
	constexpr int searchLimit = 128 * 128;
	int expanded = 0;
	while (!frontier.empty() && expanded < searchLimit)
	{
		const auto [estimate, cost, current] = frontier.top();
		frontier.pop();
		if (cost != visited.at(current).cost) continue;
		++expanded;
		const Point tile{ current % width, current / width };
		if (calDistance(tile, leader) <= radius && canSee(tile, leader))
		{
			std::deque<Point> path;
			for (int step = current; step != index(from); step = visited.at(step).parent)
			{
				path.push_front({ step % width, step / width });
			}
			return path;
		}
		for (int direction = 0; direction < 8; ++direction)
		{
			if (!NPC::canMoveInDirection(direction, directionCount) || !canWalkDirectlyTo(tile, direction)) continue;
			const Point next = getSubPoint(tile, direction);
			if (next == leader) continue;
			// Same projected step lengths as getPathAstar. Charge one extra
			// long step for an immediate reversal, but allow leaving a dead end.
			constexpr int shortStep = 1000;
			constexpr int longStep = 1414;
			int nextCost = cost + (direction % 2 == 0 ? longStep : shortStep);
			if (tile == from && next == previous) nextCost += longStep;
			auto& visit = visited[index(next)];
			if (nextCost >= visit.cost) continue;
			visit = { nextCost, current };
			const int remaining = std::max(0, calDistance(next, leader) - radius);
			frontier.emplace(nextCost + remaining * shortStep, nextCost, index(next));
		}
	}
	return {};
}

// An actor outside melee range must enter the ring of eight neighbours
// before reaching either the target or a valid adjacent stopping point.
// Ignore corner and direction restrictions here: only reject a sealed ring.
static bool hasAdjacentApproach(Map& map, Point from, Point target)
{
	for (int direction = 0; direction < 8; ++direction)
	{
		const Point adjacent = Map::getSubPoint(target, direction);
		if (!map.canWalk(adjacent)) continue;
		for (int incoming = 0; incoming < 8; ++incoming)
		{
			const Point outside = Map::getSubPoint(adjacent, incoming);
			if (outside == from) return true;
			if (Map::calDistance(outside, target) > 1 && map.canWalk(outside)) return true;
		}
	}
	return false;
}

std::deque<Point> Map::getRadiusPath(Point from, Point to, int radius, int directionCount)
{
	if (radius == 1 && isInMap(from) && isInMap(to) && calDistance(from, to) > 1
		&& !hasAdjacentApproach(*this, from, to))
	{
		return {};
	}
	auto result = findPath(from, to, directionCount);
	if (!result.empty())
	{
		if (radius >= (int)result.size())
		{
			result.clear();
			return result;
		}
		for (int i = 0; i < radius; i++)
		{
			result.pop_back();
		}
		return result;
	}
	if (radius <= 0 || data == nullptr || calDistance(from, to) <= radius)
	{
		return result;
	}

	// The target tile can be occupied or enclosed even though a reachable tile
	// inside the requested radius exists. Build reachability once so disconnected
	// candidates do not each repeat the same failed path search.
	const int minimumX = std::max(0, to.x - radius);
	const int maximumX = std::min(data->head.width - 1, to.x + radius);
	const int minimumY = std::max(0, to.y - radius * 2);
	const int maximumY = std::min(data->head.height - 1, to.y + radius * 2);
	const int width = data->head.width;
	const int height = data->head.height;
	if (width <= 0 || height <= 0 || !isInMap(from))
	{
		return result;
	}

	auto tileIndex = [width](Point position)
	{
		return static_cast<size_t>(position.y) * static_cast<size_t>(width)
			+ static_cast<size_t>(position.x);
	};
	std::vector<uint8_t> reachable(
		static_cast<size_t>(width) * static_cast<size_t>(height), 0);
	std::deque<Point> reachabilityFrontier;
	reachable[tileIndex(from)] = 1;
	reachabilityFrontier.push_back(from);
	while (!reachabilityFrontier.empty())
	{
		const Point current = reachabilityFrontier.front();
		reachabilityFrontier.pop_front();
		for (int direction = 0; direction < 8; ++direction)
		{
			if (!NPC::canMoveInDirection(direction, directionCount))
			{
				continue;
			}
			const Point neighbor = getSubPoint(current, direction);
			if (!isInMap(neighbor)
				|| reachable[tileIndex(neighbor)] != 0
				|| !canWalk(neighbor))
			{
				continue;
			}
			if (direction % 2 == 0
				&& (!canPass(getSubPoint(current, NormalizeDirection(direction - 1)))
					|| !canPass(getSubPoint(current, NormalizeDirection(direction + 1)))))
			{
				continue;
			}
			reachable[tileIndex(neighbor)] = 1;
			reachabilityFrontier.push_back(neighbor);
		}
	}

	std::deque<Point> bestPath;
	for (int y = minimumY; y <= maximumY; ++y)
	{
		for (int x = minimumX; x <= maximumX; ++x)
		{
			const Point candidate = { x, y };
			if (calDistance(candidate, to) > radius || !canWalk(candidate))
			{
				continue;
			}
			const bool cannotImproveBestPath = !bestPath.empty()
				&& calDistance(from, candidate)
					>= static_cast<int>(bestPath.size());
			if (reachable[tileIndex(candidate)] == 0
				|| cannotImproveBestPath)
			{
				continue;
			}
			auto candidatePath = findPath(from, candidate, directionCount);
			if (candidatePath.empty())
			{
				continue;
			}
			if (bestPath.empty() || candidatePath.size() < bestPath.size())
			{
				bestPath = std::move(candidatePath);
			}
		}
	}
	return bestPath;
}

std::deque<Point> Map::traceTowardTarget(Point from, Point to, int stepCount, int directionCount)
{
	//    std::deque<Point> ret;
	//    if (stepCount < 0) {
	//        return ret;
	//    }
	//    ret = getPath(from, to);
	//    if (ret.size() > stepCount)
	//    {
	//        ret.resize(stepCount);
	//    }
	//    return ret;

	std::deque<Point> result;
	Point pos = from;
	int stepIdx = 0;
	while (0 < stepCount--)
	{
		stepIdx++;
		if (pos == to)
		{
			return result;
		}
		int stepLength = 3;
		if (stepIdx == 1)
		{
			stepLength = 5;
		}
		for (int i = 0; i < stepLength; i++)
		{
			int d = i;
			switch (d)
			{
			case 2:
				d = -1;
				break;
			case 3:
				d = 2;
				break;
			case 4:
				d = -2;
				break;
			default:
				break;
			}
			int direction = NPC::getDirection(pos, to) + d;
			if (!NPC::canMoveInDirection(direction, directionCount))
			{
				continue;
			}
			std::vector<Point> tempSteps = gm->map->getSubPointEx(pos, direction);
			if (tempSteps.size() > 0)
			{
				bool canContinue = true;
				for (size_t j = 0; j < tempSteps.size() - 1; j++)
				{
					if (!gm->map->canPass(tempSteps[j]))
					{
						canContinue = false;
					}
				}
				if (canContinue && tempSteps.size() > 0)
				{
					if (!gm->map->canWalk(tempSteps[tempSteps.size() - 1]))
					{
						canContinue = false;
					}
				}
				if (canContinue)
				{
					pos = tempSteps[tempSteps.size() - 1];
					result.push_back(pos);
					break;
				}
			}
		}
	}
	return result;
}

std::deque<Point> Map::stepTowardTarget(Point from, Point to, int directionCount)
{
	std::deque<Point> result;
	if (from == to)
	{
		return result;
	}
	int dir = NPC::getDirection(from, to);
	if (!NPC::canMoveInDirection(dir, directionCount))
	{
		return result;
	}
	Point pos = gm->map->getSubPoint(from, dir);
	if (gm->map->canWalk(pos))
	{
		result.push_back(pos);
	}
	return result;
}

std::deque<Point> Map::getPassPath(Point from, Point to, Point flyDirection, Point dest)
{
	std::deque<Point> result;
	result.resize(0);
	result.push_back(from);

	if (flyDirection.is_zero())
	{
		return result;
	}
	if (from == to)
	{
		return result;
	}

	float angle = calFlyDirection(flyDirection);

	Point nowStep = from;
	int leftStep = calDistance(from, to);
	while (leftStep--)
	{
		bool nextStep = true;
		const auto step = getLineSubStep(nowStep, dest, angle);
		for (size_t i = 0; i < step.count; i++)
		{
			if (step.tiles[i] != to)
			{
				result.push_back(step.tiles[i]);
			}
			else
			{
				return result;
			}
		}
		nowStep = step.tiles[step.count - 1];
	}
	return result;
}

std::deque<Point> Map::getPassPathEx(Point from, PointEx fromOffset, Point to, PointEx toOffset, Point flyDirection)
{
	std::deque<Point> result;
	result.resize(0);
	if (flyDirection.is_zero())
	{
		return result;
	}
	if (from == to)
	{
		return result;
	}
	float angle = calFlyDirection(flyDirection);
	int leftStep = calDistance(from, to) * 2;
	Point nowStep = from;
	PointEx nowOffset = fromOffset;
	result.push_back(nowStep);
	while ((nowStep != to) && (leftStep-- > 0))
	{
		auto nextStep = getLineSubStepEx(nowStep, nowOffset, angle);
		nowStep = nextStep.pos;
		nowOffset = nextStep.pixelOffset;
		result.push_back(nowStep);
	}
	return result;
}

Point Map::getJumpPath(Point from, Point to, int jumpRadius)
{
	if (from == to)
	{
		return from;
	}
	// A directional jump may aim outside the map. Let the tile checks below
	// retain the last legal landing instead of discarding the whole jump.
	if (!isInMap(from))
	{
		return from;
	}
	if (jumpRadius > 0)
	{
		// MG takes one neighbour before its radius loop, using tile-coordinate
		// direction. Use the jumping actor's origin, then retain normal collision
		// and trap resolution below. Zero/negative values keep the legacy path.
		Point limited = from;
		Point previous = from;
		for (int64_t left = static_cast<int64_t>(jumpRadius) + 1; left > 0 && limited != to; --left)
		{
			const float angle = std::atan2(static_cast<float>(limited.x) - to.x, static_cast<float>(to.y) - limited.y);
			const Point next = getSubPoint(limited, NPC::getDirection(angle));
			if (next == previous)
			{
				// Odd-row vertical targets can alternate between two neighbours.
				// Skip complete pairs without changing the published endpoint.
				limited = left % 2 == 0 ? limited : next;
				break;
			}
			previous = limited;
			limited = next;
			if (!isInMap(limited))
			{
				break;
			}
		}
		to = limited;
		if (from == to) return from;
	}
	float angle;
	if (from.x == to.x && std::llabs(static_cast<int64_t>(from.y) - to.y) % 2 == 0)
	{
		if (from.y > to.y)
		{
			angle = M_PI / 2;
		}
		else
		{
			angle = M_PI * 3 / 2;
		}
	}
	else if (from.y == to.y)
	{
		if (from.x > to.x)
		{
			angle = M_PI;
		}
		else
		{
			angle = 0;
		}
	}
	else
	{
		Point pos = getTilePosition(to, from, { 0, 0 }, { 0, 0 });
		angle = atan2(-static_cast<float>(pos.y) * ((float)TILE_WIDTH / TILE_HEIGHT), (float)pos.x);
		if (angle < 0)
		{
			angle += 2 * M_PI;
		}
	}
	Point lastStep = from;
	Point nowStep = from;
	while (true)
	{
		const auto step = getLineSubStep(nowStep, to, angle);
		if (step.count == 0)
		{
			break;
		}
		// C# JumpAlongPath checks the next entered tile, not walls that only
		// touch the ray at a corner. The final substep is that center tile.
		nowStep = step.tiles[step.count - 1];
		if (!canJump(nowStep))
		{
			break;
		}
		if (canWalk(nowStep))
		{
			lastStep = nowStep;
			if (haveTraps(nowStep))
			{
				break;
			}
		}
		if (nowStep == to)
		{
			break;
		}
	}
	return lastStep;
}

bool Map::canSee(Point from, Point to)
{
	if (from == to)
	{
		return true;
	}
	// The target occupies its own tile, so that tile must not occlude the
	// target itself. This preserves the legacy canView contract: only terrain
	// and closed doors between the viewer and target block visibility.
	if (!isInMap(from) || !isInMap(to))
	{
		return false;
	}
	float angle;
	if (from.x == to.x && std::llabs(static_cast<int64_t>(from.y) - to.y) % 2 == 0)
	{
		if (from.y > to.y)
		{
			angle = M_PI / 2;
		}
		else
		{
			angle = M_PI * 3 / 2;
		}
	}
	else if (from.y == to.y)
	{
		if (from.x > to.x)
		{
			angle = M_PI;
		}
		else
		{
			angle = 0;
		}
	}
	else
	{
		Point pos = getTilePosition(to, from, { 0, 0 }, { 0, 0 });
		angle = atan2((float)-pos.y * ((float)TILE_WIDTH / TILE_HEIGHT), (float)pos.x);
		if (angle < 0)
		{
			angle += 2 * M_PI;
		}
	}
	Point nowStep = from;
	while (true)
	{
		const auto step = getLineSubStep(nowStep, to, angle);
		if (step.count == 0)
		{
			return false;
		}
		bool canSeeNext = false;
		for (size_t i = 0; i < step.count - 1; i++)
		{
			if (canSeeTile(step.tiles[i]))
			{
				canSeeNext = true;
			}
		}
		if (step.count > 1 && canSeeNext == false)
		{
			return false;
		}
		if (step.tiles[step.count - 1] == to)
		{
			return true;
		}
		if (!canSeeTile(step.tiles[step.count - 1]))
		{
			return false;
		}
		nowStep = step.tiles[step.count - 1];
	}
	return false;
}

bool Map::canWalk(Point pos)
{
	return canWalkForActor(pos, nullptr);
}

bool Map::isCharacterTerrainBlocked(Point position)
{
    if (!isInMap(position) || !tileObstacleAllowsWalk(data->tile[position.y][position.x].obstacle)) return true;
    bool blocked = false;
    spatialIndex.visitObjectsAt(position, [&](const auto& object)
    {
        blocked = isObjectObstacleKind(object->kind);
        return blocked ? SpatialVisitControl::Stop : SpatialVisitControl::Continue;
    });
    return blocked;
}

bool Map::hasCharacterObstacleAt(Point position, const NPC* ignoredActor) const
{
    bool blocked = false;
    const auto visitor = [&](const auto& actor)
    {
        blocked = actor.get() != ignoredActor && actor->isObstacleForCharacter();
        return blocked ? SpatialVisitControl::Stop : SpatialVisitControl::Continue;
    };
    spatialIndex.visitNPCsAt(position, NPCSpatialCategory::Occupied, visitor);
    if (!blocked) spatialIndex.visitNPCsAt(position, NPCSpatialCategory::Reserved, visitor);
    return blocked;
}

bool Map::canWalkForActor(Point position, const std::shared_ptr<NPC>& ignoredActor)
{
    if (!isInMap(position)) return false;
    if (gm != nullptr && gm->effectManager != nullptr && gm->effectManager->hasSolidEffectAt(position)) return false;
    return !isCharacterTerrainBlocked(position) && !hasCharacterObstacleAt(position, ignoredActor.get());
}

bool Map::canWalkDirectlyTo(Point pos, int dir)
{
    auto dest = getSubPoint(pos, dir);
    if (!canWalk(dest))
    {
        return false;
    }
    if (dir % 2 != 0) {
        return true;
    }
    return canPass(getSubPoint(pos, NormalizeDirection(dir - 1))) && canPass(getSubPoint(pos, NormalizeDirection(dir + 1)));
}

bool Map::canJump(Point position)
{
    if (!isInMap(position) || !tileObstacleAllowsJump(data->tile[position.y][position.x].obstacle)) return false;
    bool blocked = false;
    spatialIndex.visitObjectsAt(position, [&](const auto& object)
    {
        blocked = object->kind == okDoor;
        return blocked ? SpatialVisitControl::Stop : SpatialVisitControl::Continue;
    });
    return !blocked;
}

int Map::getTrapIndex(Point pos)
{
    if (!isInMap(pos))
        return 0;
    
	if (data->tile[pos.y][pos.x].trap != 0)
	{
		return data->tile[pos.y][pos.x].trap;
	}
	return 0;
}

std::string Map::getTrapName(Point pos)
{
    if (!isInMap(pos))
        return "";
    
	if (data->tile[pos.y][pos.x].trap != 0)
	{
		return gm->traps.get(gm->mapFolderName, data->tile[pos.y][pos.x].trap);
	}
	return "";
}

bool Map::haveTraps(Point pos)
{
	if (!isInMap(pos))
		return false;
	if (!data) { return false; }
	const int trapIndex = data->tile[pos.y][pos.x].trap;
	if (trapIndex == 0 || gm->traps.hasTriggered(trapIndex) ||
		gm->traps.get(gm->mapFolderName, trapIndex).empty())
	{
		return false;
	}
	return true;
}

bool Map::canFly(Point position)
{
    if (!isInMap(position) || !tileObstacleAllowsMagic(data->tile[position.y][position.x].obstacle)) return false;
    bool blocked = false;
    spatialIndex.visitObjectsAt(position, [&](const auto& object)
    {
        blocked = object->kind == okDoor || object->kind == okOrnament;
        return blocked ? SpatialVisitControl::Stop : SpatialVisitControl::Continue;
    });
    return !blocked;
}

bool Map::canSeeTile(Point position)
{
    if (!isInMap(position) || !tileObstacleAllowsSight(data->tile[position.y][position.x].obstacle)) return false;
    bool blocked = false;
    spatialIndex.visitObjectsAt(position, [&](const auto& object)
    {
        blocked = object->kind == okDoor;
        return blocked ? SpatialVisitControl::Stop : SpatialVisitControl::Continue;
    });
    return !blocked;
}

bool Map::canPass(Point pos)
{
	return (canWalk(pos) || canFly(pos));
}

Point Map::getSubPoint(Point from, int direction)
{
	return TileGeometry::neighbor(from, direction);
}

std::vector<Point> Map::getSubPointEx(Point from, int direction)
{
	std::vector<Point> result;
	direction = TileGeometry::normalizeDirection(direction);
	if (direction % 2 == 0)
	{
		result.push_back(getSubPoint(from, direction - 1));
		result.push_back(getSubPoint(from, direction + 1));
	}
	result.push_back(getSubPoint(from, direction));
	return result;
}

int Map::calDistance(Point from, Point to)
{
	int line1 = std::abs(from.y % 2);
	int line2 = std::abs(to.y % 2);
	const int64_t deltaY = std::llabs(static_cast<int64_t>(to.y) - from.y) / 2;
	const int64_t deltaX = static_cast<int64_t>(to.x) - from.x;
	int64_t distance = 0;
	if (line1 == line2)
	{
		distance = deltaY + std::llabs(deltaX);
	}
	else
	{
		if (line1 == 0)
		{
			if (to.x >= from.x)
			{
				distance = deltaY + 1 + deltaX;
			}
			else
			{
				distance = deltaY - deltaX;
			}
		}
		else
		{
			if (to.x > from.x)
			{
				distance = deltaY + deltaX;

			}
			else
			{
				distance = deltaY + 1 - deltaX;
			}
		}
	}
	return static_cast<int>(std::min<int64_t>(distance, INT_MAX));
}


namespace
{
constexpr int FriendlyRingWidth = 36;
constexpr int FriendlyRingHeight = 14;

_shared_image createFriendlyTargetRing(Engine* engine)
{
	std::array<std::uint32_t, FriendlyRingWidth * FriendlyRingHeight> pixels{};
	for (int y = 0; y < FriendlyRingHeight; ++y)
	{
		for (int x = 0; x < FriendlyRingWidth; ++x)
		{
			const float dx = (2 * x + 1.0f - FriendlyRingWidth) / FriendlyRingWidth;
			const float dy = (2 * y + 1.0f - FriendlyRingHeight) / FriendlyRingHeight;
			const float radius = std::hypot(dx, dy);
			const float fill = std::clamp((1.0f - radius) * 7.0f, 0.0f, 1.0f);
			const float rim = std::max(0.0f, 1.0f - 4.8f * std::abs(radius - 0.79f));
			const auto alpha = static_cast<std::uint32_t>(std::lround(24 * fill + 148 * rim));
			pixels[y * FriendlyRingWidth + x] = (alpha << 24) | 0xAEF0BA;
		}
	}
	return engine->createImageFromPixelData(
		reinterpret_cast<const std::uint8_t*>(pixels.data()), FriendlyRingWidth, FriendlyRingHeight);
}
}

void Map::drawFriendlyTargetRing(NPC& actor, Point tileCenter)
{
	if (!actor.isVisibleForRuntime() || actor.isHiddenByCarryMagic() || !actor.getActionImage(nullptr, nullptr))
	{
		return;
	}
	if (!friendlyTargetRing)
	{
		friendlyTargetRing = createFriendlyTargetRing(engine);
	}
	const auto offset = actor.getDrawOffset();
	engine->drawImage(friendlyTargetRing,
		tileCenter.x + static_cast<int>(std::lround(offset.x)) - FriendlyRingWidth / 2,
		tileCenter.y + static_cast<int>(std::lround(offset.y)) - FriendlyRingHeight / 2);
}

void Map::drawMap()
{
	int w, h;
	engine->getWindowSize(w, h);
	const bool useRainSceneTint = gm->global.data.rainShow
		&& gm->global.feature.rainSceneTint;
	const uint32_t mapColorStyle = useRainSceneTint
		? 0x00808080
		: gm->global.data.mpcStyle;
	const uint32_t actorColorStyle = useRainSceneTint
		? 0x00808080
		: gm->global.data.asfStyle;
	// Both C# ports tint maps and ordinary sprites gray in rain, while magic
	// sprites remain white so their effects do not become muddy.
	const uint32_t effectColorStyle = useRainSceneTint
		? 0x00FFFFFF
		: gm->global.data.asfStyle;

	if (gm->global.data.waterEffect)
	{
		waterEffect.setupEffectCanvas();
	}

	Point cenScreen;
	cenScreen.x = (int)w / 2;
	cenScreen.y = (int)h / 2;
	const Point viewportSize = gm->worldViewportSize();
	int xscal, yscal;
	xscal = viewportSize.x / 2 / TILE_WIDTH + 2 + LUM_MASK_WIDTH / TILE_WIDTH + 1;
	yscal = viewportSize.y / 2 / TILE_HEIGHT * 2 + 2 + LUM_MASK_HEIGHT / TILE_HEIGHT + 1;
	int tileHeightScal = 15;
	Point cenTile = gm->camera->position;
	PointEx offset = gm->camera->offset;

	// 画地面
	for (int i = cenTile.y - yscal; i < cenTile.y + yscal + tileHeightScal; i++)
	{
		for (int j = cenTile.x - xscal; j < cenTile.x + xscal; j++)
		{
			if (data == nullptr || j < 0 || j >= data->head.width || i < 0 || i >= data->head.height)
			{
				continue;
			}
			Point tile = { j, i };
			drawTile(0, tile, cenTile, cenScreen, offset, mapColorStyle);
		}
	}

	if (gm->weather != nullptr)
	{
		gm->weather->drawElementLum();
	}

	const EffectMap& emap = gm->effectManager->createMap(cenTile.x - xscal, cenTile.y - yscal, xscal * 2, yscal * 2 + tileHeightScal);
	const auto friendlyTarget = gm->global.feature.allowFriendlyMagicTargets && gm->controller
		? gm->controller->getFriendlyMagicTarget() : nullptr;
	const auto* translucencyBits = data && !data->translucentTiles.empty()
		? data->translucentTiles.data() : nullptr;

	for (int i = cenTile.y - yscal; i < cenTile.y + yscal + tileHeightScal; i++)
	{
		int emapRow = i - (cenTile.y - yscal);
		const EffectTile* pendingWallImpacts = nullptr;
		std::uint8_t pendingWallImpactOpacity = 255;
		for (int j = cenTile.x - xscal; j < cenTile.x + xscal; j++)
		{
			if (data == nullptr || j < 0 || j >= data->head.width || i < 0 || i >= data->head.height)
			{
				continue;
			}
			int emapCol = j - (cenTile.x - xscal);
			const auto& effectTile = emap.tile[emapRow][emapCol];
			const auto& effectTileIndices = effectTile.index;
			const bool translucent = translucencyBits && MapTranslucency::isMarked(
				translucencyBits, static_cast<size_t>(i) * data->head.width + j);
			const std::uint8_t actorOpacity = translucent ? MapTranslucency::ActorOpacity : 255;
			const std::uint8_t effectOpacity = translucent ? MapTranslucency::EffectOpacity : 255;
			const bool hasRightTile = j + 1 < cenTile.x + xscal && j + 1 < data->head.width;
			for (size_t k = 0; k < effectTileIndices.size(); k++)
			{
				const auto& effect = gm->effectManager->getDrawableEffect(effectTileIndices[k]);
				if (effect != nullptr)
				{
					if (effect->getMoveKind() == mmkFollow || (hasRightTile && effect->drawAfterRightWallTile))
					{
						continue;
					}
					if ((float)effect->offset.y < 0 || (float)effect->flyingDirection.y > 0)
					{
						effect->draw(cenTile, cenScreen, offset, effectColorStyle, effectOpacity);
					}
				}
			}

			Point tile = { j, i };
			drawTile(1, tile, cenTile, cenScreen, offset, mapColorStyle);
			// Reuse the previous cell's indices; multiple impacts retain their
			// original order and the next cell's objects still occlude them.
			if (pendingWallImpacts)
			{
				for (int index : pendingWallImpacts->index)
				{
					const auto& effect = gm->effectManager->getDrawableEffect(index);
					if (effect && effect->drawAfterRightWallTile)
					{
						effect->draw(cenTile, cenScreen, offset, effectColorStyle, pendingWallImpactOpacity);
					}
				}
				pendingWallImpacts = nullptr;
			}

            spatialIndex.visitObjectsAt(tile, [&](const auto& object)
            {
                gm->objectManager->drawOBJ(object, cenTile, cenScreen, offset, actorColorStyle, actorOpacity);
                return SpatialVisitControl::Continue;
            });
            spatialIndex.visitNPCsAt(tile, NPCSpatialCategory::Occupied, [&](const auto& actor)
            {
				if (actor == friendlyTarget)
				{
					drawFriendlyTargetRing(*actor, getTileCenter(tile, cenTile, cenScreen, offset));
				}
                if (actor == gm->player)
				{
					if (!gm->player->isJumping() || gm->player->getJumpState() != jsJumping)
					{
						gm->player->draw(cenTile, cenScreen, offset, actorColorStyle, actorOpacity);
					}
				}
				else
				{
					gm->npcManager->drawNPC(actor, cenTile, cenScreen, offset, actorColorStyle, actorOpacity);
				}
                return SpatialVisitControl::Continue;
            });

			for (size_t k = 0; k < effectTileIndices.size(); k++)
			{
				const auto& effect = gm->effectManager->getDrawableEffect(effectTileIndices[k]);
				if (effect != nullptr)
				{
					if (hasRightTile && effect->drawAfterRightWallTile)
					{
						pendingWallImpacts = &effectTile;
						pendingWallImpactOpacity = effectOpacity;
						continue;
					}
					if (effect->getMoveKind() == mmkFollow)
					{
						auto followTarget = effect->target.lock();
						if (followTarget == gm->player && gm->player->isJumping() && gm->player->getJumpState() == jsJumping)
						{
							continue;
						}
						effect->draw(cenTile, cenScreen, offset, effectColorStyle, effectOpacity);
						continue;
					}
					if ((float)effect->offset.y >= 0 && effect->flyingDirection.y <= 0)
					{
						effect->draw(cenTile, cenScreen, offset, effectColorStyle, effectOpacity);
					}
				}
			}
		}
	}


	/*
	for (int i = 0; i < yscal * 2 + tileHeightScal; i++)
	{
		for (int j = 0; j < 2 * xscal; j++)
		{
			for (int k = 0; k < (int)emap.tile[i][j].index.size(); k++)
			{
				if (gm->effectManager->effectList[emap.tile[i][j].index[k]] != nullptr)
				{
					gm->effectManager->effectList[emap.tile[i][j].index[k]]->draw(cenTile, cenScreen, offset);
				}
			}
		}
	}
	*/

	for (int i = cenTile.y - yscal; i < cenTile.y + yscal + tileHeightScal; i++)
	{
		for (int j = cenTile.x - xscal; j < cenTile.x + xscal; j++)
		{
			if (data == nullptr || j < 0 || j >= data->head.width || i < 0 || i >= data->head.height)
			{
				continue;
			}
			Point tile = { j, i };
			drawTile(2, tile, cenTile, cenScreen, offset, mapColorStyle);
		}
	}

	if (!gm->objectManager->drawOBJSelectedAlpha(cenTile, cenScreen, offset))
	{
		gm->npcManager->drawNPCSelectedAlpha(cenTile, cenScreen, offset);
	}
	const bool playerTranslucent = isTileTranslucent(gm->player->getPosition());
	if (gm->player->isJumping() && gm->player->getJumpState() == jsJumping)
	{
		gm->player->draw(cenTile, cenScreen, offset, actorColorStyle,
			playerTranslucent ? MapTranslucency::ActorOpacity : 255);
		for (size_t i = 0; i < gm->effectManager->effectList.size(); i++)
		{
			auto effect = gm->effectManager->effectList[i];
			if (effect != nullptr && effect->getMoveKind() == mmkFollow)
			{
				auto followTarget = effect->target.lock();
				if (followTarget == gm->player)
				{
					effect->draw(cenTile, cenScreen, offset, effectColorStyle,
						isTileTranslucent(effect->position) ? MapTranslucency::EffectOpacity : 255);
				}
			}
		}
	}
	else if (Config::playerAlpha)
	{
		gm->player->drawAlpha(
			cenTile,
			cenScreen,
			offset,
			actorColorStyle,
			playerTranslucent ? MapTranslucency::ActorOpacity / 2 : 128);
	}

	if (gm->global.data.waterEffect)
	{
		PointEx cameraPos;
		Point cameraPosInt = getTilePosition(gm->camera->position, {0, 0});
		cameraPos.x = static_cast<float>(cameraPosInt.x) + gm->camera->offset.x;
		cameraPos.y = static_cast<float>(cameraPosInt.y) + gm->camera->offset.y;
		waterEffect.renderEffect(getTime(), cameraPos);
	}
}

bool Map::warmVisibleTextures(
	int viewportWidth,
	int viewportHeight,
	Point centerTile,
	const std::function<bool()>& checkpoint,
	std::size_t maximumFramesPerCheckpoint,
	std::size_t* warmedFrameCount,
	std::size_t* attemptedFrameCount)
{
	if (warmedFrameCount != nullptr)
	{
		*warmedFrameCount = 0;
	}
	if (attemptedFrameCount != nullptr)
	{
		*attemptedFrameCount = 0;
	}
	if (data == nullptr || mapMpc == nullptr ||
		viewportWidth <= 0 || viewportHeight <= 0)
	{
		return true;
	}

	maximumFramesPerCheckpoint =
		std::max<std::size_t>(maximumFramesPerCheckpoint, 1);
	const Point centerScreen =
	{
		viewportWidth / 2,
		viewportHeight / 2
	};
	const int horizontalScale =
		centerScreen.x / TILE_WIDTH + 2 +
		LUM_MASK_WIDTH / TILE_WIDTH + 1;
	const int verticalScale =
		centerScreen.y / TILE_HEIGHT * 2 + 2 +
		LUM_MASK_HEIGHT / TILE_HEIGHT + 1;
	constexpr int TileHeightScale = 15;
	const UTime currentTime = getTime();
	std::unordered_set<const IMPFrame*> visitedFrames;
	std::size_t framesSinceCheckpoint = 0;
	std::size_t warmedCount = 0;
	std::size_t attemptedCount = 0;

	const auto checkpointCanContinue = [&]()
	{
		if (!checkpoint)
		{
			return true;
		}
		try
		{
			return checkpoint();
		}
		catch (...)
		{
			return false;
		}
	};
	const auto warmTile =
		[this,
		 currentTime,
		 &visitedFrames,
		 &framesSinceCheckpoint,
		 &warmedCount,
		 &attemptedCount,
		 maximumFramesPerCheckpoint,
		 &checkpointCanContinue](int layer, int x, int y)
		{
			const MapTileLayer& tileLayer = data->tile[y][x].layer[layer];
			if (tileLayer.mpc == 0)
			{
				return true;
			}
			const Mpc& resource = mapMpc->mpc[tileLayer.mpc - 1];
			const _shared_imp& image = resource.img;
			if (image == nullptr || image->frame.empty())
			{
				return true;
			}

			std::optional<std::size_t> frameIndex;
			if (data->mpc.mpc[tileLayer.mpc - 1].dynamic != 0)
			{
				frameIndex = ImageAnimationPlayback::frameIndex(
					image->frame.size(),
					1,
					0,
					currentTime,
					image->interval);
			}
			else if (static_cast<std::size_t>(tileLayer.frame) <
				image->frame.size())
			{
				frameIndex = static_cast<std::size_t>(tileLayer.frame);
			}
			if (!frameIndex.has_value())
			{
				return true;
			}

			IMPFrame& frame = image->frame[*frameIndex];
			if (!visitedFrames.insert(&frame).second || frame.image != nullptr)
			{
				return true;
			}
			if ((frame.data == nullptr || frame.dataLen <= 0) &&
				frame.pixelData.empty())
			{
				return true;
			}
			if (framesSinceCheckpoint >= maximumFramesPerCheckpoint)
			{
				if (!checkpointCanContinue())
				{
					return false;
				}
				framesSinceCheckpoint = 0;
			}
			const _shared_image loadedImage = IMP::loadImage(
				image, static_cast<int>(*frameIndex));
			++framesSinceCheckpoint;
			++attemptedCount;
			if (loadedImage != nullptr)
			{
				++warmedCount;
			}
			return true;
		};
	const auto publishCounts = [&]()
	{
		if (warmedFrameCount != nullptr)
		{
			*warmedFrameCount = warmedCount;
		}
		if (attemptedFrameCount != nullptr)
		{
			*attemptedFrameCount = attemptedCount;
		}
	};

	for (int layer = 0; layer < MAP_TILE_LAYER; ++layer)
	{
		for (int y = centerTile.y - verticalScale;
			y < centerTile.y + verticalScale + TileHeightScale;
			++y)
		{
			for (int x = centerTile.x - horizontalScale;
				x < centerTile.x + horizontalScale;
				++x)
			{
				if (x < 0 || x >= data->head.width ||
					y < 0 || y >= data->head.height)
				{
					continue;
				}
				if (!warmTile(layer, x, y))
				{
					publishCounts();
					return false;
				}
			}
		}
	}
	if (framesSinceCheckpoint > 0 && !checkpointCanContinue())
	{
		publishCounts();
		return false;
	}
	publishCounts();
	return true;
}

void Map::createDataMap()
{
    if (!data || data->head.width <= 0 || data->head.height <= 0)
    {
        spatialIndex.clear();
        return;
    }
    spatialIndex.prepareDimensions(data->head.width, data->head.height);
    if (!gm || !gm->npcManager || !gm->objectManager) return;
    spatialIndex.reserveNPCRegistrations(gm->npcManager->npcList.size() + 1);
    spatialIndex.reserveObjectRegistrations(gm->objectManager->objectList.size());
    const auto registerCurrent = [&](const std::shared_ptr<NPC>& actor)
    {
        if (!actor) return;
        if (actor != gm->player) actor->sceneOwner = gm->npcManager.get();
        spatialIndex.registerNPC(actor);
        auto footprint = actor->collectSpatialFootprint();
        footprint.reservedPosition.reset();
        spatialIndex.synchronizeNPC(*actor, footprint);
    };
    registerCurrent(gm->player);
    for (const auto& actor : gm->npcManager->npcList) registerCurrent(actor);
    if (gm->player) gm->player->synchronizeSpatialFootprint();
    for (const auto& actor : gm->npcManager->npcList) if (actor) actor->synchronizeSpatialFootprint();
    for (const auto& object : gm->objectManager->objectList)
    {
        if (!object) continue;
        spatialIndex.registerObject(object);
        spatialIndex.synchronizeObject(*object, object->getPosition());
    }
}


void Map::generateThumbnail()
{
	thumbnailImage = nullptr;
	thumbnailSourceRect = { 0, 0, 0, 0 };
	if (data == nullptr || mapMpc == nullptr)
	{
		return;
	}

	const int mapWidth = data->head.width;
	const int mapHeight = data->head.height;
	if (mapWidth <= 0 || mapHeight <= 0)
	{
		return;
	}

	const int tilePixelWidth = mapWidth * TILE_WIDTH;
	const int tilePixelHeight = (mapHeight - 1) * TILE_HEIGHT / 2;

	const int paddingX = TILE_WIDTH;
	const int paddingY = TILE_HEIGHT;

	const int worldWidth = tilePixelWidth + paddingX * 2;
	const int worldHeight = tilePixelHeight + paddingY * 2;
	// Keep world coordinates available even when no thumbnail texture can be created.
	thumbnailSourceRect = {
		paddingX, paddingY, tilePixelWidth, tilePixelHeight + TILE_HEIGHT / 2
	};

	const int maximumWidth = MapThumbnailStyle::CanvasWidth * 2;
	const int maximumHeight = MapThumbnailStyle::CanvasHeight * 2;
	// Power-of-two sampling keeps adjoining half-tiles on the same pixel grid.
	const auto sampleStep = [](int extent, int limit)
	{
		int step = 1;
		while (extent > limit * step)
		{
			step *= 2;
		}
		return step;
	};
	const int stepX = sampleStep(worldWidth, maximumWidth);
	const int stepY = sampleStep(worldHeight, maximumHeight);
	const int canvasWidth = (worldWidth + stepX - 1) / stepX;
	const int canvasHeight = (worldHeight + stepY - 1) / stepY;
	auto canvas = engine->createCanvasImage(canvasWidth, canvasHeight);
	if (!canvas)
	{
		GameLog::write("Map thumbnail canvas %dx%d for %dx%d tiles failed: %s\n",
			canvasWidth, canvasHeight, mapWidth, mapHeight, SDL_GetError());
		return;
	}
	auto originalTarget = engine->getRenderTarget();
	if (!engine->setSharedImageAsRenderTarget(canvas))
	{
		GameLog::write("Map thumbnail render target failed: %s\n", SDL_GetError());
		return;
	}
	engine->renderClear(0, 0, 0, 0);

	const auto sampledPixel = [](int coordinate, int step)
	{
		return static_cast<int>(std::floor(static_cast<float>(coordinate) / step + 0.5f));
	};
	std::vector<std::pair<_shared_image, SDL_ScaleMode>> changedScaleModes;
	const Point origin = { paddingX, paddingY };
	for (int row = 0; row < mapHeight; ++row)
	{
		for (int column = 0; column < mapWidth; ++column)
		{
			const Point tile = { column, row };
			const Point position = getTilePosition(tile, { 0, 0 }, origin, { 0.0, 0.0 });
			for (int layer = 0; layer < MAP_TILE_LAYER; ++layer)
			{
				int xOffset = 0, yOffset = 0, width = 0, height = 0;
				auto image = loadTileImage(layer, tile, xOffset, yOffset);
				if (!image || !engine->getImageSize(image, width, height))
				{
					continue;
				}
				const int left = position.x - xOffset;
				const int top = position.y - yOffset;
				const int x = sampledPixel(left, stepX);
				const int y = sampledPixel(top, stepY);
				Rect destination = { x, y, sampledPixel(left + width, stepX) - x, sampledPixel(top + height, stepY) - y };
				if (destination.w <= 0 || destination.h <= 0)
				{
					continue;
				}
				// Nearest sampling keeps transparent diamond edges from blending twice.
				// Only change shared textures on first use and restore them before returning.
				SDL_ScaleMode mode;
				if (SDL_GetTextureScaleMode(image.get(), &mode) && mode != SDL_SCALEMODE_NEAREST &&
					SDL_SetTextureScaleMode(image.get(), SDL_SCALEMODE_NEAREST))
				{
					changedScaleModes.emplace_back(image, mode);
				}
				engine->drawImage(image, nullptr, &destination);
			}
		}
	}
	for (const auto& [image, mode] : changedScaleModes)
	{
		SDL_SetTextureScaleMode(image.get(), mode);
	}

	const int thumbnailWidth = MapThumbnailStyle::CanvasWidth;
	const int thumbnailHeight = MapThumbnailStyle::CanvasHeight;
	auto thumbnailCanvas = engine->createCanvasImage(thumbnailWidth, thumbnailHeight);
	if (!thumbnailCanvas || !engine->setSharedImageAsRenderTarget(thumbnailCanvas))
	{
		GameLog::write("Map thumbnail output %dx%d failed: %s\n",
			thumbnailWidth, thumbnailHeight, SDL_GetError());
		(void)engine->restoreImageRenderTargetAfterAcceptedOperation(originalTarget, canvas);
		return;
	}
	engine->renderClear(0, 0, 0, 0);
	const Rect srcRect = { paddingX, paddingY, tilePixelWidth - TILE_WIDTH / 2, tilePixelHeight - TILE_HEIGHT / 2 };
	SDL_SetTextureScaleMode(canvas.get(), SDL_SCALEMODE_LINEAR);
	drawFeatheredThumbnail(engine, canvas, srcRect, canvasWidth, canvasHeight,
		thumbnailWidth, thumbnailHeight, 1.0f / stepX, 1.0f / stepY);

	if (engine->restoreImageRenderTargetAfterAcceptedOperation(originalTarget, thumbnailCanvas))
	{
		SDL_SetTextureBlendMode(thumbnailCanvas.get(), SDL_BLENDMODE_BLEND);
		thumbnailSourceRect = srcRect;
		thumbnailImage = IMP::createIMPImageFromImage(thumbnailCanvas);
	}
}

void Map::freeResource()
{
	thumbnailImage = nullptr;
	thumbnailSourceRect = { 0, 0, 0, 0 };
	spatialIndex.clear();
	freeMpc();
	freeData();
}

void Map::freeMpc()
{
	if (mapMpc != nullptr)
	{
		for (size_t i = 0; i < MAP_MPC_COUNT; i++)
		{
			mapMpc->mpc[i].img = nullptr;
		}
		mapMpc = nullptr;
	}
}

void Map::freeData()
{
	if (data != nullptr)
	{
		data->tile.resize(0);
		for (size_t i = 0; i < MAP_MPC_COUNT; i++)
		{
			if (data->mpc.mpc[i].name.get() != nullptr)
			{
				data->mpc.mpc[i].name = std::unique_ptr<char[]>(nullptr);
			}
		}
		data = nullptr;
	}
}

_shared_image Map::loadTileImage(int layer, Point tile, int& xOffset, int& yOffset)
{
	if (!isInMap(tile))
	{
		return nullptr;
	}
	if (data->tile[tile.y][tile.x].layer[layer].mpc == 0)
	{
		return nullptr;
	}
	if (data->mpc.mpc[data->tile[tile.y][tile.x].layer[layer].mpc - 1].dynamic != 0)
	{
		return IMP::loadImageForTime(mapMpc->mpc[data->tile[tile.y][tile.x].layer[layer].mpc - 1].img, getTime(), &xOffset, &yOffset);
	}
	else
	{
		return IMP::loadImage(mapMpc->mpc[data->tile[tile.y][tile.x].layer[layer].mpc - 1].img, data->tile[tile.y][tile.x].layer[layer].frame, &xOffset, &yOffset);
	}
}

void Map::drawTile(int layer, Point tile, Point cenTile, Point cenScreen, PointEx offset, uint32_t colorStyle)
{
	int x, y;
	auto img = loadTileImage(layer, tile, x, y);
	if (img == nullptr)
	{
		return;
	}
	Point point = getTilePosition(tile, cenTile, cenScreen, offset);
	ColorStyle::drawImage(engine, img, point.x - x, point.y - y, colorStyle);
}

bool Map::isInMap(PathMap* pathMap, Point pos)
{
	if (pos.x < 0 || pos.y < 0 || pos.x >= pathMap->w || pos.y >= pathMap->h)
	{
		return false;
	}
	return true;
}

bool Map::isInMap(Point pos)
{
	if (data == nullptr)
	{
		return false;
	}
	if (pos.x < 0 || pos.y < 0 || pos.x >= data->head.width || pos.y >= data->head.height)
	{
		return false;
	}
	return true;
}

bool Map::isTileTranslucent(Point pos) const
{
	return data && !data->translucentTiles.empty() &&
		pos.x >= 0 && pos.x < data->head.width &&
		pos.y >= 0 && pos.y < data->head.height &&
		MapTranslucency::isMarked(data->translucentTiles.data(),
			static_cast<size_t>(pos.y) * data->head.width + pos.x);
}

Point Map::clampToWalkable(Point pos)
{
	if (data == nullptr)
	{
		return { 0, 0 };
	}
	int width = data->head.width;
	int height = data->head.height;
	if (width <= 0 || height <= 0)
	{
		return { 0, 0 };
	}
	if (isInMap(pos) && canWalk(pos))
	{
		return pos;
	}
	int clampedX = pos.x < 0 ? 0 : (pos.x >= width ? width - 1 : pos.x);
	int clampedY = pos.y < 0 ? 0 : (pos.y >= height ? height - 1 : pos.y);
	int maxRadius = std::max(width, height);
	for (int radius = 0; radius < maxRadius; radius++)
	{
		for (int dy = -radius; dy <= radius; dy++)
		{
			for (int dx = -radius; dx <= radius; dx++)
			{
				if (std::abs(dx) != radius && std::abs(dy) != radius)
				{
					continue;
				}
				Point candidate = { clampedX + dx, clampedY + dy };
				if (isInMap(candidate) && canWalk(candidate))
				{
					return candidate;
				}
			}
		}
	}
	return { clampedX, clampedY };
}

void Map::addWaterRipple(float x, float y)
{
	auto now = getTime();
	Point cameraPosInt = getTilePosition(gm->camera->position, { 0, 0 });
	PointEx cameraPos = { static_cast<float>(cameraPosInt.x) + gm->camera->offset.x, static_cast<float>(cameraPosInt.y) + gm->camera->offset.y };
	waterEffect.addDefaultClickRipple(cameraPos.x + x, cameraPos.y + y, now);
}

float Map::calFlyDirection(Point flyDirection)
{
	float angle;
	if (flyDirection.x == 0)
	{
		if (flyDirection.y > 0)
		{
			angle = M_PI * 3 / 2;
		}
		else
		{
			angle = M_PI / 2;
		}
	}
	else if (flyDirection.y == 0)
	{
		if (flyDirection.x > 0)
		{
			angle = 0;
		}
		else
		{
			angle = M_PI;
		}
	}
	else
	{
		//angle = atan2((float)-flyDirection.y * TILE_HEIGHT / TILE_WIDTH, (float)flyDirection.x);
		angle = atan2((float)-flyDirection.y, (float)flyDirection.x);
		if (angle < 0)
		{
			angle += 2 * M_PI;
		}
	}
	return angle;
}

LinePathPoint Map::getLineSubStepEx(Point from, PointEx fromOffset, float angle)
{
	LinePathPoint result;
	result.pos = from;
	result.pixelOffset = fromOffset;
	// Pixel offsets already include the map projection; keep normalization and restoration symmetric.
	result.pixelOffset.x /= (TILE_WIDTH / 2);
	result.pixelOffset.y /= (TILE_HEIGHT / 2);
	int dir = 0;
	if (angle <= M_PI / 4 || angle > M_PI * 7 / 4)
	{
		auto p = atan2(result.pixelOffset.y, 1.0 - result.pixelOffset.x);
		if (angle > M_PI)
		{
			angle -= 2 * M_PI;
		}
		if (p > angle)
		{
			result.pos = getSubPoint(from, 7);
			dir = 7;
		}
		else
		{
			result.pos = getSubPoint(from, 5);
			dir = 5;
		}
		if (angle < 0)
		{
			angle += 2 * M_PI;
		}
	}
	else if (angle <= M_PI * 3 / 4)
	{
		auto p = atan2(1.0 + result.pixelOffset.y, -result.pixelOffset.x);
		if (p < 0)
		{
			p += 2 * M_PI;
		}
		if (p > angle)
		{
			result.pos = getSubPoint(from, 5);
			dir = 5;
		}
		else
		{
			result.pos = getSubPoint(from, 3);
			dir = 3;
		}
	}
	else if (angle <= M_PI * 5 / 4)
	{
		auto p = atan2(result.pixelOffset.y, -1.0 - result.pixelOffset.x);
		if (p < 0)
		{
			p += 2 * M_PI;
		}
		if (p > angle)
		{
			result.pos = getSubPoint(from, 3);
			dir = 3;
		}
		else
		{
			result.pos = getSubPoint(from, 1);
			dir = 1;
		}
	}
	else
	{
		auto p = atan2(-1.0 + result.pixelOffset.y, -result.pixelOffset.x);
		if (p < 0)
		{
			p += 2 * M_PI;
		}
		if (p > angle)
		{
			result.pos = getSubPoint(from, 1);
			dir = 1;
		}
		else
		{
			result.pos = getSubPoint(from, 7);
			dir = 7;
		}
	}
	auto newpos = getTilePosition(result.pos, from);
	result.pixelOffset.x -= float(newpos.x) / (TILE_WIDTH / 2);
	result.pixelOffset.y -= float(newpos.y) / (TILE_HEIGHT / 2);
	result.pixelOffset.x *= (TILE_WIDTH / 2);
	result.pixelOffset.y *= (TILE_HEIGHT / 2);
	return result;
}

Map::LineSubStep Map::getLineSubStep(Point from, Point to, float angle)
{
	LineSubStep result;
	if (from == to)
	{
		result.tiles[result.count++] = from;
		return result;
	}
	//angle以向右为x、向上为y正方向的坐标系，与屏幕向下y增大的方向相反
	//向右时
	int line = std::abs(from.y % 2);
	if (angle == 0.0 || angle == 2 * M_PI)
	{
		Point pos;
		pos.x = from.x + line;
		pos.y = from.y - 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x + line;
		pos.y = from.y + 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x + 1;
		pos.y = from.y;
		result.tiles[result.count++] = pos;
	}
	//向上时
	else if (angle == static_cast<float>(M_PI / 2))
	{
		Point pos;
		pos.x = from.x - 1 + line;
		pos.y = from.y - 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x + line;
		pos.y = from.y - 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x;
		pos.y = from.y - 2;
		result.tiles[result.count++] = pos;
	}
	//向左时
	else if (angle == static_cast<float>(M_PI))
	{
		Point pos;
		pos.x = from.x - 1 + line;
		pos.y = from.y - 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x - 1 + line;
		pos.y = from.y + 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x - 1;
		pos.y = from.y;
		result.tiles[result.count++] = pos;
	}
	//向下时
	else if (angle == static_cast<float>(M_PI * 3 / 2))
	{
		Point pos;
		pos.x = from.x - 1 + line;
		pos.y = from.y + 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x + line;
		pos.y = from.y + 1;
		result.tiles[result.count++] = pos;
		pos.x = from.x;
		pos.y = from.y + 2;
		result.tiles[result.count++] = pos;
	}
	else
	{
		Point newPos = getTilePosition(to, from, { 0, 0 }, { 0, 0 });
		float newAngle = atan2(-static_cast<float>(newPos.y) * ((float)TILE_WIDTH / TILE_HEIGHT), (float)newPos.x);
		if (newAngle < 0)
		{
			newAngle += 2 * M_PI;
		}
		if (angle == atan2(1, 1))
		{
			Point pos;
			pos.x = from.x + line;
			pos.y = from.y - 1;
			result.tiles[result.count++] = pos;
		}
		else if (angle == atan2(1, -1))
		{
			Point pos;
			pos.x = from.x - 1 + line;
			pos.y = from.y - 1;
			result.tiles[result.count++] = pos;
		}
		else if (angle == atan2(-1, -1))
		{
			Point pos;
			pos.x = from.x - 1 + line;
			pos.y = from.y + 1;
			result.tiles[result.count++] = pos;
		}
		else if (angle == atan2(-1, 1))
		{
			Point pos;
			pos.x = from.x + line;
			pos.y = from.y + 1;
			result.tiles[result.count++] = pos;
		}
		else if (angle < M_PI / 4 || angle > 7 * M_PI / 4)
		{
			if (angle > M_PI)
			{
				angle -= 2 * M_PI;
			}
			if (newAngle > M_PI)
			{
				newAngle -= 2 * M_PI;
			}
			if (newAngle < angle)
			{
				Point pos;
				pos.x = from.x + line;
				pos.y = from.y + 1;
				result.tiles[result.count++] = pos;
			}
			else if (newAngle > angle)
			{
				Point pos;
				pos.x = from.x + line;
				pos.y = from.y - 1;
				result.tiles[result.count++] = pos;
			}
			else
			{
				if (angle < 0)
				{
					Point pos;
					pos.x = from.x + line;
					pos.y = from.y + 1;
					result.tiles[result.count++] = pos;
				}
				else
				{
					Point pos;
					pos.x = from.x + line;
					pos.y = from.y - 1;
					result.tiles[result.count++] = pos;
				}
			}
		}
		else if (angle > M_PI / 4 && angle < 3 * M_PI / 4)
		{
			if (newAngle < angle)
			{
				Point pos;
				pos.x = from.x + line;
				pos.y = from.y - 1;
				result.tiles[result.count++] = pos;
			}
			else if (newAngle > angle)
			{
				Point pos;
				pos.x = from.x - 1 + line;
				pos.y = from.y - 1;
				result.tiles[result.count++] = pos;
			}
			else
			{
				if (angle < M_PI / 2)
				{
					Point pos;
					pos.x = from.x + line;
					pos.y = from.y - 1;
					result.tiles[result.count++] = pos;
				}
				else
				{
					Point pos;
					pos.x = from.x - 1 + line;
					pos.y = from.y - 1;
					result.tiles[result.count++] = pos;
				}
			}
		}
		else if (angle > 3 * M_PI / 4 && angle < 5 * M_PI / 4)
		{
			if (newAngle < angle)
			{
				Point pos;
				pos.x = from.x - 1 + line;
				pos.y = from.y - 1;
				result.tiles[result.count++] = pos;
			}
			else if (newAngle > angle)
			{
				Point pos;
				pos.x = from.x - 1 + line;
				pos.y = from.y + 1;
				result.tiles[result.count++] = pos;
			}
			else
			{
				if (angle < M_PI)
				{
					Point pos;
					pos.x = from.x - 1 + line;
					pos.y = from.y - 1;
					result.tiles[result.count++] = pos;
				}
				else
				{
					Point pos;
					pos.x = from.x - 1 + line;
					pos.y = from.y + 1;
					result.tiles[result.count++] = pos;
				}
			}
		}
		else
		{
			if (newAngle < angle)
			{
				Point pos;
				pos.x = from.x - 1 + line;
				pos.y = from.y + 1;
				result.tiles[result.count++] = pos;
			}
			else if (newAngle > angle)
			{
				Point pos;
				pos.x = from.x + line;
				pos.y = from.y + 1;
				result.tiles[result.count++] = pos;
			}
			else
			{
				if (angle < M_PI * 3 / 2)
				{
					Point pos;
					pos.x = from.x - 1 + line;
					pos.y = from.y + 1;
					result.tiles[result.count++] = pos;
				}
				else
				{
					Point pos;
					pos.x = from.x + line;
					pos.y = from.y + 1;
					result.tiles[result.count++] = pos;
				}
			}
		}
	}
	return result;
}

bool Map::getSlantPath(std::vector<Point>& subStep, int line, PathMap* pathMap, Point from, Point to, int stepIndex)
{
	Point pos;
	for (int i = line - 1; i < line + 1; i++)
	{
		for (int j = -1; j < 2; j += 2)
		{
			pos.x = from.x + i;
			pos.y = from.y + j;
			if (pos == to)
			{
				pathMap->map[pos.y][pos.x].from = from;
				pathMap->map[pos.y][pos.x].index = stepIndex;
				subStep.push_back(pos);
				return true;
			}
			else if (isInMap(pathMap, pos) && canWalk(pos))
			{
				if (pathMap->map[pos.y][pos.x].index < 0)
				{
					pathMap->map[pos.y][pos.x].from = from;
					pathMap->map[pos.y][pos.x].index = stepIndex;
					auto tileCost = getTileDistance(pos, { 0, 0 }, from, { 0, 0 });
					pathMap->map[pos.y][pos.x].cost = tileCost + pathMap->map[from.y][from.x].cost;
					subStep.push_back(pos);
				}
				else if (pathMap->map[pos.y][pos.x].index == stepIndex)
				{
					auto tileCost = getTileDistance(pos, { 0, 0 }, from, { 0, 0 });
					auto totalCost = tileCost + pathMap->map[from.y][from.x].cost;
					if (pathMap->map[pos.y][pos.x].cost > totalCost)
					{
						pathMap->map[pos.y][pos.x].from = from;
						//pathMap->map[pos.y][pos.x].index = stepIndex;
						pathMap->map[pos.y][pos.x].cost = totalCost;
					}
				}
			}
		}
	}
	return false;
}

bool Map::getVHPath(std::vector<Point>& subStep, int line, PathMap* pathMap, Point from, Point to, int stepIndex)
{
	Point pos;
	for (int i = 0; i < 4; i++)
	{
		pos.x = (i - 1) % 2 + from.x;
		pos.y = ((i - 2) % 2) * 2 + from.y;
		if ((isInMap(pathMap, pos) && canWalk(pos) && (pathMap->map[pos.y][pos.x].index < 0 || pathMap->map[pos.y][pos.x].index == stepIndex)) || (pos == to))
		{
			bool canGo = false;
			if (i == 0)
			{
				Point tempPos1, tempPos2;
				tempPos1.x = from.x - 1 + line;
				tempPos1.y = from.y - 1;
				tempPos2.x = from.x - 1 + line;
				tempPos2.y = from.y + 1;
				if (canPass(tempPos1) && canPass(tempPos2))
				{
					canGo = true;
				}
			}
			else if (i == 1)
			{
				Point tempPos1, tempPos2;
				tempPos1.x = from.x - 1 + line;
				tempPos1.y = from.y - 1;
				tempPos2.x = from.x + line;
				tempPos2.y = from.y - 1;
				if (canPass(tempPos1) && canPass(tempPos2))
				{
					canGo = true;
				}
			}
			else if (i == 2)
			{
				Point tempPos1, tempPos2;
				tempPos1.x = from.x + line;
				tempPos1.y = from.y - 1;
				tempPos2.x = from.x + line;
				tempPos2.y = from.y + 1;
				if (canPass(tempPos1) && canPass(tempPos2))
				{
					canGo = true;
				}

			}
			else if (i == 3)
			{
				Point tempPos1, tempPos2;
				tempPos1.x = from.x - 1 + line;
				tempPos1.y = from.y + 1;
				tempPos2.x = from.x + line;
				tempPos2.y = from.y + 1;
				if (canPass(tempPos1) && canPass(tempPos2))
				{
					canGo = true;
				}

			}
			if (canGo)
			{
				if (pos == to)
				{
					pathMap->map[pos.y][pos.x].from = from;
					pathMap->map[pos.y][pos.x].index = stepIndex;
					subStep.push_back(pos);
					return true;
				}
				else
				{
					if (pathMap->map[pos.y][pos.x].index < 0)
					{
						pathMap->map[pos.y][pos.x].from = from;
						pathMap->map[pos.y][pos.x].index = stepIndex;
						auto tileCost = getTileDistance(pos, { 0, 0 }, from, { 0, 0 });
						pathMap->map[pos.y][pos.x].cost = tileCost + pathMap->map[from.y][from.x].cost;
						subStep.push_back(pos);
					}
					else if (pathMap->map[pos.y][pos.x].index == stepIndex)
					{
						auto tileCost = getTileDistance(pos, { 0, 0 }, from, { 0, 0 });
						auto totalCost = tileCost + pathMap->map[from.y][from.x].cost;
						if (pathMap->map[pos.y][pos.x].cost > totalCost)
						{
							pathMap->map[pos.y][pos.x].from = from;
							//pathMap->map[pos.y][pos.x].index = stepIndex;
							pathMap->map[pos.y][pos.x].cost = totalCost;
						}
					}
				}
			}
		}
	}
	return false;
}

std::vector<Point> Map::getSubStep(PathMap* pathMap, Point from, Point to, int stepIndex)
{
	std::vector<Point> subStep;
	subStep.resize(0);
	if (pathMap->map[to.y][to.x].index >= 0)
	{
		return subStep;
	}
	if (!isInMap(pathMap, from))
	{
		return subStep;
	}
	int line = std::abs(from.y % 2);

	auto dir = NPC::getDirection(from, to);
	if (dir % 2 == 0)
	{
		if (getVHPath(subStep, line, pathMap, from, to, stepIndex))
		{
			return subStep;
		}
		getSlantPath(subStep, line, pathMap, from, to, stepIndex);
	}
	else
	{
		if (getSlantPath(subStep, line, pathMap, from, to, stepIndex))
		{
			return subStep;
		}
		getVHPath(subStep, line, pathMap, from, to, stepIndex);
	}

	return subStep;

}

bool Map::compareMapHead(MapData* md)
{
	//比较文件头部数据，以确认是否为MAP文件
	if (md == nullptr)
	{
		return false;
	}

	return isMapHeader(md->head.head, MAP_HEADSTR_V3);

}
