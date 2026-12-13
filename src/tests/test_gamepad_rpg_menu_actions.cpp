#include "SceneFixtureMembers.h"
#include "../Engine/Engine.h"
#include "../File/File.h"
#include "../Game/Data/Goods.h"
#include "../Game/Data/BuySellInventory.h"
#include "../Game/Data/Magic.h"
#include "../Game/Data/MobileTouchInteraction.h"
#include "../Game/Data/NPC.h"
#include "../Game/Data/Object.h"
#include "../Game/Config/Config.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/Menu/Menu.h"
#include "../Game/GameManager/SaveFileManager.h"
#include "../Game/Menu/BottomMenu.h"
#include "../Game/Menu/BuySellMenu.h"
#include "../Game/Menu/ControllerFocusParticipant.h"
#include "../Game/Menu/EquipMenu.h"
#include "../Game/Menu/GoodsMenu.h"
#include "../Game/Menu/MagicMenu.h"
#include "../Game/Menu/MapThumbnailMenu.h"
#include "../Game/Menu/PartnerEquipMenu.h"
#include "../Game/Menu/PartnerHeadMenu.h"
#include "../Game/Menu/PracticeMenu.h"
#include "../Game/Menu/System.h"
#include "../Game/Menu/UIFocusManager.h"
#include "../Resource/ResourceManager.h"
#include "HeadlessPhysicalInputTestHarness.h"
#include "TestResourceFixture.h"
#include "TestTemporaryDirectory.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

class GamepadRPGMenuActionsTestAccess
{
public:
	static void dropItem(Element& menu, Item& target, int type, int sourceIndex)
	{
		target.dropType = type;
		target.dropIndex = sourceIndex;
		target.result = erDropped;
		menu.onEvent();
	}
	static const _shared_imp& partnerPortrait(const StateMenu& state) { return state.partnerPortrait; }
	static const _shared_imp& partnerPaper(const StateMenu& state) { return state.partnerPaper; }
	static bool usesOriginalStatusFrame(const StateMenu& state)
	{
		return state.usingPortraitOverlay && state.image && state.defaultStatusFrame
			&& state.image->impImage == state.defaultStatusFrame && state.portraitArea.w > 0 && state.portraitArea.h > 0;
	}
	static Rect exchangePortraitArea(StateMenu& state, Rect area)
	{
		return std::exchange(state.portraitArea, area);
	}
	static void resize(Element& element, int width, int height)
	{
		element.onWindowResize(width, height);
	}
	static void resizeTree(Element& element, int width, int height)
	{
		Engine::getInstance()->setWindowSize(width, height);
		element.resizeAll(width, height);
	}

	static std::vector<PElement> collectVisibleControllerFocusCandidates(
		const MenuController& menuController)
	{
		std::vector<PElement> elements;
		for (const auto& candidate :
			menuController.collectVisibleControllerFocusCandidates())
		{
			elements.push_back(candidate.element);
		}
		return elements;
	}

	static void dispatchElementEvents(Element& root)
	{
		root.postTreatment();
		root.allHandleEvents();
	}

	static void makeLongPress(Element& element)
	{
		element.setTime(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS);
		element.touchingDownTime = 0;
	}

	static void itemResult(Item& item, unsigned int result)
	{
		item.result = result;
	}
	static void beginBagDrag(const PElement& item)
	{
		Element::currentDragItem = item;
		Element::dragging = TOUCH_MOUSEID;
	}
	static bool dragCancelled()
	{
		return Element::currentDragItem == nullptr;
	}

	static bool findUncoveredPointerPosition(
		Element& root,
		int width,
		int height,
		Point& position)
	{
		for (int y = 8; y < height; y += 16)
		{
			for (int x = 8; x < width; x += 16)
			{
				if (root.findPointerHitTargetInTree(x, y) == nullptr)
				{
					position = { x, y };
					return true;
				}
			}
		}
		return false;
	}
};

