#include "../Engine/Engine.h"
#include "../File/File.h"
#include "../Game/Config/Config.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/Menu/Menu.h"
#include "../Game/GameManager/SaveFileManager.h"
#include "../Game/Menu/MenuMouseWheel.h"
#include "../Resource/ResourceManager.h"
#include "TestTemporaryDirectory.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

class MenuMouseWheelTestAccess
{
public:
	static void resize(Element& element, int width, int height)
	{
		element.resizeAll(width, height);
	}
	static void arrange(Element& element)
	{
		element.postTreatment();
	}
	static void updateFrame(Element& element)
	{
		element.update();
	}
	static void dispatchEvents(Element& element)
	{
		const auto previousHandler = Element::frameInputEventHandler;
		Element::frameInputEventHandler = [](const AEvent& event, Engine* engine)
		{
			notifyUIFocusInputEvent(event, engine);
		};
		element.postTreatment();
		element.allHandleEvents();
		Element::frameInputEventHandler = previousHandler;
	}
	static void prepareBag(GoodsMenu& menu)
	{
		menu.configureControllerFocus();
		menu.updateGoods();
	}
	static void setDrag(const PElement& item)
	{
		Element::currentDragItem = item;
		Element::dragging = item ? TOUCH_MOUSEID : TOUCH_UNTOUCHEDID;
	}
	static void pushRunOwner(const PElement& owner)
	{
		Element::runningElement.push_back(owner);
	}
	static void popRunOwner()
	{
		Element::runningElement.pop_back();
	}
	static void prepareShop(BuySellMenu& menu)
	{
		menu.currentListCount = BUYSELL_GOODS_COUNT;
		menu.configureControllerFocus();
		menu.updateGoods();
	}
	static void preparePartner(PartnerEquipMenu& menu)
	{
		menu.configureControllerFocus();
	}
	static void expand(ToolTip& tooltip, bool value)
	{
		tooltip.expanded = value;
		tooltip.updatePage();
	}
	static int page(const ToolTip& tooltip) { return tooltip.page; }
	static int page(const MagicMenu& menu) { return menu.detailPage; }
	static std::string displayedMagicFile(const MagicMenu& menu, int index)
	{
		const auto* info = menu.displayedMagicInfo(index);
		return info ? info->iniFile : "";
	}
	static int page(const ChooseMenu& menu) { return menu.currentPageIndex; }
	static bool prepareChoice(ChooseMenu& menu)
	{
		ChooseMenu::SelectionConfiguration configuration;
		configuration.message = "Wheel compatibility";
		for (int i = 0; i < 100; ++i)
		{
			configuration.options.push_back("Choice " + std::to_string(i));
			configuration.visibleOptions.push_back(true);
		}
		return menu.prepareSelection(configuration);
	}
	static int pages(const ToolTip& tooltip)
	{
		return tooltip.body && !tooltip.body->mstr.empty()
			? static_cast<int>((tooltip.lines.size() + tooltip.body->mstr.size() - 1)
				/ tooltip.body->mstr.size()) : 0;
	}
};

