#include "GamepadBindingEditor.h"
#include "../Config/Config.h"
#include "../../Engine/Engine.h"

#include <algorithm>

GamepadBindingEditor::GamepadBindingEditor(const FlatTextButtonStyle& style)
	: draft(Config::gamepadBindings), buttonStyle(style)
{
	name = "gamepad-binding-editor";
	rectFullScreen = true;
	eventOccupied = true;
	canCallBack = true;
	setPriority(epMax);
	focus.setInputAwarePresentation();
	for (auto& label : labels)
	{
		label = std::make_shared<Label>();
		label->coverMouse = false;
		label->autoShrink = true;
		label->horizontalAlignment = TextHorizontalAlignment::Center;
		label->verticalAlignment = TextVerticalAlignment::Center;
		addChild(label);
	}
	for (std::size_t i = 0; i < buttons.size(); ++i)
	{
		auto& button = buttons[i];
		button = std::make_shared<FlatTextButton>();
		button->name = "binding-" + std::to_string(i);
		addChild(button);
	}
	engine->getWindowSize(rect.w, rect.h);
	layout(0);
}

std::string GamepadBindingEditor::key(Action action) const
{
	return ControllerPromptPresenter::controlLabel(action, theme);
}

std::string GamepadBindingEditor::changeText(std::size_t index, std::size_t other) const
{
	const auto& entry = Resolver::editable[index];
	return entry.caption + std::string("    ") + key(entry.action)
		+ "    →    " + key(Resolver::editable[other].action);
}

