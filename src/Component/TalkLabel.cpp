#ifndef _SCL_SECURE_NO_WARNINGS
#define _SCL_SECURE_NO_WARNINGS
#endif 
#include "TalkLabel.h"
#include "../Engine/Engine.h"
#include "../libconvert/libconvert.h"
#include "ComponentRegistry.h"
#include "TextLayout.h"
#include <iterator>
#include <regex>
#include <string_view>

namespace
{
	bool isClosingPunctuation(std::string_view character)
	{
		constexpr std::string_view punctuation = u8"，。！？：；、％…）］｝》〉】〕」』”’.,!?:;%)]}";
		return punctuation.find(character) != std::string_view::npos;
	}

	bool registeredTalkLabel = []
	{
		ComponentRegistry::getInstance().registerType("TalkLabel",
			[]() -> std::shared_ptr<BaseComponent> { return std::make_shared<TalkLabel>(); });
		return true;
	}();
}



TalkLabel::TalkLabel()
{
	name = "TalkLabel";
	setPriority(epLabel);
	coverMouse = false;
	canDrag = false;
	canDrop = false;
}


TalkLabel::~TalkLabel()
{
	freeResource();
}

void TalkLabel::initFromIni(INIReader& ini)
{
	Item::initFromIni(ini);
	// An explicit resource contract stays stable if the panel is later scaled.
	configuredLineCount = ini.GetInteger("Init", "LineCount", 0);
	configuredCharactersPerLine =
		ini.GetInteger("Init", "CharactersPerLine", 0);
	configuredLineHeight = ini.GetInteger("Init", "LineHeight", 0);
}

void TalkLabel::setTalkStr(TalkString& tString)
{
	// 保存当前页数据，重置逐字显示状态
	currentTalkData = tString;
	displayedCharCount = 0;
	renderedCharCount = 0;
	lastCharTime = getTime();
	pageComplete = (currentTalkData.talkChar.empty());
	impImage = nullptr;

	// 初始渲染0个字符（清空显示）
	renderUpToIndex(0);
}

void TalkLabel::showAllImmediately()
{
	// 立即显示所有字符，标记当前页完成
	int totalCount = static_cast<int>(currentTalkData.talkChar.size());
	if (displayedCharCount < totalCount)
	{
		displayedCharCount = totalCount;
		renderUpToIndex(displayedCharCount);
		pageComplete = true;
	}
}

void TalkLabel::restoreProgress(const TalkLabel& previous, int displayedCharacters)
{
	charInterval = previous.charInterval;
	displayedCharCount = convert_max(0, convert_min(displayedCharacters,
		static_cast<int>(currentTalkData.talkChar.size())));
	lastCharTime = getTime();
	pageComplete = displayedCharCount == static_cast<int>(currentTalkData.talkChar.size());
	renderUpToIndex(displayedCharCount);
}

void TalkLabel::renderUpToIndex(int endIndex)
{
	int totalChars = static_cast<int>(currentTalkData.talkChar.size());
	if (totalChars == 0)
	{
		return;
	}

	endIndex = convert_max(0, convert_min(endIndex, totalChars));
	_shared_image talkImage = IMP::loadImage(impImage, 0);
	int imageWidth = 0;
	int imageHeight = 0;
	const bool targetSizeMatches = talkImage != nullptr &&
		engine->getImageSize(talkImage, imageWidth, imageHeight) &&
		imageWidth == rect.w && imageHeight == rect.h;
	const bool createTarget = !targetSizeMatches ||
		endIndex < renderedCharCount;
	if (createTarget)
	{
		talkImage = nullptr;
		impImage = nullptr;
		renderedCharCount = 0;
	}

	if (endIndex == renderedCharCount && talkImage != nullptr)
	{
		return;
	}

	const bool beganDrawing = createTarget
		? engine->beginDrawTalk(rect.w, rect.h)
		: engine->beginDrawTalk(talkImage);
	if (!beganDrawing)
	{
		return;
	}

	const int lineHeight = getLineHeight();
	for (int i = renderedCharCount; i < endIndex; i++)
	{
		const TalkChar& character = currentTalkData.talkChar[i];
		engine->drawTalk(
			character.s,
			character.column * fontSize,
			character.row * lineHeight,
			fontSize,
			character.color);
	}
	auto renderedImage = engine->endDrawTalk();
	if (renderedImage == nullptr)
	{
		return;
	}
	if (talkImage == nullptr || renderedImage.get() != talkImage.get())
	{
		impImage = IMP::createIMPImageFromImage(renderedImage);
	}
	renderedCharCount = endIndex;
}

int TalkLabel::getCharactersPerLine() const
{
	if (configuredCharactersPerLine > 0)
	{
		return configuredCharactersPerLine;
	}
	if (fontSize <= 0 || rect.w <= 0)
	{
		return TALK_W_COUNT;
	}
	return convert_max(rect.w / fontSize, 1);
}

int TalkLabel::getLineHeight() const
{
	return configuredLineHeight > 0
		? configuredLineHeight
		: convert_max(fontSize, 1);
}

int TalkLabel::getCharactersPerPage() const
{
	int lines = configuredLineCount;
	if (lines <= 0)
	{
		lines = TALK_H_COUNT;
		if (getLineHeight() > 0 && rect.h > 0)
		{
			lines = convert_max(rect.h / getLineHeight(), 1);
		}
	}
	return getCharactersPerLine() * lines;
}

