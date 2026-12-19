#pragma once

#include "ControllerPromptPresenter.h"
#include "../../Component/FlatTextButton.h"

class GamepadBindingEditor : public Element
{
public:
	explicit GamepadBindingEditor(const FlatTextButtonStyle& style);

private:
	friend class GamepadBindingEditorTestAccess;
	using Action = GameInput::InputAction;
	using Resolver = GameInput::InputBindingResolver;
	enum class Page { Actions, Keys, Capture, Exchange, Reset, Discard };
	enum Button : std::size_t
	{
		Previous = Resolver::editable.size(), Next, SwapConfirm, Record,
		Back, Defaults, Undo, Apply, Accept, ButtonCount
	};

	void onWindowResize(int width, int height) override;
	void onUpdate() override;
	void onDraw() override;
	void onExit() override;
	bool onHandleEvent(AEvent& event) override;
	bool onHandleUIAction(UIAction action) override;
	void onChildCallBack(PElement child) override;
	void layout(std::size_t preferred);
	void activate(std::size_t index);
	void showActions();
	void selectSlot(Action slot);
	void changePage(int direction);
	void cancel();
	std::string key(Action action) const;
	std::string changeText(std::size_t index, std::size_t other) const;

	Resolver draft;
	FlatTextButtonStyle buttonStyle;
	ControllerPromptLabelTheme theme;
	UIFocusManager focus;
	std::array<std::shared_ptr<FlatTextButton>, ButtonCount> buttons;
	std::array<std::shared_ptr<Label>, 4> labels;
	Rect panel{};
	Page page = Page::Actions;
	std::size_t selected = 0;
	std::size_t replacement = 0;
	std::size_t offset = 0;
	std::size_t capacity = Resolver::editable.size();
	std::string notice;
};
