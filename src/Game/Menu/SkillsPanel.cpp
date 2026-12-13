#include "SkillsPanel.h"
#include "../../Engine/Engine.h"
#include "../GameManager/GameManager.h"
#include "MinimapToggleButton.h"
#include "MenuResource.h"
#include <algorithm>

namespace
{
class MedicineTouchButton final : public RoundButton
{
public:
	UTime remainingCooldown = 0;
	UTime cooldownDuration = 0;
	std::string label;

protected:
	void drawItemCooldown(const Rect& destination) override
	{
		if (remainingCooldown > 0)
		{
			const auto& digits = countdownTexture.get(engine, MenuResource::formatCooldownSeconds(remainingCooldown),
				drawItem->fontSize, 0xFFFFFFFF);
			drawItem->drawCooldown(destination, MenuResource::cooldownFraction(remainingCooldown, cooldownDuration), digits);
		}
	}

	bool drawIcon() override
	{
		if (drawItem != nullptr)
		{
			return false;
		}
		if (RoundButton::drawIcon())
		{
			return true;
		}

		// Older common packages only provide the text label.
		const int font = std::max(10, std::min(rect.w, rect.h) * 2 / 5);
		const auto& image = labelTexture.get(engine, label, font, 0xFF191411);
		int width = 0, height = 0;
		if (image != nullptr && engine->getImageSize(image, width, height))
		{
			engine->drawImage(image, rect.x + (rect.w - width) / 2, rect.y + (rect.h - height) / 2);
		}
		return true;
	}

	void onDraw() override
	{
		RoundButton::onDraw();
		if (drawItem != nullptr && drawItem->strImage != nullptr)
		{
			int width = 0, height = 0;
			engine->getImageSize(drawItem->strImage, width, height);
			if (width > 0 && height > 0)
			{
				const int inset = rect.w / 5;
				const float scale = std::min({ 1.0f, static_cast<float>(rect.w - inset * 2) / width,
					static_cast<float>(rect.h / 5) / height });
				Rect quantity{ rect.x + inset, rect.y + rect.h - inset / 2 - static_cast<int>(height * scale),
					static_cast<int>(width * scale), static_cast<int>(height * scale) };
				engine->drawImage(drawItem->strImage, nullptr, &quantity);
			}
		}
	}

private:
	CachedTextTexture labelTexture;
	CachedTextTexture countdownTexture;
};
}

SkillsPanel::SkillsPanel()
{
	name = "SkillsPanel";
	init();
	setPriority(epController);
	coverMouse = false;
	canCallBack = true;
}

SkillsPanel::~SkillsPanel()
{
	freeResource();
}

void SkillsPanel::resetInput()
{
	cancelPointerInteraction();
	clickIndex = SKILL_PANEL_NONE;
	dragEndPosition = { 0, 0 };
	_jumpBtnDagging = false;
	dragBeginTime = 0;
}

void SkillsPanel::updateMedicineButton(int index, const std::shared_ptr<Item>& item, UTime remainingCooldown, UTime cooldownDuration)
{
	if (medicineBtn[index] != nullptr)
	{
		auto& button = static_cast<MedicineTouchButton&>(*medicineBtn[index]);
		button.drawItem = item;
		button.remainingCooldown = remainingCooldown;
		button.cooldownDuration = cooldownDuration;
	}
}

void SkillsPanel::initFromIni(INIReader& ini)
{
	ConfigDrivenPanel::initFromIni(ini);
	indicateImp = loadRes(ini.Get("init", "indicate", ""));
}

