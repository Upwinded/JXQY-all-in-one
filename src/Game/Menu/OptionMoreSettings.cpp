#include "../Config/GameSpeedMapping.h"
#include "../GameManager/GameManager.h"
#include "Option.h"

#include <algorithm>

void Option::initializeMoreSettings()
{
	for (const auto &definition : componentDefinitions)
	{
		if (auto component = getComponentByName(definition.name))
			component->name = definition.name;
		if (auto button = getComponentByName<FlatTextButton>(definition.name))
			settingsButtonStyles[definition.name] = button->getStyle();
	}
	settingsTabs = {getComponentByName<FlatTextButton>("soundPageButton"),
	                getComponentByName<FlatTextButton>("controlPageButton"),
	                getComponentByName<FlatTextButton>("gamePageButton")};
	movementChoices = {getComponentByName<FlatTextButton>("walkChoice"),
	                   getComponentByName<FlatTextButton>("runChoice"),
	                   getComponentByName<FlatTextButton>("automaticChoice")};
	settingsHelp = getComponentByName<Label>("settingsHelp");
	if (settingsHelp)
		settingsHelp->fontSize = 14;
	if (settingsTabs[0])
		settingsButtonStyle = settingsTabs[0]->getStyle();
	const char *tabs[] = {u8"声音画面", u8"操作体验", u8"游戏设置"};
	for (int index = 0; index < 3; ++index)
	{
		if (settingsTabs[index])
			settingsTabs[index]->setUTF8Str(tabs[index]);
	}
	const char *moves[] = {u8"默认走", u8"默认跑", u8"按体力"};
	for (int index = 0; index < 3; ++index)
	{
		if (movementChoices[index])
			movementChoices[index]->setUTF8Str(moves[index]);
	}
	for (const auto &row : MoreSettingsLayout::rows())
	{
		if (auto caption = getComponentByName<Label>(std::string(row.name) + "Caption"))
			caption->setStr(row.caption);
	}
	if (auto heading = getComponentByName<Label>("heading"))
	{
		heading->setStr(u8"更多设置");
		heading->fontSize = 22;
		heading->horizontalAlignment = TextHorizontalAlignment::Center;
		heading->verticalAlignment = TextVerticalAlignment::Center;

	}
	if (auto back = getComponentByName<FlatTextButton>("rtnBtn"))
		back->setUTF8Str(u8"返回");
	if (auto previous = getComponentByName<FlatTextButton>("previousSettingsButton"))
		previous->setUTF8Str(u8"上一页");
	if (auto next = getComponentByName<FlatTextButton>("nextSettingsButton"))
		next->setUTF8Str(u8"下一页");
}