namespace
{
int checks = 0;
int failures = 0;
std::string context;

bool check(bool condition, const std::string& message)
{
	++checks;
	if (!condition)
	{
		++failures;
		std::cerr << "FAILED: mouse-wheel " << context << " " << message << '\n';
	}
	return condition;
}

Point center(const Element& element)
{
	return { element.rect.x + element.rect.w / 2, element.rect.y + element.rect.h / 2 };
}

bool wheel(Element& root, Point position, int steps)
{
	MenuMouseWheelTestAccess::arrange(root);
	AEvent event(ET_MOUSEWHEEL, steps, position.x, position.y, false);
	return root.dispatchMouseWheel(event);
}

class WheelProbe final : public Element
{
public:
	int previewCalls = 0;
	int legacyCalls = 0;
	bool consumePreview = false;
	bool consumeLegacy = false;
protected:
	bool onHandleMouseWheel(AEvent&) override
	{
		++previewCalls;
		return consumePreview;
	}
	bool onHandleEvent(AEvent& event) override
	{
		if (event.eventType != ET_MOUSEWHEEL) return false;
		++legacyCalls;
		return consumeLegacy;
	}
};

void testDispatchContract()
{
	context = "element";
	auto root = std::make_shared<WheelProbe>();
	auto child = std::make_shared<WheelProbe>();
	root->addChild(child);
	root->consumePreview = true;
	child->consumeLegacy = true;
	check(wheel(*root, { 12, 15 }, 1) && root->previewCalls == 1
		&& child->previewCalls == 0 && child->legacyCalls == 0,
		"owner hook consumes before a legacy child");
	root->consumePreview = false;
	check(wheel(*root, { 12, 15 }, -1) && child->legacyCalls == 1,
		"unhandled wheel keeps the legacy child consumer");
	child->visible = false;
	check(!wheel(*root, { 12, 15 }, 1) && child->legacyCalls == 1,
		"hidden child cannot consume wheel");
	child->visible = true;
	child->activated = false;
	check(!wheel(*root, { 12, 15 }, 1) && child->legacyCalls == 1,
		"inactive child cannot consume wheel");
	child->activated = true;
	child->needEvents = false;
	check(!wheel(*root, { 12, 15 }, 1) && child->legacyCalls == 1,
		"disabled event branch cannot consume wheel");
}

void showOnly(MenuController& menu, const PElement& owner)
{
	menu.hideToolTip();
	for (const auto& child : menu.children)
		child->visible = child == menu.upMenu;
	for (const auto& child : menu.upMenu->children)
		child->visible = false;
	menu.visible = menu.activated = menu.needEvents = true;
	menu.upMenu->visible = menu.upMenu->activated = menu.upMenu->needEvents = true;
	owner->visible = owner->activated = owner->needEvents = true;
}

void collectPoints(const PElement& element, std::vector<std::pair<PElement, std::string>>& points)
{
	if (!element || !element->visible) return;
	if (element->rect.w > 0 && element->rect.h > 0)
		points.push_back({ element, element->name });
	for (const auto& child : element->children) collectPoints(child, points);
}

void testWholeMenu(MenuController& menu, const PElement& owner,
	const std::shared_ptr<Scrollbar>& scrollbar, int increment)
{
	if (!check(scrollbar != nullptr, owner->name + " has a scrollbar")) return;
	showOnly(menu, owner);
	std::vector<std::pair<PElement, std::string>> points;
	collectPoints(owner, points);
	points.push_back({ owner, "panel edge" });
	check(!points.empty() && scrollbar->max > scrollbar->min,
		owner->name + " has visible geometry and multiple rows");
	for (const auto& point : points)
	{
		scrollbar->setPosition(scrollbar->min);
		const Point location = point.second == "panel edge"
			? Point{ owner->rect.x + 1, owner->rect.y + 1 } : center(*point.first);
		const bool consumed = wheel(menu, location, 1);
		check(consumed && scrollbar->position == std::min(scrollbar->max,
			scrollbar->min + increment), owner->name + "/" + point.second
			+ " routes one event to exactly one row target");
	}
	const Point position = center(*owner);
	scrollbar->setPosition(scrollbar->min);
	check(wheel(menu, position, 3) && scrollbar->position == std::min(scrollbar->max,
		scrollbar->min + 3 * increment), owner->name + " preserves multiple notches");
	const int beforeUp = scrollbar->position;
	check(wheel(menu, position, -1) && scrollbar->position == std::max(scrollbar->min,
		beforeUp - increment), owner->name + " scrolls upward");
	scrollbar->setPosition(scrollbar->min);
	check(wheel(menu, position, -1) && scrollbar->position == scrollbar->min,
		owner->name + " consumes at the first row");
	scrollbar->setPosition(scrollbar->max);
	check(wheel(menu, position, 1) && scrollbar->position == scrollbar->max,
		owner->name + " consumes at the last row");
	const int previous = scrollbar->position;
	wheel(menu, position, 0);
	check(scrollbar->position == previous, owner->name + " ignores zero delta");
	owner->visible = false;
	wheel(menu, position, 1);
	check(scrollbar->position == previous,
		owner->name + " hidden owner does not scroll");
	owner->visible = true;
	owner->canDraw = false;
	wheel(menu, position, -1);
	check(scrollbar->position == previous,
		owner->name + " non-drawn owner does not scroll through legacy handlers");
	owner->canDraw = true;
	owner->activated = false;
	wheel(menu, position, -1);
	check(scrollbar->position == previous, owner->name + " inactive owner does not scroll");
	owner->activated = true;
}

void testIntegratedMagicScrollbarDrag(GameManager& game)
{
	auto& menu = *game.menu;
	auto equip = menu.equipMenu;
	auto scrollbar = equip->magicScrollbar;
	if (!scrollbar || !scrollbar->slideBtn) return;
	showOnly(menu, equip);
	scrollbar->setPosition(scrollbar->min);
	const int x = scrollbar->slideBtn->rect.x + scrollbar->slideBtn->rect.w / 2;
	const int offsetY = scrollbar->slideBtn->rect.h / 2;
	auto dispatch = [&](EventType type, int y)
	{
		Engine::getInstance()->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
		if (type != ET_MOUSEMOTION)
			Engine::getInstance()->pushEvent(AEvent(type, MBC_MOUSE_LEFT, x, y, false));
		MenuMouseWheelTestAccess::dispatchEvents(menu);
		MenuMouseWheelTestAccess::updateFrame(menu);
	};
	for (const bool downward : { true, false })
	{
		const int start = scrollbar->slideBtn->rect.y + offsetY;
		const int end = (downward ? scrollbar->slideEnd : scrollbar->slideBegin) + offsetY;
		dispatch(ET_MOUSEDOWN, start);
		dispatch(ET_MOUSEMOTION, (start + end) / 2);
		dispatch(ET_MOUSEMOTION, end);
		dispatch(ET_MOUSEUP, end);
		dispatch(ET_MOUSEMOTION, end);
		check(scrollbar->position == (downward ? scrollbar->max : scrollbar->min)
			&& equip->magicDisplayItem.front()->dragIndex
				== game.magicManager.storeBegin() + scrollbar->position * scrollbar->lineSize,
			downward ? "integrated magic thumb drag reaches the last row and refreshes slots"
				: "integrated magic thumb drag returns to the first row and refreshes slots");
	}
	menu.cancelPointerInteraction();
}

void testOverlap(MenuController& menu)
{
	const auto bag = menu.goodsMenu;
	const auto magic = menu.magicMenu;
	showOnly(menu, bag);
	magic->visible = true;
	const Rect savedRect = magic->rect;
	magic->rect = bag->rect;
	const auto savedBagPriority = bag->getPriority();
	const auto savedMagicPriority = magic->getPriority();
	magic->setPriority(epMax);
	bag->setPriority(epMenu);
	bag->scrollbar->setPosition(0);
	magic->scrollbar->setPosition(0);
	check(wheel(menu, center(*bag), 1) && magic->scrollbar->position == 1
		&& bag->scrollbar->position == 0, "overlap scrolls only the front menu");
	magic->scrollbar->setPosition(magic->scrollbar->max);
	check(wheel(menu, center(*bag), 1) && bag->scrollbar->position == 0,
		"front menu at its last row blocks the menu behind it");
	magic->visible = false;
	auto blocker = menu.practiceMenu;
	const Rect savedBlockerRect = blocker->rect;
	blocker->rect = bag->rect;
	blocker->visible = true;
	const auto savedBlockerPriority = blocker->getPriority();
	blocker->setPriority(epMax);
	check(wheel(menu, center(*bag), 1) && bag->scrollbar->position == 0,
		"non-scrolling front panel blocks the bag behind it");
	blocker->setPriority(savedBlockerPriority);
	blocker->rect = savedBlockerRect;
	blocker->visible = false;
	magic->rect = savedRect;
	magic->setPriority(savedMagicPriority);
	bag->setPriority(savedBagPriority);
}

std::shared_ptr<Goods> longGoods()
{
	auto goods = std::make_shared<Goods>();
	goods->name = "Mouse wheel fixture";
	for (int i = 0; i < 100; ++i)
		goods->intro += "Description line " + std::to_string(i) + "\n";
	return goods;
}

void testToolTip(MenuController& menu)
{
	auto bag = menu.goodsMenu;
	auto tip = menu.toolTip;
	showOnly(menu, bag);
	if (!check(!bag->item.empty(), "tooltip bag has a source item")) return;
	const auto source = bag->item.front();
	menu.showGoodsToolTip(bag, longGoods(), source);
	check(tip->getSourceOwner() == bag && tip->getSourceElement() == source
		&& !tip->isExpanded(), "floating tooltip records both owner and source");
	bag->scrollbar->setPosition(0);
	const int previousPage = MenuMouseWheelTestAccess::page(*tip);
	check(wheel(menu, center(*tip), 1) && bag->scrollbar->position == 1
		&& MenuMouseWheelTestAccess::page(*tip) == previousPage,
		"wheel over floating explanation scrolls its source menu, not its page");
	menu.showGoodsToolTip(bag, longGoods(), source);
	bag->visible = false;
	const int previousPosition = bag->scrollbar->position;
	wheel(menu, center(*tip), 1);
	check(bag->scrollbar->position == previousPosition,
		"hidden tooltip source menu cannot scroll");
	bag->visible = true;
	menu.showGoodsToolTip(bag, longGoods(), source);
	source->visible = false;
	wheel(menu, center(*tip), 1);
	check(bag->scrollbar->position == previousPosition,
		"hidden tooltip source element cannot scroll");
	source->visible = true;
	menu.showGoodsToolTip(bag, longGoods(), source);
	if (tip->supportsFullDetails())
	{
		check(MenuMouseWheelTestAccess::pages(*tip) > 3,
			"full explanation fixture spans multiple pages");
		MenuMouseWheelTestAccess::expand(*tip, true);
		MenuMouseWheelTestAccess::pushRunOwner(tip);
		check(wheel(*tip, { -20, -20 }, 2)
			&& MenuMouseWheelTestAccess::page(*tip) == 0,
			"expanded explanation consumes outside wheel without turning a page");
		check(wheel(*tip, center(*tip), 2)
			&& MenuMouseWheelTestAccess::page(*tip) == 2
			&& bag->scrollbar->position == previousPosition,
			"expanded modal explanation alone receives multiple notches");
		check(wheel(*tip, center(*tip), -1)
			&& MenuMouseWheelTestAccess::page(*tip) == 1,
			"expanded explanation turns back one page");
		tip->setRunning(true);
		check(tip->handleUIAction(UIAction::Cancel) && !tip->isRunLoopActive()
			&& bag->scrollbar->position == previousPosition,
			"full explanation Cancel returns without moving the source bag");
		MenuMouseWheelTestAccess::popRunOwner();
		MenuMouseWheelTestAccess::expand(*tip, false);
	}
	else
	{
		std::cout << "MOUSE_WHEEL legacy-tooltip-no-full-details " << context << '\n';
	}
	menu.hideToolTip();
}

void testShopAndPartner(MenuController& menu)
{
	auto bag = menu.goodsMenu;
	auto shop = menu.buySellMenu;
	showOnly(menu, shop);
	shop->addChild(bag);
	bag->visible = true;
	MenuMouseWheelTestAccess::prepareShop(*shop);
	bag->scrollbar->setPosition(0);
	shop->scrollbar->setPosition(0);
	check(wheel(*shop, center(*shop->item.front()), 1)
		&& shop->scrollbar->position == 1 && bag->scrollbar->position == 0,
		"shop stock pane scrolls without scrolling player bag");
	check(wheel(*shop, center(*bag->item.front()), 2)
		&& bag->scrollbar->position == 2 && shop->scrollbar->position == 1,
		"shop borrowed bag scrolls without scrolling stock");
	check(wheel(*shop, { -20, -20 }, 1)
		&& bag->scrollbar->position == 2 && shop->scrollbar->position == 1,
		"shop modal consumes wheel outside both panes");
	menu.upMenu->addChild(bag);
	shop->visible = false;
	auto partner = menu.partnerEquipMenu;
	showOnly(menu, partner);
	bag->visible = true;
	MenuMouseWheelTestAccess::preparePartner(*partner);
	bag->scrollbar->setPosition(0);
	check(wheel(menu, center(*bag->item.front()), 1)
		&& bag->scrollbar->position == 1,
		"partner modal routes to its sibling player bag");
	check(wheel(menu, center(*partner), 1) && bag->scrollbar->position == 2,
		"partner equipment controls share their window's bag scroll target");
	check(wheel(menu, { -20, -20 }, 1) && bag->scrollbar->position == 2,
		"partner modal consumes wheel outside both panes");
	partner->visible = false;
}

void testMagicDetails(GameManager& game)
{
	auto menu = game.menu->magicMenu;
	showOnly(*game.menu, menu);
	const int index = game.magicManager.storeBegin();
	auto magic = std::make_shared<Magic>();
	magic->name = "Wheel detail spell";
	magic->intro = longGoods()->intro;
	auto& info = game.magicManager.magicList[index];
	info.iniFile = "wheel-detail.ini";
	info.magic = magic;
	info.level = 1;
	menu->updateMagic();
	if (menu->getComponentByName("detailText") == nullptr)
	{
		std::cout << "MOUSE_WHEEL legacy-magic-no-inline-details " << context << '\n';
		return;
	}
	if (!check(menu->showDetails(index), "magic full details opens")) return;
	const int previousPosition = menu->scrollbar->position;
	check(wheel(*game.menu, center(*menu), 2)
		&& MenuMouseWheelTestAccess::page(*menu) == 2
		&& menu->scrollbar->position == previousPosition,
		"magic details turns pages without scrolling hidden spell rows");
	menu->closeDetails();
}

class ObservedItem final : public Item
{
public:
	int clicks = 0;
	int clickedIndex = -1;
protected:
	void onClick() override
	{
		++clicks;
		clickedIndex = dragIndex;
	}
};

void dispatchEvents(Element& root, const std::vector<AEvent>& events)
{
	AEvent event;
	while (Engine::getInstance()->getEvent(event) > 0) {}
	for (auto input : events) Engine::getInstance()->pushEvent(input);
	MenuMouseWheelTestAccess::dispatchEvents(root);
}

void testNormalMenuOpen(GameManager& game)
{
	game.menu->toggleGoodsView();
	auto bag = game.menu->goodsMenu;
	const Point position = center(*bag);
	bag->scrollbar->setPosition(0);
	dispatchEvents(game, { AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false) });
	if (!check(bag->visible && bag->scrollbar->position == 1,
		"ordinary menu open routes queued wheel without manually hiding other surfaces"))
	{
		for (const auto& child : game.menu->upMenu->children)
			if (child->visible)
				std::cerr << "MOUSE_WHEEL visible-child " << child->name << " drawn=" << child->canDraw
					<< " active=" << child->activated << " events=" << child->needEvents << '\n';
	}
	game.menu->toggleGoodsView();
}

