#include "../Config/GameSpeedMapping.h"
#include "../GameManager/GameManager.h"
#include "../../Engine/Engine.h"
#include "Option.h"
#include "GamepadBindingEditor.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace
{
FlatTextButtonStyle dimmedButtonStyle(FlatTextButtonStyle style)
{
	style.normal = { { 109, 104, 91, 155 }, { 35, 34, 31, 230 }, 0xFFB2ADA0 };
	style.hovered = style.pressed = style.normal;
	return style;
}
}

void Option::initializeMoreSettings()
{
	const auto addSettingComponent = [this](const char* type, const std::string& name,
		const std::shared_ptr<BaseComponent>& component)
	{
		if (getComponentByName(name))
		{
			return;
		}
		ComponentDefinition definition{};
		definition.type = type;
		definition.name = name;
		componentDefinitions.push_back(std::move(definition));
		componentMap[name] = component;
		addChild(component);
	};
	for (const char* name : { "worldZoomButton", "messagesAvoidDialogsButton", "touchLayoutButton",
		"partyDamageReductionButton", "evadeAttachedEffectsButton", "gamepadBindingsButton" })
	{
		auto button = std::make_shared<FlatTextButton>();
		if (auto reference = getComponentByName<FlatTextButton>("soundPageButton"))
		{
			button->setStyle(reference->getStyle());
		}
		addSettingComponent("FlatTextButton", name, button);
		auto caption = std::make_shared<Label>();
		caption->coverMouse = false;
		if (auto reference = getComponentByName<Label>("themeButtonCaption"))
		{
			caption->color = reference->color;
			caption->autoShrink = reference->autoShrink;
			caption->minimumFontSize = reference->minimumFontSize;
			caption->horizontalAlignment = reference->horizontalAlignment;
			caption->verticalAlignment = reference->verticalAlignment;
		}
		if (std::string_view(name) == "touchLayoutButton")
		{
			caption->autoShrink = true;
		}
		if (std::string_view(name) == "messagesAvoidDialogsButton")
		{
			caption->autoShrink = true;
			caption->autoNextLine = true;
		}
		addSettingComponent("Label", std::string(name) + "Caption", caption);
	}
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
			return gm != nullptr;
		if (name == "touchControlsButton" || name == "combatEnemyTargetsButton" || name == "hideNpcQuickSelectDigitsButton")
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
		if (control && std::string_view(row.name) == "touchLayoutButton")
		{
			control->activated = visible && gm && gm->controller && gm->controller->areTouchControlsVisible();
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
	setText("messagesAvoidDialogsButton", Config::messagesAvoidDialogs ? u8"开" : u8"关");
	setText("gamepadBindingsButton", u8"自定义");
	setText("worldZoomButton", Config::worldZoomPercent == 150 ? u8"近 · 150%"
		: Config::worldZoomPercent == 125 ? u8"中 · 125%" : u8"原视距 · 100%");
	const bool touchControlsVisible = gm && gm->controller && gm->controller->areTouchControlsVisible();
	if (auto editor = getComponentByName<FlatTextButton>("touchLayoutButton"))
	{
		const auto& style = settingsButtonStyles.at("touchLayoutButton");
		editor->setStyle(touchControlsVisible ? style : dimmedButtonStyle(style));
		editor->setUTF8Str(touchControlsVisible ? u8"编辑" : u8"编辑（需开启虚拟按键）");
		const bool editable = editor->visible && touchControlsVisible;
		if (editor->activated != editable)
		{
			editor->activated = editable;
			if (!editable)
			{
				editor->cancelPointerInteraction();
			}
			configureMoreSettingsFocus(focusManager.getFocusedNodeId());
		}
	}
	setText("combatStanceButton", Config::showCombatStance ? u8"开" : u8"关");
	setText("combatEnemyTargetsButton", Config::showEnemyButtonsInCombat ? u8"开" : u8"关");
	setText("hideNpcQuickSelectDigitsButton", Config::hideNpcQuickSelectDigits ? u8"隐藏" : u8"保留");
	setText("ignoreRunDisabledButton", Config::ignoreRunDisabled ? u8"开" : u8"关");
	setText("ignoreJumpDisabledButton", Config::ignoreJumpDisabled ? u8"开（不建议开启）" : u8"关（不建议开启）");
	setText("touchControlsButton", touchControlsVisible ? u8"开" : u8"关");
	setText("experienceMultiplierButton", std::to_string(Config::experienceMultiplier) + u8" 倍");
	setText("partyDamageReductionButton", std::to_string(Config::partyDamageReductionPercent) + "%");
	setText("evadeAttachedEffectsButton", Config::evadeAttachedNegativeEffects ? u8"开" : u8"关");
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
		const char *moveHelp[] = {u8"手指点按优先步行；鼠标仍按 Shift 跑步",
		                          u8"手指点按允许时跑步，体力不足则步行",
		                          u8"手指点按时，体力够跑完整路线才跑"};
		settingsHelp->setStr(settingsPage == 1   ? moveHelp[static_cast<int>(Config::touchMoveMode)]
		                     : settingsPage == 0 ? u8"界面主题在重新进入游戏后生效"
		                                         : u8"作弊设置仅本次运行有效。其他设置自动保存");
		if (const auto jump = getComponentByName("ignoreJumpDisabledButton"); jump && jump->visible)
		{
			settingsHelp->setStr(u8"忽略禁跳可能影响剧情，不建议开启");
		}
		if (automaticSaveSettingFailed && automaticSaveButton && automaticSaveButton->visible)
		{
			settingsHelp->setStr(u8"自动存档设置保存失败，请重试");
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
	if (name == "touchLayoutButton")
	{
		openTouchLayout();
		return;
	}
	if (name == "gamepadBindingsButton")
	{
		openGamepadBindings();
		return;
	}
	if (name == "musicMuteButton")
	{
		toggleMusicMute();
	}
	else if (name == "soundMuteButton")
	{
		toggleSoundMute();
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
	else if (name == "hideNpcQuickSelectDigitsButton")
	{
		Config::hideNpcQuickSelectDigits = !Config::hideNpcQuickSelectDigits;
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
	else if (name == "messagesAvoidDialogsButton")
	{
		const bool previous = Config::messagesAvoidDialogs;
		Config::messagesAvoidDialogs = !previous;
		if (!Config::save())
		{
			Config::messagesAvoidDialogs = previous;
			syncMoreSettings();
			if (settingsHelp)
			{
				settingsHelp->setStr(u8"消息提示设置保存失败，请重试");
			}
			return;
		}
	}
	else if (name == "worldZoomButton")
	{
		const int previousZoom = Config::worldZoomPercent;
		Config::worldZoomPercent = previousZoom == 100 ? 125 : previousZoom == 125 ? 150 : 100;
		if (!Config::save())
		{
			Config::worldZoomPercent = previousZoom;
			syncMoreSettings();
			if (settingsHelp)
			{
				settingsHelp->setStr(u8"视距设置保存失败，请重试");
			}
			return;
		}
	}
	else if (name == "experienceMultiplierButton")
		toggleExperienceMultiplierOption();
	else if (name == "partyDamageReductionButton" || name == "evadeAttachedEffectsButton")
	{
		const int previousReduction = Config::partyDamageReductionPercent;
		const bool previousEvasion = Config::evadeAttachedNegativeEffects;
		if (name == "partyDamageReductionButton")
		{
			Config::partyDamageReductionPercent = (previousReduction + 10) % 60;
		}
		else
		{
			Config::evadeAttachedNegativeEffects = !previousEvasion;
		}
		if (!Config::save())
		{
			Config::partyDamageReductionPercent = previousReduction;
			Config::evadeAttachedNegativeEffects = previousEvasion;
			syncMoreSettings();
			if (settingsHelp)
			{
				settingsHelp->setStr(u8"战斗设置保存失败，请重试");
			}
			return;
		}
	}
	else if (name == "automaticSaveButton")
		toggleAutomaticSaveOption();
	else if (name == "touchControlsButton")
	{
		toggleTouchControlsOption();
		layoutMoreSettings();
		configureFocus("touchControlsButton");
	}
	syncMoreSettings();
}

void Option::openGamepadBindings()
{
	auto editor = std::make_shared<GamepadBindingEditor>(settingsButtonStyle);
	addChild(editor);
	editor->run();
	removeChild(editor);
	configureFocus("gamepadBindingsButton");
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

namespace
{
class TouchLayoutEditor : public Element
{
public:
	TouchLayoutEditor(GameController& controller, int medicineSlotCount, const FlatTextButtonStyle& style)
		: controller(controller), medicineSlotCount(std::clamp(medicineSlotCount, 0, 3)),
		  draft(Config::touchLayout), buttonStyle(style)
	{
		name = "touch-layout-editor";
		rectFullScreen = true;
		eventOccupied = true;
		canCallBack = true;
		setPriority(epMax);
		setPointerEventPreviewEnabled(true);
		for (auto& button : buttons)
		{
			button = std::make_shared<FlatTextButton>();
			button->setFontSize(16);
			button->setStyle(style);
			addChild(button);
		}
		buttons[Shrink]->setUTF8Str(u8"缩小");
		buttons[Enlarge]->setUTF8Str(u8"放大");
		buttons[Reset]->setUTF8Str(u8"恢复位置");
		buttons[Cancel]->setUTF8Str(u8"取消");
		buttons[Apply]->setUTF8Str(u8"应用");
		int width = 0;
		int height = 0;
		engine->getWindowSize(width, height);
		rect = { 0, 0, width, height };
		layoutWindow();
	}

protected:
	void onWindowResize(int width, int height) override
	{
		cancelPointerInteraction();
		rect = { 0, 0, width, height };
		artworkCanvas = nullptr;
		layoutPending = true;
	}

	void onUpdate() override
	{
		if (layoutPending)
		{
			// The controller's sibling subtree may complete its resize after
			// the editor, so fetch the rebuilt control geometry next frame.
			layoutWindow();
		}
	}

private:
	void layoutWindow()
	{
		layoutPending = false;
		inputs = controller.getTouchLayoutInputs();
		safeArea = engine->getLogicalSafeArea();

		const int gap = 10;
		const int paneWidth = std::clamp(safeArea.w / 4, 144, 220);
		const int paneX = safeArea.x + safeArea.w - paneWidth - gap;
		const int paneY = safeArea.y + 44;
		const int rowHeight = std::max(1, std::min(42, (safeArea.h - 118) / 5));
		for (int index = SkillCount; index <= Binding; ++index)
		{
			buttons[index]->rect = { paneX, paneY + index * rowHeight, paneWidth, std::max(1, rowHeight - 4) };
		}
		const int half = (paneWidth - 4) / 2;
		const int sizeY = paneY + 3 * rowHeight;
		buttons[Shrink]->rect = { paneX, sizeY, half, std::max(1, rowHeight - 4) };
		buttons[Enlarge]->rect = { paneX + half + 4, sizeY, half, std::max(1, rowHeight - 4) };
		buttons[Reset]->rect = { paneX, paneY + 4 * rowHeight, paneWidth, std::max(1, rowHeight - 4) };
		const int footerY = safeArea.y + safeArea.h - 44;
		buttons[Cancel]->rect = { paneX, footerY, half, 34 };
		buttons[Apply]->rect = { paneX + half + 4, footerY, half, 34 };

		const Rect available = { safeArea.x + gap, safeArea.y + 46,
			std::max(1, paneX - safeArea.x - gap * 2), std::max(1, safeArea.h - 106) };
		const Rect& window = inputs.logicalWindow;
		const float scale = std::min(static_cast<float>(available.w) / std::max(1, window.w),
			static_cast<float>(available.h) / std::max(1, window.h));
		const int previewWidth = std::max(1, static_cast<int>(std::lround(window.w * scale)));
		const int previewHeight = std::max(1, static_cast<int>(std::lround(window.h * scale)));
		viewport = { available.x + (available.w - previewWidth) / 2,
			available.y + (available.h - previewHeight) / 2, previewWidth, previewHeight };
		updatePreview();
	}

protected:
	void onPreviewPointerEvent(AEvent& event) override
	{
		if (layoutPending)
		{
			return;
		}
		const bool mouse = event.eventType == ET_MOUSEMOTION || event.eventType == ET_MOUSEDOWN
			|| event.eventType == ET_MOUSEUP;
		const EventTouchID pointer = mouse ? static_cast<EventTouchID>(TOUCH_MOUSEID) : event.eventData;
		if (event.eventType == ET_FINGERDOWN || (event.eventType == ET_MOUSEDOWN && event.eventData == MBC_MOUSE_LEFT))
		{
			if (activePointer != TOUCH_UNTOUCHEDID || !viewport.PointInRect(event.eventX, event.eventY))
			{
				return;
			}
			for (std::size_t index = layout.controls.size(); index-- > 0;)
			{
				Rect bounds = project(layout.controls[index]);
				const float x = event.eventX - (bounds.x + bounds.w * 0.5f);
				const float y = event.eventY - (bounds.y + bounds.h * 0.5f);
				const float radius = 0.5f * std::min(bounds.w, bounds.h);
				const bool hit = index == fastInteractionsIndex
					? bounds.PointInRect(event.eventX, event.eventY)
					: radius > 0.0f && x * x + y * y <= radius * radius;
				if (hit)
				{
					selected = static_cast<int>(index);
					activePointer = pointer;
					dragStart = { event.eventX, event.eventY };
					controlStart = layout.controls[index];
					placementBeforeDrag = draft.overrides[index];
					notice.clear();
					updatePreview();
					return;
				}
			}
		}
		else if (activePointer != TOUCH_UNTOUCHEDID && activePointer == pointer)
		{
			if (event.eventType == ET_FINGERMOTION || (event.eventType == ET_MOUSEMOTION && !event.synthetic))
			{
				Rect control = controlStart;
				control.x += static_cast<int>(std::lround(
					static_cast<double>(event.eventX - dragStart.x) * inputs.logicalWindow.w / viewport.w));
				control.y += static_cast<int>(std::lround(
					static_cast<double>(event.eventY - dragStart.y) * inputs.logicalWindow.h / viewport.h));
				placeSelected(control);
			}
			else if (event.eventType == ET_FINGERUP || (event.eventType == ET_MOUSEUP && event.eventData == MBC_MOUSE_LEFT))
			{
				activePointer = TOUCH_UNTOUCHEDID;
				updatePreview();
			}
		}
	}

	bool onPointerInteractionCanceled(EventTouchID pointer) override
	{
		if (activePointer == TOUCH_UNTOUCHEDID || pointer != activePointer)
		{
			return false;
		}
		draft.overrides[selected] = placementBeforeDrag;
		activePointer = TOUCH_UNTOUCHEDID;
		updatePreview();
		return true;
	}

	void onAllPointerInteractionsCanceled() override
	{
		onPointerInteractionCanceled(activePointer);
	}

	bool onHandleEvent(AEvent& event) override
	{
		dispatchKeyboardUIAction(event, *this);
		return true;
	}

	bool onHandleUIAction(UIAction action) override
	{
		if (action == UIAction::Cancel)
		{
			stop(erExit);
		}
		else if (action == UIAction::Confirm)
		{
			apply();
		}
		return true;
	}

	void onChildCallBack(PElement child) override
	{
		if (!child || !child->getResult(erClick) || layoutPending || activePointer != TOUCH_UNTOUCHEDID)
		{
			return;
		}
		const auto found = std::find(buttons.begin(), buttons.end(), child);
		const int action = static_cast<int>(found - buttons.begin());
		notice.clear();
		switch (action)
		{
		case SkillCount:
			draft.skillCount = draft.skillCount < 5 ? draft.skillCount + 1 : 3;
			break;
		case MedicineCount:
			if (medicineSlotCount > 0)
			{
				const int count = std::min(draft.medicineCount, medicineSlotCount);
				draft.medicineCount = (count + 1) % (medicineSlotCount + 1);
			}
			break;
		case Binding:
			changeSelectedBinding();
			break;
		case Shrink:
		case Enlarge:
			resizeSelected(action == Shrink ? -1 : 1);
			break;
		case Reset:
			draft.overrides = {};
			break;
		case Cancel:
			stop(erExit);
			return;
		case Apply:
			apply();
			return;
		default:
			return;
		}
		updatePreview();
	}

	void onDraw() override
	{
		engine->fillRect(0, 0, rect.w, rect.h, 12, 16, 20, 250);
		engine->fillRect(viewport.x, viewport.y, viewport.w, viewport.h, 31, 40, 43, 255);
		drawText(titleTexture, u8"虚拟按键布局调整", safeArea.x + 12, safeArea.y + 13, 22, 0xFFFFE3B0);
		drawText(helpTexture, notice.empty() ? layout.valid
			? u8"拖动按键或交互组，选中后可放大或缩小"
			: u8"红边标出冲突。请移开按键或缩小后再应用" : notice,
			safeArea.x + 12, safeArea.y + safeArea.h - 38, 14, layout.valid ? 0xFFE8DDC4 : 0xFFFFA18F);
		if (!drawArtwork())
		{
			for (const auto& occupied : inputs.occupiedAreas)
			{
				const Rect box = project(occupied);
				engine->fillRect(box.x, box.y, box.w, box.h, 86, 94, 96, 235);
			}
		}
		for (std::size_t index = 0; index < layout.controls.size(); ++index)
		{
			Rect circle = project(layout.controls[index]);
			if (circle.w <= 0 || circle.h <= 0)
			{
				continue;
			}
			const int visualState = layout.conflicts[index] ? 2 : selected == static_cast<int>(index) ? 1 : 0;
			if (index == fastInteractionsIndex)
			{
				drawInteractionGroup(visualState);
				continue;
			}
			if (!artworkPainted[index] || visualState != 0)
			{
				if (auto image = circleTexture(visualState, artworkPainted[index]))
				{
					drawPreviewImage(image, circle);
				}
			}
			if (!artworkPainted[index])
			{
				drawCenteredText(labelTextures[index], controlLabels[index], circle);
			}
		}
	}

private:
	enum ButtonIndex
	{
		SkillCount, MedicineCount, Binding, Shrink, Enlarge, Reset, Cancel, Apply, ButtonCount
	};
	static constexpr std::size_t firstSkillIndex = TouchLayout::index(TouchLayout::Control::Skill1);
	static constexpr std::size_t firstMedicineIndex = TouchLayout::index(TouchLayout::Control::Medicine1);
	static constexpr std::size_t fastInteractionsIndex = TouchLayout::index(TouchLayout::Control::FastInteractions);
	static constexpr std::array<const char*, TouchLayout::ControlCount> controlLabels = {
		u8"摇杆", u8"普攻", "1", "2", "3", "4", "5", u8"跳", u8"坐",
		u8"药1", u8"药2", u8"药3", u8"地图", u8"附近交互"
	};
	GameController& controller;
	int medicineSlotCount;
	TouchLayout::Settings draft;
	const FlatTextButtonStyle buttonStyle;
	TouchLayout::Inputs inputs;
	TouchLayout::Layout layout;
	std::array<std::shared_ptr<FlatTextButton>, ButtonCount> buttons;
	Rect safeArea{};
	Rect viewport{};
	bool layoutPending = false;
	int selected = -1;
	EventTouchID activePointer = TOUCH_UNTOUCHEDID;
	Point dragStart{};
	Rect controlStart{};
	std::optional<TouchLayout::Placement> placementBeforeDrag;
	std::string notice;
	_shared_image artworkCanvas;
	bool artworkDirty = true;
	bool artworkReady = false;
	std::array<bool, TouchLayout::ControlCount> artworkPainted{};
	std::array<_shared_image, 6> circles;
	std::array<CachedTextTexture, TouchLayout::ControlCount> labelTextures;
	std::array<CachedTextTexture, 4> interactionLabels;
	CachedTextTexture titleTexture;
	CachedTextTexture helpTexture;

	Rect project(const Rect& control) const
	{
		const Rect& window = inputs.logicalWindow;
		if (control.w <= 0 || control.h <= 0 || window.w <= 0 || window.h <= 0)
		{
			return {};
		}
		const float x = static_cast<float>(viewport.w) / window.w;
		const float y = static_cast<float>(viewport.h) / window.h;
		return { viewport.x + static_cast<int>(std::lround((control.x - window.x) * x)),
			viewport.y + static_cast<int>(std::lround((control.y - window.y) * y)),
			static_cast<int>(std::lround(control.w * x)), static_cast<int>(std::lround(control.h * y)) };
	}

	TouchLayout::Settings displayedSettings() const
	{
		auto settings = draft;
		settings.medicineCount = std::min(draft.medicineCount, medicineSlotCount);
		return settings;
	}

	int nextSkillSlot(int selectedSlot) const
	{
		for (int step = 1; step < 5; ++step)
		{
			const int slot = (selectedSlot + step) % 5;
			if (inputs.controls[firstSkillIndex + slot].w > 0)
			{
				return slot;
			}
		}
		return -1;
	}

	void changeSelectedBinding()
	{
		const int skill = selected - static_cast<int>(firstSkillIndex);
		if (skill < 0 || skill >= 5)
		{
			return;
		}
		const int replacement = nextSkillSlot(skill);
		if (replacement < 0)
		{
			return;
		}
		auto current = std::find(draft.skillSlots.begin(), draft.skillSlots.end(), skill);
		auto next = std::find(draft.skillSlots.begin(), draft.skillSlots.end(), replacement);
		if (current != draft.skillSlots.end() && next != draft.skillSlots.end())
		{
			std::iter_swap(current, next);
			std::swap(draft.overrides[firstSkillIndex + skill], draft.overrides[firstSkillIndex + replacement]);
			selected = static_cast<int>(firstSkillIndex) + replacement;
		}
	}

	void updateButtonState(ButtonIndex index, bool enabled)
	{
		buttons[index]->activated = enabled;
		buttons[index]->setStyle(enabled ? buttonStyle : dimmedButtonStyle(buttonStyle));
	}

	void updatePreview()
	{
		const auto settings = displayedSettings();
		layout = TouchLayout::preview(inputs, settings);
		artworkDirty = true;
		buttons[SkillCount]->setUTF8Str(u8"武功键数量 · " + std::to_string(settings.skillCount));
		buttons[MedicineCount]->setUTF8Str(u8"药键数量 · " + std::to_string(settings.medicineCount));
		updateButtonState(MedicineCount, medicineSlotCount > 0);
		if (selected >= 0 && layout.controls[selected].w <= 0)
		{
			selected = -1;
		}
		const int skill = selected - static_cast<int>(firstSkillIndex);
		const int medicine = selected - static_cast<int>(firstMedicineIndex);
		if (skill >= 0 && skill < 5)
		{
			buttons[Binding]->setUTF8Str(u8"武功键 · 底栏 " + std::to_string(skill + 1));
			updateButtonState(Binding, nextSkillSlot(skill) >= 0);
		}
		else if (medicine >= 0 && medicine < settings.medicineCount)
		{
			const std::string slot = std::to_string(medicine + 1);
			buttons[Binding]->setUTF8Str(u8"药键 " + slot + u8" · 物品格 " + slot);
			updateButtonState(Binding, false);
		}
		else
		{
			buttons[Binding]->setUTF8Str(selected >= 0 ? controlLabels[selected] : u8"请选择按键");
			updateButtonState(Binding, false);
		}
		updateButtonState(Shrink, selected >= 0);
		updateButtonState(Enlarge, selected >= 0);
		updateButtonState(Apply, layout.valid && activePointer == TOUCH_UNTOUCHEDID);
	}

	void placeSelected(Rect control)
	{
		control = TouchLayout::clampCustomBounds(control, static_cast<TouchLayout::Control>(selected), inputs);
		draft.overrides[selected] = TouchLayout::toPlacement(control, inputs.logicalWindow);
		updatePreview();
	}

	void resizeSelected(int direction)
	{
		if (selected < 0)
		{
			return;
		}
		auto defaults = displayedSettings();
		defaults.overrides = {};
		const Rect original = TouchLayout::preview(inputs, defaults).controls[selected];
		const Rect current = layout.controls[selected];
		const Rect next = TouchLayout::resizeControl(static_cast<TouchLayout::Control>(selected), current, original, direction);
		if (next.w != current.w)
		{
			placeSelected(next);
		}
	}

	void apply()
	{
		if (!layout.valid || layoutPending || activePointer != TOUCH_UNTOUCHEDID)
		{
			return;
		}
		const auto previous = Config::touchLayout;
		Config::touchLayout = draft;
		if (!Config::save())
		{
			Config::touchLayout = previous;
			notice = u8"布局保存失败，请重试";
			return;
		}
		stop(erOK);
	}

	bool drawArtwork()
	{
		if (artworkDirty)
		{
			artworkDirty = false;
			artworkReady = false;
			artworkPainted = {};
			if (artworkCanvas == nullptr && rect.w > 0 && rect.h > 0)
			{
				artworkCanvas = engine->createCanvasImage(rect.w, rect.h);
			}
			const auto original = engine->getRenderTarget();
			if (artworkCanvas && engine->setSharedImageAsRenderTarget(artworkCanvas))
			{
				engine->renderClear(31, 40, 43, 255);
				for (const auto& occupied : inputs.occupiedAreas)
				{
					engine->fillRect(occupied.x, occupied.y, occupied.w, occupied.h, 86, 94, 96, 235);
				}
				const auto painted = controller.drawTouchLayoutPreview(layout);
				if (engine->restoreImageRenderTargetAfterAcceptedOperation(original, artworkCanvas))
				{
					artworkPainted = painted;
					artworkReady = true;
				}
			}
		}
		if (artworkReady)
		{
			Rect source = inputs.logicalWindow;
			engine->drawImage(artworkCanvas, &source, &viewport);
		}
		return artworkReady;
	}

	_shared_image circleTexture(int state, bool outlineOnly)
	{
		auto& image = circles[state + (outlineOnly ? 3 : 0)];
		if (!image)
		{
			constexpr int size = 48;
			constexpr std::uint32_t colors[] = { 0xFF4B5E66, 0xFF83692E, 0xFF8B483D };
			constexpr std::uint32_t borders[] = { 0xFFB1C3C5, 0xFFFFD77A, 0xFFF7A99F };
			std::array<std::uint32_t, size * size> pixels{};
			for (int y = 0; y < size; ++y)
			{
				for (int x = 0; x < size; ++x)
				{
					const int dx = x * 2 + 1 - size;
					const int dy = y * 2 + 1 - size;
					const int distance = dx * dx + dy * dy;
					if (distance < size * size)
					{
						pixels[y * size + x] = distance > (size - 3) * (size - 3)
							? borders[state] : outlineOnly ? 0 : colors[state];
					}
				}
			}
			image = engine->createImageFromPixelData(reinterpret_cast<const uint8_t*>(pixels.data()), size, size);
		}
		return image;
	}

	void drawPreviewImage(const _shared_image& image, Rect destination)
	{
		const int left = std::max(destination.x, viewport.x);
		const int top = std::max(destination.y, viewport.y);
		const int right = std::min(destination.x + destination.w, viewport.x + viewport.w);
		const int bottom = std::min(destination.y + destination.h, viewport.y + viewport.h);
		if (left == destination.x && top == destination.y
			&& right == destination.x + destination.w && bottom == destination.y + destination.h)
		{
			engine->drawImageWithAlpha(image, nullptr, &destination, 255);
			return;
		}
		int width = 0, height = 0;
		if (right <= left || bottom <= top || !engine->getImageSize(image, width, height))
		{
			return;
		}
		Rect source{ (left - destination.x) * width / destination.w,
			(top - destination.y) * height / destination.h, 0, 0 };
		source.w = (right - destination.x) * width / destination.w - source.x;
		source.h = (bottom - destination.y) * height / destination.h - source.y;
		Rect visible{ left, top, right - left, bottom - top };
		engine->drawImageWithAlpha(image, &source, &visible, 255);
	}

	void drawInteractionGroup(int state)
	{
		static constexpr std::array<FlatButtonColor, 3> borders = {{
			{ 55, 66, 71, 255 }, { 131, 105, 46, 255 }, { 139, 72, 61, 255 }
		}};
		const auto& border = borders[state];
		for (std::size_t index = 0; index < layout.fastInteractions.size(); ++index)
		{
			const Rect row = project(layout.fastInteractions[index]);
			if (row.w <= 4 || row.h <= 4)
			{
				continue;
			}
			engine->fillRect(row.x, row.y, row.w, row.h, border.red, border.green, border.blue, border.alpha);
			engine->fillRect(row.x + 1, row.y + 1, row.w - 2, row.h - 2, 82, 97, 103, 255);
			drawCenteredText(interactionLabels[index],
				(row.w >= 56 ? u8"交互 " : "") + std::to_string(index + 1), row);
		}
	}

	void drawCenteredText(CachedTextTexture& cache, const std::string& text, const Rect& bounds)
	{
		const int fontSize = std::clamp(bounds.h - 4, 8, 13);
		const auto& image = cache.get(engine, text, fontSize, 0xFFFFFFFF);
		int width = 0, height = 0;
		if (engine->getImageSize(image, width, height) && width + 2 <= bounds.w && height <= bounds.h)
		{
			drawPreviewImage(image, { bounds.x + (bounds.w - width) / 2,
				bounds.y + (bounds.h - height) / 2, width, height });
		}
	}

	void drawText(CachedTextTexture& cache, const std::string& text, int x, int y, int font, unsigned int color)
	{
		engine->drawImageWithAlpha(cache.get(engine, text, font, color), x, y, 255);
	}
};
}

void Option::openTouchLayout()
{
	if (!gm || !gm->controller || !gm->controller->areTouchControlsVisible())
	{
		return;
	}
	auto& controller = *gm->controller;
	auto editor = std::make_shared<TouchLayoutEditor>(controller,
		std::min(gm->goodsManager.bottomCount(), GOODS_TOOLBAR_COUNT), settingsButtonStyle);
	controller.beginTouchLayoutEditing();
	addChild(editor);
	editor->run();
	removeChild(editor);
	controller.endTouchLayoutEditing();
	syncMoreSettings();
	configureFocus("touchLayoutButton");
}
