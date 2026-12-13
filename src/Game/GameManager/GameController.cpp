#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <array>
#include "../../Engine/Engine.h"
#include <cmath>
#include "GameController.h"
#include "GameManager.h"
#include "../Menu/BottomMenu.h"
#include "../Menu/JoystickPanel.h"
#include "../Menu/SkillsPanel.h"
#include "../Menu/TopMenu.h"
#include "../Config/Config.h"
#include "../Menu/MinimapToggleButton.h"
#include "../Menu/MapThumbnailMenu.h"
#include "../Data/MobileTouchInteraction.h"
#include "../Data/TimeStopUpdateGate.h"
#include "MenuController.h"
#include "../../Input/PhysicalInputManager.h"

namespace
{
std::array<std::shared_ptr<RoundButton>, TouchLayout::ControlCount> getTouchLayoutButtons(
	const JoystickPanel& joystick, const SkillsPanel& skills)
{
	return { joystick.joystick, skills.attackBtn, skills.skillBtn[0],
		skills.skillBtn[1], skills.skillBtn[2], skills.skillBtn[3], skills.skillBtn[4],
		skills.rightJumpBtn, skills.sitBtn, skills.medicineBtn[0], skills.medicineBtn[1],
		skills.medicineBtn[2], skills.minimapButton, nullptr };
}

bool usesTouchLayoutSize(const TouchLayout::Layout& layout, const TouchLayout::Inputs& authored, std::size_t index)
{
	const Rect& area = layout.controls[index];
	const Rect& original = authored.controls[index];
	return layout.overridden[index] || area.w != original.w || area.h != original.h;
}

std::string hideQuickSelectDigits(const std::string& name)
{
	std::string result;
	result.reserve(name.size());
	constexpr char fullWidthZero[] = u8"０";
	constexpr char fullWidthNine[] = u8"９";
	for (std::size_t index = 0; index < name.size(); ++index)
	{
		const char character = name[index];
		if (character >= '0' && character <= '9')
		{
			continue;
		}
		if (index + 2 < name.size() && character == fullWidthZero[0]
			&& name[index + 1] == fullWidthZero[1]
			&& static_cast<unsigned char>(name[index + 2]) >= static_cast<unsigned char>(fullWidthZero[2])
			&& static_cast<unsigned char>(name[index + 2]) <= static_cast<unsigned char>(fullWidthNine[2]))
		{
			index += 2;
			continue;
		}
		result.push_back(character);
	}
	if (result.size() < name.size() && result.find_first_not_of(" \t\r\n") == std::string::npos)
	{
		return "NPC";
	}
	return result;
}

bool shouldUseFastInteractionRightScript(const NPC& npc)
{
	return npc.scriptFile.empty() && !npc.scriptFileRight.empty();
}

NextDest resolveFastInteractionNPCDestinationKind(const NPC& npc, const NPC& actionActor)
{
	if (!Config::showEnemyButtonsInCombat && actionActor.fightState.get() && npc.isEnemy()
		&& npc.scriptFile.empty() && npc.scriptFileRight.empty())
	{
		return ndNone;
	}
	const bool rightOnlyScript =
		shouldUseFastInteractionRightScript(npc);
	return (npc.isEnemy() || npc.isNoneFighter()) && !rightOnlyScript
		? ndAttack
		: ndTalk;
}

std::shared_ptr<NPC> getClickedNPC(GameManager* gameManager)
{
	if (gameManager == nullptr || gameManager->npcManager == nullptr)
	{
		return nullptr;
	}
	const int index = gameManager->npcManager->clickIndex;
	if (index < 0 || static_cast<std::size_t>(index)
		>= gameManager->npcManager->npcList.size())
	{
		return nullptr;
	}
	return gameManager->npcManager->npcList[index];
}

std::shared_ptr<NPC> getPointerHitNPC(
	GameManager* gameManager, int x, int y)
{
	if (gameManager == nullptr || gameManager->npcManager == nullptr)
	{
		return nullptr;
	}

	Element* hitElement =
		gameManager->npcManager->findPointerHitTargetInTree(x, y);
	NPC* hitNPC = dynamic_cast<NPC*>(hitElement);
	if (hitNPC == nullptr)
	{
		return nullptr;
	}
	for (const std::shared_ptr<NPC>& npc :
		gameManager->npcManager->npcList)
	{
		if (npc.get() == hitNPC)
		{
			return npc;
		}
	}
	return nullptr;
}

std::shared_ptr<Object> getClickedObject(GameManager* gameManager)
{
	if (gameManager == nullptr || gameManager->objectManager == nullptr)
	{
		return nullptr;
	}
	const int index = gameManager->objectManager->clickIndex;
	if (index < 0 || static_cast<std::size_t>(index)
		>= gameManager->objectManager->objectList.size())
	{
		return nullptr;
	}
	return gameManager->objectManager->objectList[index];
}

std::shared_ptr<Object> getPointerHitObject(GameManager* gameManager, int x, int y)
{
	if (gameManager->objectManager == nullptr)
	{
		return nullptr;
	}
	Element* hit = gameManager->objectManager->findPointerHitTargetInTree(x, y);
	if (hit == nullptr)
	{
		return nullptr;
	}
	const auto& objects = gameManager->objectManager->objectList;
	const auto object = std::find_if(objects.begin(), objects.end(),
		[hit](const std::shared_ptr<Object>& candidate) { return candidate.get() == hit; });
	return object != objects.end() ? *object : nullptr;
}
}

class GameController::TouchControlsLayer final : public Element
{
public:
	explicit TouchControlsLayer(GameController& controller) : controller(controller)
	{
		name = "TouchControls";
		coverMouse = false;
		canCallBack = true;
		// Draw over the bottom bar and status column, below the other menu children.
		setPriority(epMin - 2);
	}

	void onChildCallBack(PElement child) override
	{
		if (canHandleControls())
		{
			controller.onChildCallBack(child);
		}
	}

protected:
	bool acceptsPointerContact(EventTouchID id) const override
	{
		return canHandleControls() && controller.acceptsPointerContact(id);
	}

private:
	GameController& controller;

	bool canHandleControls() const
	{
		return controller.visible && controller.activated && controller.needEvents
			&& (gm == nullptr || !gm->blocksWorldPointerInput());
	}
};

GameController::GameController()
	: touchControlsVisible(Config::showVirtualButtons)
{
	name = "GameController";
	coverMouse = true;
	rectFullScreen = true;
	canCallBack = true;
	setPriority(epController);
	setPointerEventPreviewEnabled(true);
	result = erNone;
}

GameController::~GameController()
{
	freeResource();
	removeAllChild();
}

bool GameController::shouldUpdateChild(PElement child)
{
	const bool hasActiveTimeStopper = gm != nullptr
		&& gm->effectManager != nullptr
		&& gm->effectManager->hasActiveTimeStopper();
	auto caster = hasActiveTimeStopper ? gm->effectManager->getActiveTimeStopperUser() : nullptr;
	return shouldUpdateGameControllerChildDuringTimeStop(hasActiveTimeStopper,
		gm != nullptr && child == gm->objectManager,
		gm != nullptr && child == gm->player,
		gm != nullptr && caster != nullptr && caster.get() == gm->player.get());
}

#define freeComponent(component); \
	removeChild(component); \
	if (component.get() != nullptr)\
	{\
		component = nullptr; \
	}
void GameController::freeResource()
{
	clearFriendlyMagicTargets();
	virtualControlPointerTransactions.clear();
	mouseWorldInputSuppressedUntilRelease = false;

	if (touchControlsLayer != nullptr && touchControlsLayer->parent != nullptr)
	{
		touchControlsLayer->parent->removeChild(touchControlsLayer);
	}
	touchControlsLayer.reset();
	freeComponent(joystickPanel);
	freeComponent(skillPanel);
}

void GameController::init()
{
	cancelWorldViewportInput();
	freeResource();
	controllerFocusedTarget.reset();
	worldInputContextObserved = false;
	worldInputWasEnabled = false;
	mouseWorldInputSuppressedUntilRelease = !acceptsPointerContact(TOUCH_MOUSEID);

	touchControlsLayer = std::make_shared<TouchControlsLayer>(*this);
	if (gm != nullptr && gm->menu != nullptr)
	{
		gm->menu->addChild(touchControlsLayer);
	}
	else
	{
		addChild(touchControlsLayer);
	}
	joystickPanel = std::make_shared<JoystickPanel>();
	touchControlsLayer->addChild(joystickPanel);
	skillPanel = std::make_shared<SkillsPanel>();
	touchControlsLayer->addChild(skillPanel);
	authoredTouchLayout = {};
	const auto buttons = getTouchLayoutButtons(*joystickPanel, *skillPanel);
	for (std::size_t index = 0; index < buttons.size(); ++index)
	{
		if (buttons[index] != nullptr && buttons[index]->visible)
		{
			authoredTouchLayout.controls[index] = buttons[index]->rect;
		}
	}
	for (int index = 0; index < FASTBTN_COUNT; ++index)
	{
		const auto& button = skillPanel->fastBtn[index];
		if (button != nullptr)
		{
			authoredTouchLayout.fastInteractions[index] = button->rect;
			authoredFastButtonStretch[index] = button->stretch;
			authoredFastButtonFontSize[index] = button->getFontSize();
		}
	}

	if (skillPanel != nullptr && gm != nullptr && gm->menu != nullptr &&
		gm->menu->bottomMenu != nullptr)
	{
		for (std::size_t index = 0;
			index < SKILL_PANEL_SKILL_COUNT;
			++index)
		{
			if (skillPanel->skillBtn[index] != nullptr)
			{
				skillPanel->skillBtn[index]->drawItem =
					gm->menu->bottomMenu->magicItem[index];
			}
		}
	}
	setTouchControlsVisible(touchControlsVisible);
	applyTouchLayout();
}

TouchLayout::Inputs GameController::getTouchLayoutInputs() const
{
	TouchLayout::Inputs inputs = authoredTouchLayout;
	if (engine != nullptr)
	{
		engine->getWindowSize(inputs.logicalWindow.w, inputs.logicalWindow.h);
	}
	if (gm != nullptr && gm->menu != nullptr)
	{
		for (const Element* panel :
			{ static_cast<Element*>(gm->menu->topMenu.get()),
				static_cast<Element*>(gm->menu->bottomMenu.get()) })
		{
			if (panel == nullptr || !panel->visible)
			{
				continue;
			}
			for (const auto& child : panel->children)
			{
				if (child->visible && child->activated && child->needEvents && child->coverMouse &&
					child->rect.w > 0 && child->rect.h > 0)
				{
					inputs.occupiedAreas.push_back(child->rect);
				}
			}
		}
	}
	return inputs;
}