void testPointerAndFocus(GameManager& game)
{
	auto& menu = *game.menu;
	auto bag = menu.goodsMenu;
	showOnly(menu, bag);
	bag->scrollbar->setPosition(0);
	const auto original = bag->item.front();
	auto observed = std::make_shared<ObservedItem>();
	observed->rect = original->rect;
	observed->name = "Observed wheel item";
	observed->dragType = original->dragType;
	bag->removeChild(original);
	bag->item.front() = observed;
	bag->addChild(observed);
	MenuMouseWheelTestAccess::prepareBag(*bag);
	const Point position = center(*observed);
	const int firstIndex = observed->dragIndex;
	dispatchEvents(game, {
		AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, position.x, position.y, false),
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, position.x, position.y, false) });
	check(observed->touchingDownID == TOUCH_MOUSEID,
		"old-row pointer down reaches the item before scrolling");
	dispatchEvents(game, {
		AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false),
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, position.x, position.y, false) });
	check(bag->scrollbar->position == 1 && observed->clicks == 0
		&& observed->dragIndex == firstIndex + bag->scrollbar->lineSize,
		"old-row down then wheel then release does not click the replacement item");
	dispatchEvents(game, {
		AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false),
		AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, position.x, position.y, false),
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, position.x, position.y, false),
		AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, position.x, position.y, false) });
	check(bag->scrollbar->position == 2 && observed->clicks == 1
		&& observed->clickedIndex == firstIndex + 2 * bag->scrollbar->lineSize,
		"same-frame wheel then fresh click uses the refreshed logical item index");
	constexpr EventTouchID finger = 37;
	dispatchEvents(game, {
		AEvent(ET_FINGERDOWN, finger, position.x, position.y, false),
		AEvent(ET_FINGERMOTION, finger, position.x, position.y, false),
		AEvent(ET_FINGERUP, finger, position.x, position.y, false) });
	check(observed->clicks == 2
		&& observed->clickedIndex == firstIndex + 2 * bag->scrollbar->lineSize,
		"complete finger down-motion-up queue clicks the current item normally");
	dispatchEvents(game, { AEvent(ET_FINGERDOWN, finger, position.x, position.y, false) });
	check(observed->touchingDownID == finger, "finger down acquires the old logical row");
	dispatchEvents(game, {
		AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false),
		AEvent(ET_FINGERUP, finger, position.x, position.y, false) });
	check(bag->scrollbar->position == 3 && observed->clicks == 2
		&& observed->touchingDownID == TOUCH_UNTOUCHEDID,
		"wheel cancels a prior finger press before its release can click the new row");
	for (const PElement& dragged : { std::static_pointer_cast<Element>(observed),
		std::static_pointer_cast<Element>(bag->scrollbar->slideBtn) })
	{
		if (!check(dragged != nullptr, "drag freeze fixture has a concrete control")) continue;
		MenuMouseWheelTestAccess::setDrag(dragged);
		const int previous = bag->scrollbar->position;
		check(wheel(menu, position, 1) && bag->scrollbar->position == previous,
			"active " + dragged->name + " drag freezes menu wheel");
		MenuMouseWheelTestAccess::setDrag(nullptr);
	}
	bag->scrollbar->setPosition(0);
	MenuMouseWheelTestAccess::prepareBag(*bag);
	check(bag->focusControllerDefault(), "controller focus is available for bidirectional paging");
	const int visibleRows = (static_cast<int>(bag->item.size()) + bag->scrollbar->lineSize - 1)
		/ bag->scrollbar->lineSize;
	check(bag->handleUIAction(UIAction::PageNext)
		&& bag->scrollbar->position == std::min(bag->scrollbar->max, visibleRows),
		"PageNext retains its existing visible-page movement");
	check(bag->handleUIAction(UIAction::PagePrevious) && bag->scrollbar->position == 0,
		"PagePrevious returns to the previous page");
	dispatchEvents(game, { AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false) });
	check(bag->scrollbar->position == 1
		&& observed->dragIndex == firstIndex + bag->scrollbar->lineSize,
		"wheel continues to move one row after bidirectional semantic paging");
	bag->scrollbar->setPosition(0);
	MenuMouseWheelTestAccess::prepareBag(*bag);
	auto& sourceInfo = game.goodsManager.goodsList[game.goodsManager.storeBegin()];
	sourceInfo.iniFile = "wheel-source.ini";
	sourceInfo.number = 1;
	sourceInfo.goods = longGoods();
	check(bag->focusControllerDefault(), "controller focus starts on the bag");
	const PElement focus = bag->controllerFocusedElement();
	const ControllerSlotAddress source{ ControllerSlotKind::Goods,
		ControllerSlotDomain::GoodsBag, game.goodsManager.storeBegin(), {} };
	check(menu.controllerTransfers().begin(source), "controller transfer obtains the source item");
	const auto sourceBefore = menu.controllerTransfers().source();
	dispatchEvents(game, { AEvent(ET_MOUSEWHEEL, 1, position.x, position.y, false) });
	check(bag->scrollbar->position == 1 && bag->controllerFocusedElement() == focus
		&& sourceBefore.has_value() && menu.controllerTransfers().source() == sourceBefore,
		"wheel keeps controller focus control and transfer source identity");
	menu.controllerTransfers().cancel();
	sourceInfo.clear();
	bag->removeChild(observed);
	bag->item.front() = original;
	bag->addChild(original);
	MenuMouseWheelTestAccess::prepareBag(*bag);
	game.cancelPointerInteraction();
}