namespace
{
struct ResourcePackExpectation
{
	std::string id;
	int gameType;
	std::string partnerName;
	bool launchable = true;
};

std::vector<ResourcePackExpectation> discoverResourcePackExpectations(
	ResourceManager& resourceManager)
{
	std::vector<ResourcePackExpectation> expectations;
	for (const ResourceManager::ResourcePack& pack :
		resourceManager.getDiscoveredPacks())
	{
		std::string partnerName;
		if (pack.manifest.type == GAME_XJXQY)
		{
			partnerName = "独孤剑";
		}
		else if (pack.manifest.type == GAME_YYCS)
		{
			partnerName = "杨影枫";
		}
		expectations.push_back(
			{ pack.manifest.id, pack.manifest.type, partnerName, pack.isLaunchable() });
	}
	return expectations;
}

bool readDirectChildResourcePackIds(
	const std::filesystem::path& collectionRoot,
	std::set<std::string>& resourceIds,
	std::string& error)
{
	std::error_code iteratorError;
	for (const std::filesystem::directory_entry& entry :
		std::filesystem::directory_iterator(collectionRoot, iteratorError))
	{
		if (iteratorError)
		{
			error = "cannot enumerate " + collectionRoot.generic_string();
			return false;
		}
		if (!entry.is_directory(iteratorError) || iteratorError)
		{
			iteratorError.clear();
			continue;
		}
		const std::filesystem::path manifestPath =
			entry.path() / "game_profile.ini";
		if (!std::filesystem::is_regular_file(manifestPath, iteratorError))
		{
			iteratorError.clear();
			continue;
		}
		std::ifstream input(manifestPath, std::ios::binary);
		const std::string bytes{
			std::istreambuf_iterator<char>(input),
			std::istreambuf_iterator<char>() };
		ResourceManifest manifest;
		if (input.bad() || bytes.empty() ||
			bytes.size() > static_cast<std::size_t>(
				std::numeric_limits<int>::max()) ||
			!manifest.loadFromBuffer(
				bytes.data(), static_cast<int>(bytes.size())) ||
			manifest.id.empty())
		{
			error = "invalid direct-child manifest: " +
				manifestPath.generic_string();
			return false;
		}
		if (!resourceIds.insert(manifest.id).second)
		{
			error = "duplicate direct-child Game.Id: " + manifest.id;
			return false;
		}
	}
	if (iteratorError)
	{
		error = "cannot enumerate " + collectionRoot.generic_string();
		return false;
	}
	return true;
}

std::string describeStringSet(const std::set<std::string>& values)
{
	std::string description;
	for (const std::string& value : values)
	{
		if (!description.empty())
		{
			description += ",";
		}
		description += value;
	}
	return description;
}

constexpr const char* ShopGoodsFile =
	"controller_rpg_menu_shop.ini";
constexpr const char* DrugGoodsFile =
	"controller_rpg_menu_drug.ini";
constexpr const char* ScriptGoodsFile =
	"controller_rpg_menu_script.ini";
constexpr const char* ScriptGoodsScript =
	"controller_rpg_menu_script.txt";
constexpr const char* PartnerHeadGoodsAFile =
	"controller_rpg_menu_partner_head_a.ini";
constexpr const char* PartnerHeadGoodsBFile =
	"controller_rpg_menu_partner_head_b.ini";
constexpr int ShopGoodsCost = 100;
constexpr int ShopGoodsSellPrice = 40;
constexpr int DrugLifeRecovery = 37;
constexpr int ScriptLifeRecovery = 23;

bool check(bool condition, const std::string& message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool checkPack(
	bool condition,
	const ResourcePackExpectation& resourcePack,
	const std::string& expectation)
{
	const std::string theme = Config::useQingyuUi ? "qingyu" : "original";
	std::cout << "RPG_PATH pack=" << resourcePack.id << " theme=" << theme
		<< " result=" << (condition ? "pass" : "fail") << " path=" << expectation << '\n';
	return check(condition, resourcePack.id + " " + theme + " " + expectation);
}

bool videoSubsystemIsStopped(const std::string& checkpoint)
{
	return check(
		(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		checkpoint + " without initializing SDL video");
}

void dispatchPointerTapThroughElementTree(
	GameManager& gameManager,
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
	// Match production event priority without entering Element::run().
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

void dispatchPointerDownThroughElementTree(
	GameManager& gameManager,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEDOWN, MBC_MOUSE_LEFT, x, y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

void dispatchPointerDownWithoutMotionThroughElementTree(
	GameManager& gameManager,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEDOWN, MBC_MOUSE_LEFT, x, y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

void dispatchPointerRightDownThroughElementTree(
	GameManager& gameManager,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEDOWN, MBC_MOUSE_RIGHT, x, y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

void dispatchPointerRightDownWithoutMotionThroughElementTree(
	GameManager& gameManager,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEDOWN, MBC_MOUSE_RIGHT, x, y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

void dispatchWindowResizeThroughElementTree(
	GameManager& gameManager,
	int width,
	int height)
{
	Engine::getInstance()->setWindowSize(width, height);
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		ET_WINDOWRESIZE, 0, width, height, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}

#ifdef __MOBILE__
void dispatchFingerEventThroughElementTree(
	GameManager& gameManager,
	EventType eventType,
	EventTouchID pointerID,
	int x,
	int y)
{
	AEvent queuedEvent;
	while (Engine::getInstance()->getEvent(queuedEvent) > 0)
	{
	}
	Engine::getInstance()->pushEvent(AEvent(
		eventType, pointerID, x, y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
}
#endif

class RightButtonPassThroughProbe : public Element
{
public:
	RightButtonPassThroughProbe()
	{
		coverMouse = false;
		setPriority(epController + 1);
	}

	int rightButtonDownCount = 0;

protected:
	bool onHandleEvent(AEvent& event) override
	{
		if (event.eventType == ET_MOUSEDOWN
			&& event.eventData == MBC_MOUSE_RIGHT)
		{
			rightButtonDownCount++;
			return true;
		}
		return false;
	}
};

class HeadlessRPGMenuUIRoot : public Element
{
public:
	explicit HeadlessRPGMenuUIRoot(GameManager& gameManager)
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

class ImmediateStopSystem : public System
{
private:
	void onRun() override
	{
		stop(erOK);
	}
};

class ScriptTransactionShop : public BuySellMenu
{
public:
	std::function<void()> transact;
	int opened = 0;
	void rightClickItem(size_t visibleIndex = 0)
	{
		if (visibleIndex >= item.size() || item[visibleIndex] == nullptr)
		{
			return;
		}
		const auto bounds = item[visibleIndex]->rect;
		const int x = bounds.x + bounds.w / 2;
		const int y = bounds.y + bounds.h / 2;
		AEvent queued;
		while (engine->getEvent(queued) > 0) {}
		engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
		engine->pushEvent(AEvent(ET_MOUSEDOWN, MBC_MOUSE_RIGHT, x, y, false));
		GamepadRPGMenuActionsTestAccess::dispatchElementEvents(*this);
		engine->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_RIGHT, x, y, false));
		GamepadRPGMenuActionsTestAccess::dispatchElementEvents(*this);
	}

private:
	void onRun() override
	{
		++opened;
		transact();
		stop(erOK);
	}
};

class HeadlessRPGPointerNPC : public NPC
{
public:
	bool mouseInRect(int x, int y) override
	{
		return Element::mouseInRect(x, y);
	}
};

class HeadlessRPGPointerObject : public Object
{
public:
	bool mouseInRect(int x, int y) override
	{
		return Element::mouseInRect(x, y);
	}
};

struct RPGPhysicalActionObservation
{
	bool semanticActionPressed = false;
	bool worldAliasPressed = false;
	bool semanticInputBlocked = false;
	bool worldStateQueuedAfterPress = false;
};

RPGPhysicalActionObservation tapRPGPhysicalButton(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	GameInput::InputAction semanticAction,
	GameInput::InputAction worldAlias,
	GameManager& gameManager,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver)
{
	RPGPhysicalActionObservation observation;
	HeadlessPhysicalInputTest::FrameCallbacks pressCallbacks;
	pressCallbacks.afterInputUpdate =
		[&observation, semanticAction, worldAlias](
			const GameInput::PhysicalInputManager& inputManager)
	{
		observation.semanticActionPressed =
			inputManager.wasActionPressed(semanticAction);
		observation.worldAliasPressed =
			worldAlias == GameInput::InputAction::Count
				|| inputManager.wasActionPressed(worldAlias);
	};
	pressCallbacks.afterDispatch =
		[&gameManager, &observation](bool semanticInputBlocked)
	{
		observation.semanticInputBlocked = semanticInputBlocked;
		observation.worldStateQueuedAfterPress =
			gameManager.player->nextAction != nullptr;
	};
	frameDriver.tapButton(gamepad, button, pressCallbacks);
	return observation;
}

bool testPersistentHUDWorldInputComposition(
	const ResourcePackExpectation& resourcePack,
	VirtualGamepadTest::VirtualGamepad& gamepad,
	GameManager& gameManager,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver)
{
	MenuController& menuController = *gameManager.menu;
	auto& player = *gameManager.player;
	menuController.clearMenu();
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	SceneFixtureMembers::replace(*gameManager.npcManager, {});
	gameManager.objectManager->objectList.clear();
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->clickIndex = -1;

	bool ok = checkPack(
		menuController.bottomMenu != nullptr
			&& menuController.bottomMenu->visible
			&& (menuController.topMenu == nullptr
				|| menuController.topMenu->visible)
			&& !menuController.menuDisplayed()
			&& !menuController.bottomMenu->isControllerFocusActive()
			&& (menuController.topMenu == nullptr
				|| !menuController.topMenu->isControllerFocusActive()),
		resourcePack,
		"starts with only persistent HUD surfaces and no logical HUD focus");

	const RPGPhysicalActionObservation firstSouth =
		tapRPGPhysicalButton(
			gamepad,
			SDL_GAMEPAD_BUTTON_SOUTH,
			GameInput::InputAction::Confirm,
			GameInput::InputAction::InteractPrimary,
			gameManager,
			frameDriver);
	ok = checkPack(
		firstSouth.semanticActionPressed
			&& firstSouth.worldAliasPressed
			&& !firstSouth.semanticInputBlocked
			&& !firstSouth.worldStateQueuedAfterPress
			&& player.nextAction == nullptr
			&& !menuController.menuDisplayed()
			&& !menuController.bottomMenu->isControllerFocusActive()
			&& (menuController.topMenu == nullptr
				|| !menuController.topMenu->isControllerFocusActive()),
		resourcePack,
		"keeps South as world interaction without attacking when persistent HUD has no explicit focus")
		&& ok;

	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	const RPGPhysicalActionObservation enterHUD =
		tapRPGPhysicalButton(
			gamepad,
			SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
			GameInput::InputAction::NavigateRight,
			GameInput::InputAction::Count,
			gameManager,
			frameDriver);
	const bool bottomFocused =
		menuController.bottomMenu->isControllerFocusActive();
	const bool topFocused = menuController.topMenu != nullptr
		&& menuController.topMenu->isControllerFocusActive();
	ok = checkPack(
		enterHUD.semanticActionPressed
			&& enterHUD.semanticInputBlocked
			&& (bottomFocused != topFocused)
			&& !menuController.menuDisplayed()
			&& player.nextAction == nullptr,
		resourcePack,
		"enters exactly one persistent HUD surface only after a direction press")
		&& ok;

	const RPGPhysicalActionObservation leaveHUD =
		tapRPGPhysicalButton(
			gamepad,
			SDL_GAMEPAD_BUTTON_EAST,
			GameInput::InputAction::Cancel,
			GameInput::InputAction::CastSkill3,
			gameManager,
			frameDriver);
	ok = checkPack(
		leaveHUD.semanticActionPressed
			&& leaveHUD.semanticInputBlocked
			&& !menuController.bottomMenu->isControllerFocusActive()
			&& (menuController.topMenu == nullptr
				|| !menuController.topMenu->isControllerFocusActive())
			&& !menuController.menuDisplayed()
			&& player.nextAction == nullptr,
		resourcePack,
		"Cancel exits persistent HUD focus without leaking its world alias"
		" (blocked=" + std::to_string(leaveHUD.semanticInputBlocked)
		+ ", bottom=" + std::to_string(
			menuController.bottomMenu->isControllerFocusActive())
		+ ", top=" + std::to_string(
			menuController.topMenu != nullptr
				&& menuController.topMenu->isControllerFocusActive())
		+ ", displayed=" + std::to_string(menuController.menuDisplayed())
		+ ", queued=" + std::to_string(player.nextAction != nullptr) + ")")
		&& ok;

	frameDriver.runFrame();
	frameDriver.runFrame();
	const RPGPhysicalActionObservation secondAttack =
		tapRPGPhysicalButton(
			gamepad,
			SDL_GAMEPAD_BUTTON_WEST,
			GameInput::InputAction::Secondary,
			GameInput::InputAction::AttackPrimary,
			gameManager,
			frameDriver);
	ok = checkPack(
		secondAttack.semanticActionPressed
			&& secondAttack.worldAliasPressed
			&& !secondAttack.semanticInputBlocked
			&& player.nextAction != nullptr
			&& player.nextAction->action == acAttack
			&& !menuController.bottomMenu->isControllerFocusActive()
			&& (menuController.topMenu == nullptr
				|| !menuController.topMenu->isControllerFocusActive()),
		resourcePack,
		"returns West to world AttackPrimary after leaving persistent HUD focus")
		&& ok;
	player.cancelQueuedInteraction(false);
	player.nextAction = nullptr;
	return ok;
}

void configureGameManager(
	GameManager& gameManager,
	const ResourceManifest& manifest)
{
	gameManager.global.useWav = manifest.useWav;
	gameManager.global.applyResourceManifestFeatures(manifest);
	gameManager.global.loadUiSettings();
	gameManager.goodsManager.configureLayout();
	gameManager.magicManager.configureLayout();
	gameManager.global.data.canInput = true;
}

bool writeGoodsFixture(
	const std::filesystem::path& goodsDirectory,
	const std::string& fileName,
	const std::string& name,
	int kind,
	const std::string& extraFields)
{
	std::ofstream output(goodsDirectory / fileName, std::ios::binary);
	if (!output)
	{
		return false;
	}
	output
		<< "[Init]\n"
		<< "Name=" << name << "\n"
		<< "Kind=" << kind << "\n"
		<< extraFields;
	return static_cast<bool>(output);
}

bool writeRPGMenuFixtures(const std::filesystem::path& root)
{
	std::error_code errorCode;
	const std::filesystem::path goodsDirectory = root / "ini" / "goods";
	std::filesystem::create_directories(goodsDirectory, errorCode);
	if (errorCode)
	{
		return false;
	}
	const std::filesystem::path goodsScriptDirectory =
		root / "script" / "goods";
	std::filesystem::create_directories(goodsScriptDirectory, errorCode);
	if (errorCode)
	{
		return false;
	}

	std::ofstream scriptOutput(
		goodsScriptDirectory / ScriptGoodsScript,
		std::ios::binary);
	if (!scriptOutput)
	{
		return false;
	}
	scriptOutput
		<< "addlife(" << ScriptLifeRecovery << ");\n"
		<< "delgoods();\n";
	if (!scriptOutput)
	{
		return false;
	}

	bool ok = writeGoodsFixture(
		goodsDirectory,
		ShopGoodsFile,
		"Controller RPG Menu Shop Item",
		gkNormal,
		"Cost=" + std::to_string(ShopGoodsCost)
			+ "\nSellPrice=" + std::to_string(ShopGoodsSellPrice) + "\n")
		&& writeGoodsFixture(
			goodsDirectory,
			DrugGoodsFile,
			"Controller RPG Menu Drug",
			gkDrug,
			"Life=" + std::to_string(DrugLifeRecovery) + "\n")
		&& writeGoodsFixture(
			goodsDirectory,
			ScriptGoodsFile,
			"Controller RPG Menu Script Item",
			gkNormal,
			std::string("Script=") + ScriptGoodsScript + "\n")
		&& writeGoodsFixture(
			goodsDirectory,
			PartnerHeadGoodsAFile,
			"Controller RPG Menu Partner Head A",
			gkEquipment,
			"Part=head\n")
		&& writeGoodsFixture(
			goodsDirectory,
			PartnerHeadGoodsBFile,
			"Controller RPG Menu Partner Head B",
			gkEquipment,
			"Part=head\n");
	for (const std::string part : { "head", "neck", "body", "back", "hand", "wrist", "foot" })
	{
		for (const std::string variant : { "a", "b" })
		{
			ok = writeGoodsFixture(goodsDirectory, "partner-" + part + "-" + variant + ".ini",
				"Partner " + part + " " + variant, gkEquipment,
				"Part=" + part + "\nAttack=" + (variant == "a" ? "7" : "12") + "\n") && ok;
		}
	}
	return ok;
}

bool loadGoodsInfo(
	GoodsInfo& goodsInfo,
	const std::string& fileName,
	int number = 1)
{
	goodsInfo.clear();
	goodsInfo.iniFile = fileName;
	goodsInfo.number = number;
	goodsInfo.goods = std::make_shared<Goods>();
	goodsInfo.goods->initFromIni(fileName);
	if (!goodsInfo.goods->loadSucceeded)
	{
		goodsInfo.clear();
		return false;
	}
	return true;
}

void setEquipmentFixture(GoodsInfo& goodsInfo)
{
	goodsInfo.clear();
	goodsInfo.iniFile = "controller_rpg_menu_head.ini";
	goodsInfo.number = 1;
	goodsInfo.goods = std::make_shared<Goods>();
	goodsInfo.goods->name = "Controller RPG Menu Head Equipment";
	goodsInfo.goods->kind = gkEquipment;
	goodsInfo.goods->part = "head";
}

bool testGoodsEquipAndUnequip(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	bool ok = true;
	MenuController& menuController = *gameManager.menu;
	const int storeIndex = gameManager.goodsManager.storeBegin();
	const int equipmentIndex = gameManager.goodsManager.equipIndex(0);
	if (!checkPack(
		storeIndex >= 0
			&& storeIndex < gameManager.goodsManager.listLength()
			&& equipmentIndex >= 0
			&& equipmentIndex < gameManager.goodsManager.listLength()
			&& gameManager.goodsManager.isStoreIndex(storeIndex)
			&& gameManager.goodsManager.isEquipIndex(equipmentIndex),
		resourcePack,
		"exposes valid bag and head-equipment slots"))
	{
		return false;
	}

	gameManager.goodsManager.clearItem();
	setEquipmentFixture(gameManager.goodsManager.goodsList[storeIndex]);
	const std::shared_ptr<Goods> equipmentIdentity =
		gameManager.goodsManager.goodsList[storeIndex].goods;
	menuController.goodsMenu->updateGoods();
	menuController.equipMenu->updateGoods();
	menuController.toggleGoodsView();
	ok = checkPack(
		menuController.goodsMenu->visible
			&& menuController.goodsMenu->isControllerFocusActive()
			&& !menuController.goodsMenu->item.empty()
			&& menuController.goodsMenu->focusControllerElement(
				menuController.goodsMenu->item.front()),
		resourcePack,
		"opens the production goods menu with an explicit first-slot focus")
		&& ok;
	ok = checkPack(
		menuController.handleUIAction(UIAction::Confirm)
			&& !gameManager.goodsManager.goodsListExists(storeIndex)
			&& gameManager.goodsManager.goodsList[equipmentIndex].goods
				== equipmentIdentity,
		resourcePack,
		"routes Confirm through GoodsMenu and equips the focused item") && ok;

	menuController.toggleEquipView();
	ok = checkPack(
		menuController.equipMenu->visible
			&& menuController.equipMenu->isControllerFocusActive(),
		resourcePack,
		"opens the production equipment menu with controller focus") && ok;
	ok = checkPack(
		menuController.handleUIAction(UIAction::Confirm)
			&& gameManager.goodsManager.goodsList[storeIndex].goods
				== equipmentIdentity
			&& !gameManager.goodsManager.goodsListExists(equipmentIndex),
		resourcePack,
		"routes Confirm through EquipMenu and unequips into the first bag slot")
		&& ok;
	gameManager.goodsManager.clearItem();
	menuController.clearMenu();
	return ok;
}

bool testGoodsLastPageBoundary(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = true;
	auto& menu = *gameManager.menu->goodsMenu;
	const bool qingyu = gameManager.global.feature.qingyuUi;
	gameManager.global.feature.qingyuUi = false;
	const auto root = fixtureRoot / "bag-layout";
	std::filesystem::create_directories(root / "ini/ui/goods");
	File::setActiveResourceRoot(root.generic_string());
	File::setUiResourceFallbackRoots({});
	for (const auto dimensions : { std::pair<int,int>{3,4}, {4,5}, {3,3}, {1,5}, {5,1} })
	{
		const int count = dimensions.first * dimensions.second;
		const std::string prefix = "ini/ui/goods/";
		std::ofstream definition(root / prefix / "goods.menu.ini", std::ios::binary);
		definition << "[menu]\nwindow=" << prefix << "window.ini\n"
			<< "[component1]\ntype=Scrollbar\nname=scrollbar\nfile=" << prefix << "scrollbar.ini\n";
		for (int i = 0; i < count; ++i)
		{
			definition << "[component" << i + 2 << "]\ntype=Item\nname=item" << i + 1
				<< "\nfile=" << prefix << "item" << i + 1 << ".ini\n";
			std::ofstream slot(root / prefix / ("item" + std::to_string(i + 1) + ".ini"));
			slot << "[Init]\nLeft=" << 20 + (i % dimensions.second) * 40
				<< "\nTop=" << 20 + (i / dimensions.second) * 40 << "\nWidth=32\nHeight=32\n";
		}
		definition.close();
		std::ofstream(root / prefix / "window.ini") << "[Init]\nWidth=400\nHeight=400\n";
		std::ofstream(root / prefix / "scrollbar.ini") << "[Init]\nLineSize=" << dimensions.second << "\nPageSize=" << count << "\n";
		menu.init();
		menu.visible = true;
		menu.scrollbar->position = menu.scrollbar->max;
		gameManager.goodsManager.clearItem();
		const int quick = gameManager.goodsManager.bottomBegin();
		setEquipmentFixture(gameManager.goodsManager.goodsList[quick]);
		const auto identity = gameManager.goodsManager.goodsList[quick].goods;
		menu.updateGoods();
		for (int i = 0; i < count; ++i)
		{
			const int logical = gameManager.goodsManager.storeBegin() + i
				+ menu.scrollbar->position * menu.scrollbar->lineSize;
			const bool valid = gameManager.goodsManager.isStoreIndex(logical);
			const auto& slot = menu.item[i];
			ok = checkPack(slot->canDrag == valid && slot->canDrop == valid
				&& slot->canShowHint == valid && slot->dragIndex == (valid ? logical : -1),
				resourcePack, "last-page slot has bag-only pointer semantics " + std::to_string(count) + "/" + std::to_string(i)) && ok;
			if (!valid)
			{
				gameManager.menu->hideToolTip();
				GamepadRPGMenuActionsTestAccess::itemResult(*slot, erShowHint);
				GamepadRPGMenuActionsTestAccess::dispatchElementEvents(menu);
				ok = checkPack(!gameManager.menu->toolTip->visible && !menu.focusControllerElement(slot),
					resourcePack, "invalid bag slot cannot show another domain's hint or take controller focus") && ok;
				GamepadRPGMenuActionsTestAccess::itemResult(*slot, erShowHint | erMouseRDown | erDropped);
				slot->dropType = dtGoods;
				slot->dropIndex = quick;
				GamepadRPGMenuActionsTestAccess::dispatchElementEvents(menu);
				ok = checkPack(gameManager.goodsManager.goodsList[quick].goods == identity,
					resourcePack, "invalid slot does not consume or exchange a quick item") && ok;
			}
		}
		gameManager.goodsManager.clearItem();
		setEquipmentFixture(gameManager.goodsManager.goodsList[quick]);
		const auto identityToMove = gameManager.goodsManager.goodsList[quick].goods;
		menu.updateGoods();
		auto first = menu.item.front();
		first->dropType = dtGoods; first->dropIndex = quick;
		GamepadRPGMenuActionsTestAccess::itemResult(*first, erDropped);
		GamepadRPGMenuActionsTestAccess::dispatchElementEvents(menu);
		ok = checkPack(gameManager.goodsManager.isStoreIndex(first->dragIndex)
			&& gameManager.goodsManager.goodsList[first->dragIndex].goods == identityToMove
			&& !gameManager.goodsManager.goodsListExists(quick), resourcePack,
			"a legal empty final-page slot still accepts a quick-slot drag") && ok;
		menu.scrollbar->position = 0;
		menu.updateGoods();
		GamepadRPGMenuActionsTestAccess::beginBagDrag(first);
		menu.scrollbar->position = menu.scrollbar->max;
		menu.updateGoods();
		ok = checkPack(menu.scrollbar->max == 0 || GamepadRPGMenuActionsTestAccess::dragCancelled(),
			resourcePack, "page mapping changes cancel a stale bag drag") && ok;
		first->cancelPointerInteraction();
	}
	gameManager.goodsManager.clearItem();
	const auto tooltipDirectory = root / "ini/ui/tooltip";
	std::filesystem::create_directories(tooltipDirectory);
	std::ofstream tooltip(tooltipDirectory / "tooltip.menu.ini");
	tooltip << "[menu]\nname=ToolTip\n";
	int componentNumber = 0;
	for (const auto* name : { "name", "cost", "intro1", "intro2" })
		tooltip << "[component" << ++componentNumber << "]\ntype=Label\nname=" << name << "\nfile=ini/ui/tooltip/label.ini\n";
	tooltip.close();
	std::ofstream(tooltipDirectory / "label.ini") << "[Init]\nWidth=120\nHeight=40\nFont=16\nAutoNextLine=false\nAutoShrink=false\nMinimumFont=15\n";
	gameManager.menu->toolTip->init();
	ok = checkPack(!gameManager.menu->toolTip->intro2->autoNextLine
		&& !gameManager.menu->toolTip->name->autoShrink
		&& gameManager.menu->toolTip->cost->minimumFontSize == 15,
		resourcePack, "tooltip initialization preserves explicit text layout settings") && ok;
	gameManager.global.feature.qingyuUi = qingyu;
	resourceManager.setActiveResourcePackById(resourcePack.id);
	gameManager.menu->toolTip->init();
	menu.init();
	menu.visible = false;
	gameManager.menu->toolTip->showForOwner(gameManager.menu->magicMenu);
	menu.scrollbar->position = menu.scrollbar->max;
	menu.updateGoods();
	ok = checkPack(gameManager.menu->toolTip->visible, resourcePack,
		"refreshing a hidden bag does not dismiss another menu's tooltip") && ok;
	gameManager.menu->hideToolTip();
	menu.scrollbar->position = 0;
	menu.updateGoods();
	gameManager.menu->clearMenu();
	return ok;
}

bool testGoodsUseAndArrange(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = true;
	MenuController& menuController = *gameManager.menu;
	const int firstStoreIndex = gameManager.goodsManager.storeBegin();
	const int secondStoreIndex = firstStoreIndex + 1;
	const std::string productionRoot =
		resourceManager.getActiveResourceRoot();
	if (!checkPack(
		gameManager.goodsManager.isStoreIndex(firstStoreIndex)
			&& gameManager.goodsManager.isStoreIndex(secondStoreIndex),
		resourcePack,
		"exposes two production bag slots for use and X arrange actions"))
	{
		return false;
	}

	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	gameManager.goodsManager.clearItem();
	ok = checkPack(
		loadGoodsInfo(
			gameManager.goodsManager.goodsList[firstStoreIndex],
			DrugGoodsFile),
		resourcePack,
		"loads the non-script drug through the production goods loader") && ok;
	gameManager.player->lifeMax = 1000;
	gameManager.player->calInfo();
	gameManager.player->life = 100;
	menuController.goodsMenu->updateGoods();
	menuController.clearMenu();
	menuController.toggleGoodsView();
	const int lifeBeforeDrug = gameManager.player->life;
	ok = checkPack(
		menuController.goodsMenu->visible
			&& menuController.goodsMenu->isControllerFocusActive()
			&& !menuController.goodsMenu->item.empty()
			&& menuController.goodsMenu->focusControllerElement(
				menuController.goodsMenu->item.front())
			&& menuController.handleUIAction(UIAction::Confirm)
			&& gameManager.player->life
				== lifeBeforeDrug + DrugLifeRecovery
			&& !gameManager.goodsManager.goodsListExists(firstStoreIndex),
		resourcePack,
		"routes bag Confirm through the standard drug-use path and consumes one item")
		&& ok;

	ok = checkPack(
		loadGoodsInfo(
			gameManager.goodsManager.goodsList[firstStoreIndex],
			ScriptGoodsFile),
		resourcePack,
		"loads the script-backed normal item through the production goods loader")
		&& ok;
	menuController.goodsMenu->updateGoods();
	ok = checkPack(
		!menuController.goodsMenu->item.empty()
			&& menuController.goodsMenu->focusControllerElement(
				menuController.goodsMenu->item.front()),
		resourcePack,
		"restores the script item as the explicit controller target") && ok;
	const int lifeBeforeScript = gameManager.player->life;
	ok = checkPack(
		menuController.handleUIAction(UIAction::Confirm)
			&& gameManager.player->life
				== lifeBeforeScript + ScriptLifeRecovery
			&& !gameManager.goodsManager.goodsListExists(firstStoreIndex)
			&& !gameManager.inEvent,
		resourcePack,
		"runs and completes the real goods script through bag Confirm") && ok;

	ok = checkPack(
		loadGoodsInfo(
			gameManager.goodsManager.goodsList[firstStoreIndex],
			PartnerHeadGoodsAFile)
			&& loadGoodsInfo(
				gameManager.goodsManager.goodsList[secondStoreIndex],
				PartnerHeadGoodsBFile),
		resourcePack,
		"loads two production equipment records for X arrange") && ok;
	const std::shared_ptr<Goods> firstIdentity =
		gameManager.goodsManager.goodsList[firstStoreIndex].goods;
	const std::shared_ptr<Goods> secondIdentity =
		gameManager.goodsManager.goodsList[secondStoreIndex].goods;
	menuController.goodsMenu->updateGoods();
	ok = checkPack(
		!menuController.goodsMenu->item.empty()
			&& menuController.goodsMenu->focusControllerElement(
				menuController.goodsMenu->item.front())
			&& menuController.handleUIAction(UIAction::Secondary)
			&& menuController.controllerTransfers().active(
				ControllerSlotKind::Goods)
			&& menuController.controllerTransfers().hasSource(),
		resourcePack,
		"starts the production Goods X session from the focused bag slot") && ok;
	ok = checkPack(
		menuController.handleUIAction(UIAction::NavigateRight)
			&& menuController.handleUIAction(UIAction::Secondary)
			&& !menuController.controllerTransfers().active()
			&& gameManager.goodsManager.goodsList[firstStoreIndex].goods
				== secondIdentity
			&& gameManager.goodsManager.goodsList[secondStoreIndex].goods
				== firstIdentity,
		resourcePack,
		"moves focus and submits a real same-bag X exchange") && ok;

	menuController.clearMenu();
	gameManager.goodsManager.clearItem();
	resourceManager.setActiveResourcePackById(resourcePack.id);
	return ok;
}

std::vector<MagicInfo> loadProductionMagicInfos(
	int requestedCount)
{
	auto magicFiles = File::listFiles("ini/magic/");
	std::sort(magicFiles.begin(), magicFiles.end());

	std::vector<MagicInfo> result;
	for (const auto& magicFile : magicFiles)
	{
		if (std::filesystem::u8path(magicFile).extension() != ".ini") continue;
		MagicInfo magicInfo;
		magicInfo.iniFile = std::filesystem::u8path(magicFile).filename().u8string();
		magicInfo.magic = std::make_shared<Magic>();
		magicInfo.magic->initFromIni(magicInfo.iniFile, false);
		if (!magicInfo.magic->loadSucceeded)
		{
			continue;
		}
		magicInfo.level = 1;
		result.push_back(std::move(magicInfo));
		if (static_cast<int>(result.size()) >= requestedCount)
		{
			break;
		}
	}
	return result;
}

void clearMagicList(GameManager& gameManager)
{
	std::fill(
		gameManager.magicManager.magicList.begin(),
		gameManager.magicManager.magicList.end(),
		MagicInfo());
}

bool openProductionMagicMenu(GameManager& gameManager)
{
	if (gameManager.menu->magicMenu->isShowingDetails())
	{
		gameManager.menu->magicMenu->closeDetails();
	}
	gameManager.menu->clearMenu();
	gameManager.menu->toggleMagicView();
	if (gameManager.global.feature.magicButtonOpensIntegratedEquip)
	{
		return gameManager.menu->equipMenu->visible
			&& !gameManager.menu->magicMenu->visible
			&& gameManager.menu->equipMenu->isControllerFocusActive();
	}
	return gameManager.menu->magicMenu->visible
		&& gameManager.menu->magicMenu->isControllerFocusActive();
}

bool testMagicActions(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager)
{
	bool ok = true;
	MenuController& menuController = *gameManager.menu;
	const int storeIndex = gameManager.magicManager.storeBegin();
	const int secondStoreIndex = storeIndex + 1;
	const int bottomCount = gameManager.magicManager.bottomCount();
	const int requestedMagicCount = std::max(2, bottomCount + 1);
	const std::vector<MagicInfo> productionMagics =
		loadProductionMagicInfos(requestedMagicCount);
	const auto confirmMagicAssignment = [&](bool practice)
	{
		if (!menuController.handleUIAction(UIAction::Confirm)) return false;
		if (!gameManager.global.feature.qingyuUi) return true;
		const auto magicMenu = menuController.magicMenu;
		return magicMenu->isShowingDetails()
			&& magicMenu->focusControllerElement(magicMenu->getComponentByName(
				practice ? "detailPractice" : "detailQuick"))
			&& menuController.handleUIAction(UIAction::Confirm);
	};
	if (!checkPack(
		gameManager.magicManager.isStoreIndex(storeIndex)
			&& gameManager.magicManager.isStoreIndex(secondStoreIndex)
			&& bottomCount > 0
			&& static_cast<int>(productionMagics.size())
				>= requestedMagicCount,
		resourcePack,
		"loads enough real production magic records for controller actions"))
	{
		return false;
	}

	clearMagicList(gameManager);
	gameManager.magicManager.magicList[storeIndex] = productionMagics[0];
	gameManager.magicManager.updateMenu();
	ok = checkPack(
		openProductionMagicMenu(gameManager),
		resourcePack,
		gameManager.global.feature.magicButtonOpensIntegratedEquip
			? "opens the integrated production MagicList owner"
			: "opens the standalone production MagicList owner") && ok;
	const std::shared_ptr<Magic> quickMagicIdentity =
		gameManager.magicManager.magicList[storeIndex].magic;
	ok = checkPack(
		confirmMagicAssignment(false)
			&& !gameManager.magicManager.magicListExists(storeIndex)
			&& gameManager.magicManager.magicList[
				gameManager.magicManager.bottomBegin()].magic
				== quickMagicIdentity,
		resourcePack,
		"routes MagicList Confirm to the first free quick-magic slot") && ok;

	clearMagicList(gameManager);
	gameManager.magicManager.magicList[storeIndex] = productionMagics[0];
	gameManager.magicManager.updateMenu();
	if (!gameManager.global.feature.practiceMenuDisabled)
	{
		menuController.clearMenu();
		menuController.togglePracticeView();
		menuController.toggleMagicView();
		const std::shared_ptr<Magic> practiceMagicIdentity =
			gameManager.magicManager.magicList[storeIndex].magic;
		ok = checkPack(
			menuController.practiceMenu->visible
				&& confirmMagicAssignment(true)
				&& !gameManager.magicManager.magicListExists(storeIndex)
				&& gameManager.magicManager.magicList[
					gameManager.magicManager.practiceIndex()].magic
					== practiceMagicIdentity,
			resourcePack,
			"routes MagicList Confirm to the visible production Practice slot")
			&& ok;
	}
	else
	{
		menuController.togglePracticeView();
		ok = checkPack(
			!menuController.practiceMenu->visible,
			resourcePack,
			"keeps the resource-disabled Practice surface unavailable") && ok;
	}

	clearMagicList(gameManager);
	gameManager.magicManager.magicList[storeIndex] = productionMagics[0];
	std::vector<std::shared_ptr<Magic>> quickMagicIdentities;
	for (int slot = 0; slot < bottomCount; slot++)
	{
		const int targetIndex = gameManager.magicManager.bottomIndex(slot);
		gameManager.magicManager.magicList[targetIndex] =
			productionMagics[slot + 1];
		quickMagicIdentities.push_back(
			gameManager.magicManager.magicList[targetIndex].magic);
	}
	gameManager.magicManager.updateMenu();
	ok = checkPack(
		openProductionMagicMenu(gameManager),
		resourcePack,
		"reopens the production MagicList owner before the full quick-bar rejection")
		&& ok;
	const std::shared_ptr<Magic> rejectedMagicIdentity =
		gameManager.magicManager.magicList[storeIndex].magic;
	bool quickSlotsUnchanged = true;
	const bool fullActionHandled =
		confirmMagicAssignment(false);
	for (int slot = 0; slot < bottomCount; slot++)
	{
		quickSlotsUnchanged = quickSlotsUnchanged
			&& gameManager.magicManager.magicList[
				gameManager.magicManager.bottomIndex(slot)].magic
				== quickMagicIdentities[slot];
	}
	ok = checkPack(
		fullActionHandled
			&& gameManager.magicManager.magicList[storeIndex].magic
				== rejectedMagicIdentity
			&& quickSlotsUnchanged,
		resourcePack,
		"consumes full quick-bar Confirm while preserving every magic slot")
		&& ok;

	clearMagicList(gameManager);
	gameManager.magicManager.magicList[storeIndex] = productionMagics[0];
	gameManager.magicManager.magicList[secondStoreIndex] = productionMagics[1];
	gameManager.magicManager.updateMenu();
	ok = checkPack(
		openProductionMagicMenu(gameManager),
		resourcePack,
		"reopens the production MagicList owner before the X exchange") && ok;
	const std::shared_ptr<Magic> firstIdentity =
		gameManager.magicManager.magicList[storeIndex].magic;
	const std::shared_ptr<Magic> secondIdentity =
		gameManager.magicManager.magicList[secondStoreIndex].magic;
	ok = checkPack(
		menuController.handleUIAction(UIAction::Secondary)
			&& menuController.controllerTransfers().active(
				ControllerSlotKind::Magic)
			&& menuController.controllerTransfers().hasSource(),
		resourcePack,
		"starts the production Magic X session") && ok;
	ok = checkPack(
		menuController.handleUIAction(UIAction::NavigateRight)
			&& menuController.handleUIAction(UIAction::Secondary)
			&& !menuController.controllerTransfers().active()
			&& gameManager.magicManager.magicList[storeIndex].magic
				== secondIdentity
			&& gameManager.magicManager.magicList[secondStoreIndex].magic
				== firstIdentity,
		resourcePack,
		"submits a real same-list Magic X exchange") && ok;

	menuController.clearMenu();
	clearMagicList(gameManager);
	gameManager.magicManager.updateMenu();
	return ok;
}

bool testLearnedPartnerMagic(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	if (!gameManager.global.feature.partnerCharacterSystem) return true;
	auto& menus = *gameManager.menu;
	auto& equip = *menus.equipMenu;
	const int previousIndex = gameManager.global.data.characterIndex;
	gameManager.global.data.characterIndex = 0;
	INIReader registry("partneridx.ini");
	auto partner = std::make_shared<NPC>();
	partner->npcName = registry.Get("Init", "1", "");
	partner->kind = nkPartner;
	partner->life = partner->lifeMax = 100;
	gameManager.npcManager->addNPC(partner);
	MagicManager previousMagic;
	previousMagic.load(1);
	const auto learned = loadProductionMagicInfos(5);
	bool ok = checkPack(learned.size() == 5, resourcePack, "load five real skills for the selected partner");
	if (learned.size() == 5)
	{
		MagicManager saved;
		for (int index = 0; index < 5; ++index) saved.magicList[saved.storeBegin() + index] = learned[index];
		saved.setPrimaryMagicLevel(learned[4].iniFile, 3);
		saved.findPrimaryMagic(learned[4].iniFile)->exp = 123;
		saved.exchange(saved.storeBegin(), saved.bottomBegin());
		saved.exchange(saved.storeBegin() + 1, saved.practiceIndex());
		ok = checkPack(saved.save(1), resourcePack, "save partner magic through the existing character format") && ok;
		for (const int relation : { nrFriendly, nrNeutral })
		{
			partner->relation = relation;
			partner->reloadPartnerMagic();
			menus.clearMenu();
			menus.toggleEquipView();
			ok = checkPack(equip.selectPartner(partner) && partner->getPartnerMagicList().size() == 5,
				resourcePack, "friendly and neutral partners expose learned skills from saved list, shortcut and practice slots") && ok;
			if (!equip.magicDisplayItem.empty())
			{
				ok = checkPack(equip.magicDisplayItem[0]->impImage != nullptr
					&& !equip.magicDisplayItem[0]->canDrag && !equip.magicDisplayItem[0]->canDrop
					&& equip.focusControllerMagicList() && equip.handleUIAction(UIAction::Confirm)
					&& !menus.controllerTransfers().active(), resourcePack,
					"original equipment panel renders partner skills and opens controller hints without transfers") && ok;
			}
			auto magicMenu = menus.magicMenu;
			int previousWidth = 0, previousHeight = 0;
			Engine::getInstance()->getWindowSize(previousWidth, previousHeight);
			for (const Point size : { Point{1280, 720}, Point{800, 600}, Point{1280, 720} })
			{
				GamepadRPGMenuActionsTestAccess::resizeTree(menus, size.x, size.y);
				const auto heading = magicMenu->getComponentByName<Label>("heading");
				ok = checkPack(equip.getSelectedPartner() == partner
					&& !magicMenu->item.empty() && !magicMenu->item.front()->canDrag
					&& !magicMenu->item.front()->canDrop
					&& (!heading || heading->getStr().find(partner->npcName) != std::string::npos),
					resourcePack, "resizing the complete menu tree keeps equipment and magic on the same read-only partner") && ok;
			}
			GamepadRPGMenuActionsTestAccess::resizeTree(menus, previousWidth, previousHeight);
			if (magicMenu->getComponentByName("detailText"))
			{
				const auto& list = partner->getPartnerMagicList();
				const auto found = std::find_if(list.begin(), list.end(), [&](const MagicInfo& info) { return info.iniFile == learned[4].iniFile; });
				ok = checkPack(found != list.end() && found->level == 3 && found->exp == 123
					&& magicMenu->showDetails(static_cast<int>(found - list.begin()))
					&& !magicMenu->getComponentByName("detailQuick")->visible
					&& !magicMenu->assignDetailedMagic(false)
					&& magicMenu->getComponentByName<Label>("heading")->getStr().find(partner->npcName) != std::string::npos,
					resourcePack, "Qingyu partner details retain learned level, experience and identity and reject player shortcut assignment") && ok;
				const int slot = gameManager.magicManager.bottomBegin();
				const auto playerMagic = gameManager.magicManager.magicList[slot];
				gameManager.magicManager.magicList[slot] = MagicInfo{};
				const auto partnerHeading = magicMenu->getComponentByName<Label>("heading")->getStr();
				ok = checkPack(!magicMenu->showDetails(slot, true)
					&& equip.getSelectedPartner() == partner && magicMenu->isShowingDetails()
					&& magicMenu->getComponentByName<Label>("heading")->getStr() == partnerHeading
					&& !magicMenu->getComponentByName("detailQuick")->visible,
					resourcePack, "an empty player shortcut preserves the selected partner and the open partner details") && ok;
				gameManager.magicManager.magicList[slot] = learned[0];
				ok = checkPack(magicMenu->showDetails(slot, true)
					&& equip.getSelectedPartner() == nullptr
					&& magicMenu->getComponentByName("detailQuick")->visible
					&& magicMenu->getComponentByName<Label>("heading")->getStr() == u8"武功详情",
					resourcePack, "opening player skill details synchronizes equipment, attributes and magic to the player") && ok;
				magicMenu->closeDetails();
				menus.clearMenu();
				menus.toggleEquipView();
				menus.toggleMagicView();
				ok = checkPack(equip.getSelectedPartner() == nullptr && !magicMenu->isShowingDetails()
					&& magicMenu->getComponentByName<Label>("heading")->getStr().find(partner->npcName) == std::string::npos,
					resourcePack, "closing and reopening the menus retains the same player viewing context") && ok;
				gameManager.magicManager.magicList[slot] = playerMagic;
				magicMenu->showTalents(true);
				const bool showingTalents = magicMenu->isShowingTalents();
				GamepadRPGMenuActionsTestAccess::resizeTree(menus, 800, 600);
				ok = checkPack(!equip.getSelectedPartner()
					&& magicMenu->isShowingTalents() == showingTalents, resourcePack,
					"resizing the player view preserves the selected magic or talent category") && ok;
				GamepadRPGMenuActionsTestAccess::resizeTree(menus, previousWidth, previousHeight);
				magicMenu->showTalents(false);
			}
		}
		MagicManager afterViewing;
		ok = checkPack(afterViewing.load(1) && afterViewing.findPrimaryMagic(learned[4].iniFile)->level == 3
			&& afterViewing.findPrimaryMagic(learned[4].iniFile)->exp == 123,
			resourcePack, "viewing friendly and neutral magic leaves saved learning progress intact") && ok;
	}
	equip.selectPartner(nullptr);
	menus.clearMenu();
	gameManager.npcManager->removeNPCOnlyFromList(partner);
	ok = checkPack(previousMagic.save(1), resourcePack, "restore the isolated character magic fixture") && ok;
	gameManager.global.data.characterIndex = previousIndex;
	return ok;
}

bool testPartnerSelectionFeature(const ResourcePackExpectation& resourcePack, GameManager& gameManager)
{
	const bool previousFeature = gameManager.global.feature.partnerCharacterSystem;
	gameManager.global.feature.partnerCharacterSystem = false;
	auto partner = std::make_shared<NPC>();
	partner->npcName = "Partner selection feature fixture";
	partner->kind = nkPartner;
	partner->life = partner->lifeMax = 100;
	partner->canEquip = 1;
	gameManager.npcManager->addNPC(partner);
	auto& menu = *gameManager.menu;
	auto& equip = *menu.equipMenu;
	menu.clearMenu();
	menu.toggleEquipView();
	bool ok = true;
	for (const int relation : { nrFriendly, nrNeutral })
	{
		partner->relation = relation;
		equip.updateGoods();
		menu.stateMenu->updateLabel();
		ok = checkPack((!equip.characterSelector || (!equip.characterSelector->visible && !equip.characterSelector->activated))
			&& (!menu.stateMenu->characterSelector || (!menu.stateMenu->characterSelector->visible && !menu.stateMenu->characterSelector->activated))
			&& std::all_of(equip.playerNameButtons.begin(), equip.playerNameButtons.end(),
				[](const auto& button) { return !button || (!button->visible && !button->activated); }),
			resourcePack, "disabled partner feature hides all character selection controls") && ok;
		ok = checkPack(!equip.selectPartner(partner) && !equip.cycleCharacter()
			&& !equip.openPartnerByCharacterIndex(0) && !menu.openPartnerEquipment(partner, false)
			&& !menu.partnerHeadMenu->hasControllerPartners() && !equip.getSelectedPartner(),
			resourcePack, "disabled partner feature rejects selection and portrait equipment entry even with CanEquip") && ok;
		ok = checkPack(partner->canViewPartnerDetails() && (relation != nrFriendly || partner->isLivingPartner()),
			resourcePack, "hiding partner UI preserves ordinary party lifecycle eligibility") && ok;
	}
	gameManager.global.feature.partnerCharacterSystem = true;
	equip.updateGoods();
	ok = checkPack(equip.selectPartner(partner) && equip.getSelectedPartner() == partner,
		resourcePack, "explicitly enabling the resource feature permits partner selection in every layout") && ok;
	if (gameManager.global.feature.characterPanelImages)
	{
		auto image = menu.stateMenu->getComponentByName<ImageContainer>("image");
		const auto& displayedEquipment = equip.image ? equip.image->impImage : equip.impImage;
		const auto defaultEquipment = displayedEquipment;
		ok = checkPack(image && (!image->impImage || GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(*menu.stateMenu))
			&& !GamepadRPGMenuActionsTestAccess::partnerPortrait(*menu.stateMenu), resourcePack,
			"an unregistered companion does not borrow the hero's portrait") && ok;
		if (resourcePack.id == "YYCS")
		{
			ok = checkPack(equip.image && defaultEquipment && defaultEquipment == equip.loadRes("asf/ui/common/panel7b.asf"),
				resourcePack, "a companion without a character sheet uses the configured equipment background") && ok;
		}
		INIReader registry("partneridx.ini");
		for (const int index : { 1, 2, 3, 4 })
		{
			const auto name = registry.Get("Init", std::to_string(index), "");
			if (name.empty() || index == gameManager.global.data.characterIndex) continue;
			partner->npcName = name;
			equip.selectPartner(partner);
			const auto matches = [](const _shared_imp& actual, const std::string& file)
			{
				const auto expected = IMP::createIMPImage(file);
				if (!expected) return !actual;
				if (!actual || actual->frame.empty() || expected->frame.empty()) return false;
				const auto& first = actual->frame[0];
				const auto& second = expected->frame[0];
				if (first.data && second.data)
					return first.dataLen == second.dataLen && std::memcmp(first.data.get(), second.data.get(), first.dataLen) == 0;
				return !first.pixelData.empty() && first.pixelWidth == second.pixelWidth
					&& first.pixelHeight == second.pixelHeight && first.pixelData == second.pixelData;
			};
			const std::string suffix(1, static_cast<char>('a' + index));
			const auto indexedFile = "asf/ui/common/panel5" + suffix + ".asf";
			const bool stateMatches = image && (matches(image->impImage, indexedFile)
				|| (!File::fileExist(indexedFile) && GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(*menu.stateMenu)));
			const auto equipmentFrame = equip.loadRes("asf/ui/common/panel7" + suffix + ".asf");
			const bool equipmentMatches = displayedEquipment == (equipmentFrame ? equipmentFrame : defaultEquipment);
			if (!stateMatches || !equipmentMatches)
			{
				std::cerr << "partner portrait: pack=" << resourcePack.id << " index=" << index
					<< " actualIndex=" << partner->getPartnerCharacterIndex() << " state=" << stateMatches
					<< " equipment=" << equipmentMatches << " name=" << name << '\n';
			}
			ok = checkPack(stateMatches && equipmentMatches,
				resourcePack, "attribute and equipment portraits follow the selected registered character") && ok;
			if (resourcePack.id == "YYCS" && index >= 2)
			{
				const char* files[] = { "fac004a.asf", "fac003a.asf", "fac005a.asf" };
				ok = checkPack(GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(*menu.stateMenu)
					&& GamepadRPGMenuActionsTestAccess::partnerPaper(*menu.stateMenu)
					&& matches(GamepadRPGMenuActionsTestAccess::partnerPortrait(*menu.stateMenu),
						std::string("asf/portrait/") + files[index - 2]), resourcePack,
					"each NPC-only companion uses the original status sheet and her own dialogue portrait") && ok;
			}
		}
		if (resourcePack.id == "YYCS")
		{
			partner->npcName = u8"卓非凡";
			equip.selectPartner(partner);
			ok = checkPack(partner->getPartnerCharacterIndex() < 0
				&& GamepadRPGMenuActionsTestAccess::partnerPortrait(*menu.stateMenu), resourcePack,
				"a companion without a registered index can use an explicitly named small portrait") && ok;
			partner->npcName = "A companion without a portrait";
			equip.selectPartner(partner);
			auto level = menu.stateMenu->getComponentByName<Label>("labLevel");
			ok = checkPack(GamepadRPGMenuActionsTestAccess::partnerPaper(*menu.stateMenu)
				&& !GamepadRPGMenuActionsTestAccess::partnerPortrait(*menu.stateMenu)
				&& GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(*menu.stateMenu)
				&& level && level->getStr() == std::to_string(partner->level)
				&& !menu.magicMenu->item.empty() && !menu.magicMenu->item.front()->visible, resourcePack,
				"switching to an unknown identity clears the last portrait and keeps its real stats") && ok;
			equip.selectPartner(nullptr);
			ok = checkPack(image->impImage && !GamepadRPGMenuActionsTestAccess::partnerPortrait(*menu.stateMenu)
				&& menu.magicMenu->item.front()->visible, resourcePack,
				"returning to the hero restores the original sheet and learned magic slots") && ok;
			auto& state = *menu.stateMenu;
			const auto originalIndex = gameManager.global.data.characterIndex;
			const auto originalName = gameManager.player->npcName;
			gameManager.global.data.characterIndex = 5;
			gameManager.global.feature.partnerCharacterSystem = false;
			gameManager.player->npcName = u8"紫轩";
			state.updateLabel();
			ok = checkPack(GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(state)
				&& GamepadRPGMenuActionsTestAccess::partnerPortrait(state), resourcePack,
				"a playable character without a sheet uses the configured portrait with partner selection disabled") && ok;
			gameManager.player->npcName = "Player without portrait";
			state.updateLabel();
			ok = checkPack(GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(state)
				&& !GamepadRPGMenuActionsTestAccess::partnerPortrait(state)
				&& level && level->getStr() == std::to_string(gameManager.player->level), resourcePack,
				"changing the name at the same playable index clears the portrait and keeps the player's stats") && ok;
			gameManager.global.data.characterIndex = originalIndex;
			gameManager.player->npcName = originalName;
			gameManager.global.feature.partnerCharacterSystem = true;
			state.updateLabel();
			ok = checkPack(image->impImage && !GamepadRPGMenuActionsTestAccess::usesOriginalStatusFrame(state)
				&& !GamepadRPGMenuActionsTestAccess::partnerPortrait(state), resourcePack,
				"returning to a playable character with a full sheet clears the portrait overlay") && ok;
			const auto area = GamepadRPGMenuActionsTestAccess::exchangePortraitArea(state, {});
			equip.selectPartner(partner);
			menu.toggleStateView();
			state.updateLabel();
			ok = checkPack(!state.canDisplayPartner(*partner) && !equip.getSelectedPartner()
				&& state.characterSelector && !state.characterSelector->visible
				&& !equip.selectPartner(partner, false) && equip.cycleCharacter(false) && !equip.getSelectedPartner(),
				resourcePack, "a pack without a suitable status sheet skips the companion at every status entry") && ok;
			GamepadRPGMenuActionsTestAccess::exchangePortraitArea(state, area);
		}
	}
	partner->npcName = "Partner selection feature fixture";
	partner->canEquip = 0;
	equip.selectPartner(nullptr);
	menu.clearMenu();
	menu.toggleEquipView();
	equip.updateGoods();
	ok = checkPack((!equip.characterSelector || !equip.characterSelector->activated)
		&& !equip.selectPartner(partner) && !menu.openPartnerEquipment(partner, false)
		&& equip.cycleCharacter() && !equip.getSelectedPartner(), resourcePack,
		"equipment selection skips a companion without a character record or equipment permission") && ok;
	if (!menu.isStateEquipIntegrated())
	{
		menu.toggleStateView();
		auto& state = *menu.stateMenu;
		state.updateLabel();
		if (state.canDisplayPartner(*partner))
		{
			ok = checkPack(state.characterSelector && state.characterSelector->activated
				&& state.focusControllerElement(state.characterSelector)
				&& state.handleUIAction(UIAction::Confirm) && equip.getSelectedPartner() == partner,
				resourcePack, "the attribute page can still inspect a companion without equipment permission") && ok;
		}
		else
		{
			ok = checkPack(!equip.selectPartner(partner, false) && !equip.getSelectedPartner(), resourcePack,
				"companions without a presentable native status page stay out of the attribute selector") && ok;
		}
		menu.toggleEquipView();
		equip.updateGoods();
		ok = checkPack(!equip.getSelectedPartner() && equip.item[0]->dragType == dtGoods,
			resourcePack, "opening equipment after viewing an ineligible companion restores the hero") && ok;
	}
	else if (equip.getComponentByName<CheckBox>("attributesTab"))
	{
		equip.showAttributes(true);
		ok = checkPack(equip.characterSelector && equip.characterSelector->activated
			&& equip.focusControllerElement(equip.characterSelector)
			&& equip.handleUIAction(UIAction::Confirm) && equip.getSelectedPartner() == partner,
			resourcePack, "integrated attributes can inspect a companion without equipment permission") && ok;
		equip.showAttributes(false);
		ok = checkPack(!equip.getSelectedPartner() && !equip.characterSelector->activated,
			resourcePack, "switching from attributes to equipment removes an ineligible companion selection") && ok;
	}
	partner->canEquip = 1;
	equip.updateGoods();
	ok = checkPack(equip.selectPartner(partner), resourcePack,
		"explicit equipment permission makes the companion selectable") && ok;
	partner->characterEquipmentSynchronized = false;
	equip.updateGoods();
	ok = checkPack(!equip.getSelectedPartner() && !equip.selectPartner(partner)
		&& (!equip.characterSelector || !equip.characterSelector->activated), resourcePack,
		"unresolved equipment records remove the companion from equipment selection") && ok;
	partner->characterEquipmentSynchronized = true;
	equip.selectPartner(partner);
	gameManager.global.feature.partnerCharacterSystem = false;
	equip.updateGoods();
	ok = checkPack(!equip.getSelectedPartner() && (!equip.characterSelector || !equip.characterSelector->visible)
		&& equip.item[0] && equip.item[0]->dragType == dtGoods,
		resourcePack, "disabling the feature clears the selected companion and restores hero equipment") && ok;
	gameManager.global.feature.partnerCharacterSystem = previousFeature;
	gameManager.npcManager->removeNPCOnlyFromList(partner);
	menu.clearMenu();
	return ok;
}

bool testMoonlightYangEquipmentDisplay(
	const ResourcePackExpectation& resourcePack,
	const ResourceManifest& manifest)
{
	if (resourcePack.id != "YYCS") return true;
	const auto previousNamespace = File::getActiveSaveNamespace();
	File::setActiveSaveNamespace(previousNamespace + (Config::useQingyuUi
		? "-yang-equipment-qingyu" : "-yang-equipment-original"));
	bool ok = true;
	{
		GameManager game;
		configureGameManager(game, manifest);
		game.global.data.characterIndex = 1;
		ok = checkPack(game.player->loadInitialTemplate(1), resourcePack,
			"Yang equipment display uses the real Nalan protagonist template") && ok;
		const std::string weapon = u8"goods-w12-桃木剑.ini";
		INIReader equipment;
		const auto handSlot = std::to_string(game.goodsManager.equipIndex(4) + 1);
		equipment.SetInteger("Head", "Count", 1);
		equipment.Set(handSlot, "IniFile", weapon);
		equipment.SetInteger(handSlot, "Number", 1);
		ok = checkPack(equipment.saveToFile(SaveFileManager::CurrentPath() + "goods0.ini")
			&& game.scriptAPI.loadMap(u8"map_051_海边.map", false)
			&& game.scriptAPI.loadNPC("seashore-yangyf.npc"), resourcePack,
			"load the real seaside Yang and an isolated equipped character-zero record") && ok;
		game.scriptAPI.setNPCKind(u8"杨影枫", nkPartner);
		auto partners = game.npcManager->findNPC(u8"杨影枫");
		if (checkPack(!partners.empty(), resourcePack, "the seaside scene contains Yang"))
		{
			auto yang = partners.front();
			game.menu->init();
			auto equip = game.menu->equipMenu;
			const auto displaysEquipmentFrame = [&](const char* file)
			{
				return !game.global.feature.characterPanelImages || (equip->image && equip->image->impImage
					&& equip->image->impImage == equip->loadRes(std::string("asf/ui/common/") + file));
			};
			ok = checkPack(yang->getPartnerCharacterIndex() == 0 && yang->handEquip == weapon
				&& game.menu->openPartnerEquipment(yang, false)
				&& equip->getSelectedPartner() == yang && equip->item[4] && equip->item[4]->impImage
				&& equip->item[4]->getStr() == "1" && displaysEquipmentFrame("panel7.asf"), resourcePack,
				"Yang's character-zero equipment is restored and displayed in the partner equipment slot") && ok;
			ok = checkPack(equip->selectPartner(nullptr) && !equip->item[4]->impImage && displaysEquipmentFrame("panel7b.asf")
				&& equip->selectPartner(yang) && equip->item[4]->impImage && displaysEquipmentFrame("panel7.asf")
				&& game.global.data.characterIndex == 1 && game.player->npcName == u8"纳兰真", resourcePack,
				"switching the equipment view restores Yang's icon and silhouette while retaining Nalan as protagonist") && ok;
			const bool reloaded = game.partnerManager.save(0) && game.partnerManager.load(0);
			partners = game.npcManager->findNPC(u8"杨影枫");
			ok = checkPack(reloaded && !partners.empty() && partners.front()->handEquip == weapon
				&& equip->selectPartner(partners.front()) && equip->item[4]->impImage, resourcePack,
				"saved and reloaded Yang still displays his character-zero equipment") && ok;
		}
		else ok = false;
	}
	File::setActiveSaveNamespace(previousNamespace);
	return ok;
}

bool testPartnerActions(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = testPartnerSelectionFeature(resourcePack, gameManager);
	if (!gameManager.global.feature.partnerCharacterSystem) return ok;
	ok = testLearnedPartnerMagic(resourcePack, gameManager) && ok;
	MenuController& menuController = *gameManager.menu;
	if (gameManager.global.feature.equipPlayerNameImages)
	{
		const int previousIndex = gameManager.global.data.characterIndex;
		gameManager.global.data.characterIndex = 0;
		INIReader registry("partneridx.ini");
		auto registered = std::make_shared<NPC>();
		registered->npcName = registry.Get("Init", "1", "");
		registered->kind = nkPartner;
		registered->life = registered->lifeMax = 100;
		registered->canEquip = 0;
		gameManager.npcManager->addNPC(registered);
		menuController.clearMenu();
		menuController.toggleEquipView();
		auto& equip = *menuController.equipMenu;
		equip.updateGoods();
		if (checkPack(equip.playerNameButtons.size() > 1 && equip.playerNameButtons[1]
			&& equip.playerNameButtons[1]->activated, resourcePack, "registered name exposes an equipment selector"))
		{
			auto button = equip.playerNameButtons[1];
			ok = checkPack(equip.focusControllerElement(button)
				&& equip.handleUIAction(UIAction::Confirm)
				&& equip.getSelectedPartner() == registered
				&& equip.visible && !menuController.partnerEquipMenu->visible, resourcePack,
				"registered name selects companion in the existing equipment panel") && ok;
			ok = checkPack(equip.openPartnerByCharacterIndex(0) && !equip.getSelectedPartner(),
				resourcePack, "name switches back to the hero without changing the world actor") && ok;
			dispatchPointerTapThroughElementTree(gameManager,
				button->rect.x + button->rect.w / 2, button->rect.y + button->rect.h / 2);
			ok = checkPack(equip.visible && !menuController.partnerEquipMenu->visible
				&& equip.getSelectedPartner() == registered && gameManager.global.data.characterIndex == 0,
				resourcePack, "name pointer tap keeps the original panel and world actor") && ok;
			const auto productionRoot = resourceManager.getActiveResourceRoot();
			File::setActiveResourceRoot(fixtureRoot.generic_string());
			File::setResourceFallbackRoots({ productionRoot });
			const int bagIndex = gameManager.goodsManager.storeBegin();
			const int headIndex = gameManager.goodsManager.equipIndex(0);
			const auto heroHead = gameManager.goodsManager.goodsList[headIndex].iniFile;
			if (!gameManager.global.feature.partnerCharacterSystem)
			{
				loadGoodsInfo(gameManager.goodsManager.goodsList[bagIndex], PartnerHeadGoodsAFile);
				ok = checkPack(!equip.equipOnSelectedPartner(bagIndex, 0)
					&& registered->headEquip.empty() && registered->getPartnerCharacterIndex() < 0,
					resourcePack, "name selection without restoration preserves explicit equipment permission") && ok;
				registered->canEquip = 1;
			}
			ok = checkPack(loadGoodsInfo(gameManager.goodsManager.goodsList[bagIndex], PartnerHeadGoodsAFile)
				&& equip.equipOnSelectedPartner(bagIndex, 0)
				&& registered->headEquip == PartnerHeadGoodsAFile
				&& gameManager.goodsManager.goodsList[headIndex].iniFile == heroHead,
				resourcePack, "shared panel equips the selected companion without changing hero equipment") && ok;
			ok = checkPack(equip.focusControllerElement(equip.item[0])
				&& equip.handleUIAction(UIAction::Confirm)
				&& registered->headEquip.empty()
				&& gameManager.goodsManager.goodsListExists(bagIndex)
				&& gameManager.goodsManager.goodsList[bagIndex].iniFile == PartnerHeadGoodsAFile,
				resourcePack, "shared panel controller unequips exactly one companion item to the bag") && ok;
			if (gameManager.global.feature.partnerCharacterSystem)
			{
				registered->relation = nrNeutral;
				equip.updateGoods();
				ok = checkPack(equip.getSelectedPartner() == registered && equip.item[0]->canDrag
					&& equip.item[0]->canDrop && registered->canEquip == 0
					&& equip.equipOnSelectedPartner(bagIndex, 0)
					&& registered->headEquip == PartnerHeadGoodsAFile
					&& gameManager.goodsManager.goodsList[headIndex].iniFile == heroHead,
					resourcePack, "registered neutral companion equips through the existing shared panel without CanEquip") && ok;
				ok = checkPack(equip.focusControllerElement(equip.item[0])
					&& equip.handleUIAction(UIAction::Confirm) && registered->headEquip.empty()
					&& gameManager.goodsManager.goodsList[bagIndex].iniFile == PartnerHeadGoodsAFile,
					resourcePack, "controller confirmation unequips a registered neutral companion into the shared bag") && ok;
				registered->relation = nrFriendly;
				equip.updateGoods();
			}
			ok = checkPack(menuController.openPartnerEquipment(registered, true)
				&& equip.visible && equip.getSelectedPartner() == registered
				&& !menuController.partnerEquipMenu->visible,
				resourcePack, "companion portrait entry uses the same shared panel") && ok;
			if (!menuController.goodsMenu->visible) menuController.toggleGoodsView();
			menuController.goodsMenu->scrollbar->position = 0;
			menuController.goodsMenu->updateGoods();
			menuController.adoptControllerPointerFocus(menuController.goodsMenu->item.front());
			const bool bagConfirmed = menuController.handleUIAction(UIAction::Confirm);
			if (registered->headEquip != PartnerHeadGoodsAFile)
			{
				std::cerr << "shared equipment bag confirm: goodsVisible=" << menuController.goodsMenu->visible
					<< " equipVisible=" << equip.visible << " selected=" << bool(equip.getSelectedPartner())
					<< " head=" << registered->headEquip << " bag=" << gameManager.goodsManager.goodsList[bagIndex].iniFile
					<< " handled=" << bagConfirmed << '\n';
			}
			ok = checkPack(bagConfirmed
				&& registered->headEquip == PartnerHeadGoodsAFile
				&& !gameManager.goodsManager.goodsListExists(bagIndex)
				&& gameManager.goodsManager.goodsList[headIndex].iniFile == heroHead,
				resourcePack, "bag confirm equips the displayed companion and preserves hero equipment") && ok;
			ok = checkPack(loadGoodsInfo(gameManager.goodsManager.goodsList[bagIndex], PartnerHeadGoodsBFile),
				resourcePack, "loads a replacement for the shared panel transfer") && ok;
			gameManager.goodsManager.updateMenu();
			menuController.adoptControllerPointerFocus(menuController.goodsMenu->item.front());
			ok = checkPack(menuController.handleUIAction(UIAction::Secondary)
				&& menuController.controllerTransfers().hasSource()
				&& menuController.handleUIAction(UIAction::PanelPrevious)
				&& equip.visible && equip.getSelectedPartner() == registered
				&& menuController.handleUIAction(UIAction::Secondary)
				&& registered->headEquip == PartnerHeadGoodsBFile
				&& gameManager.goodsManager.goodsList[bagIndex].iniFile == PartnerHeadGoodsAFile
				&& gameManager.goodsManager.goodsList[headIndex].iniFile == heroHead,
				resourcePack, "cross-panel controller exchange keeps the selected companion and both items") && ok;
			const int quickIndex = gameManager.goodsManager.bottomIndex(0);
			auto& quickGoods = gameManager.goodsManager.goodsList[quickIndex];
			menuController.cancelControllerInteraction();
			quickGoods.clear();
			gameManager.goodsManager.updateMenu();
			menuController.adoptControllerPointerFocus(menuController.bottomMenu->goodsItem[0]);
			ok = checkPack(menuController.adoptControllerPointerFocus(equip.item[0])
				&& menuController.handleUIAction(UIAction::Secondary)
				&& menuController.controllerTransfers().hasSource()
				&& menuController.handleUIAction(UIAction::PanelPrevious)
				&& menuController.controllerTransfers().activeDomain() == ControllerSlotDomain::GoodsQuick
				&& menuController.handleUIAction(UIAction::Confirm)
				&& registered->headEquip.empty()
				&& quickGoods.iniFile == PartnerHeadGoodsBFile && quickGoods.number == 1,
				resourcePack, "companion equipment transfers to an empty quick slot through controller panel navigation") && ok;

			menuController.cancelControllerInteraction();
			registered->setEquipmentFileByPartIndex(0, "");
			loadGoodsInfo(quickGoods, PartnerHeadGoodsAFile);
			quickGoods.number = 3;
			gameManager.goodsManager.updateMenu();
			ok = checkPack(menuController.adoptControllerPointerFocus(menuController.bottomMenu->goodsItem[0])
				&& menuController.handleUIAction(UIAction::Secondary)
				&& menuController.controllerTransfers().hasSource()
				&& menuController.handleUIAction(UIAction::PanelNext)
				&& menuController.controllerTransfers().activeDomain() == ControllerSlotDomain::PlayerEquipment
				&& menuController.handleUIAction(UIAction::Confirm)
				&& registered->headEquip == PartnerHeadGoodsAFile && quickGoods.number == 2
				&& gameManager.goodsManager.goodsList[headIndex].iniFile == heroHead,
				resourcePack, "quick slot transfers one item to the displayed companion without changing hero equipment") && ok;

			menuController.cancelControllerInteraction();
			ok = checkPack(menuController.adoptControllerPointerFocus(equip.item[0])
				&& menuController.handleUIAction(UIAction::Secondary)
				&& menuController.handleUIAction(UIAction::PanelPrevious)
				&& menuController.handleUIAction(UIAction::Confirm)
				&& quickGoods.iniFile == PartnerHeadGoodsAFile
				&& (gameManager.global.goodsLayout.listType == 1
					? (registered->headEquip == PartnerHeadGoodsAFile && quickGoods.number == 2)
					: (registered->headEquip.empty() && quickGoods.number == 3)),
				resourcePack, "controller return follows the resource quick-slot stacking policy") && ok;
			if (gameManager.global.goodsLayout.listType == 1)
			{
				menuController.cancelControllerInteraction();
				gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].clear();
				gameManager.goodsManager.updateMenu();
				const bool moved = menuController.adoptControllerPointerFocus(equip.item[0])
					&& menuController.handleUIAction(UIAction::Secondary)
					&& menuController.handleUIAction(UIAction::PanelPrevious)
					&& menuController.handleUIAction(UIAction::NavigateRight)
					&& menuController.handleUIAction(UIAction::Confirm);
				if (!moved || !registered->headEquip.empty())
				{
					std::cerr << "empty quick transfer: moved=" << moved << " head=" << registered->headEquip
						<< " quick0=" << quickGoods.number << " quick1="
						<< gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].iniFile << '\n';
				}
				ok = checkPack(moved && registered->headEquip.empty()
					&& gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].number == 1,
					resourcePack, "item-per-slot controller return places one item in a separate empty quick slot") && ok;
				gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].clear();
				quickGoods.number = 3;
				gameManager.goodsManager.updateMenu();
			}
			menuController.cancelControllerInteraction();
			registered->setEquipmentFileByPartIndex(0, "");
			loadGoodsInfo(quickGoods, PartnerHeadGoodsAFile, 3);
			gameManager.goodsManager.updateMenu();
			auto dragEquipment = [&](const PElement& source, const PElement& target)
			{
				const int x = target->rect.x + target->rect.w / 2;
				const int y = target->rect.y + target->rect.h / 2;
				Engine::getInstance()->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID,
					source->rect.x + source->rect.w / 2, source->rect.y + source->rect.h / 2, false));
				GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
				dispatchPointerDownThroughElementTree(gameManager,
					source->rect.x + source->rect.w / 2, source->rect.y + source->rect.h / 2);
				Engine::getInstance()->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
				GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
				Engine::getInstance()->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, x, y, false));
				GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
			};
			dragEquipment(menuController.bottomMenu->goodsItem[0], equip.item[0]);
			ok = checkPack(registered->headEquip == PartnerHeadGoodsAFile && quickGoods.number == 2,
				resourcePack, "pointer drag equips one companion item from the quick stack") && ok;
			dragEquipment(equip.item[0], menuController.bottomMenu->goodsItem[0]);
			ok = checkPack(gameManager.global.goodsLayout.listType == 1
				? (registered->headEquip == PartnerHeadGoodsAFile && quickGoods.number == 2)
				: (registered->headEquip.empty() && quickGoods.number == 3),
				resourcePack, "pointer return follows the resource quick-slot stacking policy") && ok;
			if (gameManager.global.goodsLayout.listType == 1)
			{
				dragEquipment(equip.item[0], menuController.bottomMenu->goodsItem[1]);
				ok = checkPack(registered->headEquip.empty()
					&& gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].number == 1,
					resourcePack, "item-per-slot pointer return uses a separate empty quick slot") && ok;
				gameManager.goodsManager.goodsList[gameManager.goodsManager.bottomIndex(1)].clear();
			}
			quickGoods.clear();
			ok = checkPack(equip.openPartnerByCharacterIndex(0)
				&& !menuController.controllerTransfers().active() && !equip.getSelectedPartner(),
				resourcePack, "switching character cancels the pending equipment interaction") && ok;
			gameManager.goodsManager.goodsList[bagIndex].clear();
			resourceManager.setActiveResourcePackById(resourcePack.id);
			menuController.clearMenu();
		}
		else ok = false;
		gameManager.npcManager->removeNPCOnlyFromList(registered);
		gameManager.global.data.characterIndex = 1;
		INIReader names("ini\\playername.ini");
		auto formerHero = std::make_shared<NPC>();
		formerHero->npcName = names.Get("Name", "Name1", "");
		formerHero->kind = nkPartner;
		formerHero->canEquip = 1;
		formerHero->life = formerHero->lifeMax = 100;
		gameManager.npcManager->addNPC(formerHero);
		menuController.toggleEquipView();
		equip.updateGoods();
		const bool formerAvailable = equip.playerNameButtons[0] && equip.playerNameButtons[0]->activated;
		const bool formerSelected = equip.openPartnerByCharacterIndex(0) && equip.getSelectedPartner() == formerHero;
		const bool actorPreserved = gameManager.global.data.characterIndex == 1;
		const bool returned = equip.openPartnerByCharacterIndex(1) && !equip.getSelectedPartner();
		if (!formerAvailable || !formerSelected || !actorPreserved || !returned)
		{
			std::cerr << "former hero selection: available=" << formerAvailable << " selected=" << formerSelected
				<< " actor=" << actorPreserved << " returned=" << returned << " living=" << formerHero->isLivingPartner()
				<< " name=" << formerHero->npcName << '\n';
		}
		ok = checkPack(formerAvailable && formerSelected && actorPreserved && returned,
			resourcePack, "equipment-enabled character-zero former hero remains selectable when another character is the world actor") && ok;
		gameManager.npcManager->removeNPCOnlyFromList(formerHero);
		gameManager.global.data.characterIndex = previousIndex;
		equip.updateGoods();
	}
	auto partner = std::make_shared<NPC>();
	partner->kind = nkPartner;
	partner->npcName = resourcePack.gameType == GAME_YYCS ? u8"月眉儿" : "Test Partner Without Character Record";
	partner->relation = nrNeutral;
	partner->life = partner->lifeMax = 100;
	partner->attack = 73;
	partner->canEquip = 0;
	gameManager.npcManager->addNPC(partner);
	menuController.clearMenu();
	auto& equip = *menuController.equipMenu;
	auto checkSelectorLayout = [&](ConfigDrivenPanel& panel, const std::shared_ptr<TextButton>& selector)
	{
		bool valid = selector && selector->visible && selector->flat
			&& selector->rect.x >= panel.rect.x && selector->rect.y >= panel.rect.y
			&& selector->rect.x + selector->rect.w <= panel.rect.x + panel.rect.w
			&& selector->rect.y + selector->rect.h <= panel.rect.y + panel.rect.h;
		const auto title = panel.getComponentByName<ImageContainer>("title");
		valid = valid && title && title->visible
			&& selector->rect.y >= title->rect.y + title->rect.h;
		for (int i = 1; i <= GOODS_BODY_COUNT; ++i)
		{
			const auto slot = panel.getComponentByName<Item>("item" + std::to_string(i));
			if (slot) valid = valid && selector->rect.y >= slot->rect.y + slot->rect.h;
		}
		for (const char* name : { "labLevel", "labExp", "labExpUp", "labAttack", "labDefend",
			"labEvade", "labLife", "labThew", "labMana" })
		{
			const auto label = panel.getComponentByName<Label>(name);
			if (label) valid = valid && selector->rect.y >= label->rect.y + label->rect.h;
		}
		return checkPack(valid, resourcePack,
			"character selector preserves the title and occupies its own row below panel contents");
	};
	if (!menuController.isStateEquipIntegrated())
	{
		menuController.toggleStateView();
		auto& state = *menuController.stateMenu;
		state.updateLabel();
		const auto selector = state.characterSelector;
		ok = checkPack(selector && selector->visible && state.focusControllerElement(selector)
			&& state.handleUIAction(UIAction::Confirm) && equip.getSelectedPartner() == partner
			&& state.getComponentByName<Label>("labAttack")->getStr() == "73",
			resourcePack, "state panel selects and displays a partner even when equipment is disabled") && ok;
		ok = checkSelectorLayout(state, selector) && ok;
		menuController.toggleEquipView();
		ok = checkPack(!equip.getSelectedPartner() && equip.characterSelector
			&& !equip.characterSelector->activated && !menuController.partnerEquipMenu->visible,
			resourcePack, "equipment panel returns to the hero when the inspected companion cannot equip") && ok;
		partner->canEquip = 1;
		equip.updateGoods();
		ok = checkPack(equip.cycleCharacter() && equip.getSelectedPartner() == partner,
			resourcePack, "equipment permission enables the companion name selector") && ok;
		ok = checkSelectorLayout(equip, equip.characterSelector) && ok;
		ok = checkPack(equip.focusControllerElement(equip.item[GOODS_BODY_COUNT - 1])
			&& equip.handleUIAction(UIAction::NavigateDown)
			&& equip.controllerFocusedElement() == equip.characterSelector
			&& equip.handleUIAction(UIAction::NavigateUp)
			&& equip.controllerFocusedElement() == equip.item[GOODS_BODY_COUNT - 1], resourcePack,
			"controller navigation follows the selector's position below the equipment slots") && ok;
		const auto button = equip.characterSelector;
		dispatchPointerTapThroughElementTree(gameManager,
			button->rect.x + button->rect.w / 2, button->rect.y + button->rect.h / 2);
		ok = checkPack(!equip.getSelectedPartner(), resourcePack,
			"equipment name pointer click cycles back to the hero") && ok;
		ok = checkPack(equip.focusControllerElement(button) && equip.handleUIAction(UIAction::Confirm)
			&& equip.getSelectedPartner() == partner, resourcePack,
			"equipment name controller confirmation selects a normal unregistered partner") && ok;
	}
	else if (gameManager.global.feature.qingyuUi)
	{
		partner->canEquip = 1;
		menuController.toggleEquipView();
		equip.updateGoods();
		const auto selector = equip.characterSelector;
		ok = checkPack(selector && selector->visible && selector->activated
			&& equip.focusControllerElement(selector) && equip.handleUIAction(UIAction::Confirm)
			&& equip.getSelectedPartner() == partner, resourcePack,
			"Qingyu resource name button selects a partner without requiring an avatar") && ok;
		auto secondPartner = std::make_shared<NPC>();
		secondPartner->kind = nkPartner;
		secondPartner->npcName = "Second Test Partner";
		secondPartner->life = secondPartner->lifeMax = 100;
		secondPartner->attack = 91;
		secondPartner->canEquip = 1;
		gameManager.npcManager->addNPC(secondPartner);
		if (selector)
		{
			dispatchPointerTapThroughElementTree(gameManager,
				selector->rect.x + selector->rect.w / 2, selector->rect.y + selector->rect.h / 2);
			ok = checkPack(equip.getSelectedPartner() == secondPartner, resourcePack,
				"Qingyu pointer name click cycles to the second active partner") && ok;
			equip.showAttributes(true);
			ok = checkPack(equip.getSelectedPartner() == secondPartner
				&& equip.getComponentByName<Label>("detail0")->getStr() == u8"攻击  91",
				resourcePack, "Qingyu attributes show the selected partner effective attack") && ok;
			ok = checkPack(equip.focusControllerElement(selector) && equip.handleUIAction(UIAction::Confirm)
				&& !equip.getSelectedPartner(), resourcePack,
				"Qingyu attributes name confirmation returns to the hero") && ok;
			equip.showAttributes(false);
		}
		gameManager.npcManager->removeNPCOnlyFromList(secondPartner);
	}
	partner->canEquip = 1;
	ok = checkPack(menuController.openPartnerEquipment(partner, false)
		&& equip.visible && equip.getSelectedPartner() == partner
		&& menuController.goodsMenu->visible && !menuController.partnerEquipMenu->visible,
		resourcePack, "partner entry uses the original equipment panel and shared hero bag") && ok;
	resourceManager.setActiveResourcePackById(resourcePack.id);
	GamepadRPGMenuActionsTestAccess::resize(equip, 1024, 768);
	ok = checkPack(equip.getSelectedPartner() == partner && equip.item[0] && equip.item[0]->dragType == dtPartnerEquipment,
		resourcePack, "resizing the resource-defined menu preserves the selected companion") && ok;
	const auto productionRoot = resourceManager.getActiveResourceRoot();
	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	const int storeIndex = gameManager.goodsManager.storeBegin();
	gameManager.goodsManager.clearItem();
	loadGoodsInfo(gameManager.goodsManager.goodsList[storeIndex], PartnerHeadGoodsAFile);
	gameManager.goodsManager.goodsList[storeIndex].number = 3;
	partner->canEquip = 0;
	equip.updateGoods();
	ok = checkPack(!equip.getSelectedPartner() && !equip.selectPartner(partner)
		&& !equip.equipOnSelectedPartner(storeIndex, 0) && partner->headEquip.empty()
		&& gameManager.goodsManager.goodsList[storeIndex].number == 3, resourcePack,
		"revoking equipment permission clears the companion selection and preserves bag contents") && ok;
	partner->canEquip = 1;
	ok = checkPack(equip.selectPartner(partner), resourcePack,
		"restoring equipment permission re-enables companion selection") && ok;
	const char* parts[] = { "head", "neck", "body", "back", "hand", "wrist", "foot" };
	for (int partIndex = 0; partIndex < GOODS_BODY_COUNT; ++partIndex)
	{
		gameManager.goodsManager.clearItem();
		const std::string first = std::string("partner-") + parts[partIndex] + "-a.ini";
		const std::string replacement = std::string("partner-") + parts[partIndex] + "-b.ini";
		loadGoodsInfo(gameManager.goodsManager.goodsList[storeIndex], first, 3);
		gameManager.goodsManager.updateMenu();
		menuController.adoptControllerPointerFocus(menuController.goodsMenu->item.front());
		ok = checkPack(menuController.handleUIAction(UIAction::Confirm)
			&& partner->getEquipmentFileByPartIndex(partIndex) == first
			&& gameManager.goodsManager.getItemNum(first) == 2 && partner->getAttack() == 80,
			resourcePack, std::string("seven-slot wear takes one and applies one bonus: ") + parts[partIndex]) && ok;
		loadGoodsInfo(gameManager.goodsManager.goodsList[storeIndex + 3], replacement, 1);
		ok = checkPack(equip.equipOnSelectedPartner(storeIndex + 3, partIndex)
			&& partner->getEquipmentFileByPartIndex(partIndex) == replacement
			&& gameManager.goodsManager.getItemNum(first) == 3 && partner->getAttack() == 85,
			resourcePack, std::string("seven-slot replacement returns the old item once: ") + parts[partIndex]) && ok;
		ok = checkPack(equip.focusControllerElement(equip.item[partIndex]) && equip.handleUIAction(UIAction::Confirm)
			&& partner->getEquipmentFileByPartIndex(partIndex).empty()
			&& gameManager.goodsManager.getItemNum(first) == 3
			&& gameManager.goodsManager.getItemNum(replacement) == 1 && partner->getAttack() == 73,
			resourcePack, std::string("seven-slot unequip preserves both files and removes one bonus: ") + parts[partIndex]) && ok;
	}
	gameManager.goodsManager.clearItem();
	loadGoodsInfo(gameManager.goodsManager.goodsList[storeIndex], PartnerHeadGoodsAFile, 3);
	gameManager.goodsManager.updateMenu();
	menuController.adoptControllerPointerFocus(menuController.goodsMenu->item.front());
	ok = checkPack(menuController.goodsMenu->handleUIAction(UIAction::Confirm)
		&& partner->headEquip == PartnerHeadGoodsAFile
		&& gameManager.goodsManager.goodsList[storeIndex].number == 2,
		resourcePack, "shared bag confirmation equips one item on an enabled ordinary partner") && ok;
	ok = checkPack(equip.focusControllerElement(equip.item[0]) && equip.handleUIAction(UIAction::Confirm)
		&& partner->headEquip.empty()
		&& gameManager.goodsManager.goodsList[storeIndex].number
			== (gameManager.global.goodsLayout.listType == 1 ? 2 : 3)
		&& (gameManager.global.goodsLayout.listType != 1
			|| gameManager.goodsManager.goodsList[storeIndex + 1].number == 1),
		resourcePack, "original equipment panel unequips using the shared bag stacking policy") && ok;
	ok = checkPack(equip.equipOnSelectedPartner(storeIndex, 0), resourcePack,
		"equips a partner item for an empty-bag pointer drop") && ok;
	gameManager.goodsManager.updateMenu();
	const int emptySlot = gameManager.global.goodsLayout.listType == 1 ? 2 : 1;
	const auto emptyBagSlot = menuController.goodsMenu->item[emptySlot];
	const int dropX = emptyBagSlot->rect.x + emptyBagSlot->rect.w / 2;
	const int dropY = emptyBagSlot->rect.y + emptyBagSlot->rect.h / 2;
	dispatchPointerDownThroughElementTree(gameManager,
		equip.item[0]->rect.x + equip.item[0]->rect.w / 2,
		equip.item[0]->rect.y + equip.item[0]->rect.h / 2);
	Engine::getInstance()->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, dropX, dropY, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
	Engine::getInstance()->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, dropX, dropY, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
	ok = checkPack(partner->headEquip.empty()
		&& (gameManager.global.goodsLayout.listType == 1
			? (gameManager.goodsManager.goodsList[storeIndex].number == 1
				&& gameManager.goodsManager.goodsList[storeIndex + 1].number == 1
				&& gameManager.goodsManager.goodsList[storeIndex + emptySlot].number == 1)
			: (gameManager.goodsManager.goodsList[storeIndex].number == 3
				&& !gameManager.goodsManager.goodsListExists(storeIndex + emptySlot))), resourcePack,
		"pointer drop to an empty bag slot respects each resource pack's stacking policy") && ok;
	resourceManager.setActiveResourcePackById(resourcePack.id);
	for (const Point size : { Point{800, 480}, Point{1280, 720}, Point{1280, 960}, Point{1920, 1080} })
	{
		dispatchWindowResizeThroughElementTree(gameManager, size.x, size.y);
		equip.updateGoods();
		bool valid = equip.getSelectedPartner() == partner && equip.visible
			&& equip.rect.x >= 0 && equip.rect.y >= 0
			&& equip.rect.x + equip.rect.w <= size.x && equip.rect.y + equip.rect.h <= size.y;
		for (const auto& slot : equip.item)
		{
			valid = valid && slot && slot->rect.w > 0 && slot->rect.h > 0
				&& slot->rect.x >= equip.rect.x && slot->rect.y >= equip.rect.y
				&& slot->rect.x + slot->rect.w <= equip.rect.x + equip.rect.w
				&& slot->rect.y + slot->rect.h <= equip.rect.y + equip.rect.h;
		}
		if (equip.characterSelector)
		{
			const auto selector = equip.characterSelector;
			valid = valid && selector->visible && selector->activated
				&& equip.focusControllerElement(selector);
		}
		ok = checkPack(valid, resourcePack, "open equipment resize preserves character, slots and selector at "
			+ std::to_string(size.x) + "x" + std::to_string(size.y)) && ok;
		if (!menuController.isStateEquipIntegrated())
		{
			menuController.toggleStateView();
			menuController.stateMenu->updateLabel();
			const auto attackLabel = menuController.stateMenu->getComponentByName<Label>("labAttack");
			ok = checkPack(equip.getSelectedPartner() == partner
				&& attackLabel && attackLabel->getStr() == "73"
				&& checkSelectorLayout(*menuController.stateMenu, menuController.stateMenu->characterSelector),
				resourcePack, "resized state page retains companion attributes and name selection") && ok;
			menuController.toggleEquipView();
		}
	}
	dispatchWindowResizeThroughElementTree(gameManager, 1024, 768);
	equip.updateGoods();
	partner->canEquip = 0;
	equip.updateGoods();
	ok = checkPack(!equip.getSelectedPartner() && equip.item[0]->dragType == dtGoods
		&& (!equip.characterSelector || !equip.characterSelector->activated),
		resourcePack, "revoking equipment permission returns the equipment panel to the hero") && ok;
	partner->canEquip = 1;
	ok = checkPack(equip.selectPartner(partner), resourcePack,
		"the equipment-enabled companion is selected before departure") && ok;
	partner->kind = nkNormal;
	equip.updateGoods();
	ok = checkPack(!equip.getSelectedPartner() && equip.item[0]->dragType == dtGoods,
		resourcePack, "departed companion returns the original panel to the hero") && ok;
	gameManager.npcManager->removeNPCOnlyFromList(partner);
	gameManager.goodsManager.clearItem();
	menuController.clearMenu();
	resourceManager.setActiveResourcePackById(resourcePack.id);
	return ok;
}

