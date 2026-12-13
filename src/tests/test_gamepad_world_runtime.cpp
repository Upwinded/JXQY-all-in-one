#include "../Game/Data/NPCAction/NPCActionStand.h"
#include "SceneFixtureMembers.h"
#include "SpatialTestQueries.h"
#include "../Game/Menu/GambleMenu.h"
#include "../Resource/ResourceCatalog.h"
#include "../Game/Data/Map.h"
#include "../Game/Data/Effect.h"
#include "../Engine/Engine.h"
#include "../Game/Data/MobileTouchInteraction.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/Menu/Menu.h"
#include "../Game/Game.h"
#include "../Game/Menu/Dialog.h"
#include "../Game/Menu/EquipMenu.h"
#include "../Game/Menu/GoodsMenu.h"
#include "../Game/Menu/MapThumbnailMenu.h"
#include "../Game/Menu/MemoMemu.h"
#include "../Game/Menu/MsgBox.h"
#include "../Game/Menu/SkillsPanel.h"
#include "../Game/Menu/MinimapToggleButton.h"
#include "../Game/Menu/UIFocusManager.h"
#include "../Game/Config/Config.h"
#include "../Image/IMP.h"
#include "../Input/InputAction.h"
#include "../Resource/ResourceManager.h"
#include "../File/INIReader.h"
#include "HeadlessPhysicalInputTestHarness.h"
#include "TestTemporaryDirectory.h"
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>

#include <array>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

class GamepadWorldRuntimeTestAccess
{
public:
    static std::string fontName() { return Engine::getInstance()->font; }
	static void npcInfoFriendlyTarget(GameController& controller, const std::shared_ptr<NPC>& target)
	{
		controller.clearFriendlyMagicTargets();
		controller.controllerFriendlyTarget = target;
	}
	static void resizeAttributes(AttributePointMenu& menu, int width, int height) { menu.layout(width, height); }
	static int pendingAttributes(const AttributePointMenu& menu) { return menu.pendingTotal(); }
	static int firstAttributeRow(const AttributePointMenu& menu) { return menu.firstRow; }
	static Rect attributeAdjust(const AttributePointMenu& menu, std::size_t row, bool add = true) { return (add ? menu.plus[row] : menu.minus[row])->rect; }
	static Rect attributeAction(const AttributePointMenu& menu, int action)
	{
		return (action == 0 ? menu.submitButton : action == 1 ? menu.resetButton : action == 2 ? menu.closeButton : menu.nextButton)->rect;
	}
	static bool attributeLayoutFits(const AttributePointMenu& menu)
	{
		const auto fits = [&](const auto& button)
		{
			const auto& r = button->rect;
			return !button->visible || (r.w >= 44 && r.h >= 44 && r.x >= menu.panel.x && r.y >= menu.panel.y
				&& r.x + r.w <= menu.panel.x + menu.panel.w && r.y + r.h <= menu.panel.y + menu.panel.h);
		};
		for (const auto& b : { menu.submitButton, menu.resetButton, menu.closeButton, menu.previousButton, menu.nextButton }) if (!fits(b)) return false;
		for (std::size_t i = 0; i < menu.plus.size(); ++i) if (!fits(menu.plus[i]) || !fits(menu.minus[i])) return false;
		return true;
	}
	static void resizeTree(SkillTreeMenu& menu, int width, int height) { menu.layout(width, height); }
	static std::size_t selectedTreeNode(const SkillTreeMenu& menu) { return menu.selected; }
	static bool confirmingTree(const SkillTreeMenu& menu) { return menu.confirming; }
	static int treeDetailPage(const SkillTreeMenu& menu) { return menu.detailPage; }
	static int treeScroll(const SkillTreeMenu& menu) { return menu.scrollOffset; }
	static void noteVisibleTreeNodes(const SkillTreeMenu& menu, std::vector<bool>& visited)
	{
		for (std::size_t i = 0; i < menu.nodeButtons.size(); ++i)
			if (menu.nodeButtons[i]->visible) visited[i] = true;
	}
	static Rect treeNode(const SkillTreeMenu& menu, std::size_t index) { return menu.nodeButtons[index]->rect; }
	static Rect treeLearnButton(const SkillTreeMenu& menu) { return menu.learnButton->rect; }
	static Rect treeScrollButton(const SkillTreeMenu& menu) { return menu.downButton->rect; }
	static bool treeLayoutFits(const SkillTreeMenu& menu)
	{
		const auto inside = [](const Rect& a, const Rect& b)
		{
			return a.x >= b.x && a.y >= b.y && a.x + a.w <= b.x + b.w && a.y + a.h <= b.y + b.h;
		};
		for (const auto& button : { menu.learnButton, menu.closeButton, menu.upButton, menu.downButton,
			menu.previousDetails, menu.nextDetails, menu.previousGroup, menu.nextGroup })
			if (button->visible && (button->rect.w < 44 || button->rect.h < 44 || !inside(button->rect, menu.panel))) return false;
		for (const auto& button : menu.nodeButtons)
			if (button->visible && (button->rect.w < 44 || button->rect.h < 44 || !inside(button->rect, menu.chart))) return false;
		return menu.chart.y + menu.chart.h <= menu.learnButton->rect.y
			&& menu.details.y + menu.details.h <= menu.learnButton->rect.y;
	}
	static void drawTree(SkillTreeMenu& menu) { menu.drawSelf(); }
	static void drawMenu(Element& menu) { menu.drawSelf(); }
	static void drawControllerHintFrame(GameController& controller)
	{
		auto* engine = Engine::getInstance();
		Element::frameGlobalInputHandler(engine);
		engine->renderClear(240, 240, 240, 255);
		controller.drawSelf();
		Element::frameOverlayDrawHandler(engine);
	}
	static void resizeControls(Element& root, int width, int height) { root.resizeAll(width, height); }
	static void joystickFrame(GameController& controller) { controller.onEvent(); }
	static void updateComponent(Element& component) { component.onUpdate(); }
	static bool ownsDrag(const std::shared_ptr<Button>& button, EventTouchID pointer)
	{
		return button->isDragging() && Element::dragging == pointer && Element::currentDragItem == button;
	}
	static void fastSample(GameController& controller, int index, bool visible, const std::string& text, bool hostile)
	{
		controller.setFastSelectBtn(index, visible, text, hostile);
	}
	static SDL_Renderer* exchangeRenderer(SDL_Renderer* value) { return Engine::renderer.exchange(value); }
	static Point logicalSize() { return { Engine::getInstance()->EngineBase::width, Engine::getInstance()->EngineBase::height }; }
	static void logicalSize(Point size) { Engine::getInstance()->EngineBase::width = size.x; Engine::getInstance()->EngineBase::height = size.y; }
	static std::size_t paperPage(const PaperMenu& paper) { return paper.pageIndex; }
	static std::size_t paperPageCount(const PaperMenu& paper) { return paper.pages.size(); }
	static Rect paperButton(const PaperMenu& paper, int index)
	{
		return index == 0 ? paper.previousButton->rect
			: (index == 1 ? paper.nextButton->rect : paper.closeButton->rect);
	}
	static void resizePaper(PaperMenu& paper, int width, int height) { paper.layout(width, height); }
	static std::string paperText(const PaperMenu& paper)
	{
		std::string result;
		for (const auto& page : paper.pages)
			for (const auto& line : page.lines)
				for (const auto& run : line) result += run.text;
		return result;
	}
	static bool paperContentFits(const PaperMenu& paper)
	{
		for (const auto& page : paper.pages)
			if (page.lines.size() * paper.lineHeight > static_cast<std::size_t>(paper.contentRect.h)) return false;
		for (const auto& button : { paper.previousButton, paper.nextButton, paper.closeButton })
			if (button->rect.h < 44 || button->rect.x < 0 || button->rect.y < 0
				|| button->rect.x + button->rect.w > paper.rect.w
				|| button->rect.y + button->rect.h > paper.rect.h) return false;
		return paper.contentRect.y + paper.contentRect.h <= paper.previousButton->rect.y;
	}

	static void advanceActorFrame(Element& element, UTime elapsed)
	{
		element.setTime(element.getTime() + elapsed);
		element.frameTime = elapsed;
		element.onUpdate();
	}

	static GameInput::PhysicalInputManager& inputManager()
	{
		return *Engine::getInstance()->physicalInputManager;
	}

	static void setRunningOwner(PElement owner)
	{
		Element::runningElement = { std::move(owner) };
	}

	static void clearRunningOwner()
	{
		Element::runningElement.clear();
	}

	static void dispatchElementEvents(Element& root)
	{
		root.allHandleEvents();
	}

	static void arrangeChildren(Element& root)
	{
		root.reArrangeChildren();
		for (const auto& child : root.children)
		{
			if (child != nullptr)
			{
				arrangeChildren(*child);
			}
		}
	}

	static void prepareHeadlessMapThumbnail(
		MapThumbnailMenu& menu,
		const Rect& bounds)
	{
		menu.removeAllChild();
		menu.thumbnailContainer = std::make_shared<ImageContainer>();
		menu.thumbnailContainer->rect = bounds;
		menu.thumbnailContainer->coverMouse = true;
		menu.addChild(menu.thumbnailContainer);
		menu.visible = false;
		menu.controllerCursorNormalizedX = 0.5f;
		menu.controllerCursorNormalizedY = 0.5f;
		menu.controllerCursorActive = false;
		menu.controllerFocusActive = false;
	}

	static Point mapCursorPixel(const MapThumbnailMenu& menu)
	{
		return menu.getControllerCursorPixel();
	}

	static bool mapCursorActive(const MapThumbnailMenu& menu)
	{
		return menu.controllerCursorActive;
	}

	static bool mapThumbnailCapturesPointer(
		const MapThumbnailMenu& menu)
	{
		return menu.thumbnailContainer != nullptr
			&& menu.thumbnailContainer->coverMouse;
	}

	static void resizeMap(MapThumbnailMenu& menu, Point size) { menu.onWindowResize(size.x, size.y); }
	static void updateMap(MapThumbnailMenu& menu) { menu.onUpdate(); }
	static bool mapAction(MapThumbnailMenu& menu, UIAction action) { return menu.onHandleUIAction(action); }
	static Point mapTilePixel(MapThumbnailMenu& menu, Point tile) { return menu.tileToThumbnailPixel(tile, {0.0, 0.0}); }
	static Point mapTileCenterPixel(MapThumbnailMenu& menu, Point tile) { return menu.tileToThumbnailPixel(tile, {0.0, -TILE_HEIGHT / 2.0}); }
	static void setMapCursorPixel(MapThumbnailMenu& menu, Point pixel) { menu.setControllerCursorFromPixel(pixel.x, pixel.y); }
	static bool mapPixelTile(MapThumbnailMenu& menu, Point pixel, Point& tile) { return menu.thumbnailPixelToTile(pixel.x, pixel.y, tile); }
	static std::pair<float, float> mapNormalizedCursor(const MapThumbnailMenu& menu)
	{
		return {menu.controllerCursorNormalizedX, menu.controllerCursorNormalizedY};
	}

	static void setMapCursorToTile(
		MapThumbnailMenu& menu,
		Point target)
	{
		const Point pixel = menu.tileToThumbnailPixel(
			target, { 0.0, 0.0 });
		menu.setControllerCursorFromPixel(pixel.x, pixel.y);
	}

	static PElement focusedMenu(const MenuController& menuController)
	{
		return menuController.controllerFocusedMenu.lock();
	}

	static void focusMemoMenu(MenuController& menuController)
	{
		if (menuController.memoMenu == nullptr)
		{
			return;
		}
		menuController.memoMenu->visible = true;
		menuController.memoMenu->activated = true;
		if (menuController.memoMenu->scrollbar != nullptr)
		{
			menuController.memoMenu->scrollbar->visible = true;
			menuController.memoMenu->scrollbar->activated = true;
			menuController.memoMenu->scrollbar->rect = { 20, 20, 16, 120 };
			if (menuController.memoMenu->scrollbar->parent == nullptr)
			{
				menuController.memoMenu->addChild(
					menuController.memoMenu->scrollbar);
			}
			menuController.memoMenu->configureControllerFocus();
		}
		menuController.memoMenu->activateControllerFocus(
			ControllerFocusTarget::Default);
		menuController.setControllerFocusedMenu(
			menuController.memoMenu,
			MenuController::ControllerMenuRole::Memo);
	}

	static void prepareHeadlessMemoFocus(MemoMenu& menu)
	{
		menu.removeAllChild();
		menu.memoText = nullptr;
		menu.scrollbar = std::make_shared<Scrollbar>();
		menu.scrollbar->rect = { 20, 20, 16, 120 };
		menu.scrollbar->min = 0;
		menu.scrollbar->max = 4;
		menu.scrollbar->position = 0;
		menu.scrollbar->visible = true;
		menu.scrollbar->activated = true;
		menu.addChild(menu.scrollbar);
		menu.configureControllerFocus();
		menu.visible = false;
	}

	static std::shared_ptr<GameElement> focusedTarget(
		const GameController& controller)
	{
		return controller.controllerFocusedTarget.lock();
	}

	static void setFocusedTarget(
		GameController& controller,
		const std::shared_ptr<GameElement>& target)
	{
		controller.controllerFocusedTarget = target;
	}

	static bool canHandleWorldInput(const GameController& controller)
	{
		return controller.canHandleWorldInput();
	}

	static void move(
		GameController& controller,
		float axisX,
		float axisY,
		float magnitude,
		bool running)
	{
		controller.handlePhysicalMovement(
			axisX, axisY, magnitude, running);
	}

	static void moveWithLegacyKeyboard(
		GameController& controller,
		bool up,
		bool down,
		bool left,
		bool right,
		bool running)
	{
		controller.handleLegacyKeyboardMovement(
			up, down, left, right, running);
	}

	static bool handleLegacyEvent(GameController& controller, AEvent event)
	{
		return controller.onHandleEvent(event);
	}
	static bool touchMap(GameController& controller, Point screenPosition)
	{
		controller.synchronizeInputLifecycle();
		controller.touchingID = 9391;
		const bool handled = controller.onHandleEvent(AEvent(ET_FINGERDOWN, 9391,
			screenPosition.x, screenPosition.y, false));
		controller.touchingID = TOUCH_UNTOUCHEDID;
		return handled;
	}

	static void previewControllerPointerEvent(
		GameController& controller,
		AEvent event)
	{
		controller.onPreviewPointerEvent(event);
	}

	static void synchronizeMenuInputLifecycle(MenuController& menuController)
	{
		menuController.synchronizeInputLifecycle();
	}

	static void seedHeadlessHeldMouseSuppression(
		GameController& controller)
	{
		// SDL's synthetic AEvent queue deliberately does not mutate
		// SDL_GetMouseState(). Model the exact post-lifecycle state that
		// synchronizeInputLifecycle() records when a real left button is still
		// physically held, without initializing a video window.
		controller.mouseWorldInputSuppressedUntilRelease = true;
	}

	static bool suppressesHeldMouseWorldInput(
		const GameController& controller)
	{
		return controller.mouseWorldInputSuppressedUntilRelease;
	}

	static void seedHeadlessHeldWorldMouse(GameController& controller)
	{
		controller.MouseAlreadyDown = true;
		controller.touchingID = TOUCH_MOUSEID;
	}

	static void runHeldWorldMouseFrame(
		GameController& controller,
		bool leftMousePressed,
		bool pointerInputOwnedByUI)
	{
		controller.handleLegacyHeldMouseMovement(
			leftMousePressed,
			pointerInputOwnedByUI);
	}

	static bool heldWorldMouseActive(const GameController& controller)
	{
		return controller.MouseAlreadyDown;
	}

	static void isolateHeldMouseForTouchControlsVisibilityChange(
		GameController& controller,
		bool leftMousePressed)
	{
		controller.isolateHeldMouseForTouchControlsVisibilityChange(
			leftMousePressed);
	}

	static bool submitLegacyWorldAction(
		GameController& controller,
		NextAction& action, bool touchMovement = false)
	{
		return controller.submitLegacyWorldAction(action, touchMovement);
	}

	static void submitLegacyMobileTouch(Element& element, int x, int y)
	{
		element.onMouseLeftDown(x, y);
	}

	static bool dispatchMobileChildPointerDownBeforeParent(
		Element& child,
		GameController& controller,
		EventTouchID pointerID,
		int x,
		int y)
	{
		// Element::allHandleEvents commits checkAllTouchDown() before its later
		// handleEvent() pass can reach GameController::onHandleEvent(). Preserve
		// that production order while exercising the real virtual child callback.
		child.onMouseLeftDown(x, y);
		return controller.onHandleEvent(
			AEvent(ET_FINGERDOWN, pointerID, x, y, false));
	}

	static bool dispatchMobileChildPointerUpBeforeParent(
		Element& child,
		GameController& controller,
		EventTouchID pointerID,
		int x,
		int y)
	{
		child.setTime(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS);
		child.touchingDownTime = 0;
		child.mouseLDownX = x;
		child.mouseLDownY = y;
		child.onMouseLeftUp(x, y);
		return controller.onHandleEvent(
			AEvent(ET_FINGERUP, pointerID, x, y, false));
	}

	static void prepareLongPressRelease(Element& child, int x, int y)
	{
		child.setTime(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS);
		child.touchingDownTime = 0;
		child.mouseLDownX = x;
		child.mouseLDownY = y;
	}

	static void dispatch(
		GameController& controller,
		GameInput::InputAction action,
		const GameInput::GamepadAxisState& axes = {})
	{
		controller.dispatchPhysicalWorldAction(action, axes);
	}
};

void setNpcInfoFriendlyTargetForTests(GameController& controller, const std::shared_ptr<NPC>& target)
{
	GamepadWorldRuntimeTestAccess::npcInfoFriendlyTarget(controller, target);
}

namespace
{
constexpr Point PlayerPosition = { 20, 20 };
constexpr int MapWidth = 48;
constexpr int MapHeight = 48;

bool check(bool condition, const std::string& message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool samePoint(Point left, Point right)
{
	return left.x == right.x && left.y == right.y;
}

std::shared_ptr<IMPImage> makeActionImage()
{
	auto image = std::make_shared<IMPImage>();
	image->directions = 8;
	image->interval = 16;
	image->frame.resize(8);
	return image;
}

class HeadlessPointerNPC : public NPC
{
public:
	bool mouseInRect(int x, int y) override
	{
		// Production NPC hit testing uses the current IMP frame. This headless
		// fixture has no raster resource, so preserve the production Element
		// bounds and event ordering while substituting only the pixel-mask test.
		return Element::mouseInRect(x, y);
	}
};

class HeadlessPointerObject : public Object
{
public:
	bool mouseInRect(int x, int y) override
	{
		return Element::mouseInRect(x, y);
	}
};

class GamepadWorldFixture
{
public:
	GamepadWorldFixture()
	{
		gameManager.global.data.canInput = true;
		gameManager.inEvent = false;
		gameManager.setGameplayPaused(false);

		gameManager.map->data = std::make_shared<MapData>();
		gameManager.map->data->head.width = MapWidth;
		gameManager.map->data->head.height = MapHeight;
		gameManager.map->data->tile.assign(
			MapHeight, std::vector<MapTile>(MapWidth));
		gameManager.map->createDataMap();

		gameManager.player->setPosition(PlayerPosition);
		gameManager.player->direction = 6;
		gameManager.player->canRun = true;
		gameManager.player->canJump = true;
		gameManager.player->canFight = true;
		gameManager.player->thew = 100;
		gameManager.player->info.thewMax = 100;
		gameManager.player->mana = 0;
		gameManager.player->info.manaMax = 100;

		auto actionImage = makeActionImage();
		gameManager.player->res.stand.imagePackage = actionImage;
		gameManager.player->res.walk.imagePackage = actionImage;
		gameManager.player->res.run.imagePackage = actionImage;
		gameManager.player->res.jump.imagePackage = actionImage;
		gameManager.player->res.attack.imagePackage = actionImage;
		gameManager.player->res.magic.imagePackage = actionImage;
		gameManager.player->res.sit.imagePackage = actionImage;
		gameManager.player->res.astand.imagePackage = actionImage;
		gameManager.player->res.awalk.imagePackage = actionImage;
		gameManager.player->res.arun.imagePackage = actionImage;
		gameManager.player->res.ajump.imagePackage = actionImage;
	}

	std::shared_ptr<Object> addObject(
		Point position,
		const std::string& name,
		const std::string& primaryScript = "controller_primary.lua")
	{
		auto object = std::make_shared<Object>();
		object->objName = name;
		object->scriptFile = primaryScript;
		object->setPosition(position);
		gameManager.objectManager->objectList.push_back(object);
		return object;
	}

	std::shared_ptr<HeadlessPointerObject> addHeadlessPointerObject(
		Point position,
		const std::string& name)
	{
		auto object = std::make_shared<HeadlessPointerObject>();
		object->objName = name;
		object->scriptFile = "controller_primary.lua";
		object->setPosition(position);
		gameManager.objectManager->objectList.push_back(object);
		return object;
	}

	std::shared_ptr<NPC> addNPC(
		Point position,
		const std::string& name,
		const std::string& primaryScript = "controller_npc_primary.lua",
		const std::string& alternateScript = "")
	{
		auto npc = std::make_shared<NPC>();
		npc->npcName = name;
		npc->kind = nkNormal;
		npc->relation = nrFriendly;
		npc->scriptFile = primaryScript;
		npc->scriptFileRight = alternateScript;
		npc->setPosition(position);
		SceneFixtureMembers::add(*gameManager.npcManager, npc);
		return npc;
	}

	std::shared_ptr<HeadlessPointerNPC> addHeadlessPointerNPC(
		Point position,
		const std::string& name)
	{
		auto npc = std::make_shared<HeadlessPointerNPC>();
		npc->npcName = name;
		npc->kind = nkNormal;
		npc->relation = nrFriendly;
		npc->scriptFile = "controller_npc_primary.lua";
		npc->setPosition(position);
		SceneFixtureMembers::add(*gameManager.npcManager, npc);
		return npc;
	}

	GameManager gameManager;
};

void runControllerInputFrame(
	GameController& controller,
	GameInput::PhysicalInputManager& inputManager,
	std::uint64_t& nowMilliseconds,
	std::uint64_t elapsedMilliseconds = 10)
{
	nowMilliseconds += elapsedMilliseconds;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	controller.processPhysicalInputFrame();
}

void setButtonAndRunControllerFrame(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	bool down,
	GameController& controller,
	GameInput::PhysicalInputManager& inputManager,
	std::uint64_t& nowMilliseconds)
{
	gamepad.setButton(button, down);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
}

void tapButtonThroughController(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	GameController& controller,
	GameInput::PhysicalInputManager& inputManager,
	std::uint64_t& nowMilliseconds)
{
	setButtonAndRunControllerFrame(gamepad, button, true,
		controller, inputManager, nowMilliseconds);
	setButtonAndRunControllerFrame(gamepad, button, false,
		controller, inputManager, nowMilliseconds);
	// A shoulder tap may be resolved after the chord grace window. Advancing an
	// idle production frame keeps this test valid for that input contract.
	runControllerInputFrame(controller, inputManager, nowMilliseconds,
		GameInput::PhysicalInputManager::ShoulderChordGraceMilliseconds + 1);
}

void setAxisAndRunControllerFrame(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadAxis axis,
	Sint16 value,
	GameController& controller,
	GameInput::PhysicalInputManager& inputManager,
	std::uint64_t& nowMilliseconds)
{
	gamepad.setAxis(axis, value);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
}

struct TriggerPulseObservation
{
	bool pressedBeforeControllerDispatch = false;
	bool releasedAfterControllerDispatch = false;
	float neutralAxisValue = 0.0f;
};

TriggerPulseObservation pulseTriggerThroughController(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadAxis trigger,
	GameController& controller,
	GameInput::PhysicalInputManager& inputManager,
	std::uint64_t& nowMilliseconds)
{
	const GameInput::InputAction action = trigger == SDL_GAMEPAD_AXIS_LEFT_TRIGGER
		? GameInput::InputAction::CycleInteractionTarget
		: GameInput::InputAction::CastSkill1;
	gamepad.setAxis(trigger, SDL_JOYSTICK_AXIS_MAX);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	TriggerPulseObservation observation;
	observation.pressedBeforeControllerDispatch =
		inputManager.wasActionPressed(action);
	controller.processPhysicalInputFrame();

	// SDL_SetJoystickVirtualAxis accepts the underlying signed joystick range;
	// virtual gamepad triggers are neutral at SDL_JOYSTICK_AXIS_MIN, not zero.
	gamepad.setAxis(trigger, SDL_JOYSTICK_AXIS_MIN);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	controller.processPhysicalInputFrame();
	observation.releasedAfterControllerDispatch =
		!inputManager.isActionDown(action);
	observation.neutralAxisValue = trigger == SDL_GAMEPAD_AXIS_LEFT_TRIGGER
		? inputManager.axes().leftTrigger
		: inputManager.axes().rightTrigger;
	return observation;
}

class HeadlessGamepadUIRoot : public Element
{
public:
	explicit HeadlessGamepadUIRoot(GameManager& gameManager)
		: gameManager(gameManager)
	{
	}

private:
	bool onHandleUIAction(UIAction action) override
	{
		return gameManager.menu != nullptr
			&& gameManager.menu->handleUIAction(action);
	}

	GameManager& gameManager;
};

class WorldPointerDispatchProbe : public Element
{
public:
	WorldPointerDispatchProbe()
	{
		setPriority(epItem);
		coverMouse = false;
	}

	int pointerDownCount = 0;

private:
	bool onHandleEvent(AEvent& event) override
	{
		if (event.eventType != ET_MOUSEDOWN
			&& event.eventType != ET_FINGERDOWN)
		{
			return false;
		}
		pointerDownCount++;
		// Observe entry into the world layer without replacing the production
		// GameController behavior that follows at epController.
		return false;
	}
};

void dispatchPointerTapThroughElementTree(
	Element& root,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	AEvent pointerMotion(
		ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false);
	AEvent pointerDown(ET_MOUSEDOWN, MBC_MOUSE_LEFT, x, y, false);
	AEvent pointerUp(ET_MOUSEUP, MBC_MOUSE_LEFT, x, y, false);
	Engine::getInstance()->pushEvent(pointerMotion);
	Engine::getInstance()->pushEvent(pointerDown);
	Engine::getInstance()->pushEvent(pointerUp);
	GamepadWorldRuntimeTestAccess::dispatchElementEvents(root);
}

void dispatchPointerEventThroughElementTree(
	Element& root,
	AEvent event)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(event);
	GamepadWorldRuntimeTestAccess::dispatchElementEvents(root);
}

void dispatchPointerEventsThroughElementTree(
	Element& root,
	std::initializer_list<AEvent> events)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	for (AEvent event : events)
	{
		Engine::getInstance()->pushEvent(event);
	}
	GamepadWorldRuntimeTestAccess::dispatchElementEvents(root);
}

void synchronizePointerTestLifecycle(GameManager& gameManager)
{
	gameManager.controller->synchronizeInputLifecycle();
	GamepadWorldRuntimeTestAccess::synchronizeMenuInputLifecycle(
		*gameManager.menu);
}

void attachHeadlessWorldPointerTarget(
	const PElement& manager,
	const PElement& target,
	const Rect& hitBounds)
{
	target->rect = hitBounds;
	target->coverMouse = true;
	target->visible = true;
	target->activated = true;
	manager->addChild(target);
}

bool runMapPointerElementTreeTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	auto mapMenu = std::make_shared<MapThumbnailMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
		*mapMenu, { 240, 120, 200, 160 });
	gameManager.menu->mapThumbnailMenu = mapMenu;
	gameManager.menu->addChild(mapMenu);
	mapMenu->setControllerVisible(true);

	auto worldProbe = std::make_shared<WorldPointerDispatchProbe>();
	gameManager.addChild(worldProbe);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);

	auto& player = *gameManager.player;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	dispatchPointerTapThroughElementTree(gameManager, 40, 40);
	bool ok = check(worldProbe->pointerDownCount == 1
			&& player.nextAction != nullptr
			&& player.nextAction->action == acWalk
			&& player.nextAction->destGE.expired(),
		"nonmodal map swallowed or changed a production ground click outside"
		" its actual hit surface");

	auto pointerNPC = fixture.addHeadlessPointerNPC(
		{ 21, 20 }, "map pointer-tree NPC");
	attachHeadlessWorldPointerTarget(
		gameManager.npcManager, pointerNPC, { 45, 45, 10, 10 });
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = -1;
	const int pointerDownsBeforeNPC = worldProbe->pointerDownCount;
	dispatchPointerTapThroughElementTree(gameManager, 50, 50);
	ok = check(worldProbe->pointerDownCount == pointerDownsBeforeNPC + 1
			&& player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == pointerNPC
			&& player.nextAction->destKind == ndTalk,
		"nonmodal map swallowed or changed a production NPC click outside"
		" its actual hit surface") && ok;

	auto pointerObject = fixture.addHeadlessPointerObject(
		{ 22, 20 }, "map pointer-tree item");
	attachHeadlessWorldPointerTarget(
		gameManager.objectManager, pointerObject, { 58, 58, 10, 10 });
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = 0;
	const int pointerDownsBeforeObject = worldProbe->pointerDownCount;
	dispatchPointerTapThroughElementTree(gameManager, 60, 60);
	ok = check(worldProbe->pointerDownCount == pointerDownsBeforeObject + 1
			&& player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == pointerObject
			&& player.nextAction->destKind == ndObj,
		"nonmodal map swallowed or changed a production item click outside"
		" its actual hit surface") && ok;

	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;
	const int pointerDownsBeforeMap = worldProbe->pointerDownCount;
	dispatchPointerTapThroughElementTree(gameManager, 300, 180);
	ok = check(worldProbe->pointerDownCount == pointerDownsBeforeMap
			&& player.nextAction != nullptr
			&& player.nextAction->destGE.expired(),
		"map hit continued through MenuController into the world dispatch layer")
		&& ok;
	const auto mapCandidates = mapMenu->controllerFocusCandidates();
	ok = check(mapMenu->isControllerFocusActive()
			&& mapCandidates.size() == 1
			&& mapMenu->controllerFocusedElement() == mapCandidates.front(),
		"map hit did not retain its exact logical focus target") && ok;

	auto modalDialog = std::make_shared<Dialog>();
	modalDialog->visible = true;
	gameManager.menu->dialog = modalDialog;
	gameManager.menu->addChild(modalDialog);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	const int pointerDownsBeforeModal = worldProbe->pointerDownCount;
	dispatchPointerTapThroughElementTree(gameManager, 70, 70);
	ok = check(gameManager.menu->blocksWorldPointerInput()
			&& worldProbe->pointerDownCount == pointerDownsBeforeModal
			&& player.nextAction == nullptr,
		"explicit modal dialog did not stop an outside click before the world"
		" dispatch probe") && ok;
	gameManager.menu->removeChild(modalDialog);
	gameManager.menu->dialog.reset();
	return ok;
}

bool runPointerTransactionDragAndHideTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	auto mapMenu = std::make_shared<MapThumbnailMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
		*mapMenu, { 240, 120, 200, 160 });
	gameManager.menu->mapThumbnailMenu = mapMenu;
	gameManager.menu->addChild(mapMenu);
	mapMenu->setControllerVisible(true);

	auto pointerNPC = fixture.addHeadlessPointerNPC(
		{ 21, 20 }, "transaction drag NPC");
	auto pointerObject = fixture.addHeadlessPointerObject(
		{ 22, 20 }, "transaction drag Object");
	attachHeadlessWorldPointerTarget(
		gameManager.npcManager, pointerNPC, { 45, 45, 10, 10 });
	attachHeadlessWorldPointerTarget(
		gameManager.objectManager, pointerObject, { 58, 58, 10, 10 });
	auto worldProbe = std::make_shared<WorldPointerDispatchProbe>();
	gameManager.addChild(worldProbe);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	synchronizePointerTestLifecycle(gameManager);

	auto& player = *gameManager.player;
	bool ok = true;
	dispatchPointerEventsThroughElementTree(gameManager,
		{
			AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 300, 180, false),
			AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 300, 180, false)
		});
	ok = check(gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& mapMenu->hasPointerDownInTree(TOUCH_MOUSEID),
		"map mouse-down did not acquire one UI pointer transaction") && ok;

	// The map is allowed to queue its own movement on the original down. Clear
	// that expected action so any later NPC/world action is observable.
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = -1;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 50, 50, false));
	ok = check(!mapMenu->hasPointerDownInTree(TOUCH_MOUSEID)
			&& gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& player.nextAction == nullptr,
		"dragging a held map mouse transaction onto an NPC lost ownership"
		" or produced a second world action") && ok;

	gameManager.menu->setMapThumbnailVisible(false);
	ok = check(gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& player.nextAction == nullptr,
		"hiding a nonmodal map released its held mouse transaction early")
		&& ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, 50, 50, false));
	ok = check(!gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& player.nextAction == nullptr,
		"map-origin mouse release over an NPC committed a second world action"
		" or retained pointer ownership") && ok;

	const int pointerDownsBeforeFreshMouse = worldProbe->pointerDownCount;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 50, 50, false));
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 50, 50, false));
	ok = check(worldProbe->pointerDownCount
				== pointerDownsBeforeFreshMouse + 1
			&& !gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == pointerNPC,
		"a fresh mouse down after the map-origin release did not restore"
		" NPC world interaction") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, 50, 50, false));

	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.menu->setMapThumbnailVisible(true);
	const EventTouchID objectPointerID = 7101;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERDOWN, objectPointerID, 300, 180, false));
	ok = check(gameManager.menu->ownsPointerTransaction(objectPointerID)
			&& mapMenu->hasPointerDownInTree(objectPointerID),
		"map touch-down did not acquire one UI pointer transaction") && ok;
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = 0;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERMOTION, objectPointerID, 60, 60, false));
	ok = check(!mapMenu->hasPointerDownInTree(objectPointerID)
			&& gameManager.menu->ownsPointerTransaction(objectPointerID)
			&& player.nextAction == nullptr,
		"dragging a held map touch transaction onto an Object lost ownership"
		" or produced a second world action") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERUP, objectPointerID, 60, 60, false));
	ok = check(!gameManager.menu->ownsPointerTransaction(objectPointerID)
			&& player.nextAction == nullptr,
		"map-origin touch release over an Object committed a second world"
		" action or retained pointer ownership") && ok;
	const int pointerDownsBeforeFreshTouch = worldProbe->pointerDownCount;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERDOWN, objectPointerID, 60, 60, false));
	bool freshObjectTouchReachedWorld = worldProbe->pointerDownCount
			== pointerDownsBeforeFreshTouch + 1
		&& !gameManager.menu->ownsPointerTransaction(objectPointerID);
	freshObjectTouchReachedWorld = freshObjectTouchReachedWorld
		&& player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerObject;
	ok = check(freshObjectTouchReachedWorld,
		"a fresh touch down after the map-origin release did not restore"
		" Object world interaction") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERUP, objectPointerID, 60, 60, false));
	return ok;
}

bool runPointerTransactionFingerCancelTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	auto mapMenu = std::make_shared<MapThumbnailMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
		*mapMenu, { 240, 120, 200, 160 });
	gameManager.menu->mapThumbnailMenu = mapMenu;
	gameManager.menu->addChild(mapMenu);
	mapMenu->setControllerVisible(true);
	auto pointerObject = fixture.addHeadlessPointerObject(
		{ 22, 20 }, "finger cancel Object");
	attachHeadlessWorldPointerTarget(
		gameManager.objectManager, pointerObject, { 58, 58, 10, 10 });
	auto worldProbe = std::make_shared<WorldPointerDispatchProbe>();
	gameManager.addChild(worldProbe);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	synchronizePointerTestLifecycle(gameManager);

	const EventTouchID pointerID = 7201;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERDOWN, pointerID, 300, 180, false));
	bool ok = check(gameManager.menu->ownsPointerTransaction(pointerID)
			&& mapMenu->hasPointerDownInTree(pointerID),
		"cancel fixture did not acquire the map touch transaction");
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERCANCEL, pointerID, 300, 180, false));
	ok = check(!gameManager.menu->ownsPointerTransaction(pointerID)
			&& !mapMenu->hasPointerDownInTree(pointerID)
			&& gameManager.player->nextAction == nullptr,
		"ET_FINGERCANCEL retained UI ownership, touch state, or committed"
		" a world action") && ok;

	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = 0;
	const int pointerDownsBeforeFreshTouch = worldProbe->pointerDownCount;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERDOWN, pointerID, 60, 60, false));
	bool freshObjectTouchReachedWorld = worldProbe->pointerDownCount
			== pointerDownsBeforeFreshTouch + 1
		&& !gameManager.menu->ownsPointerTransaction(pointerID);
	freshObjectTouchReachedWorld = freshObjectTouchReachedWorld
		&& gameManager.player->nextAction != nullptr
		&& gameManager.player->nextAction->destGE.lock() == pointerObject;
	ok = check(freshObjectTouchReachedWorld,
		"the same finger ID could not start a fresh Object transaction after"
		" ET_FINGERCANCEL") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_FINGERUP, pointerID, 60, 60, false));
	return ok;
}

bool runCrossPlatformTouchWorldInteractionTests()
{
	const auto previousMode = Config::touchMoveMode;
	bool allPassed = true;
	for (const auto mode : {Config::TouchMoveMode::Walk, Config::TouchMoveMode::Run, Config::TouchMoveMode::Automatic})
	{
		Config::touchMoveMode = mode;
		GamepadWorldFixture fixture;
		GameManager& gameManager = fixture.gameManager;
		Player& player = *gameManager.player;
		const auto correctMovement = [&]()
		{
			return player.nextAction
				&& player.nextAction->action == (mode == Config::TouchMoveMode::Walk ? acWalk : acRun)
				&& player.nextAction->evaluateRunThewForPath == (mode == Config::TouchMoveMode::Automatic);
		};
		auto pointerObject = fixture.addHeadlessPointerObject(
			{ 22, 20 }, "cross-platform touch Object");
		auto pointerNPC = fixture.addHeadlessPointerNPC(
			{ 21, 20 }, "cross-platform touch NPC");
		attachHeadlessWorldPointerTarget(
			gameManager.objectManager, pointerObject, { 58, 58, 10, 10 });
		attachHeadlessWorldPointerTarget(
			gameManager.npcManager, pointerNPC, { 45, 45, 10, 10 });
		GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
		synchronizePointerTestLifecycle(gameManager);

		const EventTouchID objectPointerID = 7301;
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERDOWN, objectPointerID, 60, 60, false));
		bool ok = check(correctMovement()
				&& player.nextAction->destGE.lock() == pointerObject
				&& player.nextAction->destKind == ndObj,
			"cross-platform Object finger hit did not submit its child-owned action");
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERUP, objectPointerID, 60, 60, false));
		player.cancelQueuedInteraction(false);
		player.nextAction = nullptr;
		pointerObject->scriptFileRight = "cross_platform_object_right.lua";
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERDOWN, objectPointerID, 60, 60, false));
		ok = check(player.nextAction == nullptr,
			"cross-platform Object with two scripts did not defer until release")
			&& ok;
		GamepadWorldRuntimeTestAccess::prepareLongPressRelease(
			*pointerObject, 60, 60);
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERUP, objectPointerID, 60, 60, false));
		ok = check(correctMovement()
				&& player.nextAction->destGE.lock() == pointerObject
				&& player.nextAction->useRightScript,
			"cross-platform Object long press did not select the alternate script")
			&& ok;

		player.cancelQueuedInteraction(false);
		player.nextAction = nullptr;
		const EventTouchID npcPointerID = 7302;
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERDOWN, npcPointerID, 50, 50, false));
		ok = check(correctMovement()
				&& player.nextAction->destGE.lock() == pointerNPC
				&& player.nextAction->destKind == ndTalk,
			"cross-platform NPC finger hit did not submit its child-owned action")
			&& ok;
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERUP, npcPointerID, 50, 50, false));
		player.cancelQueuedInteraction(false);
		player.nextAction = nullptr;
		pointerNPC->scriptFileRight = "cross_platform_npc_right.lua";
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERDOWN, npcPointerID, 50, 50, false));
		ok = check(player.nextAction == nullptr,
			"cross-platform NPC with two scripts did not defer until release")
			&& ok;
		GamepadWorldRuntimeTestAccess::prepareLongPressRelease(
			*pointerNPC, 50, 50);
		dispatchPointerEventThroughElementTree(gameManager,
			AEvent(ET_FINGERUP, npcPointerID, 50, 50, false));
		ok = check(correctMovement()
				&& player.nextAction->destGE.lock() == pointerNPC
				&& player.nextAction->useRightScript,
			"cross-platform NPC long press did not select the alternate script")
			&& ok;
		allPassed = ok && allPassed;
	}
	Config::touchMoveMode = previousMode;
	return allPassed;
}

bool runHeldMouseLifecycleTransactionTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	GameController& controller = *gameManager.controller;
	auto mapMenu = std::make_shared<MapThumbnailMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
		*mapMenu, { 240, 120, 200, 160 });
	gameManager.menu->mapThumbnailMenu = mapMenu;
	gameManager.menu->addChild(mapMenu);
	mapMenu->setControllerVisible(true);
	auto pointerNPC = fixture.addHeadlessPointerNPC(
		{ 21, 20 }, "lifecycle pointer NPC");
	attachHeadlessWorldPointerTarget(
		gameManager.npcManager, pointerNPC, { 45, 45, 10, 10 });
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);

	auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
	inputManager.setWindowFocused(true);
	controller.synchronizeInputLifecycle();
	GamepadWorldRuntimeTestAccess::synchronizeMenuInputLifecycle(
		*gameManager.menu);
	dispatchPointerEventsThroughElementTree(gameManager,
		{
			AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 300, 180, false),
			AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 300, 180, false)
		});
	bool ok = check(gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID),
		"lifecycle fixture did not acquire a map mouse transaction");
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;

	const std::uint64_t revisionBeforeLoss =
		inputManager.inputLifecycleRevision();
	inputManager.setWindowFocused(false);
	ok = check(inputManager.inputLifecycleRevision() > revisionBeforeLoss,
		"window-focus loss did not advance the input lifecycle revision") && ok;
	controller.synchronizeInputLifecycle();
	GamepadWorldRuntimeTestAccess::synchronizeMenuInputLifecycle(
		*gameManager.menu);
	GamepadWorldRuntimeTestAccess::seedHeadlessHeldMouseSuppression(controller);
	ok = check(!gameManager.menu->ownsPointerTransaction(TOUCH_MOUSEID)
			&& !mapMenu->hasPointerDownInTree(TOUCH_MOUSEID)
			&& GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller),
		"lifecycle reset did not hand a physically held UI mouse transaction"
		" to the release gate") && ok;

	AEvent heldMotion(
		ET_MOUSEMOTION, TOUCH_MOUSEID, 50, 50, false);
	GamepadWorldRuntimeTestAccess::previewControllerPointerEvent(
		controller, heldMotion);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, heldMotion);
	ok = check(GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller)
			&& gameManager.player->nextAction == nullptr,
		"a lifecycle revision replayed the held UI mouse transaction into"
		" the world before release") && ok;

	AEvent release(
		ET_MOUSEUP, MBC_MOUSE_LEFT, 50, 50, false);
	GamepadWorldRuntimeTestAccess::previewControllerPointerEvent(
		controller, release);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, release);
	ok = check(!GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller)
			&& gameManager.player->nextAction == nullptr,
		"mouse release did not clear the lifecycle-held world suppression")
		&& ok;

	gameManager.menu->setMapThumbnailVisible(false);
	inputManager.setWindowFocused(true);
	controller.synchronizeInputLifecycle();
	GamepadWorldRuntimeTestAccess::synchronizeMenuInputLifecycle(
		*gameManager.menu);
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = -1;
	dispatchPointerEventsThroughElementTree(gameManager,
		{
			AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 50, 50, false),
			AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 50, 50, false)
		});
	ok = check(gameManager.player->nextAction != nullptr
			&& gameManager.player->nextAction->destGE.lock() == pointerNPC,
		"a fresh mouse down did not restore NPC interaction after lifecycle"
		" release recovery") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, 50, 50, false));
	return ok;
}

bool runHeldWorldMouseAcrossMenuTransitionTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	GameController& controller = *gameManager.controller;
	auto mapMenu = std::make_shared<MapThumbnailMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
		*mapMenu, { 240, 120, 200, 160 });
	gameManager.menu->mapThumbnailMenu = mapMenu;
	gameManager.menu->addChild(mapMenu);
	auto pointerObject = fixture.addHeadlessPointerObject(
		{ 22, 20 }, "world-held transition Object");
	attachHeadlessWorldPointerTarget(
		gameManager.objectManager, pointerObject, { 58, 58, 10, 10 });
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	synchronizePointerTestLifecycle(gameManager);

	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = 0;
	dispatchPointerEventsThroughElementTree(gameManager,
		{
			AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 60, 60, false),
			AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 60, 60, false)
		});
	bool ok = check(gameManager.player->nextAction != nullptr
			&& gameManager.player->nextAction->destGE.lock() == pointerObject,
		"world-held transition fixture could not start its Object transaction"
		" (object-hit="
			+ std::to_string(pointerObject->mouseInRect(60, 60))
			+ ", object-down="
			+ std::to_string(pointerObject->touchingDownID == TOUCH_MOUSEID)
			+ ", controller-down="
			+ std::to_string(controller.touchingDownID == TOUCH_MOUSEID)
			+ ", click-index="
			+ std::to_string(gameManager.objectManager->clickIndex)
			+ ", queued="
			+ std::to_string(gameManager.player->nextAction != nullptr)
			+ ", target="
			+ std::to_string(gameManager.player->nextAction != nullptr
				&& gameManager.player->nextAction->destGE.lock()
					== pointerObject)
			+ ")");

	gameManager.menu->setMapThumbnailVisible(true);
	GamepadWorldRuntimeTestAccess::seedHeadlessHeldMouseSuppression(controller);
	ok = check(mapMenu->visible
			&& gameManager.player->nextAction == nullptr
			&& GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller),
		"opening the map did not cancel and gate the held world mouse"
		" transaction") && ok;
	gameManager.menu->setMapThumbnailVisible(false);
	AEvent heldMotion(
		ET_MOUSEMOTION, TOUCH_MOUSEID, 60, 60, false);
	GamepadWorldRuntimeTestAccess::previewControllerPointerEvent(
		controller, heldMotion);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, heldMotion);
	ok = check(!mapMenu->visible
			&& GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller)
			&& gameManager.player->nextAction == nullptr,
		"closing the map replayed the pre-menu held mouse transaction")
		&& ok;

	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, 60, 60, false));
	ok = check(!GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller)
			&& gameManager.player->nextAction == nullptr,
		"releasing the pre-menu world transaction committed again or left"
		" the release gate active") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, 60, 60, false));
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 60, 60, false));
	ok = check(gameManager.player->nextAction != nullptr
			&& gameManager.player->nextAction->destGE.lock() == pointerObject,
		"a fresh mouse down after the menu transition did not restore"
		" Object interaction") && ok;
	dispatchPointerEventThroughElementTree(gameManager,
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, 60, 60, false));
	return ok;
}

bool runTouchControlsVisibilityHeldMouseTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	GameController& controller = *gameManager.controller;
	GamepadWorldRuntimeTestAccess::seedHeadlessHeldWorldMouse(controller);
	GamepadWorldRuntimeTestAccess::isolateHeldMouseForTouchControlsVisibilityChange(
		controller, true);

	bool ok = check(
		!GamepadWorldRuntimeTestAccess::heldWorldMouseActive(controller)
			&& GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller),
		"touch-controls visibility change did not isolate the held world mouse");
	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, true, false);
	ok = check(gameManager.player->nextAction == nullptr
			&& GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
				controller),
		"held mouse resumed world movement after the visibility gate drained")
		&& ok;

	AEvent release(ET_MOUSEUP, MBC_MOUSE_LEFT, 60, 60, false);
	GamepadWorldRuntimeTestAccess::previewControllerPointerEvent(
		controller, release);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, release);
	ok = check(!GamepadWorldRuntimeTestAccess::suppressesHeldMouseWorldInput(
			controller),
		"held-mouse visibility isolation survived the physical release") && ok;
	return ok;
}

bool runHeldWorldMouseBehindOrdinaryMenuTests()
{
	GamepadWorldFixture fixture;
	GameManager& gameManager = fixture.gameManager;
	GameController& controller = *gameManager.controller;
	Player& player = *gameManager.player;
	auto memoMenu = std::make_shared<MemoMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMemoFocus(*memoMenu);
	gameManager.menu->memoMenu = memoMenu;
	gameManager.menu->addChild(memoMenu);
	memoMenu->visible = true;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;
	GamepadWorldRuntimeTestAccess::seedHeadlessHeldWorldMouse(controller);

	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, true, false);
	bool ok = check(gameManager.menu->blocksWorldInput()
			&& !gameManager.menu->blocksWorldPointerInput()
			&& player.nextAction != nullptr
			&& player.nextAction->action == acWalk,
		"an ordinary menu blocked the first held-mouse world movement frame");
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, true, false);
	ok = check(player.nextAction != nullptr
			&& player.nextAction->action == acWalk
			&& GamepadWorldRuntimeTestAccess::heldWorldMouseActive(controller),
		"an ordinary menu stopped held-mouse movement before release") && ok;

	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, true, true);
	ok = check(player.nextAction == nullptr,
		"a UI-owned mouse transaction leaked continuous movement into the world")
		&& ok;

	auto dialog = std::make_shared<Dialog>();
	dialog->visible = true;
	gameManager.menu->dialog = dialog;
	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, true, false);
	ok = check(gameManager.menu->blocksWorldPointerInput()
			&& player.nextAction == nullptr,
		"a modal pointer barrier leaked held-mouse movement into the world")
		&& ok;
	GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(
		controller, false, false);
	ok = check(!GamepadWorldRuntimeTestAccess::heldWorldMouseActive(controller),
		"mouse release did not end the held-world movement transaction") && ok;
	return ok;
}

bool runProductionSemanticAndGameplayFrame(
	HeadlessPhysicalInputTest::FrameDriver& frameDriver,
	std::uint64_t elapsedMilliseconds = 10)
{
	return frameDriver.runFrame(elapsedMilliseconds);
}

bool setButtonAndRunProductionFrame(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	bool down,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver,
	const HeadlessPhysicalInputTest::FrameCallbacks& callbacks = {})
{
	return frameDriver.runButtonFrame(gamepad, button, down, callbacks);
}

bool tapButtonThroughProductionFrame(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver)
{
	return frameDriver.tapButton(gamepad, button);
}

bool runProductionInputDispatchTests()
{
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad primaryGamepad(
		"JXQY World Primary Pad");
	VirtualGamepadTest::VirtualGamepad standbyGamepad(
		"JXQY World Standby Pad");
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	auto& player = *gameManager.player;
	auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	bool ok = check(inputScope.isInitialized(),
		"production physical input manager did not initialize");
	if (!inputScope.isInitialized())
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
		controller, inputManager, nowMilliseconds);
	ok = check(inputManager.activeGamepadID() == primaryGamepad.id(),
		"fresh virtual input did not claim the production input channel") && ok;
	auto memoMenu = std::make_shared<MemoMenu>();
	memoMenu->memoText = nullptr;
	memoMenu->scrollbar = std::make_shared<Scrollbar>();
	memoMenu->scrollbar->min = 0;
	memoMenu->scrollbar->max = 4;
	memoMenu->scrollbar->position = 0;
	GamepadWorldRuntimeTestAccess::setRunningOwner(memoMenu);
	primaryGamepad.setAxis(
		SDL_GAMEPAD_AXIS_RIGHTY, SDL_JOYSTICK_AXIS_MAX);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	const bool scrollPressedBeforeDispatch =
		inputManager.wasActionPressed(GameInput::InputAction::ScrollDown);
	const bool scrollDispatched = dispatchPhysicalUIActions(
		Engine::getInstance());
	ok = check(scrollPressedBeforeDispatch
		&& scrollDispatched
		&& memoMenu->scrollbar->position == 1
		&& !inputManager.wasActionPressed(GameInput::InputAction::ScrollDown),
		"virtual right stick did not dispatch and consume scrolling through the running menu") && ok;
	GamepadWorldRuntimeTestAccess::clearRunningOwner();
	primaryGamepad.setAxis(SDL_GAMEPAD_AXIS_RIGHTY, 0);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);

	auto executionReadyAttackTarget = fixture.addNPC(
		{ 21, 20 }, "controller attack-radius target");
	executionReadyAttackTarget->kind = nkBattle;
	executionReadyAttackTarget->relation = nrHostile;
	auto focusedAttackTarget = fixture.addNPC(
		{ 28, 20 }, "controller focused attack target");
	focusedAttackTarget->kind = nkBattle;
	focusedAttackTarget->relation = nrHostile;
	fixture.addObject({ 22, 22 }, "mouse residue object");
	player.attackRadius = 3;
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = 0;
	GamepadWorldRuntimeTestAccess::setFocusedTarget(
		controller, focusedAttackTarget);
	player.cancelQueuedInteraction(false);
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destKind == ndAttack
		&& player.nextAction->destGE.lock() == focusedAttackTarget
		&& player.nextAction->strictWorldInteraction
		&& gameManager.npcManager->clickIndex == 0
		&& gameManager.objectManager->clickIndex == 0,
		"physical X did not prefer controller focus independently of mouse residue") && ok;

	player.cancelQueuedInteraction(false);
	GamepadWorldRuntimeTestAccess::setFocusedTarget(controller, nullptr);
	gameManager.npcManager->clickIndex = 1;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destKind == ndAttack
		&& player.nextAction->destGE.lock() == executionReadyAttackTarget
		&& player.nextAction->strictWorldInteraction
		&& gameManager.npcManager->clickIndex == 1,
		"physical X followed stale mouse clickIndex instead of Attack sorting") && ok;

	player.cancelQueuedInteraction(false);
	SceneFixtureMembers::replace(*gameManager.npcManager, {});
	gameManager.objectManager->objectList.clear();
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_SOUTH,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction == nullptr,
		"physical A without an interaction target leaked a facing attack") && ok;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acAttack
		&& player.nextAction->destKind == ndNone
		&& player.nextAction->destGE.expired(),
		"physical X without a hostile target did not preserve its facing fallback") && ok;
	player.nextAction = nullptr;

	gameManager.global.data.canInput = false;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction == nullptr,
		"canInput=false leaked a production gamepad world action") && ok;
	gameManager.global.data.canInput = true;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	// Returning to the world releases once at the controller boundary. A second
	// neutral frame clears AwaitNeutral before this fixture starts a new input.
	runControllerInputFrame(controller, inputManager, nowMilliseconds);

	gameManager.inEvent = true;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction == nullptr,
		"inEvent=true leaked a production gamepad world action") && ok;
	gameManager.inEvent = false;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);

	gameManager.setGameplayPaused(true);
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction == nullptr,
		"gameplay pause leaked a production gamepad world action") && ok;
	gameManager.setGameplayPaused(false);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);

	gameManager.menu->mapThumbnailMenu = std::make_shared<MapThumbnailMenu>();
	gameManager.menu->mapThumbnailMenu->visible = true;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_WEST,
		controller, inputManager, nowMilliseconds);
	ok = check(gameManager.menu->blocksWorldInput()
		&& player.nextAction == nullptr,
		"visible menu leaked a production gamepad world action") && ok;
	gameManager.menu->mapThumbnailMenu->visible = false;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	auto firstTarget = fixture.addObject({ 21, 20 }, "first target");
	auto secondTarget = fixture.addObject({ 22, 20 }, "second target");
	firstTarget->scriptFileRight = "controller_alternate.lua";
	const auto candidates = gameManager.findWorldInteractionCandidates(
		WorldInteractionIntent::Primary,
		GameController::KeyboardAutoInteractionTileDistance, 2);
	ok = check(candidates.size() == 2
		&& candidates[0].getTarget() == firstTarget
		&& candidates[1].getTarget() == secondTarget,
		"target-cycle fixture did not expose two ordered production candidates") && ok;
	const TriggerPulseObservation firstCyclePulse = pulseTriggerThroughController(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(firstCyclePulse.pressedBeforeControllerDispatch,
		"first LT pulse did not produce a production press edge") && ok;
	ok = check(firstCyclePulse.releasedAfterControllerDispatch,
		"first LT pulse remained logically held after virtual-axis release") && ok;
	ok = check(firstCyclePulse.neutralAxisValue
		<= GameInput::PhysicalInputManager::TriggerReleaseThreshold,
		"virtual LT release did not return the production axis below threshold") && ok;
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller)
		== firstTarget,
		"first LT trigger did not focus the first production candidate") && ok;
	const TriggerPulseObservation secondCyclePulse = pulseTriggerThroughController(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(secondCyclePulse.pressedBeforeControllerDispatch,
		"second LT pulse was not a new production input edge after release") && ok;
	ok = check(secondCyclePulse.releasedAfterControllerDispatch,
		"second LT pulse remained logically held after virtual-axis release") && ok;
	ok = check(secondCyclePulse.neutralAxisValue
		<= GameInput::PhysicalInputManager::TriggerReleaseThreshold,
		"second virtual LT release remained above production threshold") && ok;
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller)
		== secondTarget,
		"second LT trigger did not cycle to the next production candidate") && ok;
	const TriggerPulseObservation wrapCyclePulse = pulseTriggerThroughController(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(wrapCyclePulse.pressedBeforeControllerDispatch,
		"wrap LT pulse did not produce a fresh press edge") && ok;
	ok = check(wrapCyclePulse.releasedAfterControllerDispatch,
		"wrap LT pulse remained logically held after release") && ok;
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller)
		== firstTarget,
		"target cycling did not wrap to the first candidate") && ok;

	player.nextAction = nullptr;
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_SOUTH,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == firstTarget
		&& player.nextAction->strictWorldInteraction,
		"A did not queue the focused target through the production action path") && ok;
	player.cancelQueuedInteraction(false);
	tapButtonThroughController(primaryGamepad,
		SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == firstTarget
		&& player.nextAction->useRightScript
		&& player.nextAction->strictWorldInteraction,
		"RB did not queue the focused alternate interaction through production input") && ok;
	player.cancelQueuedInteraction(false);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller)
		== firstTarget,
		"directional-skill focus-clear precondition lost the LT target") && ok;

	setAxisAndRunControllerFrame(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_RIGHTX,
		SDL_JOYSTICK_AXIS_MAX,
		controller,
		inputManager,
		nowMilliseconds);
	player.nextAction = nullptr;
	const TriggerPulseObservation positiveSkillPulse =
		pulseTriggerThroughController(
			primaryGamepad,
			SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
			controller, inputManager, nowMilliseconds);
	const Point positiveAimDestination = player.nextAction == nullptr
		? Point{ 0, 0 } : player.nextAction->dest;
	ok = check(positiveSkillPulse.pressedBeforeControllerDispatch
		&& positiveSkillPulse.releasedAfterControllerDispatch
		&& player.nextAction != nullptr
		&& player.nextAction->action == acMagic
		&& player.nextAction->destGE.expired()
		&& GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"virtual right stick and RT did not dispatch directional skill through the production path"
			" or retained the previous entity focus"
			" (skill slots="
			+ std::to_string(gameManager.magicManager.bottomCount())
			+ ", next action="
			+ std::to_string(player.nextAction == nullptr
				? -1 : static_cast<int>(player.nextAction->action))
			+ ")") && ok;

	setAxisAndRunControllerFrame(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_RIGHTX,
		SDL_JOYSTICK_AXIS_MIN,
		controller,
		inputManager,
		nowMilliseconds);
	player.nextAction = nullptr;
	pulseTriggerThroughController(primaryGamepad,
		SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acMagic
		&& !samePoint(positiveAimDestination, player.nextAction->dest),
		"opposite virtual right-stick directions did not preserve action-frame aiming") && ok;
	setAxisAndRunControllerFrame(
		primaryGamepad,
		SDL_GAMEPAD_AXIS_RIGHTX,
		0,
		controller,
		inputManager,
		nowMilliseconds);
	pulseTriggerThroughController(primaryGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) != nullptr,
		"movement-clear precondition could not restore a controller target") && ok;

	setAxisAndRunControllerFrame(primaryGamepad, SDL_GAMEPAD_AXIS_LEFTX, 32767,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"manual stick movement did not clear the controller target") && ok;
	setAxisAndRunControllerFrame(primaryGamepad, SDL_GAMEPAD_AXIS_LEFTX, 0,
		controller, inputManager, nowMilliseconds);
	player.nextAction = nullptr;

	pulseTriggerThroughController(primaryGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	tapButtonThroughController(primaryGamepad, SDL_GAMEPAD_BUTTON_SOUTH,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) != nullptr
		&& player.nextAction != nullptr,
		"disconnect precondition did not create focused queued interaction") && ok;
	primaryGamepad.detach();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(!inputManager.hasActiveGamepad()
		&& GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr
		&& player.nextAction == nullptr,
		"active device removal did not clear target and queued interaction") && ok;

	tapButtonThroughController(standbyGamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
		controller, inputManager, nowMilliseconds);
	ok = check(inputManager.activeGamepadID() == standbyGamepad.id(),
		"standby gamepad could not claim after active device removal") && ok;
	pulseTriggerThroughController(standbyGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) != nullptr,
		"lifecycle test could not establish a focused target") && ok;
	standbyGamepad.setAxis(
		SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	ok = check(inputManager.isActionDown(GameInput::InputAction::Move),
		"lifecycle test could not hold a continuous move action") && ok;
	player.nextAction = nullptr;
	inputManager.suspendInput();
	controller.processPhysicalInputFrame();
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr
		&& !inputManager.isActionDown(GameInput::InputAction::Move)
		&& player.nextAction == nullptr,
		"input suspension replayed released movement or retained the controller target") && ok;
	standbyGamepad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, 0);
	inputManager.resumeInput();
	controller.processPhysicalInputFrame();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);

	tapButtonThroughController(standbyGamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
		controller, inputManager, nowMilliseconds);
	pulseTriggerThroughController(standbyGamepad,
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) != nullptr,
		"focus-loss test could not re-establish a controller target") && ok;
	inputManager.setWindowFocused(false);
	controller.processPhysicalInputFrame();
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"window focus lifecycle did not clear the controller target") && ok;
	inputManager.setWindowFocused(true);
	controller.processPhysicalInputFrame();
	return ok;
}

bool runProductionTargetPromptAndInvalidationTests()
{
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"target prompt test started with SDL video initialized");
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad(
		"JXQY World Target Prompt Pad");
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	auto& player = *gameManager.player;
	auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
	auto messageBox = std::make_shared<MsgBox>();
	gameManager.menu->messageBox = messageBox;
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	ok = check(inputScope.isInitialized(),
		"target prompt input manager did not initialize") && ok;
	if (!inputScope.isInitialized())
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	tapButtonThroughController(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
		controller, inputManager, nowMilliseconds);
	ok = check(inputManager.activeGamepadID() == gamepad.id(),
		"target prompt gamepad did not claim the production input channel") && ok;

	auto object = fixture.addObject(
		{ 21, 20 }, "机关木箱", "object_primary.lua");
	auto npc = fixture.addNPC(
		{ 22, 20 }, "守门弟子", "npc_primary.lua");
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == object
		&& messageBox->currentMessage == object->objName,
		"first LT did not show the exact Object name") && ok;
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc
		&& messageBox->currentMessage == npc->npcName,
		"second LT did not show the exact NPC name") && ok;

	gameManager.objectManager->objectList.clear();
	SceneFixtureMembers::replace(*gameManager.npcManager, {});
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr
		&& messageBox->currentMessage == "附近没有可交互目标",
		"LT without candidates did not clear focus and show its exact notice") && ok;

	gameManager.objectManager->objectList.push_back(object);
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == object,
		"RB no-candidate fixture could not focus its primary-only Object") && ok;
	player.nextAction = nullptr;
	tapButtonThroughController(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
		controller, inputManager, nowMilliseconds);
	ok = check(player.nextAction == nullptr
		&& GamepadWorldRuntimeTestAccess::focusedTarget(controller) == object
		&& messageBox->currentMessage == "附近没有可用的右侧交互目标",
		"RB without Alternate candidates queued Primary or lost its exact notice") && ok;

	gameManager.objectManager->objectList.clear();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained a removed Object target") && ok;

	SceneFixtureMembers::add(*gameManager.npcManager, npc);
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"hidden-NPC fixture could not focus its visible target") && ok;
	npc->isVisibleByVariable = false;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained a hidden NPC target") && ok;

	npc->isVisibleByVariable = true;
	npc->scriptFile = "npc_primary.lua";
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"script-invalidation fixture could not refocus its NPC") && ok;
	npc->scriptFile.clear();
	npc->scriptFileRight.clear();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained an NPC without interaction scripts") && ok;

	npc->scriptFile = "npc_primary.lua";
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"death-invalidation fixture could not refocus its NPC") && ok;
	npc->nowAction = acDeath;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained a dying NPC target") && ok;

	npc->nowAction = acStand;
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"hide-invalidation fixture could not refocus its NPC") && ok;
	npc->nowAction = acHide;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained an action-hidden NPC target") && ok;

	npc->nowAction = acStand;
	npc->setPosition({ 22, 20 });
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"range-invalidation fixture could not refocus its nearby NPC") && ok;
	npc->setPosition({ 40, 20 });
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"neutral production frame retained an NPC beyond the search radius") && ok;

	npc->setPosition({ 22, 20 });
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
		controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"line-of-sight fixture could not refocus its visible NPC") && ok;
	gameManager.map->data->tile[20][21].obstacle = toObstacle;
	ok = check(!gameManager.map->canSee(PlayerPosition, npc->getPosition()),
		"line-of-sight fixture did not block the focused NPC") && ok;
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	ok = check(GamepadWorldRuntimeTestAccess::focusedTarget(controller) == npc,
		"neutral production frame preserves an in-range talk target behind an obstacle") && ok;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"target prompt test initialized SDL video") && ok;
	return ok;
}

bool runWorldInputContextTransitionTests()
{
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"world-input context-transition test started with SDL video initialized");
	{
		VirtualGamepadTest::SDLSession sdlSession;
		VirtualGamepadTest::VirtualGamepad gamepad(
			"JXQY World Context Transition Pad");
		GamepadWorldFixture fixture;
		auto& gameManager = fixture.gameManager;
		auto& controller = *gameManager.controller;
		auto& player = *gameManager.player;
		auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
			inputManager);
		ok = check(inputScope.isInitialized(),
			"world-input context-transition input manager did not initialize") && ok;
		if (inputScope.isInitialized())
		{
			std::uint64_t nowMilliseconds = SDL_GetTicks();
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			tapButtonThroughController(
				gamepad,
				SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
				controller,
				inputManager,
				nowMilliseconds);
			ok = check(inputManager.activeGamepadID() == gamepad.id(),
				"virtual gamepad did not claim the world context-transition channel")
				&& ok;

			player.nextAction = nullptr;
			gameManager.inEvent = true;
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			// The entry transition releases the device into AwaitNeutral. One idle
			// production frame makes a subsequent input genuinely originate inside
			// the blocked story context.
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			gamepad.setAxis(
				SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			ok = check(inputManager.isActionDown(GameInput::InputAction::Move)
				&& player.nextAction == nullptr,
				"story context did not retain the held physical input solely inside its input manager")
				&& ok;

			gameManager.inEvent = false;
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			ok = check(!inputManager.isActionDown(GameInput::InputAction::Move)
				&& player.nextAction == nullptr,
				"leaving a blocked story context replayed its held movement into the world")
				&& ok;
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			ok = check(!inputManager.isActionDown(GameInput::InputAction::Move)
				&& player.nextAction == nullptr,
				"held movement bypassed the return-to-world neutral gate") && ok;

			gamepad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, 0);
			runControllerInputFrame(controller, inputManager, nowMilliseconds);
			player.nextAction = nullptr;
			setAxisAndRunControllerFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_LEFTX,
				SDL_JOYSTICK_AXIS_MAX,
				controller,
				inputManager,
				nowMilliseconds);
			ok = check(player.nextAction != nullptr
				&& player.nextAction->action == acARun,
				"fresh movement did not resume after return-to-world neutral recovery")
				&& ok;
			gamepad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, 0);
			runControllerInputFrame(controller, inputManager, nowMilliseconds);

			auto uiRoot = std::make_shared<HeadlessGamepadUIRoot>(gameManager);
			HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(uiRoot);
			HeadlessPhysicalInputTest::FrameDriver frameDriver(
				inputManager,
				nowMilliseconds,
				[]()
				{
					return dispatchPhysicalUIActions(Engine::getInstance());
				},
				[&controller]()
				{
					controller.processPhysicalInputFrame();
				});

			player.nextAction = nullptr;
			gameManager.inEvent = true;
			// Enter the story barrier first, then clear its AwaitNeutral gate so
			// West genuinely becomes held inside an already-stable blocked context.
			runProductionSemanticAndGameplayFrame(frameDriver);
			runProductionSemanticAndGameplayFrame(frameDriver);
			bool attackPressedInsideEvent = false;
			HeadlessPhysicalInputTest::FrameCallbacks eventAttackCallbacks;
			eventAttackCallbacks.afterInputUpdate =
				[&attackPressedInsideEvent](
					const GameInput::PhysicalInputManager& frameInputManager)
			{
				attackPressedInsideEvent =
					frameInputManager.wasActionPressed(
						GameInput::InputAction::AttackPrimary)
					&& frameInputManager.isActionDown(
						GameInput::InputAction::AttackPrimary);
			};
			setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_WEST,
				true,
				frameDriver,
				eventAttackCallbacks);
			ok = check(attackPressedInsideEvent
				&& inputManager.isActionDown(
					GameInput::InputAction::AttackPrimary)
				&& player.nextAction == nullptr,
				"West pressed inside inEvent did not stay isolated from AttackPrimary")
				&& ok;

			gameManager.inEvent = false;
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(!inputManager.isActionDown(
					GameInput::InputAction::AttackPrimary)
				&& player.nextAction == nullptr,
				"leaving inEvent replayed held West as AttackPrimary") && ok;
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(player.nextAction == nullptr,
				"held West bypassed AwaitNeutral after leaving inEvent") && ok;

			setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_WEST,
				false,
				frameDriver);
			runProductionSemanticAndGameplayFrame(frameDriver);
			player.nextAction = nullptr;
			setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_WEST,
				true,
				frameDriver);
			ok = check(player.nextAction != nullptr
				&& player.nextAction->action == acAttack,
				"fresh West did not restore AttackPrimary after inEvent neutral recovery")
				&& ok;
			setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_WEST,
				false,
				frameDriver);

			auto memoMenu = std::make_shared<MemoMenu>();
			memoMenu->memoText = nullptr;
			memoMenu->scrollbar = std::make_shared<Scrollbar>();
			memoMenu->scrollbar->min = 0;
			memoMenu->scrollbar->max = 4;
			memoMenu->scrollbar->position = 0;
			gameManager.menu->memoMenu = memoMenu;
			GamepadWorldRuntimeTestAccess::focusMemoMenu(*gameManager.menu);
			player.nextAction = nullptr;
			// The first frame observes the world-to-menu transition; the second
			// clears AwaitNeutral before the input genuinely begins in the menu.
			runProductionSemanticAndGameplayFrame(frameDriver);
			runProductionSemanticAndGameplayFrame(frameDriver);

			bool skillAliasPressedInsideMenu = false;
			HeadlessPhysicalInputTest::FrameCallbacks menuSkillCallbacks;
			menuSkillCallbacks.afterInputUpdate =
				[&skillAliasPressedInsideMenu](
					const GameInput::PhysicalInputManager& frameInputManager)
			{
				skillAliasPressedInsideMenu =
					frameInputManager.wasActionPressed(
						GameInput::InputAction::NextPage)
					&& frameInputManager.wasActionPressed(
						GameInput::InputAction::CastSkill1);
			};
			const bool menuInputBlocked = frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
				SDL_JOYSTICK_AXIS_MAX,
				menuSkillCallbacks);
			ok = check(skillAliasPressedInsideMenu
				&& menuInputBlocked
				&& inputManager.isActionDown(GameInput::InputAction::CastSkill1)
				&& player.nextAction == nullptr
				&& memoMenu->isControllerFocusActive(),
				"ordinary menu did not consume NextPage"
				" while isolating its RT CastSkill1 alias from the world"
				" (alias=" + std::to_string(skillAliasPressedInsideMenu)
				+ ", blocked=" + std::to_string(menuInputBlocked)
				+ ", held=" + std::to_string(inputManager.isActionDown(
					GameInput::InputAction::CastSkill1))
				+ ", queued=" + std::to_string(player.nextAction != nullptr)
				+ ", focus="
				+ std::to_string(memoMenu->isControllerFocusActive())
				+ ")") && ok;

			gameManager.menu->clearMenu();
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(!inputManager.isActionDown(
					GameInput::InputAction::CastSkill1)
				&& player.nextAction == nullptr,
				"leaving an ordinary menu replayed held RT as CastSkill1") && ok;
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(player.nextAction == nullptr,
				"held RT bypassed AwaitNeutral after leaving an ordinary menu")
				&& ok;

			frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
				SDL_JOYSTICK_AXIS_MIN);
			runProductionSemanticAndGameplayFrame(frameDriver);
			player.nextAction = nullptr;
			frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
				SDL_JOYSTICK_AXIS_MAX);
			ok = check(player.nextAction != nullptr
				&& player.nextAction->action == acMagic
				&& player.nextAction->actionParam == 0,
				"fresh RT did not restore CastSkill1 after menu neutral recovery")
				&& ok;
			frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
				SDL_JOYSTICK_AXIS_MIN);
		}
	}
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"world-input context-transition test initialized SDL video") && ok;
	return ok;
}

