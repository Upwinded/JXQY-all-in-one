#include "BuySellMenu.h"
#include "../../Engine/Engine.h"
#include "ControllerPromptPresenter.h"
#include "GoodsMenu.h"
#include "MenuResource.h"
#include "MenuMouseWheel.h"
#include "../Data/BuySellInventory.h"
#include "../Data/NPC.h"
#include "../GameManager/GameManager.h"
#include "BottomMenu.h"
#include "EquipMenu.h"
#include "MagicMenu.h"
#include "MemoMemu.h"
#include "PracticeMenu.h"
#include "StateMenu.h"
#include "ToolTip.h"
#include "TopMenu.h"
#include "../GameManager/SaveFileManager.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <utility>

BuySellMenu * BuySellMenu::this_ = nullptr;

namespace
{
void addSaleProceeds(int itemCount, int unitPrice)
{
	if (gm == nullptr || gm->player == nullptr || itemCount <= 0 || unitPrice <= 0)
	{
		return;
	}
	const int64_t proceeds = static_cast<int64_t>(itemCount) * unitPrice;
	const int64_t updatedMoney = static_cast<int64_t>(gm->player->money) + proceeds;
	gm->player->setMoney(updatedMoney);
}

std::string resolveBuySellListPath(const std::string& list)
{
	std::string savePath =
		SaveFileManager::CurrentPath() + list;
	if (File::fileExist(savePath))
	{
		return savePath;
	}
	return std::string(BUYSELL_FOLDER) + list;
}

bool readTextFile(const std::string& fileName, std::string& text)
{
	text.clear();
	std::unique_ptr<char[]> content;
	int len = File::readFile(fileName, content);
	if (len <= 0 || content == nullptr)
	{
		return false;
	}
	text.assign(content.get(), len);
	return true;
}

void loadInventoryGoods(const BuySellInventoryData& inventory,
	GoodsInfo goodsList[BUYSELL_GOODS_COUNT],
	int& currentListCount,
	bool& numberValid,
	int& buyPercent,
	int& recyclePercent,
	bool forceNumberValid)
{
	currentListCount = std::max(0, std::min(inventory.count, BUYSELL_GOODS_COUNT));
	numberValid = forceNumberValid || inventory.numberValid;
	buyPercent = inventory.buyPercent;
	recyclePercent = inventory.recyclePercent;
	for (int i = 0; i < currentListCount; i++)
	{
		if (i >= static_cast<int>(inventory.items.size()))
		{
			continue;
		}
		goodsList[i].iniFile = inventory.items[i].iniFile;
		goodsList[i].number = numberValid ? inventory.items[i].number : std::max(1, inventory.items[i].number);
		if (!goodsList[i].iniFile.empty())
		{
			goodsList[i].goods = std::make_shared<Goods>();
			goodsList[i].goods->initFromIni(goodsList[i].iniFile);
			if (!goodsList[i].goods->loadSucceeded)
			{
				goodsList[i].clear();
			}
		}
		else
		{
			goodsList[i].number = 0;
		}
	}
}

BuySellInventoryData makeInventoryData(const GoodsInfo goodsList[BUYSELL_GOODS_COUNT],
	int currentListCount,
	bool numberValid,
	int buyPercent,
	int recyclePercent)
{
	BuySellInventoryData inventory;
	inventory.count = std::max(0, std::min(currentListCount, BUYSELL_GOODS_COUNT));
	inventory.numberValid = numberValid;
	inventory.buyPercent = buyPercent;
	inventory.recyclePercent = recyclePercent;
	inventory.items.resize(inventory.count);
	for (int i = 0; i < inventory.count; i++)
	{
		inventory.items[i].iniFile = goodsList[i].iniFile;
		inventory.items[i].number = goodsList[i].number;
	}
	return inventory;
}
}

BuySellMenu::BuySellMenu()
{
	name = "BuySellMenu";
	init();
	setPriority(epMax);
	visible = false;
	this_ = this;
}

BuySellMenu::~BuySellMenu()
{
	freeResource();
	this_ = nullptr;
}

BuySellMenu * BuySellMenu::getInstance()
{
	return this_;
}

void BuySellMenu::clearGoodsList()
{
	for (size_t i = 0; i < BUYSELL_GOODS_COUNT; i++)
	{
		goodsList[i].clear();
	}
	currentListCount = 0;
	currentListFile = "";
	currentShopOwner.reset();
	currentListOwnedByNPC = false;
	numberValid = false;
	canSellSelfGoods = true;
	buyPercent = 100;
	recyclePercent = 100;
}