bool initializeShopGoods(BuySellMenu& buySellMenu)
{
	buySellMenu.clearGoodsList();
	GoodsInfo& shopGoods = buySellMenu.goodsList[0];
	shopGoods.iniFile = ShopGoodsFile;
	shopGoods.number = 2;
	shopGoods.goods = std::make_shared<Goods>();
	shopGoods.goods->initFromIni(ShopGoodsFile);
	return shopGoods.goods->loadSucceeded;
}

bool testShopDragTransactions(const ResourcePackExpectation& resourcePack, GameManager& game)
{
	auto& shop = *game.menu->buySellMenu;
	auto& bag = *game.menu->goodsMenu;
	auto& inventory = game.goodsManager;
	if (!checkPack(bag.item.size() >= 3 && bag.item[2] && !shop.item.empty() && shop.item[0],
		resourcePack, "drag tests have real shop and bag slots"))
	{
		return false;
	}
	const int previousListType = game.global.goodsLayout.listType;
	const int previousMoney = game.player->money;
	const int price = ShopGoodsCost * shop.buyPercent / 100;
	const int proceeds = ShopGoodsSellPrice * shop.recyclePercent / 100;
	shop.canSellSelfGoods = true;
	game.global.goodsLayout.listType = 0;
	inventory.clearItem();
	game.player->money = 1000;
	bool ok = checkPack(inventory.addItem(DrugGoodsFile, 1) && inventory.addItem(ShopGoodsFile, 2),
		resourcePack, "seed a different first item and a shop stack");
	const int first = inventory.storeBegin();
	const int target = first + 2;
	const auto firstItem = inventory.goodsList[first].goods;
	const auto stackItem = inventory.goodsList[first + 1].goods;
	inventory.goodsList[first + 1].remainColdMilliseconds = 450;
	shop.goodsList[0].iniFile = "CONTROLLER_RPG_MENU_SHOP.INI";
	shop.goodsList[0].number = 3;
	shop.updateGoods();
	bag.updateGoods();
	const auto buyDrop = [&](int kind)
	{
		GamepadRPGMenuActionsTestAccess::dropItem(bag, *bag.item[2], kind, 0);
	};
	buyDrop(dtBuy);
	ok = checkPack(inventory.goodsList[first].goods == firstItem
		&& !inventory.goodsListExists(first + 1) && inventory.goodsList[target].goods == stackItem
		&& inventory.goodsList[target].number == 3 && inventory.goodsList[target].remainColdMilliseconds == 450
		&& game.player->money == 1000 - price && shop.goodsList[0].number == 2,
		resourcePack, "case-insensitive drag moves only the purchased stack with cooldown intact") && ok;

	shop.bsKind = bsSell;
	buyDrop(dtSell);
	ok = checkPack(inventory.goodsList[target].number == 5 && shop.goodsList[0].iniFile.empty()
		&& game.player->money == 1000 - 3 * price, resourcePack,
		"dragging a resale entry buys back the entire stock into the matching stack") && ok;
	GamepadRPGMenuActionsTestAccess::dropItem(shop, *shop.item[0], dtGoods, target);
	ok = checkPack(!inventory.goodsListExists(target) && shop.goodsList[0].number == 5
		&& game.player->money == 1000 - 3 * price + 5 * proceeds, resourcePack,
		"dragging back sells exactly the selected stack and pays once") && ok;

	game.global.goodsLayout.listType = 1;
	shop.bsKind = bsBuy;
	ok = checkPack(inventory.addItem(ShopGoodsFile, 1), resourcePack, "seed a per-slot copy") && ok;
	const auto previousCopy = inventory.goodsList[first + 1].goods;
	const int before = game.player->money;
	buyDrop(dtBuy);
	ok = checkPack(inventory.goodsList[first + 1].goods == previousCopy
		&& inventory.goodsList[target].goods != previousCopy && inventory.goodsList[target].number == 1
		&& shop.goodsList[0].number == 4 && game.player->money == before - price, resourcePack,
		"per-slot purchases keep older copies in place") && ok;
	GamepadRPGMenuActionsTestAccess::dropItem(bag, *bag.item[0], dtBuy, 0);
	ok = checkPack(inventory.goodsList[first].goods == firstItem
		&& shop.goodsList[0].number == 4 && game.player->money == before - price, resourcePack,
		"dropping on an unrelated item does not buy or move anything") && ok;
	game.global.goodsLayout.listType = previousListType;
	game.player->money = previousMoney;
	return ok;
}

