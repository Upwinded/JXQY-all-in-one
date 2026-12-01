#include "Player.h"
#include "../../Engine/Engine.h"
#include "NPCPersistence.h"
#include "PlayerMovementIntent.h"
#include "MagicHitRate.h"
#include "Map.h"
#include "NPCManager.h"
#include "ColorStyle.h"
#include "../GameManager/GameManager.h"
#include "../GameManager/SaveFileManager.h"
#include "../../Resource/ResourceManager.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cctype>
#include <cmath>

#define GOODS_LOW_MSG "物品不足!"

#define THEW_LOW_MSG "体力不足!"
#define MANA_LOW_MSG "内力不足!"
#define LIFE_LOW_MSG "生命不足!"
#define RAGE_LOW_MSG "怒气不足!"

namespace
{
constexpr UTime RunThewLowMessageCooldownMilliseconds = 3500;

LevelInfo readPlayerLevelInfo(const INIReader& ini, const std::string& section)
{
	LevelInfo row;
	row.levelUpExp = ini.GetInteger(section, "LevelUpExp", 0);
	row.lifeMax = ini.GetInteger(section, "LifeMax", 0);
	row.thewMax = ini.GetInteger(section, "ThewMax", 0);
	row.manaMax = ini.GetInteger(section, "ManaMax", 0);
	row.attack = ini.GetInteger(section, "Attack", 0);
	row.attack2 = ini.GetInteger(section, "Attack2", 0);
	row.attack3 = ini.GetInteger(section, "Attack3", 0);
	row.defend = ini.GetInteger(section, "Defend", 0);
	row.defend2 = ini.GetInteger(section, "Defend2", 0);
	row.defend3 = ini.GetInteger(section, "Defend3", 0);
	row.evade = ini.GetInteger(section, "Evade", 0);
	row.newMagic = ini.Get(section, "NewMagic", "");
	row.newGood = ini.Get(section, "NewGood", "");
	return row;
}

void updatePlayerStateMenu()
{
	if (gm != nullptr && gm->menu != nullptr && gm->menu->stateMenu != nullptr)
	{
		gm->menu->stateMenu->updateLabel();
	}
}

int addRepeatedSaturated(int current, int value, int count)
{
	if (count <= 0)
	{
		return current;
	}
	const int64_t total = static_cast<int64_t>(current) +
		static_cast<int64_t>(value) * count;
	if (total > INT_MAX)
	{
		return INT_MAX;
	}
	if (total < INT_MIN)
	{
		return INT_MIN;
	}
	return static_cast<int>(total);
}

std::string normalizeEquipmentPart(std::string part)
{
	std::transform(part.begin(), part.end(), part.begin(),
		[](unsigned char ch)
		{
			return static_cast<char>(std::tolower(ch));
		});
	return part;
}

bool hasExpectedNPCScript(const std::shared_ptr<NPC>& npc, bool useRightScript)
{
	return npc != nullptr && (useRightScript
		? !npc->scriptFileRight.empty()
		: !npc->scriptFile.empty());
}

bool hasExpectedObjectScript(const std::shared_ptr<Object>& object, bool useRightScript)
{
	return object != nullptr && (useRightScript
		? !object->scriptFileRight.empty()
		: !object->scriptFile.empty());
}

void replaceAll(
	std::string& text,
	const std::string& placeholder,
	const std::string& value)
{
	if (placeholder.empty())
	{
		return;
	}
	std::size_t position = 0;
	while ((position = text.find(placeholder, position)) !=
		std::string::npos)
	{
		text.replace(position, placeholder.size(), value);
		position += value.size();
	}
}

std::string formatLevelUpMessage(
	const std::string& messageTemplate,
	const std::string& playerName,
	int playerLevel)
{
	std::string message = messageTemplate;
	replaceAll(message, "{name}", playerName);
	replaceAll(message, "{level}", std::to_string(playerLevel));
	return message;
}
}

Player::Player()
{
	name = "player";
	coverMouse = false;
	setPriority(epPlayer);
	visible = false;
	needEvents = false;
	kind = nkPlayer;
	recoveryAccumulator = 0.0f;
	equipmentManaRestoreTime = 0;
	magicRestoreTime = 0;
}

Player::~Player()
{
	freeResource();
}

void Player::calInfo()
{
	info.attack = attack;
	info.attack2 = attack2;
	info.attack3 = attack3;
	info.defend = defend;
	info.defend2 = defend2;
	info.defend3 = defend3;
	info.evade = evade;
	info.lifeMax = lifeMax;
	info.thewMax = thewMax;
	info.manaMax = manaMax;
	equipmentIgnoresRunThewCost = false;
	equipmentAttackAdditionalEffect = maeNone;
	equipmentMagicReplacements.clear();
	resetEquipmentMagicEffectBonuses();
	bool hadEquipmentRestoresMana = equipmentRestoresMana;
	equipmentRestoresMana = false;
	magicAddLifeRestorePercent = 0;
	magicAddThewRestorePercent = 0;
	magicAddManaRestorePercent = 0;
	std::map<std::string, int> activeEquipmentMagicIniWhenUseCounts;
	auto applyEquipmentGoods = [&](std::shared_ptr<Goods> goods, const std::string& sourceFile, int count)
	{
		if (goods == nullptr || goods->kind != gkEquipment || count <= 0)
		{
			return;
		}
		info.attack = addRepeatedSaturated(
			info.attack, goods->attack, count);
		info.attack2 = addRepeatedSaturated(
			info.attack2, goods->attack2, count);
		info.attack3 = addRepeatedSaturated(
			info.attack3, goods->attack3, count);
		info.defend = addRepeatedSaturated(
			info.defend, goods->defend, count);
		info.defend2 = addRepeatedSaturated(
			info.defend2, goods->defend2, count);
		info.defend3 = addRepeatedSaturated(
			info.defend3, goods->defend3, count);
		info.evade = addRepeatedSaturated(
			info.evade, goods->evade, count);
		info.lifeMax = addRepeatedSaturated(
			info.lifeMax, goods->lifeMax, count);
		info.thewMax = addRepeatedSaturated(
			info.thewMax, goods->thewMax, count);
		info.manaMax = addRepeatedSaturated(
			info.manaMax, goods->manaMax, count);
		addEquipmentRuntimeEffect(*goods, sourceFile, count);
		std::string part = normalizeEquipmentPart(goods->part);
		if (goods->effectType == 1 && part == "foot")
		{
			equipmentIgnoresRunThewCost = true;
		}
		else if (goods->effectType == 1 && part == "neck")
		{
			equipmentRestoresMana = true;
		}
		else if (part == "hand")
		{
			if (goods->effectType == 1)
			{
				equipmentAttackAdditionalEffect = maeFrozen;
			}
			else if (goods->effectType == 2)
			{
				equipmentAttackAdditionalEffect = maePoison;
			}
			else if (goods->effectType == 3)
			{
				equipmentAttackAdditionalEffect = maePetrified;
			}
		}
		if (!goods->replaceMagic.empty() &&
			!goods->useReplaceMagic.empty())
		{
			equipmentMagicReplacements[goods->replaceMagic] =
				goods->useReplaceMagic;
		}
		if (!goods->magicIniWhenUse.empty())
		{
			int& activeCount =
				activeEquipmentMagicIniWhenUseCounts[
					goods->magicIniWhenUse];
			activeCount = addRepeatedSaturated(
				activeCount, 1, count);
		}
	};
	for (size_t i = 0; i < GOODS_BODY_COUNT; i++)
	{
		int listIndex = gm->goodsManager.equipIndex(static_cast<int>(i));
		if (gm->goodsManager.goodsListExists(listIndex))
		{
			applyEquipmentGoods(gm->goodsManager.goodsList[listIndex].goods, gm->goodsManager.goodsList[listIndex].iniFile, 1);
		}
	}
	for (int listIndex = 0; listIndex < gm->goodsManager.listLength(); listIndex++)
	{
		if (gm->goodsManager.isEquipIndex(listIndex) || !gm->goodsManager.goodsListExists(listIndex))
		{
			continue;
		}
		auto goods = gm->goodsManager.goodsList[listIndex].goods;
		if (goods != nullptr && goods->kind == gkEquipment && goods->noNeedToEquip > 0)
		{
			applyEquipmentGoods(goods, gm->goodsManager.goodsList[listIndex].iniFile, gm->goodsManager.goodsList[listIndex].number);
		}
	}
	syncEquipmentGrantedMagic(activeEquipmentMagicIniWhenUseCounts);
	for (const auto& magicInfo : gm->magicManager.magicList)
	{
		if (magicInfo.magic == nullptr || magicInfo.iniFile.empty() || magicInfo.level < 1)
		{
			continue;
		}
		int magicLevel = std::clamp(magicInfo.level, 1, MAGIC_MAX_LEVEL);
		const auto& levelInfo = magicInfo.magic->level[magicLevel];
		info.attack = addRepeatedSaturated(
			info.attack, levelInfo.attack, 1);
		info.attack2 = addRepeatedSaturated(
			info.attack2, levelInfo.attack2, 1);
		info.attack3 = addRepeatedSaturated(
			info.attack3, levelInfo.attack3, 1);
		info.defend = addRepeatedSaturated(
			info.defend, levelInfo.defend, 1);
		info.defend2 = addRepeatedSaturated(
			info.defend2, levelInfo.defend2, 1);
		info.defend3 = addRepeatedSaturated(
			info.defend3, levelInfo.defend3, 1);
		info.evade = addRepeatedSaturated(
			info.evade, levelInfo.evade, 1);
		info.lifeMax = addRepeatedSaturated(
			info.lifeMax, levelInfo.lifeMax, 1);
		info.thewMax = addRepeatedSaturated(
			info.thewMax, levelInfo.thewMax, 1);
		info.manaMax = addRepeatedSaturated(
			info.manaMax, levelInfo.manaMax, 1);
		magicAddLifeRestorePercent = addRepeatedSaturated(
			magicAddLifeRestorePercent,
			levelInfo.addLifeRestorePercent,
			1);
		magicAddThewRestorePercent = addRepeatedSaturated(
			magicAddThewRestorePercent,
			levelInfo.addThewRestorePercent,
			1);
		magicAddManaRestorePercent = addRepeatedSaturated(
			magicAddManaRestorePercent,
			levelInfo.addManaRestorePercent,
			1);
		addMagicPassiveRuntimeEffect(*magicInfo.magic, magicInfo.iniFile);
	}
	attackAdditionalEffect = equipmentAttackAdditionalEffect;
	rebuildAttackOptions();
	if (equipmentRestoresMana && !hadEquipmentRestoresMana)
	{
		equipmentManaRestoreTime = getTime();
	}
}

void Player::resetEquipmentGrantedMagicSync()
{
	equipmentMagicIniWhenUseCounts.clear();
	equipmentMagicIniWhenUseCountsInitialized = false;
}

void Player::loadOpeningGrowthBase(const std::string& levelFile, int characterIndex)
{
	const auto& manifest = ResourceManager::instance().getActiveManifest();
	if ((openingGrowthLevel >= 0 && openingGrowthLevel != level) || level != manifest.openingGrowthLevel
		|| manifest.openingGrowthPlayerIndex < 0 || characterIndex != manifest.openingGrowthPlayerIndex
		|| manifest.openingGrowthLevelFile.empty() || SDL_strcasecmp(levelFile.c_str(), manifest.openingGrowthLevelFile.c_str()) != 0)
	{
		return;
	}

	const auto templatePath = std::string(INI_SAVE_FOLDER) + PLAYER_INI_NAME
		+ std::to_string(manifest.openingGrowthPlayerIndex) + PLAYER_INI_EXT;
	std::unique_ptr<char[]> data;
	if (File::readFile(templatePath, data) <= 0 || data == nullptr) return;
	const INIReader ini(data);
	if (ini.ParseError() != 0 || ini.GetInteger("Init", "Level", 0) != level) return;
	LevelInfo base = readPlayerLevelInfo(ini, "Init");
	if (base.lifeMax <= 0 || base.thewMax <= 0 || base.manaMax <= 0) return;

	if (openingGrowthLevel < 0)
	{
		// Old saves have no origin marker. Already rebased or otherwise ambiguous
		// records continue using the regular table differences.
		const auto& row = levelList[level - 1];
		const auto fitsStartingStat = [](int actual, int starting, int selected)
		{
			return actual >= starting && (selected <= starting || actual < selected);
		};
		if (!fitsStartingStat(lifeMax, base.lifeMax, row.lifeMax) || !fitsStartingStat(thewMax, base.thewMax, row.thewMax)
			|| !fitsStartingStat(manaMax, base.manaMax, row.manaMax) || !fitsStartingStat(attack, base.attack, row.attack)
			|| !fitsStartingStat(defend, base.defend, row.defend) || !fitsStartingStat(evade, base.evade, row.evade))
		{
			openingGrowthLevel = 0;
			return;
		}
	}
	openingGrowthLevel = level;
	openingGrowthBase = std::move(base);
}