std::array<bool, TouchLayout::ControlCount> GameController::drawTouchLayoutPreview(const TouchLayout::Layout& layout)
{
	std::array<bool, TouchLayout::ControlCount> painted{};
	if (joystickPanel == nullptr || skillPanel == nullptr)
	{
		return painted;
	}
	const auto buttons = getTouchLayoutButtons(*joystickPanel, *skillPanel);
	for (std::size_t index = 0; index < buttons.size(); ++index)
	{
		const auto& button = buttons[index];
		const Rect& area = layout.controls[index];
		if (button != nullptr && area.w > 0 && area.h > 0)
		{
			painted[index] = button->drawLayoutPreview(area, usesTouchLayoutSize(layout, authoredTouchLayout, index));
		}
	}
	return painted;
}

void GameController::applyTouchLayout()
{
	if (joystickPanel == nullptr || skillPanel == nullptr)
	{
		return;
	}
	cancelWorldViewportInput();
	const auto inputs = getTouchLayoutInputs();
	if (engine != nullptr && Config::touchLayout.placementFormat != TouchLayout::PlacementFormat::Pixels)
	{
		Config::migrateTouchLayout(engine->getLogicalSafeArea(), inputs.logicalWindow);
	}
	auto settings = Config::touchLayout;
	const int slotCount = gm == nullptr ? 0 : std::clamp(gm->goodsManager.bottomCount(), 0, GOODS_TOOLBAR_COUNT);
	settings.medicineCount = std::clamp(settings.medicineCount, 0, slotCount);
	const auto layout = TouchLayout::resolve(inputs, settings);
	const auto buttons = getTouchLayoutButtons(*joystickPanel, *skillPanel);
	for (std::size_t index = 0; index < buttons.size(); ++index)
	{
		const auto& button = buttons[index];
		if (button == nullptr)
		{
			continue;
		}
		const Rect& area = layout.controls[index];
		button->visible = area.w > 0 && area.h > 0;
		if (button->visible)
		{
			button->setLayoutRect(area, usesTouchLayoutSize(layout, authoredTouchLayout, index));
		}
	}
	touchLayoutJumpAvailable = skillPanel->rightJumpBtn != nullptr && skillPanel->rightJumpBtn->visible;
	touchLayoutMinimapAvailable = skillPanel->minimapButton != nullptr && skillPanel->minimapButton->visible;
	fitFastInteractionLabels = false;
	for (int index = 0; index < FASTBTN_COUNT; ++index)
	{
		const auto& button = skillPanel->fastBtn[index];
		if (button != nullptr)
		{
			button->rect = layout.fastInteractions[index];
			const Rect& authored = authoredTouchLayout.fastInteractions[index];
			const bool resized = button->rect.w != authored.w || button->rect.h != authored.h;
			fitFastInteractionLabels = fitFastInteractionLabels || resized;
			button->stretch = resized || authoredFastButtonStretch[index];
			button->setFontSize(resized ? std::min(authoredFastButtonFontSize[index],
				std::max(8, button->rect.h - 6)) : authoredFastButtonFontSize[index]);
			button->activated = button->rect.w > 0 && button->rect.h > 0;
			button->visible = false;
		}
	}
	updateTouchMedicine();
}

void GameController::beginTouchLayoutEditing()
{
	touchLayoutEditing = true;
	cancelWorldViewportInput();
	setTouchControlsVisible(touchControlsVisible);
}

void GameController::endTouchLayoutEditing()
{
	touchLayoutEditing = false;
	// Releases while the modal owned input did not visit this controller.
	blockedLayoutContacts.clear();
	applyTouchLayout();
	setTouchControlsVisible(touchControlsVisible);
}

void GameController::syncTouchControlsDrawing()
{
	if (touchControlsLayer != nullptr)
	{
		touchControlsLayer->visible = visible;
		touchControlsLayer->canDraw = canDraw;
	}
}

void GameController::setTouchControlsVisible(bool visible)
{
	const bool visibilityChanged = touchControlsVisible != visible;
	touchControlsVisible = visible;
	if (visibilityChanged && engine != nullptr)
	{
		isolateHeldMouseForTouchControlsVisibilityChange(
			engine->getMousePressed(MBC_MOUSE_LEFT));
	}
	if (!visible)
	{
		cancelTouchControlPointerTransactions();
	}
	if (joystickPanel != nullptr)
	{
		joystickPanel->visible = visible && !touchLayoutEditing;
	}
	if (skillPanel != nullptr)
	{
		skillPanel->visible = visible && !touchLayoutEditing;
	}
}

void GameController::isolateHeldMouseForTouchControlsVisibilityChange(
	bool leftMousePressed)
{
	if (!leftMousePressed)
	{
		return;
	}
	MouseAlreadyDown = false;
	mouseWorldInputSuppressedUntilRelease = true;
}

void GameController::resetTouchControlsInputState()
{
	pressedMedicine = {};
	touchFriendlyTarget.reset();
	touchFriendlySkillIndex = -1;
	for (FastInteractionPressBinding& binding :
		fastInteractionPressBindings)
	{
		binding = {};
	}
	if (joystickPanel != nullptr)
	{
		joystickPanel->cancelPointerInteraction();
		if (joystickPanel->joystick != nullptr)
		{
			joystickPanel->joystick->resetInput();
		}
	}
	if (skillPanel != nullptr)
	{
		skillPanel->resetInput();
	}
	if (gm != nullptr)
	{
		gm->fastSelectingList.clear();
	}
}

void GameController::cancelTouchControlInput()
{
	cancelTouchControlPointerTransactions();
}

void GameController::cancelWorldViewportInput()
{
	blockedLayoutContacts.insert(virtualControlPointerTransactions.begin(),
		virtualControlPointerTransactions.end());
	if (touchingDownID != TOUCH_UNTOUCHEDID)
	{
		blockedLayoutContacts.insert(touchingDownID);
	}
	if (engine != nullptr)
	{
		for (const AEvent& contact : engine->getAllFingersPosition())
		{
			blockedLayoutContacts.insert(contact.eventData);
		}
		if (engine->getMousePressed(MBC_MOUSE_LEFT))
		{
			blockedLayoutContacts.insert(TOUCH_MOUSEID);
		}
	}
	MouseAlreadyDown = false;
	cancelTouchControlPointerTransactions();
	cancelPointerInteraction();
	mouseWorldInputSuppressedUntilRelease = !acceptsPointerContact(TOUCH_MOUSEID);
}

bool GameController::acceptsPointerContact(EventTouchID id) const
{
	return blockedLayoutContacts.find(id) == blockedLayoutContacts.end();
}

void GameController::cancelTouchControlPointerTransactions()
{
	const bool virtualMouseOwned =
		virtualControlPointerTransactions.find(TOUCH_MOUSEID)
			!= virtualControlPointerTransactions.end()
		|| (joystickPanel != nullptr
			&& joystickPanel->hasPointerDownInTree(TOUCH_MOUSEID))
		|| (skillPanel != nullptr
			&& skillPanel->hasPointerDownInTree(TOUCH_MOUSEID));
	resetTouchControlsInputState();
	virtualControlPointerTransactions.clear();
	if (virtualMouseOwned)
	{
		// A mouse press acquired by a virtual control must not become a world
		// press merely because that control is hidden before button-up.
		MouseAlreadyDown = false;
		mouseWorldInputSuppressedUntilRelease = true;
	}
}

bool GameController::synchronizeInputLifecycle()
{
	const std::uint64_t currentInputLifecycleRevision =
		engine->inputActions().inputLifecycleRevision();
	if (currentInputLifecycleRevision == observedInputLifecycleRevision)
	{
		return false;
	}

	// Lifecycle transitions invalidate every pointer transaction in the scene,
	// not only the two mobile-control panels. This path is non-committing and
	// preserves scene/business result flags.
	if (gm != nullptr)
	{
		gm->cancelPointerInteraction();
	}
	else
	{
		cancelPointerInteraction();
	}
	resetTouchControlsInputState();
	cancelPendingControllerInteraction(true);
	virtualControlPointerTransactions.clear();
	MouseAlreadyDown = false;
	mouseWorldInputSuppressedUntilRelease =
		engine->getMousePressed(MBC_MOUSE_LEFT);
	if (gm != nullptr && gm->menu != nullptr)
	{
		gm->menu->cancelControllerInteraction();
	}
	observedInputLifecycleRevision = currentInputLifecycleRevision;
	return true;
}

void GameController::toggleTouchControls()
{
	setTouchControlsVisible(!touchControlsVisible);
}

bool GameController::canHandleWorldInput() const
{
	return gm != nullptr
		&& gm->global.data.canInput
		&& !gm->inEvent
		&& !gm->hasPendingTrapScript()
		&& !gm->isGameplayPaused()
		&& gm->player != nullptr
		&& gm->map != nullptr
		&& (gm->menu == nullptr || !gm->menu->blocksWorldInput());
}

void GameController::handlePhysicalMovement(
	float axisX, float axisY, float magnitude, bool running)
{
	if (magnitude <= 0.0f || gm->player == nullptr || gm->map == nullptr)
	{
		return;
	}

	constexpr int DirectionScale = 1000;
	auto directionList = getMobileJoystickDirectionCandidates(
		static_cast<int>(std::lround(axisX * DirectionScale)),
		static_cast<int>(std::lround(axisY * DirectionScale)),
		DirectionScale);
	if (directionList.empty())
	{
		return;
	}

	auto actionActor = gm->player->getActionActor();
	if (actionActor == nullptr || actionActor->nowAction == acDeath || actionActor->nowAction == acHide)
	{
		return;
	}
	controllerFocusedTarget.reset();
	if (gm->player->nextAction != nullptr
		&& gm->player->nextAction->action != acRun
		&& gm->player->nextAction->action != acWalk
		&& gm->player->nextAction->action != acARun
		&& gm->player->nextAction->action != acAWalk)
	{
		return;
	}
	gm->player->cancelQueuedInteraction();

	NextAction action;
	action.action = running && !gm->player->isRunDisabled() ? acARun : acAWalk;
	const Point actorPosition = actionActor->getPosition();
	for (int direction : directionList)
	{
		Point step = gm->map->getSubPoint(actorPosition, direction);
		if (step == actorPosition || !gm->map->isInMap(step))
		{
			continue;
		}

        const bool actorAlreadyOccupiesStep = actionActor != nullptr
            && gm->map->spatialIndex.containsReservation(*actionActor, step);
		if (actorAlreadyOccupiesStep)
		{
			break;
		}
		if (gm->map->canWalkDirectlyTo(actorPosition, direction))
		{
			action.dest = step;
			gm->player->addNextAction(action);
			return;
		}
	}

	if (actionActor->isStanding())
	{
		actionActor->direction = directionList.front();
	}
}