bool testBuySellTransactions(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = true;
	MenuController& menuController = *gameManager.menu;
	BuySellMenu& buySellMenu = *menuController.buySellMenu;
	const int storeIndex = gameManager.goodsManager.storeBegin();
	const std::string productionRoot =
		resourceManager.getActiveResourceRoot();

	gameManager.goodsManager.clearItem();
	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	if (!checkPack(
		initializeShopGoods(buySellMenu),
		resourcePack,
		"loads the isolated shop goods fixture"))
	{
		resourceManager.setActiveResourcePackById(resourcePack.id);
		return false;
	}

	buySellMenu.bsKind = bsBuy;
	buySellMenu.numberValid = true;
	buySellMenu.canSellSelfGoods = true;
	buySellMenu.buyPercent = 150;
	buySellMenu.recyclePercent = 50;
	buySellMenu.visible = true;
	menuController.goodsMenu->visible = true;
	buySellMenu.setRunning(true);
	gameManager.player->money = 1000;
	buySellMenu.updateGoods();

	const int expectedBuyPrice = ShopGoodsCost * buySellMenu.buyPercent / 100;
	const int expectedSellPrice =
		ShopGoodsSellPrice * buySellMenu.recyclePercent / 100;
	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::Confirm)
			&& gameManager.player->money == 1000 - expectedBuyPrice
			&& gameManager.goodsManager.goodsListExists(storeIndex)
			&& gameManager.goodsManager.goodsList[storeIndex].iniFile
				== ShopGoodsFile
			&& gameManager.goodsManager.goodsList[storeIndex].number == 1
			&& buySellMenu.goodsList[0].number == 1,
		resourcePack,
		"buys one item through the production shop Confirm action") && ok;

	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::PanelNext),
		resourcePack,
		"switches from the shop pane to the production player-bag pane") && ok;
	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::Confirm)
			&& gameManager.player->money
				== 1000 - expectedBuyPrice + expectedSellPrice
			&& !gameManager.goodsManager.goodsListExists(storeIndex)
			&& buySellMenu.goodsList[0].number == 2,
		resourcePack,
		"sells one item through the production player-bag Confirm action") && ok;

	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::PanelPrevious)
			&& buySellMenu.handleUIAction(UIAction::Confirm)
			&& gameManager.goodsManager.goodsListExists(storeIndex)
			&& buySellMenu.goodsList[0].number == 1,
		resourcePack,
		"buys a second item before testing the sell prohibition") && ok;
	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::PanelNext),
		resourcePack,
		"returns to the player-bag pane for the sell prohibition") && ok;
	buySellMenu.canSellSelfGoods = false;
	const int moneyBeforeRejectedSale = gameManager.player->money;
	const int bagCountBeforeRejectedSale =
		gameManager.goodsManager.goodsList[storeIndex].number;
	const int shopCountBeforeRejectedSale = buySellMenu.goodsList[0].number;
	ok = checkPack(
		buySellMenu.handleUIAction(UIAction::Confirm)
			&& gameManager.player->money == moneyBeforeRejectedSale
			&& gameManager.goodsManager.goodsList[storeIndex].number
				== bagCountBeforeRejectedSale
			&& buySellMenu.goodsList[0].number
				== shopCountBeforeRejectedSale,
		resourcePack,
		"consumes a forbidden sell without changing money or either inventory")
		&& ok;

	ok = testShopDragTransactions(resourcePack, gameManager) && ok;
	buySellMenu.handleUIAction(UIAction::Cancel);
	buySellMenu.visible = false;
	gameManager.goodsManager.clearItem();
	resourceManager.setActiveResourcePackById(resourcePack.id);
	return ok;
}

bool testScriptShopTransactions(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = true;
	const auto previousShop = gameManager.menu->buySellMenu;
	auto shop = std::make_shared<ScriptTransactionShop>();
	gameManager.menu->buySellMenu = shop;
	SaveFileManager::CurrentPathScope currentPath("save/shop_contracts_" + resourcePack.id
		+ (Config::useQingyuUi ? "_qingyu" : "_original"));
	gameManager.varList.ensureInitialized();
	const auto verify = [&](bool condition, const std::string& message)
	{
		ok = checkPack(condition, resourcePack, "script shop: " + message) && ok;
	};
	const auto run = [&](const std::string& source, int expectedOpens = 1)
	{
		const int openedBefore = shop->opened;
		gameManager.varList.setInteger("ShopCallReturned", 0);
		const std::string script = source + "assign(\"ShopCallReturned\",1);";
		auto bytes = std::make_unique<char[]>(script.size());
		std::copy(script.begin(), script.end(), bytes.get());
		verify(gameManager.script.runScript(bytes, static_cast<int>(script.size())) == LUA_OK
			&& gameManager.varList.getInteger("ShopCallReturned") == 1,
			"native Lua continues after the shop call: " + source);
		verify(shop->opened == openedBefore + expectedOpens && !shop->visible,
			"shop call has the expected modal count: " + source);
	};
	const auto read = [](const std::string& path)
	{
		std::unique_ptr<char[]> bytes;
		const int length = File::readFile(path, bytes);
		return length > 0 && bytes ? std::string(bytes.get(), length) : std::string();
	};
	verify(currentPath.valid(), "uses an isolated save generation");
	gameManager.scriptNPC.reset();
	gameManager.goodsManager.clearItem();
	const std::string list = resourcePack.gameType == GAME_JXQY2
		? u8"5-中都-药铺老板.ini" : u8"低级药品.ini";
	BuySellInventoryData productionInventory;
	verify(BuySellInventory::parseText(read("ini/buy/" + list), productionInventory)
		&& !productionInventory.numberValid && !productionInventory.items.empty(),
		"actual pharmacy table declares unlimited stock");
	gameManager.player->money = 1000000;
	int purchases = 0;
	shop->transact = [&]()
	{
		verify(!shop->numberValid && shop->canSellSelfGoods, "SellGoods respects the table stock policy");
		if (shop->goodsList[0].goods == nullptr)
		{
			verify(false, "actual first pharmacy item loads");
			return;
		}
		const int stock = shop->goodsList[0].number;
		const int price = shop->goodsList[0].goods->getBuyPrice(shop->buyPercent);
		const int money = gameManager.player->money;
		if (shop->opened == 1)
		{
			shop->rightClickItem();
			shop->rightClickItem();
		}
		else
		{
			shop->handleUIAction(UIAction::Confirm);
			shop->handleUIAction(UIAction::Confirm);
		}
		purchases += 2;
		verify(gameManager.player->money == money - price * 2
			&& gameManager.goodsManager.getItemNum(productionInventory.items[0].iniFile) == purchases
			&& shop->goodsList[0].number == stock && !shop->goodsList[0].iniFile.empty(),
			"two purchases charge the real price without exhausting an unlimited item");
	};
	run("sellgoods(\"" + list + "\");");
	run("sellgoods(\"" + list + "\", 1);");
	verify(!File::fileExist(SaveFileManager::CurrentPath() + list),
		"closing an unlimited shop does not write a finite-stock override");
	if (resourcePack.gameType == GAME_XJXQY)
	{
		for (const std::string table : { u8"buy7级武器.ini", u8"buy过年5级武器.ini" })
		{
			const int declaredCount = table == u8"buy7级武器.ini" ? 11 : 16;
			shop->transact = [&]()
			{
				int loadedCount = 0;
				for (const auto& goods : shop->goodsList)
				{
					loadedCount += goods.goods != nullptr;
				}
				verify(loadedCount == declaredCount - 1 && !shop->numberValid,
					"actual incomplete weapon table keeps every defined item and its stock policy");
				const int money = gameManager.player->money;
				if (shop->scrollbar != nullptr && shop->scrollbar->lineSize > 0)
				{
					shop->scrollbar->setPosition((declaredCount - 1) / shop->scrollbar->lineSize);
					shop->updateGoods();
					const size_t visibleIndex = (declaredCount - 1) % shop->scrollbar->lineSize;
					verify(visibleIndex < shop->item.size() && shop->item[visibleIndex] != nullptr
						&& shop->item[visibleIndex]->dragIndex == declaredCount - 1,
						"pointer probe addresses the real empty final weapon slot");
					shop->rightClickItem(visibleIndex);
				}
				else
				{
					verify(false, "weapon table has a scrollable shop grid");
				}
				verify(shop->goodsList[declaredCount - 1].iniFile.empty()
					&& gameManager.player->money == money,
					"missing final weapon section is empty and cannot charge money");
			};
			run("sellgoods(\"" + table + "\");");
		}
	}

	if (resourcePack.id == "XINYUE_WUHEN_3_0")
	{
		shop->transact = [&]()
		{
			verify(!shop->numberValid && shop->goodsList[0].goods != nullptr
				&& shop->goodsList[0].iniFile == u8"重铸的剑中之剑.ini"
				&& shop->goodsList[29].iniFile.empty(),
				"actual BOM-prefixed special shop opens with its valid items and empty final slot");
		};
		run(u8"buygoods(\"特卖.ini\");");
	}
	const std::string productionRoot = resourceManager.getActiveResourceRoot();
	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	BuySellInventoryData finiteInventory;
	finiteInventory.count = 1;
	finiteInventory.numberValid = true;
	finiteInventory.buyPercent = 150;
	finiteInventory.recyclePercent = 50;
	finiteInventory.items.push_back({ ShopGoodsFile, 2 });
	const std::string finiteText = BuySellInventory::serializeText(finiteInventory);
	const std::string finiteFile = "script-shop-finite.ini";
	verify(writeTestResourceFixture(fixtureRoot, "ini/buy/" + finiteFile, finiteText),
		"writes the isolated finite shop fixture");
	gameManager.goodsManager.clearItem();
	gameManager.player->money = 1000;
	const auto sellFixtureItem = [&]()
	{
		for (int index = gameManager.goodsManager.storeBegin(); index < gameManager.goodsManager.storeEnd(); ++index)
		{
			if (gameManager.goodsManager.goodsList[index].iniFile == ShopGoodsFile)
			{
				shop->sellOneFromPlayerSlot(index);
				return;
			}
		}
	};
	shop->transact = [&]()
	{
		verify(shop->numberValid && shop->goodsList[0].number == 2
			&& shop->buyPercent == 150 && shop->recyclePercent == 50,
			"finite shop loads stock and both price percentages");
		shop->handleUIAction(UIAction::Confirm);
		verify(gameManager.player->money == 850 && shop->goodsList[0].number == 1,
			"finite purchase decrements stock and charges 150 percent");
		sellFixtureItem();
		verify(gameManager.player->money == 870 && shop->goodsList[0].number == 2,
			"selling returns one unit and pays 50 percent of SellPrice");
		shop->handleUIAction(UIAction::Confirm);
	};
	run("sellgoods(\"" + finiteFile + "\");");
	BuySellInventoryData savedInventory;
	verify(BuySellInventory::parseText(read(SaveFileManager::CurrentPath() + finiteFile), savedInventory)
		&& savedInventory.items.size() == 1 && savedInventory.items[0].number == 1
		&& savedInventory.buyPercent == 150 && savedInventory.recyclePercent == 50,
		"closing writes the remaining stock and preserves both prices");
	shop->transact = [&]()
	{
		verify(shop->numberValid && !shop->canSellSelfGoods && shop->goodsList[0].number == 1,
			"BuyGoodsOnly reopens saved stock ahead of the resource table");
		const int money = gameManager.player->money;
		sellFixtureItem();
		verify(gameManager.player->money == money && shop->goodsList[0].number == 1,
			"BuyGoodsOnly rejects selling without changing money or stock");
		shop->handleUIAction(UIAction::Confirm);
		shop->handleUIAction(UIAction::Confirm);
		verify(gameManager.player->money == money - 150 && shop->goodsList[0].number == 0,
			"last finite unit can be bought once and then remains sold out");
	};
	run("buygoodsonly(\"" + finiteFile + "\");");
	shop->transact = [&]()
	{
		verify(shop->numberValid && shop->goodsList[0].number == 0 && shop->canSellSelfGoods,
			"BuyGoods retains the sold-out entry after another close and reopen");
	};
	run("buygoods(\"" + finiteFile + "\");");

	auto owner = std::make_shared<NPC>();
	owner->buyIniString = BuySellInventory::encodeString(finiteText);
	gameManager.scriptNPC = owner;
	shop->transact = [&]()
	{
		verify(shop->numberValid && shop->goodsList[0].number == 2,
			"argument-free SellGoods loads the script NPC inventory");
		shop->handleUIAction(UIAction::Confirm);
	};
	run("sellgoods();");
	std::string ownerText;
	verify(BuySellInventory::decodeString(owner->buyIniString, ownerText)
		&& BuySellInventory::parseText(ownerText, savedInventory)
		&& savedInventory.items.size() == 1 && savedInventory.items[0].number == 1,
		"closing updates the NPC-owned encoded inventory");
	gameManager.scriptNPC.reset();
	shop->transact = [&]()
	{
		verify(shop->bsKind == bsSell && shop->goodsList[0].iniFile.empty(),
			"argument-free ownerless SellGoods keeps the empty resale shop");
		const int money = gameManager.player->money;
		sellFixtureItem();
		verify(gameManager.player->money == money + ShopGoodsSellPrice
			&& shop->goodsList[0].number == 1, "ownerless resale still accepts old goods");
	};
	run("sellgoods();");
	const std::string pawnFile = "script-shop-empty-pawn.ini";
	const std::string emptyPawn = "[Header]\nCount=0\n";
	verify(writeTestResourceFixture(fixtureRoot, "ini/buy/" + pawnFile, emptyPawn),
		"writes an empty pawnshop with the production Count=0 format");
	shop->transact = [&]()
	{
		verify(shop->bsKind == bsSell && shop->numberValid && shop->goodsList[0].iniFile.empty(),
			"empty named pawnshop retains finite resale mode");
		const int money = gameManager.player->money;
		sellFixtureItem();
		shop->handleUIAction(UIAction::Confirm);
		shop->handleUIAction(UIAction::Confirm);
		verify(gameManager.player->money == money + ShopGoodsSellPrice - ShopGoodsCost
			&& shop->goodsList[0].iniFile.empty(),
			"one pawned item can be bought back once but cannot become unlimited stock");
	};
	run("sellgoods(\"" + pawnFile + "\");");
	shop->transact = [&]()
	{
		verify(shop->bsKind == bsSell && shop->numberValid && shop->goodsList[0].iniFile.empty(),
			"pawnshop stays finite and empty after saving and reopening");
	};
	run("sellgoods(\"" + pawnFile + "\");");
	const std::string invalidText = "[Header\nCount=1\n";
	BuySellInventoryData invalidInventory;
	verify(!BuySellInventory::parseText(invalidText, invalidInventory),
		"invalid shop fixture is rejected by the existing parser");
	const auto writeInventory = [&](const std::string& path, const std::string& text)
	{
		const bool written = path.rfind("ini/buy/", 0) == 0
			? writeTestResourceFixture(fixtureRoot, path, text)
			: File::writeFileChecked(path, text.data(), static_cast<int>(text.size()));
		verify(written, "writes isolated inventory: " + path);
	};
	const std::string legacyTable = "script-shop-legacy.ini";
	writeInventory("ini/buy/" + legacyTable,
		std::string("\xEF\xBB\xBF// Legacy shop\n[hEaD]\ncOuNt=3\nUnknownOption=ignored\n"
			"[1]\niNiFiLe=") + ShopGoodsFile + "\n[2]\nNumber=7\n");
	shop->transact = [&]()
	{
		verify(shop->bsKind == bsBuy && !shop->numberValid
			&& shop->buyPercent == 100 && shop->recyclePercent == 100
			&& shop->goodsList[0].goods != nullptr && shop->goodsList[0].number == 1
			&& shop->goodsList[1].iniFile.empty() && shop->goodsList[2].iniFile.empty(),
			"legacy header, mixed-case keys, comments, defaults and missing item sections remain usable");
	};
	for (const std::string command : { "buygoods", "buygoodsonly", "sellgoods" })
	{
		run(command + "(\"" + legacyTable + "\");");
	}
	const std::string defaultCountTable = "script-shop-default-count.ini";
	for (const std::string countLine : { "", "Count=invalid\n", "Count=-1\n" })
	{
		writeInventory("ini/buy/" + defaultCountTable, "[Header]\n" + countLine);
		for (const std::string command : { "buygoods", "buygoodsonly", "sellgoods" })
		{
			shop->transact = [&]()
			{
				verify(shop->goodsList[0].iniFile.empty()
					&& shop->bsKind == (command == "sellgoods" ? bsSell : bsBuy),
					"missing or invalid Count retains the existing empty-shop default");
			};
			run(command + "(\"" + defaultCountTable + "\");");
		}
	}
	writeInventory("ini/buy/script-shop-invalid.ini", invalidText);
	writeInventory("ini/buy/script-shop-empty-file.ini", "");
	writeInventory("ini/buy/script-shop-bad-saved.ini", finiteText);
	writeInventory(SaveFileManager::CurrentPath() + "script-shop-bad-saved.ini", invalidText);
	shop->transact = []() {};
	const auto rejectInventory = [&](const std::string& table)
	{
		for (const std::string command : { "buygoods", "buygoodsonly", "sellgoods" })
		{
			const auto goodsParent = gameManager.menu->goodsMenu->parent;
			const bool goodsVisible = gameManager.menu->goodsMenu->visible;
			const auto goodsFocus = gameManager.menu->goodsMenu->controllerFocusedElement();
			const bool canInput = gameManager.global.data.canInput;
			const int money = gameManager.player->money;
			const int quantity = gameManager.goodsManager.getItemNum(ShopGoodsFile);
			const std::string savedText = read(SaveFileManager::CurrentPath() + table);
			const bool savedExists = File::fileExist(SaveFileManager::CurrentPath() + table);
			run(command + "(\"" + table + "\");", 0);
			verify(gameManager.menu->goodsMenu->parent == goodsParent
				&& gameManager.menu->goodsMenu->visible == goodsVisible
				&& gameManager.menu->goodsMenu->controllerFocusedElement() == goodsFocus
				&& gameManager.global.data.canInput == canInput
				&& gameManager.player->money == money
				&& gameManager.goodsManager.getItemNum(ShopGoodsFile) == quantity
				&& read(SaveFileManager::CurrentPath() + table) == savedText
				&& File::fileExist(SaveFileManager::CurrentPath() + table) == savedExists,
				"failed shop preserves inventory panel, focus, input, money, goods and saved bytes");
		}
	};
	verify(!File::fileExist("ini/buy/script-shop-missing.ini")
		&& !File::fileExist(SaveFileManager::CurrentPath() + "script-shop-missing.ini"),
		"missing table has neither resource nor saved inventory");
	rejectInventory("script-shop-missing.ini");
	rejectInventory("script-shop-invalid.ini");
	rejectInventory("script-shop-empty-file.ini");
	rejectInventory("script-shop-bad-saved.ini");
	if (resourcePack.id == "JIANGHU_YUCHEN_1_03")
	{
		verify(!File::fileExist(u8"ini/buy/商店.ini"), "production vendor table is absent from active roots");
		rejectInventory(u8"商店.ini");
	}
	// A saved table or NPC inventory can be sufficient without a resource table.
	writeInventory(SaveFileManager::CurrentPath() + "script-shop-saved-only.ini", finiteText);
	shop->transact = [&]()
	{
		verify(shop->numberValid && shop->goodsList[0].number == 2,
			"valid saved inventory opens after failed calls without a resource table");
	};
	run("buygoods(\"script-shop-saved-only.ini\");");
	owner->buyIniString = BuySellInventory::encodeString(finiteText);
	gameManager.scriptNPC = owner;
	run("sellgoods(\"script-shop-missing.ini\");");
	owner->buyIniString = "!invalid-base64!";
	owner->buyIniFile = "script-shop-saved-only.ini";
	run("buygoods();");
	verify(owner->buyIniString == "!invalid-base64!",
		"fallback file inventory does not overwrite invalid NPC encoded data");
	owner->buyIniFile = "script-shop-missing.ini";
	shop->transact = []() {};
	run("sellgoods();", 0);
	gameManager.scriptNPC.reset();
	gameManager.goodsManager.clearItem();
	gameManager.menu->buySellMenu = previousShop;
	resourceManager.setActiveResourcePackById(resourcePack.id);
	return ok;
}