void Player::updateLevel()
{
	if (level >= (int)levelList.size())
	{
		return;
	}
	if (level < 1)
	{
		setLevel(1);
	}
	else
	{
		const auto increaseAttribute = [](int& value, int next, int previous)
		{
			const int64_t increase = std::max<int64_t>(0,
				static_cast<int64_t>(next) - previous);
			value = static_cast<int>(std::min<int64_t>(INT_MAX,
				static_cast<int64_t>(value) + increase));
		};
		const bool useOpeningBase = openingGrowthBase && openingGrowthLevel == level && gm != nullptr
			&& gm->global.data.characterIndex == ResourceManager::instance().getActiveManifest().openingGrowthPlayerIndex;
		const auto& previous = useOpeningBase ? *openingGrowthBase : levelList[level - 1];
		const auto& next = levelList[level];
		increaseAttribute(attack, next.attack, previous.attack);
		increaseAttribute(attack2, next.attack2, previous.attack2);
		increaseAttribute(attack3, next.attack3, previous.attack3);
		increaseAttribute(defend, next.defend, previous.defend);
		increaseAttribute(defend2, next.defend2, previous.defend2);
		increaseAttribute(defend3, next.defend3, previous.defend3);
		increaseAttribute(evade, next.evade, previous.evade);
		increaseAttribute(lifeMax, next.lifeMax, previous.lifeMax);
		increaseAttribute(thewMax, next.thewMax, previous.thewMax);
		increaseAttribute(manaMax, next.manaMax, previous.manaMax);
		levelUpExp = next.levelUpExp;
		openingGrowthBase.reset();
		openingGrowthLevel = 0;
		level++;
		if (gm != nullptr && gm->global.attributePointRules.enabled)
		{
			attributePoints.available = static_cast<int>(std::min<std::int64_t>(INT_MAX,
				static_cast<std::int64_t>(std::max(0, attributePoints.available)) + gm->global.attributePointRules.levelUpPoints));
		}
		if (gm != nullptr && gm->global.skillPointsEnabled)
		{
			const std::int64_t earnedPoints = static_cast<std::int64_t>(std::max(0, skillPoints))
				+ gm->global.skillPointLevelUpRatio;
			skillPoints = static_cast<int>(std::min<std::int64_t>(gm->global.skillPointMaximum, earnedPoints));
		}
		calInfo();
		fullLife();
		fullThew();
		fullMana();
		updatePlayerStateMenu();
	}
}

void Player::setLevel(int lvl)
{
	openingGrowthBase.reset();
	openingGrowthLevel = 0;
	if (levelList.empty())
	{
		level = lvl < 1 ? 1 : lvl;
		return;
	}
	if (lvl < 1)
	{
		lvl = 1;
	}
	else if (lvl > (int)levelList.size())
	{
		lvl = (int)levelList.size();
	}
	level = lvl;
	attack = levelList[level - 1].attack;
	attack2 = levelList[level - 1].attack2;
	attack3 = levelList[level - 1].attack3;
	defend = levelList[level - 1].defend;
	defend2 = levelList[level - 1].defend2;
	defend3 = levelList[level - 1].defend3;
	evade = levelList[level - 1].evade;
	lifeMax = levelList[level - 1].lifeMax;
	thewMax = levelList[level - 1].thewMax;
	manaMax = levelList[level - 1].manaMax;
	levelUpExp = levelList[level - 1].levelUpExp;
	calInfo();
	fullLife();
	fullThew();
	fullMana();
	updatePlayerStateMenu();
}

void Player::fullLife()
{
	const bool deathFlowActive = isDying()
		|| (isHiding() && (life <= 0 || (result & erLifeExhaust) != 0));
	if (deathFlowActive)
	{
		reviveFromDeath();
	}
	else
	{
		life = info.lifeMax;
	}
	updatePlayerStateMenu();
}

bool Player::hasUnlimitedCheatResources() const
{
	return gm != nullptr && gm->shouldProtectPlayerFromCheatDamage();
}

bool Player::isRunDisabled() const
{
	return !canRun && !Config::ignoreRunDisabled
		&& (gm == nullptr || !gm->global.feature.ignoreRunDisabled);
}

bool Player::isJumpDisabled() const
{
	return !canJump && !Config::ignoreJumpDisabled;
}

bool Player::canPayRunThewCost() const
{
	return ignoresRunThewCost()
		|| thew >= RUN_THEW_COST;
}

bool Player::ignoresRunThewCost() const
{
	return equipmentIgnoresRunThewCost || hasUnlimitedCheatResources()
		|| (gm != nullptr && gm->isCheatRunWithoutThewCostEnabled())
		|| (gm != nullptr && !gm->global.feature.useThewWhenNormalRun && !fightState.get());
}

void Player::fullThew()
{
	thew = info.thewMax;
	updatePlayerStateMenu();
}

void Player::fullMana()
{
	mana = info.manaMax;
	updatePlayerStateMenu();
}