void GameController::handlePhysicalAttack(bool running)
{
	gm->player->cancelQueuedInteraction();
	if (gm->queueBestWorldInteraction(
		WorldInteractionIntent::Attack, running,
		KeyboardAutoInteractionTileDistance, 2, controllerFocusedTarget))
	{
		return;
	}

	auto actionActor = gm->player != nullptr ? gm->player->getActionActor() : nullptr;
	if (actionActor == nullptr || actionActor->nowAction == acDeath || actionActor->nowAction == acHide)
	{
		return;
	}

	NextAction action;
	action.action = acAttack;
	action.dest = gm->map->getSubPoint(actionActor->getPosition(), actionActor->direction);
	gm->player->addNextAction(action);
}

void GameController::handlePhysicalSkill(
	int skillIndex, float aimX, float aimY, float aimMagnitude)
{
	if (gm->player == nullptr || skillIndex < 0
		|| skillIndex >= gm->magicManager.bottomCount())
	{
		return;
	}
	if (gm->player->isControllingCharacter())
	{
		gm->showMessage("控制中不能使用武功");
		return;
	}
	auto actionActor = gm->player->getActionActor();
	if (actionActor == nullptr || actionActor->nowAction == acDeath || actionActor->nowAction == acHide)
	{
		return;
	}
	gm->player->cancelQueuedInteraction(false, false);

	NextAction action;
	action.action = acMagic;
	action.actionParam = skillIndex;
	if (isFriendlyTargetSkill(skillIndex))
	{
		auto recipient = aimMagnitude > 0.0f
			? findFriendlyTargetForAim(aimX, aimY) : getFriendlyMagicTarget();
		if (recipient == nullptr && aimMagnitude > 0.0f)
		{
			gm->showMessage("该方向没有可用的友方目标");
			return;
		}
		if (recipient == nullptr && controllerFriendlyTargetChosen)
		{
			gm->showMessage("支援目标已失效，请重新选择");
			return;
		}
		if (recipient == nullptr)
		{
			recipient = gm->player;
		}
		action.dest = recipient->getPosition();
		if (recipient != gm->player)
		{
			action.destGE = recipient;
		}
		controllerFriendlyTarget = recipient;
		controllerFriendlyTargetChosen = true;
	}
	else if (aimMagnitude > 0.0f)
	{
		const float angle = std::atan2(-aimX, aimY);
		controllerFocusedTarget.reset();
		action.destGE.reset();
		action.dest = getPlayerRelativePosition(angle, 400.0f, MapXRatio);
	}
	else
	{
		auto candidates = gm->findWorldInteractionCandidates(
			WorldInteractionIntent::Attack,
			KeyboardAutoInteractionTileDistance, 2, controllerFocusedTarget);
		if (!candidates.empty() && candidates.front().npc != nullptr)
		{
			action.destGE = candidates.front().npc;
			action.dest = candidates.front().npc->getPosition();
		}
		else
		{
			action.dest = gm->map->getSubPoint(
				actionActor->getPosition(), actionActor->direction);
		}
	}

	_last_magic_index = skillIndex;
	gm->player->addNextAction(action);
}

bool GameController::isFriendlyTargetSkill(int skillIndex) const
{
	if (gm == nullptr || gm->player == nullptr || gm->player->isControllingCharacter()
		|| skillIndex < 0 || skillIndex >= gm->magicManager.bottomCount())
	{
		return false;
	}
	const int index = gm->magicManager.bottomIndex(skillIndex);
	if (!gm->magicManager.magicListExists(index))
	{
		return false;
	}
	const auto& info = gm->magicManager.magicList[index];
	auto magic = gm->player->resolveMagicReplacement(info.magic);
	return magic != nullptr && magic->supportsFriendlyTarget(info.level);
}

std::shared_ptr<NPC> GameController::findFriendlyTargetForAim(float aimX, float aimY)
{
	if (aimX == 0.0f && aimY == 0.0f)
	{
		return nullptr;
	}
	const auto origin = gm->player->getPosition();
	const auto destination = getPlayerRelativePosition(std::atan2(-aimX, aimY), 400.0f, MapXRatio);
	WorldInteractionQuery query;
	query.origin = origin;
	query.facingDirection = NPC::getDirection(origin, destination);
	query.radius = KeyboardAutoInteractionTileDistance;
	query.nearRadius = 0;
	auto candidates = WorldInteractionResolver::findCandidates(WorldInteractionIntent::FriendlyMagic,
		query, gm->map.get(), gm->npcManager.get(), nullptr, gm->player);
	for (const auto& candidate : candidates)
	{
		if (candidate.facingDifference <= 1)
		{
			return candidate.npc;
		}
	}
	return nullptr;
}

std::shared_ptr<NPC> GameController::findTouchFriendlyTarget(int skillIndex, Point direction)
{
	if (skillPanel == nullptr || skillIndex < 0 || skillIndex >= SKILL_PANEL_SKILL_COUNT)
	{
		return nullptr;
	}
	const auto& button = skillPanel->skillBtn[skillIndex];
	if (button == nullptr || std::hypot(direction.x, direction.y) <= button->rect.w / 2.0f)
	{
		touchFriendlyTarget.reset();
		touchFriendlySkillIndex = -1;
		return nullptr;
	}
	if (touchFriendlySkillIndex != skillIndex
		|| touchFriendlyDirection.x != direction.x || touchFriendlyDirection.y != direction.y)
	{
		touchFriendlySkillIndex = skillIndex;
		touchFriendlyDirection = direction;
		touchFriendlyTarget = findFriendlyTargetForAim(static_cast<float>(direction.x), static_cast<float>(direction.y));
	}
	auto target = touchFriendlyTarget.lock();
	return Magic::isValidFriendlyTarget(target)
		&& Map::calDistance(gm->player->getPosition(), target->getPosition()) <= KeyboardAutoInteractionTileDistance
		? target : nullptr;
}

void GameController::clearFriendlyMagicTargets()
{
	controllerFriendlyTarget.reset();
	controllerFriendlyTargetChosen = false;
	touchFriendlyTarget.reset();
	touchFriendlySkillIndex = -1;
}

std::shared_ptr<NPC> GameController::getFriendlyMagicTarget()
{
	if (!canHandleWorldInput() || !gm->global.feature.allowFriendlyMagicTargets
		|| gm->player->isControllingCharacter())
	{
		clearFriendlyMagicTargets();
		return nullptr;
	}
	Point direction;
	const int index = skillPanel != nullptr && skillPanel->visible
		? skillPanel->getDraggingSkill(direction) : SKILL_PANEL_NONE;
	if (index >= 0 && isFriendlyTargetSkill(index))
	{
		return findTouchFriendlyTarget(index, direction);
	}
	touchFriendlyTarget.reset();
	touchFriendlySkillIndex = -1;
	auto target = controllerFriendlyTarget.lock();
	if (target != nullptr && target != gm->player
		&& (!Magic::isValidFriendlyTarget(target)
			|| Map::calDistance(gm->player->getPosition(), target->getPosition()) > KeyboardAutoInteractionTileDistance))
	{
		return nullptr;
	}
	return target;
}

void GameController::cycleControllerFriendlyTarget()
{
	if (gm->player->isControllingCharacter())
	{
		return;
	}
	auto candidates = gm->findWorldInteractionCandidates(
		WorldInteractionIntent::FriendlyMagic, KeyboardAutoInteractionTileDistance, 0);
	auto current = getFriendlyMagicTarget();
	std::shared_ptr<NPC> next = candidates.empty() ? gm->player : candidates.front().npc;
	for (std::size_t index = 0; index < candidates.size(); ++index)
	{
		if (candidates[index].npc == current)
		{
			next = index + 1 < candidates.size() ? candidates[index + 1].npc : gm->player;
			break;
		}
	}
	controllerFriendlyTarget = next;
	controllerFriendlyTargetChosen = true;
	gm->showMessage("支援目标：" + (next == gm->player ? std::string("自己") : next->getDisplayName()));
}

void GameController::handlePhysicalJump(float axisX, float axisY, float magnitude)
{
	auto actionActor = gm->player != nullptr ? gm->player->getActionActor() : nullptr;
	if (actionActor == nullptr || actionActor->nowAction == acDeath || actionActor->nowAction == acHide)
	{
		return;
	}
	gm->player->cancelQueuedInteraction();

	float angle = static_cast<float>(actionActor->direction) * static_cast<float>(M_PI) / 4.0f;
	if (magnitude >= GameInput::PhysicalInputManager::DirectionalJumpThreshold)
	{
		angle = std::atan2(-axisX, axisY);
	}

	NextAction action;
	action.action = acJump;
	action.dest = getPlayerRelativePosition(
		angle, 400.0f, static_cast<float>(TILE_WIDTH) / static_cast<float>(TILE_HEIGHT));
	gm->player->addNextAction(action);
}

void GameController::useQuickItem(int slotIndex)
{
	if (slotIndex < 0 || slotIndex >= gm->goodsManager.bottomCount())
	{
		return;
	}
	gm->goodsManager.useItem(gm->goodsManager.bottomBegin() + slotIndex);
}

const GoodsInfo* GameController::getTouchMedicine(int slot) const
{
	if (gm == nullptr || slot < 0 || slot >= gm->goodsManager.bottomCount())
	{
		return nullptr;
	}
	auto& goods = gm->goodsManager;
	const int index = goods.bottomIndex(slot);
	if (!goods.goodsListExists(index))
	{
		return nullptr;
	}
	const GoodsInfo& entry = goods.goodsList[index];
	return entry.goods->kind == gkDrug && entry.goods->script.empty() ? &entry : nullptr;
}