void testDecorativeAndAncestorBoundaries(MenuController& menu)
{
	auto bag = menu.goodsMenu;
	showOnly(menu, bag);
	auto decoration = std::make_shared<Label>();
	decoration->rect = { bag->rect.x - 45, bag->rect.y + 15, 30, 20 };
	decoration->needEvents = false;
	decoration->activated = false;
	decoration->coverMouse = false;
	bag->addChild(decoration);
	bag->scrollbar->setPosition(0);
	check(wheel(menu, center(*decoration), 1) && bag->scrollbar->position == 1,
		"decorative disabled child outside panel rectangle still belongs to menu");
	const int previous = bag->scrollbar->position;
	menu.upMenu->needEvents = false;
	wheel(menu, center(*decoration), 1);
	check(bag->scrollbar->position == previous, "disabled ancestor prevents descendant scroll");
	menu.upMenu->needEvents = true;
	menu.upMenu->activated = false;
	wheel(menu, center(*decoration), 1);
	check(bag->scrollbar->position == previous, "inactive ancestor prevents descendant scroll");
	menu.upMenu->activated = true;
	decoration->canDraw = false;
	wheel(menu, center(*decoration), 1);
	check(bag->scrollbar->position == previous, "non-drawn decoration does not enlarge menu geometry");
	bag->removeChild(decoration);
}