void Player::addLifeMax(int value)
{
	lifeMax = std::max(1, lifeMax + value);
	calInfo();
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addThewMax(int value)
{
	thewMax = std::max(1, thewMax + value);
	calInfo();
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addManaMax(int value)
{
	manaMax = std::max(1, manaMax + value);
	calInfo();
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addLife(int value)
{
	addLife(value, true);
}

void Player::addLife(int value, bool applyDamageReduction)
{
	if (value < 0 && (invincible > 0
		|| (gm != nullptr && gm->shouldProtectPlayerFromCheatDamage())))
	{
		return;
	}
	if (value < 0 && applyDamageReduction)
	{
		value = applyPartyDamageReduction(value);
	}
	life = addRepeatedSaturated(life, value, 1);
	limitAttribute();
	updatePlayerStateMenu();
	if (life <= 0)
	{
		beginDie();
	}
}

void Player::addLifeWithoutDeath(int value)
{
	life = std::max(0, addRepeatedSaturated(life, value, 1));
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addThew(int value)
{
	if (value < 0 && hasUnlimitedCheatResources())
	{
		return;
	}
	thew = addRepeatedSaturated(thew, value, 1);
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addMana(int value)
{
	if (value < 0 && hasUnlimitedCheatResources())
	{
		return;
	}
	mana = addRepeatedSaturated(mana, value, 1);
	limitAttribute();
	updatePlayerStateMenu();
}

void Player::addAttack(int value, int type)
{
	if (type == 1)
	{
		attack += value;
	}
	else if (type == 2)
	{
		attack2 += value;
	}
	else if (type == 3)
	{
		attack3 += value;
	}
	else
	{
		return;
	}
	calInfo();
	updatePlayerStateMenu();
}

void Player::addDefend(int value, int type)
{
	int* target = nullptr;
	if (type == 1)
	{
		target = &defend;
	}
	else if (type == 2)
	{
		target = &defend2;
	}
	else if (type == 3)
	{
		target = &defend3;
	}
	if (target == nullptr)
	{
		return;
	}
	*target = std::max(0, *target + value);
	calInfo();
	updatePlayerStateMenu();
}

void Player::addEvade(int value)
{
	evade = std::max(0, evade + value);
	calInfo();
	updatePlayerStateMenu();
}

void Player::setMoney(std::int64_t value)
{
	money = static_cast<int>(std::clamp<std::int64_t>(value, 0, INT_MAX));
}

void Player::addMoney(int value)
{
	const int64_t updatedMoney = static_cast<int64_t>(money) + value;
	setMoney(updatedMoney);
	if (gm != nullptr && gm->menu != nullptr && gm->menu->goodsMenu != nullptr)
	{
		gm->menu->goodsMenu->updateMoney();
	}
}

void Player::setRage(int value)
{
	if (rageMax < 0)
	{
		rageMax = 0;
	}
	rage = std::clamp(value, 0, rageMax);
}

void Player::addRage(int value)
{
	if (gm == nullptr || !gm->global.feature.rageSystem)
	{
		return;
	}
	long long nextRage = static_cast<long long>(rage) + static_cast<long long>(value);
	if (nextRage < 0)
	{
		nextRage = 0;
	}
	if (nextRage > rageMax)
	{
		nextRage = rageMax;
	}
	rage = static_cast<int>(nextRage);
}

float Player::getCriticalChancePercent() const
{
	if (gm == nullptr || (!gm->global.feature.rageSystem && !gm->global.attributePointRules.enabled
		&& attributePoints.criticalChanceBonus == 0 && attributePoints.criticalDamageBonus == 0))
	{
		return 0.0f;
	}

	float chance = static_cast<float>(std::max(0, level)) * 0.1f + attributePoints.criticalChanceBonus;
	if (auto effect = attributeChangeEffect.lock())
	{
		if (!effect->vanishing
			&& (effect->doing == ekFlying || effect->doing == ekExploding || effect->doing == ekHiding))
		{
			int effectLevel = std::clamp(effect->level, 1, MAGIC_MAX_LEVEL);
			chance += static_cast<float>(effect->magic.level[effectLevel].critChanceAddValue);
		}
	}
	return std::clamp(chance, 0.0f, 100.0f);
}

int Player::getCriticalDamagePercent() const
{
	if (gm == nullptr || (!gm->global.feature.rageSystem && !gm->global.attributePointRules.enabled
		&& attributePoints.criticalChanceBonus == 0 && attributePoints.criticalDamageBonus == 0))
	{
		return 0;
	}

	std::int64_t percent = static_cast<std::int64_t>(std::max(0, level)) + attributePoints.criticalDamageBonus;
	if (auto effect = attributeChangeEffect.lock())
	{
		if (!effect->vanishing
			&& (effect->doing == ekFlying || effect->doing == ekExploding || effect->doing == ekHiding))
		{
			int effectLevel = std::clamp(effect->level, 1, MAGIC_MAX_LEVEL);
			percent += effect->magic.level[effectLevel].critDamageAddPercent;
		}
	}
	return static_cast<int>(std::clamp<std::int64_t>(percent, 0, INT_MAX));
}

int Player::applyCriticalDamage(int damage, int roll, bool* wasCritical) const
{
	if (wasCritical != nullptr)
	{
		*wasCritical = false;
	}
	if (damage <= 0 || roll < 0 || roll > 100 || static_cast<float>(roll) > getCriticalChancePercent())
	{
		return damage;
	}
	if (wasCritical != nullptr)
	{
		*wasCritical = true;
	}
	const float scaled = std::round(static_cast<float>(damage)
		* (1.0f + static_cast<float>(getCriticalDamagePercent()) / 100.0f));
	return scaled >= static_cast<float>(INT_MAX) ? INT_MAX : static_cast<int>(scaled);
}

bool Player::allocateAttributePoints(const AttributePointAmounts& amounts, std::string* failureReason)
{
	const auto reject = [&](const char* reason)
	{
		if (failureReason != nullptr) *failureReason = reason;
		return false;
	};
	if (failureReason != nullptr) failureReason->clear();
	if (gm == nullptr || !gm->global.attributePointRules.enabled) return reject(u8"属性分配未启用");
	if (gm->inEvent || !gm->global.data.canInput) return reject(u8"剧情进行中，暂不能分配");
	std::int64_t cost = 0;
	AttributePoints next = attributePoints;
	for (std::size_t i = 0; i < amounts.size(); ++i)
	{
		if (amounts[i] < 0) return reject(u8"分配点数无效");
		cost += amounts[i];
		const std::int64_t total = static_cast<std::int64_t>(next.spent[i]) + amounts[i];
		if (total > INT_MAX) return reject(u8"已投入点数达到上限");
		next.spent[i] = static_cast<int>(total);
	}
	if (cost <= 0) return reject(u8"请先选择要分配的属性");
	if (cost > attributePoints.available) return reject(u8"属性点不足");
	const auto& ratios = gm->global.attributePointRules.ratios;
	const std::array<int*, 6> attributes = { &lifeMax, &thewMax, &manaMax, &attack, &evade, &defend };
	std::array<int, 6> values{};
	for (std::size_t i = 0; i < attributes.size(); ++i)
	{
		const std::int64_t value = static_cast<std::int64_t>(*attributes[i])
			+ static_cast<std::int64_t>(amounts[i]) * static_cast<std::int64_t>(ratios[i]);
		if (value > INT_MAX) return reject(u8"属性数值达到上限");
		values[i] = static_cast<int>(value);
	}
	const auto chance = static_cast<std::size_t>(PlayerAttribute::CriticalChance);
	const auto damage = static_cast<std::size_t>(PlayerAttribute::CriticalDamage);
	next.criticalChanceBonus = static_cast<float>(std::min(100.0,
		static_cast<double>(next.criticalChanceBonus) + amounts[chance] * ratios[chance]));
	const std::int64_t damageBonus = static_cast<std::int64_t>(next.criticalDamageBonus)
		+ static_cast<std::int64_t>(amounts[damage]) * static_cast<std::int64_t>(ratios[damage]);
	if (damageBonus > INT_MAX) return reject(u8"暴击伤害达到上限");
	next.criticalDamageBonus = static_cast<int>(damageBonus);
	for (std::size_t i = 0; i < attributes.size(); ++i) *attributes[i] = values[i];
	next.available -= static_cast<int>(cost);
	attributePoints = next;
	calInfo();
	limitAttribute();
	updatePlayerStateMenu();
	return true;
}

void Player::recordActualDamageForRage(int damage)
{
	if (damage > 0)
	{
		addRage(1);
	}
}

std::shared_ptr<Magic> Player::resolveMagicReplacement(std::shared_ptr<Magic> magic)
{
	if (magic == nullptr)
	{
		return magic;
	}
	auto iter = equipmentMagicReplacements.find(magic->iniName);
	if (iter == equipmentMagicReplacements.end() || iter->second.empty())
	{
		return magic;
	}
	auto replacement = gm->magicManager.loadAttackMagic(iter->second);
	if (replacement == nullptr || !replacement->loadSucceeded)
	{
		return magic;
	}
	// Keep the learned origin per cast; the shared replacement resource may be
	// used by another list's same-named entry before this projectile hits.
	auto prepared = std::make_shared<Magic>(*replacement);
	prepared->experienceOwner = magic->experienceOwner;
	return prepared;
}

bool Player::tryConsumeMagicCost(std::shared_ptr<Magic> magic, int level, bool showMessage, bool scripted)
{
	if (magic == nullptr || level < 1 || level > MAGIC_MAX_LEVEL)
	{
		return false;
	}
	if (!canUseMana)
	{
		if (showMessage)
		{
			gm->showMessage(MANA_LOW_MSG);
		}
		return false;
	}

	auto& levelInfo = magic->level[level];
	const bool unlimitedResources = scripted || hasUnlimitedCheatResources();
	if (!unlimitedResources && mana < levelInfo.manaCost)
	{
		if (showMessage)
		{
			gm->showMessage(MANA_LOW_MSG);
		}
		return false;
	}
	if (!unlimitedResources && thew < levelInfo.thewCost)
	{
		if (showMessage)
		{
			gm->showMessage(THEW_LOW_MSG);
		}
		return false;
	}
	if (gm != nullptr && gm->global.feature.rageSystem && rage < levelInfo.rageCost)
	{
		if (showMessage)
		{
			gm->showMessage(RAGE_LOW_MSG);
		}
		return false;
	}
	if (life < levelInfo.lifeCost)
	{
		if (showMessage)
		{
			gm->showMessage(LIFE_LOW_MSG);
		}
		return false;
	}

	const std::string& goodsName = magic->goodsName;
	if (!goodsName.empty() && gm->goodsManager.getItemNum(goodsName) <= 0)
	{
		if (showMessage)
		{
			gm->showMessage(GOODS_LOW_MSG);
		}
		return false;
	}

	if (!unlimitedResources)
	{
		mana -= levelInfo.manaCost;
		thew -= levelInfo.thewCost;
	}
	life -= levelInfo.lifeCost;
	limitAttribute();
	if (!goodsName.empty())
	{
		gm->goodsManager.setItemNum(goodsName, gm->goodsManager.getItemNum(goodsName) - 1);
	}
	return true;
}

void Player::syncEquipmentGrantedMagic(const std::map<std::string, int>& activeCounts)
{
	if (gm == nullptr)
	{
		return;
	}

	auto showMagicAvailable = [](MagicInfo* info)
	{
		if (gm != nullptr && info != nullptr && info->magic != nullptr)
		{
			gm->showMessage(convert::formatString("武功%s已可使用", info->magic->name.c_str()));
		}
	};
	auto showMagicUnavailable = [](MagicInfo* info)
	{
		if (gm != nullptr && info != nullptr && info->magic != nullptr)
		{
			gm->showMessage(convert::formatString("武功%s已不可使用", info->magic->name.c_str()));
		}
	};

	if (!equipmentMagicIniWhenUseCountsInitialized)
	{
		for (const auto& item : activeCounts)
		{
			const std::string& magicName = item.first;
			int activeCount = std::max(0, item.second);
			if (magicName.empty() || activeCount <= 0)
			{
				continue;
			}

			MagicInfo* visibleInfo = gm->magicManager.findPrimaryMagic(magicName);
			if (visibleInfo != nullptr)
			{
				if (visibleInfo->hideCount < activeCount)
				{
					visibleInfo->hideCount = activeCount;
				}
				continue;
			}

			bool wasHidden = gm->magicManager.isMagicHidden(magicName);
			MagicInfo* info = wasHidden
				? gm->magicManager.setMagicHidden(magicName, false, false, true)
				: gm->magicManager.addEquipmentMagic(magicName, true, false);
			if (wasHidden)
			{
				showMagicAvailable(info);
			}
			if (info != nullptr)
			{
				info->hideCount = activeCount;
			}
		}
		equipmentMagicIniWhenUseCounts = activeCounts;
		equipmentMagicIniWhenUseCountsInitialized = true;
		return;
	}

	for (const auto& item : equipmentMagicIniWhenUseCounts)
	{
		const std::string& magicName = item.first;
		int previousCount = std::max(0, item.second);
		auto activeIter = activeCounts.find(magicName);
		int activeCount = activeIter == activeCounts.end() ? 0 : std::max(0, activeIter->second);
		int removalCount = previousCount - activeCount;
		if (removalCount <= 0)
		{
			continue;
		}

		MagicInfo* info = gm->magicManager.findPrimaryMagic(magicName);
		if (info == nullptr)
		{
			continue;
		}
		if (info->hideCount > removalCount)
		{
			info->hideCount -= removalCount;
			gm->magicManager.updateMenu();
			continue;
		}

		info->hideCount = 1;
		info = gm->magicManager.setMagicHidden(magicName, true, false, true);
		if (info != nullptr && info->hideCount == 0)
		{
			showMagicUnavailable(info);
		}
	}

	for (const auto& item : activeCounts)
	{
		const std::string& magicName = item.first;
		int activeCount = std::max(0, item.second);
		if (magicName.empty() || activeCount <= 0)
		{
			continue;
		}
		auto previousIter = equipmentMagicIniWhenUseCounts.find(magicName);
		int previousCount = previousIter == equipmentMagicIniWhenUseCounts.end() ? 0 : std::max(0, previousIter->second);
		int additionCount = activeCount - previousCount;
		if (additionCount <= 0)
		{
			continue;
		}

		bool wasHidden = gm->magicManager.isMagicHidden(magicName);
		MagicInfo* info = gm->magicManager.findPrimaryMagic(magicName);
		if (info != nullptr)
		{
			info->hideCount = addRepeatedSaturated(
				info->hideCount, 1, additionCount);
			gm->magicManager.updateMenu();
			continue;
		}

		info = wasHidden
			? gm->magicManager.setMagicHidden(magicName, false, false, true)
			: gm->magicManager.addEquipmentMagic(magicName, true, false);
		if (wasHidden)
		{
			showMagicAvailable(info);
		}
		if (info != nullptr && additionCount > 1)
		{
			info->hideCount = addRepeatedSaturated(
				info->hideCount, 1, additionCount - 1);
		}
	}

	equipmentMagicIniWhenUseCounts = activeCounts;
}

void Player::resetRecoveryTime(UTime time)
{
	if (time == 0)
	{
		time = getTime();
	}
	recoveryTime = time;
	equipmentManaRestoreTime = time;
	magicRestoreTime = time;
}

void Player::recoverWhenStandingOrWalking()
{
	UTime now = getTime();
	if (now - recoveryTime > THEW_RECOVERY_INTERVAL)
	{
		recoveryTime += THEW_RECOVERY_INTERVAL;
		float recoveryAmount = THEW_RECOVERY_RATE * info.thewMax;
		recoveryAccumulator += recoveryAmount;

		if (recoveryAccumulator >= 1.0f)
		{
			int addAmount = (int)recoveryAccumulator;
			addThew(addAmount);
			recoveryAccumulator -= addAmount;
		}
	}
	if (magicAddLifeRestorePercent == 0 && magicAddThewRestorePercent == 0 && magicAddManaRestorePercent == 0)
	{
		magicRestoreTime = now;
	}
	else if (now - magicRestoreTime > MAGIC_RESTORE_INTERVAL)
	{
		magicRestoreTime += MAGIC_RESTORE_INTERVAL;
		int addLifeAmount = static_cast<int>(info.lifeMax * (magicAddLifeRestorePercent / 1000.0f));
		int addThewAmount = static_cast<int>(info.thewMax * (magicAddThewRestorePercent / 1000.0f));
		int addManaAmount = static_cast<int>(info.manaMax * (magicAddManaRestorePercent / 1000.0f));
		if (addLifeAmount > 0)
		{
			addLife(addLifeAmount);
		}
		if (addThewAmount > 0)
		{
			addThew(addThewAmount);
		}
		if (addManaAmount > 0)
		{
			addMana(addManaAmount);
		}
	}
	if (!equipmentRestoresMana)
	{
		equipmentManaRestoreTime = now;
		return;
	}
	if (now - equipmentManaRestoreTime > EQUIPMENT_MANA_RESTORE_INTERVAL)
	{
		equipmentManaRestoreTime += EQUIPMENT_MANA_RESTORE_INTERVAL;
		int addAmount = static_cast<int>(info.manaMax * EQUIPMENT_MANA_RESTORE_RATE);
		if (addAmount > 0)
		{
			addMana(addAmount);
		}
	}
}

void Player::updateAction(UTime frameTime)
{
	bool wasFighting = fightState.get();
	fightState.update(frameTime);
	if (wasFighting && !fightState.get())
	{
		clearCombatTargetMemory();
	}
	
	actionManager->update(frameTime);
}

void Player::onUpdate()
{
	if (isImmuneToAbnormalState())
	{
		clearAbnormalState();
		disableMoveMilliseconds = 0;
		disableSkillMilliseconds = 0;
	}
	auto ft = getFrameTime();
	gm->magicManager.updateColdTimes(ft);
	gm->goodsManager.updateColdTimes(ft);
	const unsigned int pendingResult = getResult();
	if (pendingResult & erRunDeathScript)
	{
		// GameManager dispatches player death after every gameplay child has
		// updated, before NPC death events and queued scripts from the same frame.
		result |= erRunDeathScript;
		return;
	}
	if (shieldLife > 0)
	{
		if (getTime() - shieldBeginTime >= shieldLastTime)
		{
			shieldLife = 0;
			if (auto shield = shieldEffect.lock())
			{
				if (!shield->vanishing)
				{
					shield->vanishing = true;
					gm->magicManager.addSupportEffectEndExperience(*shield);
					shield->beginExplode(shield->position);
				}
			}
			shieldEffect.reset();
		}
		else
		{
			shieldBeginTime += ft;
			if (shieldLastTime > ft) { shieldLastTime -= ft; } else { shieldLastTime = 0; }
		}
	}
	else if (auto shield = shieldEffect.lock())
	{
		shieldLife = 0;
		if (!shield->vanishing)
		{
			shield->vanishing = true;
			shield->beginExplode(shield->position);
		}
		shieldEffect.reset();
	}

	if (poisoned && !isDying())
	{
		if (poisonedLastTime >= ft)
		{
			poisonedLastTime -= ft;
			poisonedDamageTimer += ft;
			if (poisonedDamageTimer >= 250)
			{
				poisonedDamageTimer -= 250;
				addLife(-magicPoisonDamagePerTick(gm->global.ordinaryMagicDamageRules, level));
				if (life <= 0)
				{
					handleDeath();
					clearPoisonedState();
					return;
				}
			}
			if (poisonedLastTime == 0)
			{
				clearPoisonedState();
			}
		}
		else
		{
			clearPoisonedState();
		}
	}

	if (updateScriptSpecialActionOverlayForFrame(ft))
	{
		return;
	}

	bool stateActionDone = false;
	bool movementLockedByMagic = disableMoveMilliseconds > 0 && !isDying() && (isWalking() || isRunning() || isJumping());
	updateActionLockTimers(ft);

	if (petrified && !isDying())
	{
		clearFrozenState();
		clearImmobilizedState();
		if (petrifiedLastTime > ft)
		{
			petrifiedLastTime -= ft;
			setTime(getTime() - ft);
			stateActionDone = true;
		}
		else
		{
			auto lastT = ft - petrifiedLastTime;
			setTime(getTime() - petrifiedLastTime);
			clearPetrifiedState();
			updateAction(lastT);
			stateActionDone = true;
		}
	}
	else if (immobilized && !isDying())
	{
		if (immobilizedLastTime > ft)
		{
			immobilizedLastTime -= ft;
			setTime(getTime() - ft);
			stateActionDone = true;
		}
		else
		{
			auto lastT = ft - immobilizedLastTime;
			setTime(getTime() - immobilizedLastTime);
			clearImmobilizedState();
			updateAction(lastT);
			stateActionDone = true;
		}
	}
	else if (movementLockedByMagic)
	{
		setTime(getTime() - ft);
		stateActionDone = true;
	}

	if (!stateActionDone)
	{
		if (frozen && !isDying())
		{
			if (frozenLastTime > ft)
			{
				frozenLastTime -= ft;
				setTime(getTime() - ft / 2);
				ft /= 2;
			}
			else
			{
				auto remainingFreezeTime = frozenLastTime;
				setTime(getTime() - remainingFreezeTime / 2);
				clearFrozenState();
				ft = ft - remainingFreezeTime / 2;
			}
		}
		else
		{
			clearFrozenState();
		}

		updateAction(ft);
	}
	if (isBouncing() && actionManager->getCurrentActionType() != acBounce)
	{
		updateBounceMovement(ft);
	}
	if (isMagicForcedMoving() && actionManager->getCurrentActionType() != acMagicForcedMove)
	{
		updateMagicForcedMovement(ft);
	}
	updateEquipmentLifeRestore(ft);

	triggerTouchObjects();
	processControlledNextAction();
	if (!isControllingCharacter() && nextAction == nullptr && isStanding()
		&& nextDest != ndNone && (nextDestStrictWorldInteraction || nextDest == ndTalk))
	{
		if (handleQueuedInteractionAtCurrentPosition())
		{
			return;
		}
		if (resumeStrictQueuedInteraction())
		{
			return;
		}
	}

	//站立时处理接下来的人物动作
	if (nextAction != nullptr && isStanding())
	{
		NextAction queuedAction = *nextAction;
		nextAction = nullptr;
		if (isControllingCharacter())
		{
			dispatchControlledAction(queuedAction);
			return;
		}
		if (queuedAction.evaluateRunThewForPath)
		{
			nextDest = queuedAction.destKind;
			nextDestUseRightScript = queuedAction.useRightScript;
			nextDestStrictWorldInteraction = queuedAction.strictWorldInteraction;
			nextDestRequestedRunning = true;
			destGE = queuedAction.destGE;
			moveToWithRunThewBudget(queuedAction.dest);
		}
		else if (queuedAction.action == acWalk || queuedAction.action == acAWalk)
		{
			nextDest = queuedAction.destKind;
			nextDestUseRightScript = queuedAction.useRightScript;
			nextDestStrictWorldInteraction = queuedAction.strictWorldInteraction;
			nextDestRequestedRunning = false;
			destGE = queuedAction.destGE;
			beginWalk(queuedAction.dest);
		}
		else if (queuedAction.action == acRun || queuedAction.action == acARun)
		{
			nextDest = queuedAction.destKind;
			nextDestUseRightScript = queuedAction.useRightScript;
			nextDestStrictWorldInteraction = queuedAction.strictWorldInteraction;
			nextDestRequestedRunning = true;
			destGE = queuedAction.destGE;
			beginRun(queuedAction.dest);
		}
		else if (queuedAction.action == acJump || queuedAction.action == acAJump)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginJump(queuedAction.dest);
		}
		else if (queuedAction.action == acAttack || queuedAction.action == acAttack1 || queuedAction.action == acAttack2 || queuedAction.action == acSpecialAttack)
		{
            if (canFight)
            {
				nextDest = ndNone;
				nextDestUseRightScript = false;
				nextDestStrictWorldInteraction = false;
				nextDestRequestedRunning = false;
				beginAttack(queuedAction.dest, queuedAction.destGE.lock());
                destGE.reset();
            }
		}
		else if (queuedAction.action == acMagic)
		{
			if (queuedAction.requiresFriendlyMagicTarget
				&& !Magic::isValidFriendlyTarget(std::dynamic_pointer_cast<NPC>(queuedAction.destGE.lock())))
			{
				gm->showMessage("施法目标已失效");
			}
			else if (canFight)
            {
				nextDest = ndNone;
				nextDestUseRightScript = false;
				nextDestStrictWorldInteraction = false;
				nextDestRequestedRunning = false;
				if (queuedAction.actionParam >= 0 && queuedAction.actionParam < gm->magicManager.bottomCount())
                {
                    int listIndex = gm->magicManager.bottomIndex(queuedAction.actionParam);
                    if (!gm->magicManager.magicListExists(listIndex) || gm->magicManager.magicList[listIndex].level < 1 || gm->magicManager.magicList[listIndex].level > MAGIC_MAX_LEVEL)
                    {
                        magicIndex = -1;
                        magicDest = queuedAction.dest;
                        beginMagic(queuedAction.dest, queuedAction.destGE.lock());
                    }
                    else
                    {
                        magicIndex = queuedAction.actionParam;
                        magicDest = queuedAction.dest;
                        beginMagic(queuedAction.dest, queuedAction.destGE.lock());
                    }
                }
            }
		}
		else if (queuedAction.action == acSit || queuedAction.action == acSitting)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginSit();
		}
		else if (queuedAction.action == acHurt)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginHurt(queuedAction.dest);
		}
		else if (queuedAction.action == acDeath)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginDie();
		}
		else if (queuedAction.action == acSpecial)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginSpecial();
		}
	}

	updateEventRunState();
}