void GameController::updateTouchMedicine()
{
	if (skillPanel == nullptr)
	{
		return;
	}
	for (int index = 0; index < SKILL_PANEL_MEDICINE_COUNT; ++index)
	{
		const auto& button = skillPanel->medicineBtn[index];
		if (!button || !button->visible)
		{
			continue;
		}
		std::shared_ptr<Item> item;
		UTime remainingCooldown = 0;
		UTime cooldownDuration = 0;
		if (const GoodsInfo* medicine = getTouchMedicine(index))
		{
			if (gm->menu != nullptr && gm->menu->bottomMenu != nullptr)
			{
				item = gm->menu->bottomMenu->goodsItem[index];
			}
			remainingCooldown = medicine->remainColdMilliseconds;
			cooldownDuration = medicine->goods->coldMilliSeconds;
		}
		skillPanel->updateMedicineButton(index, item, remainingCooldown, cooldownDuration);
	}
}

void GameController::prepareLegacyWorldAction()
{
	cancelPendingControllerInteraction(true);
}

bool GameController::tryToggleLegacySit()
{
	if (gm == nullptr || gm->player == nullptr)
	{
		return false;
	}
	const bool wasSitting = gm->player->isSitting();
	if (wasSitting)
	{
		gm->player->beginStand();
	}
	else
	{
		gm->player->beginSit();
	}
	const bool queuedSit = !wasSitting && gm->player->nextAction != nullptr
		&& gm->player->nextAction->action == acSit;
	if (gm->player->isSitting() == wasSitting && !queuedSit)
	{
		return false;
	}
	prepareLegacyWorldAction();
	return true;
}

bool GameController::submitLegacyWorldAction(NextAction& action, bool touchMovement)
{
	if (gm == nullptr || gm->player == nullptr)
	{
		return false;
	}
	if (!(touchMovement ? gm->player->addTouchNextAction(action) : gm->player->addNextAction(action)))
	{
		return false;
	}
	prepareLegacyWorldAction();
	return true;
}

void GameController::handleLegacyHeldMouseMovement(
	bool leftMousePressed,
	bool pointerInputOwnedByUI)
{
	if (MouseAlreadyDown && !leftMousePressed)
	{
		MouseAlreadyDown = false;
	}
	if (!leftMousePressed
		|| pointerInputOwnedByUI
		|| !gm->isWorldPointerReady()
		|| (gm->player->nextAction != nullptr && gm->player->nextAction->action == acSit)
		|| (gm->menu != nullptr && gm->menu->blocksWorldPointerInput()))
	{
		return;
	}

	if (dragging == TOUCH_UNTOUCHEDID
		&& MouseAlreadyDown
		&& touchingID != TOUCH_UNTOUCHEDID
		&& !engine->getKeyPress(KEY_LALT)
		&& !engine->getKeyPress(KEY_RALT))
	{
		auto actionActor = gm->player->getActionActor();
		if (actionActor != nullptr
			&& actionActor->nowAction != acDeath
			&& actionActor->nowAction != acHide)
		{
			Point position = gm->getMousePoint();
			NextAction action;
			action.action = engine->getKeyPress(KEY_LSHIFT)
				|| engine->getKeyPress(KEY_RSHIFT)
				? acRun
				: acWalk;
			action.dest = position;
			submitLegacyWorldAction(action);
		}
	}
	else if (dragging == TOUCH_UNTOUCHEDID
		&& getClickedNPC(gm) != nullptr
		&& !engine->getKeyPress(KEY_LALT)
		&& !engine->getKeyPress(KEY_RALT))
	{
		auto actionActor = gm->player->getActionActor();
		if (actionActor != nullptr
			&& actionActor->nowAction != acDeath
			&& actionActor->nowAction != acHide)
		{
			NextAction action;
			action.action = engine->getKeyPress(KEY_LSHIFT)
				|| engine->getKeyPress(KEY_RSHIFT)
				? acRun
				: acWalk;
			std::shared_ptr<NPC> target = getClickedNPC(gm);
			if (target != nullptr)
			{
				action.destGE = target;
				const bool useRightScript =
					target->scriptFile == ""
					&& target->scriptFileRight != "";
				if (useRightScript)
				{
					action.destKind = ndTalk;
					action.useRightScript = true;
				}
				else if (target->isEnemy() || target->isNoneFighter())
				{
					action.destKind = ndAttack;
				}
				else
				{
					action.destKind = ndTalk;
				}
				action.dest = target->getPosition();
				submitLegacyWorldAction(action);
			}
		}
	}
	else if (dragging == TOUCH_UNTOUCHEDID
		&& getClickedObject(gm) != nullptr
		&& !engine->getKeyPress(KEY_LALT)
		&& !engine->getKeyPress(KEY_RALT))
	{
		NextAction action;
		action.action = engine->getKeyPress(KEY_LSHIFT)
			|| engine->getKeyPress(KEY_RSHIFT)
			? acRun
			: acWalk;
		std::shared_ptr<Object> target = getClickedObject(gm);
		if (target != nullptr)
		{
			action.destGE = target;
			action.destKind = ndObj;
			action.dest = target->position;
			action.useRightScript =
				target->shouldUseRightScriptForPrimaryInteraction();
			submitLegacyWorldAction(action);
		}
	}
}

void GameController::handleLegacyKeyboardMovement(
	bool up, bool down, bool left, bool right, bool running)
{
	if (gm == nullptr || gm->player == nullptr || gm->map == nullptr)
	{
		return;
	}
	if (gm->player->nextAction != nullptr && gm->player->nextAction->action == acSit)
	{
		return;
	}

	auto actionActor = gm->player->getActionActor();
	Point destination = actionActor != nullptr
		? actionActor->getPosition()
		: gm->player->getPosition();
	const int line = std::abs(destination.y % 2);
	bool hasMovement = true;
	if (up && left)
	{
		destination.x += -1 + line;
		destination.y -= 1;
	}
	else if (up && right)
	{
		destination.x += line;
		destination.y -= 1;
	}
	else if (down && left)
	{
		destination.x += -1 + line;
		destination.y += 1;
	}
	else if (down && right)
	{
		destination.x += line;
		destination.y += 1;
	}
	else if (up)
	{
		destination.y -= 2;
	}
	else if (down)
	{
		destination.y += 2;
	}
	else if (left)
	{
		destination.x -= 1;
	}
	else if (right)
	{
		destination.x += 1;
	}
	else
	{
		hasMovement = false;
	}

	if (!hasMovement
		|| !gm->map->canWalkForActor(destination, actionActor))
	{
		return;
	}

	NextAction action;
	action.action = running ? acARun : acAWalk;
	action.dest = destination;
	submitLegacyWorldAction(action);
}

void GameController::dispatchPhysicalWorldAction(
	GameInput::InputAction action,
	const GameInput::GamepadAxisState& axes)
{
	switch (action)
	{
	case GameInput::InputAction::AttackPrimary:
		handlePhysicalAttack(axes.running);
		break;
	case GameInput::InputAction::CastSkill1:
	case GameInput::InputAction::CastSkill2:
	case GameInput::InputAction::CastSkill3:
	case GameInput::InputAction::CastSkill4:
	case GameInput::InputAction::CastSkill5:
		handlePhysicalSkill(
			static_cast<int>(action)
				- static_cast<int>(GameInput::InputAction::CastSkill1),
			axes.rightStick.x,
			axes.rightStick.y,
			axes.rightStick.magnitude);
		break;
	case GameInput::InputAction::UseQuickItem1:
	case GameInput::InputAction::UseQuickItem2:
	case GameInput::InputAction::UseQuickItem3:
		useQuickItem(
			static_cast<int>(action)
				- static_cast<int>(GameInput::InputAction::UseQuickItem1));
		break;
	case GameInput::InputAction::Jump:
		handlePhysicalJump(
			axes.leftStick.x,
			axes.leftStick.y,
			axes.leftStick.magnitude);
		break;
	case GameInput::InputAction::ToggleMiniMap:
		toggleMinimap();
		break;
	case GameInput::InputAction::ToggleSit:
		if (!gm->player->isControllingCharacter())
		{
			tryToggleLegacySit();
		}
		break;
	default:
		break;
	}
}

bool GameController::queueControllerInteraction(WorldInteractionIntent intent, bool running)
{
	// A fresh interaction intent replaces the previous strict auto-interaction
	// even when the new intent has no valid target.
	gm->player->cancelQueuedInteraction(true);
	auto candidates = gm->findWorldInteractionCandidates(
		intent, KeyboardAutoInteractionTileDistance, 2, controllerFocusedTarget);
	if (candidates.empty())
	{
		return false;
	}

	const WorldInteractionCandidate& candidate = candidates.front();
	bool queued = false;
	if (candidate.object != nullptr)
	{
		queued = gm->queueObjectScriptInteraction(
			candidate.object,
			intent == WorldInteractionIntent::Alternate
				? WorldInteractionScriptSide::Alternate
				: WorldInteractionScriptSide::Primary,
			running);
	}
	else if (candidate.npc != nullptr)
	{
		queued = gm->queueNPCTalkInteraction(
			candidate.npc,
			intent == WorldInteractionIntent::Alternate
				? WorldInteractionScriptSide::Alternate
				: WorldInteractionScriptSide::Primary,
			running);
	}
	if (queued)
	{
		controllerFocusedTarget = candidate.getTarget();
	}
	return queued;
}

void GameController::cycleControllerInteractionTarget()
{
	auto candidates = gm->findWorldInteractionCandidates(
		WorldInteractionIntent::Primary, KeyboardAutoInteractionTileDistance, 2);
	if (candidates.empty())
	{
		controllerFocusedTarget.reset();
		gm->showMessage("附近没有可交互目标");
		return;
	}

	auto currentTarget = controllerFocusedTarget.lock();
	std::size_t nextIndex = 0;
	for (std::size_t index = 0; index < candidates.size(); index++)
	{
		if (candidates[index].getTarget() == currentTarget)
		{
			nextIndex = (index + 1) % candidates.size();
			break;
		}
	}
	const auto& candidate = candidates[nextIndex];
	controllerFocusedTarget = candidate.getTarget();
	if (candidate.object != nullptr)
	{
		gm->showMessage(candidate.object->objName);
	}
	else if (candidate.npc != nullptr)
	{
		gm->showMessage(candidate.npc->npcName);
	}
}

void GameController::cancelPendingControllerInteraction(bool clearTarget)
{
	if (gm != nullptr && gm->player != nullptr)
	{
		gm->player->cancelQueuedInteraction(true);
	}
	if (clearTarget)
	{
		controllerFocusedTarget.reset();
		clearFriendlyMagicTargets();
	}
}