bool BuySellMenu::saveNumberValidList()
{
	if (!numberValid || currentListCount <= 0)
	{
		return true;
	}

	BuySellInventoryData inventory = makeInventoryData(goodsList, currentListCount, true, buyPercent, recyclePercent);
	std::string inventoryText = BuySellInventory::serializeText(inventory);
	if (currentListOwnedByNPC)
	{
		auto owner = currentShopOwner.lock();
		if (owner != nullptr)
		{
			owner->buyIniString = BuySellInventory::encodeString(inventoryText);
			return true;
		}
		return false;
	}

	if (currentListFile.empty())
	{
		return false;
	}
	if (!File::writeFileChecked(
			SaveFileManager::CurrentPath() + currentListFile,
			inventoryText.data(),
			static_cast<int>(inventoryText.size())))
	{
		return false;
	}
	SaveFileManager::AppendFile(currentListFile);
	return true;
}

bool BuySellMenu::buyFromShopSlot(int shopIndex, int bagDestination)
{
	if (!visible || gm == nullptr || gm->menu == nullptr || gm->menu->goodsMenu == nullptr
		|| shopIndex < 0 || shopIndex >= BUYSELL_GOODS_COUNT
		|| (bsKind != bsBuy && bsKind != bsSell))
	{
		return false;
	}
	auto& stock = goodsList[shopIndex];
	if (stock.iniFile.empty())
	{
		return false;
	}
	const bool resale = bsKind == bsSell;
	const bool finite = resale || numberValid;
	if (finite && stock.number <= 0)
	{
		if (!resale)
		{
			gm->showMessage("该物品已售罄");
		}
		return !resale;
	}

	// Only dragging a resale entry buys back the whole stack.
	const int count = resale && bagDestination >= 0 ? stock.number : 1;
	if (!gm->goodsManager.buyItem(stock.iniFile, count, bagDestination))
	{
		return true;
	}
	if (finite)
	{
		stock.number -= count;
		if (resale && stock.number == 0)
		{
			stock.clear();
		}
		updateGoods();
	}
	gm->menu->goodsMenu->updateMoney();
	return true;
}

bool BuySellMenu::sellOneFromPlayerSlot(int playerIndex)
{
	return sellFromPlayerSlot(playerIndex, -1);
}

bool BuySellMenu::sellFromPlayerSlot(int playerIndex, int shopDestination)
{
	if (!visible || gm == nullptr || gm->player == nullptr || gm->menu == nullptr
		|| gm->menu->goodsMenu == nullptr)
	{
		return false;
	}
	if (bsKind != bsSell && !canSellSelfGoods)
	{
		gm->showMessage("当前只能买物品");
		return true;
	}
	auto& inventory = gm->goodsManager;
	const bool dragging = shopDestination >= 0;
	if (!inventory.goodsListExists(playerIndex) || (!dragging && !inventory.isStoreIndex(playerIndex)))
	{
		return false;
	}
	auto& source = inventory.goodsList[playerIndex];
	const int count = dragging ? source.number : 1;
	const int sellPrice = source.goods->getSellPrice(recyclePercent);
	if (sellPrice <= 0 || !stockGoods(source, count, shopDestination))
	{
		return true;
	}
	addSaleProceeds(count, sellPrice);
	source.number -= count;
	if (source.number == 0)
	{
		source.clear();
	}
	inventory.refreshEquipmentEffects();
	inventory.updateMenu(playerIndex);
	gm->menu->goodsMenu->updateMoney();
	return true;
}