bool runMapThumbnailPhysicalLinkTests()
{
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"map physical-link test started with SDL video initialized");
	{
		VirtualGamepadTest::SDLSession sdlSession;
		VirtualGamepadTest::VirtualGamepad gamepad(
			"JXQY Headless Map Physical-Link Pad");
		GamepadWorldFixture fixture;
		auto& gameManager = fixture.gameManager;
		auto& controller = *gameManager.controller;
		auto& player = *gameManager.player;
		auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();

		auto mapMenu = std::make_shared<MapThumbnailMenu>();
		gameManager.menu->mapThumbnailMenu = mapMenu;
		GamepadWorldRuntimeTestAccess::prepareHeadlessMapThumbnail(
			*mapMenu,
			{ 20, 20, 641, 361 });

		auto uiRoot = std::make_shared<HeadlessGamepadUIRoot>(gameManager);
		HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(uiRoot);
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
			inputManager);
		ok = check(inputScope.isInitialized(),
			"map physical-link input manager did not initialize") && ok;
		if (inputScope.isInitialized())
		{
			std::uint64_t nowMilliseconds = SDL_GetTicks();
			HeadlessPhysicalInputTest::FrameDriver frameDriver(
				inputManager,
				nowMilliseconds,
				[]()
				{
					return dispatchPhysicalUIActions(Engine::getInstance());
				},
				[&controller]()
				{
					controller.processPhysicalInputFrame();
				});
			runProductionSemanticAndGameplayFrame(frameDriver);
			tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
				frameDriver);
			ok = check(inputManager.activeGamepadID() == gamepad.id(),
				"virtual gamepad did not claim the map physical-link channel") && ok;

			auto pendingWorldTarget = fixture.addObject(
				{ 24, 24 }, "map-open pending world target");
			GamepadWorldRuntimeTestAccess::setFocusedTarget(
				controller, pendingWorldTarget);
			const bool pendingWorldActionQueued =
				gameManager.queueObjectScriptInteraction(
					pendingWorldTarget,
					WorldInteractionScriptSide::Primary,
					true);
			ok = check(pendingWorldActionQueued
				&& player.nextAction != nullptr
				&& player.nextAction->strictWorldInteraction,
				"map-open fixture could not queue a strict world interaction") && ok;

			const bool mapOpenBlocked = tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_LEFT_STICK,
				frameDriver);
			ok = check(!mapOpenBlocked
				&& mapMenu->visible
				&& GamepadWorldRuntimeTestAccess::mapCursorActive(*mapMenu)
				&& GamepadWorldRuntimeTestAccess::mapThumbnailCapturesPointer(
					*mapMenu)
				&& GamepadWorldRuntimeTestAccess::focusedMenu(
					*gameManager.menu) == mapMenu
				&& GamepadWorldRuntimeTestAccess::focusedTarget(
					controller) == nullptr
				&& player.nextAction == nullptr,
				"L3 did not open/focus the map or cancel the pending world interaction") && ok;
			// Opening a semantic overlay is an input-context transition. Let the
			// production neutral gate observe one full idle frame before expecting
			// a fresh navigation edge from the same physical device.
			runProductionSemanticAndGameplayFrame(frameDriver);

			const Point cursorBeforeNavigation =
				GamepadWorldRuntimeTestAccess::mapCursorPixel(*mapMenu);
			bool navigationPressed = false;
			HeadlessPhysicalInputTest::FrameCallbacks navigationCallbacks;
			navigationCallbacks.afterInputUpdate =
				[&navigationPressed](
					const GameInput::PhysicalInputManager& frameInputManager)
			{
				navigationPressed = frameInputManager.wasActionPressed(
					GameInput::InputAction::NavigateDown);
			};
			const bool navigationBlocked = setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_DPAD_DOWN,
				true,
				frameDriver,
				navigationCallbacks);
			setButtonAndRunProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_DPAD_DOWN,
				false,
				frameDriver);
			const Point cursorAfterNavigation =
				GamepadWorldRuntimeTestAccess::mapCursorPixel(*mapMenu);
			ok = check(navigationPressed
				&& navigationBlocked
				&& cursorAfterNavigation.x == cursorBeforeNavigation.x
				&& cursorAfterNavigation.y > cursorBeforeNavigation.y,
				"visible map did not consume physical D-pad cursor navigation"
				" (pressed=" + std::to_string(navigationPressed)
				+ ", blocked=" + std::to_string(navigationBlocked)
				+ ", before=" + std::to_string(cursorBeforeNavigation.y)
				+ ", after=" + std::to_string(cursorAfterNavigation.y)
				+ ")") && ok;

			player.nextAction = nullptr;
			const Point cursorBeforeRightStick =
				GamepadWorldRuntimeTestAccess::mapCursorPixel(*mapMenu);
			bool scrollPressed = false;
			bool scrollRightDownBeforeDispatch = false;
			bool scrollSourceMatched = false;
			bool scrollAxisMatched = false;
			bool anotherScrollPressed = false;
			bool scrollConsumed = false;
			bool scrollStayedDownAfterDispatch = false;
			bool moveActionLeaked = false;
			bool scrollWorldStateQueued = false;
			HeadlessPhysicalInputTest::FrameCallbacks scrollCallbacks;
			scrollCallbacks.afterInputUpdate =
				[&scrollPressed,
					&scrollRightDownBeforeDispatch,
					&scrollSourceMatched,
					&scrollAxisMatched,
					&anotherScrollPressed,
					&gamepad](
					const GameInput::PhysicalInputManager& frameInputManager)
			{
				scrollPressed = frameInputManager.wasActionPressed(
					GameInput::InputAction::ScrollRight);
				scrollRightDownBeforeDispatch = frameInputManager.isActionDown(
					GameInput::InputAction::ScrollRight);
				scrollSourceMatched = frameInputManager.action(
					GameInput::InputAction::ScrollRight).sourceDeviceID
					== gamepad.id();
				scrollAxisMatched = frameInputManager.axes().rightStick.x
					> GameInput::PhysicalInputManager::UIStickPressThreshold;
				anotherScrollPressed = frameInputManager.wasActionPressed(
					GameInput::InputAction::ScrollUp)
					|| frameInputManager.wasActionPressed(
						GameInput::InputAction::ScrollDown)
					|| frameInputManager.wasActionPressed(
						GameInput::InputAction::ScrollLeft);
			};
			scrollCallbacks.afterDispatch =
				[&](bool)
			{
				scrollConsumed = !inputManager.wasActionPressed(
					GameInput::InputAction::ScrollRight);
				scrollStayedDownAfterDispatch = inputManager.isActionDown(
					GameInput::InputAction::ScrollRight);
				moveActionLeaked = inputManager.isActionDown(
					GameInput::InputAction::Move);
				scrollWorldStateQueued = player.nextAction != nullptr
					|| player.nextDest != ndNone
					|| !player.destGE.expired();
			};
			const bool scrollBlocked = frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHTX,
				SDL_JOYSTICK_AXIS_MAX,
				scrollCallbacks);
			const Point cursorAfterRightStick =
				GamepadWorldRuntimeTestAccess::mapCursorPixel(*mapMenu);
			bool scrollReleased = false;
			bool releaseMoveActionLeaked = false;
			HeadlessPhysicalInputTest::FrameCallbacks scrollReleaseCallbacks;
			scrollReleaseCallbacks.afterInputUpdate =
				[&scrollReleased, &releaseMoveActionLeaked](
					const GameInput::PhysicalInputManager& frameInputManager)
			{
				scrollReleased = frameInputManager.action(
						GameInput::InputAction::ScrollRight).released
					&& !frameInputManager.isActionDown(
						GameInput::InputAction::ScrollRight)
					&& !frameInputManager.wasActionPressed(
						GameInput::InputAction::ScrollRight);
				releaseMoveActionLeaked = frameInputManager.isActionDown(
					GameInput::InputAction::Move);
			};
			frameDriver.runAxisFrame(
				gamepad,
				SDL_GAMEPAD_AXIS_RIGHTX,
				0,
				scrollReleaseCallbacks);
			const Point cursorAfterRightStickRelease =
				GamepadWorldRuntimeTestAccess::mapCursorPixel(*mapMenu);
			ok = check(scrollPressed
				&& scrollRightDownBeforeDispatch
				&& scrollSourceMatched
				&& scrollAxisMatched
				&& !anotherScrollPressed
				&& scrollBlocked
				&& scrollConsumed
				&& scrollStayedDownAfterDispatch
				&& !moveActionLeaked
				&& !scrollWorldStateQueued
				&& cursorAfterRightStick.x > cursorBeforeRightStick.x
				&& cursorAfterRightStick.y == cursorBeforeRightStick.y
				&& scrollReleased
				&& !releaseMoveActionLeaked
				&& cursorAfterRightStickRelease.x == cursorAfterRightStick.x
				&& cursorAfterRightStickRelease.y == cursorAfterRightStick.y,
				"visible map did not consume physical right-stick cursor scrolling") && ok;

			const Point walkTarget = { 21, 20 };
			GamepadWorldRuntimeTestAccess::setMapCursorToTile(
				*mapMenu, walkTarget);
			player.nextAction = nullptr;
			const bool confirmBlocked = tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_SOUTH,
				frameDriver);
			ok = check(confirmBlocked
				&& player.nextAction != nullptr
				&& player.nextAction->action == acWalk,
				"map A/Confirm did not queue walking without leaking InteractPrimary"
				" (blocked=" + std::to_string(confirmBlocked)
				+ ", action=" + std::to_string(player.nextAction == nullptr
					? -1 : static_cast<int>(player.nextAction->action))
				+ ")") && ok;

			const Point runTarget = { 22, 20 };
			GamepadWorldRuntimeTestAccess::setMapCursorToTile(
				*mapMenu, runTarget);
			player.nextAction = nullptr;
			const bool secondaryBlocked = tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_WEST,
				frameDriver);
			ok = check(secondaryBlocked
				&& player.nextAction != nullptr
				&& player.nextAction->action == acRun,
				"map X/Secondary did not queue running without leaking AttackPrimary"
				" (blocked=" + std::to_string(secondaryBlocked)
				+ ", action=" + std::to_string(player.nextAction == nullptr
					? -1 : static_cast<int>(player.nextAction->action))
				+ ")") && ok;

			const bool mapCloseBlocked = tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_LEFT_STICK,
				frameDriver);
			ok = check(!mapCloseBlocked
				&& !mapMenu->visible
				&& !GamepadWorldRuntimeTestAccess::mapCursorActive(*mapMenu),
				"second L3 press did not close the map through production input") && ok;

			GamepadWorldRuntimeTestAccess::focusMemoMenu(*gameManager.menu);
			const PElement focusBeforeMap =
				GamepadWorldRuntimeTestAccess::focusedMenu(*gameManager.menu);
			ok = check(focusBeforeMap == gameManager.menu->memoMenu,
				"map focus-restore fixture did not establish the prior menu") && ok;
			gameManager.menu->setMapThumbnailVisible(true);
			ok = check(mapMenu->visible
				&& GamepadWorldRuntimeTestAccess::focusedMenu(
					*gameManager.menu) == mapMenu,
				"map did not take controller focus before physical cancel") && ok;
			// The prior L3 close left the device awaiting neutral on its return-to-
			// world edge. The first frame below both clears that gate and observes
			// this programmatic map-open edge; the second clears the new menu gate.
			runProductionSemanticAndGameplayFrame(frameDriver);
			runProductionSemanticAndGameplayFrame(frameDriver);
			player.nextAction = nullptr;
			const bool cancelBlocked = tapButtonThroughProductionFrame(
				gamepad,
				SDL_GAMEPAD_BUTTON_EAST,
				frameDriver);
			ok = check(cancelBlocked
				&& !mapMenu->visible
				&& GamepadWorldRuntimeTestAccess::focusedMenu(
					*gameManager.menu) == focusBeforeMap
				&& player.nextAction == nullptr,
				"map B/Cancel did not close, restore focus, or block CastSkill3") && ok;

			gameManager.menu->setMapThumbnailVisible(true);
			runProductionSemanticAndGameplayFrame(frameDriver);
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(mapMenu->isControllerFocusActive()
				&& shouldPresentGamepadFocus(Engine::getInstance()),
				"active map focus did not expose gamepad presentation before disconnect")
				&& ok;
			gamepad.detach();
			runProductionSemanticAndGameplayFrame(frameDriver);
			ok = check(!inputManager.hasActiveGamepad()
				&& mapMenu->isControllerFocusActive()
				&& GamepadWorldRuntimeTestAccess::mapCursorActive(*mapMenu)
				&& !shouldPresentGamepadFocus(Engine::getInstance()),
				"gamepad disconnect did not immediately hide map presentation"
				" while retaining valid logical focus") && ok;

			VirtualGamepadTest::VirtualGamepad reconnectedGamepad(
				"JXQY Headless Reconnected Map Pad");
			runProductionSemanticAndGameplayFrame(frameDriver);
			tapButtonThroughProductionFrame(
				reconnectedGamepad,
				SDL_GAMEPAD_BUTTON_DPAD_UP,
				frameDriver);
			ok = check(inputManager.activeGamepadID()
					== reconnectedGamepad.id()
				&& mapMenu->isControllerFocusActive()
				&& shouldPresentGamepadFocus(Engine::getInstance()),
				"map navigation did not recover from retained focus after reconnect")
				&& ok;
			gameManager.menu->setMapThumbnailVisible(false);
		}
	}
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"map physical-link test initialized SDL video") && ok;
	return ok;
}

bool runWorldInputGateTests()
{
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	bool ok = check(
		GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"ready world state did not enable controller input");

	gameManager.global.data.canInput = false;
	ok = check(
		!GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"canInput=false did not block controller world input") && ok;
	gameManager.global.data.canInput = true;

	gameManager.inEvent = true;
	ok = check(
		!GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"inEvent=true did not block controller world input") && ok;
	gameManager.inEvent = false;

	gameManager.setGameplayPaused(true);
	ok = check(
		!GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"gameplay pause did not block controller world input") && ok;
	gameManager.setGameplayPaused(false);

	gameManager.menu->mapThumbnailMenu =
		std::make_shared<MapThumbnailMenu>();
	gameManager.menu->mapThumbnailMenu->visible = true;
	ok = check(gameManager.menu->blocksWorldInput()
		&& !GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"visible semantic menu did not block controller world input") && ok;
	gameManager.menu->mapThumbnailMenu->visible = false;

	ok = check(
		GamepadWorldRuntimeTestAccess::canHandleWorldInput(controller),
		"clearing every gate did not restore controller world input") && ok;
	return ok;
}

class StancePresentationProbe : public NPCActionStand
{
public:
    using NPCActionStand::NPCActionStand;
    bool usesCombatPose() const
    {
        return shouldDisplayFightAction(acStand, acAStand);
    }
};

bool runTouchMovePreferenceTests()
{
	const auto previous = Config::touchMoveMode;
	const bool previousStance = Config::showCombatStance;
	bool ok = true;
	for (const auto mode : { Config::TouchMoveMode::Walk, Config::TouchMoveMode::Run, Config::TouchMoveMode::Automatic })
	for (const bool enough : { false, true })
	for (const bool interaction : { false, true })
	{
		GamepadWorldFixture fixture;
		auto& player = *fixture.gameManager.player;
		Config::touchMoveMode = mode;
		player.thew = enough ? 100 : RUN_THEW_COST;
		NextAction action;
		action.action = acWalk;
		action.dest = {26,20};
		if (interaction)
		{
			action.destGE = fixture.addNPC(action.dest,"point move target");
			action.destKind = ndTalk;
		}
		ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(*fixture.gameManager.controller, action, true),
			"touch preference queues ordinary movement and target interactions") && ok;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,0);
		const bool run = mode == Config::TouchMoveMode::Run || (mode == Config::TouchMoveMode::Automatic && enough);
		ok = check(run ? player.isRunning() : player.isWalking(), "walk/run/automatic uses the actual path and stamina") && ok;
		ok = check(player.nextDest == (interaction ? ndTalk : ndNone), "path budgeting preserves interaction destination") && ok;
	}
	{
		GamepadWorldFixture fixture;
		auto& player = *fixture.gameManager.player;
		Config::touchMoveMode = Config::TouchMoveMode::Run;
		NextAction desktop; desktop.action=acWalk; desktop.dest={26,20};
		ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(*fixture.gameManager.controller,desktop)
			&& player.nextAction && player.nextAction->action==acWalk, "desktop ordinary click walks independently of touch preference") && ok;
		Config::touchMoveMode = Config::TouchMoveMode::Walk;
		NextAction action; action.action=acRun; action.dest={26,20};
		ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(*fixture.gameManager.controller,action)
			&& player.nextAction && player.nextAction->action==acRun, "explicit input retains its requested run") && ok;
		player.nextAction=nullptr;
		player.fightState.set(true);
		player.res.astand.imagePackage = makeActionImage();
		player.res.astand.imagePackage->interval = 32;
		StancePresentationProbe pose(&player);
		Config::showCombatStance = false;
		pose.enter();
		const auto combatTime = player.getActionTime(acAStand);
		ok = check(!pose.usesCombatPose() && player.nowAction == acAStand && player.fightState.get()
			&& pose.getActionTime() == combatTime && player.actionLastTime == combatTime,
			"normal pose retains the actual combat action, timing and state") && ok;
		Config::showCombatStance = true;
		ok = check(pose.usesCombatPose() && player.nowAction == acAStand && player.fightState.get()
			&& pose.getActionTime() == combatTime, "combat pose restores the original presentation") && ok;
		Config::showCombatStance = false;
		player.res.stand.imagePackage = nullptr;
		ok = check(pose.usesCombatPose(), "missing normal pose falls back to the available combat pose") && ok;
		auto partner = fixture.addNPC({24,20}, "stance partner");
		partner->kind = nkPartner;
		partner->res.stand.imagePackage = makeActionImage();
		partner->res.astand.imagePackage = makeActionImage();
		partner->fightState.set(true);
		ok = check(StancePresentationProbe(partner.get()).usesCombatPose(),
			"main player pose preference preserves partner presentation") && ok;
	}
	Config::touchMoveMode=previous;
	Config::showCombatStance=previousStance;
	return ok;
}

bool runMapMovementThewBudgetTests()
{
	bool ok = true;
	const Point destination{ 26, 20 };
	const auto advanceHalfStep = [](Player& player)
	{
		player.resetRecoveryTime();
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
			player.stepBeginTime + player.stepLastTime - player.getTime());
	};
	const auto queueMapMove = [&](GamepadWorldFixture& fixture, Point dest)
	{
		NextAction action;
		action.action = acRun;
		action.dest = dest;
		action.evaluateRunThewForPath = true;
		return GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			*fixture.gameManager.controller, action);
	};
	for (const bool detour : { false, true })
	for (const bool fighting : { false, true })
	for (const int budgetDifference : { -1, 0, 1 })
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		if (detour)
		{
			for (int y = 14; y <= 26; ++y) game.map->data->tile[y][23].obstacle = toObstacle;
		}
		const auto path = game.map->findPath(PlayerPosition, destination, player.getMoveDirectionCount());
		const int pathCost = static_cast<int>(path.size()) * RUN_THEW_COST;
		ok = check(!path.empty() && (!detour || path.size() > 6),
			"map stamina fixture produces an actual detour rather than using straight-line distance") && ok;
		player.setTime(1000);
		player.fightState.set(fighting);
		player.thew = pathCost + budgetDifference;
		ok = check(queueMapMove(fixture, destination), "map destination queues its path budget policy") && ok;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		const bool shouldRun = budgetDifference >= 0;
		ok = check((shouldRun ? player.isRunning() : player.isWalking()) && player.stepList == path
			&& player.thew == pathCost + budgetDifference - (shouldRun ? RUN_THEW_COST : 0),
			"map movement chooses run only when stamina covers the actual whole path including its first step") && ok;
		if (!shouldRun) player.thew = player.info.thewMax;
		bool stableMode = true;
		for (int halfStep = 0; halfStep < 200 && !player.isStanding(); ++halfStep)
		{
			stableMode = stableMode && (shouldRun ? player.isRunning() : player.isWalking());
			advanceHalfStep(player);
		}
		ok = check(stableMode && player.isStanding() && player.getPosition() == destination
			&& player.getOffset() == PointEx{ 0, 0 }
			&& player.thew == (shouldRun ? budgetDifference : player.info.thewMax),
			"map movement completes in one mode with exact per-step billing and does not speed up after recovery") && ok;
	}
	for (const bool originallyRunning : { false, true })
	for (const bool steppingIn : { false, true })
	for (const bool enoughThew : { false, true })
	{
		GamepadWorldFixture fixture;
		auto& player = *fixture.gameManager.player;
		player.setTime(1000);
		if (originallyRunning) player.beginRun(destination); else player.beginWalk(destination);
		const Point arrival = player.stepList.front();
		const UTime arrivalTime = player.stepBeginTime + player.stepLastTime * 2;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
			player.stepLastTime / 2 + (steppingIn ? player.stepLastTime : 0));
		const PointEx offset = player.getOffset();
		ok = check(queueMapMove(fixture, { 20, 28 }) && player.getOffset() == offset,
			"new map click preserves the in-progress step and its occupied cells") && ok;
		// Selection must use the stamina at dispatch, after the current paid step, not at click time.
		player.thew = enoughThew ? 100 : 0;
		player.resetRecoveryTime();
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, arrivalTime - player.getTime());
		ok = check(player.getPosition() == arrival && player.getOffset() == PointEx{ 0, 0 }
			&& (enoughThew ? player.isRunning() : player.isWalking())
			&& !player.stepList.empty() && player.stepList.back() == Point{ 20, 28 }
			&& player.thew == (enoughThew ? 100 - RUN_THEW_COST : 0),
			"retargeted map movement budgets at the tile center without charging the previous step twice") && ok;
	}
	for (const bool steppingIn : { false, true })
	{
		GamepadWorldFixture fixture;
		auto& player = *fixture.gameManager.player;
		player.setTime(1000);
		player.beginRun(destination);
		const UTime arrivalTime = player.stepBeginTime + player.stepLastTime * 2;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
			player.stepLastTime / 2 + (steppingIn ? player.stepLastTime : 0));
		queueMapMove(fixture, { 20, 28 });
		player.canRun = false;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, arrivalTime - player.getTime());
		ok = check(player.isWalking() && !player.nextAction && !player.stepList.empty()
			&& player.stepList.back() == Point{ 20, 28 },
			"disabling run after a mid-step map click dispatches the new destination by walking") && ok;
	}
	for (const bool disableCheatDuringRun : { false, true })
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		player.setTime(1000);
		player.thew = disableCheatDuringRun ? 0 : 100;
		if (disableCheatDuringRun)
		{
			game.setCheatModeEnabled(true);
			game.performCheatAction(GameManager::CheatAction::ToggleRunWithoutThewCost);
		}
		queueMapMove(fixture, destination);
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		const auto originalPath = player.stepList;
		ok = check(player.isRunning(), "map depletion fixture starts running") && ok;
		if (disableCheatDuringRun) game.setCheatModeEnabled(false);
		player.thew = 0;
		advanceHalfStep(player);
		advanceHalfStep(player);
		auto remainingPath = originalPath;
		remainingPath.pop_front();
		ok = check(player.isWalking() && player.stepList == remainingPath && player.thew == 0
			&& player.getOffset() == PointEx{ 0, 0 }
			&& game.map->spatialIndex.containsReservation(player, remainingPath.front()),
			"depletion or disabling free running switches to walking at the center and preserves the remaining path") && ok;
		for (int halfStep = 0; halfStep < 100 && !player.isStanding(); ++halfStep) advanceHalfStep(player);
		ok = check(player.isStanding() && player.getPosition() == destination,
			"depleted map movement reaches its original destination by walking") && ok;
	}
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		game.camera->position = PlayerPosition;
		int width = 0, height = 0;
		Engine::getInstance()->getWindowSize(width, height);
		const Point screen{ width / 2 + TILE_WIDTH, height / 2 };
		const bool touchHandled = GamepadWorldRuntimeTestAccess::touchMap(*game.controller, screen);
		ok = check(touchHandled
			&& player.nextAction && player.nextAction->evaluateRunThewForPath
			&& player.nextAction->dest == game.getMousePoint(screen.x, screen.y),
			"real touch-map input marks the queued destination for post-pathfinding selection: handled="
				+ std::to_string(touchHandled) + " queued=" + std::to_string(player.nextAction != nullptr)
				+ " budget=" + std::to_string(player.nextAction && player.nextAction->evaluateRunThewForPath)) && ok;
		player.forceBeginStand();
		player.setPosition(PlayerPosition);
		player.canRun = false;
		player.thew = 100;
		queueMapMove(fixture, destination);
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		ok = check(player.isWalking() && player.thew == 100, "path selection respects disabled running") && ok;
	}
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		ResourceManifest freeNormalRun;
		freeNormalRun.features["usethewwhennormalrun"] = false;
		game.global.applyResourceManifestFeatures(freeNormalRun);
		player.setTime(1000);
		player.thew = 0;
		queueMapMove(fixture, destination);
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		ok = check(player.isRunning(), "path budget respects resource-pack free running outside combat") && ok;
		player.fightState.set(true);
		advanceHalfStep(player);
		advanceHalfStep(player);
		ok = check(player.isWalking() && !player.stepList.empty() && player.stepList.back() == destination,
			"entering combat restores normal stamina policy and finishes a zero-stamina trip by walking") && ok;
	}
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		for (int direction = 0; direction < 8; ++direction)
		{
			const Point blocked = Map::getSubPoint(PlayerPosition, direction);
			game.map->data->tile[blocked.y][blocked.x].obstacle = toObstacle;
		}
		queueMapMove(fixture, destination);
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		ok = check(player.isStanding() && player.getPosition() == PlayerPosition && player.thew == 100,
			"an unreachable map destination does not start movement or consume stamina") && ok;
	}
	std::cout << "Map movement stamina budget passed=" << ok << '\n';
	return ok;
}

bool runIndependentRunThewCheatTests()
{
	GamepadWorldFixture fixture;
	auto& game = fixture.gameManager;
	auto& player = *game.player;
	const Point destination{ 26, 20 };
	bool ok = check(!game.isCheatRunWithoutThewCostEnabled()
		&& !game.performCheatAction(GameManager::CheatAction::ToggleRunWithoutThewCost),
		"run-only cheat defaults off and cannot be enabled without cheat mode");
	game.setCheatModeEnabled(true);
	ok = check(static_cast<bool>(game.performCheatAction(GameManager::CheatAction::ToggleRunWithoutThewCost))
		&& game.isCheatRunWithoutThewCostEnabled() && !game.isCheatInvincibilityEnabled()
		&& !player.hasUnlimitedCheatResources(), "run-only cheat is independent of invincibility and other resource exemptions") && ok;
	for (const bool fighting : { false, true })
	{
		player.forceBeginStand();
		player.setPosition(PlayerPosition);
		player.setTime(1000);
		player.fightState.set(fighting);
		player.thew = 0;
		player.moveToWithRunThewBudget(destination);
		ok = check(player.isRunning() && player.thew == 0, "free running admits a zero-stamina full path inside and outside combat") && ok;
		for (int halfStep = 0; halfStep < 100 && !player.isStanding(); ++halfStep)
		{
			player.resetRecoveryTime();
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
				player.stepBeginTime + player.stepLastTime - player.getTime());
		}
		ok = check(player.isStanding() && player.getPosition() == destination && player.thew == 0,
			"free running exempts both the initial and subsequent steps without refilling stamina") && ok;
	}
	player.forceBeginStand();
	player.setPosition(PlayerPosition);
	player.thew = 0;
	player.beginJump(destination);
	ok = check(!player.isJumping(), "run-only cheat does not admit a jump without stamina") && ok;
	player.thew = 30;
	player.beginJump(destination);
	ok = check(player.isJumping() && player.thew == 30 - JUMP_THEW_COST,
		"run-only cheat keeps the normal jump charge when stamina is available") && ok;
	player.forceBeginStand();
	player.setPosition(PlayerPosition);
	player.thew = 0;
	player.beginAttack(destination);
	ok = check(!player.isAttacking(), "run-only cheat does not admit an attack without stamina") && ok;
	game.performCheatAction(GameManager::CheatAction::ToggleInvincibility);
	game.performCheatAction(GameManager::CheatAction::ToggleInvincibility);
	ok = check(game.isCheatRunWithoutThewCostEnabled() && player.ignoresRunThewCost(),
		"toggling invincibility preserves the independent run-only exemption") && ok;
	game.performCheatAction(GameManager::CheatAction::ToggleRunWithoutThewCost);
	ok = check(!game.isCheatRunWithoutThewCostEnabled() && !player.canPayRunThewCost(),
		"turning off the run-only cheat restores the stamina admission check") && ok;
	game.performCheatAction(GameManager::CheatAction::ToggleRunWithoutThewCost);
	game.setCheatModeEnabled(false);
	game.setCheatModeEnabled(true);
	ok = check(!game.isCheatRunWithoutThewCostEnabled() && !player.canPayRunThewCost(),
		"disabling cheat mode clears the session-only run switch instead of restoring it on re-enable") && ok;
	return ok;
}