void Player::freeResource()
{
	endControlCharacter();
	freeNPCAction(&scriptSpecialActionOverlayResource);
	scriptSpecialActionOverlayActive = false;
	scriptSpecialActionOverlaySupersededByAction = false;
	scriptSpecialActionOverlayElapsed = 0;
	scriptSpecialActionOverlayDuration = 0;
	offset = { 0, 0 };
	npcMagic = nullptr;
	npcMagic2 = nullptr;
	magicToUseWhenBeAttacked = nullptr;
	attackOptions.clear();
	attackAdditionalEffect = maeNone;
	disableMoveMilliseconds = 0;
	disableSkillMilliseconds = 0;
	clearMagicRuntimeStates();
	equipmentAttackAdditionalEffect = maeNone;
	magicAddLifeRestorePercent = 0;
	magicAddThewRestorePercent = 0;
	magicAddManaRestorePercent = 0;
	magicRestoreTime = 0;
	equipmentMagicReplacements.clear();
	resetEquipmentGrantedMagicSync();
	resetEquipmentMagicEffectBonuses();
	actionPlan.reset();
	hasLastUsedAttackOption = false;
	if (gm != nullptr)
	{
		gm->magicManager.tryCleanAttackMagic();
	}
	followNPC = "";
	freeNPCRes();
	stepList.resize(0);
	cancelMoveResumeState();
	haveAsyncDest = false;

	shieldEffects.clear();
	shieldEffect.reset();
	shieldLife = 0;
	shieldLastTime = 0;
	shieldBeginTime = 0;
	attributeChangeEffect.reset();
	rage = 0;
	rageMax = 100;

	nextAction = nullptr;
	nextDest = ndNone;
	nextDestUseRightScript = false;
	nextDestStrictWorldInteraction = false;
	nextDestRequestedRunning = false;
	runThewLowMessageShown = false;
	lastRunThewLowMessageTime = 0;
	destGE.reset();
	scriptPositionTrapSuppressed = false;
	scriptPositionTrapCheckPending = false;
	scriptTrapMapName.clear();

	clearFrozenState();
	clearPoisonedState();
	clearCombatTargetMemory();
	clearPetrifiedState();
	clearImmobilizedState();
	invincible = 0;

	fightState.set(false);
	resetRecoveryTime();
	recoveryAccumulator = 0.0f;
}

void Player::hurt(std::shared_ptr<Effect> e, int hitRoll)
{
	if (nowAction == acDeath || isHiding() || e == nullptr)
	{
		return;
	}
	bool addexp = false;
	if (e->launcherKind == lkSelf)
	{
		addexp = true;
	}
	if (auto caster = std::dynamic_pointer_cast<NPC>(e->user.lock()))
	{
		caster->recordMagicHitForChange(e->magic, e->level);
	}
	if (hasActiveSelfMagic(mskBlockDamage))
	{
		triggerMagicWhenBeAttacked(*e);
		return;
	}
	int effectLevel = e->level;
	if (effectLevel < 1) effectLevel = 1;
	if (effectLevel > MAGIC_MAX_LEVEL) effectLevel = MAGIC_MAX_LEVEL;
	const int targetEvade = getEvade();
	hitRoll = resolveMagicHitRoll(hitRoll);
	const bool evaded = isOrdinaryMagicDamageEvaded(*e, targetEvade, hitRoll);
	const bool applyAttachedEffects = !evaded || !Config::evadeAttachedNegativeEffects;
	const auto rules = gm->global.ordinaryMagicDamageRules;
	int damage = calculateEffectDamage(e, evaded, rules);
	bool handledSpecialEffect = false;
	if (applyAttachedEffects && isMagicAbnormalStateHit(e->evade, targetEvade, hitRoll))
	{
		applyEffectRuntimeStates(*e);
		handledSpecialEffect = applyPreDamageMagicStatus(*e, effectLevel, rules);
	}

	if (addexp)
	{
		gm->magicManager.addHitExp(e, level);
	}
	bool wasCritical = false;
	damage = applyCriticalDamageFromEffect(e, damage, &wasCritical);
	applyEffectManaDamage(e);
	if (invincible > 0
		|| (gm != nullptr && gm->shouldProtectPlayerFromCheatDamage()))
	{
		damage = 0;
	}
	if (damage > 0 && shieldLife > 0)
	{
		if (damage > shieldLife)
		{
			damage -= shieldLife;
			shieldLife = 0;
			if (auto shield = shieldEffect.lock())
			{
				shield->vanishing = true;
				shield->beginExplode(shield->position);
			}
			shieldEffect.reset();
		}
		else
		{
			shieldLife -= damage;
			damage = 0;
			triggerMagicWhenBeAttacked(*e);
			applyOriginalOrdinaryMagicStatus(*e, effectLevel, applyAttachedEffects);
			return;
		}
	}
	damage = applyPartyDamageReduction(damage);
	if (wasCritical && damage > 0)
	{
		showCriticalDamageTip(damage);
	}

	int restoreDamage = damage > life ? life : damage;
	applyEffectRestore(e, restoreDamage);
	recordActualDamageForRage(damage);
	if (auto userPtr = e->user.lock(); NPCManager::isManagedEffectCaster(userPtr))
	{
		lastCombatTarget = userPtr;
		lastCombatTargetTime = getTime();
		lastCombatMagicDirection = { static_cast<float>(e->flyingDirection.x), static_cast<float>(e->flyingDirection.y) };
		hasLastCombatMagicDirection = !e->flyingDirection.is_zero();
		rememberCombatTargetPosition(userPtr);
	}
	addLife(-damage, false);
	triggerMagicWhenBeAttacked(*e);
	applyBounceFromEffect(*e);
	applyBounceFlyFromEffect(*e);
	if (life <= 0)
	{
		life = 0;
		if (addexp)
		{
			gm->player->addExp(exp);
			gm->magicManager.addKillExp(e, exp);
		}
	}
	else
	{
		int d = getDirection(atan2(e->flyingDirection.x, -e->flyingDirection.y));
		Point fd = gm->map->getSubPoint(position, d);
		if (shouldBeginOrdinaryMagicHurt(damage, handledSpecialEffect, evaded))
		{
			beginHurt(fd);
		}
		applyOriginalOrdinaryMagicStatus(*e, effectLevel, applyAttachedEffects);
	}
}

void Player::hurtLife(int damage, bool ignoreDefense)
{
	if (hasActiveSelfMagic(mskBlockDamage))
	{
		return;
	}
	if (invincible > 0
		|| (gm != nullptr && gm->shouldProtectPlayerFromCheatDamage()))
	{
		return;
	}
	if (!ignoreDefense)
	{
		damage -= defend;
	}
	for (auto it = shieldEffects.begin(); it != shieldEffects.end(); )
	{
		if (auto shield = it->lock())
		{
			if (shield->vanishing || (shield->doing != ekFlying && shield->doing != ekExploding && shield->doing != ekHiding))
			{
				it = shieldEffects.erase(it);
				continue;
			}
			damage -= getShieldEffectAmount(*shield);
		}
		else
		{
			it = shieldEffects.erase(it);
			continue;
		}
		++it;
	}
	if (damage < 0) { damage = 0; }
    if (damage > 0 && shieldLife > 0)
	{
		if (damage > shieldLife)
		{
			damage -= shieldLife;
			shieldLife = 0;
			if (auto shield = shieldEffect.lock())
			{
				shield->vanishing = true;
				shield->beginExplode(shield->position);
			}
			shieldEffect.reset();
		}
		else
		{
			shieldLife -= damage;
			return;
		}
	}
	if (damage > 0)
	{
		damage = applyPartyDamageReduction(damage);
		recordActualDamageForRage(damage);
		addLife(-damage, false);
	}
}

void Player::addExp(int aExp)
{
	// A capped protagonist can still reward registered partners.
	if (aExp > 0 && gm != nullptr && gm->player.get() == this && gm->npcManager != nullptr
		&& gm->global.feature.partnerCharacterSystem)
	{
		for (const auto& partner : gm->partnerManager.findPartnersFromNPCManager())
		{
			if (partner != nullptr && partner->hasPartnerCharacterRecord())
			{
				partner->addPartnerExperience(aExp);
			}
		}
	}
	if (levelUpExp <= 0)
	{
		return;
	}
	exp = addRepeatedSaturated(exp, aExp, 1);
	bool up = false;
	const bool useStrictLevelUpThreshold = usesStrictLevelUpThreshold();
	auto reachedLevelThreshold = [this, useStrictLevelUpThreshold]()
	{
		return useStrictLevelUpThreshold ? exp > levelUpExp : exp >= levelUpExp;
	};
	while (reachedLevelThreshold() && level < (int)levelList.size())
	{
		updateLevel();
		up = true;
	}
	if (up)
	{
		levelUp();
		const auto& detail = levelList[level - 1];
		if (!detail.newMagic.empty())
		{
			gm->magicManager.addMagic(detail.newMagic);
		}
		if (!detail.newGood.empty())
		{
			gm->goodsManager.addItem(detail.newGood, 1);
		}
	}		
}

bool Player::addExperienceToNextLevel()
{
	if (levelUpExp <= 0 || level >= static_cast<int>(levelList.size()))
	{
		return false;
	}

	const std::int64_t targetExperience =
		static_cast<std::int64_t>(levelUpExp)
		+ (usesStrictLevelUpThreshold() ? 1 : 0);
	const std::int64_t requiredExperience = std::max<std::int64_t>(
		0, targetExperience - static_cast<std::int64_t>(exp));
	if (targetExperience > INT_MAX || requiredExperience > INT_MAX)
	{
		return false;
	}
	const int previousLevel = level;
	addExp(static_cast<int>(requiredExperience));
	return level > previousLevel;
}

bool Player::usesStrictLevelUpThreshold() const
{
	return gm != nullptr &&
		gm->global.levelUpThresholdMode ==
			LevelUpThresholdMode::GreaterThan;
}