void GameController::cancelControllerWorldInteraction(bool stopCurrentMovement)
{
	// A menu transition invalidates any contact that started in the world or
	// virtual controls. Cancel it without callbacks before an in-tree modal can
	// capture the eventual release and leave a lower control held forever.
	resetTouchControlsInputState();
	if (gm != nullptr && gm->player != nullptr)
	{
		gm->player->cancelQueuedInteraction(false, stopCurrentMovement);
	}
	controllerFocusedTarget.reset();
	MouseAlreadyDown = false;
	clearFriendlyMagicTargets();
	mouseWorldInputSuppressedUntilRelease =
		engine != nullptr && engine->getMousePressed(MBC_MOUSE_LEFT);
}

void GameController::validateControllerFocusedTarget()
{
	auto target = controllerFocusedTarget.lock();
	if (target == nullptr)
	{
		controllerFocusedTarget.reset();
		return;
	}

	auto actionActor = gm != nullptr && gm->player != nullptr
		? gm->player->getActionActor()
		: nullptr;
	bool valid = actionActor != nullptr && gm->map != nullptr;
	Point targetPosition = {};
	auto object = std::dynamic_pointer_cast<Object>(target);
	if (valid && object != nullptr)
	{
		valid = gm->objectManager != nullptr && gm->objectManager->findObj(object)
			&& WorldInteractionResolver::isObjectValidForIntent(
				object, WorldInteractionIntent::Primary);
		targetPosition = object->position;
	}
	else if (valid)
	{
		auto npc = std::dynamic_pointer_cast<NPC>(target);
		valid = npc != nullptr && gm->npcManager != nullptr && gm->npcManager->findNPC(npc)
			&& WorldInteractionResolver::isNPCValidForIntent(
				npc, WorldInteractionIntent::Primary, actionActor);
		if (valid)
		{
			targetPosition = npc->getPosition();
		}
	}
	if (valid)
	{
		// Check only the retained target. Rebuilding and sorting the full
		// candidate list here would put an avoidable O(N log N) scan on every
		// world-input frame that has a controller focus.
		const Point actorPosition = actionActor->getPosition();
		valid = Map::calDistance(actorPosition, targetPosition)
				<= KeyboardAutoInteractionTileDistance;
	}
	if (!valid)
	{
		controllerFocusedTarget.reset();
	}
}

void GameController::toggleMinimap()
{
	if (gm->menu == nullptr || gm->menu->mapThumbnailMenu == nullptr)
	{
		return;
	}
	gm->menu->toggleMapThumbnailView();
}

void GameController::handlePhysicalInput()
{
	const auto& input = engine->inputActions();
	if (!input.hasActiveGamepad())
	{
		return;
	}

	if (engine->consumeInputAction(GameInput::InputAction::OpenSystemMenu))
	{
		if (gm->menu != nullptr)
		{
			gm->menu->openSystemMenu();
		}
		return;
	}
	if (gm->menu != nullptr && gm->menu->mapThumbnailMenu != nullptr
		&& gm->menu->mapThumbnailMenu->visible
		&& engine->consumeInputAction(GameInput::InputAction::ToggleMiniMap))
	{
		toggleMinimap();
		return;
	}
	if (engine->consumeInputAction(GameInput::InputAction::OpenSettings))
	{
		if (!canHandleWorldInput())
		{
			return;
		}
		if (gm->menu != nullptr)
		{
			gm->menu->openSettings();
		}
		return;
	}
	if (!canHandleWorldInput())
	{
		return;
	}
	if (gm->menu != nullptr)
	{
		if (engine->consumeInputAction(GameInput::InputAction::OpenMemo))
		{
			gm->menu->toggleMemoView();
			return;
		}
		if (engine->consumeInputAction(GameInput::InputAction::OpenEquip))
		{
			gm->menu->toggleEquipView();
			return;
		}
		if (engine->consumeInputAction(GameInput::InputAction::OpenGoods))
		{
			gm->menu->toggleGoodsView();
			return;
		}
	}

	const auto& moveState = input.action(GameInput::InputAction::Move);
	if (moveState.down)
	{
		handlePhysicalMovement(
			moveState.axis.leftStick.x,
			moveState.axis.leftStick.y,
			moveState.axis.leftStick.magnitude,
			moveState.axis.running);
	}

	if (engine->consumeInputAction(GameInput::InputAction::CycleInteractionTarget))
	{
		cycleControllerInteractionTarget();
	}
	if (engine->consumeInputAction(GameInput::InputAction::CycleFriendlyTarget)
		&& gm->global.feature.allowFriendlyMagicTargets)
	{
		cycleControllerFriendlyTarget();
	}
	if (engine->consumeInputAction(GameInput::InputAction::InteractPrimary))
	{
		queueControllerInteraction(
			WorldInteractionIntent::Primary,
			input.action(GameInput::InputAction::InteractPrimary).axis.running);
	}
	if (engine->consumeInputAction(GameInput::InputAction::InteractAlternate))
	{
		if (!queueControllerInteraction(
			WorldInteractionIntent::Alternate,
			input.action(GameInput::InputAction::InteractAlternate).axis.running))
		{
			gm->showMessage("附近没有可用的右侧交互目标");
		}
	}
	static constexpr std::array<GameInput::InputAction, 12> WorldActions =
	{
		GameInput::InputAction::AttackPrimary,
		GameInput::InputAction::CastSkill1,
		GameInput::InputAction::CastSkill2,
		GameInput::InputAction::CastSkill3,
		GameInput::InputAction::CastSkill4,
		GameInput::InputAction::CastSkill5,
		GameInput::InputAction::UseQuickItem1,
		GameInput::InputAction::UseQuickItem2,
		GameInput::InputAction::UseQuickItem3,
		GameInput::InputAction::Jump,
		GameInput::InputAction::ToggleMiniMap,
		GameInput::InputAction::ToggleSit,
	};
	for (GameInput::InputAction action : WorldActions)
	{
		if (engine->consumeInputAction(action))
		{
			dispatchPhysicalWorldAction(action, input.action(action).axis);
		}
	}
}