void testLegacyChoice(MenuController& menu)
{
	auto choice = menu.chooseMenu;
	showOnly(menu, choice);
	if (!check(MenuMouseWheelTestAccess::prepareChoice(*choice) && choice->hasMultiplePages(),
		"production choice handler has multiple actual pages")) return;
	check(wheel(menu, center(*choice), 1) && MenuMouseWheelTestAccess::page(*choice) == 1,
		"menu routing preserves the production choice wheel handler");
	check(wheel(menu, { -20, -20 }, 1) && MenuMouseWheelTestAccess::page(*choice) == 1,
		"legacy modal consumes outside wheel without paging");
	choice->canDraw = false;
	wheel(menu, center(*choice), 1);
	check(MenuMouseWheelTestAccess::page(*choice) == 1,
		"non-drawn modal does not receive a legacy fallback wheel");
	choice->canDraw = true;
	choice->visible = false;
}

void testCurrentMagicLists(GameManager& game)
{
	const bool previousRestore = game.global.feature.partnerCharacterSystem;
	game.global.feature.partnerCharacterSystem = true;
	auto& menu = *game.menu;
	auto magic = menu.magicMenu;
	if (magic->getComponentByName("talentTab") != nullptr)
	{
		const MagicListLayout savedLayout = game.global.magicLayout;
		game.global.magicLayout.talentBegin = game.magicManager.storeBegin() + 5;
		game.global.magicLayout.talentEnd = game.magicManager.storeEnd();
		magic->init();
		showOnly(menu, magic);
		magic->showTalents(true);
		check(magic->isShowingTalents(), "available authored talent tab selects its own list");
		const int first = game.global.magicLayout.talentBegin;
		check(wheel(menu, center(*magic), 1) && magic->scrollbar->position == 1
			&& magic->item.front()->dragIndex == first + magic->scrollbar->lineSize,
			"talent wheel refreshes indices within the current talent range");
		magic->showTalents(false);
		check(wheel(menu, center(*magic), 1) && magic->scrollbar->position == 1
			&& magic->item.front()->dragIndex == game.magicManager.storeBegin() + magic->scrollbar->lineSize,
			"switching back scrolls the player spell list");
		game.global.magicLayout = savedLayout;
		magic->init();
	}
	else
	{
		std::cout << "MOUSE_WHEEL layout-without-talent-tab " << context << '\n';
	}
	auto partner = std::make_shared<NPC>();
	partner->npcName = "Wheel partner without a saved skill list";
	partner->kind = nkPartner;
	partner->canEquip = 1;
	partner->relation = nrFriendly;
	partner->life = partner->lifeMax = 100;
	game.npcManager->addNPC(partner);
	showOnly(menu, menu.equipMenu);
	if (check(menu.equipMenu->selectPartner(partner), "selects a living partner through production menu entry"))
	{
		showOnly(menu, magic);
		check(magic->scrollbar->max == 0 && wheel(menu, center(*magic), 1)
			&& magic->scrollbar->position == 0,
			"empty partner spell list does not borrow player spell scrolling range");
		if (menu.equipMenu->magicScrollbar != nullptr)
		{
			showOnly(menu, menu.equipMenu);
			check(menu.equipMenu->magicScrollbar->max == 0
				&& wheel(menu, center(*menu.equipMenu), 1)
				&& menu.equipMenu->magicScrollbar->position == 0,
				"integrated equipment keeps the selected empty partner range");
		}
		check(menu.equipMenu->selectPartner(nullptr), "switches the shared character selector back to player");
		showOnly(menu, magic);
		check(wheel(menu, center(*magic), 1) && magic->scrollbar->position == 1,
			"player spell scrolling resumes after character switch");
		if (menu.equipMenu->magicScrollbar != nullptr)
		{
			showOnly(menu, menu.equipMenu);
			menu.equipMenu->magicScrollbar->setPosition(0);
			check(wheel(menu, center(*menu.equipMenu), 1)
				&& menu.equipMenu->magicScrollbar->position == 1,
				"integrated equipment scrolls the restored player range");
		}
	}
	game.npcManager->removeNPCOnlyFromList(partner);
	game.global.feature.partnerCharacterSystem = previousRestore;
}