bool testBottomSameOwnerSpatialNavigation(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	if (menuController.topMenu != nullptr)
	{
		// Top-layout packs intentionally move their menu buttons out of Bottom.
		return true;
	}
	if (!checkPack(
		menuController.bottomMenu != nullptr
			&& menuController.bottomMenu->visible,
		resourcePack,
		"exposes the production Bottom HUD for same-owner navigation"))
	{
		return false;
	}

	const std::shared_ptr<BottomMenu>& bottomMenu =
		menuController.bottomMenu;
	const std::vector<PElement> candidates =
		bottomMenu->controllerFocusCandidates();
	const std::array<PElement, 7> menuButtons =
	{
		bottomMenu->stateBtn,
		bottomMenu->equipBtn,
		bottomMenu->xiulianBtn,
		bottomMenu->goodsBtn,
		bottomMenu->magicBtn,
		bottomMenu->notesBtn,
		bottomMenu->optionBtn
	};
	std::vector<PElement> quickSlots;
	for (const PElement& item : bottomMenu->goodsItem)
	{
		quickSlots.push_back(item);
	}
	for (const PElement& item : bottomMenu->magicItem)
	{
		quickSlots.push_back(item);
	}
	auto firstRegistered = [&candidates](
		const auto& elements) -> PElement
	{
		for (const PElement& element : elements)
		{
			if (element != nullptr
				&& std::find(
					candidates.begin(), candidates.end(), element)
					!= candidates.end())
			{
				return element;
			}
		}
		return nullptr;
	};
	const PElement menuButton = firstRegistered(menuButtons);
	const PElement quickSlot = firstRegistered(quickSlots);
	if (!checkPack(
		menuButton != nullptr && quickSlot != nullptr,
		resourcePack,
		"registers both a Bottom menu button and quick slot as real candidates"))
	{
		return false;
	}

	struct CandidateState
	{
		PElement element;
		bool visible = false;
		bool activated = false;
		Rect rect;
	};
	std::vector<CandidateState> savedStates;
	for (const PElement& candidate : candidates)
	{
		if (candidate == nullptr)
		{
			continue;
		}
		savedStates.push_back(
			{ candidate, candidate->visible, candidate->activated,
				candidate->rect });
		candidate->visible =
			candidate == menuButton || candidate == quickSlot;
		candidate->activated =
			candidate == menuButton || candidate == quickSlot;
	}
	menuButton->rect = { 300, 500, 36, 28 };
	quickSlot->rect = { 300, 560, 36, 36 };

	bool ok = checkPack(
		menuController.adoptControllerPointerFocus(
			bottomMenu, menuButton)
			&& bottomMenu->controllerFocusedElement() == menuButton,
		resourcePack,
		"establishes the real Bottom menu-button navigation anchor");
	ok = checkPack(
		menuController.handleUIAction(UIAction::NavigateDown)
			&& bottomMenu->isControllerFocusActive()
			&& bottomMenu->controllerFocusedElement() == quickSlot,
		resourcePack,
		"moves from a Bottom menu button to a quick slot in the same owner")
		&& ok;
	ok = checkPack(
		menuController.handleUIAction(UIAction::NavigateUp)
			&& bottomMenu->isControllerFocusActive()
			&& bottomMenu->controllerFocusedElement() == menuButton,
		resourcePack,
		"moves from a Bottom quick slot back to a menu button in the same owner")
		&& ok;

	for (const CandidateState& state : savedStates)
	{
		state.element->visible = state.visible;
		state.element->activated = state.activated;
		state.element->rect = state.rect;
	}
	bottomMenu->deactivateControllerFocus();
	return ok;
}

bool testYycsBottomColumnSeam(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	if (resourcePack.gameType != GAME_YYCS || gameManager.global.feature.qingyuUi)
	{
		return true;
	}
	const auto& bottomMenu = gameManager.menu->bottomMenu;
	const auto& columnMenu = gameManager.menu->columnMenu;
	if (resourcePack.id == "JIAN_ZHI_YUAN_1_HD"
		|| resourcePack.id == "JIAN_ZHI_YUAN_2_HD"
		|| resourcePack.id == "JIAN_ZHI_YUAN_3_HD"
		|| resourcePack.id == "JIAN_ZHI_YUAN_4_HD"
		|| resourcePack.id == "JIAN_ZHI_YUAN_5_HD"
		|| resourcePack.id == "JIAN_ZHI_YUAN_6_HD")
	{
		int windowWidth = 0;
		int windowHeight = 0;
		Engine::getInstance()->getWindowSize(windowWidth, windowHeight);
		bool ok = checkPack(
			bottomMenu != nullptr && columnMenu != nullptr
				&& bottomMenu->rect.w == 422
				&& bottomMenu->rect.x == (windowWidth - 422) / 2 + 102
				&& columnMenu->rect.w == 218
				&& columnMenu->rect.x == windowWidth / 2 - 320,
			resourcePack,
			"places the MOD Bottom and Column panels using its source UI settings");
		const auto& menu = gameManager.menu;
		for (const PElement& panel : { PElement(menu->equipMenu), PElement(menu->stateMenu),
			PElement(menu->practiceMenu), PElement(menu->buySellMenu) })
		{
			ok = checkPack(panel != nullptr && panel->rect.y == 0
				&& panel->rect.x == 0,
				resourcePack, "left menu retains the original fixed top-left anchor") && ok;
		}
		for (const PElement& panel : { PElement(menu->goodsMenu), PElement(menu->magicMenu),
			PElement(menu->memoMenu) })
		{
			ok = checkPack(panel != nullptr && panel->rect.y == 0
				&& panel->rect.x + panel->rect.w == windowWidth,
				resourcePack, "right menu follows the viewport's right edge with fixed top margin") && ok;
		}
		return ok;
	}
	return checkPack(
		bottomMenu != nullptr
			&& columnMenu != nullptr
			&& columnMenu->rect.x + columnMenu->rect.w
				== bottomMenu->rect.x,
		resourcePack,
		"places the YYCS Bottom panel flush against the Column panel");
}

Point elementCenter(const PElement& element)
{
	return {
		element->rect.x + element->rect.w / 2,
		element->rect.y + element->rect.h / 2
	};
}

bool candidateCenterLiesInDirection(
	const Rect& source,
	const Rect& candidate,
	UIFocusDirection direction)
{
	const long long sourceCenterX =
		static_cast<long long>(source.x) + source.w / 2;
	const long long sourceCenterY =
		static_cast<long long>(source.y) + source.h / 2;
	const long long candidateCenterX =
		static_cast<long long>(candidate.x) + candidate.w / 2;
	const long long candidateCenterY =
		static_cast<long long>(candidate.y) + candidate.h / 2;
	switch (direction)
	{
	case UIFocusDirection::Up:
		return candidateCenterY < sourceCenterY;
	case UIFocusDirection::Down:
		return candidateCenterY > sourceCenterY;
	case UIFocusDirection::Left:
		return candidateCenterX < sourceCenterX;
	case UIFocusDirection::Right:
		return candidateCenterX > sourceCenterX;
	}
	return false;
}

bool sameRect(const Rect& left, const Rect& right)
{
	return left.x == right.x && left.y == right.y
		&& left.w == right.w && left.h == right.h;
}

bool hasFullyCoveredCandidate(const std::vector<PElement>& candidates)
{
	for (std::size_t candidateIndex = 0;
		candidateIndex < candidates.size();
		candidateIndex++)
	{
		const PElement& candidate = candidates[candidateIndex];
		if (candidate == nullptr || candidate->rect.w <= 0
			|| candidate->rect.h <= 0)
		{
			continue;
		}
		for (std::size_t coveringIndex = 0;
			coveringIndex < candidates.size();
			coveringIndex++)
		{
			const PElement& covering = candidates[coveringIndex];
			if (coveringIndex == candidateIndex || covering == nullptr
				|| covering->rect.w <= 0 || covering->rect.h <= 0)
			{
				continue;
			}
			if (covering->rect.x <= candidate->rect.x
				&& covering->rect.y <= candidate->rect.y
				&& covering->rect.x + covering->rect.w
					>= candidate->rect.x + candidate->rect.w
				&& covering->rect.y + covering->rect.h
					>= candidate->rect.y + candidate->rect.h)
			{
				std::cerr << "COVERED candidate=" << candidate->name << " rect=" << candidate->rect.x
					<< ',' << candidate->rect.y << ',' << candidate->rect.w << ',' << candidate->rect.h
					<< " covering=" << covering->name << " rect=" << covering->rect.x
					<< ',' << covering->rect.y << ',' << covering->rect.w << ',' << covering->rect.h << '\n';
				return true;
			}
		}
	}
	return false;
}

struct PhysicalNavigationOwner
{
	std::string name;
	PElement element;
	ControllerFocusParticipant* participant = nullptr;
	std::vector<PElement> candidates;
};

struct PhysicalNavigationCandidate
{
	std::size_t ownerIndex = 0;
	PElement element;
};

std::vector<PhysicalNavigationOwner> collectPhysicalNavigationOwners(
	MenuController& menuController)
{
	std::vector<PhysicalNavigationOwner> owners;
	std::set<const Element*> registeredOwners;
	const std::vector<PElement> productionCandidates =
		GamepadRPGMenuActionsTestAccess::
			collectVisibleControllerFocusCandidates(menuController);
	std::set<const Element*> productionCandidateSet;
	for (const PElement& candidate : productionCandidates)
	{
		if (candidate != nullptr)
		{
			productionCandidateSet.insert(candidate.get());
		}
	}
	auto addOwner =
		[&owners, &registeredOwners, &productionCandidateSet](
			const std::string& name,
			const PElement& element,
			ControllerFocusParticipant* participant)
	{
		if (element == nullptr || participant == nullptr
			|| !element->visible || !element->activated
			|| !registeredOwners.insert(element.get()).second)
		{
			return;
		}
		std::vector<PElement> candidates;
		for (const PElement& candidate :
			participant->controllerFocusCandidates())
		{
			if (isUIFocusElementAvailable(candidate)
				&& productionCandidateSet.find(candidate.get())
					!= productionCandidateSet.end()
				&& std::find(
					candidates.begin(), candidates.end(), candidate)
					== candidates.end())
			{
				candidates.push_back(candidate);
			}
		}
		if (!candidates.empty())
		{
			owners.push_back(
				{ name, element, participant, std::move(candidates) });
		}
	};

	addOwner(
		"State",
		menuController.stateMenu,
		menuController.stateMenu.get());
	addOwner(
		"Equip",
		menuController.equipMenu,
		menuController.equipMenu.get());
	addOwner(
		"Practice",
		menuController.practiceMenu,
		menuController.practiceMenu.get());
	addOwner(
		"PartnerHead",
		menuController.partnerHeadMenu,
		menuController.partnerHeadMenu.get());
	addOwner(
		"PartnerEquip",
		menuController.partnerEquipMenu,
		menuController.partnerEquipMenu.get());
	addOwner(
		"Goods",
		menuController.goodsMenu,
		menuController.goodsMenu.get());
	addOwner(
		"Magic",
		menuController.magicMenu,
		menuController.magicMenu.get());
	addOwner(
		"Memo",
		menuController.memoMenu,
		menuController.memoMenu.get());
	addOwner(
		"Bottom",
		menuController.bottomMenu,
		menuController.bottomMenu.get());
	addOwner(
		"Top",
		menuController.topMenu,
		menuController.topMenu.get());
	addOwner(
		"Map",
		menuController.mapThumbnailMenu,
		menuController.mapThumbnailMenu.get());
	return owners;
}

int findPhysicalNavigationCandidate(
	const std::vector<PhysicalNavigationCandidate>& candidates,
	const PElement& element)
{
	for (std::size_t index = 0; index < candidates.size(); index++)
	{
		if (candidates[index].element == element)
		{
			return static_cast<int>(index);
		}
	}
	return -1;
}

int findActivePhysicalNavigationCandidate(
	const std::vector<PhysicalNavigationOwner>& owners,
	const std::vector<PhysicalNavigationCandidate>& candidates,
	int& activeOwnerIndex)
{
	activeOwnerIndex = -1;
	PElement focusedElement;
	for (std::size_t ownerIndex = 0; ownerIndex < owners.size(); ownerIndex++)
	{
		if (!owners[ownerIndex].participant->isControllerFocusActive())
		{
			continue;
		}
		if (activeOwnerIndex >= 0)
		{
			activeOwnerIndex = -2;
			return -1;
		}
		activeOwnerIndex = static_cast<int>(ownerIndex);
		focusedElement =
			owners[ownerIndex].participant->controllerFocusedElement();
	}
	return activeOwnerIndex >= 0
		? findPhysicalNavigationCandidate(candidates, focusedElement)
		: -1;
}

SDL_GamepadButton physicalButtonForDirection(UIFocusDirection direction)
{
	switch (direction)
	{
	case UIFocusDirection::Up:
		return SDL_GAMEPAD_BUTTON_DPAD_UP;
	case UIFocusDirection::Down:
		return SDL_GAMEPAD_BUTTON_DPAD_DOWN;
	case UIFocusDirection::Left:
		return SDL_GAMEPAD_BUTTON_DPAD_LEFT;
	case UIFocusDirection::Right:
		return SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
	}
	return SDL_GAMEPAD_BUTTON_INVALID;
}

GameInput::InputAction physicalActionForDirection(
	UIFocusDirection direction)
{
	switch (direction)
	{
	case UIFocusDirection::Up:
		return GameInput::InputAction::NavigateUp;
	case UIFocusDirection::Down:
		return GameInput::InputAction::NavigateDown;
	case UIFocusDirection::Left:
		return GameInput::InputAction::NavigateLeft;
	case UIFocusDirection::Right:
		return GameInput::InputAction::NavigateRight;
	}
	return GameInput::InputAction::Count;
}

bool verifyPhysicalVisibleMenuNavigationGraph(
	const ResourcePackExpectation& resourcePack,
	const std::string& scenario,
	GameManager& gameManager,
	VirtualGamepadTest::VirtualGamepad& gamepad,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver)
{
	MenuController& menuController = *gameManager.menu;
	const std::vector<PhysicalNavigationOwner> owners =
		collectPhysicalNavigationOwners(menuController);
	if (!checkPack(
		!owners.empty(),
		resourcePack,
		scenario + " exposes at least one physical navigation owner"))
	{
		return false;
	}

	std::vector<PhysicalNavigationCandidate> candidates;
	std::set<const Element*> registeredCandidates;
	for (std::size_t ownerIndex = 0; ownerIndex < owners.size(); ownerIndex++)
	{
		for (const PElement& candidate : owners[ownerIndex].candidates)
		{
			if (!registeredCandidates.insert(candidate.get()).second)
			{
				return checkPack(
					false,
					resourcePack,
					scenario
						+ " registers a candidate under more than one owner");
			}
			candidates.push_back({ ownerIndex, candidate });
		}
	}
	if (!checkPack(
		!candidates.empty()
			&& !hasFullyCoveredCandidate([&candidates]()
			{
				std::vector<PElement> elements;
				for (const PhysicalNavigationCandidate& candidate :
					candidates)
				{
					elements.push_back(candidate.element);
				}
				return elements;
			}()),
		resourcePack,
		scenario
			+ " exposes unique production candidates without one candidate"
			" fully covering another"))
	{
		return false;
	}

	std::vector<std::set<std::size_t>> edges(candidates.size());
	const std::array<UIFocusDirection, 4> directions =
	{
		UIFocusDirection::Up,
		UIFocusDirection::Down,
		UIFocusDirection::Left,
		UIFocusDirection::Right
	};
	constexpr int NavigationProbeStepLimit = 96;
	bool graphValid = true;
	std::string graphFailure;
	for (std::size_t sourceIndex = 0;
		sourceIndex < candidates.size() && graphValid;
		sourceIndex++)
	{
		for (UIFocusDirection direction : directions)
		{
			const PhysicalNavigationCandidate& source =
				candidates[sourceIndex];
			const PhysicalNavigationOwner& sourceOwner =
				owners[source.ownerIndex];
			if (menuController.mapThumbnailMenu != nullptr
				&& menuController.mapThumbnailMenu->visible)
			{
				// Reset the cursor before every edge probe so a previous map
				// boundary walk cannot influence this source/direction pair.
				menuController.setMapThumbnailVisible(false);
				menuController.setMapThumbnailVisible(true);
			}
			if (!menuController.adoptControllerPointerFocus(
				sourceOwner.element, source.element))
			{
				graphValid = false;
				graphFailure = "cannot seed " + sourceOwner.name
					+ " candidate " + std::to_string(sourceIndex);
				break;
			}

			int previousCandidateIndex = static_cast<int>(sourceIndex);
			for (int step = 0; step < NavigationProbeStepLimit; step++)
			{
				bool actionPressed = false;
				HeadlessPhysicalInputTest::FrameCallbacks callbacks;
				callbacks.afterInputUpdate =
					[&actionPressed, direction](
						const GameInput::PhysicalInputManager& inputManager)
				{
					actionPressed = inputManager.wasActionPressed(
						physicalActionForDirection(direction));
				};
				gameManager.player->cancelQueuedInteraction(false);
				gameManager.player->nextAction = nullptr;
				const bool handled = frameDriver.tapButton(
					gamepad,
					physicalButtonForDirection(direction),
					callbacks);
				int activeOwnerIndex = -1;
				const int currentCandidateIndex =
					findActivePhysicalNavigationCandidate(
						owners, candidates, activeOwnerIndex);
				if (!actionPressed || activeOwnerIndex < 0
					|| currentCandidateIndex < 0
					|| gameManager.player->nextAction != nullptr)
				{
					graphValid = false;
					graphFailure = sourceOwner.name + " "
						+ std::to_string(sourceIndex) + " direction "
						+ std::to_string(static_cast<int>(direction))
						+ " lost physical focus or leaked into world";
					break;
				}
				edges[static_cast<std::size_t>(previousCandidateIndex)].insert(
					static_cast<std::size_t>(currentCandidateIndex));
				if (currentCandidateIndex != previousCandidateIndex
					&& !candidateCenterLiesInDirection(
						candidates[static_cast<std::size_t>(
							previousCandidateIndex)].element->rect,
						candidates[static_cast<std::size_t>(
							currentCandidateIndex)].element->rect,
						direction))
				{
					graphValid = false;
					graphFailure = "physical focus movement contradicts the displayed direction; source="
						+ candidates[static_cast<std::size_t>(previousCandidateIndex)].element->name
						+ "; target=" + candidates[static_cast<std::size_t>(currentCandidateIndex)].element->name
						+ "; direction=" + std::to_string(static_cast<int>(direction));
					break;
				}
				const bool crossedOwner =
					activeOwnerIndex
						!= static_cast<int>(source.ownerIndex);
				if (crossedOwner)
				{
					const Rect& sourceRect = candidates[
						static_cast<std::size_t>(
							previousCandidateIndex)].element->rect;
					const Rect& destinationRect = candidates[
						static_cast<std::size_t>(
							currentCandidateIndex)].element->rect;
					if (!scoreUIFocusSpatialCandidate(
						sourceRect,
						destinationRect,
						direction,
						static_cast<std::size_t>(
							currentCandidateIndex)))
					{
						graphValid = false;
						graphFailure =
							"owner boundary contradicts the displayed direction";
					}
					break;
				}
				if (!handled
					&& currentCandidateIndex == previousCandidateIndex)
				{
					break;
				}
				previousCandidateIndex = currentCandidateIndex;
			}
		}
	}

	std::string missingPaths;
	if (graphValid)
	{
		for (std::size_t sourceIndex = 0;
			sourceIndex < candidates.size();
			sourceIndex++)
		{
			std::set<std::size_t> reachable = { sourceIndex };
			std::queue<std::size_t> pending;
			pending.push(sourceIndex);
			while (!pending.empty())
			{
				const std::size_t current = pending.front();
				pending.pop();
				for (std::size_t destination : edges[current])
				{
					if (reachable.insert(destination).second)
					{
						pending.push(destination);
					}
				}
			}
			if (reachable.size() == candidates.size())
			{
				continue;
			}
			if (!missingPaths.empty())
			{
				missingPaths += ",";
			}
			missingPaths += std::to_string(sourceIndex) + ":"
				+ std::to_string(
					candidates.size() - reachable.size());
		}
	}
	const bool ok = checkPack(
		graphValid && missingPaths.empty(),
		resourcePack,
		scenario
			+ " physical D-pad graph reaches every production candidate"
			+ (graphValid ? "" : "; failure=" + graphFailure)
			+ (missingPaths.empty()
				? ""
				: "; missing-count-by-source=" + missingPaths));
	if (ok)
	{
		std::cout << "GAMEPAD_MENU_COVERAGE pack=" << resourcePack.id
			<< " scenario=" << scenario
			<< " owners=" << owners.size()
			<< " candidates=" << candidates.size()
			<< " probes=" << candidates.size() * directions.size()
			<< '\n';
	}
	return ok;
}

struct PhysicalModalNavigationGroup
{
	std::string name;
	std::vector<PElement> candidates;
};

struct PhysicalModalCandidateLocation
{
	int groupIndex = -1;
	int candidateIndex = -1;
	int flattenedIndex = -1;
};

struct PhysicalModalActionObservation
{
	bool semanticActionPressed = false;
	bool semanticInputBlocked = false;
	bool worldActionQueued = false;
	bool worldTargetChanged = false;
};

PhysicalModalCandidateLocation findPhysicalModalCandidate(
	const std::vector<PhysicalModalNavigationGroup>& groups,
	const PElement& element)
{
	int flattenedIndex = 0;
	for (std::size_t groupIndex = 0; groupIndex < groups.size();
		groupIndex++)
	{
		for (std::size_t candidateIndex = 0;
			candidateIndex < groups[groupIndex].candidates.size();
			candidateIndex++, flattenedIndex++)
		{
			if (groups[groupIndex].candidates[candidateIndex] == element)
			{
				return
				{
					static_cast<int>(groupIndex),
					static_cast<int>(candidateIndex),
					flattenedIndex,
				};
			}
		}
	}
	return {};
}

PElement findPresentedPhysicalModalCandidate(
	const std::vector<PhysicalModalNavigationGroup>& groups)
{
	PElement focusedElement;
	for (const PhysicalModalNavigationGroup& group : groups)
	{
		for (const PElement& candidate : group.candidates)
		{
			if (candidate == nullptr || !candidate->isFocused())
			{
				continue;
			}
			if (focusedElement != nullptr)
			{
				return nullptr;
			}
			focusedElement = candidate;
		}
	}
	return focusedElement;
}

struct PhysicalModalReferenceScore
{
	int directionConeTier = 1;
	long long edgeDistanceSquared = 0;
	long long crossAxisEdgeGap = 0;
	long long centerDistanceSquared = 0;
	std::size_t fixtureOrder = 0;
};

long long physicalModalReferenceIntervalGap(
	long long firstBegin,
	long long firstEnd,
	long long secondBegin,
	long long secondEnd)
{
	if (firstEnd < secondBegin)
	{
		return secondBegin - firstEnd;
	}
	if (secondEnd < firstBegin)
	{
		return firstBegin - secondEnd;
	}
	return 0;
}

std::optional<PhysicalModalReferenceScore>
	makePhysicalModalReferenceScore(
		const Rect& source,
		const Rect& candidate,
		UIFocusDirection direction,
		std::size_t fixtureOrder)
{
	const long long sourceCenterX =
		static_cast<long long>(source.x) + source.w / 2;
	const long long sourceCenterY =
		static_cast<long long>(source.y) + source.h / 2;
	const long long candidateCenterX =
		static_cast<long long>(candidate.x) + candidate.w / 2;
	const long long candidateCenterY =
		static_cast<long long>(candidate.y) + candidate.h / 2;
	const long long deltaX = candidateCenterX - sourceCenterX;
	const long long deltaY = candidateCenterY - sourceCenterY;
	const long long sourceLeft = source.x;
	const long long sourceTop = source.y;
	const long long sourceRight = sourceLeft + source.w;
	const long long sourceBottom = sourceTop + source.h;
	const long long candidateLeft = candidate.x;
	const long long candidateTop = candidate.y;
	const long long candidateRight = candidateLeft + candidate.w;
	const long long candidateBottom = candidateTop + candidate.h;

	long long forwardCenterDistance = 0;
	long long crossAxisCenterDistance = 0;
	long long forwardEdgeGap = 0;
	long long crossAxisEdgeGap = 0;
	switch (direction)
	{
	case UIFocusDirection::Up:
		forwardCenterDistance = -deltaY;
		crossAxisCenterDistance = std::abs(deltaX);
		forwardEdgeGap = std::max(
			0LL, sourceTop - candidateBottom);
		crossAxisEdgeGap = physicalModalReferenceIntervalGap(
			sourceLeft, sourceRight, candidateLeft, candidateRight);
		break;
	case UIFocusDirection::Down:
		forwardCenterDistance = deltaY;
		crossAxisCenterDistance = std::abs(deltaX);
		forwardEdgeGap = std::max(
			0LL, candidateTop - sourceBottom);
		crossAxisEdgeGap = physicalModalReferenceIntervalGap(
			sourceLeft, sourceRight, candidateLeft, candidateRight);
		break;
	case UIFocusDirection::Left:
		forwardCenterDistance = -deltaX;
		crossAxisCenterDistance = std::abs(deltaY);
		forwardEdgeGap = std::max(
			0LL, sourceLeft - candidateRight);
		crossAxisEdgeGap = physicalModalReferenceIntervalGap(
			sourceTop, sourceBottom, candidateTop, candidateBottom);
		break;
	case UIFocusDirection::Right:
		forwardCenterDistance = deltaX;
		crossAxisCenterDistance = std::abs(deltaY);
		forwardEdgeGap = std::max(
			0LL, candidateLeft - sourceRight);
		crossAxisEdgeGap = physicalModalReferenceIntervalGap(
			sourceTop, sourceBottom, candidateTop, candidateBottom);
		break;
	}
	if (forwardCenterDistance <= 0)
	{
		return std::nullopt;
	}

	PhysicalModalReferenceScore score;
	score.directionConeTier =
		crossAxisCenterDistance <= forwardCenterDistance ? 0 : 1;
	score.edgeDistanceSquared =
		forwardEdgeGap * forwardEdgeGap
		+ crossAxisEdgeGap * crossAxisEdgeGap;
	score.crossAxisEdgeGap = crossAxisEdgeGap;
	score.centerDistanceSquared =
		deltaX * deltaX + deltaY * deltaY;
	score.fixtureOrder = fixtureOrder;
	return score;
}

bool physicalModalReferenceScoreIsBetter(
	const PhysicalModalReferenceScore& candidate,
	const PhysicalModalReferenceScore& current)
{
	if (candidate.directionConeTier != current.directionConeTier)
	{
		return candidate.directionConeTier < current.directionConeTier;
	}
	if (candidate.edgeDistanceSquared != current.edgeDistanceSquared)
	{
		return candidate.edgeDistanceSquared < current.edgeDistanceSquared;
	}
	if (candidate.crossAxisEdgeGap != current.crossAxisEdgeGap)
	{
		return candidate.crossAxisEdgeGap < current.crossAxisEdgeGap;
	}
	if (candidate.centerDistanceSquared != current.centerDistanceSquared)
	{
		return candidate.centerDistanceSquared
			< current.centerDistanceSquared;
	}
	return candidate.fixtureOrder < current.fixtureOrder;
}

int physicalModalDirectionalDestination(
	const PhysicalModalNavigationGroup& group,
	int sourceIndex,
	UIFocusDirection direction)
{
	if (sourceIndex < 0
		|| sourceIndex >= static_cast<int>(group.candidates.size()))
	{
		return -1;
	}
	const PElement& source = group.candidates[
		static_cast<std::size_t>(sourceIndex)];
	if (source == nullptr)
	{
		return -1;
	}
	std::optional<PhysicalModalReferenceScore> bestScore;
	int destinationIndex = sourceIndex;
	for (std::size_t candidateIndex = 0;
		candidateIndex < group.candidates.size(); candidateIndex++)
	{
		const PElement& candidate = group.candidates[candidateIndex];
		if (static_cast<int>(candidateIndex) == sourceIndex
			|| !isUIFocusElementAvailable(candidate))
		{
			continue;
		}
		const std::optional<PhysicalModalReferenceScore> score =
			makePhysicalModalReferenceScore(
				source->rect, candidate->rect, direction, candidateIndex);
		if (score
			&& (!bestScore
				|| physicalModalReferenceScoreIsBetter(
					*score, *bestScore)))
		{
			bestScore = score;
			destinationIndex = static_cast<int>(candidateIndex);
		}
	}
	return destinationIndex;
}

std::vector<UIFocusDirection> findPhysicalModalDirectionPath(
	const PhysicalModalNavigationGroup& group,
	int sourceIndex,
	int destinationIndex)
{
	if (sourceIndex < 0 || destinationIndex < 0
		|| sourceIndex >= static_cast<int>(group.candidates.size())
		|| destinationIndex >= static_cast<int>(group.candidates.size()))
	{
		return {};
	}
	if (sourceIndex == destinationIndex)
	{
		return {};
	}
	const std::array<UIFocusDirection, 4> directions =
	{
		UIFocusDirection::Up,
		UIFocusDirection::Down,
		UIFocusDirection::Left,
		UIFocusDirection::Right,
	};
	std::vector<int> previous(group.candidates.size(), -1);
	std::vector<UIFocusDirection> previousDirection(
		group.candidates.size(), UIFocusDirection::Up);
	std::queue<int> pending;
	previous[static_cast<std::size_t>(sourceIndex)] = sourceIndex;
	pending.push(sourceIndex);
	while (!pending.empty()
		&& previous[static_cast<std::size_t>(destinationIndex)] < 0)
	{
		const int currentIndex = pending.front();
		pending.pop();
		for (UIFocusDirection direction : directions)
		{
			const int nextIndex = physicalModalDirectionalDestination(
				group, currentIndex, direction);
			if (nextIndex < 0 || nextIndex == currentIndex
				|| previous[static_cast<std::size_t>(nextIndex)] >= 0)
			{
				continue;
			}
			previous[static_cast<std::size_t>(nextIndex)] = currentIndex;
			previousDirection[static_cast<std::size_t>(nextIndex)] =
				direction;
			pending.push(nextIndex);
		}
	}
	if (previous[static_cast<std::size_t>(destinationIndex)] < 0)
	{
		return {};
	}
	std::vector<UIFocusDirection> reversePath;
	for (int currentIndex = destinationIndex;
		currentIndex != sourceIndex;
		currentIndex = previous[static_cast<std::size_t>(currentIndex)])
	{
		reversePath.push_back(
			previousDirection[static_cast<std::size_t>(currentIndex)]);
	}
	return std::vector<UIFocusDirection>(
		reversePath.rbegin(), reversePath.rend());
}