void GameController::onChildCallBack(PElement child)
{
	if (child == nullptr || !gm->global.data.canInput || gm->hasPendingTrapScript()) { return; }
	auto ret = child->getResult();
	if (child == joystickPanel)
	{
		if (ret & erMouseLDown)
		{
			prepareLegacyWorldAction();
			gm->player->nextAction = nullptr;
		}
	}
	else if (child == skillPanel)
	{
		int clickIndex = skillPanel->getClickIndex();
		const int medicineIndex = clickIndex - SKILL_PANEL_MEDICINE_FIRST;
		if (medicineIndex >= 0 && medicineIndex < SKILL_PANEL_MEDICINE_COUNT && (ret & (erMouseLDown | erClick)))
		{
			const GoodsInfo* medicine = getTouchMedicine(medicineIndex);
			const EventTouchID contact = skillPanel->medicineBtn[medicineIndex]->touchingDownID;
			auto& press = pressedMedicine[medicineIndex];
			const bool usable = contact != TOUCH_UNTOUCHEDID && canHandleWorldInput() && !touchLayoutEditing &&
				acceptsPointerContact(contact) && medicine != nullptr && medicine->remainColdMilliseconds == 0;
			if ((ret & erMouseLDown) && usable)
			{
				press = { contact, medicine->goods };
			}
			else
			{
				const bool confirmed = (ret & erClick) && usable && press.contact == contact &&
					press.goods.lock() == medicine->goods;
				press = {};
				if (confirmed)
				{
					useQuickItem(medicineIndex);
					updateTouchMedicine();
				}
			}
			return;
		}
		if ((ret & erMouseLDown) && clickIndex >= 0 && clickIndex < SKILL_PANEL_SKILL_COUNT)
		{
			touchFriendlyTarget.reset();
			touchFriendlySkillIndex = -1;
		}
		if ((ret & erMouseLDown)
			&& clickIndex >= SKILL_PANEL_FAST_SELECT
			&& clickIndex < SKILL_PANEL_FAST_SELECT + FASTBTN_COUNT)
		{
			const int index = clickIndex - SKILL_PANEL_FAST_SELECT;
			FastInteractionPressBinding& binding =
				fastInteractionPressBindings[index];
			binding = {};
			const auto button = skillPanel->fastBtn[index];
			binding.touchMovement = button && button->touchingDownID != TOUCH_MOUSEID
				&& button->touchingDownID != TOUCH_UNTOUCHEDID;
			if (gm->fastSelectingList.size()
				> static_cast<std::size_t>(index))
			{
				const NextAction& currentBinding =
					gm->fastSelectingList[index];
				if (!currentBinding.destGE.expired())
				{
					binding.target = currentBinding.destGE;
					binding.destinationKind =
						static_cast<int>(currentBinding.destKind);
					binding.useRightScript =
						currentBinding.useRightScript;
					binding.active = true;
				}
			}
		}
		if ((ret & erClick) && clickIndex == SKILL_PANEL_MINIMAP)
		{
			auto minimapButton = skillPanel->minimapButton;
			if (minimapButton != nullptr && gm->menu != nullptr && gm->menu->mapThumbnailMenu != nullptr)
			{
				gm->menu->setMapThumbnailVisible(minimapButton->checked);
			}
			else if (minimapButton != nullptr)
			{
				minimapButton->setChecked(false);
			}
			return;
		}

		if (ret & erDragEnd)
		{
			if (!gm->isWorldPointerReady())
			{
				return;
			}
			auto dragPos = skillPanel->getDragEndPosition();

			switch (clickIndex) {
				case SKILL_PANEL_JUMP: {
					Point pos = gm->getMousePoint(dragPos.x, dragPos.y);
					NextAction act;
					act.action = acJump;
					act.dest = pos;
					submitLegacyWorldAction(act);
					break;
				}
				case SKILL_PANEL_SKILL1:
				case SKILL_PANEL_SKILL2:
				case SKILL_PANEL_SKILL3:
				case SKILL_PANEL_SKILL4:
				case SKILL_PANEL_SKILL5:
				{
					if (gm->player->nowAction != acDeath && gm->player->nowAction != acHide)
					{
						auto angle = atan2(-dragPos.x, dragPos.y);
						float distance = 400;
						auto pos = getPlayerRelativePosition(angle, distance, MapXRatio);

						NextAction act;
						act.action = acMagic;
						act.destGE.reset();
						act.dest = pos;
						act.actionParam = clickIndex;
						if (isFriendlyTargetSkill(clickIndex))
						{
							auto target = findTouchFriendlyTarget(clickIndex, dragPos);
							if (target == nullptr)
							{
								break;
							}
							act.destGE = target;
							act.dest = target->getPosition();
						}
						submitLegacyWorldAction(act);
					}
					break;
				}
			}
		}
		else if (ret & erClick)
		{
			switch (clickIndex)
			{
				case SKILL_PANEL_JUMP:
				{
                    int dir = gm->player->direction;
                    auto angle = dir * M_PI / 4;
                    float distance = 400;
                    auto pos = getPlayerRelativePosition(angle, distance, TILE_WIDTH / TILE_HEIGHT);
					NextAction act;
					act.action = acJump;
					act.dest = pos;
					submitLegacyWorldAction(act);
					break;
				}
				case SKILL_PANEL_SIT:
				{
					tryToggleLegacySit();
					break;
				}
				case SKILL_PANEL_ATTACK:
				{
					auto actionActor = gm->player->getActionActor();
					if (actionActor != nullptr
						&& actionActor->nowAction != acDeath
						&& actionActor->nowAction != acHide)
					{
						NextAction act;
						std::shared_ptr<NPC> tempNPC = nullptr;
						if (std::shared_ptr<NPC> clickedNPC = getClickedNPC(gm))
						{
							tempNPC = clickedNPC;
						}
						else
						{
							tempNPC = gm->npcManager->findNearestViewNPC(
								lkEnemy, actionActor->getPosition(), 15);
						}
						if (tempNPC != nullptr)
						{
							const bool canRunToTarget = !gm->player->isRunDisabled()
								&& gm->player->canPayRunThewCost();
							act.action = canRunToTarget ? acRun : acWalk;
							act.destKind = ndAttack;
							act.dest = tempNPC->getPosition();
							act.destGE = tempNPC;
						}
						else
						{
							act.action = acAttack;
							act.dest = gm->map->getSubPoint(
								actionActor->getPosition(), actionActor->direction);
						}
						submitLegacyWorldAction(act);
					}
					break;
				}
                case SKILL_PANEL_SKILL1:
                case SKILL_PANEL_SKILL2:
                case SKILL_PANEL_SKILL3:
                case SKILL_PANEL_SKILL4:
                case SKILL_PANEL_SKILL5:
				{
					if (gm->player->nowAction != acDeath && gm->player->nowAction != acHide)
					{
						NextAction act;
						act.action = acMagic;
						if (isFriendlyTargetSkill(clickIndex))
						{
							act.dest = gm->player->getPosition();
							act.actionParam = clickIndex;
							submitLegacyWorldAction(act);
							break;
						}
						std::shared_ptr<NPC> tempNPC = nullptr;
						if (std::shared_ptr<NPC> clickedNPC = getClickedNPC(gm))
						{
							tempNPC = clickedNPC;
						}
						else
						{
							tempNPC = gm->npcManager->findNearestViewNPC(lkEnemy, gm->player->getPosition(), 15);
						}
						if (tempNPC != nullptr)
						{
							act.dest = tempNPC->getPosition();
							act.destGE = tempNPC;
						}
						else
						{
							act.dest = gm->map->getSubPoint(gm->player->getPosition(), gm->player->direction);
						}
						act.actionParam = clickIndex;
						submitLegacyWorldAction(act);
					}
					break;
				}
				case SKILL_PANEL_FAST_SELECT:
				case SKILL_PANEL_FAST_SELECT + 1:
				case SKILL_PANEL_FAST_SELECT + 2:
				case SKILL_PANEL_FAST_SELECT + 3:
				{
					const int index =
						clickIndex - SKILL_PANEL_FAST_SELECT;
					const FastInteractionPressBinding binding =
						fastInteractionPressBindings[index];
					fastInteractionPressBindings[index] = {};
					if (!binding.active)
					{
						break;
					}
					NextAction act;
					if (!gm->player->isRunDisabled()
						&& gm->player->canPayRunThewCost())
					{
						act.action = acRun;
					}
					else
					{
						act.action = acWalk;
					}
					auto fastDestGEPtr = binding.target.lock();
					if (fastDestGEPtr != nullptr)
					{
						if (gm->player->nowAction != acDeath && gm->player->nowAction != acHide)
						{
							act.destKind = static_cast<NextDest>(
								binding.destinationKind);
							auto actionActor =
								gm->player->getActionActor();
							const NPC& actor = actionActor ? *actionActor : *gm->player;
							const Point actorPosition = actor.getPosition();
							bool valid = false;
							if (act.destKind == ndTalk || act.destKind == ndAttack)
							{
								auto destNPC = std::dynamic_pointer_cast<NPC>(fastDestGEPtr);
								const auto currentCandidates =
									gm->npcManager->findRadiusFastSelectionNPC(
										actorPosition,
										FastInteractionTileDistance);
								valid = destNPC != nullptr
									&& std::find(
										currentCandidates.begin(),
										currentCandidates.end(),
										destNPC)
										!= currentCandidates.end();
								if (valid)
								{
									valid =
										resolveFastInteractionNPCDestinationKind(
											*destNPC, actor)
											== act.destKind
										&& shouldUseFastInteractionRightScript(
											*destNPC)
											== binding.useRightScript;
								}
							}
							else if (act.destKind == ndObj)
							{
								auto destObj = std::dynamic_pointer_cast<Object>(fastDestGEPtr);
								const auto currentCandidates =
									gm->objectManager->findRadiusScriptViewObj(
										actorPosition,
										FastInteractionTileDistance);
								valid = destObj != nullptr
									&& std::find(
										currentCandidates.begin(),
										currentCandidates.end(),
										destObj)
										!= currentCandidates.end();
								if (valid)
								{
									valid =
										destObj->shouldUseRightScriptForPrimaryInteraction()
											== binding.useRightScript;
								}
							}
							if (!valid)
							{
								break;
							}
							act.dest = fastDestGEPtr->position;
							act.destGE = binding.target;
							act.useRightScript =
								binding.useRightScript;
							submitLegacyWorldAction(act, binding.touchMovement);
						}
					}
					break;
				}
			}
		}
	}
}

void GameController::onEvent()
{
	// onEvent reads the virtual joystick below. Synchronize first so a contact
	// held across background/focus loss cannot enqueue one stale NextAction.
	synchronizeInputLifecycle();
	if (!gm->global.data.canInput || gm->hasPendingTrapScript())
	{
		return;
	}
	getFriendlyMagicTarget();
	const bool worldInputBlocked =
		gm->menu != nullptr && gm->menu->blocksWorldInput();
	if (mouseWorldInputSuppressedUntilRelease
		&& !engine->getMousePressed(MBC_MOUSE_LEFT))
	{
		mouseWorldInputSuppressedUntilRelease = false;
	}
	bool pointerInputOwnedByUI = gm->menu != nullptr
		&& (gm->menu->ownsPointerTransaction(TOUCH_MOUSEID)
			|| gm->menu->hasPointerDownInTree(TOUCH_MOUSEID));
	pointerInputOwnedByUI = pointerInputOwnedByUI
		|| virtualControlPointerTransactions.find(TOUCH_MOUSEID)
			!= virtualControlPointerTransactions.end()
		|| (joystickPanel != nullptr
			&& joystickPanel->hasPointerDownInTree(TOUCH_MOUSEID))
		|| (skillPanel != nullptr
			&& skillPanel->hasPointerDownInTree(TOUCH_MOUSEID));
	pointerInputOwnedByUI = pointerInputOwnedByUI
		|| mouseWorldInputSuppressedUntilRelease;
	const bool leftMousePressed =
		engine->getMousePressed(MBC_MOUSE_LEFT);
	handleLegacyHeldMouseMovement(
		leftMousePressed,
		pointerInputOwnedByUI);
	if (!worldInputBlocked)
	{
		// 键盘控制移动
		handleLegacyKeyboardMovement(
			engine->getKeyPress(KEY_UP),
			engine->getKeyPress(KEY_DOWN),
			engine->getKeyPress(KEY_LEFT),
			engine->getKeyPress(KEY_RIGHT),
			engine->getKeyPress(KEY_LSHIFT)
				|| engine->getKeyPress(KEY_RSHIFT));
	}
//#endif
    
	NextAction act;
	if (!touchControlsVisible || touchLayoutEditing || joystickPanel == nullptr ||
		joystickPanel->joystick == nullptr || skillPanel == nullptr)
	{
		gm->fastSelectingList.clear();
		return;
	}
	bool joystickAction = true;
	if (joystickPanel->joystick->isRunning())
	{
		if (!gm->player->isRunDisabled())
		{
			act.action = acARun;
		}
		else
		{
			act.action = acAWalk;
		}
	}
	else if (joystickPanel->joystick->isWalking())
	{
		act.action = acAWalk;
	}
	else
	{
		joystickAction = false;
	}
	if (joystickAction && (gm->player->nextAction == nullptr || gm->player->nextAction->action == acRun|| gm->player->nextAction->action == acWalk || gm->player->nextAction->action == acARun|| gm->player->nextAction->action == acAWalk))
	{
		auto dirList = joystickPanel->joystick->getDirectionList();
		bool steping = false;
		auto actionActor = gm->player->getActionActor();
		Point playerPos = actionActor != nullptr ? actionActor->getPosition() : gm->player->getPosition();
		for (size_t i = 0; i < dirList.size(); i++)
		{
			auto step = gm->map->getSubPoint(playerPos, dirList[i]);
			if (playerPos == step)
			{
				break;
			}
			if (!gm->map->isInMap(step))
			{
				continue;
			}
            const bool breakOut = actionActor != nullptr
                && gm->map->spatialIndex.containsReservation(*actionActor, step);
            if (!breakOut && actionActor != nullptr && gm->map->canWalkDirectlyTo(actionActor->getPosition(), dirList[i]))
			{
				act.dest = step;
				steping = true;
				submitLegacyWorldAction(act);
				break;
			}
			if (breakOut)
			{
				break;
			}
		}
		if (!steping)
		{
			if (dirList.size() > 0 && actionActor != nullptr && actionActor->isStanding())
			{
				if (actionActor != nullptr)
				{
					actionActor->direction = *dirList.begin();
				}
			}

		}
	}


	if (!gm->inEvent)
	{
		gm->fastSelectingList.resize(0);
		const int radius = FastInteractionTileDistance;
		auto actionActor = gm->player->getActionActor();
		const NPC& actor = actionActor ? *actionActor : *gm->player;
		const Point playerPos = actor.getPosition();
		auto tempObjList = gm->objectManager->findRadiusScriptViewObj(playerPos, radius);
		for (int i = 0; i < tempObjList.size(); ++i)
		{
			NextAction action;
			action.destKind = ndObj;
			action.destGE = tempObjList[i];
			action.dest = tempObjList[i]->position;
			action.distance = gm->map->calDistance(playerPos, tempObjList[i]->position);
			action.useRightScript = tempObjList[i]->shouldUseRightScriptForPrimaryInteraction();
			gm->fastSelectingList.push_back(action);
		}
		for (const auto& npc : gm->npcManager->findRadiusFastSelectionNPC(playerPos, radius))
		{
			NextAction action;
			action.destKind = resolveFastInteractionNPCDestinationKind(*npc, actor);
			if (action.destKind == ndNone)
			{
				continue;
			}
			action.destGE = npc;
			action.dest = npc->getPosition();
			action.distance = gm->map->calDistance(playerPos, action.dest);
			action.useRightScript = shouldUseFastInteractionRightScript(*npc);
			gm->fastSelectingList.push_back(action);
		}

		std::sort(gm->fastSelectingList.begin(), gm->fastSelectingList.end(), gm->actionCmp);
		if (gm->fastSelectingList.size() > FASTBTN_COUNT)
		{
			gm->fastSelectingList.resize(FASTBTN_COUNT);
		}
		for (int i = 0; i < gm->fastSelectingList.size(); ++i)
		{
			auto fastItemPtr = gm->fastSelectingList[i].destGE.lock();
			if (!fastItemPtr)
			{
				setFastSelectBtn(i, false, "");
				continue;
			}
			if (gm->fastSelectingList[i].destKind == ndTalk
				|| gm->fastSelectingList[i].destKind == ndAttack)
			{
				auto fastNPC = std::dynamic_pointer_cast<NPC>(fastItemPtr);
				if (fastNPC)
				{
					setFastSelectBtn(
						i,
						true,
						Config::hideNpcQuickSelectDigits ? hideQuickSelectDigits(fastNPC->npcName) : fastNPC->npcName,
						fastNPC->isEnemy());
				}
				else
				{
					setFastSelectBtn(i, false, "");
				}
			}
			else
			{
				auto fastObj = std::dynamic_pointer_cast<Object>(fastItemPtr);
				if (fastObj)
				{
					setFastSelectBtn(i, true, fastObj->objName);
				}
				else
				{
					setFastSelectBtn(i, false, "");
				}
			}
		}

		for (int i = gm->fastSelectingList.size(); i < FASTBTN_COUNT; ++i)
		{
			setFastSelectBtn(i, false);
		}
	}
	else
	{
		for (int i = 0; i < FASTBTN_COUNT; ++i)
		{
			setFastSelectBtn(i, false);
		}
	}
}