void Option::layoutMoreSettings()
{
	const auto geometry = MoreSettingsLayout::page(rect);
	if (auto heading = getComponentByName<Label>("heading"))
		heading->rect = geometry.heading;
	if (auto frame = getComponentByName<ImageContainer>("headingFrame"))
		frame->rect = {rect.x + (rect.w - 180) / 2, rect.y + 5, 180, 42};
	if (rtnBtn)
		rtnBtn->rect = geometry.back;
	if (auto back = getComponentByName<FlatTextButton>("rtnBtn"))
		back->setFontSize(geometry.font);
	if (settingsHelp)
		settingsHelp->rect = geometry.help;
	for (int index = 0; index < 3; ++index)
	{
		if (!settingsTabs[index])
			continue;
		settingsTabs[index]->rect = geometry.tabs[index];
		settingsTabs[index]->setFontSize(geometry.font);
	}
	int visibleRow = 0;
	int rowCount = 0;
	const auto eligible = [this](const MoreSettingsLayout::Row &row)
	{
		if (row.page != settingsPage)
			return false;
		if (!this->getComponentByName(std::string(row.name) + "Caption")) return false;
		if (row.kind != MoreSettingsLayout::Kind::Movement && !this->getComponentByName(std::string(row.name))) return false;

		const std::string name = row.name;
		if (name == "automaticSaveButton")
			return gm && gm->global.feature.automaticSave;
		if (name == "touchControlsButton" || name == "combatEnemyTargetsButton")
			return gm && gm->controller;
		if (name == "themeButton")
			return File::fileExist("ini\\ui\\qingyu\\theme.ini");
		return true;
	};
	const int count =
	    static_cast<int>(std::count_if(MoreSettingsLayout::rows().begin(), MoreSettingsLayout::rows().end(), eligible));
	settingsOffsets[settingsPage] =
	    std::min(settingsOffsets[settingsPage] / geometry.capacity, (std::max(1, count) - 1) / geometry.capacity) *
	    geometry.capacity;
	for (const auto &row : MoreSettingsLayout::rows())
	{
		bool visible = eligible(row);
		if (visible)
		{
			const int index = rowCount++;
			visible =
			    index >= settingsOffsets[settingsPage] && index < settingsOffsets[settingsPage] + geometry.capacity;
		}
		auto caption = getComponentByName<Label>(std::string(row.name) + "Caption");
		auto control = getComponentByName(row.name);
		auto auxiliary = getComponentByName(row.auxiliary);
		for (const auto &element : {std::static_pointer_cast<BaseComponent>(caption), control, auxiliary})
		{
			if (element)
				element->visible = element->activated = visible;
		}
		if (row.kind == MoreSettingsLayout::Kind::Movement)
		{
			for (const auto &choice : movementChoices)
				if (choice)
					choice->visible = choice->activated = visible;
		}
		if (!visible)
			continue;
		const auto positions = MoreSettingsLayout::row(geometry, visibleRow++, row.kind);
		const int y = positions.caption.y;
		const int height = positions.caption.h;
		if (caption)
		{
			caption->rect = positions.caption;
			caption->fontSize = geometry.font;
		}
		if (row.kind == MoreSettingsLayout::Kind::Movement)
		{
			for (int index = 0; index < 3; ++index)
			{
				if (!movementChoices[index])
					continue;
				movementChoices[index]->rect = positions.choices[index];
				movementChoices[index]->setFontSize(geometry.font);
			}
		}
		else if (auto scrollbar = std::dynamic_pointer_cast<Scrollbar>(control))
		{
			scrollbar->rect = positions.value;
			if (scrollbar->slideBtn)
			{
				scrollbar->slideBtn->rect = {scrollbar->rect.x, y, 18, height};
				scrollbar->slideBeginOriginal = 0;
				scrollbar->slideEndOriginal = std::max(0, scrollbar->rect.w - 18);
				scrollbar->slideRect = scrollbar->lastRect = scrollbar->slideBtn->rect;
				scrollbar->slideBegin = scrollbar->rect.x;
				scrollbar->slideEnd = scrollbar->rect.x + scrollbar->slideEndOriginal;
				scrollbar->setPosition(scrollbar->position);
			}
			if (auxiliary)
				auxiliary->rect = positions.auxiliary;
		}
		else if (control)
		{
			control->rect = positions.value;
			if (auto button = std::dynamic_pointer_cast<FlatTextButton>(control))
				button->setFontSize(geometry.font);
		}
	}
	for (const auto &name : {"previousSettingsButton", "nextSettingsButton"})
	{
		auto button = getComponentByName<FlatTextButton>(std::string(name));
		if (!button)
			continue;
		const bool previous = std::string(name) == "previousSettingsButton";
		button->rect = previous ? geometry.previous : geometry.next;
		button->visible = rowCount > geometry.capacity;
		button->activated =
		    button->visible && (previous ? settingsOffsets[settingsPage] > 0
		                                 : settingsOffsets[settingsPage] + geometry.capacity < rowCount);
	}
}