void Player::levelUp()
{
	const ResourceManifest& manifest =
		ResourceManager::instance().getActiveManifest();
	const auto candidates = manifest.getLevelUpEffectCandidates(sex);
	std::string effectFile;
	if (!candidates.empty())
	{
		const int effectIndex = candidates.size() == 1 ? 0 : engine->getRand(
			static_cast<int>(candidates.size()) - 1);
		effectFile = candidates[
			static_cast<std::size_t>(effectIndex)];
	}

	if (!effectFile.empty())
	{
		auto levelUpMagic = std::make_shared<Magic>();
		levelUpMagic->initFromIni(effectFile, false);
		if (!levelUpMagic->loadSucceeded)
		{
			GameLog::write(
				"Player: level-up effect magic not found: %s\n",
				effectFile.c_str());
		}
		else if (levelUpMagic->level[1].moveKind != mmkSelf)
		{
			GameLog::write(
				"Player: level-up effect magic must use MoveKind=13: %s\n",
				effectFile.c_str());
		}
		else
		{
			levelUpMagic->loadRes();
			auto effects = Magic::addSelfEffect(
				levelUpMagic,
				gm->player,
				gm->player->position,
				gm->player->position,
				1,
				0,
				0,
				0,
				0);
			if (!effects.empty())
			{
				Magic::playCastSound(levelUpMagic, gm->player);
			}
		}
	}

	const std::string message = formatLevelUpMessage(
		manifest.levelUpMessage, npcName, level);
	if (!message.empty())
	{
		gm->showMessage(message);
	}
}

bool Player::addTouchNextAction(NextAction& act)
{
	if (!isControllingCharacter() && act.destKind != ndAttack
		&& (act.action == acWalk || act.action == acRun)
		&& !engine->getKeyPress(KEY_LSHIFT) && !engine->getKeyPress(KEY_RSHIFT))
	{
		act.action = Config::touchMoveMode == Config::TouchMoveMode::Walk ? acWalk : acRun;
		act.evaluateRunThewForPath = Config::touchMoveMode == Config::TouchMoveMode::Automatic;
	}
	return addNextAction(act);
}

bool Player::addNextAction(NextAction& act)
{
	if (act.action == acRun || act.action == acWalk || act.action == acARun || act.action == acAWalk)
	{
		auto actionActor = getActionActor();
		act.evaluateRunThewForPath = act.evaluateRunThewForPath
			&& act.destKind != ndAttack && actionActor.get() == this;
		if (act.destKind == ndNone
			&& !gm->map->canWalkForActor(act.dest, actionActor))
		{
			return false;
		}
		const bool runThewCostPayable = canPayRunThewCost();
		bool alternateAction = act.action == acAWalk || act.action == acARun;
		bool runRequested = act.action == acRun || act.action == acARun;
		if (runRequested && !isRunDisabled() && !runThewCostPayable
			&& !act.evaluateRunThewForPath)
		{
			const UTime now = getTime();
			if (!runThewLowMessageShown
				|| now < lastRunThewLowMessageTime
				|| now - lastRunThewLowMessageTime >=
					RunThewLowMessageCooldownMilliseconds)
			{
				gm->showMessage(THEW_LOW_MSG);
				runThewLowMessageShown = true;
				lastRunThewLowMessageTime = now;
			}
		}
		else if (runThewCostPayable)
		{
			runThewLowMessageShown = false;
		}
		bool useRun = shouldUseRunForPlayerMoveIntent(
			runRequested, walkIsRun,
			!isRunDisabled() && actionActor != nullptr
				&& (actionActor->canDoAction(acRun)
					|| actionActor->canDoAction(acARun)),
			runThewCostPayable || act.evaluateRunThewForPath);
		act.action = alternateAction
			? (useRun ? acARun : acAWalk)
			: (useRun ? acRun : acWalk);
	}

	// 新动作只替换未完成的严格手柄交互；旧鼠标、触摸交互保持原队列语义。
	// 必须在动作验证通过后清理，避免无效地面点击丢失原严格交互。
	// 武功由当前步进完成后执行；替换交互目标时不能提前切到站立。
	cancelQueuedInteraction(true, act.action != acMagic);

	nextAction = std::make_shared<NextAction>();
	nextAction->action = act.action;
	nextAction->dest = act.dest;
	nextAction->destKind = act.destKind;
	nextAction->actionParam = act.actionParam;
	nextAction->destGE = act.destGE;
	nextAction->useRightScript = act.useRightScript;
	nextAction->strictWorldInteraction = act.strictWorldInteraction;
	nextAction->evaluateRunThewForPath = act.evaluateRunThewForPath;
	if (act.action == acMagic && act.actionParam >= 0
		&& act.actionParam < gm->magicManager.bottomCount())
	{
		const int listIndex = gm->magicManager.bottomIndex(act.actionParam);
		if (gm->magicManager.magicListExists(listIndex))
		{
			const auto& info = gm->magicManager.magicList[listIndex];
			auto magic = resolveMagicReplacement(info.magic);
			nextAction->requiresFriendlyMagicTarget = magic != nullptr
				&& magic->supportsFriendlyTarget(info.level)
				&& Magic::isValidFriendlyTarget(std::dynamic_pointer_cast<NPC>(act.destGE.lock()));
		}
	}
	return true;
}

void Player::cancelQueuedInteraction(bool strictOnly, bool stopCurrentMovement)
{
	const bool stopPlayerMovement = nextDest != ndNone
		&& (!strictOnly || nextDestStrictWorldInteraction);
	const bool stopControlledMovement = controlledNextAction != nullptr
		&& controlledNextAction->destKind != ndNone
		&& (!strictOnly || controlledNextAction->strictWorldInteraction);
	if (nextAction != nullptr && nextAction->destKind != ndNone
		&& (!strictOnly || nextAction->strictWorldInteraction))
	{
		nextAction = nullptr;
	}
	if (stopPlayerMovement)
	{
		nextDest = ndNone;
		nextDestUseRightScript = false;
		nextDestStrictWorldInteraction = false;
		nextDestRequestedRunning = false;
		destGE.reset();
	}
	if (stopControlledMovement)
	{
		clearControlledNextAction();
	}
	if (stopPlayerMovement && stopCurrentMovement)
	{
		stopMovement();
	}
	if (stopControlledMovement && stopCurrentMovement)
	{
		auto controlled = getControlledCharacter();
		if (controlled != nullptr)
		{
			controlled->stopMovement();
		}
	}
}

std::shared_ptr<NPC> Player::getControlledCharacter() const
{
	auto target = controlledCharacter.lock();
	auto effect = controlledMagicEffect.lock();
	if (target == nullptr || effect == nullptr || (effect->result & erLifeExhaust))
	{
		return nullptr;
	}
	if (target->isDying() || target->isHiding())
	{
		return nullptr;
	}
	if (gm == nullptr || gm->npcManager == nullptr || !gm->npcManager->findNPC(target))
	{
		return nullptr;
	}
	return target;
}

std::shared_ptr<NPC> Player::getActionActor() const
{
	auto controlled = getControlledCharacter();
	if (controlled != nullptr)
	{
		return controlled;
	}
	return gm != nullptr ? gm->player : nullptr;
}

bool Player::isControllingCharacter() const
{
	return getControlledCharacter() != nullptr;
}

void Player::beginControlCharacter(std::shared_ptr<NPC> target, std::shared_ptr<Effect> effect)
{
	if (target == nullptr || effect == nullptr)
	{
		return;
	}

	endControlCharacter();
	controlledCharacter = target;
	controlledMagicEffect = effect;
	controlCharacterSessionActive = true;
	clearControlledNextAction();
	target->stopMovement();
	if (gm != nullptr && gm->camera != nullptr)
	{
		gm->camera->followPlayer = true;
		gm->camera->followNPC = target;
		gm->camera->snapToFollowTarget();
		gm->camera->differencePosition = { 0.0f, 0.0f };
	}
}

void Player::endControlCharacter(const Effect* effect)
{
	auto currentEffect = controlledMagicEffect.lock();
	if (effect != nullptr && currentEffect != nullptr && currentEffect.get() != effect)
	{
		return;
	}
	const bool endingActiveControlSession = controlCharacterSessionActive;

	auto target = controlledCharacter.lock();
	if (endingActiveControlSession && target != nullptr)
	{
		// A controlled NPC must not continue a player-issued approach after its
		// queued interaction metadata and control session are gone.
		target->cancelPlannedMovement();
	}
	if (target != nullptr && gm != nullptr && gm->npcManager != nullptr)
	{
		gm->npcManager->clearCombatTargetIfEqual(target);
	}
	controlledCharacter.reset();
	controlledMagicEffect.reset();
	controlCharacterSessionActive = false;
	clearControlledNextAction();
	if (endingActiveControlSession && nextAction != nullptr
		&& nextAction->destKind != ndNone && nextAction->strictWorldInteraction)
	{
		nextAction = nullptr;
	}
	if (endingActiveControlSession && gm != nullptr && gm->camera != nullptr)
	{
		auto followTarget = gm->camera->followNPC.lock();
		if (target == nullptr || followTarget == target)
		{
			gm->camera->followNPC.reset();
			gm->camera->followPlayer = true;
			gm->camera->snapToFollowTarget();
			gm->camera->differencePosition = { 0.0f, 0.0f };
		}
	}
}

void Player::endControlCharacterFor(const NPC& actor)
{
	if (controlledCharacter.lock().get() == &actor) endControlCharacter();
}

void Player::clearControlledNextAction()
{
	controlledNextAction = nullptr;
}

void Player::clearQueuedActionFor(const NPC& actor)
{
	if (this == &actor)
	{
		nextAction = nullptr;
		nextDest = ndNone;
		nextDestUseRightScript = false;
		nextDestStrictWorldInteraction = false;
		nextDestRequestedRunning = false;
	}
	else if (controlledCharacter.lock().get() == &actor) clearControlledNextAction();
}

void Player::dispatchControlledAction(const NextAction& act)
{
	auto actor = getControlledCharacter();
	if (actor == nullptr)
	{
		clearControlledNextAction();
		return;
	}

	if (act.destKind != ndNone)
	{
		controlledNextAction = std::make_shared<NextAction>(act);
		processControlledNextAction();
		return;
	}

	switch (act.action)
	{
	case acWalk:
	case acRun:
	case acAWalk:
	case acARun:
		actor->beginWalk(act.dest);
		break;
	case acJump:
	case acAJump:
		actor->beginJump(act.dest);
		break;
	case acAttack:
	case acAttack1:
	case acAttack2:
	case acSpecialAttack:
		if (canFight)
		{
			actor->beginAttack(act.dest, act.destGE.lock());
		}
		break;
	case acMagic:
		gm->showMessage("控制中不能使用武功");
		break;
	default:
		break;
	}
}

void Player::processControlledNextAction()
{
	auto actor = getControlledCharacter();
	if (actor == nullptr)
	{
		endControlCharacter();
		return;
	}
	if (controlledNextAction == nullptr)
	{
		return;
	}
	auto beginControlledApproach = [this, &actor](Point destination)
	{
		const bool strictWorldInteraction = controlledNextAction != nullptr
			&& controlledNextAction->strictWorldInteraction;
		const bool pathFindCoolingDown = strictWorldInteraction
			&& actor->lastPathFindFailTime > 0
			&& actor->getTime() - actor->lastPathFindFailTime
				< NPC_PATH_FIND_FAIL_COOLDOWN;
		// A pre-existing NPC cooldown is not evidence that this target is unreachable.
		if (pathFindCoolingDown)
		{
			return;
		}

		actor->beginWalk(destination);
		if (strictWorldInteraction && !actor->isWalking())
		{
			cancelQueuedInteraction(true);
		}
	};

	auto targetElement = controlledNextAction->destGE.lock();
	if (targetElement == nullptr)
	{
		const bool stopStrictMovement = controlledNextAction->strictWorldInteraction;
		clearControlledNextAction();
		if (stopStrictMovement)
		{
			actor->stopMovement();
		}
		return;
	}

	if (controlledNextAction->destKind == ndAttack || controlledNextAction->destKind == ndTalk)
	{
		auto npc = std::dynamic_pointer_cast<NPC>(targetElement);
		if (npc == nullptr || gm->npcManager == nullptr || !gm->npcManager->findNPC(npc))
		{
			const bool stopStrictMovement = controlledNextAction->strictWorldInteraction;
			clearControlledNextAction();
			if (stopStrictMovement)
			{
				actor->stopMovement();
			}
			return;
		}
		if (controlledNextAction->strictWorldInteraction)
		{
			const WorldInteractionIntent intent = controlledNextAction->destKind == ndAttack
				? WorldInteractionIntent::Attack
				: (controlledNextAction->useRightScript
					? WorldInteractionIntent::Alternate
					: WorldInteractionIntent::Primary);
			const bool expectedScriptExists = controlledNextAction->destKind == ndAttack
				|| hasExpectedNPCScript(npc, controlledNextAction->useRightScript);
			if (!expectedScriptExists
				|| !WorldInteractionResolver::isNPCValidForIntent(npc, intent, actor))
			{
				clearControlledNextAction();
				actor->stopMovement();
				return;
			}
		}
		int distance = Map::calDistance(actor->getPosition(), npc->getPosition());
		if (controlledNextAction->destKind == ndAttack)
		{
			if (distance <= actor->attackRadius)
			{
				clearControlledNextAction();
				actor->beginStand();
				if (canFight)
				{
					actor->beginAttack(npc->getPosition(), npc);
				}
			}
			else if (actor->isStanding())
			{
				beginControlledApproach(npc->getPosition());
			}
			return;
		}

		if (npc->canTalkAtDistance(distance))
		{
			bool useRightScript = controlledNextAction->useRightScript;
			clearControlledNextAction();
			controlActorTalkTo(actor, npc, useRightScript);
		}
		else if (actor->isStanding())
		{
			beginControlledApproach(npc->getPosition());
		}
		return;
	}

	if (controlledNextAction->destKind == ndObj)
	{
		auto obj = std::dynamic_pointer_cast<Object>(targetElement);
		if (obj == nullptr || gm->objectManager == nullptr || !gm->objectManager->findObj(obj))
		{
			const bool stopStrictMovement = controlledNextAction->strictWorldInteraction;
			clearControlledNextAction();
			if (stopStrictMovement)
			{
				actor->stopMovement();
			}
			return;
		}
		if (controlledNextAction->strictWorldInteraction)
		{
			const WorldInteractionIntent intent = controlledNextAction->useRightScript
				? WorldInteractionIntent::Alternate
				: WorldInteractionIntent::Primary;
			if (!hasExpectedObjectScript(obj, controlledNextAction->useRightScript)
				|| !WorldInteractionResolver::isObjectValidForIntent(obj, intent))
			{
				clearControlledNextAction();
				actor->stopMovement();
				return;
			}
		}
		int distance = Map::calDistance(actor->getPosition(), obj->position);
		if (obj->canInteractAtDistance(distance))
		{
			bool useRightScript = controlledNextAction->useRightScript;
			clearControlledNextAction();
			controlActorTriggerObject(actor, obj, useRightScript);
		}
		else if (actor->isStanding())
		{
			beginControlledApproach(obj->position);
		}
	}
}