PhysicalModalActionObservation tapPhysicalModalAction(
	VirtualGamepadTest::VirtualGamepad& gamepad,
	SDL_GamepadButton button,
	GameInput::InputAction semanticAction,
	GameManager& gameManager,
	HeadlessPhysicalInputTest::FrameDriver& frameDriver)
{
	PhysicalModalActionObservation observation;
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	const int npcClickIndexBefore = gameManager.npcManager->clickIndex;
	const int objectClickIndexBefore = gameManager.objectManager->clickIndex;
	HeadlessPhysicalInputTest::FrameCallbacks callbacks;
	callbacks.afterInputUpdate =
		[&observation, semanticAction](
			const GameInput::PhysicalInputManager& inputManager)
	{
		observation.semanticActionPressed =
			observation.semanticActionPressed
			|| inputManager.wasActionPressed(semanticAction);
	};
	callbacks.afterDispatch =
		[&gameManager, &observation](bool semanticInputBlocked)
	{
		observation.semanticInputBlocked =
			observation.semanticInputBlocked || semanticInputBlocked;
		observation.worldActionQueued =
			observation.worldActionQueued
			|| gameManager.player->nextAction != nullptr;
	};
	frameDriver.tapButton(gamepad, button, callbacks, callbacks);
	observation.worldActionQueued =
		observation.worldActionQueued
		|| gameManager.player->nextAction != nullptr;
	observation.worldTargetChanged =
		gameManager.npcManager->clickIndex != npcClickIndexBefore
		|| gameManager.objectManager->clickIndex != objectClickIndexBefore;
	return observation;
}

bool verifyPhysicalModalCandidateNavigation(
	const ResourcePackExpectation& resourcePack,
	const std::string& scenario,
	GameManager& gameManager,
	const PElement& runningOwner,
	const std::vector<PhysicalModalNavigationGroup>& groups,
	int expectedCandidateCount,
	int defaultGroupIndex,
	const std::function<PElement()>& focusedElement,
	const std::function<bool()>& ownerInvariant)
{
	bool ok = videoSubsystemIsStopped(
		resourcePack.id + " " + scenario + " starts");
	if (runningOwner == nullptr || groups.empty()
		|| defaultGroupIndex < 0
		|| defaultGroupIndex >= static_cast<int>(groups.size())
		|| groups[static_cast<std::size_t>(defaultGroupIndex)]
			.candidates.empty())
	{
		return checkPack(
			false,
			resourcePack,
			scenario + " has a valid physical modal owner and default pane");
	}

	int candidateCount = 0;
	std::set<const Element*> registeredCandidates;
	bool candidateSetValid = true;
	for (const PhysicalModalNavigationGroup& group : groups)
	{
		if (group.candidates.empty())
		{
			candidateSetValid = false;
		}
		for (const PElement& candidate : group.candidates)
		{
			candidateCount++;
			candidateSetValid = candidateSetValid
				&& isUIFocusElementAvailable(candidate)
				&& registeredCandidates.insert(candidate.get()).second;
		}
	}
	if (!checkPack(
		candidateSetValid && candidateCount == expectedCandidateCount,
		resourcePack,
		scenario + " exposes one unique modal owner with exactly "
			+ std::to_string(expectedCandidateCount)
			+ " available candidates"))
	{
		return false;
	}

	const std::array<UIFocusDirection, 4> directions =
	{
		UIFocusDirection::Up,
		UIFocusDirection::Down,
		UIFocusDirection::Left,
		UIFocusDirection::Right,
	};
	std::vector<std::set<std::size_t>> edges(
		static_cast<std::size_t>(candidateCount));
	int directionProbeCount = 0;
	int paneTransitionCount = 0;
	bool traversalValid = true;
	std::string traversalFailure;
	{
		VirtualGamepadTest::SDLSession sdlSession;
		const std::string gamepadName =
			resourcePack.id + " " + scenario + " Pad";
		VirtualGamepadTest::VirtualGamepad gamepad(gamepadName.c_str());
		gamepad.setAxis(
			SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
		gamepad.setAxis(
			SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
		HeadlessPhysicalInputTest::ScopedRunningOwner runningScope(
			runningOwner);
		auto& inputManager =
			const_cast<GameInput::PhysicalInputManager&>(
				Engine::getInstance()->inputActions());
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
			inputManager);
		if (!inputScope.isInitialized())
		{
			traversalValid = false;
			traversalFailure = "cannot initialize physical input";
		}
		else
		{
			std::uint64_t nowMilliseconds = SDL_GetTicks();
			HeadlessPhysicalInputTest::FrameDriver frameDriver(
				inputManager,
				nowMilliseconds,
				[]()
				{
					return dispatchPhysicalUIActions(
						Engine::getInstance());
				},
				[&gameManager]()
				{
					gameManager.controller->processPhysicalInputFrame();
				});

			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true);
			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false);
			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			if (inputManager.activeGamepadID() != gamepad.id())
			{
				traversalValid = false;
				traversalFailure = "cannot claim the virtual gamepad";
			}
			inputManager.releaseForContextTransition();
			frameDriver.runFrame();
			frameDriver.runFrame();

			auto performAction =
				[&](SDL_GamepadButton button,
					GameInput::InputAction semanticAction,
					const std::string& actionName,
					PElement& destination) -> bool
			{
				const PElement source = focusedElement();
				const PhysicalModalCandidateLocation sourceLocation =
					findPhysicalModalCandidate(groups, source);
				const PhysicalModalActionObservation observation =
					tapPhysicalModalAction(
						gamepad,
						button,
						semanticAction,
						gameManager,
						frameDriver);
				destination = focusedElement();
				const PhysicalModalCandidateLocation destinationLocation =
					findPhysicalModalCandidate(groups, destination);
				if (!observation.semanticActionPressed
					|| observation.worldActionQueued
					|| observation.worldTargetChanged
					|| destinationLocation.flattenedIndex < 0
					|| !ownerInvariant()
					|| gameManager.menu == nullptr
					|| !gameManager.menu->blocksWorldInput())
				{
					traversalFailure = actionName
						+ " lost the modal owner/candidate or leaked into world"
						+ "; source="
						+ std::to_string(sourceLocation.flattenedIndex)
						+ "; destination="
						+ std::to_string(
							destinationLocation.flattenedIndex)
						+ "; semantic-blocked="
						+ std::to_string(
							observation.semanticInputBlocked ? 1 : 0);
					return false;
				}
				if (sourceLocation.flattenedIndex >= 0)
				{
					edges[static_cast<std::size_t>(
						sourceLocation.flattenedIndex)].insert(
							static_cast<std::size_t>(
								destinationLocation.flattenedIndex));
				}
				return true;
			};

			PElement initialFocus;
			if (traversalValid)
			{
				const PhysicalModalActionObservation initialObservation =
					tapPhysicalModalAction(
						gamepad,
						SDL_GAMEPAD_BUTTON_DPAD_UP,
						GameInput::InputAction::NavigateUp,
						gameManager,
						frameDriver);
				initialFocus = focusedElement();
				const PElement expectedDefault =
					groups[static_cast<std::size_t>(defaultGroupIndex)]
						.candidates.front();
				if (!initialObservation.semanticActionPressed
					|| initialObservation.worldActionQueued
					|| initialObservation.worldTargetChanged
					|| initialFocus != expectedDefault
					|| !ownerInvariant()
					|| !gameManager.menu->blocksWorldInput())
				{
					traversalValid = false;
					traversalFailure =
						"fresh physical D-pad does not retain the real"
						" modal default without world leakage";
				}
			}

			auto navigateToCandidate =
				[&](int targetGroupIndex,
					int targetCandidateIndex) -> bool
			{
				PElement currentFocus = focusedElement();
				PhysicalModalCandidateLocation currentLocation =
					findPhysicalModalCandidate(groups, currentFocus);
				for (std::size_t paneStep = 0;
					currentLocation.groupIndex != targetGroupIndex
						&& paneStep < groups.size();
					paneStep++)
				{
					PElement paneDestination;
					if (!performAction(
						SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
						GameInput::InputAction::NextPanel,
						"physical NextPanel",
						paneDestination))
					{
						return false;
					}
					paneTransitionCount++;
					currentLocation =
						findPhysicalModalCandidate(
							groups, paneDestination);
				}
				if (currentLocation.groupIndex != targetGroupIndex)
				{
					traversalFailure =
						"physical NextPanel cannot reach target modal pane";
					return false;
				}

				const PhysicalModalNavigationGroup& targetGroup =
					groups[static_cast<std::size_t>(targetGroupIndex)];
				const std::vector<UIFocusDirection> path =
					findPhysicalModalDirectionPath(
						targetGroup,
						currentLocation.candidateIndex,
						targetCandidateIndex);
				if (currentLocation.candidateIndex != targetCandidateIndex
					&& path.empty())
				{
					traversalFailure =
						"no displayed D-pad path exists inside modal pane "
						+ targetGroup.name;
					return false;
				}
				int expectedIndex = currentLocation.candidateIndex;
				for (UIFocusDirection direction : path)
				{
					const int pathSourceIndex = expectedIndex;
					expectedIndex =
						physicalModalDirectionalDestination(
							targetGroup, expectedIndex, direction);
					bool reachedExpectedIndex = false;
					for (int scrollRetry = 0; scrollRetry < 96;
						scrollRetry++)
					{
						PElement pathDestination;
						if (!performAction(
							physicalButtonForDirection(direction),
							physicalActionForDirection(direction),
							"physical D-pad path",
							pathDestination))
						{
							return false;
						}
						const PhysicalModalCandidateLocation pathLocation =
							findPhysicalModalCandidate(
								groups, pathDestination);
						if (pathLocation.groupIndex != targetGroupIndex)
						{
							traversalFailure =
								"physical D-pad path leaves the modal pane";
							return false;
						}
						if (pathLocation.candidateIndex == expectedIndex)
						{
							reachedExpectedIndex = true;
							break;
						}
						// SlotGridController gives a top/bottom-row scroll
						// operation priority over spatial movement. The focus
						// therefore remains on the source until repeated fresh
						// physical edges reach the scrollbar boundary.
						if (pathLocation.candidateIndex
							!= pathSourceIndex)
						{
							traversalFailure =
								"physical D-pad path reaches an unexpected"
								" modal candidate; group="
								+ targetGroup.name + "; source="
								+ std::to_string(pathSourceIndex)
								+ "; expected="
								+ std::to_string(expectedIndex)
								+ "; actual="
								+ std::to_string(
									pathLocation.candidateIndex);
							return false;
						}
					}
					if (!reachedExpectedIndex)
					{
						traversalFailure =
							"physical D-pad path cannot pass the modal"
							" scrollbar boundary";
						return false;
					}
				}
				const PhysicalModalCandidateLocation finalLocation =
					findPhysicalModalCandidate(groups, focusedElement());
				return finalLocation.groupIndex == targetGroupIndex
					&& finalLocation.candidateIndex
						== targetCandidateIndex;
			};

			for (std::size_t groupIndex = 0;
				groupIndex < groups.size() && traversalValid;
				groupIndex++)
			{
				for (std::size_t candidateIndex = 0;
					candidateIndex < groups[groupIndex].candidates.size()
						&& traversalValid;
					candidateIndex++)
				{
					for (UIFocusDirection direction : directions)
					{
						if (!navigateToCandidate(
							static_cast<int>(groupIndex),
							static_cast<int>(candidateIndex)))
						{
							traversalValid = false;
							break;
						}
						const int expectedDestinationIndex =
							physicalModalDirectionalDestination(
								groups[groupIndex],
								static_cast<int>(candidateIndex),
								direction);
						PhysicalModalCandidateLocation probeLocation;
						bool reachedReferenceDestination = false;
						for (int scrollRetry = 0;
							scrollRetry < 96;
							scrollRetry++)
						{
							PElement probeDestination;
							if (!performAction(
								physicalButtonForDirection(direction),
								physicalActionForDirection(direction),
								"physical four-direction probe",
								probeDestination))
							{
								traversalValid = false;
								break;
							}
							probeLocation = findPhysicalModalCandidate(
								groups, probeDestination);
							if (probeLocation.groupIndex
								!= static_cast<int>(groupIndex))
							{
								traversalValid = false;
								traversalFailure =
									"physical four-direction probe leaves"
									" the modal pane";
								break;
							}
							if (probeLocation.candidateIndex
								== expectedDestinationIndex)
							{
								reachedReferenceDestination = true;
								break;
							}
							if (probeLocation.candidateIndex
								!= static_cast<int>(candidateIndex))
							{
								traversalValid = false;
								traversalFailure =
									"physical four-direction probe skips"
									" the independent reference neighbour;"
									" group=" + groups[groupIndex].name
									+ "; source="
									+ std::to_string(candidateIndex)
									+ "; expected="
									+ std::to_string(
										expectedDestinationIndex)
									+ "; actual="
									+ std::to_string(
										probeLocation.candidateIndex);
								break;
							}
							// Scrollable logical edges retain the source until
							// fresh physical edges reach the boundary. Keep
							// probing: a permanent no-op is invalid when the
							// independent rectangle oracle has a neighbour.
						}
						if (!traversalValid)
						{
							break;
						}
						if (!reachedReferenceDestination)
						{
							traversalValid = false;
							traversalFailure =
								"physical four-direction probe cannot reach"
								" the independent reference neighbour";
							break;
						}
						if (probeLocation.candidateIndex
								!= static_cast<int>(candidateIndex)
							&& !candidateCenterLiesInDirection(
								groups[groupIndex].candidates[
									candidateIndex]->rect,
								groups[groupIndex].candidates[
									static_cast<std::size_t>(
										probeLocation.candidateIndex)]->rect,
								direction))
						{
							traversalValid = false;
							traversalFailure =
								"physical modal movement contradicts the"
								" displayed direction";
							break;
						}
						directionProbeCount++;
					}
				}
			}

			if (traversalValid
				&& !navigateToCandidate(defaultGroupIndex, 0))
			{
				traversalValid = false;
			}
		}
	}

	ok = videoSubsystemIsStopped(
		resourcePack.id + " " + scenario + " finishes") && ok;
	std::string missingPaths;
	if (traversalValid)
	{
		for (std::size_t sourceIndex = 0;
			sourceIndex < edges.size(); sourceIndex++)
		{
			std::set<std::size_t> reachable = { sourceIndex };
			std::queue<std::size_t> pending;
			pending.push(sourceIndex);
			while (!pending.empty())
			{
				const std::size_t currentIndex = pending.front();
				pending.pop();
				for (std::size_t destinationIndex : edges[currentIndex])
				{
					if (reachable.insert(destinationIndex).second)
					{
						pending.push(destinationIndex);
					}
				}
			}
			if (reachable.size() != edges.size())
			{
				if (!missingPaths.empty())
				{
					missingPaths += ",";
				}
				missingPaths += std::to_string(sourceIndex)
					+ ":" + std::to_string(
						edges.size() - reachable.size());
			}
		}
	}
	const bool graphOk = checkPack(
		ok && traversalValid && missingPaths.empty()
			&& directionProbeCount == expectedCandidateCount * 4
			&& paneTransitionCount >= 2,
		resourcePack,
		scenario
			+ " physically probes all four directions from every candidate"
			" and keeps the single-owner modal graph fully reachable"
			+ (traversalFailure.empty()
				? "" : "; failure=" + traversalFailure)
			+ (missingPaths.empty()
				? "" : "; missing-count-by-source=" + missingPaths));
	if (graphOk)
	{
		std::cout << "GAMEPAD_MODAL_COVERAGE pack=" << resourcePack.id
			<< " scenario=" << scenario
			<< " owners=1 candidates=" << candidateCount
			<< " probes=" << directionProbeCount
			<< " pane-transitions=" << paneTransitionCount
			<< '\n';
	}
	return graphOk;
}

std::vector<PElement> makePhysicalModalCandidates(
	const std::vector<std::shared_ptr<Item>>& items)
{
	std::vector<PElement> candidates;
	candidates.reserve(items.size());
	for (const std::shared_ptr<Item>& item : items)
	{
		candidates.push_back(item);
	}
	return candidates;
}

bool testPhysicalBuySellModalCandidateNavigation(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = true;
	MenuController& menuController = *gameManager.menu;
	BuySellMenu& buySellMenu = *menuController.buySellMenu;
	const std::string productionRoot =
		resourceManager.getActiveResourceRoot();
	const int storeIndex = gameManager.goodsManager.storeBegin();

	menuController.clearMenu();
	gameManager.goodsManager.clearItem();
	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	const bool fixtureLoaded =
		initializeShopGoods(buySellMenu)
		&& loadGoodsInfo(
			gameManager.goodsManager.goodsList[storeIndex],
			PartnerHeadGoodsAFile);
	if (!checkPack(
		fixtureLoaded,
		resourcePack,
		"loads the physical buy-sell modal shop and player-bag fixture"))
	{
		gameManager.goodsManager.clearItem();
		resourceManager.setActiveResourcePackById(resourcePack.id);
		return false;
	}

	buySellMenu.bsKind = bsBuy;
	buySellMenu.numberValid = true;
	buySellMenu.canSellSelfGoods = true;
	buySellMenu.buyPercent = 100;
	buySellMenu.recyclePercent = 100;
	menuController.goodsMenu->visible = true;
	menuController.goodsMenu->updateGoods();
	buySellMenu.addChild(menuController.goodsMenu);
	buySellMenu.visible = true;
	buySellMenu.setRunning(true);
	buySellMenu.updateGoods();
	buySellMenu.clearControllerFocus();
	menuController.goodsMenu->deactivateControllerFocus();

	const std::vector<PhysicalModalNavigationGroup> groups =
	{
		{ "shop", makePhysicalModalCandidates(buySellMenu.item) },
		{ "player-bag",
			makePhysicalModalCandidates(menuController.goodsMenu->item) },
	};
	auto focusedElement = [&groups]()
	{
		return findPresentedPhysicalModalCandidate(groups);
	};
	auto ownerInvariant =
		[&buySellMenu, &menuController]()
	{
		return Element::isCurrentRunOwner(&buySellMenu)
			&& buySellMenu.visible && buySellMenu.activated
			&& menuController.goodsMenu != nullptr
			&& menuController.goodsMenu->visible
			&& !menuController.goodsMenu->isControllerFocusActive();
	};
	ok = verifyPhysicalModalCandidateNavigation(
		resourcePack,
		"buy-sell-shop-player-bag",
		gameManager,
		menuController.buySellMenu,
		groups,
		static_cast<int>(buySellMenu.item.size() + menuController.goodsMenu->item.size()),
		0,
		focusedElement,
		ownerInvariant) && ok;

	buySellMenu.clearControllerFocus();
	buySellMenu.visible = false;
	buySellMenu.setRunning(false);
	if (menuController.upMenu != nullptr)
	{
		menuController.upMenu->addChild(menuController.goodsMenu);
	}
	menuController.goodsMenu->visible = false;
	gameManager.goodsManager.clearItem();
	ok = checkPack(
		resourceManager.setActiveResourcePackById(resourcePack.id),
		resourcePack,
		"restores the production resource root after physical buy-sell"
		" modal navigation") && ok;
	return ok;
}

