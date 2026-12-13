#include "../File/File.h"
#include "../File/INIReader.h"
#include "../Game/Data/Goods.h"
#include "../Game/Data/NPC.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/GameManager/SaveFileManager.h"
#include "../Game/Menu/MsgBox.h"
#include "TestTemporaryDirectory.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
bool check(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool writeEquipmentFixture(
	const std::filesystem::path& root,
	const std::string& fileName,
	const std::string& part,
	int lifeMax = 0,
	int thewMax = 0,
	int manaMax = 0)
{
	std::error_code errorCode;
	std::filesystem::create_directories(
		root / "ini" / "goods", errorCode);
	std::ofstream output(
		root / "ini" / "goods" / fileName,
		std::ios::binary);
	if (!output)
	{
		return false;
	}
	output
		<< "[Init]\n"
		<< "Name=" << fileName << "\n"
		<< "Kind=1\n"
		<< "Part=" << part << "\n"
		<< "LifeMax=" << lifeMax << "\n"
		<< "ThewMax=" << thewMax << "\n"
		<< "ManaMax=" << manaMax << "\n";
	return true;
}

bool writeMagicFixture(
	const std::filesystem::path& root,
	const std::string& fileName)
{
	std::error_code errorCode;
	std::filesystem::create_directories(
		root / "ini" / "magic", errorCode);
	std::ofstream output(
		root / "ini" / "magic" / fileName,
		std::ios::binary);
	if (!output)
	{
		return false;
	}
	output
		<< "[Init]\n"
		<< "Name=Large Stack Magic\n";
	return true;
}

void setPlayerGoods(
	GoodsInfo& goodsInfo,
	const std::string& fileName,
	int number)
{
	goodsInfo.clear();
	goodsInfo.iniFile = fileName;
	goodsInfo.number = number;
	goodsInfo.goods = std::make_shared<Goods>();
	goodsInfo.goods->initFromIni(fileName);
}

void fillPlayerCarryDomains(GoodsManager& goodsManager)
{
	for (int index = 0; index < goodsManager.listLength(); index++)
	{
		if (!goodsManager.isStoreIndex(index)
			&& !goodsManager.isBottomIndex(index))
		{
			continue;
		}
		GoodsInfo& goodsInfo = goodsManager.goodsList[index];
		goodsInfo.clear();
		goodsInfo.iniFile = "full_slot_" + std::to_string(index) + ".ini";
		goodsInfo.number = 1;
		goodsInfo.goods = std::make_shared<Goods>();
		goodsInfo.goods->kind = gkNormal;
	}
}

bool hasSameGoodsState(
	const std::vector<GoodsInfo>& first,
	const std::vector<GoodsInfo>& second)
{
	if (first.size() != second.size())
	{
		return false;
	}
	for (size_t index = 0; index < first.size(); ++index)
	{
		if (first[index].iniFile != second[index].iniFile
			|| first[index].number != second[index].number
			|| first[index].goods != second[index].goods
			|| first[index].remainColdMilliseconds
				!= second[index].remainColdMilliseconds)
		{
			return false;
		}
	}
	return true;
}

bool testFullInventoryMessages(GameManager& game, const std::filesystem::path& root)
{
	{
		std::ofstream output(root / "ini" / "goods" / "random_capacity.ini", std::ios::binary);
		output << "[Init]\nName=Random capacity\nKind=1\nPart=head\nAttack=1>1\n";
		if (!check(output.good(), "write random equipment capacity fixture")) return false;
	}
	const auto previousNamespace = File::getActiveSaveNamespace();
	File::setPlatformStateParentForTests(root.string());
	File::setActiveSaveNamespace("full-inventory-messages");
	const auto previousMessageBox = game.menu->messageBox;
	auto messages = std::make_shared<MsgBox>();
	game.menu->messageBox = messages;
	auto& manager = game.goodsManager;
	const int previousListType = game.global.goodsLayout.listType;
	const int bagIndex = manager.storeBegin();
	const std::string fullMessage = u8"物品栏已满";
	const auto resetMessage = [&]()
	{
		messages->currentMessage = "unchanged";
		messages->visible = messages->showed = false;
	};
	const auto reportsFull = [&]()
	{
		return messages->currentMessage == fullMessage && messages->visible && messages->showed;
	};
	game.global.goodsLayout.listType = 0;
	fillPlayerCarryDomains(manager);
	const auto fullInventory = manager.goodsList;
	resetMessage();
	bool ok = check(!manager.addItem("head_a.ini", 1) && reportsFull()
		&& hasSameGoodsState(fullInventory, manager.goodsList),
		"a full stacking inventory reports an ordinary message and preserves its contents");
	const bool previousQingyu = game.global.feature.qingyuUi;
	const int previousMoney = game.player->money;
	game.global.feature.qingyuUi = true;
	game.player->money = 1000;
	resetMessage();
	ok = check(!manager.buyItem("random_capacity.ini", 1) && reportsFull()
		&& game.player->money == 1000 && hasSameGoodsState(fullInventory, manager.goodsList),
		"a failed purchase keeps the inventory and balance and reports capacity once") && ok;
	messages->setTime(messages->beginTime + messages->showinUTime + 1);
	messages->onUpdate();
	ok = check(!messages->showed && !messages->visible,
		"a full purchase leaves no second notice in the Qingyu queue") && ok;
	game.global.feature.qingyuUi = previousQingyu;
	game.varList.ensureInitialized();
	game.varList.setInteger("AfterFullInventory", 0);
	const std::string script = "addgoods('head_a.ini'); assign('AfterFullInventory',1);";
	auto scriptData = std::make_unique<char[]>(script.size());
	std::memcpy(scriptData.get(), script.data(), script.size());
	resetMessage();
	ok = check(game.script.runScript(scriptData, static_cast<int>(script.size())) == LUA_OK
		&& game.varList.getInteger("AfterFullInventory") == 1 && reportsFull()
		&& hasSameGoodsState(fullInventory, manager.goodsList),
		"Lua AddGoods reports a full inventory and continues with the next command") && ok;
	resetMessage();
	ok = check(!manager.addItem("missing-capacity.ini", 1)
		&& messages->currentMessage == "unchanged" && !messages->visible,
		"invalid goods are not reported as a full inventory") && ok;
	setPlayerGoods(manager.goodsList[bagIndex], "head_a.ini", 4);
	const std::string stackName = manager.goodsList[bagIndex].goods->name;
	resetMessage();
	ok = check(manager.addItem("head_a.ini", 2) && manager.goodsList[bagIndex].number == 6
		&& messages->currentMessage == u8"得到“" + stackName + u8"”",
		"a stack grows in a full inventory and reports the quoted item name") && ok;
	game.global.goodsLayout.listType = 1;
	fillPlayerCarryDomains(manager);
	resetMessage();
	ok = check(!manager.addItem("head_a.ini", 1) && reportsFull(),
		"a full item-per-slot inventory reports an ordinary full message") && ok;
	manager.goodsList[bagIndex].clear();
	const auto oneFreeSlot = manager.goodsList;
	resetMessage();
	ok = check(!manager.addItem("head_a.ini", 2) && reportsFull()
		&& hasSameGoodsState(oneFreeSlot, manager.goodsList),
		"insufficient item-per-slot capacity reports full without partially adding goods") && ok;
	game.global.goodsLayout.listType = 0;
	Goods randomEquipment;
	randomEquipment.initFromIni("random_capacity.ini");
	ok = check(randomEquipment.loadSucceeded && randomEquipment.hasRandomAttributes(),
		"the capacity fixture takes the real random equipment branch") && ok;
	fillPlayerCarryDomains(manager);
	resetMessage();
	ok = check(!manager.addItem("random_capacity.ini", 1) && reportsFull(),
		"a full inventory reports the same message for random equipment") && ok;
	manager.goodsList[bagIndex].clear();
	const auto randomInventory = manager.goodsList;
	resetMessage();
	ok = check(!manager.addItem("random_capacity.ini", 2) && reportsFull()
		&& hasSameGoodsState(randomInventory, manager.goodsList),
		"insufficient random equipment capacity does not create partial inventory entries") && ok;
	const auto generatedPath = root / "save" / "full-inventory-messages" / "game"
		/ randomEquipment.createNonRandomInstance().sourceFileName;
	std::error_code errorCode;
	std::filesystem::create_directories(generatedPath, errorCode);
	resetMessage();
	ok = check(!errorCode && !manager.addItem("random_capacity.ini", 1)
		&& messages->currentMessage == "unchanged" && !messages->visible
		&& hasSameGoodsState(randomInventory, manager.goodsList),
		"random instance write failures do not masquerade as capacity failures") && ok;
	resetMessage();
	ok = check(!manager.buyItem("random_capacity.ini", 1, bagIndex)
		&& messages->currentMessage == u8"无法保存随机装备" && game.player->money == 1000
		&& hasSameGoodsState(randomInventory, manager.goodsList),
		"a random purchase write failure has its own notice and does not charge the buyer") && ok;
	std::filesystem::remove(generatedPath, errorCode);
	manager.clearItem();
	setPlayerGoods(manager.goodsList[bagIndex], "head_a.ini", 1);
	const auto original = manager.goodsList[bagIndex].goods;
	const int destination = bagIndex + 4;
	ok = check(manager.buyItem("random_capacity.ini", 1, destination)
		&& manager.goodsList[bagIndex].goods == original && !manager.goodsListExists(bagIndex + 1)
		&& manager.goodsList[destination].iniFile == generatedPath.filename().u8string()
		&& manager.goodsListExists(destination) && game.player->money == 980,
		"the generated equipment instance goes directly to the selected empty slot") && ok;
	game.player->money = previousMoney;
	manager.clearItem();
	game.global.goodsLayout.listType = previousListType;
	game.menu->messageBox = previousMessageBox;
	File::setActiveSaveNamespace(previousNamespace);
	File::setPlatformStateParentForTests("");
	return ok;
}

bool testPlayerEquipmentCounts(GameManager& game, const std::filesystem::path& root)
{
	auto& manager = game.goodsManager;
	const int bag = manager.storeBegin();
	const int head = manager.equipIndex(0);
	manager.clearItem();
	game.global.goodsLayout.listType = 0;
	setPlayerGoods(manager.goodsList[bag], "head_a.ini", 4);
	const auto identity = manager.goodsList[bag].goods;
	bool ok = check(manager.useItem(bag)
		&& manager.goodsList[head].number == 1 && manager.goodsList[bag].number == 3
		&& manager.goodsList[head].goods == identity && manager.getItemNum("head_a.ini") == 4,
		"player equips one copy and retains the exact equipment instance") ;
	ok = check(manager.addItem("head_a.ini", 2) && manager.goodsList[head].number == 1
		&& manager.goodsList[bag].number == 5, "acquiring equipment never stacks onto the worn slot") && ok;
	ok = check(manager.unequipToFirstStoreSlot(head) && !manager.goodsListExists(head)
		&& manager.goodsList[bag].number == 6, "player unequip merges into an existing bag stack") && ok;
	ok = check(manager.exchange(bag, head) && manager.exchange(head, bag)
		&& !manager.goodsListExists(head) && manager.goodsList[bag].number == 6,
		"dragging worn equipment back onto its stack merges all copies") && ok;
	ok = check(manager.exchange(bag, head) && manager.exchange(head, bag + 1)
		&& !manager.goodsListExists(head) && manager.goodsList[bag].number == 6
		&& !manager.goodsListExists(bag + 1),
		"dragging player equipment to an empty bag slot prefers the existing stack") && ok;
	manager.exchange(bag, head);
	setPlayerGoods(manager.goodsList[bag + 1], "head_b.ini", 3);
	ok = check(manager.exchange(bag + 1, head) && manager.goodsList[head].iniFile == "head_b.ini"
		&& manager.goodsList[head].number == 1 && manager.goodsList[bag + 1].number == 2
		&& manager.goodsList[bag].number == 6, "replacement takes one copy and merges the previous equipment") && ok;
	manager.setItemNum("head_b.ini", 2);
	ok = check(manager.getItemNum("head_b.ini") == 2 && manager.goodsList[head].number == 1,
		"script item counts include worn and carried copies without duplicating equipment") && ok;
	manager.clearItemByFileName("head_b.ini");
	ok = check(manager.getItemNum("head_b.ini") == 0, "script removal clears both worn and carried copies") && ok;
	fillPlayerCarryDomains(manager);
	setPlayerGoods(manager.goodsList[head], "head_a.ini", 1);
	setPlayerGoods(manager.goodsList[bag], "head_b.ini", 2);
	const auto fullBag = manager.goodsList;
	ok = check(!manager.exchange(bag, head) && hasSameGoodsState(fullBag, manager.goodsList)
		&& !manager.unequipToFirstStoreSlot(head) && hasSameGoodsState(fullBag, manager.goodsList),
		"full bag rejects replacement and unequip without changing quantities or identities") && ok;
	setPlayerGoods(manager.goodsList[bag + 1], "head_a.ini", 2);
	ok = check(manager.unequipToFirstStoreSlot(head) && manager.goodsList[bag + 1].number == 3,
		"a full bag still permits unequip into an existing stack") && ok;
	setPlayerGoods(manager.goodsList[head], "head_a.ini", 1);
	setPlayerGoods(manager.goodsList[bag], "head_b.ini", 1);
	manager.goodsList[bag + 1].clear();
	fillPlayerCarryDomains(manager);
	setPlayerGoods(manager.goodsList[bag], "head_b.ini", 1);
	ok = check(manager.exchange(bag, head) && manager.goodsList[bag].iniFile == "head_a.ini"
		&& manager.goodsList[bag].number == 1 && manager.goodsList[head].iniFile == "head_b.ini",
		"singleton replacement uses the just-freed source slot in a full bag") && ok;

	File::setPlatformStateParentForTests(root.string());
	File::setActiveSaveNamespace("equipment-counts");
	manager.clearItem();
	for (int i = 0; i < GOODS_BODY_COUNT; ++i)
	{
		setPlayerGoods(manager.goodsList[manager.equipIndex(i)], "vitality_head.ini", 3);
	}
	// Raw legacy data deliberately has surplus counts in every equipment slot.
	ok = check(manager.save(0), "legacy stacked equipment fixture saves") && ok;
	game.player->life = 7;
	game.player->thew = 8;
	game.player->mana = 9;
	ok = check(manager.load(0) && manager.getItemNum("vitality_head.ini") == 21
		&& manager.goodsList[bag].number == 14 && game.player->life == 7
		&& game.player->thew == 8 && game.player->mana == 9,
		"loading returns all seven equipment surpluses without refilling current attributes") && ok;
	for (int i = 0; i < GOODS_BODY_COUNT; ++i)
		ok = check(manager.goodsList[manager.equipIndex(i)].number == 1, "each loaded slot wears exactly one item") && ok;
	ok = check(manager.save(0) && manager.load(0) && manager.getItemNum("vitality_head.ini") == 21
		&& manager.goodsList[bag].number == 14, "normalized equipment survives a second save and load without duplication") && ok;
	manager.clearItem();
	for (int i = manager.storeBegin(); i <= manager.storeEnd(); ++i)
		setPlayerGoods(manager.goodsList[i], "head_b.ini", 1);
	setPlayerGoods(manager.goodsList[head], "head_a.ini", 4);
	ok = check(manager.save(0) && manager.load(0) && manager.goodsList[head].number == 4
		&& manager.getItemNum("head_a.ini") == 4, "full legacy bag retains all surplus equipment for later recovery") && ok;
	manager.deleteItem("head_b.ini");
	ok = check(manager.goodsList[head].number == 1 && manager.goodsList[bag].iniFile == "head_a.ini"
		&& manager.goodsList[bag].number == 3, "freeing a bag slot automatically recovers retained surplus") && ok;
	game.global.goodsLayout.listType = 1;
	manager.clearItem();
	setPlayerGoods(manager.goodsList[head], "head_a.ini", 4);
	ok = check(manager.normalizeEquipmentStacks() && manager.goodsList[head].number == 1
		&& manager.goodsList[bag].number == 1 && manager.goodsList[bag + 1].number == 1
		&& manager.goodsList[bag + 2].number == 1 && manager.unequipToFirstStoreSlot(head)
		&& manager.goodsList[bag + 3].number == 1, "item-per-slot layouts split legacy surplus and keep unequipped copies separate") && ok;
	game.global.goodsLayout.listType = 0;
	manager.clearItem();
	File::setActiveSaveNamespace("");
	File::setPlatformStateParentForTests("");
	return ok;
}
}

