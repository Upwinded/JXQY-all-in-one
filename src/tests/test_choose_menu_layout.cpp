#include "../Component/TextLayout.h"
#include "../Game/Menu/ChooseMenuLayout.h"

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
bool check(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool isWithinViewport(const ChooseMenuLayoutRectangle& rectangle, int width, int height)
{
	if (rectangle.isEmpty())
	{
		return rectangle.width == 0 && rectangle.height == 0;
	}
	return rectangle.x >= 0
		&& rectangle.y >= 0
		&& rectangle.right() <= width
		&& rectangle.bottom() <= height;
}

bool isInside(
	const ChooseMenuLayoutRectangle& rectangle,
	const ChooseMenuLayoutRectangle& container)
{
	return rectangle.x >= container.x
		&& rectangle.y >= container.y
		&& rectangle.right() <= container.right()
		&& rectangle.bottom() <= container.bottom();
}

bool isSameRectangle(
	const ChooseMenuLayoutRectangle& actual,
	const ChooseMenuLayoutRectangle& expected)
{
	return actual.x == expected.x
		&& actual.y == expected.y
		&& actual.width == expected.width
		&& actual.height == expected.height;
}

bool checkAllRectanglesWithinViewport(
	const ChooseMenuLayoutOutput& layout,
	int width,
	int height,
	const char* message)
{
	std::vector<ChooseMenuLayoutRectangle> rectangles = {
		layout.panel,
		layout.message,
		layout.speaker,
		layout.portrait,
		layout.previousPage,
		layout.nextPage,
		layout.clear,
		layout.confirm
	};
	for (const ChooseMenuLayoutPositionedItem& item : layout.pageItems)
	{
		rectangles.push_back(item.rect);
	}
	for (const ChooseMenuLayoutRectangle& rectangle : rectangles)
	{
		if (!isWithinViewport(rectangle, width, height))
		{
			std::cerr << "FAILED: " << message
				<< " rect=" << rectangle.x << ',' << rectangle.y << ','
				<< rectangle.width << ',' << rectangle.height << '\n';
			return false;
		}
	}
	return true;
}

ChooseMenuLayoutInput makeJxqy2Input(int width, int height)
{
	ChooseMenuLayoutInput input;
	input.viewportWidth = width;
	input.viewportHeight = height;
	input.preferredPanel = { (width - 440) / 2, height - 120, 440, 120 };
	input.preferredMessage = { 36, 18, 384, 28 };
	input.preferredOption = { 36, 52, 384, 24 };
	input.messageFontSize = 17;
	input.optionFontSize = 17;
	input.speakerFontSize = 17;
	input.rowGap = 6;
	return input;
}

ChooseMenuLayoutInput makeYycsInput(int width, int height)
{
	ChooseMenuLayoutInput input;
	input.viewportWidth = width;
	input.viewportHeight = height;
	// JxqyHD positions the native panel at (width - 438) / 2, height - 208.
	input.preferredPanel = { (width - 438) / 2, height - 208, 438, 123 };
	input.preferredMessage = { 65, 30, 310, 22 };
	input.preferredOption = { 65, 52, 310, 22 };
	input.messageFontSize = 18;
	input.optionFontSize = 18;
	input.speakerFontSize = 18;
	input.rowGap = 0;
	return input;
}

bool testYycsDialogAlignedChoice()
{
	bool ok = true;
	ChooseMenuLayoutInput input = makeYycsInput(640, 480);
	input.panelAnchor = ChooseMenuPanelAnchor::PreferredBottom;
	input.compactDialogAlignedTwoChoice = true;
	input.message = u8"请选择";
	input.visibleItems = {
		{ 0, u8"选项一" },
		{ 1, u8"选项二" }
	};

	const ChooseMenuLayoutOutput layout = calculateChooseMenuLayout(input);
	ok = check(isSameRectangle(layout.panel, { 101, 272, 438, 123 }),
		"ordinary YYCS choice preserves the native dialog panel rectangle") && ok;
	ok = check(isSameRectangle(layout.message, { 166, 302, 310, 22 }),
		"ordinary YYCS choice preserves the native dialog message rectangle") && ok;
	ok = check(layout.pageItems.size() == 2
		&& isSameRectangle(layout.pageItems[0].rect, { 166, 324, 310, 22 })
		&& isSameRectangle(layout.pageItems[1].rect, { 166, 346, 310, 22 }),
		"ordinary YYCS choice follows the dialog's 22-pixel line spacing") && ok;
	ok = check(layout.pageItems.size() == 2
		&& layout.pageItems[0].originalIndex == 0
		&& layout.pageItems[1].originalIndex == 1
		&& layout.pageCount == 1
		&& layout.pageIndex == 0,
		"compact YYCS choice preserves indices without pagination") && ok;
	ok = checkAllRectanglesWithinViewport(layout, 640, 480,
		"dialog-aligned YYCS choice stays inside the 640x480 viewport") && ok;

	input.message = std::string(200, 'L');
	const ChooseMenuLayoutOutput longContentLayout = calculateChooseMenuLayout(input);
	ok = check(longContentLayout.panel.height > input.preferredPanel.height
		&& longContentLayout.panel.bottom() == layout.panel.bottom(),
		"long YYCS choice content grows upward from the original dialog bottom") && ok;
	ok = check(longContentLayout.pageItems.size() == 2
		&& longContentLayout.pageItems[0].rect.height >= 24
		&& longContentLayout.pageItems[1].rect.height >= 24,
		"responsive YYCS fallback keeps compact usable option rectangles") && ok;

	input.message = std::string(2400, 'L');
	const auto overflowingLayout = calculateChooseMenuLayout(input);
	ok = check(overflowingLayout.contentClipped && overflowingLayout.panel.y >= 10
		&& overflowingLayout.panel.bottom() == layout.panel.bottom(),
		"the YYCS dialog bottom stays fixed when content fills the vertical space") && ok;
	return ok;
}

bool testXjxqyDialogAlignedChoice()
{
	bool ok = true;
	for (const auto viewport : { std::pair<int, int>{640, 480}, {1100, 500}, {1280, 720} })
	{
		ChooseMenuLayoutInput input;
		input.viewportWidth = viewport.first;
		input.viewportHeight = viewport.second;
		input.preferredPanel = { (viewport.first - 560) / 2, viewport.second - 190, 560, 80 };
		input.preferredMessage = { 50, 14, 456, 18 };
		input.preferredOption = { 50, 32, 456, 18 };
		input.messageFontSize = 16;
		input.optionFontSize = 16;
		input.rowGap = 0;
		input.panelAnchor = ChooseMenuPanelAnchor::PreferredBottom;
		input.compactDialogAlignedTwoChoice = true;
		input.fitTextInCompactRows = true;
		input.measureText = [](const std::string& text, int size)
		{
			return std::make_pair(static_cast<int>(TextLayout::countUtf8Characters(text)) * size, size + 3);
		};
		input.message = u8"请选择游戏的难度：";
		input.visibleItems = { { 0, u8"普通" }, { 1, u8"困难" } };

		const auto compact = calculateChooseMenuLayout(input);
		const int textLeft = input.preferredPanel.x + 50;
		const int textTop = input.preferredPanel.y + 14;
		ok = check(isSameRectangle(compact.panel, input.preferredPanel),
			"stock XJXQY two-choice panel matches the original 560x80 dialog") && ok;
		ok = check(isSameRectangle(compact.message, { textLeft, textTop, 456, 19 })
			&& compact.pageItems.size() == 2
			&& isSameRectangle(compact.pageItems[0].rect, { textLeft, textTop + 19, 456, 19 })
			&& isSameRectangle(compact.pageItems[1].rect, { textLeft, textTop + 38, 456, 19 }),
			"measured XJXQY text fits the native panel without overlapping click rows") && ok;

		input.visibleItems[0].text += u8"<enter>第二行";
		const auto wrapped = calculateChooseMenuLayout(input);
		ok = check(wrapped.panel.height > compact.panel.height
			&& wrapped.panel.bottom() == compact.panel.bottom()
			&& wrapped.pageItems.size() == 2 && wrapped.pageItems[0].rect.height >= 40,
			"wrapped XJXQY choice expands above the same dialog bottom and shows both lines") && ok;
	}
	return ok;
}

bool testQingyuLowerPanelGrowth()
{
	ChooseMenuLayoutInput input;
	input.preferredPanel = {340, 400, 600, 224};
	input.preferredMessage = {40, 28, 520, 36};
	input.preferredOption = {40, 80, 520, 40};
	input.messageFontSize = 18;
	input.optionFontSize = 20;
	input.rowGap = 4;
	input.compactDialogAlignedTwoChoice = true;
	input.message = u8"请选择游戏的难易：";
	input.visibleItems = {{0, u8"难"}, {1, u8"易"}};
	const auto compact = calculateChooseMenuLayout(input);
	bool ok = check(isSameRectangle(compact.panel, input.preferredPanel)
		&& compact.pageItems.size() == 2 && compact.pageItems[0].rect.height == 40
		&& compact.pageItems[1].rect.y - compact.pageItems[0].rect.y == 44,
		"lower Qingyu two-choice panel keeps its baseline and touch row spacing");
	for (int index = 2; index < 8; ++index)
	{
		input.visibleItems.push_back({index, u8"继续旅程"});
	}
	const auto expanded = calculateChooseMenuLayout(input);
	ok = check(expanded.panel.height > compact.panel.height
		&& expanded.panel.bottom() == compact.panel.bottom()
		&& expanded.panel.y < compact.panel.y,
		"additional Qingyu choices expand upward from the same lower edge") && ok;
	input.visibleItems.resize(2);
	for (int index = 0; index < 16; ++index)
	{
		input.message += u8"这段说明用于核对文字换行后的选择框高度。";
	}
	const auto wrapped = calculateChooseMenuLayout(input);
	ok = check(wrapped.panel.height > compact.panel.height
		&& wrapped.panel.bottom() == compact.panel.bottom()
		&& wrapped.message.height > compact.message.height,
		"wrapped Qingyu prompt grows upward with the content") && ok;
	return ok;
}

bool testYuchenTalentInsets()
{
	bool ok = true;
	for (const auto viewport : { std::pair<int, int>{1280, 720}, {800, 600}, {640, 480}, {400, 360} })
	{
		ChooseMenuLayoutInput input = makeYycsInput(viewport.first, viewport.second);
		input.showSpeaker = true;
		input.speakerRight = true;
		input.speakerName = u8"酒肆老板";
		input.message = u8"……";
		for (const char* text : { u8"偷取", u8"查看友好度", u8"查看友好度上限", u8"减1000友好", u8"学习天赋【偷取】", u8"增加【偷取】经验" })
		{
			input.visibleItems.push_back({ static_cast<int>(input.visibleItems.size()), text });
		}
		const auto first = calculateChooseMenuLayout(input);
		std::vector<int> indices;
		for (int page = 0; page < first.pageCount; ++page)
		{
			input.requestedPageIndex = page;
			const auto layout = calculateChooseMenuLayout(input);
			// The real 438x123 parchment's text area is inside y=18..106.
			const int paperTop = layout.panel.y + (layout.panel.height * 18 + 122) / 123;
			const int paperBottom = layout.panel.y + layout.panel.height * 106 / 123;
			ok = check(layout.speaker.y >= paperTop + 4 && layout.message.y >= paperTop + 4,
				"speaker and prompt stay inset from the stretched parchment top") && ok;
			for (const auto& item : layout.pageItems)
			{
				indices.push_back(item.originalIndex);
				ok = check(item.rect.y >= paperTop + 4 && item.rect.bottom() <= paperBottom - 4,
					"every talent option stays inset from the stretched parchment edges") && ok;
				ok = check(item.rect.height == 24,
					"single-line talent options use compact nonoverlapping 24-pixel rows") && ok;
			}
			ok = checkAllRectanglesWithinViewport(layout, viewport.first, viewport.second,
				"talent menu and navigation stay within the viewport") && ok;
		}
		ok = check(indices == std::vector<int>({0, 1, 2, 3, 4, 5}),
			"compact talent menu preserves all six branch indices") && ok;
	}
	return ok;
}

bool testUtf8TextLayout()
{
	bool ok = true;
	ok = check(TextLayout::countUtf8Characters(u8"甲A乙") == 3,
		"UTF-8 character counting treats a multibyte code point as one character") && ok;

	const std::vector<std::string> explicitLines = TextLayout::wrapUtf8Text(
		u8"甲乙<enter>丙丁\n戊己\r\n庚辛",
		2);
	const std::vector<std::string> expectedExplicitLines = {
		u8"甲乙", u8"丙丁", u8"戊己", u8"庚辛"
	};
	ok = check(explicitLines == expectedExplicitLines,
		"exact <enter>, LF, and CRLF all create explicit text lines") && ok;

	const std::vector<std::string> wrappedLines = TextLayout::wrapUtf8Text(u8"甲乙丙丁戊", 2);
	const std::vector<std::string> expectedWrappedLines = { u8"甲乙", u8"丙丁", u8"戊" };
	ok = check(wrappedLines == expectedWrappedLines,
		"UTF-8 wrapping never cuts a multibyte character") && ok;
	const std::vector<std::string> latinWrappedLines = TextLayout::wrapUtf8Text("abcdef", 2);
	const std::vector<std::string> expectedLatinWrappedLines = { "abcde", "f" };
	ok = check(latinWrappedLines == expectedLatinWrappedLines,
		"ASCII text uses the full visible width instead of wrapping like full-width CJK text") && ok;
	const std::vector<std::string> wideLatinLines = TextLayout::wrapUtf8Text(
		std::string(48, 'a'),
		TextLayout::charactersPerLineForWidth(310, 18));
	ok = check(wideLatinLines.size() == 2 &&
		wideLatinLines[0].size() == 42 && wideLatinLines[1].size() == 6,
		"long ASCII prompts fill the native YYCS dialog width before wrapping") && ok;
	ok = check(TextLayout::wrapUtf8Text("", 20).empty(),
		"an empty string produces zero visible rows") && ok;
	ok = check(TextLayout::wrappedLineCount("", 100, 16) == 0,
		"an empty string has zero wrapped lines") && ok;
	ok = check(TextLayout::wrappedTextHeight(u8"甲乙<enter>丙丁", 100, 16, 2) == 34,
		"wrapped text height includes line gaps") && ok;
	ok = check(TextLayout::visibleWrappedLineCount(4, 32, 16) == 2,
		"fixed-height labels draw only complete lines inside their rectangle") && ok;
	ok = check(TextLayout::visibleWrappedLineCount(4, 31, 16) == 1,
		"fixed-height labels do not draw a partially clipped second line") && ok;

	const unsigned int defaultColor = 0xFF102030;
	const auto colorTaggedLines = TextLayout::wrapColorTaggedUtf8Text(
		u8"说明<color=Red>红<color=Black>黑<enter>"
		u8"<color=1,2,3,128>半<color=Default>常",
		20,
		defaultColor);
	ok = check(colorTaggedLines.size() == 2
		&& colorTaggedLines[0].size() == 3
		&& colorTaggedLines[0][0].text == u8"说明"
		&& colorTaggedLines[0][0].color == defaultColor
		&& colorTaggedLines[0][1].text == u8"红"
		&& colorTaggedLines[0][1].color == 0xFFFF0000
		&& colorTaggedLines[0][2].text == u8"黑"
		&& colorTaggedLines[0][2].color == 0xFF000000
		&& colorTaggedLines[1].size() == 2
		&& colorTaggedLines[1][0].text == u8"半"
		&& colorTaggedLines[1][0].color == 0x80010203
		&& colorTaggedLines[1][1].text == u8"常"
		&& colorTaggedLines[1][1].color == defaultColor,
		"color-tagged text matches the reference named, numeric, alpha,"
		" default-reset, and explicit-line behavior") && ok;
	const auto wrappedColorTaggedLines =
		TextLayout::wrapColorTaggedUtf8Text(
			u8"<color=255,0,255>甲乙丙", 2, defaultColor);
	ok = check(wrappedColorTaggedLines.size() == 2
		&& wrappedColorTaggedLines[0].size() == 1
		&& wrappedColorTaggedLines[0][0].text == u8"甲乙"
		&& wrappedColorTaggedLines[0][0].color == 0xFFFF00FF
		&& wrappedColorTaggedLines[1].size() == 1
		&& wrappedColorTaggedLines[1][0].text == u8"丙"
		&& wrappedColorTaggedLines[1][0].color == 0xFFFF00FF,
		"color markup is excluded from width while its color survives wrapping") && ok;
	const auto rangeDefaultLines = TextLayout::wrapColorTaggedUtf8Text(
		u8"<color=Red><color=BeginRangeDefault>红"
		u8"<color=1,2,3>数<color=Default>复"
		u8"<color=EndRangeDefault><color=Default>常",
		20,
		0x80102030);
	ok = check(rangeDefaultLines.size() == 1
		&& rangeDefaultLines[0].size() == 4
		&& rangeDefaultLines[0][0].color == 0x80FF0000
		&& rangeDefaultLines[0][1].color == 0x80010203
		&& rangeDefaultLines[0][2].color == 0x80FF0000
		&& rangeDefaultLines[0][3].color == 0x80102030,
		"color ranges preserve the contextual default and inherit its alpha") && ok;
	return ok;
}

int measureProportionalTestText(const std::string& text)
{
	if (text == "AV")
	{
		return 10;
	}
	int width = 0;
	for (unsigned char character : text)
	{
		if ((character & 0xC0) == 0x80)
		{
			continue;
		}
		width += character >= 0x80 ? 12 : character == 'W' ? 10 : character == 'i' ? 2 : 6;
	}
	return width;
}

bool testMeasuredTextLayout()
{
	bool ok = true;
	ok = check(TextLayout::wrapUtf8Text("WiWi", 14, measureProportionalTestText)
		== std::vector<std::string>({ "Wi", "Wi" }),
		"pixel wrapping uses proportional ASCII glyph widths") && ok;
	ok = check(TextLayout::wrapUtf8Text("11111", 17, measureProportionalTestText)
		== std::vector<std::string>({ "11", "11", "1" }),
		"numeric lines fit the measured pixel width") && ok;
	ok = check(TextLayout::wrapUtf8Text(u8"甲1乙", 18, measureProportionalTestText)
		== std::vector<std::string>({ u8"甲1", u8"乙" }),
		"pixel wrapping preserves UTF-8 characters and mixed-width text") && ok;
	ok = check(TextLayout::wrapUtf8Text("AV", 10, measureProportionalTestText)
		== std::vector<std::string>({ "AV" }),
		"whole-run measurement preserves kerning instead of summing isolated glyphs") && ok;
	ok = check(TextLayout::wrapUtf8Text("A\n\nB<enter>C\r\nD", 20, measureProportionalTestText)
		== std::vector<std::string>({ "A", "", "B", "C", "D" }),
		"measured wrapping retains explicit breaks and blank lines") && ok;
	ok = check(TextLayout::wrapUtf8Text("W", 2, measureProportionalTestText)
		== std::vector<std::string>({ "W" })
		&& TextLayout::wrapUtf8Text("", 20, measureProportionalTestText).empty(),
		"oversized glyphs make progress without adding empty lines") && ok;

	constexpr unsigned int defaultColor = 0xCC102030;
	const auto colored = TextLayout::wrapColorTaggedUtf8Text(
		"A<color=Red>V", 10, defaultColor, measureProportionalTestText);
	ok = check(colored.size() == 2 && colored[0].size() == 1 && colored[1].size() == 1
		&& colored[0][0].text == "A" && colored[0][0].color == defaultColor
		&& colored[1][0].text == "V" && colored[1][0].color == 0xCCFF0000,
		"different color runs measure separately just as their textures are composed") && ok;
	const auto sameColor = TextLayout::wrapColorTaggedUtf8Text(
		"<color=Red>A<color=Red>V", 10, defaultColor, measureProportionalTestText);
	ok = check(sameColor.size() == 1 && sameColor[0].size() == 1 && sameColor[0][0].text == "AV",
		"adjacent equal colors retain whole-run measurement") && ok;
	const auto multiline = TextLayout::wrapColorTaggedUtf8Text(
		"<color=Red>WW<enter><color=Default>ii", 12, defaultColor, measureProportionalTestText);
	ok = check(multiline.size() == 3 && multiline[0][0].text == "W" && multiline[1][0].text == "W"
		&& multiline[1][0].color == 0xCCFF0000 && multiline[2][0].text == "ii"
		&& multiline[2][0].color == defaultColor,
		"measured color wrapping carries colors across lines and restores the default") && ok;
	return ok;
}

bool testMeasuredChoiceLayout()
{
	ChooseMenuLayoutInput input = makeJxqy2Input(1280, 720);
	input.measureText = [](const std::string& text, int size)
	{
		return std::make_pair(measureProportionalTestText(text), size + 4);
	};
	input.message = std::string(55, 'W');
	input.visibleItems = { { 0, std::string(55, 'W') } };
	const auto layout = calculateChooseMenuLayout(input);
	bool ok = check(layout.message.height >= 44 && layout.pageItems.size() == 1
		&& layout.pageItems[0].rect.height >= 50,
		"choice prompt and options reserve measured wrap count and actual font height")
		&& checkAllRectanglesWithinViewport(layout, 1280, 720,
			"measured choice layout keeps controls inside the viewport");
	input = makeYycsInput(640, 480);
	input.panelAnchor = ChooseMenuPanelAnchor::PreferredBottom;
	input.compactDialogAlignedTwoChoice = true;
	input.message = "A";
	input.visibleItems = { { 0, "A" }, { 1, "B" } };
	input.measureText = [](const std::string& text, int size)
	{
		return std::make_pair(measureProportionalTestText(text), size + 8);
	};
	const auto tallFontLayout = calculateChooseMenuLayout(input);
	ok = check(tallFontLayout.message.height >= 26 && tallFontLayout.pageItems.size() == 2
		&& tallFontLayout.pageItems[0].rect.height >= 32,
		"native compact choices expand when actual glyph height exceeds the INI row") && ok;
	return ok;
}

bool testDesktopLayout()
{
	bool ok = true;
	ChooseMenuLayoutInput input = makeJxqy2Input(1280, 720);
	input.message = u8"第一行<enter>第二行<enter>第三行<enter>第四行<enter>第五行<enter>第六行<enter>第七行";
	for (int index = 0; index < 7; ++index)
	{
		input.visibleItems.push_back({ index, u8"这是一个普通选项" + std::to_string(index) });
	}

	const ChooseMenuLayoutOutput layout = calculateChooseMenuLayout(input);
	ok = checkAllRectanglesWithinViewport(layout, 1280, 720,
		"1280x720 layout keeps every rectangle in the viewport") && ok;
	ok = check(layout.panel.height > input.preferredPanel.height,
		"desktop panel grows to contain multiline text and all options") && ok;
	ok = check(layout.panel.bottom() == 720 - 96,
		"a stale bottom-aligned JXQY2 template is raised above the HUD") && ok;
	ok = check(layout.pageCount == 1,
		"seven desktop choices fit after the panel grows upward") && ok;
	ok = check(layout.pageItems.size() == 7,
		"all desktop choices remain visible") && ok;
	ok = check(layout.message.height >= TextLayout::wrappedTextHeight(
		input.message,
		layout.message.width,
		input.messageFontSize,
		2),
		"message rectangle contains its full wrapped text height") && ok;
	for (const ChooseMenuLayoutPositionedItem& item : layout.pageItems)
	{
		ok = check(isInside(item.rect, layout.panel),
			"desktop option click rectangle stays inside the panel") && ok;
		ok = check(item.rect.height >= 24,
			"desktop option has a compact usable click rectangle") && ok;
	}
	ok = check(layout.panel.bottom() - layout.pageItems.back().rect.bottom() >= 24,
		"desktop options keep a readable margin above the panel border") && ok;
	return ok;
}

bool testMobilePaginationAndOriginalIndices()
{
	bool ok = true;
	ChooseMenuLayoutInput input = makeYycsInput(1100, 500);
	input.message = u8"请选择";
	input.visibleItems = {
		{ 0, u8"选项一" },
		{ 1, u8"选项二" },
		{ 2, u8"选项三" },
		{ 3, u8"选项四" }
	};
	const ChooseMenuLayoutOutput compactLayout = calculateChooseMenuLayout(input);
	ok = check(compactLayout.panel.bottom() == 500 - 96,
		"an extended YYCS-style menu retains the shared HUD clearance") && ok;
	ok = check(!compactLayout.message.isEmpty() && compactLayout.message.height >= 17,
		"a short choose title always keeps a visible first line") && ok;
	ok = check(compactLayout.message.x == compactLayout.panel.x + 65 &&
		compactLayout.message.right() == compactLayout.panel.x + 375,
		"extended YYCS title stays inside the native dialog text rectangle") && ok;
	ok = check(compactLayout.message.y == compactLayout.panel.y + compactLayout.panel.height * 30 / 123 + 2,
		"single-line extended YYCS prompt is centered after applying the stretched background inset") && ok;
	ok = check(compactLayout.pageItems.size() == 4 &&
		compactLayout.pageItems.front().rect.y > compactLayout.message.y,
		"four-option YYCS layout keeps every option below the centered prompt") && ok;

	input.message = u8"一<enter>二<enter>三<enter>四<enter>五<enter>六<enter>七";
	input.visibleItems.clear();
	for (int index = 0; index < 11; ++index)
	{
		const std::string text = index == 4
			? u8"第一段<enter>第二段<enter>第三段<enter>第四段"
			: u8"比武台选项" + std::to_string(index);
		input.visibleItems.push_back({ index, text });
	}

	const ChooseMenuLayoutOutput firstPage = calculateChooseMenuLayout(input);
	ok = check(firstPage.pageCount > 1,
		"1100x500 long ChoosePlus content is split into pages") && ok;
	ok = check(!firstPage.previousPage.isEmpty() && !firstPage.nextPage.isEmpty(),
		"paginated layout provides previous and next page click rectangles") && ok;
	ok = checkAllRectanglesWithinViewport(firstPage, 1100, 500,
		"1100x500 first page stays in the viewport") && ok;
	ok = check(!firstPage.contentClipped,
		"representative mobile content is paginated without clipping") && ok;

	std::vector<int> observedOriginalIndices;
	for (int pageIndex = 0; pageIndex < firstPage.pageCount; ++pageIndex)
	{
		input.requestedPageIndex = pageIndex;
		const ChooseMenuLayoutOutput page = calculateChooseMenuLayout(input);
		ok = check(page.pageCount == firstPage.pageCount,
			"page count is stable while navigating") && ok;
		ok = check(page.pageIndex == pageIndex,
			"requested page is returned") && ok;
		ok = checkAllRectanglesWithinViewport(page, 1100, 500,
			"every 1100x500 page stays in the viewport") && ok;
		for (const ChooseMenuLayoutPositionedItem& item : page.pageItems)
		{
			observedOriginalIndices.push_back(item.originalIndex);
			const int textHeight = TextLayout::wrappedTextHeight(
				item.text,
				item.rect.width,
				input.optionFontSize,
				2);
			ok = check(item.rect.height >= textHeight + 6,
				"option click rectangle contains the full wrapped text height") && ok;
		}
	}

	std::vector<int> expectedOriginalIndices;
	for (int index = 0; index < 11; ++index)
	{
		expectedOriginalIndices.push_back(index);
	}
	ok = check(observedOriginalIndices == expectedOriginalIndices,
		"pagination preserves every original index in order without loss or duplication") && ok;
	const std::set<int> uniqueIndices(observedOriginalIndices.begin(), observedOriginalIndices.end());
	ok = check(uniqueIndices.size() == observedOriginalIndices.size(),
		"pagination does not duplicate an original index") && ok;

	input.requestedPageIndex = 999;
	const ChooseMenuLayoutOutput clampedPage = calculateChooseMenuLayout(input);
	ok = check(clampedPage.pageIndex == clampedPage.pageCount - 1,
		"out-of-range requested page clamps to the final page") && ok;
	return ok;
}

bool testEmptyItemsAndSparseOriginalIndices()
{
	bool ok = true;
	ChooseMenuLayoutInput input = makeJxqy2Input(800, 600);
	input.message = u8"请选择";
	input.visibleItems = {
		{ 1, "" },
		{ 3, u8"可见甲" },
		{ 8, u8"可见乙" }
	};

	const ChooseMenuLayoutOutput layout = calculateChooseMenuLayout(input);
	ok = check(layout.totalVisibleItems == 2,
		"empty option strings do not create clickable rows") && ok;
	ok = check(layout.pageItems.size() == 2,
		"only nonempty options are positioned") && ok;
	ok = check(layout.pageItems[0].originalIndex == 3 && layout.pageItems[1].originalIndex == 8,
		"caller-provided sparse original indices are not compressed") && ok;

	input.visibleItems = { { 4, "" } };
	const ChooseMenuLayoutOutput emptyLayout = calculateChooseMenuLayout(input);
	ok = check(emptyLayout.totalVisibleItems == 0 && emptyLayout.pageItems.empty(),
		"an all-empty option list safely produces no clickable rows") && ok;
	ok = check(emptyLayout.pageCount == 1,
		"an all-empty option list has one stable empty page") && ok;
	return ok;
}

bool testMulticolumnResizeAndChoosePlusHeader()
{
	bool ok = true;
	ChooseMenuLayoutInput input;
	input.viewportWidth = 800;
	input.viewportHeight = 600;
	input.preferredPanel = { 760, 580, 560, 80 };
	input.preferredMessage = { 50, 14, 456, 18 };
	input.preferredOption = { 50, 32, 456, 18 };
	input.messageFontSize = 16;
	input.optionFontSize = 16;
	input.speakerFontSize = 16;
	input.columnCount = 4;
	input.rowGap = 3;
	input.columnGap = 7;
	input.multipleFooter = true;
	input.showPortrait = true;
	input.showSpeaker = true;
	input.speakerRight = true;
	input.speakerName = u8"酒肆老板";
	input.message = u8"窗口缩放后仍应保持在屏幕内";
	for (int index = 0; index < 9; ++index)
	{
		input.visibleItems.push_back({ 20 + index, u8"多列选项" + std::to_string(index) });
	}

	const ChooseMenuLayoutOutput layout = calculateChooseMenuLayout(input);
	ok = checkAllRectanglesWithinViewport(layout, 800, 600,
		"800x600 resized multicolumn layout stays in the viewport") && ok;
	ok = check(isInside(layout.panel, { 0, 0, 800, 600 }),
		"oversized preferred panel position is clamped back into the viewport") && ok;
	ok = check(layout.pageItems.size() == 9,
		"all multicolumn options remain positioned") && ok;
	ok = check(layout.pageItems[0].rect.y == layout.pageItems[1].rect.y
		&& layout.pageItems[1].rect.y == layout.pageItems[2].rect.y
		&& layout.pageItems[2].rect.y == layout.pageItems[3].rect.y,
		"the first four items share one multicolumn row") && ok;
	ok = check(layout.pageItems[0].rect.right() <= layout.pageItems[1].rect.x
		&& layout.pageItems[1].rect.right() <= layout.pageItems[2].rect.x
		&& layout.pageItems[2].rect.right() <= layout.pageItems[3].rect.x,
		"multicolumn option rectangles do not overlap horizontally") && ok;
	ok = check(!layout.clear.isEmpty() && !layout.confirm.isEmpty(),
		"multiple selection exposes clear and confirm footer rectangles") && ok;
	ok = check(layout.clear.right() <= layout.confirm.x,
		"multiple selection footer controls do not overlap") && ok;
	ok = check(!layout.portrait.isEmpty() && layout.portrait.right() <= layout.speaker.x,
		"ChoosePlus portrait remains at a stable left-side position") && ok;
	ok = check(layout.speakerRight,
		"ChoosePlus speaker alignment retains the requested right-aligned name contract") && ok;
	for (const ChooseMenuLayoutPositionedItem& item : layout.pageItems)
	{
		ok = check(isInside(item.rect, layout.panel),
			"multicolumn option stays inside the resized panel") && ok;
		ok = check(item.rect.width > 0,
			"multicolumn option keeps a usable width") && ok;
	}
	return ok;
}
}

int main()
{
	bool ok = true;
	ok = testUtf8TextLayout() && ok;
	ok = testMeasuredTextLayout() && ok;
	ok = testMeasuredChoiceLayout() && ok;
	ok = testYycsDialogAlignedChoice() && ok;
	ok = testXjxqyDialogAlignedChoice() && ok;
	ok = testQingyuLowerPanelGrowth() && ok;
	ok = testYuchenTalentInsets() && ok;
	ok = testDesktopLayout() && ok;
	ok = testMobilePaginationAndOriginalIndices() && ok;
	ok = testEmptyItemsAndSparseOriginalIndices() && ok;
	ok = testMulticolumnResizeAndChoosePlusHeader() && ok;
	return ok ? 0 : 1;
}