void Player::controlActorTalkTo(std::shared_ptr<NPC> actor, std::shared_ptr<NPC> npc, bool useRightScript)
{
	if (actor == nullptr || npc == nullptr)
	{
		return;
	}

	actor->beginStand();
	npc->beginStand();
	actor->direction = NPC::getDirection(actor->getPosition(), npc->getPosition());
	int oldNpcDirection = npc->direction;
	npc->direction = normalizeDir(actor->direction + 4);
	std::string scriptFile = (useRightScript && npc->scriptFileRight != "") ? npc->scriptFileRight : npc->scriptFile;
	if (scriptFile != "")
	{
		gm->runNPCScript(npc, scriptFile);
	}
	if (gm->npcManager->findNPC(npc) && npc->strollIntent == nsiNone && npc->isStanding())
	{
		npc->direction = oldNpcDirection;
	}
}

void Player::controlActorTriggerObject(std::shared_ptr<NPC> actor, std::shared_ptr<Object> obj, bool useRightScript)
{
	if (actor == nullptr || obj == nullptr)
	{
		return;
	}

	actor->beginStand();
	actor->direction = NPC::getDirection(actor->getPosition(), obj->position);
	std::string scriptFile = obj->getScriptFile(useRightScript);
	if (scriptFile != "")
	{
		gm->runObjScript(obj, scriptFile);
	}
	if (isPickupObjectKind(obj->kind) && gm->objectManager != nullptr && gm->objectManager->findObj(obj))
	{
		gm->objectManager->deleteObject(obj);
	}
}

bool Player::handleQueuedInteractionAtCurrentPosition()
{
	if (nextDest == ndNone)
	{
		return false;
	}
	auto cancelPendingInteraction = [this]()
	{
		nextDest = ndNone;
		nextDestUseRightScript = false;
		nextDestStrictWorldInteraction = false;
		nextDestRequestedRunning = false;
		destGE.reset();
		stopMovement();
	};
	if (destGE.expired())
	{
		if (nextDestStrictWorldInteraction)
		{
			cancelPendingInteraction();
			return true;
		}
		return false;
	}
	auto destGEPtr = destGE.lock();
	if (!destGEPtr)
	{
		if (nextDestStrictWorldInteraction)
		{
			cancelPendingInteraction();
			return true;
		}
		return false;
	}

	NextDest nd = nextDest;
	if (nd == ndAttack || nd == ndTalk)
	{
		auto destNPC = std::dynamic_pointer_cast<NPC>(destGEPtr);
		if (!destNPC || gm->npcManager == nullptr || !gm->npcManager->findNPC(destNPC))
		{
			if (nextDestStrictWorldInteraction)
			{
				cancelPendingInteraction();
				return true;
			}
			return false;
		}
		if (nextDestStrictWorldInteraction)
		{
			const WorldInteractionIntent intent = nd == ndAttack
				? WorldInteractionIntent::Attack
				: (nextDestUseRightScript
					? WorldInteractionIntent::Alternate
					: WorldInteractionIntent::Primary);
			const bool expectedScriptExists = nd == ndAttack
				|| hasExpectedNPCScript(destNPC, nextDestUseRightScript);
			if (!expectedScriptExists
				|| !WorldInteractionResolver::isNPCValidForIntent(destNPC, intent, gm->player))
			{
				cancelPendingInteraction();
				return true;
			}
		}
		int dist = Map::calDistance(position, destNPC->getPosition());
		if (nd == ndAttack && dist <= attackRadius)
		{
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginStand();
			beginAttack(destNPC->getPosition(), destNPC);
			return true;
		}
		else if (nd == ndTalk && destNPC->canTalkAtDistance(dist))
		{
			bool useRightScript = nextDestUseRightScript;
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginStand();
			talkTo(destNPC, useRightScript);
			return true;
		}
	}
	else if (nd == ndObj)
	{
		auto destObj = std::dynamic_pointer_cast<Object>(destGEPtr);
		if (!destObj || gm->objectManager == nullptr || !gm->objectManager->findObj(destObj))
		{
			if (nextDestStrictWorldInteraction)
			{
				cancelPendingInteraction();
				return true;
			}
			return false;
		}
		if (nextDestStrictWorldInteraction)
		{
			const WorldInteractionIntent intent = nextDestUseRightScript
				? WorldInteractionIntent::Alternate
				: WorldInteractionIntent::Primary;
			if (!hasExpectedObjectScript(destObj, nextDestUseRightScript)
				|| !WorldInteractionResolver::isObjectValidForIntent(destObj, intent))
			{
				cancelPendingInteraction();
				return true;
			}
		}
		int dist = Map::calDistance(position, destObj->position);
		if (destObj->canInteractAtDistance(dist))
		{
			bool useRightScript = nextDestUseRightScript;
			nextDest = ndNone;
			nextDestUseRightScript = false;
			nextDestStrictWorldInteraction = false;
			nextDestRequestedRunning = false;
			destGE.reset();
			beginStand();
			triggerObject(destObj, useRightScript);
			return true;
		}
	}
	return false;
}

bool Player::resumeStrictQueuedInteraction()
{
	// Pointer and touch NPC talk also retain their target while approaching.
	if (nextDest == ndNone || (!nextDestStrictWorldInteraction && nextDest != ndTalk))
	{
		return false;
	}
	if (gm == nullptr || gm->map == nullptr || immobilized || petrified)
	{
		cancelQueuedInteraction(true);
		return true;
	}

	auto targetElement = destGE.lock();
	Point currentTargetPosition;
	if (nextDest == ndAttack || nextDest == ndTalk)
	{
		auto targetNPC = std::dynamic_pointer_cast<NPC>(targetElement);
		if (targetNPC == nullptr || gm->npcManager == nullptr
			|| !gm->npcManager->findNPC(targetNPC))
		{
			cancelQueuedInteraction(true);
			return true;
		}
		currentTargetPosition = targetNPC->getPosition();
	}
	else if (nextDest == ndObj)
	{
		auto targetObject = std::dynamic_pointer_cast<Object>(targetElement);
		if (targetObject == nullptr || gm->objectManager == nullptr
			|| !gm->objectManager->findObj(targetObject))
		{
			cancelQueuedInteraction(true);
			return true;
		}
		currentTargetPosition = targetObject->position;
	}
	else
	{
		cancelQueuedInteraction(true);
		return true;
	}

	bool continueRunning = nextDestRequestedRunning && !isRunDisabled() && canDoAction(acRun)
		&& canPayRunThewCost();
	if (!continueRunning && !canDoAction(acWalk))
	{
		cancelQueuedInteraction(true);
		return true;
	}
	nextDestRequestedRunning = continueRunning;
	if (!startMoveInternal(currentTargetPosition, continueRunning, false))
	{
		cancelQueuedInteraction(true);
	}
	return true;
}

bool Player::moveToWithRunThewBudget(Point dest, bool isRetarget)
{
	if (!canDoAction(acWalk) || immobilized || petrified)
	{
		return false;
	}
	if (handleQueuedInteractionAtCurrentPosition()) return true;
	return startMoveInternal(dest, !isRunDisabled() && canDoAction(acRun), isRetarget,
		false, true);
}

bool Player::continueMapMoveByWalking()
{
	if (!mapMoveUsesPathThewBudget || !canDoAction(acWalk))
	{
		return false;
	}
	// 在格子中心保留未走完的路径，换成步行，不重新寻路或清掉目的地。
	actionManager->changeAction(acWalk);
	return isWalking();
}

bool Player::startMoveInternal(Point dest, bool running, bool isRetarget, bool scripted,
	bool evaluateRunThewForPath)
{
	const NPCActionType moveAction = running ? acRun : acWalk;
	bool isSameMoveAction = actionManager->isInAction(moveAction);
	const auto* currentAction = actionManager->getCurrentAction();
	if (!isSameMoveAction && currentAction != nullptr && !currentAction->canTransitionTo(moveAction))
	{
		return false;
	}
	if (isRetarget && getTime() - lastPathFindFailTime < PATH_FIND_FAIL_COOLDOWN)
	{
		return false;
	}

	bool isMoveActionActive = isWalking() || isRunning();
	int interactionRadius = 0;
	if (auto targetElement = destGE.lock())
	{
		if (nextDest == ndTalk)
		{
			if (auto targetNPC = std::dynamic_pointer_cast<NPC>(targetElement))
			{
				interactionRadius = std::max(0, targetNPC->dialogRadius);
			}
		}
		else if (nextDest == ndAttack)
		{
			interactionRadius = std::max(0, attackRadius);
		}
		else if (nextDest == ndObj)
		{
			interactionRadius = 1;
		}
	}
	auto findMovementPath = [this, dest, interactionRadius](Point from)
	{
		return interactionRadius > 0
			? gm->map->getRadiusPath(
				from, dest, interactionRadius, getMoveDirectionCount())
			: gm->map->findPath(from, dest, getMoveDirectionCount());
	};
	auto movementDestinationReached = [this, dest, interactionRadius](Point from)
	{
		return interactionRadius > 0
			? Map::calDistance(from, dest) <= interactionRadius
			: from == dest;
	};
	if ((isRetarget || isSameMoveAction) && isMoveActionActive && !processingStepIn)
	{
		Point pathStart = position;
		std::deque<Point> preservedStepList;
		if (stepState == ssOut)
		{
			if (stepList.empty())
			{
				return false;
			}
			pathStart = stepList[0];
			preservedStepList.push_back(stepList[0]);
		}
		else if (stepState == ssIn)
		{
			pathStart = position;
			preservedStepList.push_back(position);
		}
		else
		{
			return false;
		}

		auto tailList = findMovementPath(pathStart);
		if (tailList.empty() && !movementDestinationReached(pathStart))
		{
			lastPathFindFailTime = getTime();
			partnerAvoidBlockingPlayer(dest);
			return false;
		}
		for (const auto& step : tailList)
		{
			preservedStepList.push_back(step);
		}
		gm->partnerManager.setPartnersIsBlockingPlayer(false);
		stepList = preservedStepList;
		actionManager->getCurrentAction()->scripted = scripted;
		mapMoveUsesPathThewBudget = evaluateRunThewForPath;
		return true;
	}

	auto tempList = findMovementPath(position);
	if (tempList.size() == 0)
	{
		if (isRetarget)
		{
			lastPathFindFailTime = getTime();
		}
		else
		{
			beginStand();
		}
		partnerAvoidBlockingPlayer(dest);
		return false;
	}

	if (!isRetarget && !gm->map->canWalk(tempList[0]))
	{
		beginStand();
		return false;
	}
	if (evaluateRunThewForPath)
	{
		running = running && (ignoresRunThewCost()
			|| tempList.size() <= static_cast<std::size_t>(std::max(0, thew) / RUN_THEW_COST));
		if (nextDest != ndNone) nextDestRequestedRunning = running;
		const NPCActionType selectedAction = running ? acRun : acWalk;
		isSameMoveAction = actionManager->isInAction(selectedAction);
		if (!isSameMoveAction && currentAction != nullptr && !currentAction->canTransitionTo(selectedAction))
		{
			return false;
		}
	}

	if (running && !scripted)
	{
		if (!ignoresRunThewCost() && thew < RUN_THEW_COST)
		{
			gm->showMessage(THEW_LOW_MSG);
			beginStand();
			return false;
		}
		if (!ignoresRunThewCost())
		{
			thew -= RUN_THEW_COST;
		}
	}

	gm->partnerManager.setPartnersIsBlockingPlayer(false);
	if (isMoveActionActive)
	{
		// Clear the old reservation before replacing the path it belongs to.
		clearStep();
	}
	stepList = tempList;
	mapMoveUsesPathThewBudget = evaluateRunThewForPath;
	direction = getDirection(stepList[0]);

	if (isSameMoveAction)
	{
		actionManager->getCurrentAction()->scripted = scripted;
	}
	if (isSameMoveAction && isRetarget)
	{
		actionManager->getCurrentAction()->retarget();
		return true;
	}
	if (!running && (!isRetarget || evaluateRunThewForPath))
	{
		if (!isWalking() && !isStanding())
		{
			resetRecoveryTime();
		}
	}

	actionManager->changeAction(running ? acRun : acWalk, scripted);
	return true;
}