bool runPartnerEquipmentTransferTests()
{
	const std::filesystem::path root =
		makeUniqueTestDirectory("jxqy_partner_equipment_transfer_test");
	std::error_code errorCode;
	std::filesystem::remove_all(root, errorCode);
	bool ok = check(
		writeEquipmentFixture(root, "head_a.ini", "head")
		&& writeEquipmentFixture(root, "head_b.ini", "head")
		&& writeEquipmentFixture(root, "body.ini", "body")
		&& writeEquipmentFixture(
			root, "vitality_head.ini", "head", 40, 20, 30)
		&& writeMagicFixture(root, "large_stack_magic.ini"),
		"partner equipment fixtures are created");
	if (!ok)
	{
		return false;
	}
	File::setAssetsCollectionRoot(root.string());
	File::setActiveResourceRoot(root.string());
	File::setResourceFallbackRoots({});

	GameManager gameManager;
	gameManager.player->lifeMax = 100;
	gameManager.player->thewMax = 80;
	gameManager.player->manaMax = 60;
	gameManager.player->life = 25;
	gameManager.player->thew = 30;
	gameManager.player->mana = 10;
	gameManager.player->calInfo();
	const int vitalityBagIndex = gameManager.goodsManager.storeBegin();
	const int vitalityEquipIndex = gameManager.goodsManager.equipIndex(0);
	setPlayerGoods(
		gameManager.goodsManager.goodsList[vitalityBagIndex],
		"vitality_head.ini",
		1);
	gameManager.goodsManager.exchange(vitalityBagIndex, vitalityEquipIndex);
	ok = check(
		gameManager.player->getLifeMax() == 140
			&& gameManager.player->life == 65
			&& gameManager.player->getThewMax() == 100
			&& gameManager.player->thew == 50
			&& gameManager.player->getManaMax() == 90
			&& gameManager.player->mana == 40,
		"equipping maximum attributes increases the player's current values by the same deltas") && ok;
	gameManager.player->life = 17;
	gameManager.player->thew = 11;
	gameManager.player->mana = 5;
	const GoodsInfo loadedVitalityEquipment =
		gameManager.goodsManager.goodsList[vitalityEquipIndex];
	gameManager.goodsManager.goodsList[vitalityEquipIndex].clear();
	gameManager.player->calInfo();
	gameManager.goodsManager.goodsList[vitalityEquipIndex] =
		loadedVitalityEquipment;
	gameManager.goodsManager.refreshEquipmentEffects(false);
	ok = check(
		gameManager.player->getLifeMax() == 140
			&& gameManager.player->life == 17
			&& gameManager.player->getThewMax() == 100
			&& gameManager.player->thew == 11
			&& gameManager.player->getManaMax() == 90
			&& gameManager.player->mana == 5,
		"rebuilding loaded equipment preserves saved current attribute values") && ok;
	gameManager.goodsManager.exchange(vitalityEquipIndex, vitalityBagIndex);
	ok = check(
		gameManager.player->getLifeMax() == 100
			&& gameManager.player->life == 0
			&& gameManager.player->getThewMax() == 80
			&& gameManager.player->thew == 0
			&& gameManager.player->getManaMax() == 60
			&& gameManager.player->mana == 0,
		"unequipping maximum attributes removes the same current-value bonuses without underflow") && ok;
	gameManager.goodsManager.goodsList[vitalityBagIndex].clear();
	ok = testPlayerEquipmentCounts(gameManager, root) && ok;

	GoodsInfo& largeStack =
		gameManager.goodsManager.goodsList[vitalityBagIndex];
	largeStack.iniFile = "large_no_need_equipment.ini";
	largeStack.number = std::numeric_limits<int>::max();
	largeStack.goods = std::make_shared<Goods>();
	largeStack.goods->kind = gkEquipment;
	largeStack.goods->noNeedToEquip = 1;
	largeStack.goods->attack = 2;
	largeStack.goods->attack2 = -2;
	largeStack.goods->lifeMax = 2;
	largeStack.goods->changeMoveSpeedPercent = 2;
	largeStack.goods->addMagicEffectPercent = 2;
	largeStack.goods->magicIniWhenUse = "large_stack_magic.ini";
	gameManager.player->calInfo();
	Magic testMagic;
	MagicInfo* largeStackMagic =
		gameManager.magicManager.findPrimaryMagic(
			"large_stack_magic.ini");
	ok = check(
		gameManager.player->getAttack()
			== std::numeric_limits<int>::max()
			&& gameManager.player->getAttack2()
				== std::numeric_limits<int>::min()
			&& gameManager.player->getLifeMax()
				== std::numeric_limits<int>::max()
			&& std::isfinite(
				gameManager.player->getAdjustedWalkSpeed())
			&& gameManager.player->applyMagicEffectBonus(testMagic, 100)
				== std::numeric_limits<int>::max()
			&& largeStackMagic != nullptr
			&& largeStackMagic->hideCount
				== std::numeric_limits<int>::max(),
		"large no-need equipment stacks aggregate in constant time with saturated attributes") && ok;
	largeStackMagic = gameManager.magicManager.setMagicHidden(
		"large_stack_magic.ini", false, false, false);
	ok = check(
		largeStackMagic != nullptr
			&& largeStackMagic->hideCount
				== std::numeric_limits<int>::max(),
		"equipment magic reference counts saturate without signed overflow") && ok;
	largeStack.clear();
	gameManager.player->calInfo();
	ok = check(
		gameManager.player->getAttack() == 0
			&& gameManager.player->getAttack2() == 0
			&& gameManager.player->getLifeMax() == 100
			&& gameManager.magicManager.isMagicHidden(
				"large_stack_magic.ini"),
		"removing a saturated no-need equipment stack restores base attributes") && ok;
	gameManager.magicManager.clearPrimaryMagicList();

	auto partner = std::make_shared<NPC>();
	partner->kind = nkPartner;
	partner->npcName = "TEST_PARTNER";
	partner->canEquip = 1;
	partner->level = 99;
	partner->lifeMax = 100;
	partner->thewMax = 80;
	partner->manaMax = 60;
	partner->life = 25;
	partner->thew = 30;
	partner->mana = 10;
	gameManager.npcManager->addNPC(partner);
	ok = check(gameManager.player->sex == 0 && partner->sex == 0,
		"unspecified actor sex retains its stored zero value") && ok;
	setPlayerGoods(gameManager.goodsManager.goodsList[vitalityBagIndex],
		"head_b.ini", 1);
	auto restrictedGoods = gameManager.goodsManager.goodsList[vitalityBagIndex].goods;
	gameManager.global.feature.equipmentSexRestriction = true;
	for (const auto& user : std::vector<std::shared_ptr<NPC>>{gameManager.player, partner})
	{
		for (int actorSex : {0, 1, 2})
		{
			user->sex = actorSex;
			for (int requiredSex : {0, 1, 2})
			{
				restrictedGoods->sex = requiredSex;
				const bool allowed = requiredSex == 0
					|| requiredSex == (actorSex == 0 ? 1 : actorSex);
				ok = check(
					gameManager.goodsManager.canUseGoods(vitalityBagIndex, user) == allowed
						&& gameManager.goodsManager.canEquipGoodsAt(vitalityBagIndex, 0, user) == allowed
						&& gameManager.goodsManager.canEquipGoodsAt(restrictedGoods, 0, user) == allowed,
					"player and partner equipment gates treat zero sex as male and preserve explicit restrictions") && ok;
			}
		}
		user->sex = 0;
	}
	restrictedGoods->sex = 2;
	std::string genderMessage;
	ok = check(
		!gameManager.partnerManager.equipOnePlayerGoodsOnPartner(
			partner, vitalityBagIndex, 0, &genderMessage)
			&& partner->getEquipmentFileByPartIndex(0).empty()
			&& gameManager.goodsManager.goodsList[vitalityBagIndex].goods == restrictedGoods
			&& gameManager.goodsManager.goodsList[vitalityBagIndex].number == 1
			&& !genderMessage.empty(),
		"a zero-sex partner rejects female equipment without consuming the source item") && ok;
	gameManager.global.feature.equipmentSexRestriction = false;
	restrictedGoods->userNames = { "OTHER_CHARACTER" };
	ok = check(!gameManager.goodsManager.canEquipGoodsAt(vitalityBagIndex, 0, partner),
		"unisex equipment still checks the allowed character") && ok;
	restrictedGoods->userNames.clear();
	restrictedGoods->minUserLevel = partner->level + 1;
	ok = check(!gameManager.goodsManager.canEquipGoodsAt(vitalityBagIndex, 0, partner),
		"unisex equipment still checks the wearer level") && ok;
	restrictedGoods->minUserLevel = 0;
	ok = check(!gameManager.goodsManager.canEquipGoodsAt(vitalityBagIndex, 1, partner),
		"unisex equipment still checks the slot") && ok;
	ok = check(gameManager.goodsManager.useItem(vitalityBagIndex)
			&& gameManager.goodsManager.goodsList[vitalityEquipIndex].iniFile == "head_b.ini",
		"a zero-sex player equips the same female-tagged item through inventory use") && ok;
	ok = check(gameManager.goodsManager.exchange(vitalityEquipIndex, vitalityBagIndex)
			&& gameManager.partnerManager.equipOnePlayerGoodsOnPartner(partner, vitalityBagIndex, 0)
			&& partner->getEquipmentFileByPartIndex(0) == "head_b.ini"
			&& gameManager.goodsManager.goodsList[vitalityBagIndex].number == 0,
		"a zero-sex partner equips the same female-tagged item with the restriction disabled") && ok;
	gameManager.goodsManager.goodsList[vitalityBagIndex].clear();
	partner->setEquipmentFileByPartIndex(0, "vitality_head.ini");
	ok = check(
		partner->getLifeMax() == 140 && partner->life == 65
			&& partner->getThewMax() == 100 && partner->thew == 50
			&& partner->getManaMax() == 90 && partner->mana == 40,
		"equipping maximum attributes also adjusts a partner's current values") && ok;
	partner->setEquipmentFileByPartIndex(0, "");
	ok = check(
		partner->getLifeMax() == 100 && partner->life == 25
			&& partner->getThewMax() == 80 && partner->thew == 30
			&& partner->getManaMax() == 60 && partner->mana == 10,
		"partner maximum-attribute removal is symmetric") && ok;
	partner->headEquip = "vitality_head.ini";
	partner->updateEquipmentAttributes();
	ok = check(
		partner->getLifeMax() == 140 && partner->life == 25
			&& partner->getThewMax() == 100 && partner->thew == 30
			&& partner->getManaMax() == 90 && partner->mana == 10,
		"rebuilding loaded partner equipment preserves saved current values") && ok;
	partner->headEquip.clear();
	partner->updateEquipmentAttributes();

	const int bagIndex = gameManager.goodsManager.storeBegin();
	GoodsInfo& bag = gameManager.goodsManager.goodsList[bagIndex];
	std::string message;

	fillPlayerCarryDomains(gameManager.goodsManager);
	setPlayerGoods(gameManager.goodsManager.goodsList[vitalityEquipIndex], "head_b.ini", 3);
	setPlayerGoods(bag, "head_a.ini", 1);
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(partner, bagIndex, 0, true, &message)
		&& partner->headEquip == "head_a.ini" && bag.iniFile == "head_b.ini" && bag.number == 2
		&& gameManager.goodsManager.goodsList[vitalityEquipIndex].number == 1,
		"companion transfer frees a slot and immediately returns legacy player surplus") && ok;
	gameManager.goodsManager.clearItem();
	gameManager.global.goodsLayout.listType = 1;
	setPlayerGoods(bag, "head_a.ini", 1);
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(partner, bagIndex, 0, false, &message)
		&& partner->headEquip == "head_a.ini" && bag.number == 1,
		"precise companion transfer does not create a stack in an item-per-slot layout") && ok;
	gameManager.global.goodsLayout.listType = 0;
	bag.number = std::numeric_limits<int>::max();
	ok = check(!gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(partner, bagIndex, 0, false, &message)
		&& partner->headEquip == "head_a.ini" && bag.number == std::numeric_limits<int>::max(),
		"precise companion merge rejects integer overflow without consuming equipment") && ok;

	setPlayerGoods(bag, "head_a.ini", 1);
	partner->setEquipmentFileByPartIndex(0, "");
	ok = check(
		gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, true, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_a.ini"
		&& bag.iniFile.empty() && bag.number == 0,
		"precise transfer equips a singleton from the player bag") && ok;

	ok = check(
		gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, false, &message)
		&& partner->getEquipmentFileByPartIndex(0).empty()
		&& bag.iniFile == "head_a.ini" && bag.number == 1,
		"precise transfer unequips into the selected empty bag slot") && ok;

	const int emptyBagIndex = bagIndex + 1;
	for (int listType : {0, 1})
	{
		gameManager.global.goodsLayout.listType = listType;
		setPlayerGoods(bag, "head_a.ini", 1);
		gameManager.goodsManager.goodsList[emptyBagIndex].clear();
		partner->setEquipmentFileByPartIndex(0, "head_a.ini");
		ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, emptyBagIndex, 0, false, &message)
			&& partner->headEquip.empty()
			&& bag.number == (listType == 0 ? 2 : 1)
			&& gameManager.goodsManager.goodsList[emptyBagIndex].number == (listType == 0 ? 0 : 1),
			"empty bag drop merges partner equipment only in stackable layouts") && ok;
	}
	gameManager.global.goodsLayout.listType = 0;
	bag.number = INT_MAX;
	gameManager.goodsManager.goodsList[emptyBagIndex].clear();
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, emptyBagIndex, 0, false, &message)
		&& partner->headEquip.empty() && bag.number == INT_MAX
		&& gameManager.goodsManager.goodsList[emptyBagIndex].number == 1,
		"empty bag drop retains the chosen empty slot when the matching stack is full") && ok;
	gameManager.goodsManager.goodsList[emptyBagIndex].clear();
	const int emptyQuickIndex = gameManager.goodsManager.bottomBegin();
	gameManager.goodsManager.goodsList[emptyQuickIndex].clear();
	setPlayerGoods(bag, "head_a.ini", 2);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, emptyQuickIndex, 0, false, &message)
		&& partner->headEquip.empty() && bag.number == 2
		&& gameManager.goodsManager.goodsList[emptyQuickIndex].number == 1,
		"empty quick-slot drop preserves its explicit destination despite a matching bag stack") && ok;
	gameManager.goodsManager.goodsList[emptyQuickIndex].clear();

	setPlayerGoods(bag, "head_b.ini", 1);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	ok = check(
		gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, true, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_b.ini"
		&& bag.iniFile == "head_a.ini" && bag.number == 1,
		"precise transfer swaps two singleton head items in place") && ok;

	setPlayerGoods(bag, "head_b.ini", 2);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		!gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, true, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_a.ini"
		&& bag.iniFile == "head_b.ini" && bag.number == 2
		&& !message.empty(),
		"ambiguous stacked replacement is rejected transactionally") && ok;

	setPlayerGoods(bag, "head_a.ini", 3);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	ok = check(
		gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, false, &message)
		&& partner->getEquipmentFileByPartIndex(0).empty()
		&& bag.iniFile == "head_a.ini" && bag.number == 4,
		"unequipping onto an identical stack increments that exact stack") && ok;

	setPlayerGoods(bag, "body.ini", 1);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		!gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
			partner, bagIndex, 0, true, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_a.ini"
		&& bag.iniFile == "body.ini" && bag.number == 1
		&& !message.empty(),
		"wrong-part equipment is rejected without mutating either side") && ok;

	fillPlayerCarryDomains(gameManager.goodsManager);
	setPlayerGoods(bag, "head_b.ini", 1);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		gameManager.partnerManager.equipOnePlayerGoodsOnPartner(
			partner, bagIndex, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_b.ini"
		&& bag.iniFile == "head_a.ini" && bag.number == 1,
		"direct equip reuses a consumed singleton source slot in a full bag") && ok;

	fillPlayerCarryDomains(gameManager.goodsManager);
	setPlayerGoods(bag, "head_b.ini", 2);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		!gameManager.partnerManager.equipOnePlayerGoodsOnPartner(
			partner, bagIndex, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_a.ini"
		&& bag.iniFile == "head_b.ini" && bag.number == 2
		&& !message.empty(),
		"direct equip keeps a full-bag stacked source replacement transactional") && ok;

	const int quickSlotIndex = gameManager.goodsManager.bottomBegin();
	GoodsInfo& quickSlot = gameManager.goodsManager.goodsList[quickSlotIndex];
	quickSlot.clear();
	setPlayerGoods(quickSlot, "head_b.ini", 1);
	partner->setEquipmentFileByPartIndex(0, "");
	message.clear();
	ok = check(
		gameManager.partnerManager.equipOnePlayerGoodsOnPartner(
			partner, quickSlotIndex, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_b.ini"
		&& quickSlot.iniFile.empty() && quickSlot.number == 0,
		"direct equip preserves the legacy quick-slot drag source path") && ok;
	setPlayerGoods(quickSlot, "head_b.ini", 2);
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, quickSlotIndex, 0, false, &message)
		&& partner->headEquip.empty() && quickSlot.number == 3,
		"precise quick-slot unequip merges into the existing stack") && ok;
	partner->setEquipmentFileByPartIndex(0, "");
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, quickSlotIndex, 0, true, &message)
		&& partner->headEquip == "head_b.ini" && quickSlot.number == 2,
		"precise quick-slot equip takes only one item") && ok;
	setPlayerGoods(quickSlot, "body.ini", 1);
	const auto wrongQuickPart = gameManager.goodsManager.goodsList;
	ok = check(!gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, quickSlotIndex, 0, false, &message)
		&& partner->headEquip == "head_b.ini"
		&& hasSameGoodsState(wrongQuickPart, gameManager.goodsManager.goodsList),
		"quick-slot replacement rejects the wrong equipment part without changing items") && ok;
	setPlayerGoods(quickSlot, "head_b.ini", INT_MAX);
	ok = check(!gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, quickSlotIndex, 0, false, &message)
		&& partner->headEquip == "head_b.ini" && quickSlot.number == INT_MAX,
		"quick-slot merge preserves equipment when the stack is full") && ok;
	quickSlot.clear();
	ok = check(gameManager.partnerManager.exchangePlayerBagWithPartnerEquipment(
		partner, quickSlotIndex, 0, false, &message)
		&& partner->headEquip.empty() && quickSlot.iniFile == "head_b.ini" && quickSlot.number == 1,
		"precise unequip uses the chosen empty quick slot even when the bag is full") && ok;
	quickSlot.clear();

	const int returnedGoodsIndex = gameManager.goodsManager.storeBegin() + 1;
	gameManager.goodsManager.goodsList[returnedGoodsIndex].clear();
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0).empty()
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].iniFile
			== "head_a.ini"
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].number == 1,
		"direct unequip returns partner equipment to an available player slot") && ok;

	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0).empty()
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].iniFile
			== "head_a.ini"
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].number == 2,
		"stacking layouts merge an unequipped item into an identical stack") && ok;

	partner->setEquipmentFileByPartIndex(0, "head_b.ini");
	gameManager.npcManager->removeNPCOnlyFromList(partner);
	const GoodsInfo returnedGoodsBefore =
		gameManager.goodsManager.goodsList[returnedGoodsIndex];
	message.clear();
	ok = check(
		!gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_b.ini"
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].iniFile
			== returnedGoodsBefore.iniFile
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].number
			== returnedGoodsBefore.number
		&& !message.empty(),
		"direct unequip rejects an inactive partner without mutating either side") && ok;

	gameManager.npcManager->addNPC(partner);
	gameManager.global.goodsLayout.listType = 1;
	const int separateDestinationIndex = returnedGoodsIndex + 1;
	gameManager.goodsManager.goodsList[separateDestinationIndex].clear();
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	message.clear();
	ok = check(
		gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0).empty()
		&& gameManager.goodsManager.goodsList[returnedGoodsIndex].number == 2
		&& gameManager.goodsManager.goodsList[separateDestinationIndex].iniFile
			== "head_a.ini"
		&& gameManager.goodsManager.goodsList[separateDestinationIndex].number == 1,
		"item-per-slot layouts keep an unequipped item in a separate slot") && ok;

	fillPlayerCarryDomains(gameManager.goodsManager);
	partner->setEquipmentFileByPartIndex(0, "head_a.ini");
	const std::vector<GoodsInfo> fullBagBefore =
		gameManager.goodsManager.goodsList;
	message.clear();
	ok = check(
		!gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "head_a.ini"
		&& hasSameGoodsState(
			fullBagBefore, gameManager.goodsManager.goodsList)
		&& message == u8"物品栏位置已满",
		"direct unequip leaves a full item-per-slot bag unchanged") && ok;

	gameManager.global.goodsLayout.listType = 0;
	gameManager.goodsManager.goodsList[returnedGoodsIndex].clear();
	partner->setEquipmentFileByPartIndex(0, "missing.ini");
	const std::vector<GoodsInfo> invalidGoodsBefore =
		gameManager.goodsManager.goodsList;
	message.clear();
	ok = check(
		!gameManager.partnerManager.unequipPartnerGoodsToPlayerBag(
			partner, 0, &message)
		&& partner->getEquipmentFileByPartIndex(0) == "missing.ini"
		&& hasSameGoodsState(
			invalidGoodsBefore, gameManager.goodsManager.goodsList)
		&& !message.empty(),
		"invalid equipment resources are rejected before either side mutates") && ok;

	return testFullInventoryMessages(gameManager, root) && ok;
}