void BuySellMenu::buy(const std::string & list, std::shared_ptr<NPC> owner, bool canSell)
{
	BuySellInventoryData inventory;
	bool loaded = false;
	if (owner != nullptr && !owner->buyIniString.empty())
	{
		std::string decoded;
		loaded = BuySellInventory::decodeString(owner->buyIniString, decoded)
			&& BuySellInventory::parseText(decoded, inventory);
	}
	const bool ownedByNPC = loaded;
	if (!loaded && !list.empty())
	{
		std::string inventoryText;
		loaded = readTextFile(resolveBuySellListPath(list), inventoryText)
			&& BuySellInventory::parseText(inventoryText, inventory);
	}
	if (!loaded)
	{
		GameLog::write("BuySellMenu::buy skipped: inventory load failed: %s", list.c_str());
		return;
	}

	bsKind = bsBuy;
	if (scrollbar) scrollbar->setPosition(scrollbar->min);
	for (size_t i = 0; i < item.size(); i++)
	{
		if (item[i])
		{
			item[i]->dragType = dtBuy;
			item[i]->dragIndex = i;
		}
	}
	addChild(gm->menu->goodsMenu);
	clearGoodsList();
	canSellSelfGoods = canSell;
	currentListFile = list;
	currentShopOwner = owner;
	currentListOwnedByNPC = ownedByNPC;
	loadInventoryGoods(inventory, goodsList, currentListCount, numberValid, buyPercent, recyclePercent, ownedByNPC);
	updateGoods();
	clearButtonChecked();
	setGoodsButtonChecked();
	visible = true;
	prepareControllerFocusForRun();
	GameLog::write("BuySellMenu::buy start");
	run();
	clearControllerFocus();
	GameLog::write("BuySellMenu::buy over");
	if (!saveNumberValidList())
	{
		gm->showMessage("商店库存保存失败");
	}
	clearButtonChecked();
	visible = false;
	gm->menu->toolTip->visible = false;
	gm->menu->upMenu->addChild(gm->menu->toolTip);
	gm->menu->upMenu->addChild(gm->menu->goodsMenu);
	GameLog::write("BuySellMenu::buy free");
}

void BuySellMenu::sell(const std::string & list)
{
	std::string inventoryText;
	BuySellInventoryData inventory;
	const bool loaded = !list.empty()
		&& readTextFile(resolveBuySellListPath(list), inventoryText)
		&& BuySellInventory::parseText(inventoryText, inventory);
	if (!list.empty() && !loaded)
	{
		GameLog::write("BuySellMenu::sell skipped: inventory load failed: %s", list.c_str());
		return;
	}
	// Legacy scripts also use SellGoods for ordinary stocked merchants.
	// Keep empty pawnshop lists and finite inventories in resale mode.
	if (loaded && inventory.count > 0 && !inventory.numberValid)
	{
		buy(list);
		return;
	}
	bsKind = bsSell;
	if (scrollbar) scrollbar->setPosition(scrollbar->min);
	for (size_t i = 0; i < item.size(); i++)
	{
		if (item[i])
		{
			item[i]->dragType = dtSell;
			item[i]->dragIndex = i;
		}
	}
	addChild(gm->menu->goodsMenu);
	clearGoodsList();
	currentListFile = list;
	if (loaded)
	{
		loadInventoryGoods(inventory, goodsList, currentListCount, numberValid, buyPercent, recyclePercent, true);
	}
	updateGoods();
	clearButtonChecked();
	setGoodsButtonChecked();
	visible = true;
	prepareControllerFocusForRun();
	run();
	clearControllerFocus();
	if (!saveNumberValidList())
	{
		gm->showMessage("商店库存保存失败");
	}
	clearButtonChecked();
	visible = false;
	gm->menu->toolTip->visible = false;
	gm->menu->upMenu->addChild(gm->menu->toolTip);
	gm->menu->upMenu->addChild(gm->menu->goodsMenu);
}

bool BuySellMenu::addGoodsItem(const std::string& itemName, int num)
{
	if (itemName.empty() || num <= 0)
	{
		return false;
	}
	GoodsInfo entry;
	entry.iniFile = itemName;
	entry.goods = std::make_shared<Goods>();
	entry.goods->initFromIni(itemName);
	return entry.goods->loadSucceeded && stockGoods(entry, num, -1);
}

bool BuySellMenu::stockGoods(const GoodsInfo& source, int count, int destination)
{
	if (destination < 0)
	{
		// Prefer an existing stack to an earlier empty slot.
		for (int i = 0; i < BUYSELL_GOODS_COUNT; ++i)
		{
			if (goodsList[i].matchesFile(source.iniFile))
			{
				destination = i;
				break;
			}
			if (destination < 0 && goodsList[i].iniFile.empty())
			{
				destination = i;
			}
		}
	}
	if (destination < 0 || destination >= BUYSELL_GOODS_COUNT)
	{
		return false;
	}
	auto& stock = goodsList[destination];
	if (stock.iniFile.empty())
	{
		stock.iniFile = source.iniFile;
		stock.goods = std::make_shared<Goods>(*source.goods);
		stock.number = count;
	}
	else
	{
		if (!stock.matchesFile(source.iniFile) || stock.number > INT_MAX - count)
		{
			return false;
		}
		stock.number += count;
	}
	currentListCount = std::max(currentListCount, destination + 1);
	updateGoods();
	return true;
}