bool runMovementAndAttackTests()
{
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& player = *gameManager.player;
	auto& controller = *gameManager.controller;
	bool ok = true;

	GamepadWorldRuntimeTestAccess::move(
		controller, 1.0f, 0.0f, 0.50f, false);
	const Point expectedStep = Map::getSubPoint(PlayerPosition, 6);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acAWalk
		&& samePoint(player.nextAction->dest, expectedStep),
		"left stick walk did not queue one alternate-walk map step") && ok;

	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::move(
		controller, 1.0f, 0.0f, 1.0f, true);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acARun
		&& samePoint(player.nextAction->dest, expectedStep),
		"left stick run did not queue one alternate-run map step") && ok;

	player.fightState.set(true);
	player.thew = RUN_THEW_COST - 1;
	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::move(
		controller, 1.0f, 0.0f, 1.0f, true);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acAWalk,
		"combat left stick run did not walk below the stamina cost") && ok;

	player.thew = RUN_THEW_COST;
	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::move(
		controller, 1.0f, 0.0f, 1.0f, true);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acARun,
		"combat left stick run did not resume at the exact stamina cost") && ok;

	NextAction shiftMouseRunAction;
	shiftMouseRunAction.action = acRun;
	shiftMouseRunAction.dest = expectedStep;
	player.thew = RUN_THEW_COST - 1;
	player.nextAction = nullptr;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, shiftMouseRunAction)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acWalk,
		"combat Shift-mouse run did not walk below the stamina cost") && ok;

	shiftMouseRunAction.action = acRun;
	player.thew = RUN_THEW_COST;
	player.nextAction = nullptr;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, shiftMouseRunAction)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acRun,
		"combat Shift-mouse run did not resume at the exact stamina cost") && ok;
	player.fightState.set(false);
	player.thew = 100;
	controller.joystickPanel = std::make_shared<JoystickPanel>();
	controller.addChild(controller.joystickPanel);
	auto movementPanel = controller.joystickPanel;
	movementPanel->removeAllChild();
	movementPanel->rect = { 0, 0, 640, 480 };
	auto joystick = std::make_shared<Joystick>();
	joystick->rect = { 350, 100, 100, 100 };
	joystick->setRange(100);
	movementPanel->joystick = joystick;
	movementPanel->addChild(joystick);
	controller.skillPanel = std::make_shared<SkillsPanel>();
	controller.addChild(controller.skillPanel);
	controller.setTouchControlsVisible(true);
	GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
	GamepadWorldRuntimeTestAccess::dispatchElementEvents(controller);
	constexpr EventTouchID movementFinger = 9193;
	player.canRun = false;
	for (bool ignoreRunDisabled : { false, true })
	{
		for (bool useThewWhenNormalRun : { false, true })
		{
			ResourceManifest runPolicy;
			runPolicy.features["usethewwhennormalrun"] = useThewWhenNormalRun;
			runPolicy.features["ignorerundisabled"] = ignoreRunDisabled;
			gameManager.global.applyResourceManifestFeatures(runPolicy);
			for (bool fighting : { false, true })
			{
				player.fightState.set(fighting);
				player.thew = 0;
				const auto expectedAction = ignoreRunDisabled && !useThewWhenNormalRun && !fighting ? acARun : acAWalk;
				player.nextAction.reset();
				GamepadWorldRuntimeTestAccess::move(controller, 1.0f, 0.0f, 1.0f, true);
				ok = check(player.nextAction != nullptr && player.nextAction->action == expectedAction,
					"controller running uses the resource's running permission and stamina policy") && ok;
				player.nextAction.reset();
				GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(controller, false, false, false, true, true);
				ok = check(player.nextAction != nullptr && player.nextAction->action == expectedAction,
					"Shift-key running uses the resource's running permission and stamina policy") && ok;
				player.nextAction.reset();
				shiftMouseRunAction.action = acRun;
				ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(controller, shiftMouseRunAction)
					&& player.nextAction != nullptr
					&& player.nextAction->action == (expectedAction == acARun ? acRun : acWalk),
					"Shift-mouse running uses the resource's running permission and stamina policy") && ok;
				player.nextAction.reset();
				dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, movementFinger, 400, 150, false));
				dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, movementFinger, 450, 150, false));
				ok = check(joystick->isRunning() && player.nextAction != nullptr && player.nextAction->action == expectedAction,
					"touch joystick running uses the resource's running permission and stamina policy: use="
						+ std::to_string(useThewWhenNormalRun) + " fight=" + std::to_string(fighting)
						+ " run=" + std::to_string(joystick->isRunning()) + " action="
						+ std::to_string(player.nextAction != nullptr ? static_cast<int>(player.nextAction->action) : -1)) && ok;
				dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERCANCEL, movementFinger, 450, 150, false));
			}
		}
	}
	player.canRun = true;
	controller.removeChild(controller.joystickPanel);
	controller.joystickPanel.reset();
	controller.removeChild(controller.skillPanel);
	controller.skillPanel.reset();
	gameManager.global.applyResourceManifestFeatures(ResourceManifest::createDefault(""));
	player.fightState.set(false);
	player.thew = 100;
	player.res.arun.imagePackage.reset();
	player.nextAction = nullptr;
	GamepadWorldRuntimeTestAccess::move(
		controller, 1.0f, 0.0f, 1.0f, true);
	ok = check(player.canDoAction(acRun)
		&& !player.canDoAction(acARun)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acARun,
		"virtual joystick run rejected the player's normal-run resource") && ok;
	player.res.arun.imagePackage = makeActionImage();

	auto controlledActor = fixture.addNPC(
		PlayerPosition, "controlled actor without run resources");
	controlledActor->res.walk.imagePackage = makeActionImage();
	controlledActor->res.awalk.imagePackage = makeActionImage();
	auto controlEffect = std::make_shared<Effect>();
	player.beginControlCharacter(controlledActor, controlEffect);
	NextAction touchRunAction;
	touchRunAction.action = acRun;
	touchRunAction.dest = expectedStep;
	player.nextAction = nullptr;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, touchRunAction)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acWalk,
		"touch run did not use the controlled actor's walk fallback") && ok;
	NextAction virtualJoystickRunAction;
	virtualJoystickRunAction.action = acARun;
	virtualJoystickRunAction.dest = expectedStep;
	player.nextAction = nullptr;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, virtualJoystickRunAction)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acAWalk,
		"virtual joystick run did not use the controlled actor's alternate-walk fallback") && ok;
	controlledActor->res.run.imagePackage = makeActionImage();
	virtualJoystickRunAction.action = acARun;
	player.nextAction = nullptr;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, virtualJoystickRunAction)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acARun,
		"virtual joystick run rejected the controlled actor's normal-run fallback") && ok;
	player.endControlCharacter(controlEffect.get());

	player.nextAction = nullptr;
	GameInput::GamepadAxisState axes;
	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::AttackPrimary, axes);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acAttack
		&& player.nextAction->destKind == ndNone
		&& player.nextAction->destGE.expired()
		&& samePoint(player.nextAction->dest, expectedStep),
		"attack without a hostile target did not queue the facing fallback") && ok;
	return ok;
}

bool runControlledHeldKeyboardMovementTests()
{
	bool ok = true;
	for (int pathFinder : { pfSingle, pfBest })
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		game.global.data.NPCAI = false;
		game.player->setPosition({ 5, 5 }, false);
		game.player->setTime(1000);
		const Point start{ 20, 40 };
		auto actor = fixture.addNPC(start, "held keyboard actor");
		actor->kind = nkBattle;
		actor->life = actor->thew = 100;
		actor->pathFinder = pathFinder;
		actor->setTime(1000);
		actor->res.stand.imagePackage = actor->res.walk.imagePackage = actor->res.awalk.imagePackage = makeActionImage();
		game.map->createDataMap();
		auto effect = std::make_shared<Effect>();
		game.player->beginControlCharacter(actor, effect);
		bool casePassed = check(game.player->isControllingCharacter(), "held keyboard fixture controls the real NPC");
		int preservedStepFrames = 0;
		Point positionAfterTwentyFrames;
		for (int frame = 1; frame <= 200; ++frame)
		{
			const UTime previousStepBeginTime = actor->stepBeginTime;
			const bool wasWalking = actor->isWalking();
			GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(*game.controller, true, false, false, false, false);
			GamepadWorldRuntimeTestAccess::advanceActorFrame(*game.player, 50);
			if (wasWalking && actor->isWalking() && previousStepBeginTime == actor->stepBeginTime) ++preservedStepFrames;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(*actor, 50);
			if (frame == 20) positionAfterTwentyFrames = actor->getPosition();
		}
		casePassed = check(positionAfterTwentyFrames.y < start.y - 2 && actor->getPosition().y < start.y - 2
			&& actor->getPosition().x == start.x && preservedStepFrames > 0,
			"held keyboard progresses across tiles without restarting every incomplete controlled step") && casePassed;
		std::cout << "Controlled held keyboard: pathFinder=" << pathFinder
			<< " position20=" << positionAfterTwentyFrames.x << "," << positionAfterTwentyFrames.y
			<< " position200=" << actor->getPosition().x << "," << actor->getPosition().y
			<< " preservedStepFrames=" << preservedStepFrames << " passed=" << casePassed << std::endl;
		game.player->endControlCharacter();
		ok = casePassed && ok;
	}
	return ok;
}

bool runSkillAndJumpTests()
{
	GamepadWorldFixture fixture;
	auto& player = *fixture.gameManager.player;
	auto& controller = *fixture.gameManager.controller;
	bool ok = check(fixture.gameManager.magicManager.bottomCount() >= 5,
		"runtime magic layout does not expose five controller skill slots");

	const std::array<GameInput::InputAction, 5> skillActions =
	{
		GameInput::InputAction::CastSkill1,
		GameInput::InputAction::CastSkill2,
		GameInput::InputAction::CastSkill3,
		GameInput::InputAction::CastSkill4,
		GameInput::InputAction::CastSkill5,
	};
	GameInput::GamepadAxisState axes;
	axes.rightStick.x = 1.0f;
	axes.rightStick.magnitude = 1.0f;
	for (int skillIndex = 0;
		skillIndex < static_cast<int>(skillActions.size());
		skillIndex++)
	{
		player.nextAction = nullptr;
		GamepadWorldRuntimeTestAccess::dispatch(
			controller, skillActions[skillIndex], axes);
		ok = check(player.nextAction != nullptr
			&& player.nextAction->action == acMagic
			&& player.nextAction->actionParam == skillIndex
			&& player.nextAction->destGE.expired(),
			"controller skill action did not preserve actionParam "
				+ std::to_string(skillIndex)) && ok;
	}

	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::CastSkill1, axes);
	const Point positiveAimDestination = player.nextAction->dest;
	axes.rightStick.x = -1.0f;
	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::CastSkill1, axes);
	const Point negativeAimDestination = player.nextAction->dest;
	ok = check(!samePoint(positiveAimDestination, negativeAimDestination)
		&& player.nextAction->destGE.expired(),
		"opposite right-stick directions did not produce directional skill destinations") && ok;

	axes = {};
	axes.leftStick.x = 1.0f;
	axes.leftStick.magnitude = 1.0f;
	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::Jump, axes);
	const Point positiveJumpDestination = player.nextAction->dest;
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acJump,
		"directional jump did not queue the player jump action") && ok;
	axes.leftStick.x = -1.0f;
	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::Jump, axes);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acJump
		&& !samePoint(positiveJumpDestination, player.nextAction->dest),
		"opposite left-stick directions did not change the jump destination") && ok;
	return ok;
}

bool runQueuedSkillStepCompletionTests()
{
	bool ok = true;
	for (const bool running : { false, true })
	for (const int pursuitMode : { 0, 1, 2 })
	for (const bool steppingIn : { false, true })
	for (const bool physicalInput : { false, true })
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		auto target = fixture.addNPC({ 30, 20 }, "queued skill target");
		target->kind = nkBattle;
		target->relation = nrHostile;
		target->life = 100;
		player.setTime(1000);
		player.canUseMana = true;
		player.mana = player.info.manaMax = 100;
		auto& skill = game.magicManager.magicList[game.magicManager.bottomIndex(0)];
		skill.iniFile = "queued-step-skill.ini";
		skill.magic = std::make_shared<Magic>();
		skill.level = 1;
		game.map->createDataMap();
		player.nextAction.reset();
		if (pursuitMode == 2)
		{
			ok = check(game.queueNPCAttackInteraction(target, running), "manual skill fixture queues attack pursuit") && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		}
		else if (pursuitMode == 1)
		{
			NextAction pursuit;
			pursuit.action = running ? acRun : acWalk;
			pursuit.dest = target->getPosition();
			pursuit.destKind = ndAttack;
			pursuit.destGE = target;
			ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(*game.controller, pursuit),
				"manual skill fixture queues a legacy attack pursuit") && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		}
		else if (running)
		{
			player.beginRun(target->getPosition());
		}
		else
		{
			player.beginWalk(target->getPosition());
		}
		const bool moving = running ? player.isRunning() : player.isWalking();
		ok = check(moving && !player.stepList.empty() && player.stepLastTime > 1,
			"manual skill fixture starts a real tile step") && ok;
		if (!moving || player.stepList.empty() || player.stepLastTime <= 1) continue;
		const Point arrival = player.stepList.front();
		const UTime arrivalTime = player.stepBeginTime + player.stepLastTime * 2;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
			player.stepLastTime / 2 + (steppingIn ? player.stepLastTime : 0));
		const PointEx movementOffset = player.getOffset();
		ok = check(movementOffset != PointEx{ 0, 0 }, "manual skill fixture is between tile centers") && ok;
		if (physicalInput)
		{
			GamepadWorldRuntimeTestAccess::dispatch(*game.controller, GameInput::InputAction::CastSkill1, {});
		}
		else
		{
			NextAction action;
			action.action = acMagic;
			action.actionParam = 0;
			action.dest = target->getPosition();
			action.destGE = target;
			ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(*game.controller, action),
				"legacy skill submission accepts the player's aimed request") && ok;
		}
		ok = check((running ? player.isRunning() : player.isWalking()) && player.getOffset() == movementOffset
			&& player.nextAction && player.nextAction->action == acMagic,
			"manual skill queues without snapping a walk or run to standing") && ok;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, arrivalTime - 1 - player.getTime());
		ok = check((running ? player.isRunning() : player.isWalking()) && player.nextAction && player.mana == 100,
			"manual skill waits until the full tile step completes") && ok;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 1);
		ok = check(player.isMagicing() && !player.nextAction && player.getPosition() == arrival
			&& player.getOffset() == PointEx{ 0, 0 }, "manual skill starts at the next tile center") && ok;
	}
	return ok;
}

std::shared_ptr<Goods> makeScriptGoods(const std::string& name)
{
	auto goods = std::make_shared<Goods>();
	goods->name = name;
	goods->kind = gkNormal;
	goods->script = name + ".lua";
	return goods;
}

void setGoodsSlot(
	GoodsManager& manager,
	int index,
	const std::shared_ptr<Goods>& goods)
{
	manager.goodsList[index].iniFile = goods->name + ".ini";
	manager.goodsList[index].number = 1;
	manager.goodsList[index].goods = goods;
}

bool primeStrictControllerQueue(
	GamepadWorldFixture& fixture,
	const std::shared_ptr<Object>& target)
{
	auto& gameManager = fixture.gameManager;
	gameManager.player->cancelQueuedInteraction(false);
	GamepadWorldRuntimeTestAccess::setFocusedTarget(
		*gameManager.controller, target);
	return gameManager.queueObjectScriptInteraction(
		target, WorldInteractionScriptSide::Primary, true);
}

void primePendingStrictControllerMovement(
	GamepadWorldFixture& fixture,
	const std::shared_ptr<Object>& target)
{
	auto& player = *fixture.gameManager.player;
	player.cancelQueuedInteraction(false);
	player.nextDest = ndObj;
	player.nextDestUseRightScript = false;
	player.nextDestStrictWorldInteraction = true;
	player.nextDestRequestedRunning = true;
	player.destGE = target;
	GamepadWorldRuntimeTestAccess::setFocusedTarget(
		*fixture.gameManager.controller, target);
}

bool legacyWorldInputOwnsState(const GamepadWorldFixture& fixture)
{
	const auto& gameManager = fixture.gameManager;
	const auto& player = *gameManager.player;
	return GamepadWorldRuntimeTestAccess::focusedTarget(
			*gameManager.controller) == nullptr
		&& player.nextDest == ndNone
		&& !player.nextDestUseRightScript
		&& !player.nextDestStrictWorldInteraction
		&& !player.nextDestRequestedRunning
		&& player.destGE.expired()
		&& (player.nextAction == nullptr
			|| !player.nextAction->strictWorldInteraction);
}

bool strictControllerStatePreserved(
	const GamepadWorldFixture& fixture,
	const std::shared_ptr<Object>& target)
{
	const auto& gameManager = fixture.gameManager;
	const auto& player = *gameManager.player;
	return GamepadWorldRuntimeTestAccess::focusedTarget(
			*gameManager.controller) == target
		&& player.nextAction != nullptr
		&& player.nextAction->strictWorldInteraction
		&& player.nextAction->destKind == ndObj
		&& player.nextAction->destGE.lock() == target;
}

bool runWorldMenuShortcutPhysicalLinkTests()
{
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"world-menu shortcut test started with SDL video initialized");
	Engine::getInstance()->setWindowSize(800, 600);
	const std::filesystem::path repositoryRoot =
		std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const std::filesystem::path assetsRoot = repositoryRoot / "assets";
	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	File::setActiveResourceRoot("");
	File::setCommonResourceRoot("");
	File::setResourceFallbackRoots({});
	File::setUiResourceFallbackRoots({});
	ResourceManager& resourceManager = ResourceManager::instance();
	if (!check(resourceManager.initialize(assetsRoot.generic_string()),
		"world-menu shortcut test initializes the production resource collection")
		|| !check(resourceManager.setActiveResourcePackById("JXQY2"),
			"world-menu shortcut test selects the JXQY2 production UI"))
	{
		return false;
	}
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad(
		"JXQY World Menu Shortcut Pad");
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
	auto& menuController = *gameManager.menu;
	const ResourceManifest& manifest = resourceManager.getActiveManifest();
	gameManager.global.useWav = manifest.useWav;
	gameManager.global.applyResourceManifestFeatures(manifest);
	gameManager.global.loadUiSettings();
	gameManager.goodsManager.configureLayout();
	gameManager.magicManager.configureLayout();
	gameManager.global.data.canInput = true;
	menuController.init();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	ok = check(inputScope.isInitialized(),
		"world-menu shortcut input manager did not initialize") && ok;
	if (!inputScope.isInitialized())
	{
		return false;
	}

	if (!check(menuController.memoMenu != nullptr
			&& menuController.equipMenu != nullptr
			&& menuController.goodsMenu != nullptr,
		"world-menu shortcut test creates the production RPG menus"))
	{
		return false;
	}
	menuController.memoMenu->reRange(4);
	menuController.memoMenu->visible = true;
	menuController.equipMenu->visible = true;
	menuController.goodsMenu->visible = true;
	const bool productionFocusDomainsReady =
		!menuController.memoMenu->controllerFocusCandidates().empty()
		&& !menuController.equipMenu->controllerFocusCandidates().empty()
		&& !menuController.goodsMenu->controllerFocusCandidates().empty();
	menuController.memoMenu->visible = false;
	menuController.equipMenu->visible = false;
	menuController.goodsMenu->visible = false;
	if (!check(productionFocusDomainsReady,
		"world-menu shortcut test creates the production RPG menu focus domains"))
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	runControllerInputFrame(controller, inputManager, nowMilliseconds);
	setButtonAndRunControllerFrame(
		gamepad, SDL_GAMEPAD_BUTTON_MISC1, true,
		controller, inputManager, nowMilliseconds);
	setButtonAndRunControllerFrame(
		gamepad, SDL_GAMEPAD_BUTTON_MISC1, false,
		controller, inputManager, nowMilliseconds);
	ok = check(inputManager.activeGamepadID() == gamepad.id(),
		"world-menu shortcut gamepad did not claim the input channel") && ok;

	auto strictTarget = fixture.addObject(
		{ 21, 20 }, "world-menu strict target");
	struct MenuShortcutCase
	{
		const char* name;
		SDL_GamepadButton directionButton;
		GameInput::InputAction shortcutAction;
		GameInput::InputAction forbiddenNavigationAction;
		PElement menu;
		void (MenuController::*toggleMenu)();
	};
	const std::array<MenuShortcutCase, 3> shortcutCases =
	{
		MenuShortcutCase{
			"Memo", SDL_GAMEPAD_BUTTON_DPAD_DOWN,
			GameInput::InputAction::OpenMemo,
			GameInput::InputAction::NavigateDown,
			menuController.memoMenu,
			&MenuController::toggleMemoView },
		MenuShortcutCase{
			"Equip", SDL_GAMEPAD_BUTTON_DPAD_LEFT,
			GameInput::InputAction::OpenEquip,
			GameInput::InputAction::NavigateLeft,
			menuController.equipMenu,
			&MenuController::toggleEquipView },
		MenuShortcutCase{
			"Goods", SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
			GameInput::InputAction::OpenGoods,
			GameInput::InputAction::NavigateRight,
			menuController.goodsMenu,
			&MenuController::toggleGoodsView },
	};
	struct MenuShortcutObservation
	{
		GameInput::InputActionState shortcutState;
		bool navigationLeaked = false;
		bool shortcutEdgeConsumed = false;
		bool strictStateClearedAfterDispatch = false;
		bool strictStatePreservedAfterDispatch = false;
		bool shoulderAliasLeaked = false;
	};
	auto runShortcutChord = [&](const MenuShortcutCase& shortcutCase)
	{
		setButtonAndRunControllerFrame(
			gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true,
			controller, inputManager, nowMilliseconds);

		gamepad.setButton(shortcutCase.directionButton, true);
		nowMilliseconds += 10;
		VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
		MenuShortcutObservation observation;
		observation.shortcutState =
			inputManager.action(shortcutCase.shortcutAction);
		observation.navigationLeaked = inputManager.wasActionPressed(
			shortcutCase.forbiddenNavigationAction)
			|| inputManager.isActionDown(
				shortcutCase.forbiddenNavigationAction);
		controller.processPhysicalInputFrame();
		observation.shortcutEdgeConsumed = !inputManager.wasActionPressed(
			shortcutCase.shortcutAction);
		observation.strictStateClearedAfterDispatch =
			legacyWorldInputOwnsState(fixture);
		observation.strictStatePreservedAfterDispatch =
			strictControllerStatePreserved(fixture, strictTarget);

		setButtonAndRunControllerFrame(
			gamepad, shortcutCase.directionButton, false,
			controller, inputManager, nowMilliseconds);
		gamepad.setButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);
		nowMilliseconds += 10;
		VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
		observation.shoulderAliasLeaked = inputManager.wasActionPressed(
			GameInput::InputAction::InteractAlternate)
			|| inputManager.wasActionPressed(
				GameInput::InputAction::NextPanel);
		controller.processPhysicalInputFrame();
		return observation;
	};

	for (const MenuShortcutCase& shortcutCase : shortcutCases)
	{
		ok = check(primeStrictControllerQueue(fixture, strictTarget),
			std::string(shortcutCase.name)
				+ " shortcut could not prime a strict world interaction") && ok;
		const MenuShortcutObservation observation =
			runShortcutChord(shortcutCase);
		ok = check(observation.shortcutState.pressed
			&& observation.shortcutState.sourceDeviceID == gamepad.id()
			&& !observation.navigationLeaked
			&& observation.shortcutEdgeConsumed
			&& shortcutCase.menu->visible
			&& GamepadWorldRuntimeTestAccess::focusedMenu(menuController)
				== shortcutCase.menu
			&& menuController.blocksWorldInput()
			&& observation.strictStateClearedAfterDispatch,
			std::string("RB+") + shortcutCase.name
				+ " did not open its menu, isolate navigation, or clear strict world state") && ok;
		ok = check(!observation.shoulderAliasLeaked
			&& gameManager.player->nextAction == nullptr,
			std::string("RB+") + shortcutCase.name
				+ " leaked a shoulder-release alias") && ok;

		(menuController.*shortcutCase.toggleMenu)();
		ok = check(!shortcutCase.menu->visible,
			std::string(shortcutCase.name)
				+ " shortcut fixture could not close its menu") && ok;
		// Leaving a menu is an input-context transition. One neutral frame
		// releases the old context and the next clears AwaitNeutral.
		runControllerInputFrame(controller, inputManager, nowMilliseconds);
		runControllerInputFrame(controller, inputManager, nowMilliseconds);
	}

	auto memoMenu = menuController.memoMenu;
	menuController.memoMenu.reset();
	ok = check(primeStrictControllerQueue(fixture, strictTarget),
		"missing-menu shortcut could not prime strict world state") && ok;
	const MenuShortcutObservation missingMemoObservation =
		runShortcutChord(shortcutCases[0]);
	ok = check(missingMemoObservation.shortcutState.pressed
		&& !missingMemoObservation.navigationLeaked
		&& missingMemoObservation.shortcutEdgeConsumed
		&& !missingMemoObservation.shoulderAliasLeaked
		&& missingMemoObservation.strictStatePreservedAfterDispatch,
		"missing Memo consumed or leaked the chord instead of preserving strict world state") && ok;
	menuController.memoMenu = memoMenu;
	gameManager.player->cancelQueuedInteraction(false);
	GamepadWorldRuntimeTestAccess::setFocusedTarget(controller, nullptr);

	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"world-menu shortcut test initialized SDL video") && ok;
	return ok;
}

bool runLegacyWorldInputCompatibilityTests()
{
	VirtualGamepadTest::SDLSession sdlSession;
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	auto& player = *gameManager.player;
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"legacy world-input fixture initialized SDL video");

	auto controllerTarget = fixture.addObject(
		{ 21, 20 }, "controller focus");
	controllerTarget->scriptFileRight = "controller_focus_right.lua";
	auto pointerObject = fixture.addHeadlessPointerObject(
		{ 23, 20 }, "pointer object");
	pointerObject->scriptFileRight = "pointer_object_right.lua";
	attachHeadlessWorldPointerTarget(
		gameManager.objectManager, pointerObject, { 6, 6, 6, 6 });
	auto pointerNPC = fixture.addHeadlessPointerNPC(
		{ 22, 22 }, "pointer npc");
	attachHeadlessWorldPointerTarget(
		gameManager.npcManager, pointerNPC, { 0, 0, 6, 6 });

	primePendingStrictControllerMovement(fixture, controllerTarget);
	GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(
		controller, false, false, true, false, true);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->action == acARun
		&& player.nextAction->destKind == ndNone
		&& legacyWorldInputOwnsState(fixture),
		"legacy keyboard movement did not replace strict controller state") && ok;

	gameManager.map->data->tile[PlayerPosition.y][PlayerPosition.x - 1].obstacle =
		toObstacle;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"blocked movement precondition could not queue controller interaction") && ok;
	GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(
		controller, false, false, true, false, true);
	ok = check(strictControllerStatePreserved(fixture, controllerTarget),
		"blocked legacy movement discarded strict controller state") && ok;
	NextAction blockedPointerMovement;
	blockedPointerMovement.action = acWalk;
	blockedPointerMovement.dest = { PlayerPosition.x - 1, PlayerPosition.y };
	ok = check(!GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, blockedPointerMovement)
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"blocked legacy pointer movement discarded strict controller state") && ok;
	gameManager.map->data->tile[PlayerPosition.y][PlayerPosition.x - 1].obstacle = 0;

	const Point reservedStep =
		{ PlayerPosition.x - 1, PlayerPosition.y };
	player.forceBeginStand();
	player.beginWalk(reservedStep);
	auto actionActor = player.getActionActor();
	const bool actorReservedStep = gameManager.map->spatialIndex.containsReservation(*actionActor, reservedStep);
	ok = check(player.isWalking() && actorReservedStep,
		"actor-aware takeover fixture did not reserve the current walk step") && ok;
	primePendingStrictControllerMovement(fixture, controllerTarget);
	NextAction reservedStepTakeover;
	reservedStepTakeover.action = acAWalk;
	reservedStepTakeover.dest = reservedStep;
	ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, reservedStepTakeover)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acAWalk
		&& legacyWorldInputOwnsState(fixture),
		"legacy movement did not take over the actor's own reserved step") && ok;
	player.clearStep();

	player.forceBeginStand();
	auto blockingNPC = std::make_shared<NPC>();
	blockingNPC->kind = nkNormal;
	blockingNPC->relation = nrFriendly;
	blockingNPC->setPosition(reservedStep);
    gameManager.npcManager->addNPC(blockingNPC);
    gameManager.map->spatialIndex.synchronizeNPC(*blockingNPC, { std::nullopt, reservedStep });
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"other-actor blocker precondition could not queue controller interaction") && ok;
	NextAction otherActorBlockedMovement;
	otherActorBlockedMovement.action = acWalk;
	otherActorBlockedMovement.dest = reservedStep;
	ok = check(!GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(
			controller, otherActorBlockedMovement)
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"other actor's reserved step did not preserve strict controller state") && ok;
	gameManager.npcManager->deleteNPC(gameManager.npcManager->findNPCIndex(blockingNPC) - 1);

	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"Q compatibility precondition could not queue controller interaction") && ok;
	AEvent objectKey(ET_KEYDOWN, KEY_Q, 0, 0, false);
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, objectKey)
		&& player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == controllerTarget
		&& player.nextAction->destKind == ndObj
		&& !player.nextAction->strictWorldInteraction
		&& legacyWorldInputOwnsState(fixture),
		"legacy Q object interaction changed semantics or retained controller state") && ok;

	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"E compatibility precondition could not queue controller interaction") && ok;
	AEvent npcKey(ET_KEYDOWN, KEY_E, 0, 0, false);
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, npcKey)
		&& player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerNPC
		&& player.nextAction->destKind == ndTalk
		&& !player.nextAction->strictWorldInteraction
		&& legacyWorldInputOwnsState(fixture),
		"legacy E NPC interaction changed semantics or retained controller state") && ok;

	controllerTarget->setPosition({ 47, 47 });
	pointerObject->setPosition({ 47, 45 });
	pointerNPC->setPosition({ 45, 47 });
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"empty Q precondition could not queue controller interaction") && ok;
	ok = check(!GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, objectKey)
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"empty legacy Q discarded strict controller state") && ok;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"empty E precondition could not queue controller interaction") && ok;
	ok = check(!GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, npcKey)
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"empty legacy E discarded strict controller state") && ok;
	controllerTarget->setPosition({ 21, 20 });
	pointerObject->setPosition({ 23, 20 });
	pointerNPC->setPosition({ 22, 22 });

	gameManager.npcManager->clickIndex = 0;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"skill compatibility precondition could not queue controller interaction") && ok;
	AEvent skillKey(ET_KEYDOWN, KEY_A, 0, 0, false);
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, skillKey)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acMagic
		&& player.nextAction->actionParam == 0
		&& player.nextAction->destGE.lock() == pointerNPC
		&& legacyWorldInputOwnsState(fixture),
		"legacy keyboard skill changed targeting or retained controller state") && ok;

	auto quickItem = makeScriptGoods("legacy_keyboard_quick_item");
	setGoodsSlot(gameManager.goodsManager,
		gameManager.goodsManager.bottomBegin(), quickItem);
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"quick-item compatibility precondition could not queue controller interaction") && ok;
	gameManager.inEvent = true;
	const std::size_t taskCountBeforeItem = gameManager.scriptTaskList.size();
	AEvent itemKey(ET_KEYDOWN, KEY_Z, 0, 0, false);
	const bool itemHandled = GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, itemKey);
	gameManager.inEvent = false;
	ok = check(itemHandled
		&& gameManager.scriptTaskList.size() == taskCountBeforeItem + 1
		&& gameManager.scriptTaskList.back().goods == quickItem
		&& legacyWorldInputOwnsState(fixture),
		"legacy keyboard quick item did not run or retained controller state") && ok;

	gameManager.goodsManager.goodsList[
		gameManager.goodsManager.bottomBegin()].clear();
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"empty quick-item precondition could not queue controller interaction") && ok;
	const std::size_t taskCountBeforeEmptyItem =
		gameManager.scriptTaskList.size();
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, itemKey)
		&& gameManager.scriptTaskList.size() == taskCountBeforeEmptyItem
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"empty legacy quick item discarded strict controller state") && ok;

	auto memoMenu = std::make_shared<MemoMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMemoFocus(*memoMenu);
	gameManager.menu->memoMenu = memoMenu;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"menu-open precondition could not queue controller interaction") && ok;
	gameManager.menu->toggleMemoView();
	ok = check(memoMenu->visible
		&& GamepadWorldRuntimeTestAccess::focusedMenu(
			*gameManager.menu) == memoMenu
		&& legacyWorldInputOwnsState(fixture),
		"successful menu opening did not cancel strict controller state") && ok;
	gameManager.menu->toggleMemoView();
	gameManager.menu->memoMenu = nullptr;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"failed menu-open precondition could not queue controller interaction") && ok;
	gameManager.menu->toggleMemoView();
	ok = check(strictControllerStatePreserved(fixture, controllerTarget),
		"failed menu opening discarded strict controller state") && ok;

	auto ordinaryMenu = std::make_shared<MemoMenu>();
	GamepadWorldRuntimeTestAccess::prepareHeadlessMemoFocus(*ordinaryMenu);
	ordinaryMenu->visible = true;
	gameManager.menu->memoMenu = ordinaryMenu;
	GamepadWorldRuntimeTestAccess::focusMemoMenu(*gameManager.menu);
	ok = check(gameManager.menu->blocksWorldInput()
		&& !gameManager.menu->blocksWorldKeyboardInput()
		&& !gameManager.menu->blocksWorldPointerInput(),
		"ordinary RPG menu did not preserve its semantic barrier and world-pointer pass-through") && ok;
	AEvent ordinarySkillKey(ET_KEYDOWN, KEY_S, 0, 0, false);
	ok = check(!gameManager.menu->onHandleEvent(ordinarySkillKey),
		"ordinary RPG menu consumed a legacy skill key as menu navigation") && ok;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"ordinary-menu keyboard skill precondition could not queue controller interaction") && ok;
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, ordinarySkillKey)
		&& player.nextAction != nullptr
		&& player.nextAction->action == acMagic
		&& player.nextAction->actionParam == 1
		&& legacyWorldInputOwnsState(fixture),
		"ordinary RPG menu blocked the legacy keyboard skill path") && ok;

	setGoodsSlot(gameManager.goodsManager,
		gameManager.goodsManager.bottomBegin(), quickItem);
	gameManager.inEvent = true;
	const std::size_t ordinaryMenuItemTaskCount =
		gameManager.scriptTaskList.size();
	const bool ordinaryMenuItemHandled =
		GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, itemKey);
	gameManager.inEvent = false;
	ok = check(ordinaryMenuItemHandled
		&& gameManager.scriptTaskList.size() == ordinaryMenuItemTaskCount + 1
		&& gameManager.scriptTaskList.back().goods == quickItem,
		"ordinary RPG menu blocked the legacy keyboard quick-item path") && ok;
	gameManager.goodsManager.goodsList[
		gameManager.goodsManager.bottomBegin()].clear();

	player.forceBeginStand();
	AEvent ordinarySitKey(ET_KEYDOWN, KEY_V, 0, 0, false);
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, ordinarySitKey)
		&& player.isSitting(),
		"ordinary RPG menu blocked the legacy keyboard sit path") && ok;
	player.forceBeginStand();

	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"mouse NPC compatibility precondition could not queue controller interaction") && ok;
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = -1;
	AEvent npcClick(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 4, 4, false);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, npcClick);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerNPC
		&& player.nextAction->destKind == ndTalk
		&& !player.nextAction->useRightScript
		&& legacyWorldInputOwnsState(fixture),
		"ordinary-menu mouse NPC click changed semantics or retained controller state") && ok;

	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"mouse Object compatibility precondition could not queue controller interaction") && ok;
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = 0;
	AEvent objectClick(ET_MOUSEDOWN, MBC_MOUSE_RIGHT, 8, 8, false);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, objectClick);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerObject
		&& player.nextAction->destKind == ndObj
		&& player.nextAction->useRightScript
		&& legacyWorldInputOwnsState(fixture),
		"ordinary-menu mouse Object click changed semantics or retained controller state") && ok;

	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"primary mouse Object compatibility precondition could not queue controller interaction") && ok;
	AEvent primaryObjectClick(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 8, 8, false);
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, primaryObjectClick);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerObject
		&& player.nextAction->destKind == ndObj
		&& !player.nextAction->useRightScript
		&& legacyWorldInputOwnsState(fixture),
		"ordinary-menu primary mouse Object click did not preserve legacy interaction") && ok;

	ordinaryMenu->visible = false;
	auto checkModalPointerBarrier = [&](const std::string& modalName)
	{
		return check(gameManager.menu->blocksWorldInput()
			&& gameManager.menu->blocksWorldKeyboardInput()
			&& gameManager.menu->blocksWorldPointerInput(),
			modalName + " did not retain semantic, keyboard, and pointer barriers");
	};

	auto modalDialog = std::make_shared<Dialog>();
	modalDialog->visible = true;
	gameManager.menu->dialog = modalDialog;
	ok = checkModalPointerBarrier("modal dialog") && ok;
	gameManager.menu->dialog = nullptr;

	auto modalChoose = std::make_shared<ChooseMenu>();
	modalChoose->visible = true;
	gameManager.menu->chooseMenu = modalChoose;
	ok = checkModalPointerBarrier("modal choice") && ok;
	gameManager.menu->chooseMenu = nullptr;

	auto modalBuySell = std::make_shared<BuySellMenu>();
	modalBuySell->visible = true;
	gameManager.menu->buySellMenu = modalBuySell;
	ok = checkModalPointerBarrier("modal buy/sell menu") && ok;
	gameManager.menu->buySellMenu = nullptr;

	auto modalGamble = std::make_shared<GambleMenu>();
	modalGamble->visible = true;
	gameManager.menu->gambleMenu = modalGamble;
	ok = checkModalPointerBarrier("modal gamble menu") && ok;
	gameManager.menu->gambleMenu = nullptr;

	auto modalPartnerEquip = std::make_shared<PartnerEquipMenu>();
	modalPartnerEquip->visible = true;
	gameManager.menu->partnerEquipMenu = modalPartnerEquip;
	ok = checkModalPointerBarrier("modal partner equipment") && ok;
	gameManager.menu->partnerEquipMenu = nullptr;

	auto nonModalMap = std::make_shared<MapThumbnailMenu>();
	nonModalMap->visible = true;
	gameManager.menu->mapThumbnailMenu = nonModalMap;
	ok = check(gameManager.menu->blocksWorldInput()
		&& !gameManager.menu->blocksWorldKeyboardInput()
		&& !gameManager.menu->blocksWorldPointerInput(),
		"map thumbnail did not retain semantic navigation ownership"
		" with world-pointer pass-through") && ok;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"map pointer pass-through precondition could not queue controller interaction") && ok;
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->clickIndex = -1;
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, npcClick);
	ok = check(player.nextAction != nullptr
		&& player.nextAction->destGE.lock() == pointerNPC
		&& legacyWorldInputOwnsState(fixture),
		"map thumbnail swallowed an outside mouse NPC interaction") && ok;
	nonModalMap->visible = false;
	gameManager.menu->mapThumbnailMenu = nullptr;
	gameManager.menu->memoMenu = nullptr;