void SkillsPanel::onChildCallBack(PElement child)
{
	if (child == nullptr) { return; }
	result = child->getResult();
	if ((result & erClick) || (result & erMouseLDown) || (result & erDragEnd))
	{
		if (child == attackBtn)
		{
			clickIndex = SKILL_PANEL_ATTACK;
		}
		else if (child == sitBtn)
		{
			clickIndex = SKILL_PANEL_SIT;
		}
		else if (child == skillBtn[0])
		{
			clickIndex = SKILL_PANEL_SKILL1;
		}
		else if (child == skillBtn[1])
		{
			clickIndex = SKILL_PANEL_SKILL2;
		}
		else if (child == skillBtn[2])
		{
			clickIndex = SKILL_PANEL_SKILL3;
		}
		else if (child == skillBtn[3])
		{
			clickIndex = SKILL_PANEL_SKILL4;
		}
		else if (child == skillBtn[4])
		{
			clickIndex = SKILL_PANEL_SKILL5;
		}
		else if (child == rightJumpBtn)
		{
			clickIndex = SKILL_PANEL_JUMP;
		}
		else if (child == minimapButton)
		{
			clickIndex = SKILL_PANEL_MINIMAP;
		}
		else
        {
            for (int i = 0; i < SKILL_PANEL_MEDICINE_COUNT; ++i)
            {
                if (child == medicineBtn[i])
                {
                    clickIndex = SKILL_PANEL_MEDICINE_FIRST + i;
                    break;
                }
            }
            for (int i = 0; i < FASTBTN_COUNT; ++i)
            {
                if (child == fastBtn[i])
                {
                    clickIndex = SKILL_PANEL_FAST_SELECT + i;
                }
            }
		}
	}
	if ((result & erDragEnd))
	{
		auto component = std::dynamic_pointer_cast<DragRoundButton>(child);
		if (child == rightJumpBtn)
		{
			dragEndPosition = component->getDragRealPosition();
		}
		else if (child == skillBtn[0] || child == skillBtn[1] || child == skillBtn[2] || child == skillBtn[3] || child == skillBtn[4])
		{
            Point childPos = { child->rect.x, child->rect.y };
			dragEndPosition = component->getDragPosition() - childPos;
		}
	}
	if (parent != nullptr && parent->canCallBack)
	{
		parent->onChildCallBack(getMySharedPtr());
	}
}

int SkillsPanel::getDraggingSkill(Point& direction) const
{
	for (int index = 0; index < SKILL_PANEL_SKILL_COUNT; ++index)
	{
		const auto& button = skillBtn[index];
		if (button != nullptr && button->isDragging())
		{
			direction = button->getDragPosition() - Point{ button->rect.x, button->rect.y };
			return index;
		}
	}
	return SKILL_PANEL_NONE;
}

void SkillsPanel::onDraw()
{
	ConfigDrivenPanel::onDraw();
	if (rightJumpBtn && rightJumpBtn->isDragging())
	{
		drawJumpIndicate(rightJumpBtn->getDragRealPosition());
	}
	else
	{
		for (size_t i = 0; i < SKILL_PANEL_SKILL_COUNT; i++)
		{
			if (skillBtn[i] && skillBtn[i]->isDragging())
			{
                Point childPos = { skillBtn[i]->rect.x, skillBtn[i]->rect.y };
				drawIndicate(skillBtn[i]->getDragPosition() - childPos);
				break;
			}
		}
	}

}

void SkillsPanel::onUpdate()
{
	if (visible && gm != nullptr)
	{
		for (int i = 0; i < SKILL_PANEL_SKILL_COUNT; ++i)
		{
			if (skillBtn[i] != nullptr)
			{
				MenuResource::updateMagicCooldown(skillBtn[i]->drawItem, gm->magicManager, gm->magicManager.bottomIndex(i));
			}
		}
	}
	if (rightJumpBtn && rightJumpBtn->isDragging())
	{
		if (!_jumpBtnDagging)
		{
			dragBeginTime = getTime();
		}
		_jumpBtnDagging = true;
	}
	else
	{
		_jumpBtnDagging = false;
	}
}

void SkillsPanel::init()
{
	freeResource();
	loadMenuDefinition("ini\\ui\\mobile\\skills\\skills.menu.ini");

	attackBtn = getComponentByName<RoundButton>("attackBtn");
	sitBtn = getComponentByName<RoundButton>("sitBtn");
	for (size_t i = 0; i < SKILL_PANEL_SKILL_COUNT; i++)
	{
		std::string skillName = convert::formatString("skillBtn%d", i + 1);
		skillBtn[i] = getComponentByName<DragRoundButton>(skillName);
	}

	for (int i = 0; i < FASTBTN_COUNT; ++i)
	{
		std::string fastName = convert::formatString("fastBtn%d", i + 1);
		fastBtn[i] = getComponentByName<TextButton>(fastName);
		if (fastBtn[i]) fastBtn[i]->visible = false;
	}
	rightJumpBtn = getComponentByName<DragRoundButton>("rightJumpBtn");
	if (rightJumpBtn) rightJumpBtn->setIndicateImage("mpc\\character\\jump.mpc");

	minimapButton = std::make_shared<MinimapToggleButton>();
	addChild(minimapButton);

	const auto medicineBackground = loadRes("mpc\\ui\\mobile\\skill.mpc");
	const auto medicineBackgroundUp = IMP::createIMPImageFromFrame(medicineBackground, 0);
	const auto medicineBackgroundDown = IMP::createIMPImageFromFrame(medicineBackground, 1);
	for (std::size_t index = 0; index < medicineBtn.size(); ++index)
	{
		auto& button = medicineBtn[index];
		const auto medicine = std::make_shared<MedicineTouchButton>();
		button = medicine;
		button->name = "medicineBtn" + std::to_string(index + 1);
		button->canCallBack = true;
		button->image[0] = medicineBackgroundUp;
		button->image[2] = medicineBackgroundDown;
		medicine->setIcon("medicine" + std::to_string(index + 1));
		medicine->label = u8"药" + std::to_string(index + 1);
		button->visible = false;
		addChild(button);
	}

	setChildRectReferToParent();
}