bool Player::changeWalk(Point dest)
{
	if (!canDoAction(acWalk))
	{
		return false;
	}
	if (handleQueuedInteractionAtCurrentPosition())
	{
		return true;
	}
	return startMoveInternal(dest, false, true);
}

bool Player::changeRun(Point dest)
{
	if (isRunDisabled() || !canDoAction(acRun))
	{
		return false;
	}
	if (handleQueuedInteractionAtCurrentPosition())
	{
		return true;
	}
	return startMoveInternal(dest, true, true);
}

void Player::triggerObject(std::shared_ptr<Object> obj, bool useRightScript)
{
	if (obj == nullptr)
	{
		return;
	}
	beginStand();
	direction = getDirection(position, obj->position);

	std::string scriptFile = obj->getScriptFile(useRightScript);
	if (scriptFile != "")
	{
		gm->runObjScript(obj, scriptFile);
	}
	if (isPickupObjectKind(obj->kind) && gm->objectManager != nullptr && gm->objectManager->findObj(obj))
	{
		gm->objectManager->deleteObject(obj);
	}
}

void Player::triggerTouchObjects()
{
	if (gm == nullptr || gm->inEvent || gm->objectManager == nullptr || nowAction == acDeath || nowAction == acHide)
	{
		return;
	}

	auto objectList = gm->objectManager->objectList;
	for (auto& obj : objectList)
	{
		if (obj == nullptr || !canTriggerObjectTouchScript(obj->scriptFileJustTouch, obj->hasInteractScript(false)))
		{
			continue;
		}
		if (!gm->objectManager->findObj(obj))
		{
			continue;
		}
		if (obj->position == position)
		{
			gm->runObjScript(obj, obj->scriptFile);
		}
	}
}

void Player::talkTo(std::shared_ptr<NPC> npc, bool useRightScript)
{
	if (npc == nullptr)
	{
		return;
	}
	beginStand();
	npc->beginStand();
	direction = getDirection(position, npc->getPosition());
	int tempDir = npc->direction;
	npc->direction = normalizeDir(direction + 4);
	std::string scriptFile = (useRightScript && npc->scriptFileRight != "") ? npc->scriptFileRight : npc->scriptFile;
	if (scriptFile != "")
	{
		gm->runNPCScript(npc, scriptFile);
	}
	if (gm->npcManager->findNPC(npc) && npc->strollIntent == nsiNone && npc->isStanding())
	{
		npc->direction = tempDir;
	}
}

void Player::beginStand()
{
	if (!isWalking() && !isStanding())
	{
		resetRecoveryTime();
	}
	
	actionManager->changeAction(acStand);
}

void Player::beginSit()
{
	if (!isWalking() && !isRunning())
	{
		NPC::beginSit();
		return;
	}
	if (!canDoAction(acSit) || immobilized || petrified)
	{
		return;
	}

	// Finish the current step before sitting; replacing a pursuit must not snap it to standing.
	cancelQueuedInteraction(false, false);
	NextAction action;
	action.action = acSit;
	addNextAction(action);
}

void Player::forceBeginStand()
{
	if (!isWalking() && !isStanding())
	{
		resetRecoveryTime();
	}

	nextAction = nullptr;
	nextDest = ndNone;
	nextDestUseRightScript = false;
	nextDestStrictWorldInteraction = false;
	nextDestRequestedRunning = false;
	destGE.reset();
	actionManager->resetActionIgnoringTransitions(acStand);
}

void Player::beginWalk(Point dest)
{
	if (!canDoAction(acWalk) || immobilized || petrified)
	{
		return;
	}
	if (handleQueuedInteractionAtCurrentPosition())
	{
		return;
	}
	startMoveInternal(dest, false, false);
	
}

void Player::beginMagic(Point dest, std::shared_ptr<GameElement> target, bool scripted)
{
	if (!canFight || magicIndex < 0 || magicIndex >= gm->magicManager.bottomCount())
	{
		return;
	}

	int listIndex = gm->magicManager.bottomIndex(magicIndex);
	if (!gm->magicManager.magicListExists(listIndex))
	{
		return;
	}

	const auto& magicInfo = gm->magicManager.magicList[listIndex];
	// DisableUse belongs to selecting the player's source skill, not to NPC
	// attacks, scripted dispatch or an equipment-provided replacement skill.
	if (magicInfo.magic != nullptr && magicInfo.magic->disableUse != 0)
	{
		gm->showMessage("该武功不能使用");
		return;
	}
	beginMagic(magicInfo, dest, target, listIndex, scripted);
}

void Player::beginMagic(const MagicInfo& magicInfo, Point dest, std::shared_ptr<GameElement> target, int listIndex, bool scripted)
{
	if (magicInfo.remainColdMilliseconds > 0)
	{
		gm->showMessage("武功尚未冷却");
		return;
	}
	if (magicInfo.level < 1 || magicInfo.level > MAGIC_MAX_LEVEL)
	{
		return;
	}
	auto preparedMagic = resolveMagicReplacement(magicInfo.magic);
	if (preparedMagic == nullptr)
	{
		return;
	}
	if (!canUseMagicByState(preparedMagic, true))
	{
		return;
	}
	const int level = magicInfo.level;
	const auto sourceMagic = magicInfo.magic;
	// A self cure must remain usable while an abnormal state prevents animation.
	if (preparedMagic->level[level].moveKind == mmkSelf
		&& preparedMagic->level[level].specialKind == mskClearAbnormalState)
	{
		if (tryConsumeMagicCost(preparedMagic, level, true, scripted))
		{
			playSound(acMagic);
			revealMagicInvisibilityOnAction();
			useMagic(preparedMagic, dest, level, target);
			gm->magicManager.finishMagicUse(sourceMagic, preparedMagic->coldMilliSeconds, listIndex >= 0);
			if (gm->player.get() == this && !scripted)
			{
				gm->magicManager.addSupportCastExperience(sourceMagic, preparedMagic->level[level], this->level);
			}
		}
		return;
	}
	if (!canDoAction(acMagic) || immobilized || petrified)
	{
		return;
	}
	if (!canUseMana)
	{
		gm->showMessage(MANA_LOW_MSG);
		return;
	}
	const auto* currentAction = actionManager->getCurrentAction();
	if (currentAction != nullptr && !currentAction->canTransitionTo(acMagic))
	{
		return;
	}
	if (!canActToward(dest, getMagicActionDirectionCount(preparedMagic)))
	{
		return;
	}
	setPreparedMagicAction(preparedMagic, dest, level, target, listIndex);
	preparedMagicActionSource = sourceMagic;
	destGE = target;
	attackDone = false;
	magicDest = dest;
	direction = getDirection(dest);
	
	auto previousAction = actionManager->getCurrentAction();
	actionManager->changeAction(acMagic, scripted);
	if (actionManager->getCurrentAction() == previousAction)
	{
		clearPreparedMagicAction();
	}
}

void Player::beginJump(Point dest, bool scripted)
{
	const auto* currentAction = actionManager->getCurrentAction();
	if (currentAction != nullptr && !currentAction->canTransitionTo(acJump))
	{
		return;
	}
	if (isJumpDisabled() || !canDoAction(acJump) || immobilized || petrified)
	{
		return;
	}
	if (!scripted)
	{
		if (!hasUnlimitedCheatResources() && thew < JUMP_THEW_COST)
		{
			gm->showMessage(THEW_LOW_MSG);
			return;
		}
	}
	if (!canActToward(dest, getJumpDirectionCount()))
	{
		return;
	}
	if (!scripted && !hasUnlimitedCheatResources())
	{
		thew -= JUMP_THEW_COST;
	}
	clearStep();
	Point step = gm->map->getJumpPath(position, dest, jumpRadius);
	stepList.resize(1);
	stepList[0] = step;
	direction = getDirection(stepList[0]);
	
	actionManager->changeAction(acJump, scripted);
}

void Player::beginRun(Point dest, bool scripted)
{
	if (isRunDisabled() || !canDoAction(acRun) || immobilized || petrified)
	{
		return;
	}
	if (handleQueuedInteractionAtCurrentPosition())
	{
		return;
	}
	startMoveInternal(dest, true, false, scripted);
}

void Player::beginAttack(Point dest, std::shared_ptr<GameElement> target, bool scripted)
{
	const auto* currentAction = actionManager->getCurrentAction();
	if (currentAction != nullptr && !currentAction->canTransitionTo(acAttack))
	{
		return;
	}
	if (!canFight || !canDoAction(acAttack) || immobilized || petrified)
	{
		return;
	}
	if (!scripted && !hasUnlimitedCheatResources() && thew < ATTACK_THEW_COST)
	{
		gm->showMessage(THEW_LOW_MSG);
		return;
	}
	const auto releaseMode = (target == nullptr) ? armGroundTarget : armLockedRelease;
	auto attackMagicForDirection = prepareAttackMagicForAction(dest, target, releaseMode);
	if (attackMagicForDirection == nullptr)
	{
		return;
	}
	if (!canActToward(dest, getAttackActionDirectionCount(attackMagicForDirection)))
	{
		clearPreparedAttackMagic();
		return;
	}
	if (!scripted && !hasUnlimitedCheatResources())
	{
		thew -= ATTACK_THEW_COST;
	}
	destGE = target;
	direction = getDirection(dest);
	attackDone = false;
	magicDest = dest;
	attackReleaseMode = releaseMode;
	
	actionManager->changeAction(acAttack, scripted);
}

void Player::beginHurt(Point dest)
{
	if (invincible > 0 || isImmuneToAbnormalState()
		|| isHurting() || !canDoAction(acHurt) || !canHurt() || immobilized || petrified)
	{
		return;
	}
	destGE.reset();

	if (isWalking() || isRunning())
	{
		resumingMove = true;
		previousMoveAction = nowAction;
		savedDirection = direction;
		hurtBeginStepTime = getTime();
		savedStepState = stepState;
		savedReservedPosition = actionManager->getReservedPosition();
	}

	direction = getDirection(dest);
	actionManager->changeAction(acHurt);
}

bool Player::canHurt()
{
	if (isJumping() && (jumpState == jsJumping || (jumpState == jsDown && gm->map->haveTraps(position))))
	{
		return false;
	}
	else if ((isWalking() || isRunning()) && stepState == ssIn && gm->map->haveTraps(position))
	{
		return false;
	}
	return true;
}

void Player::suppressTrapAtScriptPosition()
{
	cancelPendingScriptPositionTrap();
	scriptPositionTrapSuppressed = true;
	scriptTrapPosition = position;
	scriptTrapMapName = gm->global.data.mapName;
}

void Player::scheduleTrapCheckAtScriptPosition()
{
	scriptPositionTrapSuppressed = false;
	scriptPositionTrapCheckPending = true;
	scriptTrapPosition = position;
	scriptTrapMapName = gm->global.data.mapName;
}

bool Player::hasPendingScriptPositionTrap() const
{
	return scriptPositionTrapCheckPending;
}

void Player::cancelPendingScriptPositionTrap()
{
	scriptPositionTrapCheckPending = false;
}

void Player::checkPendingScriptPositionTrap()
{
	if (!scriptPositionTrapCheckPending)
	{
		return;
	}
	// A later move or map change supersedes a placement before its update.
	cancelPendingScriptPositionTrap();
	if (gm == nullptr || gm->map == nullptr || gm->map->data == nullptr
		|| life <= 0 || isDying()
		|| !isStanding() || position != scriptTrapPosition
		|| gm->global.data.mapName != scriptTrapMapName)
	{
		return;
	}
	checkTrap();
}

void Player::checkTrap()
{
	cancelPendingScriptPositionTrap();
	if (scriptPositionTrapSuppressed)
	{
		if (scriptTrapPosition == position && scriptTrapMapName == gm->global.data.mapName)
		{
			return;
		}
		scriptPositionTrapSuppressed = false;
		scriptTrapMapName.clear();
	}
	if (gm->map->haveTraps(position))
	{
		gm->runTrapScript(gm->map->getTrapIndex(position));
	}
}

void Player::partnerAvoidBlockingPlayer(Point dest)
{
	bool isBlocking = false;
	auto partnerList = gm->partnerManager.findPartnersFromNPCManager();
	for (auto& partner: partnerList)
	{
		if (partner->isStanding())
		{
			const bool wasBlockingPlayer = partner->isPartnerBlockingPlayer;
			partner->isPartnerBlockingPlayer = true;
			if (partner->canDoAction(acRun))
			{
				partner->beginRun(dest);
			}
			else
			{
				partner->beginWalk(dest);
			}
			if (!partner->isStanding())
			{
				isBlocking = true;
			}
			else
			{
				partner->isPartnerBlockingPlayer = wasBlockingPlayer;
			}
		}
	}
	if (isBlocking)
	{
		gm->partnerManager.setPartnersIsBlockingPlayer(true);
	}

}

void Player::limitAttribute()
{
	life = std::clamp(life, 0, std::max(0, info.lifeMax));
	thew = std::clamp(thew, 0, std::max(0, info.thewMax));
	mana = std::clamp(mana, 0, std::max(0, info.manaMax));
}