void BuySellMenu::setGoodsButtonChecked()
{
	gm->menu->cancelControllerInteraction();
	// The ordinary inventory menus are refreshed lazily after a game load.
	// Buy/sell opens the goods panel directly instead of going through the
	// MenuController descriptor, so refresh it at this entry point as well.
	gm->menu->goodsMenu->updateGoods();
	gm->menu->goodsMenu->updateMoney();
	gm->menu->goodsMenu->visible = true;
	if (gm->menu->topMenu && gm->menu->topMenu->goodsBtn) gm->menu->topMenu->goodsBtn->checked = true;
	if (gm->menu->bottomMenu->goodsBtn) gm->menu->bottomMenu->goodsBtn->checked = true;
}

void BuySellMenu::clearButtonChecked()
{
	gm->menu->cancelControllerInteraction();
	gm->menu->practiceMenu->visible = false;
	gm->menu->equipMenu->visible = false;
	gm->menu->stateMenu->visible = false;
	gm->menu->magicMenu->visible = false;
	gm->menu->memoMenu->visible = false;
	gm->menu->goodsMenu->visible = false;
	if (gm->menu->topMenu)
	{
		if (gm->menu->topMenu->magicBtn) gm->menu->topMenu->magicBtn->checked = false;
		if (gm->menu->topMenu->goodsBtn) gm->menu->topMenu->goodsBtn->checked = false;
		if (gm->menu->topMenu->notesBtn) gm->menu->topMenu->notesBtn->checked = false;
		if (gm->menu->topMenu->stateBtn) gm->menu->topMenu->stateBtn->checked = false;
		if (gm->menu->topMenu->xiulianBtn) gm->menu->topMenu->xiulianBtn->checked = false;
		if (gm->menu->topMenu->equipBtn) gm->menu->topMenu->equipBtn->checked = false;
	}
	if (gm->menu->bottomMenu->magicBtn) gm->menu->bottomMenu->magicBtn->checked = false;
	if (gm->menu->bottomMenu->goodsBtn) gm->menu->bottomMenu->goodsBtn->checked = false;
	if (gm->menu->bottomMenu->notesBtn) gm->menu->bottomMenu->notesBtn->checked = false;
	if (gm->menu->bottomMenu->stateBtn) gm->menu->bottomMenu->stateBtn->checked = false;
	if (gm->menu->bottomMenu->xiulianBtn) gm->menu->bottomMenu->xiulianBtn->checked = false;
	if (gm->menu->bottomMenu->equipBtn) gm->menu->bottomMenu->equipBtn->checked = false;
}

void BuySellMenu::updateGoods()
{
	for (size_t i = 0; i < item.size(); i++)
	{
		if (item[i] == nullptr || scrollbar == nullptr) continue;

		int listIndex = i + scrollbar->position * scrollbar->lineSize;
		item[i]->dragIndex = listIndex;

		item[i]->impImage = nullptr;

		item[i]->setStr("");
		if (listIndex >= 0 && listIndex < BUYSELL_GOODS_COUNT &&
			goodsList[listIndex].iniFile != "" && goodsList[listIndex].goods != nullptr)
		{
			item[i]->impImage = MenuResource::createGoodsMenuImage(
				goodsList[listIndex].goods);
			if (bsKind == bsSell || numberValid)
			{
				item[i]->setStr(convert::formatString("%d", goodsList[listIndex].number));
			}
		}
	}
}

int BuySellMenu::resolveShopSlotIndex(int visibleIndex) const
{
	if (scrollbar == nullptr || visibleIndex < 0
		|| visibleIndex >= static_cast<int>(item.size())
		|| item[visibleIndex] == nullptr)
	{
		return -1;
	}
	const int shopIndex = visibleIndex
		+ scrollbar->position * scrollbar->lineSize;
	return shopIndex >= 0 && shopIndex < BUYSELL_GOODS_COUNT
		? shopIndex
		: -1;
}