#ifdef __MOBILE__
	auto mobileOrdinaryMenu = std::make_shared<MemoMenu>();
	mobileOrdinaryMenu->visible = true;
	gameManager.menu->memoMenu = mobileOrdinaryMenu;
	player.thew = RUN_THEW_COST;
	auto touchObject = fixture.addObject(
		{ 24, 20 }, "touch object", "touch_object.lua");
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"touch Object compatibility precondition could not queue controller interaction") && ok;
	GamepadWorldRuntimeTestAccess::submitLegacyMobileTouch(
		*touchObject, 12, 12);
	bool objectTouchOK = check(player.nextAction != nullptr,
		"legacy mobile Object touch did not queue an action");
	objectTouchOK = check(player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchObject,
		"legacy mobile Object touch changed the queued target") && objectTouchOK;
	objectTouchOK = check(player.nextAction != nullptr
			&& player.nextAction->destKind == ndObj
			&& player.nextAction->action == acRun
			&& !player.nextAction->useRightScript,
		"legacy mobile Object touch did not run at the exact stamina cost"
		" or changed the interaction side") && objectTouchOK;
	objectTouchOK = check(legacyWorldInputOwnsState(fixture),
		"legacy mobile Object touch retained controller state") && objectTouchOK;
	ok = objectTouchOK && ok;

	auto touchNPC = fixture.addNPC(
		{ 24, 22 }, "touch npc", "touch_npc.lua");
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"touch NPC compatibility precondition could not queue controller interaction") && ok;
	GamepadWorldRuntimeTestAccess::submitLegacyMobileTouch(
		*touchNPC, 32, 12);
	bool npcTouchOK = check(player.nextAction != nullptr,
		"legacy mobile NPC touch did not queue an action");
	npcTouchOK = check(player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchNPC,
		"legacy mobile NPC touch changed the queued target") && npcTouchOK;
	npcTouchOK = check(player.nextAction != nullptr
			&& player.nextAction->destKind == ndTalk
			&& player.nextAction->action == acRun
			&& !player.nextAction->useRightScript,
		"legacy mobile NPC touch did not run at the exact stamina cost"
		" or changed the interaction side") && npcTouchOK;
	npcTouchOK = check(legacyWorldInputOwnsState(fixture),
		"legacy mobile NPC touch retained controller state") && npcTouchOK;
	ok = npcTouchOK && ok;

	mobileOrdinaryMenu->visible = false;
	auto mobileNonModalMap = std::make_shared<MapThumbnailMenu>();
	mobileNonModalMap->visible = true;
	gameManager.menu->mapThumbnailMenu = mobileNonModalMap;
	player.cancelQueuedInteraction(false);
	const bool mapObjectDownHandled =
		GamepadWorldRuntimeTestAccess::dispatchMobileChildPointerDownBeforeParent(
			*touchObject, controller, 701, 12, 12);
	ok = check(!mapObjectDownHandled && player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchObject,
		"mobile map swallowed an outside Object pointer-down or the parent"
		" consumed the child-owned event again") && ok;

	player.cancelQueuedInteraction(false);
	const bool mapNPCDownHandled =
		GamepadWorldRuntimeTestAccess::dispatchMobileChildPointerDownBeforeParent(
			*touchNPC, controller, 702, 32, 12);
	ok = check(!mapNPCDownHandled && player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchNPC,
		"mobile map swallowed an outside NPC pointer-down or the parent"
		" consumed the child-owned event again") && ok;

	touchObject->scriptFileRight = "touch_object_right.lua";
	player.cancelQueuedInteraction(false);
	const bool mapObjectUpHandled =
		GamepadWorldRuntimeTestAccess::dispatchMobileChildPointerUpBeforeParent(
			*touchObject, controller, 703, 12, 12);
	ok = check(!mapObjectUpHandled && player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchObject
			&& player.nextAction->useRightScript,
		"mobile map swallowed an outside Object pointer-up or the parent"
		" consumed the child-owned event again") && ok;

	touchNPC->scriptFileRight = "touch_npc_right.lua";
	player.cancelQueuedInteraction(false);
	const bool mapNPCUpHandled =
		GamepadWorldRuntimeTestAccess::dispatchMobileChildPointerUpBeforeParent(
			*touchNPC, controller, 704, 32, 12);
	ok = check(!mapNPCUpHandled && player.nextAction != nullptr
			&& player.nextAction->destGE.lock() == touchNPC
			&& player.nextAction->useRightScript,
		"mobile map swallowed an outside NPC pointer-up or the parent"
		" consumed the child-owned event again") && ok;
	mobileNonModalMap->visible = false;
	gameManager.menu->mapThumbnailMenu = nullptr;
	gameManager.menu->memoMenu = nullptr;
	player.thew = 100;
#endif

	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"sit compatibility precondition could not queue controller interaction") && ok;
	AEvent sitKey(ET_KEYDOWN, KEY_V, 0, 0, false);
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
		controller, sitKey)
		&& player.isSitting()
		&& legacyWorldInputOwnsState(fixture),
		"legacy sit key did not preserve sit behavior or clear controller state") && ok;

	player.forceBeginStand();
	player.immobilized = true;
	ok = check(primeStrictControllerQueue(fixture, controllerTarget),
		"blocked sit precondition could not queue controller interaction") && ok;
	ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(
			controller, sitKey)
		&& !player.isSitting()
		&& strictControllerStatePreserved(fixture, controllerTarget),
		"blocked legacy sit discarded strict controller state") && ok;
	player.immobilized = false;

	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"legacy world-input tests initialized SDL video") && ok;
	return ok;
}

bool runQueuedSitStepCompletionTests()
{
	bool ok = true;
	int cases = 0;
	int hurtCases = 0;
	for (const bool running : { false, true })
	for (const int pursuitMode : { 0, 1, 2 })
	for (const bool steppingIn : { false, true })
	for (const bool blocked : { false, true })
#ifdef __MOBILE__
	for (int input = 0; input < 4; ++input)
#else
	for (int input = 0; input < 3; ++input)
#endif
	for (const int hurtCount : { 0, 1, 2 })
	{
		if (blocked && hurtCount > 0) continue;
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& player = *game.player;
		auto& controller = *game.controller;
		controller.synchronizeInputLifecycle();
		auto target = fixture.addNPC({ 30, 20 }, "queued sit target");
		target->kind = nkBattle;
		target->relation = nrHostile;
		target->life = 100;
		game.global.data.NPCAI = false;
		auto hurtImage = makeActionImage();
		hurtImage->interval = 400;
		player.res.hurt.imagePackage = hurtImage;
		player.setTime(1000);
		game.map->createDataMap();
		if (pursuitMode == 2)
		{
			ok = check(game.queueNPCAttackInteraction(target, running), "sit fixture queues strict pursuit") && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		}
		else if (pursuitMode == 1)
		{
			NextAction pursuit;
			pursuit.action = running ? acRun : acWalk;
			pursuit.dest = target->getPosition();
			pursuit.destKind = ndAttack;
			pursuit.destGE = target;
			ok = check(GamepadWorldRuntimeTestAccess::submitLegacyWorldAction(controller, pursuit),
				"sit fixture queues legacy pursuit") && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 0);
		}
		else if (running)
		{
			player.beginRun({ 28, 20 });
		}
		else
		{
			player.beginWalk({ 28, 20 });
		}
		if (!check((running ? player.isRunning() : player.isWalking()) && player.stepLastTime > 2,
			"sit fixture starts a real walk or run")) return false;
		const Point arrival = PlayerPosition + Point{ 1, 0 };
		const UTime arrivalTime = player.stepBeginTime + player.stepLastTime * 2;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(player,
			player.stepLastTime / 2 + (steppingIn ? player.stepLastTime : 0));
		const Point position = player.getPosition();
		const PointEx offset = player.getOffset();
		const auto path = player.stepList;
		const auto revision = player.actionManager->getActionRevision();
		const auto stepBegin = player.stepBeginTime;
		const auto nextDest = player.nextDest;
		const bool strict = player.nextDestStrictWorldInteraction;
		const auto destination = player.destGE.lock();
		const std::string context = "sit/run=" + std::to_string(running) + "/pursuit=" + std::to_string(pursuitMode)
			+ "/in=" + std::to_string(steppingIn) + "/blocked=" + std::to_string(blocked) + "/input=" + std::to_string(input)
			+ "/hurt=" + std::to_string(hurtCount);
		const auto footprint = [&](Point occupied, std::optional<Point> reserved)
		{
			return SpatialTestQueries::checkCompleteState(game.map->spatialIndex,
				{{ &player, occupied, reserved }, { target.get(), Point{30, 20}, std::nullopt }}, {}, context);
		};
		if (!check(!offset.is_zero() && position == (steppingIn ? arrival : PlayerPosition), context + "/half-step") ||
			!footprint(position, steppingIn ? PlayerPosition : arrival)) return false;
		player.immobilized = blocked;
		if (input == 0)
		{
			player.beginSit();
		}
		else if (input == 1)
		{
			ok = check(GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller,
				AEvent(ET_KEYDOWN, KEY_V, 0, 0, false)), context + "/keyboard handled") && ok;
		}
		else if (input == 2)
		{
			GamepadWorldRuntimeTestAccess::dispatch(controller, GameInput::InputAction::ToggleSit);
		}
#ifdef __MOBILE__
		else
		{
			controller.skillPanel = std::make_shared<SkillsPanel>();
			controller.addChild(controller.skillPanel);
			controller.setTouchControlsVisible(true);
			auto panel = controller.skillPanel;
			panel->removeAllChild();
			panel->rect = { 0, 0, 640, 480 };
			auto button = std::make_shared<RoundButton>();
			button->rect = { 100, 100, 80, 80 };
			button->setRange(80);
			panel->sitBtn = button;
			panel->addChild(button);
			panel->resetInput();
			GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
			dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, 9194, 140, 140, false));
			dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, 9194, 140, 140, false));
			ok = check(panel->getClickIndex() == SKILL_PANEL_SIT, context + "/touch button callback") && ok;
		}
#endif
		ok = check((running ? player.isRunning() : player.isWalking()) && player.getPosition() == position
			&& player.getOffset() == offset && player.stepList == path && player.stepBeginTime == stepBegin
			&& player.actionManager->getActionRevision() == revision, context + "/input preserves half-step") && ok;
		ok = footprint(position, steppingIn ? PlayerPosition : arrival) && ok;
		if (blocked)
		{
			ok = check(!player.nextAction && player.nextDest == nextDest && player.nextDestStrictWorldInteraction == strict
				&& player.destGE.lock() == destination, context + "/rejection preserves pursuit") && ok;
		}
		else
		{
			ok = check(player.nextAction && player.nextAction->action == acSit && player.nextDest == ndNone
				&& !player.nextDestStrictWorldInteraction && player.destGE.expired(), context + "/queued sit replaces pursuit") && ok;
			GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(controller, false, false, false, true, running);
			GamepadWorldRuntimeTestAccess::seedHeadlessHeldWorldMouse(controller);
			GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(controller, true, false);
			GamepadWorldRuntimeTestAccess::move(controller, 1.0f, 0.0f, 1.0f, running);
			ok = check(player.nextAction && player.nextAction->action == acSit && player.getPosition() == position
				&& player.getOffset() == offset && player.stepList == path && player.stepBeginTime == stepBegin,
				context + "/held movement does not replace queued sit") && ok;
			UTime expectedArrivalTime = arrivalTime;
			const auto queuedSit = player.nextAction;
			const auto stepDuration = player.stepLastTime;
			const auto moveDirection = player.direction;
			for (int hit = 0; hit < hurtCount; ++hit)
			{
				const auto beforeHurtStepBegin = player.stepBeginTime;
				player.beginHurt(PlayerPosition + Point{ -1, 0 });
				if (!check(player.isHurting() && player.resumingMove && player.actionLastTime > 1,
					context + "/enters real hurt action")) return false;
				const UTime hurtDuration = player.actionLastTime;
				GamepadWorldRuntimeTestAccess::advanceActorFrame(player, hurtDuration - 1);
				GamepadWorldRuntimeTestAccess::moveWithLegacyKeyboard(controller, false, false, false, true, running);
				GamepadWorldRuntimeTestAccess::runHeldWorldMouseFrame(controller, true, false);
				GamepadWorldRuntimeTestAccess::move(controller, 1.0f, 0.0f, 1.0f, running);
				ok = check(player.isHurting() && player.resumingMove && player.nextAction == queuedSit
					&& player.getPosition() == position && player.getOffset() == offset && player.stepList == path
					&& player.stepBeginTime == beforeHurtStepBegin && player.stepLastTime == stepDuration
					&& player.savedStepState == (steppingIn ? ssIn : ssOut)
					&& player.savedReservedPosition == std::optional<Point>(steppingIn ? PlayerPosition : arrival),
					context + "/hurt pauses movement and retains queued sit") && ok;
				ok = footprint(position, steppingIn ? PlayerPosition : arrival) && ok;
				GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 1);
				expectedArrivalTime += hurtDuration;
				ok = check((running ? player.isRunning() : player.isWalking()) && !player.resumingMove
					&& player.nextAction == queuedSit && player.getPosition() == position && player.getOffset() == offset
					&& player.stepList == path && player.direction == moveDirection && player.stepLastTime == stepDuration
					&& player.stepBeginTime == beforeHurtStepBegin + hurtDuration,
					context + "/hurt resumes the same step with shifted timing") && ok;
				ok = footprint(position, steppingIn ? PlayerPosition : arrival) && ok;
			}
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, expectedArrivalTime - 1 - player.getTime());
			ok = check((running ? player.isRunning() : player.isWalking()) && player.nextAction,
				context + "/waits until current step completes") && ok;
			ok = footprint(arrival, PlayerPosition) && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 1);
			ok = check(player.isSitting() && !player.nextAction && player.getPosition() == arrival && player.getOffset().is_zero(),
				context + "/sits at next tile center") && ok;
			ok = footprint(arrival, std::nullopt) && ok;
			GamepadWorldRuntimeTestAccess::advanceActorFrame(player, 1000);
			ok = check(player.isSitting() && player.getPosition() == arrival && player.getOffset().is_zero(),
				context + "/old path does not resume") && ok;
			ok = footprint(arrival, std::nullopt) && ok;
		}
		if (hurtCount == 0) ++cases;
		else ++hurtCases;
	}
	std::cout << "SIT_STEP cases=" << cases << " passed=" << ok << '\n';
	std::cout << "SIT_STEP_HURT cases=" << hurtCases << " passed=" << ok << '\n';
	return ok;
}

bool runQuickItemAndSitTests()
{
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& player = *gameManager.player;
	auto& controller = *gameManager.controller;
	auto& goodsManager = gameManager.goodsManager;
	bool ok = check(goodsManager.bottomCount() >= 3,
		"runtime goods layout does not expose three controller quick slots");

	const std::array<GameInput::InputAction, 3> quickItemActions =
	{
		GameInput::InputAction::UseQuickItem1,
		GameInput::InputAction::UseQuickItem2,
		GameInput::InputAction::UseQuickItem3,
	};
	std::array<std::shared_ptr<Goods>, 3> expectedGoods;
	for (int slotIndex = 0;
		slotIndex < static_cast<int>(quickItemActions.size());
		slotIndex++)
	{
		expectedGoods[slotIndex] = makeScriptGoods(
			"controller_quick_item_" + std::to_string(slotIndex + 1));
		setGoodsSlot(goodsManager,
			goodsManager.bottomBegin() + slotIndex,
			expectedGoods[slotIndex]);

		if (slotIndex < goodsManager.listLength()
			&& slotIndex != goodsManager.bottomBegin() + slotIndex)
		{
			setGoodsSlot(goodsManager, slotIndex,
				makeScriptGoods("wrong_store_slot_"
					+ std::to_string(slotIndex + 1)));
		}
	}

	gameManager.inEvent = true;
	GameInput::GamepadAxisState axes;
	for (int slotIndex = 0;
		slotIndex < static_cast<int>(quickItemActions.size());
		slotIndex++)
	{
		GamepadWorldRuntimeTestAccess::dispatch(
			controller, quickItemActions[slotIndex], axes);
		ok = check(gameManager.scriptTaskList.size()
				== static_cast<std::size_t>(slotIndex + 1)
			&& gameManager.scriptTaskList.back().type == stGoods
			&& gameManager.scriptTaskList.back().goods
				== expectedGoods[slotIndex],
			"quick item action did not call GoodsManager with bottom slot "
				+ std::to_string(slotIndex)) && ok;
	}
	gameManager.inEvent = false;

	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::ToggleSit, axes);
	ok = check(player.isSitting(),
		"ToggleSit did not enter the real player sit action") && ok;
	GamepadWorldRuntimeTestAccess::dispatch(
		controller, GameInput::InputAction::ToggleSit, axes);
	ok = check(player.isStanding(),
		"second ToggleSit did not return the player to standing") && ok;
	return ok;
}

bool runFriendlySupportInputTests()
{
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Friendly Support Pad");
	GamepadWorldFixture fixture;
	auto& game = fixture.gameManager;
	auto& controller = *game.controller;
	auto& player = *game.player;
	auto& input = GamepadWorldRuntimeTestAccess::inputManager();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
	if (!check(inputScope.isInitialized(), "support input fixture initializes physical input")) return false;
	auto friendly = fixture.addHeadlessPointerNPC({ 22, 20 }, "support friend");
	friendly->scriptFile.clear();
	attachHeadlessWorldPointerTarget(game.npcManager, friendly, { 50, 50, 30, 30 });
	friendly->kind = nkPartner;
	friendly->life = 30;
	auto neutral = fixture.addNPC({ 21, 20 }, "neutral follower", "");
	neutral->kind = nkPartner;
	neutral->relation = nrNeutral;
	neutral->life = 30;
	auto enemy = fixture.addNPC({ 23, 20 }, "support enemy", "");
	enemy->kind = nkBattle;
	enemy->relation = nrHostile;
	enemy->life = 30;
	auto& info = game.magicManager.magicList[game.magicManager.bottomIndex(0)];
	info.iniFile = "support-input.ini";
	info.magic = std::make_shared<Magic>();
	info.level = 1;
	info.magic->level[1].moveKind = mmkSelf;
	info.magic->level[1].specialKind = mskAddLife;
	std::uint64_t now = SDL_GetTicks();
	runControllerInputFrame(controller, input, now);
	tapButtonThroughController(gamepad, SDL_GAMEPAD_BUTTON_MISC1, controller, input, now);
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true, controller, input, now);
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, controller, input, now);
	bool ok = check(controller.getFriendlyMagicTarget() == friendly
		&& GamepadWorldRuntimeTestAccess::focusedTarget(controller) == nullptr,
		"RB+LT selects an unscripted friendly partner without changing interaction focus");
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false, controller, input, now);
	ok = check(player.nextAction == nullptr, "RB release after support selection does not queue an interaction") && ok;
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, controller, input, now);
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly
		&& player.nextAction->requiresFriendlyMagicTarget,
		"a real controller skill event retains its selected friendly recipient") && ok;
	player.nextAction.reset();
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true, controller, input, now);
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, controller, input, now);
	ok = check(controller.getFriendlyMagicTarget() == game.player,
		"cycling past the last friendly recipient explicitly selects self") && ok;
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, controller, input, now);
	ok = check(controller.getFriendlyMagicTarget() == friendly,
		"cycling from self returns to the nearby friendly recipient") && ok;
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false, controller, input, now);
	GameInput::GamepadAxisState aim;
	aim.rightStick = { 1.0f, 0.0f, 1.0f };
	GamepadWorldRuntimeTestAccess::dispatch(controller, GameInput::InputAction::CastSkill1, aim);
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly,
		"right-stick support aim chooses the friendly target instead of a nearer neutral or enemy") && ok;
	player.nextAction.reset();
	friendly->life = 0;
	ok = check(controller.getFriendlyMagicTarget() == nullptr,
		"an invalid controller support recipient is no longer previewed") && ok;
	GamepadWorldRuntimeTestAccess::dispatch(controller, GameInput::InputAction::CastSkill1);
	ok = check(player.nextAction == nullptr,
		"losing an explicitly selected controller recipient cancels instead of healing self") && ok;
	player.nextAction.reset();
	friendly->life = 30;
	game.npcManager->clickIndex = 0;
	GamepadWorldRuntimeTestAccess::handleLegacyEvent(controller, AEvent(ET_KEYDOWN, KEY_A, 0, 0, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly
		&& player.nextAction->requiresFriendlyMagicTarget,
		"the desktop skill key captures the hovered friendly recipient") && ok;
	player.nextAction.reset();
	dispatchPointerEventThroughElementTree(game, AEvent(ET_MOUSEDOWN, MBC_MOUSE_RIGHT, 60, 60, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly,
		"desktop right-click reuses the selected support skill and friendly recipient") && ok;
	dispatchPointerEventThroughElementTree(game, AEvent(ET_MOUSEUP, MBC_MOUSE_RIGHT, 60, 60, false));
	player.nextAction.reset();
	friendly->scriptFileRight = "support-right-script.lua";
	dispatchPointerEventThroughElementTree(game, AEvent(ET_MOUSEDOWN, MBC_MOUSE_RIGHT, 60, 60, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destKind == ndTalk
		&& player.nextAction->useRightScript,
		"an NPC's dedicated right-click story retains priority over the support shortcut") && ok;
	dispatchPointerEventThroughElementTree(game, AEvent(ET_MOUSEUP, MBC_MOUSE_RIGHT, 60, 60, false));
	friendly->scriptFileRight.clear();
	player.nextAction.reset();

	controller.skillPanel = std::make_shared<SkillsPanel>();
	controller.addChild(controller.skillPanel);
	auto panel = controller.skillPanel;
	controller.setTouchControlsVisible(true);
	panel->removeAllChild();
	panel->rect = { 0, 0, 640, 480 };
	auto button = std::make_shared<DragRoundButton>();
	button->rect = { 100, 100, 80, 80 };
	button->setRange(80);
	panel->skillBtn[0] = button;
	panel->addChild(button);
	panel->resetInput();
	GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
	constexpr EventTouchID finger = 9191;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 140, 140, false));
	ok = check(player.nextAction != nullptr && player.nextAction->action == acMagic
		&& player.nextAction->destGE.expired() && !player.nextAction->requiresFriendlyMagicTarget,
		"tapping a touch support skill uses self even when a friendly actor is hovered") && ok;
	player.nextAction.reset();
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	ok = check(controller.getFriendlyMagicTarget() == friendly,
		"touch support drag previews the friendly recipient") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 140, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly
		&& player.nextAction->requiresFriendlyMagicTarget,
		"releasing the touch support drag commits the previewed recipient") && ok;
	player.nextAction.reset();
	auto alternative = fixture.addNPC({ 24, 20 }, "other support friend", "");
	alternative->kind = nkPartner;
	alternative->life = 30;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	ok = check(controller.getFriendlyMagicTarget() == friendly,
		"a new support drag initially previews the nearest friendly actor") && ok;
	friendly->setPosition({ 26, 20 });
	alternative->setPosition({ 21, 20 });
	ok = check(controller.getFriendlyMagicTarget() == friendly,
		"moving actors do not replace the recipient while the support aim is held still") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 140, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == friendly,
		"touch release keeps the previewed recipient when a different friend becomes nearer") && ok;
	player.nextAction.reset();
	friendly->setPosition({ 22, 20 });
	alternative->setPosition({ 24, 20 });
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	friendly->setPosition({ 26, 20 });
	alternative->setPosition({ 21, 20 });
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 145, false));
	ok = check(controller.getFriendlyMagicTarget() == alternative,
		"steering an existing support drag can deliberately select a different friend") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 145, false));
	ok = check(player.nextAction != nullptr && player.nextAction->destGE.lock() == alternative,
		"touch release commits a deliberately changed support preview") && ok;
	player.nextAction.reset();
	friendly->setPosition({ 22, 20 });
	alternative->setPosition({ 24, 20 });
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	ok = check(controller.getFriendlyMagicTarget() == friendly,
		"a support drag records its recipient before target invalidation") && ok;
	friendly->life = 0;
	ok = check(controller.getFriendlyMagicTarget() == nullptr,
		"an invalid touch recipient disappears without selecting a different friend") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 140, false));
	ok = check(player.nextAction == nullptr,
		"touch release cancels when its previewed recipient died") && ok;
	player.nextAction.reset();
	friendly->life = 30;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 140, 140, false));
	ok = check(player.nextAction == nullptr, "returning a support drag to its button cancels the cast") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERCANCEL, finger, 260, 140, false));
	ok = check(player.nextAction == nullptr && controller.getFriendlyMagicTarget() == nullptr,
		"touch cancellation discards the support preview without committing a cast") && ok;
	controller.joystickPanel = std::make_shared<JoystickPanel>();
	controller.addChild(controller.joystickPanel);
	auto movementPanel = controller.joystickPanel;
	movementPanel->removeAllChild();
	movementPanel->rect = { 0, 0, 640, 480 };
	auto joystick = std::make_shared<Joystick>();
	joystick->rect = { 350, 100, 100, 100 };
	joystick->setRange(100);
	movementPanel->joystick = joystick;
	movementPanel->addChild(joystick);
	GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
	constexpr EventTouchID movementFinger = 9192;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, movementFinger, 400, 150, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, movementFinger, 450, 150, false));
	ok = check(joystick->isRunning() && player.nextAction != nullptr && player.nextAction->action == acARun,
		"one finger can hold the movement joystick while preparing a support skill") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	ok = check(controller.getFriendlyMagicTarget() == friendly
		&& joystick->hasPointerDownInTree(movementFinger),
		"a second finger previews support without releasing movement ownership") && ok;
	player.setPosition({ 20, 21 });
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 140, false));
	ok = check(player.nextAction != nullptr && player.nextAction->action == acMagic
		&& player.nextAction->destGE.lock() == friendly && joystick->hasPointerDownInTree(movementFinger),
		"support release during movement preserves its recipient and the other finger") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERCANCEL, movementFinger, 450, 150, false));
	player.nextAction.reset();
	player.setPosition({ 20, 20 });
	controller.cancelControllerWorldInteraction();
	ok = check(controller.getFriendlyMagicTarget() == nullptr,
		"world input cancellation clears the retained support recipient") && ok;

	GamepadWorldRuntimeTestAccess::npcInfoFriendlyTarget(controller, friendly);
	game.global.feature.allowFriendlyMagicTargets = false;
	info.magic->level[1].specialKind = mskAddDamageReduceShield;
	ok = check(controller.getFriendlyMagicTarget() == nullptr,
		"an original game clears a retained support marker") && ok;
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true, controller, input, now);
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, controller, input, now);
	setButtonAndRunControllerFrame(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false, controller, input, now);
	ok = check(controller.getFriendlyMagicTarget() == nullptr && player.nextAction == nullptr,
		"the support target chord does not select an ally in an original game") && ok;
	pulseTriggerThroughController(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, controller, input, now);
	ok = check(player.nextAction != nullptr && player.nextAction->action == acMagic
		&& !player.nextAction->requiresFriendlyMagicTarget,
		"a controller still casts the original self shield without depending on an ally") && ok;
	player.nextAction.reset();
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERDOWN, finger, 140, 140, false));
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERMOTION, finger, 260, 140, false));
	ok = check(controller.getFriendlyMagicTarget() == nullptr,
		"dragging the original self shield does not preview an ally") && ok;
	dispatchPointerEventThroughElementTree(controller, AEvent(ET_FINGERUP, finger, 260, 140, false));
	ok = check(player.nextAction != nullptr && player.nextAction->action == acMagic
		&& !player.nextAction->requiresFriendlyMagicTarget,
		"releasing that drag still queues the original self shield") && ok;
	return ok;
}

bool testFriendlyTargetGroundRing()
{
	VirtualGamepadTest::SDLSession session;
	auto surface = make_shared_surface(SDL_CreateSurface(160, 120, SDL_PIXELFORMAT_RGBA32));
	auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (!check(renderer != nullptr, "create software renderer for the support marker"))
	{
		return false;
	}
	auto* previousRenderer = GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
	const Point previousSize = GamepadWorldRuntimeTestAccess::logicalSize();
	GamepadWorldRuntimeTestAccess::logicalSize({ 160, 120 });
	bool ok = true;
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		game.camera->position = game.player->getPosition();
		game.map->createDataMap();
		auto* engine = Engine::getInstance();
		// The opaque body is off-center and ends above the bottom of the 40 x 48 frame.
		std::array<std::uint32_t, 40 * 48> sprite{};
		for (int y = 5; y <= 25; ++y)
		{
			std::fill_n(sprite.begin() + y * 40 + 8, 7, 0xFFC04030);
		}
		auto pose = IMP::createIMPImageFromImage(engine->createImageFromPixelData(
			reinterpret_cast<const std::uint8_t*>(sprite.data()), 40, 48));
		pose->frame[0].xOffset = 11;
		pose->frame[0].yOffset = 40;
		game.player->res.stand.imagePackage = game.player->res.astand.imagePackage = pose;
		const auto draw = [&](Uint8 background)
		{
			engine->renderClear(background, background, background, 255);
			game.map->drawMap();
			return make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
		};
		const auto pixel = [](const _shared_surface& frame, int x, int y)
		{
			std::array<Uint8, 4> rgba{};
			if (frame) SDL_ReadSurfacePixel(frame.get(), x, y, &rgba[0], &rgba[1], &rgba[2], &rgba[3]);
			return rgba;
		};
		const auto withoutRing = draw(0);
		GamepadWorldRuntimeTestAccess::npcInfoFriendlyTarget(*game.controller, game.player);
		const auto dark = draw(0);
		const auto light = draw(255);
		// The tile origin is (80,60) and its ground center is (80,44).
		const auto rim = pixel(dark, 66, 44);
		ok = check(rim[1] > rim[0] && rim[1] > rim[2] && pixel(dark, 93, 44) == rim
			&& pixel(light, 66, 44)[1] > rim[1], "the ring blends on both sides of the actor's ground anchor") && ok;
		const auto body = pixel(withoutRing, 81, 38);
		ok = check(body[0] > body[1] && pixel(dark, 81, 38) == body, "the sprite covers the ring") && ok;
		game.camera->offset = { 7, -3 };
		ok = check(pixel(draw(0), 59, 47) == rim, "the ground ring follows the actor's camera offset") && ok;

		auto walk = IMP::createIMPImageFromImage(pose->frame[0].image);
		walk->interval = 50;
		auto& nextFrame = walk->frame.emplace_back();
		nextFrame.image = pose->frame[0].image;
		nextFrame.xOffset = 31;
		nextFrame.yOffset = 28;
		game.player->res.walk.imagePackage = game.player->res.awalk.imagePackage = walk;
		game.player->beginWalk(Map::getSubPoint(PlayerPosition, 0));
		ok = check(game.player->isWalking(), "single-direction fixture starts walking") && ok;
		game.player->setOffset({ 3, 2 });
		game.player->setTime(game.player->actionBeginTime);
		// Scrolled tile center (73,47) plus movement (3,2) gives (76,49) in both poses.
		ok = check(pixel(draw(0), 62, 49) == rim, "the ring follows the actor between tile centers") && ok;
		game.player->setTime(game.player->actionBeginTime + walk->interval);
		ok = check(pixel(draw(0), 62, 49) == rim, "a different walking frame offset keeps the ring at the same anchor") && ok;
		nextFrame.image.reset();
		ok = check(pixel(draw(0), 62, 49)[1] == 0, "a missing current frame has no support ring") && ok;
		nextFrame.image = pose->frame[0].image;
		game.global.feature.allowFriendlyMagicTargets = false;
		ok = check(pixel(draw(0), 62, 49)[1] == 0, "original profiles have no world-space support ring") && ok;
	}
	GamepadWorldRuntimeTestAccess::logicalSize(previousSize);
	GamepadWorldRuntimeTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	return ok;
}

bool testTransientWorldControllerHint()
{
	VirtualGamepadTest::SDLSession session;
	auto& input = GamepadWorldRuntimeTestAccess::inputManager();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
	auto surface = make_shared_surface(SDL_CreateSurface(800, 600, SDL_PIXELFORMAT_RGBA32));
	auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (renderer == nullptr || !inputScope.isInitialized())
	{
		SDL_DestroyRenderer(renderer);
		return false;
	}
	auto* previousRenderer = GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
	const Point previousSize = GamepadWorldRuntimeTestAccess::logicalSize();
	GamepadWorldRuntimeTestAccess::logicalSize({800, 600});
	bool ok = true;
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		ScopedGameInputRegistration registration(false, true);
		const auto checkFrame = [&](bool expectHint, const char* description)
		{
			VirtualGamepadTest::runFrame(input, SDL_GetTicks());
			GamepadWorldRuntimeTestAccess::drawControllerHintFrame(*game.controller);
			auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			const auto redAt = [&](int x, int y) -> int
			{
				Uint8 r, g, b, a;
				return pixels && SDL_ReadSurfacePixel(pixels.get(), x, y, &r, &g, &b, &a)
					? r : -1;
			};
			const int top = redAt(14, 34);
			return check(top >= 0 && (top < 230) == expectHint && redAt(14, 566) == 240
				&& !game.isGameplayPaused(), description);
		};
		ScopedGameInputRegistration::requestWorldControllerHint();
		ok = checkFrame(false, "entering the world without a gamepad leaves both HUD edges clear") && ok;
		VirtualGamepadTest::VirtualGamepad pad("JXQY Transient Hint Pad");
		game.inEvent = true;
		ok = checkFrame(false, "connecting during a script defers the world hint") && ok;
		game.inEvent = false;
		ok = checkFrame(true, "connecting shows the upper hint before the first gamepad action") && ok;
		pad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
		ok = checkFrame(true, "moving while the hint is visible leaves the bottom HUD clear") && ok;
		SDL_Delay(4050);
		pad.setButton(SDL_GAMEPAD_BUTTON_WEST, true);
		ok = checkFrame(false, "holding movement and pressing attack do not revive the expired hint") && ok;
		game.inEvent = true;
		ok = checkFrame(false, "ordinary world transitions keep the expired hint hidden") && ok;
		game.inEvent = false;
		ok = checkFrame(false, "regaining world input does not restart the hint") && ok;
		ScopedGameInputRegistration::requestWorldControllerHint();
		ok = checkFrame(true, "a new game or successful load can show the hint for an already connected pad") && ok;
		pad.detach();
		ok = checkFrame(false, "disconnecting the last gamepad immediately clears the hint") && ok;
		VirtualGamepadTest::VirtualGamepad reconnected("JXQY Reconnected Hint Pad");
		ok = checkFrame(true, "reconnecting shows a new hint without a button press") && ok;
	}
	GamepadWorldRuntimeTestAccess::logicalSize(previousSize);
	GamepadWorldRuntimeTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	return ok;
}