void GameController::processPhysicalInputFrame()
{
	const auto& input = engine->inputActions();
	synchronizeInputLifecycle();
	if (!input.isInputContextActive())
	{
		worldInputWasEnabled = false;
		return;
	}
	const std::uint32_t currentGamepadInstanceID =
		input.activeGamepadID();
	if (activeGamepadInstanceID != 0
		&& currentGamepadInstanceID != activeGamepadInstanceID)
	{
		cancelPendingControllerInteraction(true);
		if (gm != nullptr && gm->menu != nullptr)
		{
			gm->menu->cancelControllerInteraction();
		}
	}
	activeGamepadInstanceID = currentGamepadInstanceID;
	if (gm != nullptr && gm->menu != nullptr
		&& (gm->inEvent || !gm->global.data.canInput))
	{
		// Script-opened shops still own live UI hints while world input is blocked.
		// Context transitions clear stale hints; only cancel slot transfers here.
		gm->menu->controllerTransfers().cancel();
	}
	const bool semanticInputBlocked = isFrameSemanticInputBlocked();
	const bool worldInputContextEnabled = canHandleWorldInput();
	if (worldInputContextObserved
		&& worldInputWasEnabled != worldInputContextEnabled)
	{
		// Entering and leaving a world-input barrier are both context changes.
		// Releasing only on entry lets a stick or button pressed while a menu or
		// story context is active leak into gameplay on the first return frame.
		engine->releasePhysicalInputsForContextTransition();
	}
	worldInputContextObserved = true;
	worldInputWasEnabled = worldInputContextEnabled;
	// A semantic UI action is a one-frame consumption decision, not a durable
	// input-context transition. It blocks the physical aliases below without
	// arming the neutral gate that real menu/story context changes require.
	const bool worldInputEnabled =
		worldInputContextEnabled && !semanticInputBlocked;
	if (!worldInputEnabled)
	{
		cancelPendingControllerInteraction(true);
	}
	else
	{
		validateControllerFocusedTarget();
	}
	if (!semanticInputBlocked)
	{
		handlePhysicalInput();
	}
}

void GameController::onUpdate()
{
	const bool shouldBeVisible = !gm->inEvent && !gm->hasPendingTrapScript();
	if (visible && !shouldBeVisible)
	{
		// Once this observer becomes hidden, pointer-up/cancel no longer visits
		// it. End all virtual-control transactions at the visibility boundary
		// so a release during the story event cannot leave UI ownership behind.
		cancelTouchControlPointerTransactions();
		clearFriendlyMagicTargets();
	}
	visible = shouldBeVisible;
	if (skillPanel != nullptr && skillPanel->rightJumpBtn != nullptr && gm->player != nullptr)
	{
		skillPanel->rightJumpBtn->visible = touchLayoutJumpAvailable && !gm->player->isJumpDisabled();
	}
	updateTouchMedicine();

	// 同步小地图按钮 checked 状态与 MapThumbnailMenu 可见性。
	// 处理以下场景中菜单被关闭时按钮状态同步：
	// - MapThumbnailMenu 自身关闭按钮
	// - MenuController::clearMenu()（ESC/退出）
	// - 切换地图或退出游戏时菜单被清理
	// - F8/M/TAB 快捷键切换（桌面端兼容，移动端一般无键盘）
	if (skillPanel != nullptr && skillPanel->minimapButton != nullptr)
	{
		auto minimapButton = skillPanel->minimapButton;
		bool menuVisible = false;
		if (gm->menu != nullptr && gm->menu->mapThumbnailMenu != nullptr)
		{
			menuVisible = gm->menu->mapThumbnailMenu->visible;
		}
		if (minimapButton->checked != menuVisible)
		{
			minimapButton->setChecked(menuVisible);
		}
		// 游戏进入事件剧情时隐藏按钮，避免遮挡对话
		minimapButton->visible = shouldBeVisible && touchLayoutMinimapAvailable;
	}
}

bool GameController::canShowWorldControllerHint() const
{
	return visible && canHandleWorldInput() && gm->map->data != nullptr
		&& !Element::currentRunOwnerBlocksParentInput()
		&& (gm->menu == nullptr || !gm->menu->hasActiveControllerPromptOwner());
}

void GameController::onPreviewPointerEvent(AEvent& event)
{
	synchronizeInputLifecycle();
	EventTouchID completedPointerID = TOUCH_UNTOUCHEDID;
	if (event.eventType == ET_MOUSEUP
		&& event.eventData == MBC_MOUSE_LEFT)
	{
		completedPointerID = TOUCH_MOUSEID;
		mouseWorldInputSuppressedUntilRelease = false;
	}
	else if (event.eventType == ET_FINGERUP
		|| event.eventType == ET_FINGERCANCEL)
	{
		completedPointerID = event.eventData;
	}
	if (completedPointerID != TOUCH_UNTOUCHEDID)
	{
		virtualControlPointerTransactions.erase(completedPointerID);
		blockedLayoutContacts.erase(completedPointerID);
	}
	if (event.eventType == ET_MOUSEDOWN
		&& event.eventData == MBC_MOUSE_LEFT && acceptsPointerContact(TOUCH_MOUSEID))
	{
		mouseWorldInputSuppressedUntilRelease = false;
	}
	EventTouchID pointerID = TOUCH_UNTOUCHEDID;
	if (event.eventType == ET_MOUSEDOWN
		&& event.eventData == MBC_MOUSE_LEFT)
	{
		pointerID = TOUCH_MOUSEID;
	}
	else if (event.eventType == ET_FINGERDOWN)
	{
		pointerID = event.eventData;
	}
	if (pointerID != TOUCH_UNTOUCHEDID
		&& ((joystickPanel != nullptr
				&& joystickPanel->hasPointerDownInTree(pointerID))
			|| (skillPanel != nullptr
				&& skillPanel->hasPointerDownInTree(pointerID))))
	{
		virtualControlPointerTransactions.insert(pointerID);
	}
}