void BuySellMenu::configureControllerFocus()
{
	controllerPaneRouter.clear();

	SlotGridBinding shopBinding;
	shopBinding.focusIdPrefix = "buy-sell-shop-item-";
	shopBinding.items = item;
	shopBinding.scrollbar = scrollbar;
	shopBinding.resolveLogicalIndex = [this](int visibleIndex)
	{
		return resolveShopSlotIndex(visibleIndex);
	};
	shopBinding.primary = [this](int shopIndex, int)
	{
		buyFromShopSlot(shopIndex);
	};
	shopBinding.details = [this](int shopIndex, int visibleIndex)
	{
		showShopControllerDetails(shopIndex, visibleIndex);
	};
	shopBinding.hideDetails = [this]() { hideControllerDetails(); };
	shopBinding.refreshAfterScroll = [this]()
	{
		position = scrollbar != nullptr ? scrollbar->position : -1;
		updateGoods();
	};
	shopSlotGridController.bind(std::move(shopBinding));

	SlotGridBinding playerBinding;
	playerBinding.focusIdPrefix = "buy-sell-player-item-";
	SlotGridView playerView;
	if (gm != nullptr && gm->menu != nullptr && gm->menu->goodsMenu != nullptr)
	{
		playerView = gm->menu->goodsMenu->controllerBagView();
	}
	applySlotGridView(playerBinding, std::move(playerView));
	controllerPlayerScrollPosition = playerBinding.scrollbar != nullptr
		? playerBinding.scrollbar->position
		: -1;
	playerBinding.primary = [this](int playerIndex, int)
	{
		sellOneFromPlayerSlot(playerIndex);
	};
	playerBinding.details = [this](int playerIndex, int visibleIndex)
	{
		showPlayerControllerDetails(playerIndex, visibleIndex);
	};
	playerBinding.hideDetails = [this]() { hideControllerDetails(); };
	std::weak_ptr<Scrollbar> playerScrollbar = playerBinding.scrollbar;
	std::function<void()> refreshPlayerBag =
		std::move(playerBinding.refreshAfterScroll);
	playerBinding.refreshAfterScroll =
		[this,
		playerScrollbar,
		refreshPlayerBag = std::move(refreshPlayerBag)]()
	{
		auto currentScrollbar = playerScrollbar.lock();
		controllerPlayerScrollPosition = currentScrollbar != nullptr
			? currentScrollbar->position
			: -1;
		if (refreshPlayerBag)
		{
			refreshPlayerBag();
		}
	};
	playerSlotGridController.bind(std::move(playerBinding));

	controllerPaneRouter.registerTargetPane(
		ShopControllerPaneId,
		shopSlotGridController,
		[this]()
		{
			return scrollbar != nullptr && !item.empty();
		},
		[this]()
		{
			hideControllerDetails();
		});
	controllerPaneRouter.registerTargetPane(
		PlayerControllerPaneId,
		playerSlotGridController,
		[this]()
		{
			return gm != nullptr && gm->menu != nullptr
				&& gm->menu->goodsMenu != nullptr
				&& gm->menu->goodsMenu->scrollbar != nullptr
				&& !gm->menu->goodsMenu->item.empty();
		},
		[this]()
		{
			hideControllerDetails();
		});
	controllerPaneRouter.setDefaultPane(ShopControllerPaneId);
}

void BuySellMenu::prepareControllerFocusForRun()
{
	if (gm != nullptr && gm->menu != nullptr && gm->menu->goodsMenu != nullptr)
	{
		gm->menu->goodsMenu->deactivateControllerFocus();
	}
	position = scrollbar != nullptr ? scrollbar->position : -1;
	configureControllerFocus();
	controllerPaneRouter.activateDefaultPane();
}

void BuySellMenu::clearControllerFocus()
{
	controllerPaneRouter.suspend();
	hideControllerDetails();
}

void BuySellMenu::showControllerDetails(
	const std::shared_ptr<Goods>& goods, const PElement& anchor)
{
	if (gm == nullptr || gm->menu == nullptr || gm->menu->toolTip == nullptr
		|| gm->menu->upMenu == nullptr || goods == nullptr || anchor == nullptr)
	{
		hideControllerDetails();
		return;
	}
	gm->menu->showGoodsToolTip(getMySharedPtr(), goods, anchor);
}

void BuySellMenu::showShopControllerDetails(
	int shopIndex, int visibleIndex)
{
	const bool validGoods = shopIndex >= 0
		&& shopIndex < BUYSELL_GOODS_COUNT
		&& goodsList[shopIndex].goods != nullptr
		&& !goodsList[shopIndex].iniFile.empty()
		&& (bsKind != bsSell || goodsList[shopIndex].number > 0);
	if (gm == nullptr || gm->menu == nullptr || gm->menu->toolTip == nullptr
		|| gm->menu->upMenu == nullptr || !validGoods
		|| visibleIndex < 0 || visibleIndex >= static_cast<int>(item.size())
		|| item[visibleIndex] == nullptr)
	{
		hideControllerDetails();
		return;
	}
	showControllerDetails(goodsList[shopIndex].goods, item[visibleIndex]);
}