bool testPhysicalAllVisibleMenuSpatialNavigation(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	bool ok = videoSubsystemIsStopped(
		resourcePack.id
			+ " all-visible-menu physical navigation starts");
	MenuController& menuController = *gameManager.menu;
	VirtualGamepadTest::SDLSession sdlSession;
	const std::string gamepadName = resourcePack.id
		+ " All Visible Menu Navigation Pad";
	VirtualGamepadTest::VirtualGamepad gamepad(gamepadName.c_str());
	gamepad.setAxis(
		SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
	gamepad.setAxis(
		SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
	auto runningRoot =
		std::make_shared<HeadlessRPGMenuUIRoot>(gameManager);
	HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(runningRoot);
	auto& inputManager = const_cast<GameInput::PhysicalInputManager&>(
		Engine::getInstance()->inputActions());
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	if (!checkPack(
		inputScope.isInitialized(),
		resourcePack,
		"initializes physical input for the all-menu navigation sweep"))
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	HeadlessPhysicalInputTest::FrameDriver frameDriver(
		inputManager,
		nowMilliseconds,
		[]()
		{
			return dispatchPhysicalUIActions(Engine::getInstance());
		},
		[&gameManager]()
		{
			gameManager.controller->processPhysicalInputFrame();
		});
	VirtualGamepadTest::runFrame(
		inputManager, nowMilliseconds += 10);
	gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
	VirtualGamepadTest::runFrame(
		inputManager, nowMilliseconds += 10);
	gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false);
	VirtualGamepadTest::runFrame(
		inputManager, nowMilliseconds += 10);
	ok = checkPack(
		inputManager.activeGamepadID() == gamepad.id(),
		resourcePack,
		"claims the all-menu navigation sweep from a fresh physical D-pad edge")
		&& ok;
	inputManager.releaseForContextTransition();
	frameDriver.runFrame();
	frameDriver.runFrame();

	auto prepareBase = [&]()
	{
		menuController.clearMenu();
		menuController.cancelControllerInteraction();
		gameManager.player->cancelQueuedInteraction(false);
		gameManager.player->nextAction = nullptr;
	};
	auto verifyScenario = [&](const std::string& scenario)
	{
		frameDriver.runFrame();
		frameDriver.runFrame();
		ok = verifyPhysicalVisibleMenuNavigationGraph(
			resourcePack,
			scenario,
			gameManager,
			gamepad,
			frameDriver) && ok;
	};

	prepareBase();
	verifyScenario("hud-only");

	prepareBase();
	menuController.toggleStateView();
	menuController.setMapThumbnailVisible(true);
	const bool stateOwnerVisible =
		(menuController.stateMenu != nullptr
			&& menuController.stateMenu->visible)
		|| (menuController.isStateEquipIntegrated()
			&& menuController.equipMenu != nullptr
			&& menuController.equipMenu->visible);
	ok = checkPack(
		stateOwnerVisible,
		resourcePack,
		"opens the standalone State surface or integrated State/Equip owner"
		" beside the physical spatial graph")
		&& ok;
	verifyScenario("state-map-hud");

	prepareBase();
	menuController.toggleEquipView();
	menuController.setMapThumbnailVisible(true);
	ok = checkPack(
		menuController.equipMenu != nullptr
			&& menuController.equipMenu->visible
			&& !menuController.equipMenu->controllerFocusCandidates().empty(),
		resourcePack,
		"opens the production Equip candidate set for the physical sweep")
		&& ok;
	verifyScenario("equip-map-hud");

	prepareBase();
	menuController.togglePracticeView();
	if (menuController.practiceMenu != nullptr
		&& menuController.practiceMenu->visible)
	{
		menuController.setMapThumbnailVisible(true);
		ok = checkPack(
			!menuController.practiceMenu->controllerFocusCandidates().empty(),
			resourcePack,
			"opens the production Practice candidate set for the physical sweep")
			&& ok;
		verifyScenario("practice-map-hud");
	}
	else
	{
		std::cout << "GAMEPAD_MENU_COVERAGE pack=" << resourcePack.id
			<< " scenario=practice-map-hud policy=resource-disabled\n";
	}

	prepareBase();
	menuController.toggleGoodsView();
	menuController.setMapThumbnailVisible(true);
	ok = checkPack(
		menuController.goodsMenu != nullptr
			&& menuController.goodsMenu->visible
			&& !menuController.goodsMenu->controllerFocusCandidates().empty(),
		resourcePack,
		"opens every production Goods slot for the physical sweep")
		&& ok;
	verifyScenario("goods-map-hud");

	prepareBase();
	menuController.toggleMagicView();
	menuController.setMapThumbnailVisible(true);
	const bool magicCandidateOwnerVisible =
		(menuController.magicMenu != nullptr
			&& menuController.magicMenu->visible
			&& !menuController.magicMenu->controllerFocusCandidates().empty())
		|| (menuController.equipMenu != nullptr
			&& menuController.equipMenu->visible
			&& !menuController.equipMenu->controllerFocusCandidates().empty());
	ok = checkPack(
		magicCandidateOwnerVisible,
		resourcePack,
		"opens the standalone or integrated Magic candidate set for the"
		" physical sweep") && ok;
	verifyScenario("magic-map-hud");

	prepareBase();
	gameManager.memo.memo.clear();
	for (int index = 0; index < MEMO_LINE + 4; index++)
	{
		gameManager.memo.memo.push_back(
			"Controller memo navigation line "
			+ std::to_string(index + 1));
	}
	menuController.toggleMemoView();
	menuController.memoMenu->reRange(
		static_cast<int>(gameManager.memo.memo.size()) - 1);
	menuController.memoMenu->reset();
	menuController.setMapThumbnailVisible(true);
	ok = checkPack(
		menuController.memoMenu != nullptr
			&& menuController.memoMenu->visible
			&& !menuController.memoMenu->controllerFocusCandidates().empty(),
		resourcePack,
		"opens the scrollable Memo candidate for the physical sweep")
		&& ok;
	verifyScenario("memo-map-hud");
	gameManager.memo.memo.clear();

	prepareBase();
	if (gameManager.global.feature.partnerCharacterSystem)
	{
		auto equipmentPartner = std::make_shared<NPC>();
		equipmentPartner->kind = nkPartner;
		equipmentPartner->npcName = "Equipment Partner";
		equipmentPartner->canEquip = 1;
		gameManager.npcManager->addNPC(equipmentPartner);
		ok = menuController.openPartnerEquipment(equipmentPartner, false) && ok;
		verifyScenario("shared-partner-equipment-bag-hud");
		if (!menuController.isStateEquipIntegrated())
		{
			menuController.toggleStateView();
			verifyScenario("shared-partner-state-bag-hud");
		}
		gameManager.npcManager->removeNPCOnlyFromList(equipmentPartner);
		menuController.equipMenu->updateGoods();
	}
	prepareBase();

	std::string partnerHeadFixtureName;
	if (gameManager.global.feature.menuResourceProfile == mrpXjxqy)
	{
		partnerHeadFixtureName = "独孤剑";
	}
	else if (gameManager.global.feature.menuResourceProfile == mrpYycs)
	{
		partnerHeadFixtureName = "杨影枫";
	}

	std::shared_ptr<NPC> partner;
	if (gameManager.global.feature.partnerCharacterSystem && gameManager.global.feature.partnerHeadMenu
		&& !partnerHeadFixtureName.empty())
	{
		const std::string partnerHeadAssetPath =
			"asf\\ui\\littlehead\\" + partnerHeadFixtureName + ".asf";
		ok = checkPack(
			File::fileExist(partnerHeadAssetPath),
			resourcePack,
			"resolves the UI-profile-compatible PartnerHead image before"
			" testing its navigation graph") && ok;

		partner = std::make_shared<NPC>();
		partner->kind = nkPartner;
		partner->npcName = partnerHeadFixtureName;
		partner->canEquip = 1;
		partner->level = 10;
		gameManager.npcManager->addNPC(partner);
		menuController.partnerHeadMenu->visible = true;
		menuController.partnerHeadMenu->activated = true;
		menuController.partnerHeadMenu->refreshPartnerButtons();
		prepareBase();
		menuController.partnerHeadMenu->refreshPartnerButtons();
		menuController.setMapThumbnailVisible(true);
		ok = checkPack(
			menuController.partnerHeadMenu->hasControllerPartners()
				&& !menuController.partnerHeadMenu
					->controllerFocusCandidates().empty(),
			resourcePack,
			"opens the UI-profile-compatible production PartnerHead entry"
			" for the physical sweep")
			&& ok;
		verifyScenario("partner-head-map-hud");
		gameManager.npcManager->removeNPCOnlyFromList(partner);
		menuController.partnerHeadMenu->refreshPartnerButtons();
	}
	else
	{
		std::cout << "GAMEPAD_MENU_COVERAGE pack=" << resourcePack.id
			<< " scenario=partner-head-map-hud policy=resource-disabled\n";
	}

	prepareBase();
	gameManager.memo.memo.clear();
	ok = videoSubsystemIsStopped(
		resourcePack.id
			+ " all-visible-menu physical navigation finishes") && ok;
	return ok;
}

bool testOrdinaryControlRightClickWorldIsolation(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	menuController.clearMenu();
	menuController.setMapThumbnailVisible(true);
	auto closeButton = menuController.mapThumbnailMenu != nullptr
		? menuController.mapThumbnailMenu->getComponentByName<Button>(
			"closeButton")
		: nullptr;
	if (!checkPack(
		closeButton != nullptr && closeButton->visible
			&& closeButton->rect.w > 0 && closeButton->rect.h > 0,
		resourcePack,
		"loads the production nonmodal map Button for right-click routing"))
	{
		menuController.clearMenu();
		return false;
	}

	auto npc = std::make_shared<HeadlessRPGPointerNPC>();
	// This fixture supplies stale selection data without a concrete NPC pointer hit.
	npc->rect = {};
	npc->scriptFile = "primary.lua";
	npc->scriptFileRight = "alternate.lua";
	SceneFixtureMembers::replace(*gameManager.npcManager, { npc });
	gameManager.npcManager->clickIndex = 0;
	gameManager.objectManager->objectList.clear();
	gameManager.objectManager->clickIndex = -1;
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	const Point closeCenter = elementCenter(closeButton);
	auto passThroughProbe = std::make_shared<RightButtonPassThroughProbe>();
	gameManager.addChild(passThroughProbe);
	menuController.cancelPointerInteraction();
	dispatchPointerRightDownWithoutMotionThroughElementTree(
		gameManager, closeCenter.x, closeCenter.y);
	bool ok = checkPack(
		gameManager.player->nextAction == nullptr
			&& passThroughProbe->rightButtonDownCount == 0,
		resourcePack,
		"a right-click without prior MouseMotion on the production nonmodal"
		" Button does not also queue the hovered NPC alternate interaction");

	Point uncoveredPosition = {};
	ok = checkPack(
		GamepadRPGMenuActionsTestAccess::findUncoveredPointerPosition(
			menuController, 1024, 768, uncoveredPosition),
		resourcePack,
		"finds ordinary nonmodal menu space that has no concrete pointer hit")
		&& ok;
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	menuController.cancelPointerInteraction();
	dispatchPointerRightDownThroughElementTree(
		gameManager, closeCenter.x, closeCenter.y);
	ok = checkPack(
		closeButton->touchingID == TOUCH_MOUSEID,
		resourcePack,
		"seeds the production Button hover before the stale-hover"
		" pass-through check") && ok;
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	passThroughProbe->rightButtonDownCount = 0;
	dispatchPointerRightDownWithoutMotionThroughElementTree(
		gameManager, uncoveredPosition.x, uncoveredPosition.y);
	ok = checkPack(
		gameManager.player->nextAction == nullptr
			&& passThroughProbe->rightButtonDownCount == 1,
		resourcePack,
		"a stale Button hover does not consume a no-MouseMotion right-click"
		" before it passes through the production GameController") && ok;

	menuController.setMapThumbnailVisible(false);
	if (menuController.topMenu != nullptr)
	{
		const std::vector<PElement> topCandidates =
			menuController.topMenu->controllerFocusCandidates();
		if (!checkPack(
			!topCandidates.empty() && topCandidates.front() != nullptr
				&& std::dynamic_pointer_cast<CheckBox>(
					topCandidates.front()) != nullptr,
			resourcePack,
			"loads a production Top CheckBox for right-click routing"))
		{
			ok = false;
		}
		else
		{
			auto object = std::make_shared<Object>();
			object->position = { 5, 4 };
			object->scriptFile = "primary.lua";
			object->scriptFileRight = "alternate.lua";
			gameManager.objectManager->objectList = { object };
			gameManager.objectManager->clickIndex = 0;
			SceneFixtureMembers::replace(*gameManager.npcManager, {});
			gameManager.npcManager->clickIndex = -1;
			gameManager.player->cancelQueuedInteraction(false);
			gameManager.player->nextAction = nullptr;
			const Point checkCenter = elementCenter(topCandidates.front());
			menuController.cancelPointerInteraction();
			passThroughProbe->rightButtonDownCount = 0;
			dispatchPointerRightDownWithoutMotionThroughElementTree(
				gameManager, checkCenter.x, checkCenter.y);
			ok = checkPack(
				gameManager.player->nextAction == nullptr
					&& passThroughProbe->rightButtonDownCount == 0,
				resourcePack,
				"a right-click without prior MouseMotion on the production"
				" nonmodal CheckBox does not also queue the hovered Object"
				" alternate interaction") && ok;

			gameManager.player->cancelQueuedInteraction(false);
			gameManager.player->nextAction = nullptr;
			menuController.cancelPointerInteraction();
			dispatchPointerRightDownThroughElementTree(
				gameManager, checkCenter.x, checkCenter.y);
			ok = checkPack(
				topCandidates.front()->touchingID == TOUCH_MOUSEID,
				resourcePack,
				"seeds the production CheckBox hover before the stale-hover"
				" pass-through check") && ok;
			gameManager.player->cancelQueuedInteraction(false);
			gameManager.player->nextAction = nullptr;
			passThroughProbe->rightButtonDownCount = 0;
			dispatchPointerRightDownWithoutMotionThroughElementTree(
				gameManager, uncoveredPosition.x, uncoveredPosition.y);
			ok = checkPack(
				gameManager.player->nextAction == nullptr
					&& passThroughProbe->rightButtonDownCount == 1,
				resourcePack,
				"a stale CheckBox hover does not consume a no-MouseMotion"
				" right-click before it passes through the production"
				" GameController") && ok;
		}
	}

	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	SceneFixtureMembers::replace(*gameManager.npcManager, {});
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->objectList.clear();
	gameManager.objectManager->clickIndex = -1;
	gameManager.removeChild(passThroughProbe);
	menuController.clearMenu();
	return ok;
}

bool testSameFrameNPCPointerHit(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	menuController.clearMenu();
	Point pointerPosition = {};
	if (!checkPack(
		GamepadRPGMenuActionsTestAccess::findUncoveredPointerPosition(
			menuController, 1024, 768, pointerPosition),
		resourcePack,
		"finds world space for the same-frame NPC pointer regression"))
	{
		return false;
	}

	auto npc = std::make_shared<HeadlessRPGPointerNPC>();
	npc->rect =
	{
		pointerPosition.x - 8,
		pointerPosition.y - 8,
		16,
		16
	};
	npc->setPosition({ 9, 89 });
	npc->scriptFile = "npc_primary.lua";
	SceneFixtureMembers::replace(*gameManager.npcManager, { npc });
	gameManager.npcManager->addChild(npc);
	gameManager.npcManager->clickIndex = -1;
	gameManager.objectManager->objectList.clear();
	gameManager.objectManager->clickIndex = -1;
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	gameManager.cancelPointerInteraction();

	dispatchPointerDownThroughElementTree(
		gameManager, pointerPosition.x, pointerPosition.y);
	bool ok = checkPack(
		npc->touchingDownID == TOUCH_MOUSEID
			&& gameManager.player->nextAction != nullptr
			&& gameManager.player->nextAction->destGE.lock() == npc
			&& gameManager.player->nextAction->destKind == ndTalk,
		resourcePack,
		"queues the NPC selected by MouseMotion and MouseDown in one frame");

	gameManager.cancelPointerInteraction();
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	gameManager.npcManager->clickIndex = -1;
	gameManager.controller->touchingID = TOUCH_MOUSEID;
	dispatchPointerDownWithoutMotionThroughElementTree(
		gameManager, pointerPosition.x, pointerPosition.y);
	ok = checkPack(
		gameManager.player->nextAction != nullptr
			&& gameManager.player->nextAction->destGE.lock() == npc
			&& gameManager.player->nextAction->destKind == ndTalk,
		resourcePack,
		"prefers the current NPC hit over stale GameController world hover")
		&& ok;

	gameManager.cancelPointerInteraction();
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	gameManager.npcManager->removeChild(npc);
	SceneFixtureMembers::replace(*gameManager.npcManager, {});
	gameManager.npcManager->clickIndex = -1;
	return ok;
}

bool testNestedSystemRunClearsMenuPointerTransaction(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	menuController.clearMenu();
	menuController.setMapThumbnailVisible(true);
	const std::vector<PElement> mapCandidates =
		menuController.mapThumbnailMenu != nullptr
			? menuController.mapThumbnailMenu->controllerFocusCandidates()
			: std::vector<PElement>();
	if (!checkPack(
		mapCandidates.size() == 1 && mapCandidates.front() != nullptr,
		resourcePack,
		"loads the production map hit target for the nested-run transaction"))
	{
		menuController.clearMenu();
		return false;
	}

	const Point mapCenter = elementCenter(mapCandidates.front());
	dispatchPointerDownThroughElementTree(
		gameManager, mapCenter.x, mapCenter.y);
	bool ok = checkPack(
		menuController.ownsPointerTransaction(TOUCH_MOUSEID),
		resourcePack,
		"acquires a production left-button menu transaction before System run");

	auto system = std::make_shared<ImmediateStopSystem>();
	gameManager.addChild(system);
	PElement runningOwner(&gameManager, [](Element*) {});
	{
		HeadlessPhysicalInputTest::ScopedRunningOwner ownerScope(runningOwner);
		system->run();
	}
	gameManager.removeChild(system);
	ok = checkPack(
		!menuController.ownsPointerTransaction(TOUCH_MOUSEID),
		resourcePack,
		"nested System::run clears the outer left-button menu transaction")
		&& ok;

	Engine::getInstance()->pushEvent(AEvent(
		ET_MOUSEUP, MBC_MOUSE_LEFT, mapCenter.x, mapCenter.y, false));
	GamepadRPGMenuActionsTestAccess::dispatchElementEvents(gameManager);
	menuController.clearMenu();
	return ok;
}

bool testTopHUDFocusLifecycle(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	if (menuController.topMenu == nullptr)
	{
		return true;
	}
	menuController.clearMenu();
	const std::vector<PElement> candidates =
		menuController.topMenu->controllerFocusCandidates();
	using TopControlMember = std::shared_ptr<CheckBox> TopMenu::*;
	const std::array<TopControlMember, 6> nonDefaultMembers =
	{
		&TopMenu::optionBtn,
		&TopMenu::notesBtn,
		&TopMenu::magicBtn,
		&TopMenu::goodsBtn,
		&TopMenu::xiulianBtn,
		&TopMenu::equipBtn
	};
	const std::array<TopControlMember, 7> allMembers =
	{
		&TopMenu::stateBtn,
		&TopMenu::equipBtn,
		&TopMenu::xiulianBtn,
		&TopMenu::goodsBtn,
		&TopMenu::magicBtn,
		&TopMenu::notesBtn,
		&TopMenu::optionBtn
	};
	auto configuredTopControls = [&menuController, &allMembers]()
	{
		std::vector<PElement> controls;
		for (TopControlMember member : allMembers)
		{
			const std::shared_ptr<CheckBox>& control =
				menuController.topMenu.get()->*member;
			if (control != nullptr)
			{
				controls.push_back(control);
			}
		}
		return controls;
	};
	const std::vector<PElement> configuredControlsBeforeResize =
		configuredTopControls();
	bool ok = true;
	if (resourcePack.id == "YYCS" && !gameManager.global.feature.qingyuUi)
	{
		ok = checkPack(
			menuController.topMenu->rect.w == 428
				&& menuController.topMenu->rect.h == 41
				&& menuController.topMenu->stateBtn != nullptr
				&& menuController.topMenu->stateBtn->stretch
				&& menuController.topMenu->stateBtn->rect.w == 28
				&& menuController.topMenu->stateBtn->rect.h == 28,
			resourcePack,
			"applies the configured 1.5-times scale to the Top panel and CheckBox icon")
			&& ok;
	}
	TopControlMember stableFocusMember = nullptr;
	PElement stableFocusBeforeResize = nullptr;
	for (TopControlMember member : nonDefaultMembers)
	{
		const std::shared_ptr<CheckBox>& control =
			menuController.topMenu.get()->*member;
		if (control != nullptr
			&& std::find(candidates.begin(), candidates.end(), control)
				!= candidates.end()
			&& !candidates.empty()
			&& control != candidates.front())
		{
			stableFocusMember = member;
			stableFocusBeforeResize = control;
			break;
		}
	}
	if (!checkPack(
		candidates.size() >= 2 && stableFocusMember != nullptr
			&& stableFocusBeforeResize != nullptr
			&& menuController.adoptControllerPointerFocus(
				menuController.topMenu, stableFocusBeforeResize),
		resourcePack,
		"focuses a stable non-default production Top HUD node"))
	{
		return false;
	}

	gameManager.scriptAPI.hideInterface();
	ok = checkPack(
		!menuController.topMenu->visible
			&& !menuController.topMenu->isControllerFocusActive()
			&& std::none_of(
				candidates.begin(),
				candidates.end(),
				[](const PElement& candidate)
				{
					return candidate != nullptr && candidate->isFocused();
				}),
		resourcePack,
		"HideInterface hides Top HUD and removes its active focus presentation");
	dispatchWindowResizeThroughElementTree(gameManager, 1280, 720);
	const std::vector<PElement> hiddenResizedCandidates =
		menuController.topMenu->controllerFocusCandidates();
	const std::vector<PElement> hiddenConfiguredControls =
		configuredTopControls();
	const PElement hiddenStableControl =
		menuController.topMenu.get()->*stableFocusMember;
	ok = checkPack(
		!menuController.topMenu->visible,
		resourcePack,
		"a production ET_WINDOWRESIZE does not reshow hidden Top") && ok;
	ok = checkPack(
		!menuController.topMenu->isControllerFocusActive(),
		resourcePack,
		"a production ET_WINDOWRESIZE does not activate hidden Top focus") && ok;
	ok = checkPack(
		hiddenResizedCandidates.empty(),
		resourcePack,
		"hidden Top exposes no available controller candidates after resize")
		&& ok;
	ok = checkPack(
		hiddenConfiguredControls.size()
			== configuredControlsBeforeResize.size(),
		resourcePack,
		"hidden Top resize preserves the configured controller-node count")
		&& ok;
	ok = checkPack(
		std::none_of(
				hiddenConfiguredControls.begin(),
				hiddenConfiguredControls.end(),
				[](const PElement& candidate)
				{
					return candidate != nullptr && candidate->isFocused();
				}),
		resourcePack,
		"hidden Top resize leaves every rebuilt control presentation neutral")
		&& ok;
	ok = checkPack(
		hiddenStableControl != nullptr
			&& hiddenStableControl != stableFocusBeforeResize,
		resourcePack,
		"hidden Top resize rebuilds the selected stable member for later"
		" node-ID restoration") && ok;

	gameManager.scriptAPI.showInterface();
	const std::vector<PElement> shownCandidates =
		menuController.topMenu->controllerFocusCandidates();
	const PElement stableFocusAfterResize =
		menuController.topMenu.get()->*stableFocusMember;
	ok = checkPack(
		menuController.topMenu->visible
			&& menuController.topMenu->isControllerFocusActive(),
		resourcePack,
		"ShowInterface makes the resized Top owner visible and active") && ok;
	ok = checkPack(
		shownCandidates.size() == candidates.size(),
		resourcePack,
		"ShowInterface restores the resized Top available-candidate count")
		&& ok;
	ok = checkPack(
		stableFocusAfterResize != nullptr
			&& !shownCandidates.empty()
			&& menuController.topMenu->controllerFocusedElement()
				== stableFocusAfterResize
			&& stableFocusAfterResize != shownCandidates.front()
			&& stableFocusAfterResize != stableFocusBeforeResize,
		resourcePack,
		"ShowInterface restores the same stable non-default Top node ID after"
		" the hidden production resize") && ok;
	menuController.topMenu->deactivateControllerFocus();
	dispatchWindowResizeThroughElementTree(gameManager, 1024, 768);
	return ok;
}

#ifdef __MOBILE__
bool testDeferredWorldTouchDoesNotCrossMenuOpen(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	menuController.clearMenu();
	Point worldTouchPosition = {};
	if (!checkPack(
		GamepadRPGMenuActionsTestAccess::findUncoveredPointerPosition(
			menuController, 1024, 768, worldTouchPosition),
		resourcePack,
		"finds a production world-touch point outside persistent menu controls"))
	{
		return false;
	}
	auto npc = std::make_shared<HeadlessRPGPointerNPC>();
	npc->rect =
	{
		worldTouchPosition.x - 8,
		worldTouchPosition.y - 8,
		16,
		16
	};
	npc->scriptFile = "primary.lua";
	npc->scriptFileRight = "alternate.lua";
	npc->coverMouse = true;
	SceneFixtureMembers::replace(*gameManager.npcManager, { npc });
	gameManager.npcManager->addChild(npc);

	const EventTouchID npcPointerID = 94001;
	dispatchFingerEventThroughElementTree(
		gameManager,
		ET_FINGERDOWN,
		npcPointerID,
		worldTouchPosition.x,
		worldTouchPosition.y);
	bool ok = checkPack(
		npc->touchingDownID == npcPointerID,
		resourcePack,
		"Engine finger-down reaches the production GameManager, GameController,"
		" NPCManager, and NPC long-press transaction");
	GamepadRPGMenuActionsTestAccess::makeLongPress(*npc);
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	menuController.setMapThumbnailVisible(true);
	dispatchFingerEventThroughElementTree(
		gameManager,
		ET_FINGERUP,
		npcPointerID,
		worldTouchPosition.x,
		worldTouchPosition.y);
	ok = checkPack(
		npc->touchingDownID == TOUCH_UNTOUCHEDID
			&& gameManager.player->nextAction == nullptr,
		resourcePack,
		"an Engine-dispatched deferred NPC long press does not commit after"
		" the map opens") && ok;
	menuController.setMapThumbnailVisible(false);
	gameManager.npcManager->removeChild(npc);
	SceneFixtureMembers::replace(*gameManager.npcManager, {});

	auto object = std::make_shared<HeadlessRPGPointerObject>();
	object->position = { 5, 4 };
	object->rect =
	{
		worldTouchPosition.x - 8,
		worldTouchPosition.y - 8,
		16,
		16
	};
	object->scriptFile = "primary.lua";
	object->scriptFileRight = "alternate.lua";
	object->coverMouse = true;
	gameManager.objectManager->objectList = { object };
	gameManager.objectManager->addChild(object);
	const EventTouchID objectPointerID = 94002;
	dispatchFingerEventThroughElementTree(
		gameManager,
		ET_FINGERDOWN,
		objectPointerID,
		worldTouchPosition.x,
		worldTouchPosition.y);
	ok = checkPack(
		object->touchingDownID == objectPointerID,
		resourcePack,
		"Engine finger-down reaches the production GameManager, GameController,"
		" ObjectManager, and Object long-press transaction")
		&& ok;
	GamepadRPGMenuActionsTestAccess::makeLongPress(*object);
	gameManager.player->cancelQueuedInteraction(false);
	gameManager.player->nextAction = nullptr;
	menuController.toggleGoodsView();
	dispatchFingerEventThroughElementTree(
		gameManager,
		ET_FINGERUP,
		objectPointerID,
		worldTouchPosition.x,
		worldTouchPosition.y);
	ok = checkPack(
		object->touchingDownID == TOUCH_UNTOUCHEDID
			&& gameManager.player->nextAction == nullptr,
		resourcePack,
		"an Engine-dispatched deferred Object long press does not commit after"
		" an ordinary menu opens") && ok;
	menuController.clearMenu();
	gameManager.objectManager->removeChild(object);
	gameManager.objectManager->objectList.clear();
	return ok;
}
#endif

bool testVisibleMenuCrossNavigation(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	MenuController& menuController = *gameManager.menu;
	menuController.clearMenu();
	menuController.toggleGoodsView();
	menuController.setMapThumbnailVisible(true);
	if (!checkPack(
		menuController.goodsMenu != nullptr
			&& menuController.goodsMenu->visible
			&& menuController.goodsMenu->item.size() >= 2
			&& menuController.goodsMenu->item[0] != nullptr
			&& menuController.goodsMenu->item[1] != nullptr
			&& menuController.bottomMenu != nullptr
			&& menuController.mapThumbnailMenu != nullptr
			&& menuController.mapThumbnailMenu->visible,
		resourcePack,
		"loads Goods, Bottom, and map surfaces for cross-menu navigation"))
	{
		return false;
	}

	const std::vector<PElement> bottomCandidates =
		menuController.bottomMenu->controllerFocusCandidates();
	if (!checkPack(
		!bottomCandidates.empty(),
		resourcePack,
		"loads at least one resource-specific Bottom focus target"))
	{
		menuController.clearMenu();
		return false;
	}
	const std::vector<PElement> topCandidates =
		menuController.topMenu != nullptr
			? menuController.topMenu->controllerFocusCandidates()
			: std::vector<PElement>();
	if (!checkPack(
		menuController.topMenu == nullptr || !topCandidates.empty(),
		resourcePack,
		"loads focus targets for the production Top HUD when it is enabled"))
	{
		menuController.clearMenu();
		return false;
	}
	const std::vector<PElement> mapCandidates =
		menuController.mapThumbnailMenu->controllerFocusCandidates();
	if (!checkPack(
		mapCandidates.size() == 1 && mapCandidates.front() != nullptr
			&& mapCandidates.front()->coverMouse,
		resourcePack,
		"registers the production map thumbnail as one focus and hit surface"))
	{
		return false;
	}
	std::vector<std::pair<PElement, Rect>> productionLayout;
	auto rememberLayout = [&productionLayout](const PElement& element)
	{
		if (element != nullptr)
		{
			productionLayout.emplace_back(element, element->rect);
		}
	};
	for (const PElement& item : menuController.goodsMenu->item)
	{
		rememberLayout(item);
	}
	for (const PElement& candidate : bottomCandidates)
	{
		rememberLayout(candidate);
	}
	for (const PElement& candidate : topCandidates)
	{
		rememberLayout(candidate);
	}
	for (const PElement& candidate : mapCandidates)
	{
		rememberLayout(candidate);
	}

	bool ok = checkPack(
		menuController.mapThumbnailMenu->isControllerFocusActive(),
		resourcePack,
		"newly shown map is the initial logical focus without hiding Goods")
		&& checkPack(
			menuController.goodsMenu->visible
				&& menuController.bottomMenu->visible,
			resourcePack,
			"keeps earlier nonmodal menus visible after opening the map");
	std::vector<PElement> allVisibleCandidates =
		menuController.goodsMenu->controllerFocusCandidates();
	allVisibleCandidates.insert(
		allVisibleCandidates.end(),
		bottomCandidates.begin(),
		bottomCandidates.end());
	allVisibleCandidates.insert(
		allVisibleCandidates.end(),
		topCandidates.begin(),
		topCandidates.end());
	allVisibleCandidates.insert(
		allVisibleCandidates.end(),
		mapCandidates.begin(),
		mapCandidates.end());
	const auto exposedCandidates = GamepadRPGMenuActionsTestAccess::collectVisibleControllerFocusCandidates(menuController);
	for (const auto& candidate : allVisibleCandidates)
	{
		if (std::find(exposedCandidates.begin(), exposedCandidates.end(), candidate) == exposedCandidates.end())
		{
			ok = checkPack(!menuController.adoptControllerPointerFocus(candidate), resourcePack,
				"map-covered controls are excluded from focus and cannot adopt pointer focus") && ok;
		}
	}
	allVisibleCandidates = exposedCandidates;
	ok = checkPack(
		!hasFullyCoveredCandidate(
			menuController.goodsMenu->controllerFocusCandidates())
			&& !hasFullyCoveredCandidate(bottomCandidates)
			&& !hasFullyCoveredCandidate(topCandidates)
			&& !hasFullyCoveredCandidate(mapCandidates)
			&& !hasFullyCoveredCandidate(allVisibleCandidates),
		resourcePack,
		"enabled controls contain no fully covered focus candidate within or"
		" across visible owners")
		&& ok;
	struct NavigationOwner
	{
		std::string name;
		PElement element;
		ControllerFocusParticipant* participant = nullptr;
		std::vector<PElement> candidates;
	};
	std::vector<NavigationOwner> navigationOwners;
	auto addNavigationOwner =
		[&navigationOwners, &exposedCandidates](
			const std::string& name,
			const PElement& element,
			ControllerFocusParticipant* participant)
	{
		if (element != nullptr && participant != nullptr
			&& element->visible && element->activated)
		{
			auto candidates = participant->controllerFocusCandidates();
			candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const PElement& candidate)
			{
				return std::find(exposedCandidates.begin(), exposedCandidates.end(), candidate) == exposedCandidates.end();
			}), candidates.end());
			if (!candidates.empty()) navigationOwners.push_back({ name, element, participant, std::move(candidates) });
		}
	};
	addNavigationOwner(
		"Goods", menuController.goodsMenu, menuController.goodsMenu.get());
	addNavigationOwner(
		"Bottom", menuController.bottomMenu, menuController.bottomMenu.get());
	if (menuController.topMenu != nullptr)
	{
		addNavigationOwner(
			"Top", menuController.topMenu, menuController.topMenu.get());
	}
	addNavigationOwner(
		"Map",
		menuController.mapThumbnailMenu,
		menuController.mapThumbnailMenu.get());
	bool graphDispatchValid = std::all_of(
		navigationOwners.begin(),
		navigationOwners.end(),
		[](const NavigationOwner& owner)
		{
			return !owner.candidates.empty();
		});
	std::string graphDispatchFailure;
	std::vector<std::set<std::size_t>> ownerEdges(
		navigationOwners.size());
	auto activeOwnerIndex = [&navigationOwners]()
	{
		int activeIndex = -1;
		for (std::size_t index = 0; index < navigationOwners.size(); index++)
		{
			if (!navigationOwners[index].participant
				->isControllerFocusActive())
			{
				continue;
			}
			if (activeIndex >= 0)
			{
				return -2;
			}
			activeIndex = static_cast<int>(index);
		}
		return activeIndex;
	};
	const std::array<UIAction, 4> directions =
	{
		UIAction::NavigateUp,
		UIAction::NavigateDown,
		UIAction::NavigateLeft,
		UIAction::NavigateRight
	};
	constexpr int NavigationProbeStepLimit = 96;
	for (std::size_t sourceIndex = 0;
		sourceIndex < navigationOwners.size();
		sourceIndex++)
	{
		const NavigationOwner& source = navigationOwners[sourceIndex];
		for (const PElement& candidate : source.candidates)
		{
			for (UIAction direction : directions)
			{
				if (!menuController.adoptControllerPointerFocus(
					source.element, candidate)
					|| activeOwnerIndex() != static_cast<int>(sourceIndex))
				{
					graphDispatchValid = false;
					graphDispatchFailure =
						"cannot activate " + source.name + " candidate";
					continue;
				}
				for (int step = 0;
					step < NavigationProbeStepLimit;
					step++)
				{
					const PElement focusedBefore =
						source.participant->controllerFocusedElement();
					const bool handled =
						menuController.handleUIAction(direction);
					const int destinationIndex = activeOwnerIndex();
					if (destinationIndex < 0)
					{
						graphDispatchValid = false;
						graphDispatchFailure =
							"directional dispatch from " + source.name
							+ " did not leave exactly one active owner";
						break;
					}
					if (destinationIndex != static_cast<int>(sourceIndex))
					{
						// Record only the first owner boundary crossed from
						// this real source candidate and direction.
						ownerEdges[sourceIndex].insert(
							static_cast<std::size_t>(destinationIndex));
						break;
					}
					const PElement focusedAfter =
						source.participant->controllerFocusedElement();
					if (!handled && focusedAfter == focusedBefore)
					{
						break;
					}
				}
			}
		}
	}
	std::string missingPaths;
	for (std::size_t sourceIndex = 0;
		sourceIndex < navigationOwners.size();
		sourceIndex++)
	{
		std::set<std::size_t> reachable = { sourceIndex };
		std::vector<std::size_t> pending = { sourceIndex };
		for (std::size_t pendingIndex = 0;
			pendingIndex < pending.size();
			pendingIndex++)
		{
			for (std::size_t destination :
				ownerEdges[pending[pendingIndex]])
			{
				if (reachable.insert(destination).second)
				{
					pending.push_back(destination);
				}
			}
		}
		for (std::size_t destinationIndex = 0;
			destinationIndex < navigationOwners.size();
			destinationIndex++)
		{
			if (reachable.find(destinationIndex) != reachable.end())
			{
				continue;
			}
			if (!missingPaths.empty())
			{
				missingPaths += ",";
			}
			missingPaths += navigationOwners[sourceIndex].name + "->"
				+ navigationOwners[destinationIndex].name;
		}
	}
	std::string observedEdges;
	for (std::size_t sourceIndex = 0;
		sourceIndex < navigationOwners.size();
		sourceIndex++)
	{
		for (std::size_t destinationIndex : ownerEdges[sourceIndex])
		{
			if (!observedEdges.empty())
			{
				observedEdges += ",";
			}
			observedEdges += navigationOwners[sourceIndex].name + "->"
				+ navigationOwners[destinationIndex].name;
		}
	}
	std::string graphExpectation =
		"real production candidates and rectangles form a strongly connected"
		" directed graph across every visible owner";
	if (!graphDispatchValid || !missingPaths.empty())
	{
		graphExpectation += "; dispatch=";
		graphExpectation += graphDispatchValid
			? "valid"
			: graphDispatchFailure;
		graphExpectation += "; missing=";
		graphExpectation += missingPaths.empty() ? "none" : missingPaths;
		graphExpectation += "; edges=";
		graphExpectation += observedEdges.empty() ? "none" : observedEdges;
	}
	ok = checkPack(
		graphDispatchValid && missingPaths.empty(),
		resourcePack,
		graphExpectation) && ok;
	std::vector<PElement> uncoveredGoods;
	for (const auto& item : menuController.goodsMenu->item)
	{
		if (std::find(exposedCandidates.begin(), exposedCandidates.end(), item) != exposedCandidates.end())
			uncoveredGoods.push_back(item);
	}
	if (!checkPack(uncoveredGoods.size() >= 2, resourcePack,
		"map overlay leaves two real bag targets for pointer and controller navigation")) return false;
	const UIAction pointerDirection = uncoveredGoods[1]->rect.y == uncoveredGoods[0]->rect.y
		? UIAction::NavigateRight : UIAction::NavigateDown;

	dispatchPointerTapThroughElementTree(
		gameManager,
		uncoveredGoods[0]->rect.x
			+ uncoveredGoods[0]->rect.w / 2,
		uncoveredGoods[0]->rect.y
			+ uncoveredGoods[0]->rect.h / 2);
	ok = checkPack(
		menuController.goodsMenu->isControllerFocusActive()
			&& menuController.goodsMenu->controllerFocusedElement()
				== uncoveredGoods[0]
			&& !menuController.mapThumbnailMenu->isControllerFocusActive(),
		resourcePack,
		"adopts the exact Goods control selected by a real Element-tree"
		" mouse down/up transaction") && ok;
	ok = checkPack(
		menuController.handleUIAction(pointerDirection)
			&& menuController.goodsMenu->controllerFocusedElement()
				== uncoveredGoods[1],
		resourcePack,
		"continues gamepad navigation from the pointer-selected control") && ok;
	dispatchPointerRightDownThroughElementTree(
		gameManager,
		uncoveredGoods[0]->rect.x
			+ uncoveredGoods[0]->rect.w / 2,
		uncoveredGoods[0]->rect.y
			+ uncoveredGoods[0]->rect.h / 2);
	ok = checkPack(
		menuController.goodsMenu->isControllerFocusActive()
			&& menuController.goodsMenu->controllerFocusedElement()
				== uncoveredGoods[0],
		resourcePack,
		"right-click adopts the exact hovered Item before its business action")
		&& ok;
	ok = checkPack(
		menuController.handleUIAction(pointerDirection)
			&& menuController.goodsMenu->controllerFocusedElement()
				== uncoveredGoods[1],
		resourcePack,
		"gamepad navigation continues from the right-click-selected Item")
		&& ok;

	menuController.setMapThumbnailVisible(false);
	ok = checkPack(
		menuController.goodsMenu->isControllerFocusActive()
			&& menuController.goodsMenu->controllerFocusedElement()
				== uncoveredGoods[1],
		resourcePack,
		"closing an unfocused map preserves the current valid focus") && ok;
	ok = checkPack(
		std::all_of(
			productionLayout.begin(),
			productionLayout.end(),
			[](const std::pair<PElement, Rect>& state)
			{
				return state.first != nullptr
					&& sameRect(state.first->rect, state.second);
			}),
		resourcePack,
		"real cross-menu connectivity test does not rewrite production rects")
		&& ok;
	menuController.clearMenu();
	return ok;
}