bool runAttributePointInputTests()
{
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Attribute Points Pad");
	const auto root = makeUniqueTestDirectory("jxqy_attribute_input");
	std::filesystem::create_directories(root / "ini/other");
	std::filesystem::create_directories(root / "state");
	{
		std::ofstream file(root / "ini/other/Point.ini", std::ios::binary);
		file << "[Init]\nEnable=1\nTotalRatio=10\nLifeRatio=10\nThewRatio=10\nManaRatio=10\n"
			"AttackRatio=2\nDefendRatio=2\nEvadeRatio=2\nCritChanceRatio=0.05\nCritDamageRatio=1\n";
	}
	File::setActiveResourceRoot(root.u8string());
	File::setResourceFallbackRoots({});
	File::setPlatformStateParentForTests((root / "state").u8string());
	const auto assets = std::filesystem::u8path(__FILE__).parent_path().parent_path().parent_path() / "assets";
	File::setUiResourceFallbackRoots({ (assets / "yycs").u8string() }, true, (assets / "common").u8string());
	const bool previousTheme = Config::useQingyuUi;
	Config::useQingyuUi = true;
	const bool initializeTtf = TTF_WasInit() == 0;
	if (initializeTtf && !TTF_Init()) return false;
	auto canvas = make_shared_surface(SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_RGBA32));
	auto* renderer = SDL_CreateSoftwareRenderer(canvas.get());
	if (!renderer) return false;
	auto* previousRenderer = GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
	const Point previousSize = GamepadWorldRuntimeTestAccess::logicalSize();
	GamepadWorldRuntimeTestAccess::logicalSize({800, 600});
	auto* engine = Engine::getInstance();
	engine->setFontName((assets / "engine/font/font.ttf").u8string());
	bool ok = true;
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& menu = *game.menu;
		game.global.feature.qingyuUi = true;
		game.global.feature.stateEquipIntegratedLayout = false;
		game.global.loadUiSettings();
		game.global.data.characterIndex = 1;
		game.player->attributePoints.available = 10;
		game.player->skillPoints = 2;
		game.player->lifeMax = 200; game.player->manaMax = game.player->thewMax = 100;
		game.player->calInfo();
		menu.stateMenu = std::make_shared<StateMenu>();
		menu.stateMenu->visible = true;
		menu.addChild(menu.stateMenu);
		ok = check(menu.stateMenu->activateControllerFocus(ControllerFocusTarget::Default), "state panel focuses its allocation entrance") && ok;
		auto entrance = menu.stateMenu->controllerFocusedElement();
		const auto captureEntrance = [&](Element& panel, const char* filename)
		{
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				std::filesystem::create_directories(std::filesystem::u8path(directory));
				engine->renderClear(13, 20, 24, 255);
				GamepadWorldRuntimeTestAccess::drawMenu(panel);
				auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
				const auto path = std::filesystem::u8path(directory) / filename;
				ok = check(pixels && IMG_SavePNG(pixels.get(), path.u8string().c_str()), "capture allocation entrance in its actual character panel") && ok;
			}
		};
		captureEntrance(*menu.stateMenu, "attribute-points-state-entrance.png");
		menu.adoptControllerPointerFocus(menu.stateMenu, entrance);
		auto& input = GamepadWorldRuntimeTestAccess::inputManager();
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
		auto uiRoot = std::make_shared<HeadlessGamepadUIRoot>(game);
		HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(uiRoot);
		std::uint64_t milliseconds = SDL_GetTicks();
		HeadlessPhysicalInputTest::FrameDriver driver(input, milliseconds,
			[]() { return dispatchPhysicalUIActions(Engine::getInstance()); }, [&]() { game.controller->processPhysicalInputFrame(); });
		driver.runFrame(); driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_MISC1);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
		ok = check(menu.attributePointMenu && menu.attributePointMenu->visible, "physical confirm opens allocation through the state panel") && ok;
		if (menu.attributePointMenu && menu.attributePointMenu->visible)
		{
		auto allocation = menu.attributePointMenu;
		GamepadWorldRuntimeTestAccess::arrangeChildren(game);
		ok = check(menu.blocksWorldInput() && menu.blocksWorldKeyboardInput() && menu.blocksWorldPointerInput(), "allocation owns every world-input channel") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
		ok = check(GamepadWorldRuntimeTestAccess::pendingAttributes(*allocation) == 2
			&& game.player->attributePoints.available == 10 && game.player->lifeMax == 200, "D-pad changes only uncommitted allocation") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_RETURN, 0, 0, true));
		ok = check(game.player->attributePoints.available == 10, "a repeated keyboard confirm cannot spend pending points") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_WEST);
		ok = check(GamepadWorldRuntimeTestAccess::pendingAttributes(*allocation) == 0 && game.player->attributePoints.available == 10, "physical secondary undoes only the pending allocation") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_DOWN, 0, 0, false));
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_RIGHT, 0, 0, false));
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_RETURN, 0, 0, false));
		ok = check(game.player->manaMax == 110 && game.player->attributePoints.available == 9 && game.player->skillPoints == 2,
			"keyboard allocation commits the selected real attribute without spending skill points") && ok;
		const auto tap = [&](const Rect& r) { dispatchPointerTapThroughElementTree(game, r.x + 10, r.y + 10); };
		constexpr EventTouchID finger = 7728;
		const auto touch = [&](const Rect& r)
		{
			dispatchPointerEventsThroughElementTree(game, { AEvent(ET_FINGERDOWN, finger, r.x + 10, r.y + 10, false),
				AEvent(ET_FINGERUP, finger, r.x + 10, r.y + 10, false) });
		};
		tap(GamepadWorldRuntimeTestAccess::attributeAdjust(*allocation, 0));
		const Rect submit = GamepadWorldRuntimeTestAccess::attributeAction(*allocation, 0);
		dispatchPointerEventsThroughElementTree(game, { AEvent(ET_FINGERDOWN, finger, submit.x + 10, submit.y + 10, false),
			AEvent(ET_FINGERCANCEL, finger, submit.x + 10, submit.y + 10, false), AEvent(ET_FINGERUP, finger, submit.x + 10, submit.y + 10, false) });
		ok = check(game.player->attributePoints.available == 9, "cancelled touch does not commit a preview") && ok;
		tap(submit);
		ok = check(game.player->attributePoints.available == 8 && game.player->lifeMax == 210, "mouse plus and submit use the common allocation backend") && ok;
		touch(GamepadWorldRuntimeTestAccess::attributeAdjust(*allocation, 1));
		touch(GamepadWorldRuntimeTestAccess::attributeAdjust(*allocation, 1));
		touch(GamepadWorldRuntimeTestAccess::attributeAdjust(*allocation, 1, false));
		ok = check(GamepadWorldRuntimeTestAccess::pendingAttributes(*allocation) == 1, "touch minus can remove only an uncommitted point") && ok;
		touch(GamepadWorldRuntimeTestAccess::attributeAction(*allocation, 1));
		ok = check(GamepadWorldRuntimeTestAccess::pendingAttributes(*allocation) == 0 && game.player->attributePoints.available == 8, "touch reset preserves committed stats and balance") && ok;
		for (const Point size : { Point{1280,720}, Point{800,480}, Point{400,360}, Point{320,480} })
		{
			GamepadWorldRuntimeTestAccess::logicalSize(size);
			GamepadWorldRuntimeTestAccess::resizeAttributes(*allocation, size.x, size.y);
			ok = check(GamepadWorldRuntimeTestAccess::attributeLayoutFits(*allocation), "allocation controls fit wide and narrow viewports with 44-pixel targets") && ok;
			engine->renderClear(0,0,0,255);
			GamepadWorldRuntimeTestAccess::drawMenu(*allocation);
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				std::filesystem::create_directories(std::filesystem::u8path(directory));
				SDL_Rect crop{0,0,size.x,size.y}; auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, &crop));
				const auto path = std::filesystem::u8path(directory) / ("attribute-points-" + std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
				ok = check(pixels && IMG_SavePNG(pixels.get(), path.u8string().c_str()), "capture actual allocation composition") && ok;
			}
		}
		GamepadWorldRuntimeTestAccess::resizeAttributes(*allocation, 400, 360);
		for (int page = 0; page < 3; ++page) touch(GamepadWorldRuntimeTestAccess::attributeAction(*allocation, 3));
		ok = check(GamepadWorldRuntimeTestAccess::firstAttributeRow(*allocation) == 6, "touch paging reaches the final two attributes on the smallest viewport") && ok;
		touch(GamepadWorldRuntimeTestAccess::attributeAdjust(*allocation, 7));
		touch(GamepadWorldRuntimeTestAccess::attributeAction(*allocation, 0));
		ok = check(game.player->attributePoints.criticalDamageBonus == 1 && game.player->attributePoints.available == 7, "touch can allocate the last attribute through the same backend") && ok;
		driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
		ok = check(game.player->nextAction == nullptr, "movement stays blocked while allocation is active") && ok;
		driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, 0);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_EAST);
		ok = check(!allocation->visible && menu.stateMenu->isControllerFocusActive(), "closing restores the originating state-panel focus") && ok;
		GamepadWorldRuntimeTestAccess::logicalSize({800,600});
		driver.runFrame(); driver.runFrame();
		tap(entrance->rect);
		ok = check(allocation->visible, "mouse reopens the actual state-panel entrance") && ok;
		touch(GamepadWorldRuntimeTestAccess::attributeAction(*allocation, 2));
		touch(entrance->rect);
		ok = check(allocation->visible, "touch reopens the same state-panel entrance") && ok;
		menu.handleUIAction(UIAction::NavigateRight);
		game.global.data.characterIndex = 2;
		menu.handleUIAction(UIAction::Confirm);
		ok = check(!allocation->visible && game.player->attributePoints.available == 7, "role changes between preview and confirm cannot charge a new character") && ok;
		game.global.data.characterIndex = 1;
		menu.openAttributePoints(menu.stateMenu, entrance);
		game.inEvent = true;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(*allocation, 0);
		ok = check(!allocation->visible, "script takeover discards pending allocation") && ok;
		game.inEvent = false;
		menu.stateMenu->visible = false;
		game.global.feature.stateEquipIntegratedLayout = true;
		menu.equipMenu = std::make_shared<EquipMenu>(); menu.equipMenu->visible = true; menu.addChild(menu.equipMenu);
		menu.equipMenu->showAttributes(true);
		ok = check(menu.equipMenu->isShowingAttributes() && menu.equipMenu->focusControllerEquipment(), "integrated character panel exposes an allocation focus target") && ok;
		GamepadWorldRuntimeTestAccess::arrangeChildren(game);
		captureEntrance(*menu.equipMenu, "attribute-points-equip-entrance.png");
		menu.adoptControllerPointerFocus(menu.equipMenu, menu.equipMenu->controllerFocusedElement());
		driver.runFrame(); driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
		ok = check(allocation->visible, "physical confirm also opens the integrated panel entrance") && ok;
		menu.clearMenu();
		ok = check(!allocation->visible && !menu.blocksWorldInput(), "clearing menus discards allocation and world-input ownership") && ok;
		}
	}
	Config::useQingyuUi = previousTheme; File::setUiResourceFallbackRoots({});
	BaseComponent resourceCache; resourceCache.tryCleanRes(); engine->setFontName("");
	GamepadWorldRuntimeTestAccess::logicalSize(previousSize); GamepadWorldRuntimeTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer); if (initializeTtf) TTF_Quit();
	File::setPlatformStateParentForTests("");
	std::error_code error; std::filesystem::remove_all(root, error);
	return ok;
}

bool runSkillTreeInputTests()
{
	const auto root = makeUniqueTestDirectory("jxqy_skill_tree_input");
	std::filesystem::create_directories(root / "ini/other");
	std::filesystem::create_directories(root / "ini/magic");
	std::filesystem::create_directories(root / "state");
	const auto write = [&](const std::filesystem::path& path, const std::string& text)
	{
		std::ofstream out(root / path, std::ios::binary);
		out << text;
		return out.good();
	};
	std::ifstream source(std::filesystem::u8path(__FILE__).parent_path() / "fixtures/mg-yuemeier-skilltree.json", std::ios::binary);
	const std::string json((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());
	SkillTree definition;
	std::string reason;
	if (!check(definition.parse(json, reason), "read actual seven-node UI definition")) return false;
	write("ini/other/Skill.ini", "[Init]\nTreeEnable=1\n[TreeFiles]\n1=ini/other/skilltree1.json\n");
	write("ini/other/skilltree1.json", json);
	for (const auto& node : definition.nodes)
	{
		std::string title = node.magicFile.substr(std::string("player-magic-").size());
		title.resize(title.size() - 4);
		write(std::filesystem::path("ini/magic") / std::filesystem::u8path(node.magicFile),
			"[Init]\nName=" + title + u8"\nIntro=测试说明：学习前查看等级和前置技能。<enter>"
			+ u8"这是用于检查完整分页和颜色文字的隔离界面夹具。<color=Red>学习需要一个技能点。<color=Black>\n"
			+ "[Level1]\nLevelupExp=200\n[Level2]\nLevelupExp=800\n[Level3]\n");
	}
	File::setAssetsCollectionRoot((root / "assets").u8string());
	File::setActiveResourceRoot(root.u8string());
	File::setResourceFallbackRoots({});
	File::setPlatformStateParentForTests((root / "state").u8string());
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Skill Tree Pad");
	const bool initializeTtf = TTF_WasInit() == 0;
	if (initializeTtf && !TTF_Init()) return check(false, "initialize skill tree text renderer");
	auto surface = make_shared_surface(SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_ARGB8888));
	auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (!check(renderer != nullptr, "create skill tree software renderer")) return false;
	auto* previousRenderer = GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
	const Point previousSize = GamepadWorldRuntimeTestAccess::logicalSize();
	GamepadWorldRuntimeTestAccess::logicalSize({ 800, 600 });
	auto* engine = Engine::getInstance();
	const auto assets = std::filesystem::u8path(__FILE__).parent_path().parent_path().parent_path() / "assets";
	engine->setFontName((assets / "engine/font/font.ttf").u8string());
	const bool previousTheme = Config::useQingyuUi;
	Config::useQingyuUi = true;
	File::setUiResourceFallbackRoots({ (assets / "yycs").u8string() }, true, (assets / "common").u8string());
	bool ok = true;
	{
		GamepadWorldFixture fixture;
		auto& game = fixture.gameManager;
		auto& menu = *game.menu;
		game.global.feature.qingyuUi = true;
		game.global.loadUiSettings();
		game.magicManager.configureLayout();
		game.global.data.characterIndex = 1;
		game.player->level = 4;
		game.player->skillPoints = 5;
		ok = check(game.magicManager.loadSkillTree(1), "load the incoming character's tree for UI") && ok;
		menu.magicMenu = std::make_shared<MagicMenu>();
		menu.magicMenu->visible = true;
		menu.addChild(menu.magicMenu);
		ok = check(menu.magicMenu->focusControllerDefault(), "empty magic menu focuses its skill-tree entrance") && ok;
		auto entrance = menu.magicMenu->controllerFocusedElement();
		if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
		{
			std::filesystem::create_directories(std::filesystem::u8path(directory));
			engine->renderClear(13, 20, 24, 255);
			GamepadWorldRuntimeTestAccess::drawMenu(*menu.magicMenu);
			auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			const auto file = std::filesystem::u8path(directory) / "skill-tree-menu-entrance.png";
			ok = check(pixels && IMG_SavePNG(pixels.get(), file.u8string().c_str()), "capture the entrance with the actual Qingyu magic menu") && ok;
		}
		menu.adoptControllerPointerFocus(menu.magicMenu, entrance);
		auto& input = GamepadWorldRuntimeTestAccess::inputManager();
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
		auto uiRoot = std::make_shared<HeadlessGamepadUIRoot>(game);
		HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(uiRoot);
		std::uint64_t milliseconds = SDL_GetTicks();
		HeadlessPhysicalInputTest::FrameDriver driver(input, milliseconds,
			[]() { return dispatchPhysicalUIActions(Engine::getInstance()); },
			[&]() { game.controller->processPhysicalInputFrame(); });
		driver.runFrame();
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_MISC1);
		ok = check(driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH) && menu.skillTreeMenu && menu.skillTreeMenu->visible,
			"physical confirm opens the tree from the real magic-menu entrance") && ok;
		if (!menu.skillTreeMenu || !menu.skillTreeMenu->visible) return false;
		auto tree = menu.skillTreeMenu;
		GamepadWorldRuntimeTestAccess::resizeTree(*tree, 800, 480);
		GamepadWorldRuntimeTestAccess::arrangeChildren(game);
		ok = check(menu.blocksWorldInput() && menu.blocksWorldKeyboardInput() && menu.blocksWorldPointerInput(),
			"the tree owns all three world-input channels") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
		ok = check(GamepadWorldRuntimeTestAccess::selectedTreeNode(*tree) == 3, "physical D-pad selects the other authored branch") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
		ok = check(GamepadWorldRuntimeTestAccess::confirmingTree(*tree) && game.player->skillPoints == 5,
			"the first confirm previews the cost without spending points") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_EAST);
		ok = check(tree->visible && !GamepadWorldRuntimeTestAccess::confirmingTree(*tree) && game.player->skillPoints == 5,
			"B cancels a pending purchase while retaining the tree") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
		ok = check(game.player->skillPoints == 4 && game.magicManager.skillTree().nodes[3].currentLevel == 1,
			"physical confirmation learns the actual selected magic for exactly one point") && ok;
		driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
		ok = check(game.player->nextAction == nullptr, "held movement cannot escape the skill-tree modal") && ok;
		driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, 0);
		game.player->level = 20;
		const auto tap = [&](const Rect& bounds)
		{
			dispatchPointerTapThroughElementTree(game, bounds.x + bounds.w / 2, bounds.y + bounds.h / 2);
		};
		tap(GamepadWorldRuntimeTestAccess::treeNode(*tree, 0));
		tap(GamepadWorldRuntimeTestAccess::treeLearnButton(*tree));
		constexpr EventTouchID finger = 7723;
		const Rect learn = GamepadWorldRuntimeTestAccess::treeLearnButton(*tree);
		dispatchPointerEventsThroughElementTree(game, { AEvent(ET_FINGERDOWN, finger, learn.x + 10, learn.y + 10, false),
			AEvent(ET_FINGERCANCEL, finger, learn.x + 10, learn.y + 10, false),
			AEvent(ET_FINGERUP, finger, learn.x + 10, learn.y + 10, false) });
		ok = check(game.player->skillPoints == 4, "a cancelled touch never commits a pending purchase") && ok;
		tap(learn);
		ok = check(game.player->skillPoints == 3 && game.magicManager.skillTree().nodes[0].currentLevel == 1,
			"mouse selection and the two-step learning button use the same backend") && ok;
		const auto touch = [&](const Rect& bounds)
		{
			dispatchPointerEventsThroughElementTree(game,
				{ AEvent(ET_FINGERDOWN, finger, bounds.x + 10, bounds.y + 10, false),
				  AEvent(ET_FINGERUP, finger, bounds.x + 10, bounds.y + 10, false) });
		};
		touch(GamepadWorldRuntimeTestAccess::treeNode(*tree, 1));
		touch(learn);
		touch(learn);
		ok = check(game.player->skillPoints == 2 && game.magicManager.skillTree().nodes[1].currentLevel == 1,
			"touch selects the unlocked child and learns it through actual element callbacks") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_DOWN, 0, 0, false));
		ok = check(GamepadWorldRuntimeTestAccess::selectedTreeNode(*tree) == 2, "keyboard navigation selects the next branch node") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_RETURN, 0, 0, false));
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_RETURN, 0, 0, true));
		ok = check(game.player->skillPoints == 2 && GamepadWorldRuntimeTestAccess::confirmingTree(*tree),
			"held Enter cannot turn the preview into a purchase") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, KEY_ESCAPE, 0, 0, false));
		ok = check(tree->visible && !GamepadWorldRuntimeTestAccess::confirmingTree(*tree) && game.player->skillPoints == 2,
			"keyboard Escape cancels the cost confirmation without closing or spending") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP);
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
		for (const Point size : { Point{1280, 720}, Point{800, 480}, Point{400, 360}, Point{320, 480} })
		{
			GamepadWorldRuntimeTestAccess::logicalSize(size);
			GamepadWorldRuntimeTestAccess::resizeTree(*tree, size.x, size.y);
			ok = check(GamepadWorldRuntimeTestAccess::treeLayoutFits(*tree), "tree controls fit wide and compact viewports with touch-sized targets") && ok;
			engine->renderClear(0, 0, 0, 255);
			GamepadWorldRuntimeTestAccess::drawTree(*tree);
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				std::filesystem::create_directories(std::filesystem::u8path(directory));
				SDL_Rect crop = { 0, 0, size.x, size.y };
				auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, &crop));
				const auto file = std::filesystem::u8path(directory) / ("skill-tree-" + std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
				ok = check(pixels && IMG_SavePNG(pixels.get(), file.u8string().c_str()), "capture the composed tree, controls and text") && ok;
			}
		}
		GamepadWorldRuntimeTestAccess::resizeTree(*tree, 400, 360);
		menu.handleUIAction(UIAction::NavigateUp);
		menu.handleUIAction(UIAction::NavigateUp);
		std::vector<bool> visibleNodes(7, false);
		for (int scroll = 0; scroll < 12; ++scroll)
		{
			GamepadWorldRuntimeTestAccess::noteVisibleTreeNodes(*tree, visibleNodes);
			touch(GamepadWorldRuntimeTestAccess::treeScrollButton(*tree));
		}
		ok = check(std::all_of(visibleNodes.begin(), visibleNodes.end(), [](bool visited) { return visited; }),
			"touch scrolling can expose every authored node even in the smallest viewport") && ok;
		touch(GamepadWorldRuntimeTestAccess::treeScrollButton(*tree));
		ok = check(GamepadWorldRuntimeTestAccess::treeScroll(*tree) > 0, "touch scrolling exposes nodes outside a compact viewport") && ok;
		menu.handleUIAction(UIAction::PageNext);
		ok = check(GamepadWorldRuntimeTestAccess::treeDetailPage(*tree) == 1, "long skill information remains available on following pages") && ok;
		dispatchPointerEventThroughElementTree(game, AEvent(ET_KEYDOWN, SDL_SCANCODE_PAGEUP, 0, 0, false));
		ok = check(GamepadWorldRuntimeTestAccess::treeDetailPage(*tree) == 0, "PageUp returns to the first conditions page") && ok;
		menu.handleUIAction(UIAction::Cancel);
		ok = check(!tree->visible && !menu.blocksWorldPointerInput()
			&& menu.magicMenu->isControllerFocusActive() && game.player->nextAction == nullptr,
			"closing restores the magic menu focus without releasing a world action") && ok;
		GamepadWorldRuntimeTestAccess::logicalSize({ 800, 600 });
		driver.runFrame();
		driver.runFrame();
		tap(entrance->rect);
		ok = check(tree->visible, "mouse can reopen the skill tree through the actual menu entrance") && ok;
		menu.handleUIAction(UIAction::Cancel);
		touch(entrance->rect);
		ok = check(tree->visible, "touch can open the same magic-menu entrance") && ok;
		menu.clearMenu();
		ok = check(!tree->visible && !menu.blocksWorldInput(), "menu lifecycle closes the tree and restores world input") && ok;
		menu.openSkillTree();
		menu.handleUIAction(UIAction::Confirm);
		const int beforeRoleChange = game.player->skillPoints;
		game.global.data.characterIndex = 2;
		menu.handleUIAction(UIAction::Confirm);
		ok = check(!tree->visible && game.player->skillPoints == beforeRoleChange,
			"changing character between preview and confirm cancels the old purchase") && ok;
		game.global.data.characterIndex = 1;
		const std::string grouped = u8"{\"Groups\":[{\"GroupId\":0,\"GroupName\":\"分支甲\",\"Nodes\":["
			u8"{\"Id\":\"a\",\"SkillFile\":\"player-magic-冰心仙子.ini\"}]},{\"GroupId\":1,\"GroupName\":\"分支乙\",\"Nodes\":["
			u8"{\"Id\":\"b\",\"SkillFile\":\"player-magic-清心咒.ini\"}]}]}";
		write("ini/other/skilltree1.json", grouped);
		ok = check(game.magicManager.loadSkillTree(1) && menu.openSkillTree(), "open an explicit two-group definition") && ok;
		driver.runFrame();
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
		ok = check(GamepadWorldRuntimeTestAccess::selectedTreeNode(*tree) == 1,
			"right shoulder selects the next authored group") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
		GamepadWorldRuntimeTestAccess::resizeTree(*tree, 320, 480);
		ok = check(GamepadWorldRuntimeTestAccess::selectedTreeNode(*tree) == 0
			&& GamepadWorldRuntimeTestAccess::treeLayoutFits(*tree),
			"left shoulder returns to the previous group and compact group controls still fit") && ok;
		game.inEvent = true;
		GamepadWorldRuntimeTestAccess::advanceActorFrame(*tree, 0);
		ok = check(!tree->visible, "a script taking input closes an existing tree before further learning") && ok;
		ok = check(!menu.openSkillTree(), "script-owned input cannot open a learning modal") && ok;
	}
	Config::useQingyuUi = previousTheme;
	File::setUiResourceFallbackRoots({});
	BaseComponent resourceCache;
	resourceCache.tryCleanRes();
	engine->setFontName("");
	GamepadWorldRuntimeTestAccess::logicalSize(previousSize);
	GamepadWorldRuntimeTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	if (initializeTtf) TTF_Quit();
	File::setPlatformStateParentForTests("");
	std::error_code error;
	std::filesystem::remove_all(root, error);
	return ok;
}

bool runPaperInputTests()
{
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Paper Reader Pad");
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& menu = *gameManager.menu;
	auto& input = GamepadWorldRuntimeTestAccess::inputManager();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
	if (!inputScope.isInitialized()) return check(false, "paper input manager initializes");
	auto uiRoot = std::make_shared<HeadlessGamepadUIRoot>(gameManager);
	HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(uiRoot);
	std::uint64_t milliseconds = SDL_GetTicks();
	HeadlessPhysicalInputTest::FrameDriver driver(input, milliseconds,
		[]() { return dispatchPhysicalUIActions(Engine::getInstance()); },
		[&]() { gameManager.controller->processPhysicalInputFrame(); });
	driver.runFrame();
	driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_MISC1);
	menu.openPaper(3, { "First", "Second", "Third" });
	auto paper = menu.paperMenu;
	GamepadWorldRuntimeTestAccess::resizePaper(*paper, 800, 480);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	driver.runFrame();
	driver.runFrame();
	bool ok = check(!GamepadWorldRuntimeTestAccess::canHandleWorldInput(*gameManager.controller),
		"paper reader blocks gameplay without pausing or disabling the world globally");
	menu.openPaper(3, { "Replacement" });
	ok = check(GamepadWorldRuntimeTestAccess::paperText(*paper) == "FirstSecondThird",
		"opening an already visible paper retains its current contents") && ok;
	ok = check(driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
		&& GamepadWorldRuntimeTestAccess::paperPage(*paper) == 1,
		"physical D-pad advances paper through production UI dispatch") && ok;
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 0,
		"physical left trigger turns back without world interaction") && ok;
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 0
		&& gameManager.player->nextAction == nullptr,
		"paper owns input while the world movement stick is held") && ok;
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_LEFTX, 0);
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_RIGHTX, SDL_JOYSTICK_AXIS_MAX);
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 1,
		"physical right stick turns paper through the existing scroll action") && ok;
	driver.runAxisFrame(gamepad, SDL_GAMEPAD_AXIS_RIGHTX, 0);
	driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_EAST);
	ok = check(!paper->visible && gameManager.player->nextAction == nullptr,
		"B closes paper without leaking a world skill") && ok;
	menu.openPaper(3, { "First", "Second", "Third" });
	GamepadWorldRuntimeTestAccess::resizePaper(*paper, 800, 480);
	GamepadWorldRuntimeTestAccess::arrangeChildren(gameManager);
	const Rect next = GamepadWorldRuntimeTestAccess::paperButton(*paper, 1);
	dispatchPointerTapThroughElementTree(gameManager, next.x + 10, next.y + 10);
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 1,
		"mouse click turns the paper page through the actual element tree") && ok;
	const Rect previous = GamepadWorldRuntimeTestAccess::paperButton(*paper, 0);
	constexpr EventTouchID finger = 1861;
	dispatchPointerEventsThroughElementTree(gameManager,
		{ AEvent(ET_FINGERDOWN, finger, previous.x + 10, previous.y + 10, false),
		  AEvent(ET_FINGERUP, finger, previous.x + 10, previous.y + 10, false) });
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 0,
		"touch tap turns back through the actual element tree") && ok;
	dispatchPointerEventsThroughElementTree(gameManager,
		{ AEvent(ET_FINGERDOWN, finger, next.x + 10, next.y + 10, false),
		  AEvent(ET_FINGERCANCEL, finger, next.x + 10, next.y + 10, false),
		  AEvent(ET_FINGERUP, finger, next.x + 10, next.y + 10, false) });
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 0,
		"cancelled paper touch does not turn a page on stale release") && ok;
	dispatchPointerEventThroughElementTree(gameManager, AEvent(ET_KEYDOWN, KEY_RIGHT, 0, 0, false));
	ok = check(GamepadWorldRuntimeTestAccess::paperPage(*paper) == 1,
		"keyboard arrows turn paper without activating lower menus") && ok;
	menu.handleUIAction(UIAction::PageNext);
	menu.handleUIAction(UIAction::PageNext);
	ok = check(paper->visible && GamepadWorldRuntimeTestAccess::paperPage(*paper) == 2,
		"paper page navigation clamps at the last page") && ok;
	menu.handleUIAction(UIAction::Confirm);
	ok = check(!paper->visible && !menu.blocksWorldInput(),
		"confirm on the final page closes the reader and restores world input") && ok;
	std::string body;
	for (int index = 0; index < 160; ++index) body += "完整正文";
	menu.openPaper(3, { "开头<enter><color=Red>红字<color=Black>" + body, "最后一页" });
	for (const Point size : { Point{ 1280, 720 }, Point{ 800, 480 }, Point{ 400, 360 } })
	{
		GamepadWorldRuntimeTestAccess::resizePaper(*paper, size.x, size.y);
		ok = check(GamepadWorldRuntimeTestAccess::paperContentFits(*paper)
			&& GamepadWorldRuntimeTestAccess::paperText(*paper) == "开头红字" + body + "最后一页"
			&& GamepadWorldRuntimeTestAccess::paperPageCount(*paper) > 2,
			"paper reflows complete rich text into readable subpages with touch-sized controls") && ok;
	}
	menu.clearMenu();
	ok = check(!paper->visible && GamepadWorldRuntimeTestAccess::paperPageCount(*paper) == 0,
		"menu lifecycle clears paper contents and input ownership") && ok;
	menu.openPaper(1, { "Only", "Ignored" });
	ok = check(GamepadWorldRuntimeTestAccess::paperText(*paper) == "Only",
		"paper type one reads only its first content argument") && ok;
	GamepadWorldRuntimeTestAccess::resizePaper(*paper, 800, 480);
	const Rect close = GamepadWorldRuntimeTestAccess::paperButton(*paper, 2);
	dispatchPointerEventsThroughElementTree(gameManager,
		{ AEvent(ET_FINGERDOWN, finger, close.x + 10, close.y + 10, false),
		  AEvent(ET_FINGERUP, finger, close.x + 10, close.y + 10, false) });
	ok = check(!paper->visible && !menu.blocksWorldInput() && gameManager.player->nextAction == nullptr,
		"touch close restores input without releasing a world action") && ok;
	menu.openPaper(2, { "missing.png", "another.png" });
	ok = check(GamepadWorldRuntimeTestAccess::paperPageCount(*paper) == 2
		&& GamepadWorldRuntimeTestAccess::paperText(*paper).empty(),
		"paper type two treats filenames as image pages rather than letter text") && ok;
	paper->close();
	menu.openPaper(8, { "Invalid" });
	menu.openPaper(3, {});
	ok = check(!paper->visible && !menu.blocksWorldInput(),
		"invalid or missing paper parameters do not capture world input") && ok;
	return ok;
}