void BuySellMenu::showPlayerControllerDetails(
	int playerIndex, int visibleIndex)
{
	if (gm == nullptr || gm->menu == nullptr || gm->menu->goodsMenu == nullptr
		|| gm->menu->toolTip == nullptr || gm->menu->upMenu == nullptr
		|| !gm->goodsManager.goodsListExists(playerIndex)
		|| visibleIndex < 0
		|| visibleIndex >= static_cast<int>(gm->menu->goodsMenu->item.size())
		|| gm->menu->goodsMenu->item[visibleIndex] == nullptr)
	{
		hideControllerDetails();
		return;
	}
	showControllerDetails(
		gm->goodsManager.goodsList[playerIndex].goods,
		gm->menu->goodsMenu->item[visibleIndex]);
}

void BuySellMenu::hideControllerDetails()
{
	if (gm != nullptr && gm->menu != nullptr)
	{
		gm->menu->hideToolTip();
	}
}

void BuySellMenu::onEvent()
{
	if (!visible)
	{
		return;
	}
	updateDataBindings();
	if (currentDragItem != nullptr)
	{
		clearControllerFocus();
	}
	if (scrollbar != nullptr && position != scrollbar->position)
	{
		clearControllerFocus();
		position = scrollbar->position;
		updateGoods();
	}
	if (gm != nullptr && gm->menu != nullptr && gm->menu->goodsMenu != nullptr
		&& gm->menu->goodsMenu->scrollbar != nullptr
		&& controllerPlayerScrollPosition
			!= gm->menu->goodsMenu->scrollbar->position)
	{
		clearControllerFocus();
		controllerPlayerScrollPosition =
			gm->menu->goodsMenu->scrollbar->position;
	}
	if (closeBtn && closeBtn->getResult(erClick))
	{
		clearControllerFocus();
		logicRunning = false;
	}
	for (size_t i = 0; i < item.size(); i++)
	{
		if (item[i] == nullptr) continue;

		int listIndex = scrollbar ? scrollbar->position * scrollbar->lineSize + static_cast<int>(i) : -1;
		unsigned int ret = item[i]->getResult();
		const bool validSlot = listIndex >= 0 && listIndex < BUYSELL_GOODS_COUNT;
		if ((ret & erClick) && validSlot && gm->menu &&
			gm->menu->openGoodsDetailsOnClick(getMySharedPtr(), item[i], ret, goodsList[listIndex].goods))
		{
			continue;
		}
		if (ret & (erClick | erMouseRDown | erDropped))
		{
			clearControllerFocus();
		}
		if (gm->menu && ((ret & erHideHint) || ((ret & erShowHint) && scrollbar)))
		{
			const bool showGoods = validSlot && !goodsList[listIndex].iniFile.empty()
				&& (bsKind == bsBuy || goodsList[listIndex].number > 0);
			gm->menu->updateGoodsHint(getMySharedPtr(), item[i], ret,
				showGoods ? goodsList[listIndex].goods : nullptr);
		}
#ifdef __MOBILE__
		if (ret & erClick || ret & erMouseRDown)
#else
		if (ret & erMouseRDown)
#endif
		{
			gm->menu->toolTip->visible = false;
			item[i]->resetHint();
			buyFromShopSlot(listIndex);
		}
		if ((ret & erDropped) && validSlot && item[i]->dropType == dtGoods)
		{
			sellFromPlayerSlot(item[i]->dropIndex, listIndex);
		}
	}
}

bool BuySellMenu::scrollMouseWheel(int steps, const PElement& sourceElement)
{
	if (!visible || dragging != TOUCH_UNTOUCHEDID || currentDragItem != nullptr)
	{
		return false;
	}
	const auto playerBag = gm != nullptr && gm->menu != nullptr
		? gm->menu->goodsMenu : nullptr;
	if (sourceElement != nullptr && playerBag != nullptr
		&& menuMouseWheelSourceBelongsTo(sourceElement, playerBag))
	{
		if (!playerBag->visible || !playerBag->canDraw
			|| !playerBag->activated || !playerBag->needEvents)
		{
			return false;
		}
		return playerSlotGridController.scrollRows(steps);
	}
	if (sourceElement != nullptr
		&& !menuMouseWheelSourceBelongsTo(sourceElement, getMySharedPtr()))
	{
		return false;
	}
	return shopSlotGridController.scrollRows(steps);
}