void testSavedPartnerMagic(GameManager& game, ResourceManager& resources)
{
	const std::string resourceId = resources.getActiveManifest().id;
	const std::string previousRoot = File::getActiveResourceRoot();
	const bool previousRestore = game.global.feature.partnerCharacterSystem;
	const int previousCharacter = game.global.data.characterIndex;
	const auto root = makeUniqueTestDirectory("jxqy_wheel_partner_magic");
	std::error_code error;
	std::filesystem::create_directories(root / "ini/magic", error);
	auto write = [&](const std::filesystem::path& path, const std::string& text)
	{
		std::ofstream output(path, std::ios::binary);
		output << text;
		return check(static_cast<bool>(output), "writes isolated partner skill fixture");
	};
	bool ready = check(!error, "creates isolated partner skill directory")
		&& write(root / "partneridx.ini", "[Init]\n1=WheelRegisteredA\n2=WheelRegisteredB\n");
	std::vector<std::string> names;
	for (int i = 0; i < 32; ++i)
	{
		names.push_back("wheel-learned-" + std::to_string(i) + ".ini");
		ready = write(root / "ini/magic" / names.back(), "[Init]\nName=" + names.back()
			+ "\nMoveKind=2\nSpeed=20\nLifeFrame=100\nAttackRadius=8\n") && ready;
	}
	File::setActiveResourceRoot(root.generic_string());
	File::setResourceFallbackRoots({ previousRoot });
	game.global.feature.partnerCharacterSystem = true;
	game.global.data.characterIndex = 0;
	std::vector<std::shared_ptr<NPC>> partners;
	for (int character = 1; character <= 2; ++character)
	{
		const std::string characterName = character == 1 ? "WheelRegisteredA" : "WheelRegisteredB";
		const std::string characterRecord = "[Init]\nName=" + characterName + "\nLevel=1\nLifeMax=100\n";
		ready = check(File::writeFileChecked(SaveFileManager::CurrentPath()
			+ "player" + std::to_string(character) + ".ini", characterRecord.data(), static_cast<int>(characterRecord.size())),
			"writes the character record backing the saved partner's learned skills") && ready;
		MagicManager saved;
		for (int i = 0; i < 32; ++i)
		{
			const int skill = character == 1 ? i : 31 - i;
			ready = check(saved.addPrimaryMagic(names[skill], false, false) != nullptr,
				"normal magic loader reads a temporary skill") && ready;
		}
		ready = check(saved.save(character), "normal character save serializes 32 learned skills") && ready;
		auto partner = std::make_shared<NPC>();
		partner->npcName = characterName;
		partner->kind = nkPartner;
		partner->relation = nrFriendly;
		partner->life = partner->lifeMax = 100;
		game.npcManager->addNPC(partner);
		partner->reloadPartnerMagic();
		ready = check(partner->getPartnerCharacterIndex() == character && partner->hasPartnerCharacterRecord()
			&& partner->getPartnerMagicList().size() == 32,
			"reloadPartnerMagic reads the registered character save without private cache injection") && ready;
		partners.push_back(partner);
	}
	if (ready)
	{
		auto& menus = *game.menu;
		for (int character = 0; character < 2; ++character)
		{
			const auto& partner = partners[character];
			check(menus.equipMenu->selectPartner(partner), "selects a saved partner while another list was paged");
			auto magic = menus.magicMenu;
			showOnly(menus, magic);
			const int visibleRows = (static_cast<int>(magic->item.size()) + magic->scrollbar->lineSize - 1)
				/ magic->scrollbar->lineSize;
			check(magic->scrollbar->position == 0 && magic->scrollbar->max > 0,
				"partner switch resets the actual 32-skill list to its first page");
			check(wheel(menus, center(*magic), visibleRows)
				&& magic->scrollbar->position == std::min(magic->scrollbar->max, visibleRows),
				"wheel advances the saved partner list by a visible page");
			const int logicalIndex = magic->scrollbar->position * magic->scrollbar->lineSize;
			const std::string expectedFile = names[character == 0 ? logicalIndex : 31 - logicalIndex];
			check(magic->item.front()->dragIndex == logicalIndex
				&& MenuMouseWheelTestAccess::displayedMagicFile(*magic, logicalIndex) == expectedFile,
				"paged partner item resolves the current character's saved skill identity");
			if (menus.equipMenu->magicScrollbar != nullptr)
			{
				showOnly(menus, menus.equipMenu);
				auto scrollbar = menus.equipMenu->magicScrollbar;
				check(scrollbar->position == 0 && scrollbar->slideBtn->rect.y == scrollbar->slideBegin,
					"character switch resets the integrated thumb as well as its row");
				const int rows = (static_cast<int>(menus.equipMenu->magicDisplayItem.size()) + scrollbar->lineSize - 1)
					/ scrollbar->lineSize;
				check(wheel(menus, center(*menus.equipMenu), rows)
					&& scrollbar->position == std::min(scrollbar->max, rows)
					&& menus.equipMenu->getSelectedPartner() == partner
					&& menus.equipMenu->magicDisplayItem.front()->dragIndex == scrollbar->position * scrollbar->lineSize,
					"integrated character panel pages its selected partner's saved skills");
			}
		}
		check(menus.equipMenu->selectPartner(nullptr), "returns from paged saved partner to player");
		showOnly(menus, menus.magicMenu);
		check(wheel(menus, center(*menus.magicMenu), 1)
			&& menus.magicMenu->item.front()->dragIndex == game.magicManager.storeBegin() + menus.magicMenu->scrollbar->lineSize,
			"player mapping is restored after two different saved partner lists");
	}
	game.menu->equipMenu->selectPartner(nullptr);
	for (const auto& partner : partners) game.npcManager->removeNPCOnlyFromList(partner);
	game.global.feature.partnerCharacterSystem = previousRestore;
	game.global.data.characterIndex = previousCharacter;
	resources.setActiveResourcePackById(resourceId);
	std::filesystem::remove_all(root, error);
	check(!error, "removes temporary partner skill source files");
}