bool runGP03PhysicalLinkTests()
{
	bool ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"GP03 physical-link test started with SDL video initialized");
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad(
		"JXQY GP03 World Actions Pad");
	GamepadWorldFixture fixture;
	auto& gameManager = fixture.gameManager;
	auto& controller = *gameManager.controller;
	auto& player = *gameManager.player;
	auto& goodsManager = gameManager.goodsManager;
	auto& inputManager = GamepadWorldRuntimeTestAccess::inputManager();
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	ok = check(inputScope.isInitialized(),
		"GP03 production physical input manager did not initialize") && ok;
	if (!inputScope.isInitialized())
	{
		return false;
	}
	ok = check(gameManager.magicManager.bottomCount() >= 5,
		"GP03 physical-link fixture lacks five skill slots") && ok;
	ok = check(goodsManager.bottomCount() >= 3,
		"GP03 physical-link fixture lacks three quick-item slots") && ok;
	if (gameManager.magicManager.bottomCount() < 5
		|| goodsManager.bottomCount() < 3)
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	auto updateButton = [&](SDL_GamepadButton button, bool down)
	{
		gamepad.setButton(button, down);
		nowMilliseconds += 10;
		VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	};
	auto updateAxis = [&](SDL_GamepadAxis axis, Sint16 value)
	{
		gamepad.setAxis(axis, value);
		nowMilliseconds += 10;
		VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	};
	auto dispatchFrame = [&]()
	{
		controller.processPhysicalInputFrame();
	};

	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	dispatchFrame();
	// MISC1 is deliberately unmapped: it claims the device without creating a
	// gameplay action that could contaminate the first mapping assertion.
	updateButton(SDL_GAMEPAD_BUTTON_MISC1, true);
	dispatchFrame();
	updateButton(SDL_GAMEPAD_BUTTON_MISC1, false);
	dispatchFrame();
	ok = check(inputManager.activeGamepadID() == gamepad.id(),
		"GP03 virtual gamepad did not claim the production input channel") && ok;

	gamepad.setAxis(SDL_GAMEPAD_AXIS_RIGHTX, SDL_JOYSTICK_AXIS_MAX);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	dispatchFrame();

	player.nextAction = nullptr;
	updateAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
	const GameInput::InputActionState triggerSkillState =
		inputManager.action(GameInput::InputAction::CastSkill1);
	dispatchFrame();
	ok = check(triggerSkillState.pressed
		&& triggerSkillState.sourceDeviceID == gamepad.id()
		&& triggerSkillState.axis.rightStick.x > 0.9f
		&& triggerSkillState.axis.rightTrigger
			>= GameInput::PhysicalInputManager::TriggerPressThreshold
		&& player.nextAction != nullptr
		&& player.nextAction->action == acMagic
		&& player.nextAction->actionParam == 0,
		"RT skill 1 did not preserve its physical source, aim snapshot, or slot")
		&& ok;
	updateAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
	dispatchFrame();

	struct DirectSkillCase
	{
		SDL_GamepadButton button;
		GameInput::InputAction action;
		int skillIndex;
	};
	const std::array<DirectSkillCase, 2> directSkillCases =
	{
		DirectSkillCase{ SDL_GAMEPAD_BUTTON_NORTH,
			GameInput::InputAction::CastSkill2, 1 },
		DirectSkillCase{ SDL_GAMEPAD_BUTTON_EAST,
			GameInput::InputAction::CastSkill3, 2 },
	};
	for (const DirectSkillCase& skillCase : directSkillCases)
	{
		player.nextAction = nullptr;
		updateButton(skillCase.button, true);
		const GameInput::InputActionState actionState =
			inputManager.action(skillCase.action);
		dispatchFrame();
		ok = check(actionState.pressed
			&& actionState.sourceDeviceID == gamepad.id()
			&& actionState.axis.rightStick.x > 0.9f
			&& player.nextAction != nullptr
			&& player.nextAction->action == acMagic
			&& player.nextAction->actionParam == skillCase.skillIndex,
			"direct skill did not preserve its physical source, aim snapshot, or slot "
				+ std::to_string(skillCase.skillIndex)) && ok;
		updateButton(skillCase.button, false);
		dispatchFrame();
	}

	struct ChordSkillCase
	{
		SDL_GamepadButton button;
		GameInput::InputAction action;
		GameInput::InputAction forbiddenAction;
		int skillIndex;
	};
	const std::array<ChordSkillCase, 2> chordSkillCases =
	{
		ChordSkillCase{ SDL_GAMEPAD_BUTTON_SOUTH,
			GameInput::InputAction::CastSkill4,
			GameInput::InputAction::InteractPrimary, 3 },
		ChordSkillCase{ SDL_GAMEPAD_BUTTON_EAST,
			GameInput::InputAction::CastSkill5,
			GameInput::InputAction::CastSkill3, 4 },
	};
	for (const ChordSkillCase& skillCase : chordSkillCases)
	{
		player.nextAction = nullptr;
		updateButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
		dispatchFrame();
		updateButton(skillCase.button, true);
		const GameInput::InputActionState actionState =
			inputManager.action(skillCase.action);
		const bool leakedUnmodifiedAction =
			inputManager.wasActionPressed(skillCase.forbiddenAction)
			|| inputManager.isActionDown(skillCase.forbiddenAction);
		dispatchFrame();
		ok = check(actionState.pressed
			&& actionState.sourceDeviceID == gamepad.id()
			&& actionState.axis.rightStick.x > 0.9f
			&& !leakedUnmodifiedAction
			&& player.nextAction != nullptr
			&& player.nextAction->action == acMagic
			&& player.nextAction->actionParam == skillCase.skillIndex,
			"RB skill chord leaked its base action or selected the wrong slot "
				+ std::to_string(skillCase.skillIndex)) && ok;
		updateButton(skillCase.button, false);
		dispatchFrame();
		updateButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);
		const bool leakedShoulderRelease =
			inputManager.wasActionPressed(
				GameInput::InputAction::InteractAlternate)
			|| inputManager.wasActionPressed(
				GameInput::InputAction::NextPanel);
		dispatchFrame();
		ok = check(!leakedShoulderRelease,
			"RB skill chord leaked a shoulder release alias") && ok;
	}

	gamepad.setAxis(SDL_GAMEPAD_AXIS_RIGHTX, 0);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	dispatchFrame();
	for (int slotIndex = 0; slotIndex < 3; slotIndex++)
	{
		auto& slot = goodsManager.goodsList[
			goodsManager.bottomBegin() + slotIndex];
		slot.clear();
		slot.iniFile = "gp03_invalid_quick_slot_"
			+ std::to_string(slotIndex) + ".ini";
		slot.number = 1;
		// A missing Goods object makes useItem clear only the addressed slot and
		// return before script, sound, or menu-update paths are reachable.
		slot.goods.reset();
	}
	struct QuickItemChordCase
	{
		SDL_GamepadButton button;
		GameInput::InputAction action;
		GameInput::InputAction forbiddenAction;
		int slotIndex;
	};
	const std::array<QuickItemChordCase, 3> quickItemCases =
	{
		QuickItemChordCase{ SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
			GameInput::InputAction::UseQuickItem1,
			GameInput::InputAction::Jump, 0 },
		QuickItemChordCase{ SDL_GAMEPAD_BUTTON_WEST,
			GameInput::InputAction::UseQuickItem2,
			GameInput::InputAction::AttackPrimary, 1 },
		QuickItemChordCase{ SDL_GAMEPAD_BUTTON_NORTH,
			GameInput::InputAction::UseQuickItem3,
			GameInput::InputAction::CastSkill2, 2 },
	};
	for (const QuickItemChordCase& quickItemCase : quickItemCases)
	{
		updateButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
		dispatchFrame();
		updateButton(quickItemCase.button, true);
		const GameInput::InputActionState actionState =
			inputManager.action(quickItemCase.action);
		const bool leakedUnmodifiedAction =
			inputManager.wasActionPressed(quickItemCase.forbiddenAction)
			|| inputManager.isActionDown(quickItemCase.forbiddenAction);
		dispatchFrame();
		bool addressedOnlyExpectedSlots = true;
		for (int slotIndex = 0; slotIndex < 3; slotIndex++)
		{
			const bool slotWasCleared = goodsManager.goodsList[
				goodsManager.bottomBegin() + slotIndex].iniFile.empty();
			addressedOnlyExpectedSlots = addressedOnlyExpectedSlots
				&& slotWasCleared == (slotIndex <= quickItemCase.slotIndex);
		}
		ok = check(actionState.pressed
			&& actionState.sourceDeviceID == gamepad.id()
			&& !leakedUnmodifiedAction
			&& addressedOnlyExpectedSlots
			&& gameManager.scriptTaskList.empty()
			&& !gameManager.inEvent,
			"quick-item chord leaked its base action or addressed the wrong bottom slot "
				+ std::to_string(quickItemCase.slotIndex)) && ok;
		updateButton(quickItemCase.button, false);
		const bool leakedPrimaryRelease =
			inputManager.wasActionPressed(
				GameInput::InputAction::PreviousPanel);
		dispatchFrame();
		updateButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);
		const bool leakedShoulderRelease =
			inputManager.wasActionPressed(
				GameInput::InputAction::InteractAlternate)
			|| inputManager.wasActionPressed(
				GameInput::InputAction::PreviousPanel)
			|| inputManager.wasActionPressed(
				GameInput::InputAction::NextPanel);
		dispatchFrame();
		ok = check(!leakedPrimaryRelease && !leakedShoulderRelease,
			"quick-item chord leaked a shoulder release alias") && ok;
	}

	gamepad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	dispatchFrame();
	player.nextAction = nullptr;
	updateButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
	const bool jumpedBeforeGrace = inputManager.wasActionPressed(
		GameInput::InputAction::Jump);
	dispatchFrame();
	ok = check(!jumpedBeforeGrace,
		"directional jump fired before the shoulder chord grace elapsed") && ok;
	player.nextAction = nullptr;
	nowMilliseconds +=
		GameInput::PhysicalInputManager::ShoulderChordGraceMilliseconds + 1;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	const GameInput::InputActionState jumpState = inputManager.action(
		GameInput::InputAction::Jump);
	dispatchFrame();
	ok = check(jumpState.pressed
		&& jumpState.sourceDeviceID == gamepad.id()
		&& jumpState.axis.leftStick.x > 0.9f
		&& player.nextAction != nullptr
		&& player.nextAction->action == acJump,
		"directional LB jump did not preserve its source, axis, or gameplay action") && ok;
	updateButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false);
	const bool jumpReleaseLeakedPanel = inputManager.wasActionPressed(
		GameInput::InputAction::PreviousPanel);
	dispatchFrame();
	ok = check(!jumpReleaseLeakedPanel,
		"consumed directional jump leaked PreviousPanel on LB release") && ok;
	gamepad.setAxis(SDL_GAMEPAD_AXIS_LEFTX, 0);
	nowMilliseconds += 10;
	VirtualGamepadTest::runFrame(inputManager, nowMilliseconds);
	dispatchFrame();
	ok = check(!inputManager.isActionDown(GameInput::InputAction::Move)
		&& !inputManager.isActionDown(GameInput::InputAction::Jump),
		"directional jump did not return to a neutral action state") && ok;

	player.forceBeginStand();
	updateButton(SDL_GAMEPAD_BUTTON_RIGHT_STICK, true);
	const GameInput::InputActionState firstSitState = inputManager.action(
		GameInput::InputAction::ToggleSit);
	dispatchFrame();
	ok = check(firstSitState.pressed
		&& firstSitState.sourceDeviceID == gamepad.id()
		&& player.isSitting(),
		"R3 did not enter the real player sit state") && ok;
	updateButton(SDL_GAMEPAD_BUTTON_RIGHT_STICK, false);
	const bool sitRepeatedOnRelease = inputManager.wasActionPressed(
		GameInput::InputAction::ToggleSit);
	dispatchFrame();
	ok = check(!sitRepeatedOnRelease && player.isSitting(),
		"R3 release repeated or reversed the sit action") && ok;
	updateButton(SDL_GAMEPAD_BUTTON_RIGHT_STICK, true);
	const GameInput::InputActionState secondSitState = inputManager.action(
		GameInput::InputAction::ToggleSit);
	dispatchFrame();
	ok = check(secondSitState.pressed
		&& secondSitState.sourceDeviceID == gamepad.id()
		&& player.isStanding(),
		"second R3 press did not return the real player to standing") && ok;
	updateButton(SDL_GAMEPAD_BUTTON_RIGHT_STICK, false);
	dispatchFrame();

	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"GP03 physical-link test initialized SDL video") && ok;
	return ok;
}
}

bool runSkillTreeInputRuntimeTests()
{
	try { return runSkillTreeInputTests(); }
	catch (const std::exception& exception)
	{
		std::cerr << "FAILED: skill tree input fixture: " << exception.what() << '\n';
		return false;
	}
}

bool runAttributePointInputRuntimeTests()
{
	try { return runAttributePointInputTests(); }
	catch (const std::exception& error) { std::cerr << "FAILED: attribute allocation input: " << error.what() << '\n'; return false; }
}


bool runAuthoredMapThumbnailTests(const char* suite)
{
    const char* authored=std::getenv("JXQY_TEST_MAP_THUMBNAIL_AUTHORED_COLLECTION");
    if(!authored) return true;
    const bool initializeTtf=TTF_WasInit()==0;
    if(!SDL_Init(0)||(initializeTtf&&!TTF_Init())) return false;
    const auto collection=std::filesystem::u8path(authored),state=makeUniqueTestDirectory("jxqy-map-authored");
    std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();
    const bool oldTheme=Config::useQingyuUi;const Point oldSize=GamepadWorldRuntimeTestAccess::logicalSize();
    auto* engine=Engine::getInstance();const auto font=(collection/"engine/font/font.ttf").u8string();engine->setFontName(font);
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));
    auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!check(renderer!=nullptr,"create authored-map software renderer")) return false;
    auto* previous=GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
    const char* output=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
    const auto artifacts=output?std::filesystem::u8path(output)/(std::string("map-")+suite):std::filesystem::path();
    std::ofstream metrics;if(output) {std::filesystem::create_directories(artifacts);metrics.open(artifacts/"map-runtime.tsv");}
    bool ok=true;int groups=0,frames=0;
    const auto expect=[&](bool value,const std::string& message)
    {if(!value) std::cerr<<"FAILED authored map: "<<message<<std::endl;ok=value&&ok;return value;};
    const auto rectangle=[](const Rect& value) {return std::to_string(value.x)+","+std::to_string(value.y)+","+std::to_string(value.w)+","+std::to_string(value.h);};
    std::ifstream matrix(collection/"map-thumbnail-matrix.tsv",std::ios::binary);std::string line;
    while(std::getline(matrix,line))
    {
        std::istringstream fields(line);std::vector<std::string> values;std::string value;
        while(std::getline(fields,value,'\t')) values.push_back(value);
        if(!expect(values.size()==10,"matrix has ten fields")) continue;
        const auto pack=std::filesystem::u8path(values[0]),roots=std::filesystem::u8path(values[1]);
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string data((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest identity;identity.loadFromBuffer(data.data(),static_cast<int>(data.size()));
        const auto resolved=RuntimeResource::resolveExactResourceSelection(roots,identity.id);
        if(!expect(resolved.succeeded(),values[2]+" resolves exact production collection")) continue;
        const auto& selection=resolved.selection;std::vector<std::string> ui,content;
        if(selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if(!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setAssetsCollectionRoot(roots.u8string());
        File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        Config::useQingyuUi=values[3]=="qingyu";BaseComponent().tryCleanRes();GamepadWorldRuntimeTestAccess::logicalSize({640,480});
        {
            GameManager game;game.global.applyResourceManifestFeatures(selection.activeManifest);game.global.loadUiSettings();
            game.goodsManager.configureLayout();game.magicManager.configureLayout();game.menu->init();game.global.data.canInput=true;
            auto menu=game.menu->mapThumbnailMenu;
            if(!expect(menu!=nullptr,values[2]+" actual MenuController owns map")) continue;
            expect(!menu->visible,values[2]+" map is hidden by default");
            const std::string layout=game.global.feature.qingyuUi?"qingyu":game.global.feature.mapThumbnailLayout==mtlpYycs?"yycs-derived":game.global.feature.mapThumbnailLayout==mtlpXjxqy?"xjxqy-expanded":"configured";
            expect(layout==values[4],values[2]+" final runtime feature equals editor layout");
            const auto createMap=[&](bool withTexture)
            {
                auto map=std::make_shared<Map>();map->data=std::make_shared<MapData>();map->data->head.width=7;map->data->head.height=7;
                map->data->tile.assign(7,std::vector<MapTile>(7));map->createDataMap();
                if(withTexture)
                {
                    map->mapMpc=std::make_shared<MapMpc>();std::vector<uint8_t> pixels(256*256*4);
                    for(std::size_t i=0;i<pixels.size();i+=4) {pixels[i]=180;pixels[i+1]=90;pixels[i+2]=45;pixels[i+3]=255;}
                    map->mapMpc->mpc[0].img=IMP::createIMPImageFromImage(engine->createImageFromPixelData(pixels.data(),256,256));
                    for(auto& row:map->data->tile) for(auto& tile:row) tile.layer[0].mpc=1;
                    map->generateThumbnail();
                }
                return map;
            };
            game.map=createMap(true);const auto cached=game.map->getThumbnailImage();expect(cached!=nullptr,"synthetic map uses real thumbnail generation once");
            game.player->setPosition({3,3});game.player->canRun=true;game.player->thew=100;game.player->info.thewMax=100;
            auto movement=std::make_shared<IMPImage>();movement->directions=8;movement->interval=16;movement->frame.resize(8);
            game.player->res.walk.imagePackage=movement;game.player->res.run.imagePackage=movement;
            auto npc=std::make_shared<NPC>();npc->setPosition({1,2});npc->relation=nrHostile;game.npcManager->addNPC(npc);
            game.menu->setMapThumbnailVisible(true);GamepadWorldRuntimeTestAccess::mapAction(*menu,UIAction::NavigateRight);
            std::istringstream expectedRows(values[9]);int sizeIndex=0;
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
            {
                const auto cursor=GamepadWorldRuntimeTestAccess::mapNormalizedCursor(*menu);
                GamepadWorldRuntimeTestAccess::logicalSize(viewport);GamepadWorldRuntimeTestAccess::resizeMap(*menu,viewport);
                const auto afterCursor=GamepadWorldRuntimeTestAccess::mapNormalizedCursor(*menu);
                expect(cursor==afterCursor,values[2]+" same-instance resize preserves normalized cursor");
                auto thumbnail=menu->getComponentByName<ImageContainer>("thumbnailContainer");auto close=menu->getComponentByName<Button>("closeButton");auto name=menu->getComponentByName<Label>("mapNameLabel");
                if(!expect(thumbnail&&close,values[2]+" real authored roles reload")) continue;
                std::string expectedRow;std::getline(expectedRows,expectedRow,';');std::replace(expectedRow.begin(),expectedRow.end(),',',' ');
                std::istringstream numbers(expectedRow);Rect expectedPanel{},expectedThumb{},expectedClose{};
                numbers>>expectedPanel.x>>expectedPanel.y>>expectedPanel.w>>expectedPanel.h>>expectedThumb.x>>expectedThumb.y>>expectedThumb.w>>expectedThumb.h>>expectedClose.x>>expectedClose.y>>expectedClose.w>>expectedClose.h;
                expect(rectangle(menu->rect)==rectangle(expectedPanel),values[2]+" window "+rectangle(menu->rect)+" expected "+rectangle(expectedPanel));
                expect(rectangle(thumbnail->rect)==rectangle(expectedThumb),values[2]+" thumbnail "+rectangle(thumbnail->rect)+" expected "+rectangle(expectedThumb));
                expect(rectangle(close->rect)==rectangle(expectedClose),values[2]+" close "+rectangle(close->rect)+" expected "+rectangle(expectedClose));
                expect(!name||!name->visible,values[2]+" runtime hides configured map name");
                if(auto flat=std::dynamic_pointer_cast<FlatTextButton>(close))
                {
                    const auto color=flat->getStyle().normal.background;
                    expect(flat->getFontSize()==20&&color.red==20&&color.green==60&&color.blue==100&&color.alpha==180,
                        "Qingyu close button consumes editor-saved font and background style");
                }
                bool exact=false;
                for(const auto& definition:menu->getComponentDefinitions()) if(definition.name==values[6])
                {
                    std::error_code error;exact=definition.file==values[7]&&std::filesystem::equivalent(pack/std::filesystem::u8path(values[7]),std::filesystem::u8path(File::getAssetsName(values[7])),error)&&!error;
                }
                expect(exact,values[2]+" consumes exact editor-saved physical component");
                expect(thumbnail->impImage==cached&&game.map->getThumbnailImage()==cached,values[2]+" resize and opening reuse prepared map image");
                expect(menu->impImage!=nullptr,values[2]+" published window media is loaded");
                menu->deactivateControllerFocus();
                const auto render=[&](const char* mode)
                {
                    engine->renderClear(11,17,23,255);GamepadWorldRuntimeTestAccess::drawMenu(*menu);
                    SDL_Rect capture{0,0,viewport.x,viewport.y};auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,&capture));
                    if(!expect(pixels!=nullptr,"read real map subtree pixels")) return;
                    const Point player=GamepadWorldRuntimeTestAccess::mapTilePixel(*menu,{3,3}),enemy=GamepadWorldRuntimeTestAccess::mapTilePixel(*menu,{1,2});
                    Uint8 r=0,g=0,b=0,a=0;SDL_ReadSurfacePixel(pixels.get(),player.x,player.y,&r,&g,&b,&a);
                    expect(g>180&&r<80&&b<80,values[2]+" "+mode+" real player marker is green");
                    SDL_ReadSurfacePixel(pixels.get(),enemy.x,enemy.y,&r,&g,&b,&a);
                    expect(r>180&&g<80&&b<80,values[2]+" "+mode+" real hostile marker is red");
                    int painted=0;for(int y=0;y<viewport.y;y+=5) for(int x=0;x<viewport.x;x+=5)
                    {SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a);if(r!=11||g!=17||b!=23) ++painted;}
                    expect(painted>100,values[2]+" published media contributes real software pixels");
                    if(output) expect(IMG_SavePNG(pixels.get(),(artifacts/(values[2]+"-"+std::to_string(viewport.x)+"-"+mode+".png")).u8string().c_str()),"write bounded map software frame");
                    ++frames;
                };
                render("map");
                auto preparedMap=game.map;game.map=createMap(false);GamepadWorldRuntimeTestAccess::updateMap(*menu);
                expect(!thumbnail->impImage&&!game.map->getThumbnailImage(),"map replacement without image clears old map texture");render("no-map");
                GamepadWorldRuntimeTestAccess::updateMap(*menu);expect(!game.map->getThumbnailImage(),"menu updates do not retry map generation");
                game.map=preparedMap;GamepadWorldRuntimeTestAccess::updateMap(*menu);
                const Rect bounds=thumbnail->rect;Point tile{};
                // The exact diamond vertex uses Map::getMousePosition's existing next-row edge rule.
                expect(GamepadWorldRuntimeTestAccess::mapPixelTile(*menu,{bounds.x,bounds.y},tile)&&tile.x==0&&tile.y==2,"top-left endpoint preserves diamond-edge tile selection");
                expect(GamepadWorldRuntimeTestAccess::mapPixelTile(*menu,{bounds.x+bounds.w-1,bounds.y+bounds.h-1},tile)&&tile.x==6&&tile.y==6,"bottom-right endpoint clamps to final tile");
                expect(!GamepadWorldRuntimeTestAccess::mapPixelTile(*menu,{bounds.x-1,bounds.y},tile),"outside thumbnail is not a map input");
                const Point click=GamepadWorldRuntimeTestAccess::mapTileCenterPixel(*menu,{4,4});
                Point mapped{};GamepadWorldRuntimeTestAccess::mapPixelTile(*menu,click,mapped);
                expect(mapped.x==4&&mapped.y==4,"interior tile-center input maps to its expected tile");
                const auto queued=[&](NPCActionType action)
                {return game.player->nextAction&&game.player->nextAction->action==action&&game.player->nextAction->dest.x==4&&game.player->nextAction->dest.y==4;};
                game.player->nextAction=nullptr;dispatchPointerTapThroughElementTree(*menu,click.x,click.y);
                expect(queued(acRun),values[2]+" authored hit rectangle consumes mouse press/release and queues run");
                game.player->nextAction=nullptr;dispatchPointerEventsThroughElementTree(*menu,{AEvent(ET_FINGERDOWN,17,click.x,click.y,false),AEvent(ET_FINGERUP,17,click.x,click.y,false)});
                expect(queued(acRun),values[2]+" authored touch hit queues run");
                menu->activateControllerFocus(ControllerFocusTarget::Default);GamepadWorldRuntimeTestAccess::setMapCursorPixel(*menu,click);
                game.player->nextAction=nullptr;GamepadWorldRuntimeTestAccess::mapAction(*menu,UIAction::Confirm);expect(queued(acWalk),"authored Confirm keeps walking semantic");
                game.player->nextAction=nullptr;GamepadWorldRuntimeTestAccess::mapAction(*menu,UIAction::Secondary);expect(queued(acRun),"authored Secondary keeps running semantic");
                game.player->nextAction=nullptr;game.inEvent=true;dispatchPointerTapThroughElementTree(*menu,click.x,click.y);expect(!game.player->nextAction,"story event blocks authored pointer world travel");game.inEvent=false;
                game.setGameplayPaused(true);GamepadWorldRuntimeTestAccess::mapAction(*menu,UIAction::Confirm);expect(!game.player->nextAction,"pause blocks authored Confirm world travel");game.setGameplayPaused(false);
                dispatchPointerTapThroughElementTree(*menu,close->rect.x+close->rect.w/2,close->rect.y+close->rect.h/2);
                expect(!menu->visible,values[2]+" real close-button pointer hit closes map");
                game.menu->setMapThumbnailVisible(true);GamepadWorldRuntimeTestAccess::mapAction(*menu,UIAction::Cancel);expect(!menu->visible,"authored semantic Cancel closes map");
                game.menu->setMapThumbnailVisible(true);expect(game.map->getThumbnailImage()==cached,"reopening keeps prepared image ownership");
                if(metrics) metrics<<values[2]<<'\t'<<values[3]<<'\t'<<layout<<'\t'<<viewport.x<<'x'<<viewport.y<<'\t'<<rectangle(menu->rect)<<'\t'<<rectangle(thumbnail->rect)<<'\t'<<rectangle(close->rect)<<'\t'<<values[7]<<'\n';
                ++sizeIndex;
            }
            game.npcManager->removeNPCOnlyFromList(npc);
        }
        ++groups;
    }
    expect(groups==7&&frames==42,"seven editor products, three same-instance viewports, with/without map frames");
    BaseComponent().tryCleanRes();GamepadWorldRuntimeTestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);
    GamepadWorldRuntimeTestAccess::logicalSize(oldSize);engine->setFontName(font);
    File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);File::setSharedApplicationRootForTests("");
    File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});Config::useQingyuUi=oldTheme;
    std::filesystem::remove_all(state);if(initializeTtf) TTF_Quit();
    std::cout<<"AuthoredMap "<<suite<<" groups="<<groups<<" softwareFrames="<<frames<<" passed="<<ok<<std::endl;
    return ok;
}

bool runAuthoredJoystickTests(const char* suite)
{
    const char* input=std::getenv("JXQY_TEST_JOYSTICK_AUTHORED_COLLECTION");if(!input)return true;
    const bool lifecycle=std::string(suite)=="lifecycle";
    const auto collection=std::filesystem::u8path(input),state=makeUniqueTestDirectory("jxqy-joystick-authored");std::filesystem::create_directories(state);
    const bool initializeTtf=TTF_WasInit()==0;if(!SDL_Init(0)||(initializeTtf&&!TTF_Init()))return false;
    auto* engine=Engine::getInstance();const auto font=(collection/"engine/font/font.ttf").u8string();engine->setFontName(font);
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();const bool oldTheme=Config::useQingyuUi;
    const Point oldSize=GamepadWorldRuntimeTestAccess::logicalSize();
    auto surface=make_shared_surface(SDL_CreateSurface(1280,800,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer)return false;auto* previous=GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
    const char* output=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");const auto artifacts=output?std::filesystem::u8path(output)/(std::string("joystick-")+suite):std::filesystem::path();
    std::ofstream metrics;if(output){std::filesystem::create_directories(artifacts);metrics.open(artifacts/"joystick-runtime.tsv");}
    bool ok=true;int groups=0,frames=0;
    const auto expect=[&](bool condition,const std::string& message){if(!condition)std::cerr<<"FAILED U3-C1: "<<message<<std::endl;ok=condition&&ok;return condition;};
    const auto capture=[&](){return make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));};
    const auto equal=[](const _shared_surface& a,const _shared_surface& b)
    {
        if(!a||!b||a->w!=b->w||a->h!=b->h||a->format!=b->format)return false;
        for(int y=0;y<a->h;++y)if(std::memcmp(static_cast<const char*>(a->pixels)+y*a->pitch,static_cast<const char*>(b->pixels)+y*b->pitch,a->w*SDL_BYTESPERPIXEL(a->format)))return false;
        return true;
    };
    std::ifstream matrix(collection/"joystick-matrix.tsv",std::ios::binary);std::string row;
    while(std::getline(matrix,row))
    {
        std::istringstream columns(row);std::vector<std::string> values;std::string value;while(std::getline(columns,value,'\t'))values.push_back(value);
        if(!expect(values.size()==9,"production matrix has nine fields"))continue;
        if(lifecycle&&values[2]!="common"&&values[2]!="non-square")continue;
        const auto pack=std::filesystem::u8path(values[0]);std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(text.data(),static_cast<int>(text.size()));const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!expect(resolved.succeeded(),"resolve real authored joystick package"))continue;
        const auto& selection=resolved.selection;std::vector<std::string> ui,content;
        if(selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());for(const auto& root:selection.orderedUiFallbackRoots)ui.push_back(root.u8string());if(!selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedContentRoots)content.push_back(root.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setAssetsCollectionRoot(collection.u8string());File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        Config::useQingyuUi=values[3]=="qingyu";BaseComponent().tryCleanRes();GamepadWorldRuntimeTestAccess::logicalSize({640,480});
        std::weak_ptr<JoystickPanel> releasedPanel;
        std::weak_ptr<Joystick> releasedJoystick;
        {
            GamepadWorldFixture fixture;auto& game=fixture.gameManager;
            game.global.applyResourceManifestFeatures(selection.activeManifest);game.global.loadUiSettings();game.goodsManager.configureLayout();game.magicManager.configureLayout();game.menu->init();
            game.controller->init();auto& controller=*game.controller;auto panel=controller.joystickPanel;auto joystick=panel?panel->joystick:nullptr;
            if(!expect(panel&&joystick,"actual GameController constructs JoystickPanel and its fixed Joystick"))continue;
#if !defined(__ANDROID__) && !defined(__IOS__) && !defined(__MOBILE__)
            expect(!panel->visible,"desktop starts with touch controls hidden independently of the layout page");
#endif
            controller.setTouchControlsVisible(true);if(controller.skillPanel)controller.skillPanel->visible=false;controller.setRunning(true);
            GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
            controller.synchronizeInputLifecycle();GamepadWorldRuntimeTestAccess::joystickFrame(controller);
            std::error_code error;expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(values[4])),std::filesystem::u8path(values[5]),error)&&!error,"runtime selects the exact editor-generated aggregate");
            for(const auto& reference:{values[6],values[7]})
                expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(reference)),pack/std::filesystem::u8path(reference),error)&&!error,"window and Joystick resolve their own exact local files");
            std::unique_ptr<char[]> data;const int length=File::readFile(values[7],data);INIReader ini(data);
            expect(length>0&&ini.GetInteger("Init","Range",50)==150,"saved independent Range is read from the actual component reference");
            bool reference=false;for(const auto& c:panel->getComponentDefinitions())if(c.name=="joystick")reference=c.file==values[7];
            expect(reference,"real component definition retains the editor's private reference");
            const auto baseName=ini.Get("Init","BaseImage",""),thumbName=ini.Get("Init","ThumbImage",""),legacyName=ini.Get("Init","Image","");
            const bool twoImages=!baseName.empty()||!thumbName.empty();
            auto sourceBase=IMP::createIMPImage(twoImages?baseName:legacyName),sourceThumb=IMP::createIMPImage(twoImages?thumbName:legacyName);
            auto expectedBase=IMP::loadImage(sourceBase,0),expectedThumb=IMP::loadImage(sourceThumb,twoImages?0:1);
            if(values[2]=="missing-thumb")expect(!expectedThumb&&expectedBase,"one missing member stays in two-image mode without Image fallback");
            else if(values[2]=="invalid-base")expect(!expectedBase&&expectedThumb,"invalid selected base never falls back to legacy Image");
            else expect(expectedBase&&expectedThumb,"real media provides both selected drawing frames");
            std::istringstream rectangles(values[8]);int view=0;
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540},Point{480,800}})
            {
                controller.cancelTouchControlInput();
                const auto previousJoystick=joystick;
                GamepadWorldRuntimeTestAccess::logicalSize(viewport);
                GamepadWorldRuntimeTestAccess::resizeControls(controller,viewport.x,viewport.y);
                expect(panel==controller.joystickPanel&&panel->joystick&&panel->joystick!=previousJoystick,
                    "the same host reloads its configuration and replaces the child on resize");
                joystick=panel->joystick;
                if(!joystick)continue;
                GamepadWorldRuntimeTestAccess::arrangeChildren(controller);
                std::string rectText;std::getline(rectangles,rectText,';');std::replace(rectText.begin(),rectText.end(),',',' ');std::istringstream numbers(rectText);Rect parent{},bounds{};
                numbers>>parent.x>>parent.y>>parent.w>>parent.h>>bounds.x>>bounds.y>>bounds.w>>bounds.h;
                expect(panel->rect.x==parent.x&&panel->rect.y==parent.y&&panel->rect.w==parent.w&&panel->rect.h==parent.h&&joystick->rect.x==bounds.x&&joystick->rect.y==bounds.y&&joystick->rect.w==bounds.w&&joystick->rect.h==bounds.h,"actual parent anchor and child-relative geometry match editor export after resize");
                expect(joystick->stretch,"Joystick keeps constructor stretch=true, ignoring a resource Stretch field");
                const Point center{bounds.x+bounds.w/2,bounds.y+bounds.h/2};
                expect(joystick->findPointerHitTargetInTree(center.x,center.y)==joystick.get()&&joystick->findPointerHitTargetInTree(bounds.x+1,bounds.y+1)==nullptr,"real hit test accepts center and rejects a rectangular corner outside Range circle");
                expect(joystick->findPointerHitTargetInTree(center.x+75,center.y)==joystick.get()&&joystick->findPointerHitTargetInTree(center.x+76,center.y)==nullptr,"Range diameter150 gives the original circular boundary without resizing the component");
                const auto draw=[&](int state,Point contact)
                {
                    engine->renderClear(9,17,25,255);GamepadWorldRuntimeTestAccess::drawMenu(*panel);const auto actual=capture();
                    engine->renderClear(9,17,25,255);if(expectedBase)engine->drawImage(expectedBase,nullptr,&bounds);
                    if(state&&expectedThumb){int w=0,h=0;engine->getImageSize(expectedThumb,w,h);engine->drawImage(expectedThumb,contact.x-w/2,contact.y-h/2);}
                    const bool pixels=equal(actual,capture());expect(pixels,values[2]+" viewport="+std::to_string(viewport.x)+" state="+std::to_string(state)+" real drawing matches stretched base/native thumb/frame selection");
                    if(metrics)metrics<<values[2]<<'\t'<<values[3]<<'\t'<<values[5]<<'\t'<<viewport.x<<','<<viewport.y<<'\t'<<state<<'\t'<<bounds.x<<','<<bounds.y<<','<<bounds.w<<','<<bounds.h<<'\t'<<pixels<<'\n';
                    if(output&&(state==0||state==2||!pixels))expect(SDL_SavePNG(actual.get(),(artifacts/(values[2]+"-"+std::to_string(view)+"-"+std::to_string(state)+".png")).u8string().c_str()),"save representative/failed actual software frame");
                    ++frames;
                };
                draw(0,center);
                if(lifecycle)
                {
                    releasedPanel=panel;releasedJoystick=joystick;
                    ++view;
                    continue;
                }
                for(const bool touch:{false,true})
                {
                    const EventTouchID id=touch?9287:TOUCH_MOUSEID;
                    const auto send=[&](AEvent event)
                    {
                        if(!touch&&event.eventType!=ET_MOUSEMOTION)engine->pushEvent(AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,event.eventX,event.eventY,false));
                        engine->pushEvent(event);GamepadWorldRuntimeTestAccess::dispatchElementEvents(controller);GamepadWorldRuntimeTestAccess::joystickFrame(controller);
                    };
                    const auto down=touch?ET_FINGERDOWN:ET_MOUSEDOWN,move=touch?ET_FINGERMOTION:ET_MOUSEMOTION,up=touch?ET_FINGERUP:ET_MOUSEUP;
                    const auto code=touch?id:MBC_MOUSE_LEFT;
                    send(AEvent(down,code,center.x,center.y,false));expect(joystick->hasPointerDownInTree(id)&&!joystick->isWalking()&&!joystick->isRunning(),"press reaches real center capture without movement");if(touch)draw(1,center);
                    send(AEvent(move,id,center.x+15,center.y,false));expect(joystick->isWalking()&&!joystick->isRunning()&&!joystick->getDirectionList().empty()&&joystick->getDirectionList()[0]==6,"real Range rules produce a rightward walk");
                    send(AEvent(move,id,center.x+50,center.y,false));expect(joystick->isRunning()&&!joystick->getDirectionList().empty()&&joystick->getDirectionList()[0]==6,"real Range rules produce a rightward run");if(touch)draw(2,{center.x+50,center.y});
                    const Point outside{bounds.x+bounds.w+40,center.y};send(AEvent(move,id,outside.x,outside.y,false));expect(joystick->hasPointerDownInTree(id)&&joystick->isRunning(),"leaving the circle retains existing pointer capture");if(touch)draw(3,outside);
                    send(AEvent(up,code,outside.x,outside.y,false));expect(!joystick->hasPointerDownInTree(id)&&!joystick->isRunning()&&!joystick->isWalking()&&joystick->getDirectionList().empty(),"release clears movement and capture");
                    send(AEvent(down,code,center.x,center.y,false));controller.cancelTouchControlInput();expect(joystick->getDirectionList().empty()&&!joystick->hasPointerDownInTree(id),"real host cancel clears contact state");
                    send(AEvent(down,code,center.x,center.y,false));controller.setTouchControlsVisible(false);controller.setTouchControlsVisible(true);if(controller.skillPanel)controller.skillPanel->visible=false;
                    expect(joystick->getDirectionList().empty()&&!joystick->hasPointerDownInTree(id),"hide/show never leaves old motion or capture");
                }
                ++view;
            }
        }
        if(lifecycle)expect(releasedPanel.expired()&&releasedJoystick.expired(),"destroying the host releases the reconstructed panel and Joystick");
        ++groups;
    }
    expect(lifecycle?(groups==2&&frames==8):(groups==6&&frames==96),
        lifecycle?"two representative hosts cover creation, four rebuild sizes and release":"six production products cover four same-host logical viewports and four drawing states");
    std::cout<<"JOYSTICK_AUTHORED suite="<<suite<<" groups="<<groups<<" frames="<<frames<<" result="<<ok<<std::endl;
    GamepadWorldRuntimeTestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadWorldRuntimeTestAccess::logicalSize(oldSize);
    File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});Config::useQingyuUi=oldTheme;
    engine->setFontName(font);std::filesystem::remove_all(state);if(initializeTtf)TTF_Quit();return ok;
}