bool BuySellMenu::onHandleMouseWheel(AEvent& event)
{
	if (!visible)
	{
		return false;
	}
	if (dragging != TOUCH_UNTOUCHEDID || currentDragItem != nullptr)
	{
		return true;
	}
	const auto playerBag = gm != nullptr && gm->menu != nullptr
		? gm->menu->goodsMenu : nullptr;
	const auto tooltip = gm != nullptr && gm->menu != nullptr
		? gm->menu->toolTip : nullptr;
	const int steps = menuMouseWheelSteps(event);
	if (tooltip != nullptr
		&& menuMouseWheelContains(tooltip, event.eventX, event.eventY))
	{
		if (tooltip->isExpanded())
		{
			tooltip->dispatchMouseWheel(event);
		}
		else
		{
			const auto sourceOwner = tooltip->getSourceOwner();
			const auto sourceElement = tooltip->getSourceElement();
			if (menuMouseWheelSourceBelongsTo(sourceElement, sourceOwner)
				&& (sourceOwner.get() == this || sourceOwner == playerBag))
			{
				scrollMouseWheel(steps, sourceElement);
			}
		}
		return true;
	}
	if (menuMouseWheelContains(playerBag, event.eventX, event.eventY, tooltip.get()))
	{
		scrollMouseWheel(steps, playerBag);
	}
	else if (menuMouseWheelContains(getMySharedPtr(), event.eventX, event.eventY, tooltip.get()))
	{
		scrollMouseWheel(steps);
	}
	return true;
}

bool BuySellMenu::onHandleEvent(AEvent & e)
{
	if (!visible)
	{
		return false;
	}
	if ((e.eventType == ET_MOUSEDOWN
			&& e.eventData == MBC_MOUSE_LEFT)
		|| e.eventType == ET_FINGERDOWN)
	{
		adoptUIFocusPointerTarget(
			e.eventType == ET_MOUSEDOWN ? TOUCH_MOUSEID : e.eventData);
	}
	if (dispatchKeyboardUIAction(e, *this))
	{
		return true;
	}
	return false;
}

bool BuySellMenu::onHandleUIAction(UIAction action)
{
	if (!visible)
	{
		return false;
	}
	if (gm && gm->menu && gm->menu->toolTip && gm->menu->toolTip->turnPage(action)) return true;
	if (action == UIAction::Cancel)
	{
		clearControllerFocus();
		logicRunning = false;
		return true;
	}
	if (action == UIAction::Secondary)
	{
		hideControllerDetails();
		return true;
	}
	return controllerPaneRouter.handleAction(action);
}

void BuySellMenu::onDrawEnd()
{
	if (!visible || engine == nullptr)
	{
		return;
	}
	if (!ControllerPromptPresenter::canPresentForOwner(
		this, ControllerPromptOwnerPolicy::CurrentRunOwner))
	{
		return;
	}
	static const std::vector<ControllerPromptItem> PromptItems =
	{
		{ GameInput::InputAction::NavigateUp, "选择" },
		{ GameInput::InputAction::Confirm, "买入/卖出一个" },
		{ GameInput::InputAction::ShowDetails, "详情" },
		{ GameInput::InputAction::PreviousPanel, "切换区域" },
		{ GameInput::InputAction::NextPanel, "切换区域" },
		{ GameInput::InputAction::Cancel, "离开" },
	};
	int windowWidth = 0;
	int windowHeight = 0;
	engine->getWindowSize(windowWidth, windowHeight);
	ControllerPromptDrawOptions options;
	options.width = std::min(windowWidth - 16, 900);
	options.x = std::max(8, (windowWidth - options.width) / 2);
	options.height = std::min(48, windowHeight);
	options.y = std::max(0, windowHeight - options.height - 8);
	options.fontSize = windowWidth < 720 ? 12 : 14;
	ControllerPromptPresenter::draw(
		engine, engine->inputActions(), PromptItems, options,
		controllerPromptTextureCache);
}