void SkillsPanel::freeResource()
{
	attackBtn = nullptr;
	sitBtn = nullptr;
	medicineBtn = {};
	for (size_t i = 0; i < SKILL_PANEL_SKILL_COUNT; i++)
	{
		skillBtn[i] = nullptr;
	}
	
	for (int i = 0; i < FASTBTN_COUNT; ++i)
	{
		fastBtn[i] = nullptr;
	}
	rightJumpBtn = nullptr;
	minimapButton = nullptr;
	ConfigDrivenPanel::freeResource();
}

void SkillsPanel::drawJumpIndicate(Point pos)
{
	if (!gm->isWorldPointerReady())
	{
		return;
	}
	auto indicateJumpImp = gm->player->res.jump.imagePackage;
	if (indicateJumpImp == nullptr)
	{
		return;
	}
	int xOffset = 0, yOffset = 0;
	auto actionTime = IMP::getIMPImageActionTime(indicateJumpImp);
	auto now = (getTime() - dragBeginTime) * 2;
	actionTime = actionTime > 0 ? actionTime : 1;
	now = now % actionTime;
	auto actionSplitTime = actionTime / 3;
	actionSplitTime = actionSplitTime > 0 ? actionSplitTime : 1;
	auto state = now / actionSplitTime;
	const Point realTilePos = gm->getMousePoint(pos.x, pos.y);
	const int dir = gm->player->getDirection(realTilePos);
	Point realPos = pos;

	if (state < 2)
	{
		const Point playerCanvas = gm->player->getScreenPosition(
			gm->camera->position, gm->camera->offset);
		const PointEx start = gm->worldCanvasToScreen(
			{ static_cast<float>(playerCanvas.x), static_cast<float>(playerCanvas.y) });
		const float progress = state == 0 ? 0.0f :
			static_cast<float>(now - actionSplitTime) / actionSplitTime;
		realPos.x = static_cast<int>(std::round(start.x + progress * (pos.x - start.x)));
		realPos.y = static_cast<int>(std::round(start.y + progress * (pos.y - start.y)));
	}
	auto img = IMP::loadImageForDirection(indicateJumpImp, dir, now, &xOffset, &yOffset);
	engine->setImageAlpha(img, 128);
	engine->drawImage(img, realPos.x - xOffset, realPos.y - yOffset);
	engine->setImageAlpha(img, 255);
}


void SkillsPanel::drawIndicate(Point pos)
{
	if (indicateImp == nullptr)
	{
		return;
	}
	pos.x = (int)round((float)pos.x * MapXRatio);
	auto angle = atan2(-pos.x, pos.y);
	auto img = IMP::loadImageForTime(indicateImp, getTime());
	if (img == nullptr)
	{
		return;
	}
	int w, h;
	engine->getImageSize(img, w, h);
	Point playerPos = gm->player->getScreenPosition(gm->camera->position, gm->camera->offset);
	playerPos.y -= TILE_HEIGHT / 2;
	const PointEx anchor = gm->worldCanvasToScreen(
		{ static_cast<float>(playerPos.x), static_cast<float>(playerPos.y) });
	Rect dest;
	dest.x = static_cast<int>(std::round(anchor.x)) - w / 2;
	dest.y = static_cast<int>(std::round(anchor.y));
	dest.w = w;
	auto dx = sin(angle) * h * MapXRatio;
	auto dy = cos(angle) * h;

	dest.h = (int)round(hypot(dx, dy));
	// The source artwork has its arrowhead at the top edge. Anchor its bottom
	// edge at the player and rotate by half a turn so the arrowhead marks the
	// selected destination instead of pointing back toward the player.
	dest.y -= dest.h;
	PointEx center;
	center.x = w / 2;
	center.y = dest.h;
	engine->drawImageEx(
		img, nullptr, &dest, angle + 3.14159265358979323846, &center);
}