bool GameController::onHandleEvent(AEvent & e)
{
	synchronizeInputLifecycle();
	EventTouchID completedPointerID = TOUCH_UNTOUCHEDID;
	if (e.eventType == ET_MOUSEUP
		&& e.eventData == MBC_MOUSE_LEFT)
	{
		completedPointerID = TOUCH_MOUSEID;
	}
	else if (e.eventType == ET_FINGERUP
		|| e.eventType == ET_FINGERCANCEL)
	{
		completedPointerID = e.eventData;
	}
	if (completedPointerID != TOUCH_UNTOUCHEDID)
	{
		virtualControlPointerTransactions.erase(completedPointerID);
		if (blockedLayoutContacts.erase(completedPointerID) != 0)
		{
			return true;
		}
	}
	if (!gm->global.data.canInput || gm->hasPendingTrapScript())
	{
		return false;
	}
	const bool isWorldPointerDown =
		e.eventType == ET_MOUSEDOWN || e.eventType == ET_FINGERDOWN;
	EventTouchID pointerID = TOUCH_UNTOUCHEDID;
	if (e.eventType == ET_MOUSEDOWN
		&& e.eventData == MBC_MOUSE_LEFT)
	{
		pointerID = TOUCH_MOUSEID;
	}
	else if (e.eventType == ET_FINGERDOWN)
	{
		pointerID = e.eventData;
	}
	if (pointerID != TOUCH_UNTOUCHEDID && !acceptsPointerContact(pointerID))
	{
		return true;
	}
	if (pointerID != TOUCH_UNTOUCHEDID
		&& ((joystickPanel != nullptr
				&& joystickPanel->hasPointerDownInTree(pointerID))
			|| (skillPanel != nullptr
				&& skillPanel->hasPointerDownInTree(pointerID))))
	{
		virtualControlPointerTransactions.insert(pointerID);
		// A visible virtual control owns this concrete pointer transaction.
		// Its onEvent() callback still commits later in the frame; returning
		// here only prevents the same down edge from reaching world input.
		return true;
	}
	if (gm->menu != nullptr
		&& (isWorldPointerDown
			? gm->menu->blocksWorldPointerInput()
			: e.eventType == ET_KEYDOWN
				? gm->menu->blocksWorldKeyboardInput()
				: gm->menu->blocksWorldInput()))
	{
		return false;
	}

	std::shared_ptr<NPC> pointerNPC;
	std::shared_ptr<Object> pointerObject;
	if (isWorldPointerDown)
	{
		if (!gm->isWorldPointerReady())
		{
			return true;
		}
		const PointEx position = gm->screenToWorldCanvas(
			{ static_cast<float>(e.eventX), static_cast<float>(e.eventY) });
		gm->map->addWaterRipple(position.x, position.y);
		if (e.eventType == ET_MOUSEDOWN && dragging == TOUCH_UNTOUCHEDID)
		{
			pointerNPC = getPointerHitNPC(gm, e.eventX, e.eventY);
			if (!pointerNPC)
			{
				pointerObject = getPointerHitObject(gm, e.eventX, e.eventY);
			}
		}
	}

	if (e.eventType == ET_KEYDOWN)
	{
		if (e.eventData == KEY_V)
		{
			if (gm->player->isControllingCharacter())
			{
				return true;
			}
			tryToggleLegacySit();
			return true;
		}
		else if (e.eventData == KEY_Q || e.eventData == KEY_E)
		{
			bool hasShift = engine->getKeyPress(KEY_LSHIFT) || engine->getKeyPress(KEY_RSHIFT);
			bool hasAlt = engine->getKeyPress(KEY_LALT) || engine->getKeyPress(KEY_RALT);
			bool useRightScript = engine->getKeyPress(KEY_LCTRL) || engine->getKeyPress(KEY_RCTRL);
			if (!hasShift && !hasAlt)
			{
				bool queued = e.eventData == KEY_Q
					? gm->queueNearestObjectInteraction(useRightScript, false, KeyboardAutoInteractionTileDistance)
					: gm->queueNearestNPCInteraction(useRightScript, false, KeyboardAutoInteractionTileDistance);
				if (queued)
				{
					return true;
				}
			}
		}
		else if (e.eventData == KEY_A || 
				e.eventData == KEY_S || 
				e.eventData == KEY_D ||
				e.eventData == KEY_F ||
				e.eventData == KEY_G)
		{
			if (gm->player->isControllingCharacter())
			{
				gm->showMessage("控制中不能使用武功");
				return true;
			}
			NextAction act;
			act.action = acMagic;
			if (std::shared_ptr<NPC> target = getClickedNPC(gm))
			{
				act.dest = target->getPosition();
				act.destGE = target;
			}
			else
			{
				act.dest = gm->getMousePoint();
			}
			switch (e.eventData)
			{
			case KEY_A:
				act.actionParam = 0;
				break;
			case KEY_S:
				act.actionParam = 1;
				break;
			case KEY_D:
				act.actionParam = 2;
				break;
			case KEY_F:
				act.actionParam = 3;
				break;
			case KEY_G:
				act.actionParam = 4;
				break;
			default:
				act.actionParam = 0;
				break;
			} 
			if (act.actionParam >= gm->magicManager.bottomCount())
			{
				return true;
			}
			_last_magic_index = act.actionParam;
			submitLegacyWorldAction(act);
			return true;
		}
		else if (e.eventData == KEY_Z || e.eventData == KEY_X || e.eventData == KEY_C)
		{
			int itemIndex = gm->goodsManager.bottomBegin();
			switch (e.eventData)
			{
			case KEY_Z: itemIndex += 0; break;
			case KEY_X: itemIndex += 1; break;
			case KEY_C: itemIndex += 2; break;
			default:
				break;
			}
			if (itemIndex < gm->goodsManager.bottomBegin() + gm->goodsManager.bottomCount())
			{
				if (gm->goodsManager.useItem(itemIndex))
				{
					prepareLegacyWorldAction();
				}
			}
			return true;
		}
	}
	else if (dragging == TOUCH_UNTOUCHEDID
		&& e.eventType == ET_MOUSEDOWN
		&& !pointerNPC && !pointerObject
		&& touchingID != TOUCH_UNTOUCHEDID)
	{
		if (e.eventData == MBC_MOUSE_LEFT)
		{
			MouseAlreadyDown = true;
			Point pos = gm->getMousePoint(e.eventX, e.eventY);

			NextAction act;

			if (engine->getKeyPress(KEY_LALT) || engine->getKeyPress(KEY_RALT))
			{
				act.action = acJump;
			}
			else if (engine->getKeyPress(KEY_LSHIFT) || engine->getKeyPress(KEY_RSHIFT))
			{
				act.action = acRun;
			}
			else
			{
				act.action = acWalk;
			}

			act.dest = pos;
			submitLegacyWorldAction(act);
			return true;
		}
		else if (e.eventData == MBC_MOUSE_RIGHT && _last_magic_index >= 0)
		{
			NextAction act;
			act.action = acMagic;
			act.dest = gm->getMousePoint(e.eventX, e.eventY);
			act.actionParam = _last_magic_index;
			submitLegacyWorldAction(act);
			return true;
		}
	}
	else if (const auto& clickedNPC = pointerNPC; clickedNPC != nullptr)
	{
		if (e.eventData == MBC_MOUSE_RIGHT && clickedNPC->scriptFileRight.empty()
			&& isFriendlyTargetSkill(_last_magic_index) && Magic::isValidFriendlyTarget(clickedNPC))
		{
			NextAction support;
			support.action = acMagic;
			support.actionParam = _last_magic_index;
			support.dest = clickedNPC->getPosition();
			support.destGE = clickedNPC;
			submitLegacyWorldAction(support);
			return true;
		}
		NextAction act;
		if (engine->getKeyPress(KEY_LALT) || engine->getKeyPress(KEY_RALT))
		{
			act.action = acJump;
		}
		else if (engine->getKeyPress(KEY_LSHIFT) || engine->getKeyPress(KEY_RSHIFT))
		{
			act.action = acRun;
		}
		else
		{
			act.action = acWalk;
		}
		if (act.action != acJump)
		{
			act.destGE = clickedNPC;
			bool useRightScript = clickedNPC->scriptFileRight != ""
				&& e.eventData == MBC_MOUSE_RIGHT;
			if (!useRightScript && clickedNPC->scriptFile == ""
				&& clickedNPC->scriptFileRight != "")
			{
				useRightScript = true;
			}
			if (useRightScript)
			{
				act.destKind = ndTalk;
				act.useRightScript = true;
			}
			else if (clickedNPC->isEnemy() || clickedNPC->isNoneFighter())
			{
				act.destKind = ndAttack;
			}
			else
			{
				act.destKind = ndTalk;
			}
		}
		act.dest = clickedNPC->getPosition();
		submitLegacyWorldAction(act);
	}
	else if (const auto& clickedObject = pointerObject; clickedObject != nullptr)
	{
		NextAction act;
		if (engine->getKeyPress(KEY_LALT) || engine->getKeyPress(KEY_RALT))
		{
			act.action = acJump;
		}
		else if (engine->getKeyPress(KEY_LSHIFT) || engine->getKeyPress(KEY_RSHIFT))
		{
			act.action = acRun;
		}
		else
		{
			act.action = acWalk;
		}
		if (act.action != acJump)
		{
			act.destGE = clickedObject;
			act.destKind = ndObj;
			act.useRightScript = clickedObject->scriptFileRight != ""
				&& e.eventData == MBC_MOUSE_RIGHT;
			if (!act.useRightScript
				&& clickedObject->shouldUseRightScriptForPrimaryInteraction())
			{
				act.useRightScript = true;
			}
		}
		act.dest = clickedObject->position;
		submitLegacyWorldAction(act);
	}
	else if (e.eventType == ET_FINGERDOWN && touchingID == e.eventData)
	{
		auto player = gm->player;
		auto actionActor = player->getActionActor();

		if (actionActor != nullptr && actionActor->nowAction != acDeath && actionActor->nowAction != acHide)
		{
			NextAction act;
			if (!player->isControllingCharacter() && !player->isRunDisabled())
			{
				act.action = acRun;
			}
			else
			{
				act.action = acWalk;
			}
			Point pos = gm->getMousePoint(e.eventX, e.eventY);
			act.evaluateRunThewForPath = !player->isControllingCharacter();
			act.destGE.reset();
			act.dest = pos;
			submitLegacyWorldAction(act, true);
		}
		return true;
	}

	return false;
}


void GameController::setFastSelectBtn(
	int index,
	bool sVisible,
	std::string str,
	bool hostile)
{
	constexpr unsigned int DefaultFastSelectTextColor = 0xFF000000;
	constexpr unsigned int HostileFastSelectTextColor = 0xFFFF0000;
	if (skillPanel == nullptr || index < 0 || index >= FASTBTN_COUNT ||
		skillPanel->fastBtn[index] == nullptr)
	{
		return;
	}
	auto& button = skillPanel->fastBtn[index];
	button->setStrColor(hostile
		? HostileFastSelectTextColor
		: DefaultFastSelectTextColor);
	button->visible = sVisible && button->activated;
	if (button->visible)
	{
		if (fitFastInteractionLabels && button->getFontSize() > 0)
		{
			const int limit = std::max(1, (button->rect.w - 12) / button->getFontSize());
			if (convert::GetUtf8LetterCount(str.c_str()) > limit)
			{
				const auto chunks = convert::splitString(str, std::max(1, limit - 1));
				str = chunks.empty() || limit == 1 ? u8"…" : chunks.front() + u8"…";
			}
		}
		button->setUTF8Str(str);
	}
	else
	{
		button->setUTF8Str("");
	}
}


Point GameController::getPlayerRelativePosition(float angle, float distance, float xFactor)
{
	Point relativePos;
	relativePos.x = (int)round(-sin(angle) * distance * xFactor);
	relativePos.y = (int)round(cos(angle) * distance);
	auto actionActor = gm->player->getActionActor();
	auto playerPos = actionActor != nullptr
		? actionActor->getScreenPosition(gm->camera->position, gm->camera->offset)
		: gm->player->getScreenPosition(gm->camera->position, gm->camera->offset);
	playerPos.y -= TILE_HEIGHT / 2;
	relativePos = relativePos + playerPos;
	return gm->worldCanvasToTile(
		{ static_cast<float>(relativePos.x), static_cast<float>(relativePos.y) });
}