void Player::loadLevel(const std::string& fileName, std::optional<int> characterIndex)
{
	openingGrowthBase.reset();
	levelList.clear();
	std::string iniName = LEVEL_FOLDER + fileName;
	std::unique_ptr<char[]> s;
	int len = File::readFile(iniName, s);
	kind = nkPlayer;
	if (s == nullptr || len <= 0)
	{
		return;
	}

	INIReader ini(s);
	if (ini.ParseError() != 0)
	{
		return;
	}
	int levelCount = 0;
	if (!NPCPersistence::readLevelCount(ini, levelCount))
	{
		GameLog::write("Player: invalid level count in %s\n", iniName.c_str());
		return;
	}

	levelList.resize(static_cast<size_t>(levelCount));
	for (size_t i = 0; i < levelList.size(); i++)
	{
		levelList[i] = readPlayerLevelInfo(ini, convert::formatString("Level%d", i + 1));
	}
	if (level > 0 && level <= levelCount)
	{
		loadOpeningGrowthBase(fileName, characterIndex.value_or(gm != nullptr ? gm->global.data.characterIndex : -1));
	}
}

bool Player::doSpecialAttack(Point dest, std::shared_ptr<GameElement> target)
{
	int practiceIndex = gm->magicManager.practiceIndex();
	if (!gm->magicManager.magicListExists(practiceIndex))
	{
		return doAttack(dest, target, attackReleaseMode);
	}
	auto practiceMagic = gm->magicManager.magicList[practiceIndex].magic;
	const auto& linked = practiceMagic->getLinkedLevel(attackLevel);
	if (linked.specialMagic == nullptr)
	{
		return doAttack(dest, target, attackReleaseMode);
	}
	int launcher = 0;
	if (kind == nkPlayer)
	{
		launcher = lkSelf;
	}
	else
	{
		if (relation == nrFriendly)
		{
			launcher = lkFriend;
		}
		else if (relation == nrHostile)
		{
			launcher = lkEnemy;
		}
		else if (relation == nrNeutral)
		{
			launcher = lkNeutral;
		}
	}
	auto magic = resolveMagicReplacement(linked.specialMagic);
	Magic::addEffect(magic, std::dynamic_pointer_cast<NPC>(getMySharedPtr()), position, dest, attackLevel, attack, getEvade(), launcher, target);
	return true;
}

std::shared_ptr<Magic> Player::prepareSpecialAttackMagicForAction(Point dest, std::shared_ptr<GameElement> target)
{
	int practiceIndex = gm->magicManager.practiceIndex();
	if (!gm->magicManager.magicListExists(practiceIndex))
	{
		return nullptr;
	}
	auto practiceMagic = gm->magicManager.magicList[practiceIndex].magic;
	return resolveMagicReplacement(practiceMagic->getLinkedLevel(attackLevel).specialMagic);
}

bool Player::releasePreparedSpecialAttackMagic(Point dest, std::shared_ptr<GameElement> target)
{
	if (!hasPreparedAttackMagic || preparedAttackMagic == nullptr)
	{
		return false;
	}

	auto magic = preparedAttackMagic;
	clearPreparedAttackMagic();
	int launcher = 0;
	if (kind == nkPlayer)
	{
		launcher = lkSelf;
	}
	else
	{
		if (relation == nrFriendly)
		{
			launcher = lkFriend;
		}
		else if (relation == nrHostile)
		{
			launcher = lkEnemy;
		}
		else if (relation == nrNeutral)
		{
			launcher = lkNeutral;
		}
	}
	Magic::addEffect(magic, std::dynamic_pointer_cast<NPC>(getMySharedPtr()), position, dest, attackLevel, attack, getEvade(), launcher, target);
	return true;
}

void Player::drawAlpha(
	Point cenTile,
	Point cenScreen,
	PointEx coffset,
	uint32_t colorStyle)
{
	if (scriptHidden)
	{
		return;
	}

	Point tile = position;
	Point pos = Map::getTilePosition(tile, cenTile, cenScreen, coffset);
	PointEx drawOffset = getDrawOffset();
	int offsetX, offsetY;
	_shared_image image = getActionImage(&offsetX, &offsetY);
	ColorStyle::drawImage(
		engine,
		image,
		pos.x + (int)round(drawOffset.x) - offsetX,
		pos.y + (int)round(drawOffset.y) - offsetY,
		colorStyle,
		128);
}

void Player::draw(Point cenTile, Point cenScreen, PointEx coffset, uint32_t colorStyle)
{
	if (scriptHidden)
	{
		return;
	}

	Point tile = position;
	Point pos = Map::getTilePosition(tile, cenTile, cenScreen, coffset);
	PointEx drawOffset = getDrawOffset();
	int offsetX, offsetY;
	_shared_image image = getActionShadow(&offsetX, &offsetY);
	engine->drawImage(image, pos.x + (int)round(drawOffset.x) - offsetX, pos.y + (int)round(drawOffset.y) - offsetY);
	image = getActionImage(&offsetX, &offsetY);
	ColorStyle::drawImage(engine, image, pos.x + (int)round(drawOffset.x) - offsetX, pos.y + (int)round(drawOffset.y) - offsetY, colorStyle);
	drawChangeMagicHitVisuals(pos, drawOffset);
	
}

void Player::handleDeath()
{
	beginDie();
}

void Player::beginDie()
{
	if (deathTransitionInProgress || nowAction == acDeath || nowAction == acHide)
	{
		return;
	}
	if (!canDoAction(acDeath))
	{
		return;
	}
	deathTransitionInProgress = true;
	cancelPendingScriptPositionTrap();
	if (deathScript != "")
	{
		result |= erRunDeathScript;
	}

	if (shieldLife > 0)
	{
		shieldLife = 0;
		if (auto shield = shieldEffect.lock())
		{
			if (!shield->vanishing)
			{
				shield->vanishing = true;
				shield->beginExplode(shield->position);
			}
		}
		shieldEffect.reset();
	}
	for (auto it = shieldEffects.begin(); it != shieldEffects.end(); ++it)
	{
		if (auto shield = it->lock())
		{
			if (!shield->vanishing)
			{
				shield->vanishing = true;
				shield->beginExplode(shield->position);
			}
		}
	}
	shieldEffects.clear();

	const auto currentAction = actionManager->getCurrentAction();
	if (currentAction == nullptr || currentAction->canTransitionTo(acDeath))
	{
		triggerMagicWhenDeath();
	}
	actionManager->changeAction(acDeath);
	if (isDying())
	{
		cancelExternalDisplacement();
	}
	deathTransitionInProgress = false;
}

bool Player::load(int index, std::string* failureReason)
{
	std::string fName =
		SaveFileManager::CurrentPath() + PLAYER_INI_NAME;
	std::string displayName = PLAYER_INI_NAME;
	if (index >= 0)
	{
		fName += convert::formatString("%d", index);
		displayName += convert::formatString("%d", index);
	}
	fName += PLAYER_INI_EXT;
	displayName += PLAYER_INI_EXT;
	if (!loadFromFile(fName, displayName, index, failureReason)) return false;
	attributePoints.load(index);
	return true;
}

bool Player::loadInitialTemplate(
	int index,
	std::string* failureReason)
{
	std::string fileName = PLAYER_INI_NAME;
	if (index >= 0)
	{
		fileName += convert::formatString("%d", index);
	}
	fileName += PLAYER_INI_EXT;
	if (!loadFromFile(
		std::string(INI_SAVE_FOLDER) + fileName,
		fileName,
		index,
		failureReason)) return false;
	attributePoints.load(index, true);
	return true;
}

bool Player::loadFromFile(
	const std::string& fileName,
	const std::string& displayName,
	int characterIndex,
	std::string* failureReason)
{
	if (failureReason != nullptr)
	{
		failureReason->clear();
	}

	std::unique_ptr<char[]> data;
	int length = 0;
	if (!File::readFile(fileName, data, length))
	{
		if (failureReason != nullptr)
		{
			*failureReason = u8"玩家数据文件不存在或无法读取：" + displayName;
		}
		GameLog::write("Player: player save is missing or unreadable %s\n", fileName.c_str());
		return false;
	}
	if (length <= 0 || data == nullptr)
	{
		if (failureReason != nullptr)
		{
			*failureReason = u8"玩家数据文件为空：" + displayName;
		}
		GameLog::write("Player: player save is empty %s\n", fileName.c_str());
		return false;
	}
	INIReader ini(data);
	if (ini.ParseError() != 0)
	{
		if (failureReason != nullptr)
		{
			*failureReason = u8"玩家数据格式错误：" + displayName;
		}
		GameLog::write("Player: invalid player save %s\n", fileName.c_str());
		return false;
	}
	if (!ini.HasSection("Init"))
	{
		if (failureReason != nullptr)
		{
			*failureReason = u8"玩家数据缺少 [Init]：" + displayName;
		}
		GameLog::write("Player: player save has no Init section %s\n", fileName.c_str());
		return false;
	}

	cancelScriptMovement();
	cancelPlannedMovement();
	cancelExternalDisplacement();
	removeFromDataMap();
	freeResource();

	std::string section = "Init";
	initFromIni(&ini, section);
	miniGameResult = 0;
	skillPoints = static_cast<int>(std::clamp<long>(ini.GetInteger(section, "SkillPoint", 0), 0, INT_MAX));

	magic = ini.GetInteger(section, "Magic", 0);
	setMoney(ini.GetInteger(section, "Money", 0));
	setRage(gm != nullptr && gm->global.feature.rageSystem
		? ini.GetInteger(section, "Rage", 0)
		: 0);
	std::string canRunValue = ini.Get(section, "CanRun", "");
	if (!canRunValue.empty())
	{
		canRun = ini.GetBoolean(section, "CanRun", true);
	}
	else
	{
		setRunDisabled(ini.GetBoolean(section, "IsRunDisabled", false));
	}
	std::string canJumpValue = ini.Get(section, "CanJump", "");
	if (!canJumpValue.empty())
	{
		canJump = ini.GetBoolean(section, "CanJump", true);
	}
	else
	{
		setJumpDisabled(ini.GetBoolean(section, "IsJumpDisabled", false));
	}
	std::string canFightValue = ini.Get(section, "CanFight", "");
	if (!canFightValue.empty())
	{
		canFight = ini.GetBoolean(section, "CanFight", true);
	}
	else
	{
		setFightDisabled(ini.GetBoolean(section, "IsFightDisabled", false));
	}
	canUseMana = ini.GetBoolean(section, "CanUseMana", true);
	walkIsRun = (int)ini.GetInteger(section, "WalkIsRun", 0);
	fightState.set(ini.GetInteger(section, "Fight", 0) == 1);
	levelIni = ini.Get(section, "LevelIni", "");
	openingGrowthLevel = ini.GetInteger(section, "OpeningGrowthLevel", -1);

	loadLevel(levelIni, characterIndex);
	// loadCurrentGame() resets the game clock before reusing this Player. If the
	// player was already standing, changeAction() would keep the old action
	// begin time and unsigned elapsed-time calculations could jump through idle
	// frames until the player moved. A load commit always starts a fresh stand.
	actionManager->restartActionIgnoringTransitions(acStand);
	if (gm && gm->map && gm->player.get() == this) gm->map->spatialIndex.registerNPC(gm->player);
	addToDataMap();
	return true;
}

bool Player::save(int index)
{
	INIReader ini;
	std::string section = "Init";

	saveToIni(&ini, section);
	const Point savedPosition = positionForWorldSave();
	ini.SetInteger(section, "MapX", savedPosition.x);
	ini.SetInteger(section, "MapY", savedPosition.y);

	ini.SetInteger(section, "Magic", magic);
	if (skillPoints != 0 || (gm != nullptr && gm->global.skillPointsEnabled))
	{
		ini.SetInteger(section, "SkillPoint", std::max(0, skillPoints));
	}
	ini.SetInteger(section, "Money", money);
	if (gm != nullptr && gm->global.feature.rageSystem)
	{
		ini.SetInteger(section, "Rage", rage);
	}
	ini.SetBoolean(section, "CanRun", canRun);
	ini.SetBoolean(section, "CanJump", canJump);
	ini.SetBoolean(section, "CanFight", canFight);
	ini.SetBoolean(section, "CanUseMana", canUseMana);
	ini.SetInteger(section, "WalkIsRun", walkIsRun);
	ini.SetInteger(section, "Fight", fightState.get() ? 1 : 0);
	ini.Set(section, "LevelIni", levelIni);
	const auto& manifest = ResourceManager::instance().getActiveManifest();
	if (openingGrowthLevel >= 0 && !manifest.openingGrowthLevelFile.empty()
		&& index == manifest.openingGrowthPlayerIndex && level == manifest.openingGrowthLevel)
	{
		ini.SetInteger(section, "OpeningGrowthLevel", openingGrowthLevel);
	}

	std::string fName = PLAYER_INI_NAME;
    if (index >= 0)
    {
        fName += convert::formatString("%d", index);
    }
    fName += PLAYER_INI_EXT;
	bool saved = ini.saveToFile(SaveFileManager::CurrentPath() + fName);
	if (saved && (attributePoints.hasProgress() || (gm != nullptr && gm->global.attributePointRules.enabled)))
	{
		saved = attributePoints.save(index);
	}
    
    SaveFileManager::AppendFile(fName);
	return saved;
}