bool testPhysicalBottomMenuInputComposition(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager,
	const std::filesystem::path& fixtureRoot)
{
	bool ok = videoSubsystemIsStopped(
		std::string(resourcePack.id)
			+ " physical Bottom composition starts");
	MenuController& menuController = *gameManager.menu;
	const int firstStoreIndex = gameManager.goodsManager.storeBegin();
	const int secondStoreIndex = firstStoreIndex + 1;
	const int headEquipmentIndex = gameManager.goodsManager.equipIndex(0);
	if (!checkPack(
		gameManager.goodsManager.isStoreIndex(firstStoreIndex)
			&& gameManager.goodsManager.isStoreIndex(secondStoreIndex)
			&& gameManager.goodsManager.isEquipIndex(headEquipmentIndex),
		resourcePack,
		"exposes two bag slots and the head slot for the physical Goods composition"))
	{
		return false;
	}

	const std::string productionRoot =
		resourceManager.getActiveResourceRoot();
	const int magicStoreIndex = gameManager.magicManager.storeBegin();
	const std::vector<MagicInfo> productionMagics =
		loadProductionMagicInfos(1);
	if (!checkPack(
		gameManager.magicManager.isStoreIndex(magicStoreIndex)
			&& gameManager.magicManager.bottomCount() >= 2
			&& !productionMagics.empty(),
		resourcePack,
		"loads a real magic source for the physical Bottom composition"))
	{
		return false;
	}
	File::setActiveResourceRoot(fixtureRoot.generic_string());
	File::setResourceFallbackRoots({ productionRoot });
	gameManager.goodsManager.clearItem();
	if (!checkPack(
		loadGoodsInfo(
			gameManager.goodsManager.goodsList[firstStoreIndex],
			DrugGoodsFile),
		resourcePack,
		"loads the drug used by the physical A composition"))
	{
		resourceManager.setActiveResourcePackById(resourcePack.id);
		return false;
	}

	gameManager.global.data.canInput = true;
	gameManager.inEvent = false;
	gameManager.setGameplayPaused(false);
	gameManager.player->lifeMax = 1000;
	gameManager.player->calInfo();
	gameManager.player->life = 100;
	gameManager.player->nextAction = nullptr;
	menuController.goodsMenu->updateGoods();

	{
		VirtualGamepadTest::SDLSession sdlSession;
		const std::string gamepadName = std::string(resourcePack.id)
			+ " Headless RPG Goods Physical-Link Pad";
		VirtualGamepadTest::VirtualGamepad gamepad(gamepadName.c_str());
		gamepad.setAxis(
			SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
		gamepad.setAxis(
			SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);

		auto runningRoot =
			std::make_shared<HeadlessRPGMenuUIRoot>(gameManager);
		HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(
			runningRoot);
		auto& inputManager = const_cast<GameInput::PhysicalInputManager&>(
			Engine::getInstance()->inputActions());
		HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
			inputManager);
		ok = checkPack(
			inputScope.isInitialized(),
			resourcePack,
			"initializes the production physical input manager without video")
			&& ok;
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
				[&gameManager]()
				{
					gameManager.controller->processPhysicalInputFrame();
				});
			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			gamepad.setButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false);
			VirtualGamepadTest::runFrame(
				inputManager, nowMilliseconds += 10);
			ok = checkPack(
				inputManager.activeGamepadID() == gamepad.id(),
				resourcePack,
				"claims the physical Goods composition with fresh virtual input")
				&& ok;

			inputManager.releaseForContextTransition();
			frameDriver.runFrame();
			frameDriver.runFrame();

			ok = testPersistentHUDWorldInputComposition(
				resourcePack,
				gamepad,
				gameManager,
				frameDriver) && ok;

			// Persistent-HUD navigation intentionally remembers the last slot
			// in each Bottom pane. Isolate the later 0 -> 1 MagicQuick transfer
			// assertion from whichever HUD target this resource layout selected.
			ok = checkPack(
				menuController.bottomMenu->magicItem[0] != nullptr
					&& menuController.adoptControllerPointerFocus(
						menuController.bottomMenu,
						menuController.bottomMenu->magicItem[0])
					&& menuController.bottomMenu->controllerFocusedElement()
						== menuController.bottomMenu->magicItem[0],
				resourcePack,
				"seeds the physical MagicQuick composition at its first slot")
				&& ok;
			menuController.cancelControllerInteraction();

			menuController.clearMenu();
			menuController.toggleGoodsView();
			ok = checkPack(
				menuController.goodsMenu->visible
					&& menuController.goodsMenu->isControllerFocusActive(),
				resourcePack,
				"opens a focused production Goods owner for physical input")
				&& ok;
			// The first neutral frame observes the world-to-menu transition and
			// releases input. The second clears AwaitNeutral before the A edge.
			frameDriver.runFrame();
			frameDriver.runFrame();

			const int lifeBeforeDrug = gameManager.player->life;
			const RPGPhysicalActionObservation drugUse =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_SOUTH,
					GameInput::InputAction::Confirm,
					GameInput::InputAction::InteractPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				drugUse.semanticActionPressed
					&& drugUse.worldAliasPressed
					&& drugUse.semanticInputBlocked
					&& !drugUse.worldStateQueuedAfterPress
					&& gameManager.player->life
						== lifeBeforeDrug + DrugLifeRecovery
					&& !gameManager.goodsManager.goodsListExists(
						firstStoreIndex),
				resourcePack,
				"routes physical A through Goods Confirm without leaking InteractPrimary")
				&& ok;

			ok = checkPack(
				loadGoodsInfo(
					gameManager.goodsManager.goodsList[firstStoreIndex],
					PartnerHeadGoodsAFile)
					&& loadGoodsInfo(
						gameManager.goodsManager.goodsList[secondStoreIndex],
						PartnerHeadGoodsBFile),
				resourcePack,
				"loads two singleton goods for the physical X exchange")
				&& ok;
			const std::shared_ptr<Goods> firstIdentity =
				gameManager.goodsManager.goodsList[firstStoreIndex].goods;
			const std::shared_ptr<Goods> secondIdentity =
				gameManager.goodsManager.goodsList[secondStoreIndex].goods;
			menuController.goodsMenu->updateGoods();
			menuController.clearMenu();
			menuController.toggleGoodsView();
			gameManager.player->nextAction = nullptr;
			frameDriver.runFrame();

			const RPGPhysicalActionObservation pickup =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				pickup.semanticActionPressed
					&& pickup.worldAliasPressed
					&& pickup.semanticInputBlocked
					&& !pickup.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Goods)
					&& menuController.controllerTransfers().hasSource(),
				resourcePack,
				"routes the first physical X into a Goods transfer without leaking AttackPrimary")
				&& ok;

			const RPGPhysicalActionObservation navigate =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
					GameInput::InputAction::NavigateRight,
					GameInput::InputAction::Count,
					gameManager,
					frameDriver);
			ok = checkPack(
				navigate.semanticActionPressed
					&& navigate.semanticInputBlocked
					&& menuController.controllerTransfers().hasSource(),
				resourcePack,
				"routes physical D-pad right to the transfer target slot")
				&& ok;

			const RPGPhysicalActionObservation exchange =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				exchange.semanticActionPressed
					&& exchange.worldAliasPressed
					&& exchange.semanticInputBlocked
					&& !exchange.worldStateQueuedAfterPress
					&& !menuController.controllerTransfers().active()
					&& gameManager.goodsManager.goodsList[
						firstStoreIndex].goods == secondIdentity
					&& gameManager.goodsManager.goodsList[
						secondStoreIndex].goods == firstIdentity,
				resourcePack,
				"routes X-D-pad-X through a real same-bag Goods exchange")
				&& ok;

			const ControllerSlotAddress goodsQuickSource =
			{
				ControllerSlotKind::Goods,
				ControllerSlotDomain::GoodsBag,
				secondStoreIndex
			};
			const RPGPhysicalActionObservation goodsQuickPickup =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				goodsQuickPickup.semanticActionPressed
					&& goodsQuickPickup.worldAliasPressed
					&& goodsQuickPickup.semanticInputBlocked
					&& !goodsQuickPickup.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Goods)
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::GoodsBag
					&& menuController.controllerTransfers().source()
						== goodsQuickSource,
				resourcePack,
				"starts the physical GoodsQuick transfer without leaking AttackPrimary")
				&& ok;

			auto releaseRightShoulder = [&]()
			{
				RPGPhysicalActionObservation observation;
				HeadlessPhysicalInputTest::FrameCallbacks releaseCallbacks;
				releaseCallbacks.afterInputUpdate =
					[&observation](
						const GameInput::PhysicalInputManager& currentInputManager)
				{
					observation.semanticActionPressed =
						currentInputManager.wasActionPressed(
							GameInput::InputAction::NextPanel);
					observation.worldAliasPressed =
						currentInputManager.wasActionPressed(
							GameInput::InputAction::InteractAlternate);
				};
				releaseCallbacks.afterDispatch =
					[&gameManager, &observation](bool semanticInputBlocked)
				{
					observation.semanticInputBlocked = semanticInputBlocked;
					observation.worldStateQueuedAfterPress =
						gameManager.player->nextAction != nullptr;
				};
				frameDriver.tapButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
					{},
					releaseCallbacks);
				return observation;
			};

			const RPGPhysicalActionObservation goodsQuickDomainCycle =
				releaseRightShoulder();
			ok = checkPack(
				goodsQuickDomainCycle.semanticActionPressed
					&& goodsQuickDomainCycle.worldAliasPressed
					&& goodsQuickDomainCycle.semanticInputBlocked
					&& !goodsQuickDomainCycle.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::GoodsQuick
					&& menuController.controllerTransfers().source()
						== goodsQuickSource
					&& menuController.controllerTransfers().activeOwner()
						== menuController.bottomMenu
					&& menuController.bottomMenu->isControllerFocusActive()
					&& menuController.bottomMenu->goodsItem[0] != nullptr
					&& menuController.bottomMenu->goodsItem[0]->isFocused()
					&& !menuController.goodsMenu->isControllerFocusActive(),
				resourcePack,
				"routes physical RB release to GoodsQuick without leaking InteractAlternate")
				&& ok;

			const RPGPhysicalActionObservation goodsQuickNavigate =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
					GameInput::InputAction::NavigateRight,
					GameInput::InputAction::Count,
					gameManager,
					frameDriver);
			ok = checkPack(
				goodsQuickNavigate.semanticActionPressed
					&& goodsQuickNavigate.semanticInputBlocked
					&& !goodsQuickNavigate.worldStateQueuedAfterPress
					&& menuController.bottomMenu->goodsItem[1] != nullptr
					&& menuController.bottomMenu->goodsItem[1]->isFocused(),
				resourcePack,
				"moves physical D-pad focus within the GoodsQuick Bottom row")
				&& ok;

			const RPGPhysicalActionObservation goodsQuickCommit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_SOUTH,
					GameInput::InputAction::Confirm,
					GameInput::InputAction::InteractPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				goodsQuickCommit.semanticActionPressed
					&& goodsQuickCommit.worldAliasPressed
					&& goodsQuickCommit.semanticInputBlocked
					&& !goodsQuickCommit.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Goods)
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::GoodsQuick
					&& !menuController.controllerTransfers().hasSource()
					&& !gameManager.goodsManager.goodsListExists(
						secondStoreIndex)
					&& gameManager.goodsManager.goodsList[
						gameManager.goodsManager.bottomIndex(1)].goods
						== firstIdentity,
				resourcePack,
				"commits the GoodsBag source into the focused Bottom goods slot with physical A")
				&& ok;

			const RPGPhysicalActionObservation goodsQuickExit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_EAST,
					GameInput::InputAction::Cancel,
					GameInput::InputAction::CastSkill3,
					gameManager,
					frameDriver);
			ok = checkPack(
				goodsQuickExit.semanticActionPressed
					&& goodsQuickExit.worldAliasPressed
					&& goodsQuickExit.semanticInputBlocked
					&& !goodsQuickExit.worldStateQueuedAfterPress
					&& !menuController.controllerTransfers().active()
					&& menuController.goodsMenu->visible
					&& menuController.goodsMenu->isControllerFocusActive()
					&& !menuController.bottomMenu->isControllerFocusActive()
					&& menuController.goodsMenu->item.size() >= 2
					&& menuController.goodsMenu->item[1] != nullptr
					&& menuController.goodsMenu->item[1]->isFocused(),
				resourcePack,
				"exits GoodsQuick to the originating GoodsBag without leaking CastSkill3")
				&& ok;

			const RPGPhysicalActionObservation equipmentSourceNavigate =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_DPAD_LEFT,
					GameInput::InputAction::NavigateLeft,
					GameInput::InputAction::Count,
					gameManager,
					frameDriver);
			ok = checkPack(
				equipmentSourceNavigate.semanticActionPressed
					&& equipmentSourceNavigate.semanticInputBlocked
					&& !equipmentSourceNavigate.worldStateQueuedAfterPress
					&& menuController.goodsMenu->item[0] != nullptr
					&& menuController.goodsMenu->item[0]->isFocused(),
				resourcePack,
				"moves physical D-pad focus to the independent equipment source")
				&& ok;

			const ControllerSlotAddress equipmentSource =
			{
				ControllerSlotKind::Goods,
				ControllerSlotDomain::GoodsBag,
				firstStoreIndex
			};
			const RPGPhysicalActionObservation equipmentPickup =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				equipmentPickup.semanticActionPressed
					&& equipmentPickup.worldAliasPressed
					&& equipmentPickup.semanticInputBlocked
					&& !equipmentPickup.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Goods)
					&& menuController.controllerTransfers().source()
						== equipmentSource,
				resourcePack,
				"starts an independent physical equipment transfer without leaking AttackPrimary")
				&& ok;

			const RPGPhysicalActionObservation equipmentQuickDomainCycle =
				releaseRightShoulder();
			ok = checkPack(
				equipmentQuickDomainCycle.semanticActionPressed
					&& equipmentQuickDomainCycle.worldAliasPressed
					&& equipmentQuickDomainCycle.semanticInputBlocked
					&& !equipmentQuickDomainCycle.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::GoodsQuick
					&& menuController.controllerTransfers().source()
						== equipmentSource
					&& menuController.controllerTransfers().activeOwner()
						== menuController.bottomMenu,
				resourcePack,
				"preserves the independent equipment source through GoodsQuick")
				&& ok;

			const RPGPhysicalActionObservation equipmentDomainCycle =
				releaseRightShoulder();
			ok = checkPack(
				equipmentDomainCycle.semanticActionPressed
					&& equipmentDomainCycle.worldAliasPressed
					&& equipmentDomainCycle.semanticInputBlocked
					&& !equipmentDomainCycle.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::PlayerEquipment
					&& menuController.controllerTransfers().source()
						== equipmentSource
					&& menuController.controllerTransfers().activeOwner()
						== menuController.equipMenu
					&& menuController.equipMenu->isControllerFocusActive(),
				resourcePack,
				"routes the second physical RB release to PlayerEquipment")
				&& ok;

			const RPGPhysicalActionObservation equipmentCommit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				equipmentCommit.semanticActionPressed
					&& equipmentCommit.worldAliasPressed
					&& equipmentCommit.semanticInputBlocked
					&& !equipmentCommit.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Goods)
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::PlayerEquipment
					&& !menuController.controllerTransfers().hasSource()
					&& !gameManager.goodsManager.goodsListExists(
						firstStoreIndex)
					&& gameManager.goodsManager.goodsList[
						headEquipmentIndex].goods == secondIdentity,
				resourcePack,
				"commits the preserved GoodsBag source to head equipment with physical X")
				&& ok;

			const RPGPhysicalActionObservation transferExit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_EAST,
					GameInput::InputAction::Cancel,
					GameInput::InputAction::CastSkill3,
					gameManager,
					frameDriver);
			ok = checkPack(
				transferExit.semanticActionPressed
					&& transferExit.worldAliasPressed
					&& transferExit.semanticInputBlocked
					&& !transferExit.worldStateQueuedAfterPress
					&& !menuController.controllerTransfers().active()
					&& menuController.goodsMenu->visible
					&& menuController.goodsMenu->isControllerFocusActive()
					&& (menuController.equipMenu->visible
						== !gameManager.global.feature
							.hideRightMenusWithIntegratedEquip)
					&& !menuController.equipMenu->isControllerFocusActive(),
				resourcePack,
				"exits the cross-domain transfer to GoodsBag without leaking CastSkill3")
				&& ok;

			clearMagicList(gameManager);
			gameManager.magicManager.magicList[magicStoreIndex] =
				productionMagics[0];
			gameManager.magicManager.updateMenu();
			gameManager.player->nextAction = nullptr;
			const RPGPhysicalActionObservation magicMenuSwitch =
				releaseRightShoulder();
			const bool magicOwnerActive =
				gameManager.global.feature.magicButtonOpensIntegratedEquip
					? menuController.equipMenu->visible
						&& menuController.equipMenu->isControllerFocusActive()
					: menuController.magicMenu->visible
						&& menuController.magicMenu->isControllerFocusActive();
			ok = checkPack(
				magicMenuSwitch.semanticActionPressed
					&& magicMenuSwitch.worldAliasPressed
					&& magicMenuSwitch.semanticInputBlocked
					&& !magicMenuSwitch.worldStateQueuedAfterPress
					&& magicOwnerActive,
				resourcePack,
				"routes physical RB from Goods to the production MagicList owner without leaking InteractAlternate")
				&& ok;

			const ControllerSlotAddress magicSource =
			{
				ControllerSlotKind::Magic,
				ControllerSlotDomain::MagicList,
				magicStoreIndex
			};
			const RPGPhysicalActionObservation magicPickup =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				magicPickup.semanticActionPressed
					&& magicPickup.worldAliasPressed
					&& magicPickup.semanticInputBlocked
					&& !magicPickup.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Magic)
					&& menuController.controllerTransfers().source()
						== magicSource,
				resourcePack,
				"starts a physical MagicList transfer without leaking AttackPrimary")
				&& ok;

			const RPGPhysicalActionObservation magicQuickDomainCycle =
				releaseRightShoulder();
			ok = checkPack(
				magicQuickDomainCycle.semanticActionPressed
					&& magicQuickDomainCycle.worldAliasPressed
					&& magicQuickDomainCycle.semanticInputBlocked
					&& !magicQuickDomainCycle.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().activeDomain()
						== ControllerSlotDomain::MagicQuick
					&& menuController.controllerTransfers().source()
						== magicSource
					&& menuController.controllerTransfers().activeOwner()
						== menuController.bottomMenu
					&& menuController.bottomMenu->isControllerFocusActive()
					&& menuController.bottomMenu->magicItem[0] != nullptr
					&& menuController.bottomMenu->magicItem[0]->isFocused(),
				resourcePack,
				"routes physical RB release to MagicQuick without leaking InteractAlternate")
				&& ok;

			const RPGPhysicalActionObservation magicQuickNavigate =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
					GameInput::InputAction::NavigateRight,
					GameInput::InputAction::Count,
					gameManager,
					frameDriver);
			ok = checkPack(
				magicQuickNavigate.semanticActionPressed
					&& magicQuickNavigate.semanticInputBlocked
					&& menuController.bottomMenu->magicItem[1] != nullptr
					&& menuController.bottomMenu->magicItem[1]->isFocused(),
				resourcePack,
				"moves physical D-pad focus within the MagicQuick Bottom row")
				&& ok;

			const std::shared_ptr<Magic> magicIdentity =
				gameManager.magicManager.magicList[magicStoreIndex].magic;
			const RPGPhysicalActionObservation magicQuickCommit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_WEST,
					GameInput::InputAction::Secondary,
					GameInput::InputAction::AttackPrimary,
					gameManager,
					frameDriver);
			ok = checkPack(
				magicQuickCommit.semanticActionPressed
					&& magicQuickCommit.worldAliasPressed
					&& magicQuickCommit.semanticInputBlocked
					&& !magicQuickCommit.worldStateQueuedAfterPress
					&& menuController.controllerTransfers().active(
						ControllerSlotKind::Magic)
					&& !menuController.controllerTransfers().hasSource()
					&& !gameManager.magicManager.magicListExists(
						magicStoreIndex)
					&& gameManager.magicManager.magicList[
						gameManager.magicManager.bottomIndex(1)].magic
						== magicIdentity,
				resourcePack,
				"commits the MagicList source into the focused Bottom magic slot with physical X")
				&& ok;

			const RPGPhysicalActionObservation magicTransferExit =
				tapRPGPhysicalButton(
					gamepad,
					SDL_GAMEPAD_BUTTON_EAST,
					GameInput::InputAction::Cancel,
					GameInput::InputAction::CastSkill3,
					gameManager,
					frameDriver);
			const bool magicOwnerRestored =
				gameManager.global.feature.magicButtonOpensIntegratedEquip
					? menuController.equipMenu->visible
						&& menuController.equipMenu->isControllerFocusActive()
					: menuController.magicMenu->visible
						&& menuController.magicMenu->isControllerFocusActive();
			ok = checkPack(
				magicTransferExit.semanticActionPressed
					&& magicTransferExit.worldAliasPressed
					&& magicTransferExit.semanticInputBlocked
					&& !magicTransferExit.worldStateQueuedAfterPress
					&& !menuController.controllerTransfers().active()
					&& magicOwnerRestored,
				resourcePack,
				"exits the Bottom magic transfer and restores MagicList without leaking CastSkill3")
				&& ok;
		}
	}

	menuController.clearMenu();
	gameManager.goodsManager.clearItem();
	clearMagicList(gameManager);
	gameManager.magicManager.updateMenu();
	ok = checkPack(
		resourceManager.setActiveResourcePackById(resourcePack.id),
		resourcePack,
		"restores the production resource root after physical Bottom input")
		&& ok;
	ok = videoSubsystemIsStopped(
		std::string(resourcePack.id)
			+ " physical Bottom composition finishes") && ok;
	return ok;
}
}

bool runAuthoredHudTests(const char* suite);

bool runGamepadRPGMenuActionTests()
{
	bool ok = true;
	ok = videoSubsystemIsStopped(
		"gamepad RPG menu action tests start") && ok;
	Engine::getInstance()->setWindowSize(1024, 768);
	ok = videoSubsystemIsStopped(
		"setting the headless RPG menu logical viewport completes") && ok;

	const std::filesystem::path repositoryRoot =
		std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const std::filesystem::path assetsRoot = repositoryRoot / "assets";
	const std::filesystem::path fixtureRoot =
		makeUniqueTestDirectory("jxqy_gamepad_rpg_menu_actions");
	std::error_code errorCode;
	std::filesystem::remove_all(fixtureRoot, errorCode);
	if (!check(writeRPGMenuFixtures(fixtureRoot),
		"gamepad RPG menu action tests create the isolated RPG fixtures"))
	{
		return false;
	}

	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	File::setActiveResourceRoot("");
	File::setCommonResourceRoot("");
	File::setResourceFallbackRoots({});
	File::setUiResourceFallbackRoots({});
	ResourceManager& resourceManager = ResourceManager::instance();
	if (!check(resourceManager.initialize(assetsRoot.generic_string()),
		"gamepad RPG menu action tests initialize the production resource collection"))
	{
		std::filesystem::remove_all(fixtureRoot, errorCode);
		return false;
	}
	std::vector<ResourcePackExpectation> resourcePacks =
		discoverResourcePackExpectations(resourceManager);
	ok = check(!resourcePacks.empty(),
		"gamepad RPG menu action tests discover resource directories") && ok;
	std::set<std::string> discoveredIds;
	for (const ResourcePackExpectation& resourcePack : resourcePacks)
	{
		discoveredIds.insert(resourcePack.id);
	}
	std::set<std::string> directChildIds;
	std::string directChildError;
	const bool directChildrenRead = readDirectChildResourcePackIds(
		assetsRoot, directChildIds, directChildError);
	std::string resourceSetExpectation =
		"direct-child game_profile.ini files exactly match"
		" ResourceManager::getDiscoveredPacks";
	if (!directChildrenRead || directChildIds != discoveredIds ||
		discoveredIds.size() != resourcePacks.size())
	{
		resourceSetExpectation += "; direct={" +
			describeStringSet(directChildIds) + "}; discovered={" +
			describeStringSet(discoveredIds) + "}";
		if (!directChildError.empty())
		{
			resourceSetExpectation += "; error=" + directChildError;
		}
	}
	ok = check(
		directChildrenRead && directChildIds == discoveredIds &&
			discoveredIds.size() == resourcePacks.size(),
		resourceSetExpectation) && ok;
	resourcePacks.erase(std::remove_if(resourcePacks.begin(), resourcePacks.end(),
		[](const ResourcePackExpectation& pack) { return !pack.launchable; }), resourcePacks.end());

	const bool previousTheme = Config::useQingyuUi;
	for (const bool qingyuTheme : { false, true })
	{
	Config::useQingyuUi = qingyuTheme;
	for (const ResourcePackExpectation& resourcePack : resourcePacks)
	{
		if (!checkPack(
			resourceManager.setActiveResourcePackById(resourcePack.id),
			resourcePack,
			"enabled resource pack can be selected for menu-input boundaries"))
		{
			ok = false;
			continue;
		}
		const ResourceManifest& manifest = resourceManager.getActiveManifest();
		ok = checkPack(
			manifest.type == resourcePack.gameType,
			resourcePack,
			"resource pack exposes the expected game type") && ok;
		ok = testMoonlightYangEquipmentDisplay(resourcePack, manifest) && ok;

		{
			GameManager gameManager;
			configureGameManager(gameManager, manifest);
			gameManager.menu->init();
			ok = testSameFrameNPCPointerHit(
				resourcePack, gameManager) && ok;
			ok = testOrdinaryControlRightClickWorldIsolation(
				resourcePack, gameManager) && ok;
			ok = testNestedSystemRunClearsMenuPointerTransaction(
				resourcePack, gameManager) && ok;
			ok = testTopHUDFocusLifecycle(
				resourcePack, gameManager) && ok;
			ok = testPartnerActions(
				resourcePack, resourceManager, gameManager, fixtureRoot) && ok;
#ifdef __MOBILE__
			ok = testDeferredWorldTouchDoesNotCrossMenuOpen(
				resourcePack, gameManager) && ok;
#endif
			ok = testVisibleMenuCrossNavigation(
				resourcePack, gameManager) && ok;
			ok = testScriptShopTransactions(
				resourcePack, resourceManager, gameManager, fixtureRoot) && ok;
		}
		ok = videoSubsystemIsStopped(
			resourcePack.id
				+ " dynamic production menu-input boundaries complete") && ok;
	}

	for (const ResourcePackExpectation& resourcePack : resourcePacks)
	{
		if (!checkPack(
			resourceManager.setActiveResourcePackById(resourcePack.id),
			resourcePack,
			"base resource pack can be selected for detailed RPG actions"))
		{
			ok = false;
			continue;
		}
		const ResourceManifest& manifest = resourceManager.getActiveManifest();
		ok = checkPack(
			manifest.type == resourcePack.gameType,
			resourcePack,
			"base resource pack exposes the expected game type") && ok;

		{
			GameManager gameManager;
			configureGameManager(gameManager, manifest);
			gameManager.menu->init();
			ok = testYycsBottomColumnSeam(
				resourcePack, gameManager) && ok;
			ok = testBottomSameOwnerSpatialNavigation(
				resourcePack, gameManager) && ok;
			ok = testGoodsEquipAndUnequip(resourcePack, gameManager) && ok;
			ok = testGoodsLastPageBoundary(resourcePack, resourceManager, gameManager, fixtureRoot) && ok;
			ok = testGoodsUseAndArrange(
				resourcePack,
				resourceManager,
				gameManager,
				fixtureRoot) && ok;
			ok = testMagicActions(
				resourcePack,
				resourceManager,
				gameManager) && ok;
			ok = testBuySellTransactions(
				resourcePack,
				resourceManager,
				gameManager,
				fixtureRoot) && ok;
		}
		ok = videoSubsystemIsStopped(
			std::string(resourcePack.id)
				+ " production RPG menu actions complete") && ok;
	}

	for (const ResourcePackExpectation& physicalResourcePack :
		resourcePacks)
	{
		if (checkPack(
			resourceManager.setActiveResourcePackById(physicalResourcePack.id),
			physicalResourcePack,
			"selects the resource pack for physical Bottom composition"))
		{
			GameManager gameManager;
			configureGameManager(
				gameManager, resourceManager.getActiveManifest());
			gameManager.menu->init();
			ok = testPhysicalBottomMenuInputComposition(
				physicalResourcePack,
				resourceManager,
				gameManager,
				fixtureRoot) && ok;
		}
		else
		{
			ok = false;
		}
	}

	for (const ResourcePackExpectation& physicalResourcePack :
		resourcePacks)
	{
		if (checkPack(
			resourceManager.setActiveResourcePackById(physicalResourcePack.id),
			physicalResourcePack,
			"selects the resource pack for physical all-menu navigation"))
		{
			GameManager gameManager;
			configureGameManager(
				gameManager, resourceManager.getActiveManifest());
			gameManager.menu->init();
			ok = testPhysicalAllVisibleMenuSpatialNavigation(
				physicalResourcePack,
				gameManager) && ok;
		}
		else
		{
			ok = false;
		}
	}

	for (const ResourcePackExpectation& physicalResourcePack :
		resourcePacks)
	{
		if (checkPack(
			resourceManager.setActiveResourcePackById(physicalResourcePack.id),
			physicalResourcePack,
			"selects the resource pack for physical modal candidate"
			" navigation"))
		{
			GameManager gameManager;
			configureGameManager(
				gameManager, resourceManager.getActiveManifest());
			gameManager.menu->init();
			ok = testPhysicalBuySellModalCandidateNavigation(
				physicalResourcePack,
				resourceManager,
				gameManager,
				fixtureRoot) && ok;

		}
		else
		{
			ok = false;
		}
	}

	}
	Config::useQingyuUi = previousTheme;
	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	ok = check(resourceManager.setActiveResourcePackById("JXQY2"),
		"gamepad RPG menu action tests restore the default resource pack") && ok;
	std::filesystem::remove_all(fixtureRoot, errorCode);
	ok = videoSubsystemIsStopped(
		"gamepad RPG menu action tests finish") && ok;
	ok = runAuthoredHudTests("rpg") && ok;
	return ok;
}