void testAuthoredLayout(ResourceManager& resources)
{
	context = "authored-mod";
	Config::useQingyuUi = false;
	if (!check(resources.setActiveResourcePackById("JXQY2"), "fixture base resource selects")) return;
	const auto root = makeUniqueTestDirectory("jxqy_menu_mouse_wheel");
	auto write = [&](const std::string& relative, const std::string& text)
	{
		const auto target = root / relative;
		std::error_code error;
		std::filesystem::create_directories(target.parent_path(), error);
		std::ofstream output(target, std::ios::binary);
		output << text;
		return check(!error && static_cast<bool>(output), "writes isolated " + relative);
	};
	const std::string goodsPrefix = "ini/ui/goods/";
	std::string definition = "[menu]\nname=AuthoredGoods\nwindow=" + goodsPrefix + "window.ini\n"
		"[component1]\ntype=Scrollbar\nname=scrollbar\nfile=" + goodsPrefix + "scrollbar.ini\n"
		"[component2]\ntype=Label\nname=decoration\nfile=" + goodsPrefix + "decoration.ini\n";
	for (int i = 0; i < 6; ++i)
	{
		definition += "[component" + std::to_string(i + 3) + "]\ntype=Item\nname=item"
			+ std::to_string(i + 1) + "\nfile=" + goodsPrefix + "item" + std::to_string(i + 1) + ".ini\n";
		write(goodsPrefix + "item" + std::to_string(i + 1) + ".ini", "[Init]\nLeft="
			+ std::to_string(20 + (i % 2) * 42) + "\nTop=" + std::to_string(20 + (i / 2) * 42)
			+ "\nWidth=32\nHeight=32\n");
	}
	write(goodsPrefix + "goods.menu.ini", definition);
	write(goodsPrefix + "window.ini", "[Init]\nLeft=100\nTop=100\nWidth=170\nHeight=170\nScale=1.5\n");
	write(goodsPrefix + "scrollbar.ini", "[Init]\nLeft=130\nTop=20\nWidth=20\nHeight=120\nLineSize=2\nPageSize=6\n");
	write(goodsPrefix + "decoration.ini", "[Init]\nLeft=-30\nTop=10\nWidth=25\nHeight=20\nText=Decor\n");
	const std::string tipPrefix = "ini/ui/tooltip/";
	write(tipPrefix + "tooltip.menu.ini", "[menu]\nwindow=" + tipPrefix + "window.ini\n"
		"[component1]\ntype=Label\nname=intro2\nfile=" + tipPrefix + "intro.ini\n"
		"[component2]\ntype=MemoText\nname=body\nfile=" + tipPrefix + "body.ini\n");
	write(tipPrefix + "window.ini", "[Init]\nWidth=220\nHeight=220\n");
	write(tipPrefix + "intro.ini", "[Init]\nLeft=12\nTop=12\nWidth=196\nHeight=190\n");
	write(tipPrefix + "body.ini", "[Init]\nLeft=12\nTop=12\nWidth=196\nHeight=190\nFitLines=1\nFont=14\n");
	{
		GameManager game;
		game.global.applyResourceManifestFeatures(resources.getActiveManifest());
		game.global.loadUiSettings();
		game.goodsManager.configureLayout();
		game.magicManager.configureLayout();
		game.menu->init();
		File::setActiveResourceRoot(root.generic_string());
		File::setUiResourceFallbackRoots({});
		game.menu->goodsMenu->init();
		game.menu->toolTip->init();
		auto bag = game.menu->goodsMenu;
		check(bag->item.size() == 6 && bag->scrollbar && bag->scrollbar->lineSize == 2,
			"loads six authored slots with two columns from disk");
		check(bag->rect.w == 255 && bag->item.front()->rect.w == 48,
			"authored parent and child geometry use the configured scale");
		testWholeMenu(*game.menu, bag, bag->scrollbar, 1);
		auto decoration = bag->getComponentByName("decoration");
		check(decoration && decoration->rect.x < bag->rect.x,
			"authored decoration lies outside the panel rectangle");
		check(game.menu->toolTip->supportsFullDetails(), "authored tooltip loads a paged body");
		testToolTip(*game.menu);
		MenuMouseWheelTestAccess::resize(*bag, 800, 600);
		showOnly(*game.menu, bag);
		bag->scrollbar->setPosition(0);
		decoration = bag->getComponentByName("decoration");
		check(decoration && wheel(*game.menu, center(*decoration), 1)
			&& bag->scrollbar->position == 1,
			"authored decoration retains wheel ownership after resize");
	}
	resources.setActiveResourcePackById("JXQY2");
	std::error_code error;
	std::filesystem::remove_all(root, error);
	check(!error, "isolated authored fixture is removed");
}
}