void Option::syncMoreSettings()
{
	if (!moreSettingsMode || cheatPanelVisible)
		return;
	const auto setText = [this](const char *name, const std::string &value)
	{
		if (auto button = this->getComponentByName<FlatTextButton>(std::string(name)))
			button->setUTF8Str(value);
	};
	setText("musicMuteButton", Config::getMusicVolume() > 0 ? u8"静音" : u8"开启");
	setText("soundMuteButton", Config::getSoundVolume() > 0 ? u8"静音" : u8"开启");
	setText("speedResetButton", u8"默认");
	setText("alphaOption", Config::playerAlpha ? u8"开" : u8"关");
	setText("loadingOption", Config::loadAsync ? u8"开" : u8"关");
	setText("themeButton", Config::useQingyuUi ? u8"青玉" : u8"原版");
	setText("combatStanceButton", Config::showCombatStance ? u8"开" : u8"关");
	setText("combatEnemyTargetsButton", Config::showEnemyButtonsInCombat ? u8"开" : u8"关");
	setText("ignoreRunDisabledButton", Config::ignoreRunDisabled ? u8"开" : u8"关");
	setText("ignoreJumpDisabledButton", Config::ignoreJumpDisabled ? u8"开（不建议开启）" : u8"关（不建议开启）");
	setText("touchControlsButton", gm && gm->controller && gm->controller->areTouchControlsVisible() ? u8"开" : u8"关");
	setText("experienceMultiplierButton", std::to_string(Config::experienceMultiplier) + u8" 倍");
	setText("automaticSaveButton", Config::automaticSaveEnabled ? u8"开" : u8"关");
	setText("cheatSettingsButton", u8"进入设置");
	for (int index = 0; index < 3; ++index)
	{
		auto tabStyle = settingsTabs[index] ? settingsButtonStyles.at(settingsTabs[index]->name) : settingsButtonStyle;
		if (settingsPage == index)
			tabStyle.normal = tabStyle.pressed;
		if (settingsTabs[index])
			settingsTabs[index]->setStyle(tabStyle);
		auto choiceStyle = movementChoices[index] ? settingsButtonStyles.at(movementChoices[index]->name) : settingsButtonStyle;
		if (static_cast<int>(Config::touchMoveMode) == index)
			choiceStyle.normal = choiceStyle.pressed;
		if (movementChoices[index])
			movementChoices[index]->setStyle(choiceStyle);
	}
	if (settingsHelp)
	{
		const char *moveHelp[] = {u8"手指点按优先步行；鼠标仍按 Shift 跑步。",
		                          u8"手指点按允许时跑步，体力不足则步行。",
		                          u8"手指点按时，体力够跑完整路线才跑。"};
		settingsHelp->setStr(settingsPage == 1   ? moveHelp[static_cast<int>(Config::touchMoveMode)]
		                     : settingsPage == 0 ? u8"界面主题在重新进入游戏后生效。"
		                                         : u8"作弊设置仅本次运行有效。其他设置自动保存。");
		if (const auto jump = getComponentByName("ignoreJumpDisabledButton"); jump && jump->visible)
		{
			settingsHelp->setStr(u8"忽略禁跳可能影响剧情，不建议开启。");
		}
	}
}

void Option::selectSettingsPage(int page)
{
	if (!moreSettingsMode || cheatPanelVisible)
		return;
	settingsPage = std::clamp(page, 0, 2);
	layoutMoreSettings();
	syncMoreSettings();
	configureFocus(settingsTabs[settingsPage] ? settingsTabs[settingsPage]->name : "");
}