void BuySellMenu::onWindowResize(int width, int height)
{
	GoodsInfo savedGoodsList[BUYSELL_GOODS_COUNT];
	for (int i = 0; i < BUYSELL_GOODS_COUNT; i++)
	{
		savedGoodsList[i] = goodsList[i];
	}
	int savedBsKind = bsKind;
	int savedPosition = scrollbar != nullptr ? scrollbar->position : position;
	int savedCurrentListCount = currentListCount;
	std::string savedCurrentListFile = currentListFile;
	std::weak_ptr<NPC> savedShopOwner = currentShopOwner;
	bool savedListOwnedByNPC = currentListOwnedByNPC;
	bool savedNumberValid = numberValid;
	bool savedCanSellSelfGoods = canSellSelfGoods;
	int savedBuyPercent = buyPercent;
	int savedRecyclePercent = recyclePercent;
	int savedControllerPaneId = controllerPaneRouter.selectedPaneId();
	bool savedVisible = visible;
	bool savedLogicRunning = logicRunning;
	bool savedEventOccupied = eventOccupied;

	init();

	bsKind = savedBsKind;
	for (int i = 0; i < BUYSELL_GOODS_COUNT; i++)
	{
		goodsList[i] = savedGoodsList[i];
	}
	currentListCount = savedCurrentListCount;
	currentListFile = std::move(savedCurrentListFile);
	currentShopOwner = std::move(savedShopOwner);
	currentListOwnedByNPC = savedListOwnedByNPC;
	numberValid = savedNumberValid;
	canSellSelfGoods = savedCanSellSelfGoods;
	buyPercent = savedBuyPercent;
	recyclePercent = savedRecyclePercent;
	if (scrollbar != nullptr)
	{
		savedPosition = std::max(scrollbar->min, std::min(savedPosition, scrollbar->max));
		scrollbar->setPosition(savedPosition);
		position = scrollbar->position;
	}
	for (size_t i = 0; i < item.size(); i++)
	{
		if (item[i] == nullptr)
		{
			continue;
		}
		item[i]->dragType = bsKind == bsBuy ? dtBuy : dtSell;
		item[i]->dragIndex = static_cast<int>(i);
	}
	visible = savedVisible;
	logicRunning = savedLogicRunning;
	eventOccupied = savedEventOccupied;
	updateGoods();
	if (visible)
	{
		if (gm != nullptr && gm->menu != nullptr
			&& gm->menu->goodsMenu != nullptr)
		{
			addChild(gm->menu->goodsMenu);
		}
		setGoodsButtonChecked();
		if (savedControllerPaneId < 0
			|| !controllerPaneRouter.activatePane(savedControllerPaneId))
		{
			controllerPaneRouter.activateDefaultPane();
		}
	}
}

void BuySellMenu::init()
{
	freeResource();
	loadMenuDefinition("ini\\ui\\buysell\\buysell.menu.ini");

	title = getComponentByName<ImageContainer>("title");
	image = getComponentByName<ImageContainer>("image");
	closeBtn = getComponentByName<Button>("closeBtn");
	scrollbar = getComponentByName<Scrollbar>("scrollbar");

	item.clear();
	for (int i = 1;; i++)
	{
		std::string itemName = convert::formatString("item%d", i);
		auto itemComponent = getComponentByName<Item>(itemName);
		if (!itemComponent)
		{
			break;
		}
		itemComponent->dragType = dtSell;
		itemComponent->applyDefaultImageCentering();
		itemComponent->canShowHint = true;
		item.push_back(itemComponent);
	}

	if (scrollbar != nullptr)
	{
		scrollbar->pageSize = static_cast<int>(item.size());
		int lineSize = std::max(1, scrollbar->lineSize);
		int visibleCount = std::max(1, scrollbar->pageSize);
		int scrollableCount = std::max(0, BUYSELL_GOODS_COUNT - visibleCount);
		scrollbar->min = 0;
		scrollbar->max = (scrollableCount + lineSize - 1) / lineSize;
		scrollbar->position = scrollbar->min;
	}

	setChildRectReferToParent();
	configureControllerFocus();
}

void BuySellMenu::freeResource()
{
	controllerPromptTextureCache.itemTextTextures.clear();
	controllerPaneRouter.clear();
	shopSlotGridController.clear();
	playerSlotGridController.clear();
	hideControllerDetails();
	controllerPlayerScrollPosition = -1;
	title = nullptr;
	image = nullptr;
	closeBtn = nullptr;
	scrollbar = nullptr;
	item.clear();
	clearGoodsList();
	ConfigDrivenPanel::freeResource();
}