void TalkLabel::onUpdate()
{
	if (pageComplete || currentTalkData.talkChar.empty())
	{
		return;
	}

	UTime currentTime = getTime();
	int totalChars = static_cast<int>(currentTalkData.talkChar.size());
	int prevCount = displayedCharCount;

	// 根据时间流逝计算应该额外显示的字符数
	while (displayedCharCount < totalChars)
	{
		UTime elapsed = currentTime - lastCharTime;
		if (elapsed < charInterval)
		{
			break;
		}
		displayedCharCount++;
		lastCharTime += charInterval;
	}

	// 仅在字符数发生变化时才重新渲染，避免每帧都做昂贵的纹理操作
	if (displayedCharCount != prevCount)
	{
		renderUpToIndex(displayedCharCount);
	}

	// 检查是否已经全部显示完毕
	if (displayedCharCount >= totalChars)
	{
		pageComplete = true;
	}
}

void TalkLabel::drawItemStr()
{
	//已将字符串保存到image
}

std::vector<TalkString> TalkLabel::splitTalkString(const std::string & tString)
{
	std::string text = tString;
	std::regex reg(R"(<(enter|color=[^>]+)>|\r\n|\r|\n)", std::regex::icase);
	std::sregex_iterator end;
	
	std::vector<TalkString> result;
	// Preserve the historical empty-dialog contract without creating an empty
	// trailing page when a non-empty dialog ends exactly on a page boundary.
	result.resize(1);
	const int charactersPerLine = getCharactersPerLine();
	const int charactersPerPage = getCharactersPerPage();
	const int lineCount = convert_max(charactersPerPage / charactersPerLine, 1);
	int pageIndex = 0;
	int column = 0;
	int row = 0;
	unsigned int col = color;
	unsigned int rangeDefaultColor = color;
	bool rangeDefaultActive = false;
	size_t pos = 0;
	
	auto advanceLine = [&]()
	{
		column = 0;
		row++;
		if (row >= lineCount)
		{
			row = 0;
			pageIndex++;
		}
	};
	auto wrapBeforeCharacter = [&](std::string_view character)
	{
		const int previousPage = pageIndex;
		const int previousRow = row;
		advanceLine();
		if (pageIndex == previousPage || !isClosingPunctuation(character))
		{
			return;
		}

		// Keep closing marks with text from the preceding line on an automatic page break.
		result.resize(static_cast<std::size_t>(pageIndex) + 1);
		auto& previous = result[previousPage].talkChar;
		const auto needsPrecedingText = [](std::string_view text)
		{
			return isClosingPunctuation(text) || text == " " || text == "\t" || text == u8"　";
		};
		auto first = std::prev(previous.end());
		while (first != previous.begin() && std::prev(first)->row == previousRow && needsPrecedingText(first->s))
		{
			--first;
		}
		const auto count = std::distance(first, previous.end());
		if (first == previous.begin() || count >= charactersPerPage || needsPrecedingText(first->s))
		{
			return;
		}

		auto& next = result[pageIndex].talkChar;
		next.assign(std::make_move_iterator(first), std::make_move_iterator(previous.end()));
		previous.erase(first, previous.end());
		for (int index = 0; index < count; ++index)
		{
			next[index].row = index / charactersPerLine;
			next[index].column = index % charactersPerLine;
		}
		row = static_cast<int>(count) / charactersPerLine;
		column = static_cast<int>(count) % charactersPerLine;
	};
	auto appendText = [&](const std::string& content)
	{
		for (size_t k = 0; k < content.length();)
		{
			unsigned char c = content[k];
			size_t utf8Len = convert_max(
				convert::GetUtf8CharLength(c), 1);
			utf8Len = convert_min(
				utf8Len, content.length() - k);
			const auto characterText = std::string_view(content).substr(k, utf8Len);
			if (column >= charactersPerLine)
			{
				wrapBeforeCharacter(characterText);
			}
			if (result.size() <= static_cast<size_t>(pageIndex))
			{
				result.resize(static_cast<size_t>(pageIndex) + 1);
			}
			TalkChar character;
			character.color = col;
			character.s = characterText;
			character.column = column;
			character.row = row;
			result[static_cast<size_t>(pageIndex)].talkChar.push_back(
				character);
			column++;
			k += utf8Len;
		}
	};

	auto it = std::sregex_iterator(text.begin(), text.end(), reg);
	for (; it != end; ++it)
	{
		const std::smatch& match = *it;
		std::string beforeText = text.substr(pos, match.position() - pos);
		appendText(beforeText);
		
		std::string tag = convert::lowerCase(match[1].str());
		if (tag == "enter")
		{
			column = 0;
			row = 0;
			pageIndex++;
		}
		else if (tag.empty())
		{
			advanceLine();
		}
		else if (tag == "color=beginrangedefault")
		{
			rangeDefaultColor = col;
			rangeDefaultActive = true;
		}
		else if (tag == "color=endrangedefault")
		{
			rangeDefaultActive = false;
		}
		else
		{
			(void)TextLayout::parseColorTagValue(
				std::string_view(tag).substr(6),
				rangeDefaultActive ? rangeDefaultColor : color,
				col);
		}
		
		pos = match.position() + match.length();
	}
	
	appendText(text.substr(pos));
	
	return result;
}
