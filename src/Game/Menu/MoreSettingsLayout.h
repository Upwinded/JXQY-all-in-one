#pragma once

#include "../../Types/ElementTypes.h"
#include <algorithm>
#include <array>
#include <string>

namespace MoreSettingsLayout
{
enum class Kind
{
	Slider,
	Choice,
	Toggle,
	Action,
	Movement
};
struct Row
{
	const char *name;
	const char *caption;
	int page;
	Kind kind;
	const char *auxiliary;
};

inline const std::array<Row, 22> &rows()
{
	static const std::array<Row, 22> values =
	{{
		{ "music", u8"音乐音量", 0, Kind::Slider, "musicMuteButton" },
		{ "sound", u8"音效音量", 0, Kind::Slider, "soundMuteButton" },
		{ "alphaOption", u8"主角半透明", 0, Kind::Toggle, "" },
		{ "themeButton", u8"界面主题", 0, Kind::Choice, "" },
		{ "worldZoomButton", u8"游戏视距", 0, Kind::Choice, "" },
		{ "messagesAvoidDialogsButton", u8"消息提示避让对话框", 0, Kind::Toggle, "" },
		{ "pointMove", u8"手指点按移动", 1, Kind::Movement, "" },
		{ "combatStanceButton", u8"主角战斗姿态", 1, Kind::Toggle, "" },
		{ "touchControlsButton", u8"虚拟按键", 1, Kind::Toggle, "" },
		{ "touchLayoutButton", u8"虚拟按键布局调整", 1, Kind::Action, "" },
		{ "gamepadBindingsButton", u8"手柄按键", 1, Kind::Action, "" },
		{ "combatEnemyTargetsButton", u8"显示敌人攻击按钮", 1, Kind::Toggle, "" },
		{ "hideNpcQuickSelectDigitsButton", u8"NPC 名称数字", 1, Kind::Toggle, "" },
		{ "ignoreRunDisabledButton", u8"忽略剧情禁跑", 1, Kind::Toggle, "" },
		{ "ignoreJumpDisabledButton", u8"忽略剧情禁跳", 1, Kind::Toggle, "" },
		{ "speed", u8"游戏速度", 2, Kind::Slider, "speedResetButton" },
		{ "experienceMultiplierButton", u8"经验倍率", 2, Kind::Choice, "" },
		{ "partyDamageReductionButton", u8"主角和伙伴减伤", 2, Kind::Choice, "" },
		{ "evadeAttachedEffectsButton", u8"闪避时避开负面", 2, Kind::Toggle, "" },
		{ "automaticSaveButton", u8"自动存档", 2, Kind::Toggle, "" },
		{ "loadingOption", u8"动态加载", 2, Kind::Toggle, "" },
		{ "cheatSettingsButton", u8"作弊设置", 2, Kind::Action, "" }
	}};
	return values;
}

struct Page
{
	Rect heading;
	std::array<Rect, 3> tabs;
	Rect body;
	Rect help;
	Rect back;
	Rect previous;
	Rect next;
	int rowHeight;
	int capacity;
	int font;
};

inline Page page(const Rect &window)
{
	const int margin = 28;
	const int width = std::max(1, window.w - margin * 2);
	constexpr int height = 44;
	const int tabWidth = std::max(1, (width - 12) / 3);
	Page result{};
	result.font = 18;
	result.heading = {window.x + margin, window.y + 12, width, 30};
	for (int index = 0; index < 3; ++index)
	{
		result.tabs[index] = {window.x + margin + index * (tabWidth + 6), window.y + 48, tabWidth, 32};
	}
	result.body = {window.x + margin, window.y + 88, width, std::max(1, window.h - 150)};
	result.help = {window.x + margin, window.y + window.h - 62, width, 20};
	const int backWidth = std::max(1, std::min(120, width - 144));
	result.back = {window.x + (window.w - backWidth) / 2, window.y + window.h - 38, backWidth, 28};
	result.rowHeight = height;
	result.capacity = std::max(1, result.body.h / height);
	result.previous = {window.x + margin, result.back.y, 64, result.back.h};
	result.next = {window.x + window.w - margin - 64, result.back.y, 64, result.back.h};
	return result;
}

struct RowGeometry
{
	Rect caption;
	Rect value;
	Rect auxiliary;
	std::array<Rect, 3> choices;
};

inline RowGeometry row(const Page &page, int index, Kind kind)
{
	const int y = page.body.y + index * page.rowHeight;
	const int captionWidth = std::min(140, page.body.w / 3);
	const int x = page.body.x + captionWidth + 8;
	const int width = std::max(1, page.body.w - captionWidth - 8);
	const int height = page.rowHeight - 8;
	RowGeometry result{};
	result.caption = {page.body.x, y, captionWidth, height};
	result.value = {x, y, width, height};
	const int choiceWidth = std::max(1, (width - 8) / 3);
	for (int index = 0; index < 3; ++index)
		result.choices[index] = {x + index * (choiceWidth + 4), y, choiceWidth, height};
	if (kind == Kind::Slider)
	{
		const int auxiliaryWidth = std::min(64, width / 3);
		result.value = {x, y + (height - 16) / 2, std::max(1, width - auxiliaryWidth - 8), 16};
		result.auxiliary = {x + width - auxiliaryWidth, y, auxiliaryWidth, height};
	}
	return result;
}
} // namespace MoreSettingsLayout