void Option::configureMoreSettingsFocus(const std::string &preferredFocusId)
{
	focusManager.clear();
	std::vector<UIFocusNodeBinding> nodes;
	for (const auto &definition : componentDefinitions)
	{
		auto element = getComponentByName(definition.name);
		if (!element || !element->visible || !element->activated)
			continue;
		if (auto scrollbar = std::dynamic_pointer_cast<Scrollbar>(element))
		{
			nodes.push_back({definition.name,
			                 scrollbar->slideBtn,
			                 [this, name = definition.name]()
			                 {
				                 activateMoreSetting(name == "music"   ? "musicMuteButton"
				                                     : name == "sound" ? "soundMuteButton"
				                                                       : "speedResetButton");
			                 },
			                 {},
			                 {},
			                 [this, scrollbar](UIFocusDirection direction)
			                 {
				                 return direction == UIFocusDirection::Left    ? adjustScrollbar(scrollbar, -1)
				                        : direction == UIFocusDirection::Right ? adjustScrollbar(scrollbar, 1)
				                                                               : false;
			                 }});
		}
		else if (std::dynamic_pointer_cast<FlatTextButton>(element))
		{
			nodes.push_back(
			    {definition.name, element, [this, name = definition.name]() { activateMoreSetting(name); }});
		}
	}
	focusManager.addVisualSpatialGroup("more-settings", nodes);
	focusManager.setDefaultFocus(settingsTabs[settingsPage] ? settingsTabs[settingsPage]->name : "rtnBtn");
	focusManager.setCancelHandler([this]() { closeMenu(); });
	if (!focusManager.focusNode(preferredFocusId))
		focusManager.focusDefault();
}

void Option::activateMoreSetting(const std::string &name)
{
	if (name == "previousSettingsButton" || name == "nextSettingsButton")
	{
		const int capacity = MoreSettingsLayout::page(rect).capacity;
		settingsOffsets[settingsPage] =
		    std::max(0, settingsOffsets[settingsPage] + (name == "previousSettingsButton" ? -capacity : capacity));
		layoutMoreSettings();
		syncMoreSettings();
		configureFocus("rtnBtn");
		return;
	}
	for (int index = 0; index < 3; ++index)
	{
		if (settingsTabs[index] && settingsTabs[index]->name == name)
		{
			selectSettingsPage(index);
			return;
		}
		if (movementChoices[index] && movementChoices[index]->name == name)
		{
			Config::touchMoveMode = static_cast<Config::TouchMoveMode>(index);
			Config::save();
			syncMoreSettings();
			return;
		}
	}
	if (name == "rtnBtn")
	{
		closeMenu();
		return;
	}
	if (name == "cheatSettingsButton")
	{
		openCheatPanel("", "cheatSettingsButton");
		return;
	}
	if (name == "musicMuteButton")
	{
		music->setPosition(Config::getMusicVolume() > 0 ? music->min : music->max);
		applyMusicPosition();
	}
	else if (name == "soundMuteButton")
	{
		sound->setPosition(Config::getSoundVolume() > 0 ? sound->min : sound->max);
		applySoundPosition();
	}
	else if (name == "speedResetButton")
		resetSpeedToDefault();
	else if (name == "alphaOption")
	{
		Config::playerAlpha = !Config::playerAlpha;
		Config::save();
	}
	else if (name == "loadingOption")
	{
		Config::loadAsync = !Config::loadAsync;
		Config::save();
	}
	else if (name == "combatStanceButton")
	{
		Config::showCombatStance = !Config::showCombatStance;
		Config::save();
	}
	else if (name == "combatEnemyTargetsButton")
	{
		Config::showEnemyButtonsInCombat = !Config::showEnemyButtonsInCombat;
		Config::save();
	}
	else if (name == "ignoreRunDisabledButton")
	{
		Config::ignoreRunDisabled = !Config::ignoreRunDisabled;
		Config::save();
	}
	else if (name == "ignoreJumpDisabledButton")
	{
		Config::ignoreJumpDisabled = !Config::ignoreJumpDisabled;
		Config::save();
	}
	else if (name == "themeButton")
		toggleThemeOption();
	else if (name == "experienceMultiplierButton")
		toggleExperienceMultiplierOption();
	else if (name == "automaticSaveButton")
		toggleAutomaticSaveOption();
	else if (name == "touchControlsButton")
		toggleTouchControlsOption();
	syncMoreSettings();
}

void Option::openMoreSettings()
{
	auto settings = std::make_shared<Option>(true);
	settings->setPriority(epMax);
	addChild(settings);
	settings->run();
	removeChild(settings);
	syncConfigControls();
	configureFocus("more-settings");
}
