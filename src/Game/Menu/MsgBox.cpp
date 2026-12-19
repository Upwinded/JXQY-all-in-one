#include "MsgBox.h"
#include "../Config/Config.h"
#include "../GameManager/GameManager.h"
#include "BottomMenu.h"
#include "ChooseMenu.h"
#include "Dialog.h"
#include "TimerMenu.h"
#include "TopMenu.h"
#include "../../Component/TextLayout.h"

#include <algorithm>
#include <limits>

namespace
{
constexpr int MessageGap = 12;

bool overlaps(const Rect& a, const Rect& b)
{
	return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0
		&& a.x < b.x + b.w && b.x < a.x + a.w
		&& a.y < b.y + b.h && b.y < a.y + a.h;
}

Rect displayedPanel(const Element* panel)
{
	return panel && panel->visible && panel->canDraw ? panel->rect : Rect{};
}
}

MsgBox::MsgBox()
{
	name = "MsgBox";
	visible = false;
	coverMouse = false;
	needEvents = false;
	init();
}


MsgBox::~MsgBox()
{
	freeResource();
}

void MsgBox::showMessage(const std::string & str, UTime duration)
{
	if (showed && gm && gm->global.feature.qingyuUi)
	{
		pendingMessages.push_back({ str, duration });
	}
	else
	{
		startMessage(str, duration);
	}
	onUpdate();
}

void MsgBox::startMessage(const std::string& str, UTime duration)
{
	currentMessage = str;
	showinUTime = duration;
	if (duration == 0)
	{
		std::size_t characterCount = 0;
		for (const auto& line : TextLayout::wrapColorTaggedUtf8Text(
			str, std::numeric_limits<int>::max(), 0xFFFFFFFF, {}))
		{
			for (const auto& run : line)
			{
				characterCount += TextLayout::countUtf8Characters(run.text);
			}
		}
		showinUTime = static_cast<UTime>(
			std::clamp<std::size_t>(characterCount, 8, 14) * 250);
	}
	if (label == nullptr)
	{
		label = getComponentByName<Label>("label");
		if (label)
		{
			label->coverMouse = false;
			setChildRectReferToParent();
		}
	}
	if (label)
	{
		label->visible = true;
		label->activated = true;
		label->setStr(str);
	}
	beginTime = getTime();
	waitingSince.reset();
	showed = true;
}

bool MsgBox::updatePlacement()
{
	const auto moveTo = [this](const Rect& target)
	{
		if (rect.x != target.x || rect.y != target.y)
		{
			offsetRectTree(target.x - rect.x, target.y - rect.y);
		}
		return true;
	};
	Rect preferred{ configuredPosition.x, configuredPosition.y, rect.w, rect.h };
	if (!gm || !gm->menu)
	{
		return moveTo(preferred);
	}

	const auto& menu = *gm->menu;
	Rect timer{};
	if (gm->global.feature.qingyuUi && gm->timerStarted && !gm->timerHidden && menu.timerMenu)
	{
		timer = menu.timerMenu->rect;
		if (menu.bottomMenu && overlaps(preferred, timer))
		{
			preferred.y = menu.bottomMenu->rect.y - preferred.h - MessageGap;
		}
	}

	const Rect dialog = Config::messagesAvoidDialogs ? displayedPanel(menu.dialog.get()) : Rect{};
	const Rect choice = Config::messagesAvoidDialogs ? displayedPanel(menu.chooseMenu.get()) : Rect{};
	const Rect portrait = dialog.h > 0 ? menu.dialog->portraitBounds() : Rect{};
	if (!overlaps(preferred, dialog) && !overlaps(preferred, choice) &&
		!overlaps(preferred, portrait) && !overlaps(preferred, timer))
	{
		return moveTo(preferred);
	}

	// Keep the authored horizontal position even when the speaker changes sides.
	const Rect top = displayedPanel(menu.topMenu.get());
	Rect target = preferred;
	for (const Rect& panel : { dialog, choice, portrait, timer })
	{
		if (overlaps(target, panel))
		{
			target.y = std::max(0, panel.y - target.h - MessageGap);
		}
	}
	if (overlaps(target, top))
	{
		target.y = top.y + top.h;
	}
	// In a short viewport only the top edge of the portrait may be covered.
	if (target.y >= preferred.y || overlaps(target, dialog) || overlaps(target, choice) ||
		overlaps(target, timer) || (overlaps(target, portrait) && target.y + target.h > portrait.y + MessageGap))
	{
		return false;
	}
	return moveTo(target);
}

void MsgBox::onUpdate()
{
	if (!showed)
	{
		return;
	}
	const UTime currentTime = getTime();
	if (currentTime < beginTime || (waitingSince && currentTime < *waitingSince))
	{
		beginTime = currentTime;
		waitingSince.reset();
	}
	if (waitingSince)
	{
		beginTime += currentTime - *waitingSince;
		waitingSince.reset();
	}
	if (currentTime - beginTime > showinUTime)
	{
		if (pendingMessages.empty())
		{
			visible = false;
			showed = false;
			offsetRectTree(configuredPosition.x - rect.x, configuredPosition.y - rect.y);
			return;
		}
		const auto& next = pendingMessages.front();
		startMessage(next.text, next.duration);
		pendingMessages.pop_front();
	}
	visible = updatePlacement();
	if (!visible)
	{
		waitingSince = currentTime;
	}
}

void MsgBox::init()
{
	currentMessage.clear();
	pendingMessages.clear();
	waitingSince.reset();
	showed = false;
	visible = false;
	loadLayout();
}

void MsgBox::loadLayout()
{
	freeResource();
	loadMenuDefinition("ini\\ui\\message\\msgbox.menu.ini");
	configuredPosition = { rect.x, rect.y };

	label = getComponentByName<Label>("label");
	if (label)
	{
		label->coverMouse = false;
		label->autoNextLine = true;
		label->autoShrink = true;
	}
	setChildRectReferToParent();
}

void MsgBox::freeResource()
{
	// Panel::initFromIni also calls this during resize. Only release the view.
	label = nullptr;
	ConfigDrivenPanel::freeResource();
}

void MsgBox::onWindowResize(int width, int height)
{
	loadLayout();
	if (label != nullptr)
	{
		label->visible = showed;
		label->activated = showed;
		label->setStr(currentMessage);
	}
}