void GamepadBindingEditor::layout(std::size_t preferred)
{
	theme = ControllerPromptPresenter::captureTheme(engine->inputActions());
	const auto active = theme;
	theme.bindings = draft;
	const auto area = engine->getLogicalSafeArea();
	const bool editing = page == Page::Actions;
	const bool list = editing || page == Page::Keys;
	const bool question = page == Page::Reset || page == Page::Discard;
	const int w = std::min(list ? 680 : 480, area.w - 16);
	const int h = std::min(list ? 530 : question ? 164 : 260, area.h - 16);
	panel = {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
	const int pad = w < 480 ? 8 : 16;
	const int gap = 6;
	const int left = panel.x + pad;
	const int width = w - pad * 2;
	const int height = std::clamp((area.h - 16) / 10, 30, 44);
	const int font = std::clamp(height / 2, 14, 18);
	const int top = panel.y + height + 28;
	const int bottom = panel.y + h - pad - height;
	const int options = bottom - height - gap;
	const int available = options - gap - top;
	capacity = available >= 6 * 38 ? 12 : 6;
	if (preferred < Resolver::editable.size()) offset = preferred / capacity * capacity;
	if (capacity == Resolver::editable.size()) offset = 0;
	const int rowHeight = available / static_cast<int>(capacity / 2);
	const auto cell = [&](int y, int column, int count, int cellHeight)
	{
		const int x = (width + gap) * column / count;
		return Rect{left + x, y, (width + gap) * (column + 1) / count - x - gap, cellHeight};
	};

	focus.clear();
	for (auto& button : buttons)
	{
		button->cancelPointerInteraction();
		button->visible = button->activated = false;
	}
	for (auto& label : labels) label->visible = false;
	std::vector<UIFocusNodeBinding> nodes;
	const auto show = [&](std::size_t index, Rect bounds, const std::string& text, bool enabled = true)
	{
		auto& button = buttons[index];
		button->rect = bounds;
		auto style = buttonStyle;
		if (!enabled)
		{
			style.normal.border.alpha = 66;
			style.normal.textColor = 0xFF938573;
			style.hovered = style.pressed = style.normal;
		}
		button->setStyle(style);
		button->setFontSize(font);
		button->setUTF8Str(text);
		button->visible = true;
		button->activated = enabled;
		if (enabled) nodes.push_back({button->name, button, [this, index]() { activate(index); }});
	};
	const auto line = [&](int index, int y, int size, const std::string& text)
	{
		auto& label = labels[index];
		label->rect = {left, y, width, index == 1 ? 24 : height};
		label->color = index == 0 ? 0xFFFFDE99 : index == 1 ? 0xFFD5C6AD : 0xFFFFF0C8;
		label->fontSize = size;
		label->setStr(text);
		label->visible = true;
	};

	std::string title = u8"手柄按键";
	std::string hint = notice;
	if (list)
	{
		if (!editing) title = std::string(u8"选择按键 · ") + Resolver::editable[selected].caption;
		if (hint.empty())
		{
			hint = editing ? ControllerPromptPresenter::controlLabel(Action::Confirm, active) + u8" 确认    "
				+ ControllerPromptPresenter::controlLabel(Action::Cancel, active) + u8" 返回    "
				+ (draft == Config::gamepadBindings ? u8"所有游戏共用" : u8"* 尚未应用")
				: u8"选择已有键位进行交换，或使用手柄录入";
		}
		for (std::size_t i = 0; i < capacity; ++i)
		{
			const auto index = offset + i;
			const auto& entry = Resolver::editable[index];
			const bool changed = draft.slotFor(entry.action) != Config::gamepadBindings.slotFor(entry.action);
			const std::string text = editing
				? std::string(changed ? "* " : "") + entry.caption + "    [ " + key(entry.action) + " ]"
				: "[ " + key(entry.action) + " ]    " + entry.caption + (index == selected ? u8"（当前）" : "");
			show(index, cell(top + static_cast<int>(i / 2) * rowHeight, i % 2, 2, rowHeight - gap), text);
		}
		const bool paged = capacity < Resolver::editable.size();
		if (paged)
		{
			title += offset == 0 ? "    1 / 2" : "    2 / 2";
			show(Previous, cell(options, 0, 4, height), u8"上一页", offset > 0);
			show(Next, cell(options, 3, 4, height), u8"下一页", offset == 0);
		}
		const Rect middle = paged ? Rect{left + (width + gap) / 4, options,
			(width + gap) * 3 / 4 - (width + gap) / 4 - gap, height} : cell(options, 0, 1, height);
		if (editing)
		{
			const auto swapped = draft.swappedConfirm() != Config::gamepadBindings.swappedConfirm();
			show(SwapConfirm, middle, std::string(swapped ? "* " : "") + u8"互换确认 / 返回    "
				+ key(Action::Confirm) + " / " + key(Action::Cancel));
			show(Back, cell(bottom, 0, 4, height), u8"返回");
			show(Defaults, cell(bottom, 1, 4, height), u8"恢复默认", draft != Resolver{});
			show(Undo, cell(bottom, 2, 4, height), u8"撤销修改", draft != Config::gamepadBindings);
			show(Apply, cell(bottom, 3, 4, height), u8"应用", draft != Config::gamepadBindings);
		}
		else
		{
			show(Record, middle, u8"手柄录入");
			show(Back, cell(bottom, 0, 1, height), u8"取消选键");
		}
	}
	else
	{
		const int center = (top + bottom) / 2;
		if (page == Page::Capture)
		{
			title = std::string(u8"录入按键 · ") + Resolver::editable[selected].caption;
			hint = key(Action::OpenSystemMenu) + u8" 或 Esc 取消录入";
			line(2, center - height, font, u8"连接手柄，松开按键后再按下新键");
			line(3, center, font, u8"面键、左右扳机、右摇杆按下，或 "
				+ key(Action::InteractAlternate) + u8" 加面键或左肩键");
			show(Back, cell(bottom, 0, 1, height), u8"取消录入");
		}
		else
		{
			std::string accept;
			if (page == Page::Exchange)
			{
				title = u8"交换按键";
				const auto& owner = Resolver::editable[replacement];
				hint = key(owner.action) + u8" 已用于「" + owner.caption + u8"」";
				line(2, center - height, font, changeText(selected, replacement));
				line(3, center, font, changeText(replacement, selected));
				accept = u8"确认交换";
			}
			else if (page == Page::Reset)
			{
				title = u8"恢复默认按键？";
				hint = u8"包括确认与返回。选择应用后生效";
				accept = u8"恢复默认";
			}
			else
			{
				title = u8"放弃尚未应用的修改？";
				hint = u8"已保存的按键不会改变";
				accept = u8"放弃并返回";
			}
			show(Back, cell(bottom, 0, 2, height), u8"取消");
			show(Accept, cell(bottom, 1, 2, height), accept);
		}
	}
	line(0, panel.y + 2, font + 4, title);
	line(1, top - 27, 14, hint);
	focus.addVisualSpatialGroup("gamepad-bindings", nodes);
	focus.setDefaultFocus(buttons[preferred]->name);
	focus.setCancelHandler([this]() { cancel(); });
	focus.setPagePreviousHandler([this]() { changePage(-1); });
	focus.setPageNextHandler([this]() { changePage(1); });
	if (!focus.focusDefault()) focus.focusNode(nodes.front().id);
}

void GamepadBindingEditor::showActions()
{
	page = Page::Actions;
	layout(selected);
}

void GamepadBindingEditor::selectSlot(Action slot)
{
	const auto owner = draft.ownerOf(slot);
	if (owner == Resolver::editable[selected].action)
	{
		showActions();
		return;
	}
	for (std::size_t i = 0; i < Resolver::editable.size(); ++i)
	{
		if (Resolver::editable[i].action != owner) continue;
		replacement = i;
		page = Page::Exchange;
		layout(Back);
		return;
	}
}

void GamepadBindingEditor::changePage(int direction)
{
	if (page != Page::Actions && page != Page::Keys) return;
	if (capacity == Resolver::editable.size() || (direction < 0 ? offset == 0 : offset != 0)) return;
	notice.clear();
	layout(direction < 0 ? 0 : capacity);
}

void GamepadBindingEditor::cancel()
{
	notice.clear();
	switch (page)
	{
	case Page::Capture:
		engine->setBindingCapture(false);
		page = Page::Keys;
		layout(Record);
		break;
	case Page::Exchange:
		page = Page::Keys;
		layout(replacement);
		break;
	case Page::Keys:
	case Page::Reset:
	case Page::Discard:
		showActions();
		break;
	case Page::Actions:
		if (draft == Config::gamepadBindings) stop(erExit);
		else
		{
			page = Page::Discard;
			layout(Back);
		}
		break;
	}
}

void GamepadBindingEditor::activate(std::size_t index)
{
	if (index >= buttons.size() || !buttons[index]->visible || !buttons[index]->activated) return;
	notice.clear();
	if (index < Resolver::editable.size())
	{
		if (page == Page::Actions)
		{
			selected = index;
			page = Page::Keys;
			layout(selected);
		}
		else selectSlot(draft.slotFor(Resolver::editable[index].action));
		return;
	}
	switch (index)
	{
	case Previous:
	case Next:
		changePage(index == Previous ? -1 : 1);
		break;
	case Back:
		cancel();
		break;
	case Record:
		page = Page::Capture;
		engine->setBindingCapture(true);
		layout(Back);
		break;
	case SwapConfirm:
		draft.swapConfirm();
		layout(SwapConfirm);
		break;
	case Defaults:
		page = Page::Reset;
		layout(Back);
		break;
	case Undo:
		draft = Config::gamepadBindings;
		showActions();
		break;
	case Apply:
		if (!Config::saveGamepadBindings(draft))
		{
			notice = u8"按键保存失败，原设置仍然有效，请重试";
			layout(Apply);
			return;
		}
		engine->setControllerBindings(draft);
		notice = u8"已应用    " + key(Action::Confirm) + u8" 确认    " + key(Action::Cancel) + u8" 返回";
		layout(Back);
		break;
	case Accept:
		if (page == Page::Discard)
		{
			stop(erExit);
			return;
		}
		if (page == Page::Reset) draft = {};
		else if (page == Page::Exchange)
		{
			draft.exchange(Resolver::editable[selected].action, Resolver::editable[replacement].action);
		}
		showActions();
		break;
	}
}

void GamepadBindingEditor::onUpdate()
{
	const auto& input = engine->inputActions();
	if (page == Page::Capture)
	{
		if (!input.capturingBinding())
		{
			page = Page::Keys;
			notice = u8"手柄连接或窗口状态已改变，已取消录入";
			layout(Record);
			return;
		}
		const auto slot = input.capturedSlot();
		if (slot == Action::OpenSystemMenu) cancel();
		else if (slot != Action::Count)
		{
			engine->setBindingCapture(false);
			selectSlot(slot);
		}
	}
	const auto current = ControllerPromptPresenter::captureTheme(input);
	if (current.south != theme.south || current.east != theme.east
		|| current.west != theme.west || current.north != theme.north)
	{
		notice.clear();
		onWindowResize(rect.w, rect.h);
	}
}

void GamepadBindingEditor::onWindowResize(int width, int height)
{
	rect = {0, 0, width, height};
	const auto current = focus.getFocusedElement();
	const auto item = std::find(buttons.begin(), buttons.end(), current);
	layout(item == buttons.end() ? Back : static_cast<std::size_t>(item - buttons.begin()));
}

void GamepadBindingEditor::onDraw()
{
	engine->fillRect(0, 0, rect.w, rect.h, 9, 12, 14, 205);
	engine->fillRect(panel.x, panel.y, panel.w, panel.h, 155, 119, 72, 255);
	engine->fillRect(panel.x + 1, panel.y + 1, panel.w - 2, panel.h - 2, 31, 26, 23, 255);
}

void GamepadBindingEditor::onExit()
{
	if (page == Page::Capture) engine->setBindingCapture(false);
	Element::onExit();
}

bool GamepadBindingEditor::onHandleEvent(AEvent& event)
{
	dispatchKeyboardUIAction(event, *this);
	return true;
}

bool GamepadBindingEditor::onHandleUIAction(UIAction action)
{
	if (page == Page::Capture)
	{
		if (action == UIAction::Cancel) cancel();
	}
	else focus.handleAction(action);
	return true;
}

void GamepadBindingEditor::onChildCallBack(PElement child)
{
	if (!child || !child->getResult(erClick)) return;
	const auto item = std::find(buttons.begin(), buttons.end(), child);
	if (item != buttons.end()) activate(static_cast<std::size_t>(item - buttons.begin()));
}