bool runMenuMouseWheelTests()
{
	checks = failures = 0;
	testDispatchContract();
	check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"test starts without an SDL video window");
	Engine::getInstance()->setWindowSize(1024, 768);
	const auto repositoryRoot = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const auto assetsRoot = repositoryRoot / "assets";
	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	File::setActiveResourceRoot("");
	File::setCommonResourceRoot("");
	File::setResourceFallbackRoots({});
	File::setUiResourceFallbackRoots({});
	auto& resources = ResourceManager::instance();
	if (!check(resources.initialize(assetsRoot.generic_string()), "read-only resource collection initializes"))
		return false;
	const bool previousTheme = Config::useQingyuUi;
	for (const bool qingyu : { false, true })
	{
		Config::useQingyuUi = qingyu;
		for (const char* id : { "JXQY2", "YYCS", "XJXQY" })
		{
			context = std::string(id) + (qingyu ? "/qingyu" : "/original");
			if (!check(resources.setActiveResourcePackById(id), "resource selected")) continue;
			GameManager game;
			const auto& manifest = resources.getActiveManifest();
			game.global.useWav = manifest.useWav;
			game.global.applyResourceManifestFeatures(manifest);
			game.global.loadUiSettings();
			game.goodsManager.configureLayout();
			game.magicManager.configureLayout();
			game.global.data.canInput = true;
			game.menu->init();
			testNormalMenuOpen(game);
			auto& menu = *game.menu;
			for (int line = 0; line < 80; ++line) game.memo.memo.push_back("Wheel memo " + std::to_string(line));
			menu.memoMenu->reRange(60);
			for (const Point size : { Point{ 1024, 768 }, Point{ 640, 480 } })
			{
				Engine::getInstance()->setWindowSize(size.x, size.y);
				MenuMouseWheelTestAccess::resize(menu, size.x, size.y);
				menu.memoMenu->reRange(60);
				context = std::string(id) + (qingyu ? "/qingyu/" : "/original/")
					+ std::to_string(size.x);
				testWholeMenu(menu, menu.goodsMenu, menu.goodsMenu->scrollbar, 1);
				testWholeMenu(menu, menu.magicMenu, menu.magicMenu->scrollbar, 1);
				testWholeMenu(menu, menu.memoMenu, menu.memoMenu->scrollbar, 3);
				if (menu.equipMenu->magicScrollbar != nullptr)
				{
					testWholeMenu(menu, menu.equipMenu, menu.equipMenu->magicScrollbar, 1);
					testIntegratedMagicScrollbarDrag(game);
				}
			}
			Engine::getInstance()->setWindowSize(1024, 768);
			MenuMouseWheelTestAccess::resize(menu, 1024, 768);
			testOverlap(menu);
			testToolTip(menu);
			testShopAndPartner(menu);
			testMagicDetails(game);
			testDecorativeAndAncestorBoundaries(menu);
			testPointerAndFocus(game);
			testLegacyChoice(menu);
			testCurrentMagicLists(game);
			testSavedPartnerMagic(game, resources);
			check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
				"production menu fixture remains headless");
			std::cout << "MOUSE_WHEEL completed " << context << '\n';
		}
	}
	testAuthoredLayout(resources);
	Config::useQingyuUi = previousTheme;
	resources.setActiveResourcePackById("JXQY2");
	std::cout << "MOUSE_WHEEL checks=" << checks << " failures=" << failures << '\n';
	return failures == 0;
}