bool runAuthoredSkillsTests(const char* suite)
{
    const char* input=std::getenv("JXQY_TEST_SKILLS_AUTHORED_COLLECTION");if(!input)return true;
    const bool lifecycle=std::string(suite)=="lifecycle";
    const auto collection=std::filesystem::u8path(input),state=makeUniqueTestDirectory("jxqy-skills-authored");std::filesystem::create_directories(state);
    const bool initializeTtf=TTF_WasInit()==0;if(!SDL_Init(0)||(initializeTtf&&!TTF_Init()))return false;
    auto* engine=Engine::getInstance();engine->setFontName((collection/"engine/font/font.ttf").u8string());
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();const bool oldTheme=Config::useQingyuUi;const auto oldSize=GamepadWorldRuntimeTestAccess::logicalSize();
    auto surface=make_shared_surface(SDL_CreateSurface(1280,800,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer)return false;auto* previous=GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
    const char* output=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");const auto artifacts=output?std::filesystem::u8path(output)/(std::string("skills-")+suite):std::filesystem::path();
    std::ofstream metrics;if(output){std::filesystem::create_directories(artifacts);metrics.open(artifacts/"skills-runtime.tsv");}
    bool ok=true;int groups=0,views=0,frames=0,actions=0;EventTouchID nextContact=6372;
    const auto pixel=[](const _shared_surface& pixels,int x,int y,Uint8 red,Uint8 green,Uint8 blue)
    {
        Uint8 r=0,g=0,b=0,a=0;return pixels&&SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)&&r==red&&g==green&&b==blue&&a==255;
    };
    const auto expect=[&](bool value,const std::string& message){if(!value)std::cerr<<"FAILED U3-C2: "<<message<<std::endl;ok=value&&ok;return value;};
    const auto capture=[&](){return make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));};
    const auto equal=[](const _shared_surface& a,const _shared_surface& b)
    {
        if(!a||!b||a->w!=b->w||a->h!=b->h||a->format!=b->format)return false;
        for(int y=0;y<a->h;++y)if(std::memcmp(static_cast<const char*>(a->pixels)+y*a->pitch,static_cast<const char*>(b->pixels)+y*b->pitch,a->w*SDL_BYTESPERPIXEL(a->format)))return false;
        return true;
    };
    const auto draw=[&](Element& element,const std::string& name)
    {
        engine->renderClear(237,239,241,255);GamepadWorldRuntimeTestAccess::drawMenu(element);auto pixels=capture();++frames;
        if(output)expect(SDL_SavePNG(pixels.get(),(artifacts/(name+".png")).u8string().c_str()),"save actual software frame");return pixels;
    };
    std::ifstream matrix(collection/"skills-matrix.tsv",std::ios::binary);std::string row;
    while(std::getline(matrix,row))
    {
        std::istringstream columns(row);std::vector<std::string> values;std::string value;while(std::getline(columns,value,'\t'))values.push_back(value);
        if(!expect(values.size()==9,"authored matrix has nine fields"))continue;
        const auto pack=std::filesystem::u8path(values[0]);std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(text.data(),static_cast<int>(text.size()));const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!expect(resolved.succeeded(),"resolve production-authored skills package"))continue;const auto& selection=resolved.selection;
        std::vector<std::string> ui,content;if(selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());for(const auto& p:selection.orderedUiFallbackRoots)ui.push_back(p.u8string());if(!selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());for(const auto& p:selection.orderedContentRoots)content.push_back(p.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setAssetsCollectionRoot(collection.u8string());File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        Config::useQingyuUi=values[3]=="qingyu";BaseComponent().tryCleanRes();GamepadWorldRuntimeTestAccess::logicalSize({640,480});
        std::vector<std::array<std::string,3>> references;std::istringstream refs(values[7]);std::string reference;
        while(std::getline(refs,reference,'|')){std::istringstream parts(reference);std::array<std::string,3> item;for(auto& part:item)std::getline(parts,part,'~');references.push_back(item);}
        if(!expect(references.size()==13,"matrix contains twelve aggregate controls and the fixed minimap"))continue;
        std::weak_ptr<SkillsPanel> released;
        {
            GamepadWorldFixture fixture;auto& game=fixture.gameManager;game.global.applyResourceManifestFeatures(selection.activeManifest);game.global.loadUiSettings();game.goodsManager.configureLayout();game.magicManager.configureLayout();game.menu->init();game.controller->init();
            auto& controller=*game.controller;const auto* originalController=&controller;game.setRunning(true);controller.setRunning(true);game.camera->position=game.player->getPosition();
            std::istringstream rectangleRows(values[8]);int view=0;
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540},Point{480,800}})
            {
                std::string rectangleText;std::getline(rectangleRows,rectangleText,';');if(lifecycle&&view!=0&&view!=3){++view;continue;}
                controller.cancelTouchControlInput();GamepadWorldRuntimeTestAccess::logicalSize(viewport);GamepadWorldRuntimeTestAccess::resizeControls(game,viewport.x,viewport.y);
                auto panel=controller.skillPanel;released=panel;
                if(!expect(&controller==originalController&&panel&&panel->minimapButton,"same controller host reconstructs the real panel and extra minimap through GameManager resize"))continue;
                controller.setTouchControlsVisible(true);if(controller.joystickPanel)controller.joystickPanel->visible=false;GamepadWorldRuntimeTestAccess::arrangeChildren(controller);controller.synchronizeInputLifecycle();
                std::replace(rectangleText.begin(),rectangleText.end(),',',' ');std::istringstream numbers(rectangleText);Rect parent{};numbers>>parent.x>>parent.y>>parent.w>>parent.h;
                expect(panel->rect.x==parent.x&&panel->rect.y==parent.y&&panel->rect.w==parent.w&&panel->rect.h==parent.h,"parent transform matches the authored viewport result");
                expect(panel->getComponentDefinitions().size()==12,"runtime aggregate still has exactly twelve controls");
                std::error_code error;expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(values[4])),std::filesystem::u8path(values[5]),error)&&!error,"runtime selects the exact saved original or Qingyu entry");
                expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(values[6])),pack/std::filesystem::u8path(values[6]),error)&&!error,"runtime selects the saved local window");
                std::map<std::string,std::shared_ptr<Button>> buttons;
                for(const auto& item:references)
                {
                    Rect bounds{};numbers>>bounds.x>>bounds.y>>bounds.w>>bounds.h;
                    std::shared_ptr<Button> button=item[0]=="minimapButton"?panel->minimapButton:panel->getComponentByName<Button>(item[0]);buttons[item[0]]=button;
                    if(!expect(button!=nullptr,"runtime constructs "+item[0]))continue;
                    expect(button->rect.x==bounds.x&&button->rect.y==bounds.y&&button->rect.w==bounds.w&&button->rect.h==bounds.h,"saved parent-relative bounds: "+item[0]);
                    expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(item[2])),pack/std::filesystem::u8path(item[2]),error)&&!error,"saved component/fixed original minimap source: "+item[0]);
                    if(metrics)metrics<<values[2]<<'\t'<<viewport.x<<','<<viewport.y<<'\t'<<item[0]<<'\t'<<item[2]<<'\t'<<bounds.x<<','<<bounds.y<<','<<bounds.w<<','<<bounds.h<<'\n';
                }
                for(int i=0;i<5;++i)expect(game.menu->bottomMenu&&panel->skillBtn[i]&&panel->skillBtn[i]->drawItem==game.menu->bottomMenu->magicItem[i],"five drawItem bindings survive the full production resize path");
                if(lifecycle){draw(*panel,values[2]+"-lifecycle-"+std::to_string(view));++views;++view;continue;}
                for(int i=0;i<5;++i)if(panel->skillBtn[i]->drawItem){panel->skillBtn[i]->drawItem->impImage=nullptr;panel->skillBtn[i]->drawItem->cooldownFraction=0;panel->skillBtn[i]->drawItem->setStr("");}
                const auto key=values[2]+"-"+std::to_string(view);
                for(const auto& role:{std::string("attackBtn"),std::string("sitBtn"),std::string("skillBtn1"),std::string("minimapButton")})
                {
                    auto button=buttons.at(role);const auto actual=draw(*button,key+"-"+role);
                    std::string file;for(const auto& item:references)if(item[0]==role)file=item[2];std::unique_ptr<char[]> data;File::readFile(file,data);INIReader ini(data);
                    auto image=ini.Get("Init","Image","");if(image.empty())image=ini.Get("Init","Bitmap","");auto package=IMP::createIMPImage(image);
                    _shared_image background;for(int index:ini.GetBoolean("Init","Animate",false)?std::initializer_list<int>{0}:std::initializer_list<int>{int(ini.GetInteger("Init","Up",0)),convert::lowerCase(ini.Get("Init","Kind",""))=="trackbtn"?int(ini.GetInteger("Init","Track",1)):-1,int(ini.GetInteger("Init","Down",1))})if(index>=0){background=IMP::loadImage(package,index);if(background)break;}
                    engine->renderClear(237,239,241,255);if(background){if(button->stretch)engine->drawImage(background,nullptr,&button->rect);else engine->drawImage(background,button->rect.x,button->rect.y);}
                    const auto icon=ini.Get("Init","Icon","");auto iconPath=ini.Get("Init","IconImage","");
                    if(iconPath.empty()&&!icon.empty()){auto name=convert::lowerCase(icon);if(name=="minimap")name="map";iconPath=icon.find_first_of("/\\.")!=std::string::npos?icon:"image/ui/mobile/icon_"+name+".png";}
                    auto iconImage=IMP::loadImage(IMP::createIMPImage(iconPath),0);
                    if(iconImage)engine->drawImage(iconImage,nullptr,&button->rect);
                    else
                    {
                        const auto label=ini.Get("Init","Text","");auto textImage=engine->createText(label,int(std::round(ini.GetInteger("Init","Range",50)*.8)),0xFF000000);
                        if(textImage){int w=0,h=0;engine->getImageSize(textImage,w,h);engine->drawImage(textImage,button->rect.x+int(std::round((button->rect.w-w)/2-w*.05)),button->rect.y+(button->rect.h-h)/2);}
                    }
                    expect(equal(actual,capture()),"real background, icon priority/bad-icon text fallback and empty values: "+role);
                }
                auto slot=panel->skillBtn[0]->drawItem;const auto empty=draw(*panel->skillBtn[0],key+"-empty-slot");
                if(slot)
                {
                    slot->impImage=IMP::createIMPImage(values[2]=="non-square"?"asf/ui/c2/icon.png":"image/ui/mobile/icon_skill1.png");
                    const auto filled=draw(*panel->skillBtn[0],key+"-filled-slot");expect(!equal(empty,filled),"a real bound Item image covers configured icon/text");
                    auto& magic=game.magicManager.magicList[game.magicManager.bottomIndex(0)];magic.iniFile="C2_SOFTWARE_FIXTURE.ini";magic.magic=std::make_shared<Magic>();magic.level=1;magic.magic->coldMilliSeconds=1000;magic.remainColdMilliseconds=600;
                    GamepadWorldRuntimeTestAccess::updateComponent(*panel);const auto cold=draw(*panel->skillBtn[0],key+"-cooldown");
                    expect(std::abs(slot->cooldownFraction-.6f)<.001f&&!equal(filled,cold),"real SkillsPanel update applies MagicManager cooldown to the bound Item and drawing");
                    magic.remainColdMilliseconds=0;GamepadWorldRuntimeTestAccess::updateComponent(*panel);
                }
                GamepadWorldRuntimeTestAccess::fastSample(controller,0,true,"T",false);GamepadWorldRuntimeTestAccess::fastSample(controller,1,true,"T",true);
                expect(panel->fastBtn[0]->getTextColor()==0xFF000000&&panel->fastBtn[1]->getTextColor()==0xFFFF0000&&panel->fastBtn[0]->getFontSize()==26,"runtime fast text colour overrides saved static colour without overriding edited font");
                draw(*panel->fastBtn[0],key+"-fast-normal");draw(*panel->fastBtn[1],key+"-fast-hostile");
                for(int i=0;i<4;++i)GamepadWorldRuntimeTestAccess::fastSample(controller,i,false,"",false);
                for(int inputMode:{0,1,2})
                {
                    const bool touch=inputMode!=0;
                    const std::string inputName=inputMode==0?"mouse":inputMode==1?"touch-reused":"touch-distinct";
                    EventTouchID pointer=TOUCH_MOUSEID,code=MBC_MOUSE_LEFT;const auto down=touch?ET_FINGERDOWN:ET_MOUSEDOWN,up=touch?ET_FINGERUP:ET_MOUSEUP,move=touch?ET_FINGERMOTION:ET_MOUSEMOTION;
                    const auto newContact=[&](){pointer=touch?(inputMode==1?6372:++nextContact):TOUCH_MOUSEID;code=touch?pointer:MBC_MOUSE_LEFT;};
                    const auto send=[&](AEvent event)
                    {
                        if(!touch&&event.eventType!=ET_MOUSEMOTION)engine->pushEvent(AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,event.eventX,event.eventY,false));
                        if((event.eventType==ET_FINGERDOWN||event.eventType==ET_FINGERUP)&&event.eventX>=0&&event.eventY>=0)
                            engine->pushEvent(AEvent(ET_FINGERMOTION,event.eventData,event.eventX,event.eventY,false));
                        engine->pushEvent(event);GamepadWorldRuntimeTestAccess::dispatchElementEvents(controller);GamepadWorldRuntimeTestAccess::joystickFrame(controller);
                    };
                    const auto center=[](const std::shared_ptr<Button>& button){return Point{button->rect.x+button->rect.w/2,button->rect.y+button->rect.h/2};};
                    for(const auto& item:std::vector<std::pair<std::string,int>>{{"attackBtn",SKILL_PANEL_ATTACK},{"sitBtn",SKILL_PANEL_SIT}})
                    {
                        newContact();auto button=buttons.at(item.first);const auto p=center(button);game.player->nextAction=nullptr;send(AEvent(down,code,p.x,p.y,false));
                        if(values[2]=="non-square"&&item.first=="attackBtn")expect(pixel(draw(*button,key+"-pressed-"+inputName),button->rect.x+3,button->rect.y+3,240,190,10),"saved Down chooses the distinguishable pressed frame without stretching");
                        send(AEvent(up,code,p.x,p.y,false));expect(panel->getClickIndex()==item.second,"real pointer callback maps "+item.first);++actions;
                        if(values[2]=="non-square"&&item.first=="attackBtn")expect(pixel(draw(*button,key+"-release-"+inputName),button->rect.x+3,button->rect.y+3,touch?150:20,touch?50:90,touch?20:220),"mouse release retains Track hover; finger release returns to the saved Up frame");
                        if(item.first=="attackBtn")expect(game.player->nextAction&&game.player->nextAction->action==acAttack,"attack input reaches the existing world action queue");
                        game.player->nextAction=nullptr;
                    }
                    for(const auto& item:std::vector<std::pair<std::string,int>>{{"skillBtn1",0},{"rightJumpBtn",SKILL_PANEL_JUMP}})
                    {
                        newContact();game.player->nowAction=acStand;game.player->nextAction=nullptr;const auto p=center(buttons.at(item.first));send(AEvent(down,code,p.x,p.y,false));send(AEvent(move,pointer,p.x-90,p.y-90,false));
                        expect(GamepadWorldRuntimeTestAccess::ownsDrag(buttons.at(item.first),pointer),"real drag ownership retains the concrete pointer outside the round button");
                        if(item.first=="skillBtn1")
                        {
                            const auto direction=draw(*panel,key+"-direction-"+inputName);
                            if(values[2]=="non-square")
                            {
                                bool green=false;for(int y=0;y<direction->h&&!green;++y)for(int x=0;x<direction->w&&!green;++x)green=pixel(direction,x,y,30,230,80);
                                expect(green,"real SkillsPanel drag drawing uses the window Indicate saved by the editor");
                            }
                        }
                        send(AEvent(up,code,p.x-90,p.y-90,false));expect(panel->getClickIndex()==item.second,"real drag-end callback maps "+item.first);
                        expect(game.player->nextAction&&game.player->nextAction->action==(item.second==0?acMagic:acJump),"drag input reaches the unchanged skill/jump world action");++actions;game.player->nextAction=nullptr;
                        expect(!buttons.at(item.first)->isDragging()&&!panel->hasPointerDownInTree(pointer),"release clears the completed drag and pressed contact");
                    }
                    auto target=fixture.addObject(PlayerPosition+Point{2,0},"C2_TARGET");NextAction binding;binding.destGE=target;binding.destKind=ndObj;game.fastSelectingList={binding};GamepadWorldRuntimeTestAccess::fastSample(controller,0,true,"T",false);
                    newContact();const auto fast=center(panel->fastBtn[0]);auto hit=controller.findPointerHitTargetInTree(fast.x,fast.y);send(AEvent(down,code,fast.x,fast.y,false));const int fastDown=panel->getClickIndex();send(AEvent(up,code,fast.x,fast.y,false));
                    if(panel->getClickIndex()!=SKILL_PANEL_FAST_SELECT)std::cerr<<"C2_FAST product="<<values[2]<<" view="<<view<<" touch="<<touch<<" x="<<fast.x<<" y="<<fast.y<<" hit="<<(hit?hit->name:"none")<<" down="<<fastDown<<" up="<<panel->getClickIndex()<<" visible="<<panel->fastBtn[0]->visible<<" list="<<game.fastSelectingList.size()<<std::endl;
                    expect(panel->getClickIndex()==SKILL_PANEL_FAST_SELECT,"real fast-target input retains its fixed callback mapping");
                    expect(game.player->nextAction&&game.player->nextAction->destGE.lock()==target,"fast-target click submits the object captured by its real pointer-down binding");++actions;game.player->nextAction=nullptr;
                    for(int i=0;i<4;++i)GamepadWorldRuntimeTestAccess::fastSample(controller,i,false,"",false);
                    newContact();const auto mini=center(panel->minimapButton);const auto unchecked=draw(*panel->minimapButton,key+"-minimap-off-"+inputName);
                    send(AEvent(down,code,mini.x,mini.y,false));expect(panel->getClickIndex()==SKILL_PANEL_MINIMAP,"minimap pointer-down uses its fixed callback mapping");send(AEvent(up,code,mini.x,mini.y,false));
                    expect(panel->minimapButton->checked&&game.menu->mapThumbnailMenu->visible,"real extra minimap input opens the existing map and synchronizes checked state after menu-open clears input results");
                    expect(!equal(unchecked,draw(*panel->minimapButton,key+"-minimap-on-"+inputName)),"actual checked marker changes the rendered minimap button");++actions;
                    game.menu->setMapThumbnailVisible(false);GamepadWorldRuntimeTestAccess::updateComponent(controller);
                    expect(!panel->minimapButton->checked,"real controller update synchronizes checked state after the existing map-close path");
                    newContact();const auto p=center(panel->skillBtn[0]);send(AEvent(down,code,p.x,p.y,false));controller.cancelTouchControlInput();expect(!panel->hasPointerDownInTree(pointer),"cancel clears all skill control pointer state");
                    newContact();send(AEvent(down,code,p.x,p.y,false));controller.setTouchControlsVisible(false);controller.setTouchControlsVisible(true);if(controller.joystickPanel)controller.joystickPanel->visible=false;expect(!panel->hasPointerDownInTree(pointer),"hide/show clears capture and drag state");
                    auto button=panel->attackBtn;expect(button->findPointerHitTargetInTree(button->rect.x+1,button->rect.y+1)==nullptr,"rectangle corner outside the independent Range is not a round hit");
                    newContact();game.global.data.canInput=false;game.player->nextAction=nullptr;const auto blocked=center(button);send(AEvent(down,code,blocked.x,blocked.y,false));send(AEvent(up,code,blocked.x,blocked.y,false));expect(!game.player->nextAction,"disabled story input cannot submit a stale world action");game.global.data.canInput=true;
                    std::cout<<"SKILLS_INPUT product="<<values[2]<<" view="<<view<<" mode="<<inputName<<" lastPointer="<<pointer<<" actions=6"<<std::endl;
                }
                ++views;++view;
            }
        }
        if(lifecycle)expect(released.expired(),"destroying the game releases the reconstructed SkillsPanel");++groups;
    }
    expect(groups==2&&views==(lifecycle?4:8),"both saved products complete their distinct world/lifecycle view coverage");
    if(!lifecycle)expect(actions==144,"mouse, reused touch ID and distinct touch IDs complete all authored action cases");
    std::cout<<"SKILLS_AUTHORED suite="<<suite<<" groups="<<groups<<" views="<<views<<" frames="<<frames<<" actions="<<actions<<" result="<<ok<<std::endl;
    BaseComponent().tryCleanRes();engine->setFontName((collection/"engine/font/font.ttf").u8string());
    GamepadWorldRuntimeTestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadWorldRuntimeTestAccess::logicalSize(oldSize);
    File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});Config::useQingyuUi=oldTheme;if(initializeTtf)TTF_Quit();return ok;
}

bool runGamepadWorldRuntimeTests()
{
	if(std::getenv("JXQY_SKILLS_TEST_ONLY"))return runAuthoredSkillsTests("directed");
	if(std::getenv("JXQY_JOYSTICK_TEST_ONLY"))return runAuthoredJoystickTests("directed");
	bool ok = runAuthoredSkillsTests("world");
	ok = runAuthoredJoystickTests("world") && ok;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"gamepad world runtime tests started with SDL video initialized") && ok;
	try
	{
		ok = runProductionInputDispatchTests() && ok;
		ok = testTransientWorldControllerHint() && ok;
		ok = runProductionTargetPromptAndInvalidationTests() && ok;
		ok = runWorldInputContextTransitionTests() && ok;
	}
	catch (const std::exception& exception)
	{
		std::cerr << "FAILED: production gamepad fixture: "
			<< exception.what() << '\n';
		ok = false;
	}
	try
	{
		ok = runMapThumbnailPhysicalLinkTests() && ok;
		ok = runMapPointerElementTreeTests() && ok;
		ok = runPointerTransactionDragAndHideTests() && ok;
		ok = runPointerTransactionFingerCancelTests() && ok;
		ok = runCrossPlatformTouchWorldInteractionTests() && ok;
		ok = runHeldMouseLifecycleTransactionTests() && ok;
		ok = runHeldWorldMouseAcrossMenuTransitionTests() && ok;
		ok = runTouchControlsVisibilityHeldMouseTests() && ok;
		ok = runPaperInputTests() && ok;
		ok = runHeldWorldMouseBehindOrdinaryMenuTests() && ok;
	}
	catch (const std::exception& exception)
	{
		std::cerr << "FAILED: map physical-link fixture: "
			<< exception.what() << '\n';
		ok = false;
	}
	ok = runWorldInputGateTests() && ok;
	ok = runMovementAndAttackTests() && ok;
	ok = runTouchMovePreferenceTests() && ok;
	ok = runMapMovementThewBudgetTests() && ok;
	ok = runIndependentRunThewCheatTests() && ok;
	ok = runControlledHeldKeyboardMovementTests() && ok;
	ok = runSkillAndJumpTests() && ok;
	ok = runQueuedSkillStepCompletionTests() && ok;
	ok = runLegacyWorldInputCompatibilityTests() && ok;
	ok = runQuickItemAndSitTests() && ok;
	ok = runQueuedSitStepCompletionTests() && ok;
	ok = runFriendlySupportInputTests() && ok;
	ok = testFriendlyTargetGroundRing() && ok;
	ok = runGP03PhysicalLinkTests() && ok;
	// ResourceManager has no reset API. Keep the production resource-backed
	// shortcut fixture last so its active roots cannot affect headless peers.
	ok = runWorldMenuShortcutPhysicalLinkTests() && ok;
	ok = runAuthoredMapThumbnailTests("world") && ok;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0,
		"gamepad world runtime tests left SDL video initialized") && ok;
	if (ok)
	{
		std::cout << "gamepad world runtime tests passed\n";
	}
	return ok;
}
bool runAuthoredDiceLayoutTests()
{
    const auto state = makeUniqueTestDirectory("jxqy-dice-layout");
    std::filesystem::create_directories(state);
    const auto assets = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto common = state/"common";
    std::filesystem::create_directories(common/"ini/ui/dicegame");
    std::filesystem::copy_file(assets/"common/ini/ui/dicegame/window.ini",common/"ini/ui/dicegame/window.ini");
    std::filesystem::create_directories(common/"asf/ui");
    std::filesystem::copy(assets/"common/asf/ui/dicegame",common/"asf/ui/dicegame",std::filesystem::copy_options::recursive);
    const bool initializeTtf = TTF_WasInit()==0;
    if (!SDL_Init(0) || (initializeTtf && !TTF_Init())) return false;
    auto* engine = Engine::getInstance();
    const auto oldFont = GamepadWorldRuntimeTestAccess::fontName();
    engine->setFontName((assets/"engine/font/font.ttf").u8string());
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();
    const auto oldSize=GamepadWorldRuntimeTestAccess::logicalSize();
    auto surface=make_shared_surface(SDL_CreateSurface(1280,800,SDL_PIXELFORMAT_ARGB8888));
    auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer)return false;
    auto* previous=GamepadWorldRuntimeTestAccess::exchangeRenderer(renderer);
    bool ok=true; int frames=0;
    const auto expect=[&](bool condition,const std::string& message)
    { if(!condition)std::cerr<<"FAILED authored dice: "<<message<<'\n';ok=condition&&ok; };
    const auto signature=[&](Point size)
    {
        SDL_Rect crop{0,0,size.x,size.y};auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,&crop));
        std::vector<unsigned char> result;
        if(pixels) for(int y=0;y<pixels->h;++y)
        {
            const auto* row=static_cast<const unsigned char*>(pixels->pixels)+y*pixels->pitch;
            result.insert(result.end(),row,row+pixels->w*4);
        }
        expect(!result.empty(),"actual software renderer returned pixels");return result;
    };
    File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());
    File::setAssetsCollectionRoot(state.u8string());File::setResourceFallbackRoots({});
    File::setUiResourceFallbackRoots({},true,common.u8string());
    std::map<std::string,std::vector<unsigned char>> defaults;
    const auto capture=[&](GambleMenu& menu,Point size,const std::string& name)
    {
        GamepadWorldRuntimeTestAccess::logicalSize(size);SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
        menu.drawDiceGame();++frames;
        if(const auto* directory=std::getenv("JXQY_DICE_LAYOUT_IMAGES"))
        {
            std::filesystem::create_directories(std::filesystem::u8path(directory));SDL_Rect crop{0,0,size.x,size.y};
            auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,&crop));
            expect(pixels&&IMG_SavePNG(pixels.get(),(std::filesystem::u8path(directory)/(name+".png")).u8string().c_str()),"representative PNG written");
        }
        return signature(size);
    };
    {
        GambleMenu menu;menu.resetForDiceGame("Dealer");expect(menu.diceResourceLoaded,"original isolated manifest and 17 images load");
        menu.dicePlayerTalk="Dice layout default player";menu.diceNpcTalk="Dice layout default dealer";
        for(Point size: {Point{640,480},Point{1280,720},Point{800,600},Point{460,260}})
        {
            const auto key=std::to_string(size.x);defaults[key]=capture(menu,size,"default-"+key);
            std::filesystem::create_directories(state/"ini/ui/dicegame");
            {
                std::ifstream source(common/DiceGameLayout::File,std::ios::binary);
                std::ofstream output(state/DiceGameLayout::File,std::ios::binary);
                output<<source.rdbuf()<<"\n[Bet]\nLeft=\nTop=not-an-integer\n";
            }
            {
                GambleMenu empty;empty.resetForDiceGame("Dealer");
                empty.dicePlayerTalk=menu.dicePlayerTalk;empty.diceNpcTalk=menu.diceNpcTalk;
                const auto pixels=capture(empty,size,"default-empty-invalid-"+key);
                expect(defaults[key]==pixels,"real manifest empty / invalid optional positions preserve original composed pixels");
            }
            std::filesystem::remove(state/DiceGameLayout::File);
            const auto expected=menu.scaleDiceRect({351,263,82,28});const auto actual=menu.diceAddMoneyButton->rect;
            expect(actual.x==expected.x&&actual.y==expected.y&&actual.w==expected.w&&actual.h==expected.h,"ordinary Dice legacy button geometry");
            menu.miniGameRules=true;menu.updateDiceLayout();
            expect(menu.diceCloseButton->rect.w>=44&&menu.diceCloseButton->rect.h>=44,"miniGameRules retains minimum hit area");
            menu.miniGameRules=false;
        }
    }
    for(const auto* variable: {"JXQY_DICE_AUTHORED_PACK","JXQY_DICE_VISIBLE_PACK"})
    {
        std::filesystem::path pack;
#ifdef _WIN32
        // The narrow CRT environment is ANSI; a real pack directory may be Chinese.
        const std::wstring variableName(variable,variable+std::strlen(variable));
        const auto* value=_wgetenv(variableName.c_str());if(!value)continue;
        pack=std::filesystem::path(value);
#else
        const auto* value=std::getenv(variable);if(!value)continue;
        pack=std::filesystem::u8path(value);
#endif
        const auto collection=pack.parent_path();
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(text.data(),static_cast<int>(text.size()));
        const auto result=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!result.succeeded()){expect(false,"authored package resolves exact runtime catalog entry");continue;}
        const auto& selection=result.selection;std::vector<std::string> ui,content;
        if(selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedUiFallbackRoots)ui.push_back(root.u8string());
        if(!selection.preferLocalUi)ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedContentRoots)content.push_back(root.root.u8string());
        File::setAssetsCollectionRoot(collection.u8string());File::setResourceFallbackRoots(content);
        File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        expect(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(DiceGameLayout::File)),pack/DiceGameLayout::File),"runtime chooses exact editor-authored physical manifest");
        for(bool themed: {false,true})for(bool mini: {false,true})
        {
            const bool previousTheme=Config::useQingyuUi;Config::useQingyuUi=themed;
            auto menu=std::make_shared<GambleMenu>();menu->resetForDiceGame("Dealer");menu->miniGameRules=mini;
            expect(menu->diceResourceLoaded,"authored 17-image manifest loads in both themes and shared rules");
            if(!menu->diceResourceLoaded){Config::useQingyuUi=previousTheme;continue;}
            menu->visible=true;menu->setRunning(true);menu->diceState.reset(10000,5000);
            for(Point size: {Point{640,480},Point{1280,720},Point{800,600}})
            {
                const auto name=std::string(variable)+"-"+(themed?"qingyu":"original")+(mini?"-mini":"-dice")+"-"+std::to_string(size.x);
                auto pixels=capture(*menu,size,name);
                expect(pixels!=defaults[std::to_string(size.x)],"authored configuration changes actual composed output");
                std::unique_ptr<char[]> authoredBytes;File::readFile(DiceGameLayout::File,authoredBytes);INIReader authored(authoredBytes);
                const auto expected=menu->scaleDiceRect({static_cast<int>(authored.GetInteger("Bet","Left",351)),
                    static_cast<int>(authored.GetInteger("Bet","Top",mini?247:263)),82,mini?44:28});const auto button=menu->diceAddMoneyButton;
                expect(button->rect.x==expected.x&&button->rect.y==expected.y,"draw and pointer control use authored final rectangle");
                menu->configureControllerFocus();
                const auto focused=menu->controllerFocusManager.getFocusedElement();
                expect(!focused,"Dice retains fixed semantic actions and does not invent a directional focus grid");
                const int stake=menu->diceState.stake(),x=button->rect.x+button->rect.w/2,y=button->rect.y+button->rect.h/2;
                HeadlessPhysicalInputTest::ScopedRunningOwner owner(menu);menu->reArrangeChildren();
                AEvent queued;while(engine->getEvent(queued)>0){}
                engine->pushEvent(AEvent(ET_MOUSEDOWN,MBC_MOUSE_LEFT,x,y,false));engine->pushEvent(AEvent(ET_MOUSEUP,MBC_MOUSE_LEFT,x,y,false));
                GamepadWorldRuntimeTestAccess::dispatchElementEvents(*menu);menu->onEvent();
                expect(menu->diceState.stake()==stake+menu->diceState.betStep(),"software pointer down/up on moved button places exactly one wager");
                const int afterPointer=menu->diceState.stake();
                expect(menu->handleDiceUIAction(UIAction::PageNext)&&menu->diceState.stake()==afterPointer+menu->diceState.betStep(),"existing controller semantic bet action remains unchanged after layout edit");
            }
            std::weak_ptr<GambleMenu> released=menu;menu.reset();expect(released.expired(),"authored menu destroys cleanly");Config::useQingyuUi=previousTheme;
        }
    }
    File::setActiveResourceRoot(state.u8string());File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({},true,common.u8string());
    std::filesystem::create_directories(state/"ini/ui/dicegame");
    {
        std::ifstream original(common/"ini/ui/dicegame/window.ini",std::ios::binary);std::string text((std::istreambuf_iterator<char>(original)),{});
        const auto position=text.find("Frame=");const auto end=text.find('\n',position);text.replace(position,end-position,"Frame=image/ui/missing-dice.png");
        std::ofstream output(state/DiceGameLayout::File,std::ios::binary);output<<text;
    }
    {GambleMenu menu;menu.resetForDiceGame("Dealer");expect(!menu.diceResourceLoaded&&menu.rollButton,"required-image failure retains existing fallback control chain");}
    BaseComponent().tryCleanRes();GamepadWorldRuntimeTestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);
    GamepadWorldRuntimeTestAccess::logicalSize(oldSize);engine->setFontName(oldFont);
    File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);File::setSharedApplicationRootForTests("");
    File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});
    if(initializeTtf)TTF_Quit();std::filesystem::remove_all(state);
    std::cout<<"AuthoredDice softwareFrames="<<frames<<" passed="<<ok<<std::endl;return ok;
}
