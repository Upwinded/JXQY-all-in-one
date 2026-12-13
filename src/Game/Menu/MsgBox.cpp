#include "MsgBox.h"
#include "../GameManager/GameManager.h"
#include "BottomMenu.h"
#include "ChooseMenu.h"
#include "Dialog.h"
#include "TimerMenu.h"
#include "../../Component/TextLayout.h"
#include "../../Engine/Engine.h"

#include <algorithm>
#include <array>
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

	const Rect dialog = displayedPanel(menu.dialog.get());
	const Rect choice = displayedPanel(menu.chooseMenu.get());
	const Rect portrait = dialog.h > 0 ? menu.dialog->portraitBounds() : Rect{};
	const std::array<Rect, 4> obstacles{ dialog, choice, portrait, timer };
	const auto available = [&](const Rect& candidate)
	{
		return std::none_of(obstacles.begin(), obstacles.end(),
			[&](const Rect& obstacle) { return overlaps(candidate, obstacle); });
	};
	if (available(preferred))
	{
		return moveTo(preferred);
	}

	// Try the row above the story panel first. A portrait or a narrow
	// custom panel can leave room on either side of the centered position.
	int width = 0, height = 0;
	engine->getWindowSize(width, height);
	const int right = width - rect.w;
	const int bottom = height - rect.h;
	if (right < 0 || bottom < 0)
	{
		return false;
	}
	const auto tryRow = [&](int y, int gap)
	{
		Rect candidate{ right / 2, std::clamp(y, 0, bottom), rect.w, rect.h };
		if (available(candidate))
		{
			return moveTo(candidate);
		}
		for (const Rect& blocker : obstacles)
		{
			if (blocker.h <= 0 || blocker.y >= candidate.y + rect.h || blocker.y + blocker.h <= candidate.y)
			{
				continue;
			}
			for (int x : { blocker.x + blocker.w + gap, blocker.x - rect.w - gap })
			{
				candidate.x = std::clamp(x, 0, right);
				if (available(candidate))
				{
					return moveTo(candidate);
				}
			}
		}
		return false;
	};
	// Keep the usual spacing when possible, then allow an exact fit.
	for (int gap : { MessageGap, 0 })
	{
		for (const Rect& obstacle : obstacles)
		{
			if (obstacle.h > 0 && tryRow(obstacle.y - rect.h - gap, gap))
			{
				return true;
			}
		}
		for (const Rect& obstacle : obstacles)
		{
			if (obstacle.h > 0 && tryRow(obstacle.y + obstacle.h + gap, gap))
			{
				return true;
			}
		}
	}
	return false;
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
