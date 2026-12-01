#include "../File/File.h"
#include "../File/INIReader.h"
#include "../Game/Config/Config.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/GameManager/SaveFileManager.h"
#include "../Game/Data/SaveVersionCompatibility.h"
#include "../Image/IMP.h"
#include "../JxqyEngineVersion.h"
#include "../Resource/ResourceManager.h"
#include "TestTemporaryDirectory.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace
{
class TestNPC : public NPC
{
public:
	void tick(UTime milliseconds)
	{
		frameTime = milliseconds;
		setTime(getTime() + milliseconds);
		onUpdate();
	}
};

bool check(bool condition, const char* message)
{
	if (!condition) std::cerr << "FAILED: " << message << '\n';
	return condition;
}

bool write(const std::filesystem::path& path, const std::string& content)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream output(path, std::ios::binary);
	output << content;
	return output.good();
}

bool writeSave(const std::string& fileName, const std::string& content)
{
	return File::writeFileChecked(SaveFileManager::CurrentPath() + fileName,
		content.data(), static_cast<int>(content.size()));
}

std::shared_ptr<NPC> addPartner(GameManager& game, const std::string& name)
{
	auto partner = std::make_shared<NPC>();
	partner->npcName = name;
	partner->kind = nkPartner;
	partner->relation = nrFriendly;
	partner->life = partner->lifeMax = 100;
	partner->thew = partner->thewMax = 100;
	partner->mana = partner->manaMax = 100;
	partner->level = 1;
	partner->levelUpExp = 100;
	partner->npcLevelList.resize(3);
	for (int i = 0; i < 3; ++i)
	{
		partner->npcLevelList[i].lifeMax = 100 + i * 20;
		partner->npcLevelList[i].thewMax = 100 + i * 10;
		partner->npcLevelList[i].manaMax = 100 + i * 10;
		partner->npcLevelList[i].attack = 10 + i * 5;
		partner->npcLevelList[i].levelUpExp = (i + 1) * 100;
	}
	game.npcManager->addNPC(partner);
	return partner;
}

bool checkLearnedPartnerMagic(GameManager& game, const std::filesystem::path& root)
{
	const bool restoreAttributes = game.global.feature.partnerCharacterSystem;
	const bool nativeProtocol = game.global.feature.nativeNpcAttackAtAnimationEnd;
	game.global.feature.partnerCharacterSystem = true;
	game.global.feature.nativeNpcAttackAtAnimationEnd = true;
	bool ok = writeSave("player1.ini", "[Init]\nName=Registered\nLevel=1\nLifeMax=100\n")
		&& writeSave("goods1.ini", "[Head]\nCount=0\n");
	MagicManager saved;
	for (int index = 1; index <= 5; ++index)
	{
		const std::string file = "learned-" + std::to_string(index) + ".ini";
		ok = write(root / "ini/magic" / file, "[Init]\nName=" + file
			+ "\nMoveKind=2\nSpeed=20\nLifeFrame=100\nAttackRadius=8\n[Level3]\nAttackRadius=12\n") && ok;
		saved.addPrimaryMagic(file, false, false);
	}
	saved.setPrimaryMagicLevel("learned-5.ini", 3);
	saved.exchange(saved.storeBegin(), saved.bottomBegin());
	saved.exchange(saved.storeBegin() + 1, saved.practiceIndex());
	ok = check(saved.save(1), "save a character's learned skills in list, shortcut and practice slots") && ok;
	auto partner = addPartner(game, "Registered");
	partner->attackLevel = 1;
	partner->setPosition({ 30, 30 });
	partner->rebuildAttackOptions();
	ok = check(partner->getPartnerMagicList().size() == 5 && partner->attackOptions.size() == 5
		&& !partner->usesNativeAttackProtocol(), "all learned skills join partner AI independently of their saved slots") && ok;
	auto enemy = std::make_shared<NPC>();
	enemy->kind = nkBattle;
	enemy->relation = nrHostile;
	enemy->life = enemy->lifeMax = 100;
	enemy->setPosition({ 30, 32 });
	game.npcManager->addNPC(enemy);
	for (const auto& option : partner->attackOptions)
	{
		const int expectedLevel = option.magic->iniName == "learned-5.ini" ? 3 : 1;
		ok = check(option.learnedLevel == expectedLevel
			&& partner->canMagicHitTarget(option, partner->getPosition(), enemy->getPosition(), 1),
			"each learned attack is eligible at its own level") && ok;
		partner->prepareImmediateAttackPlan(enemy, option, enemy->getPosition());
		game.effectManager->clearEffect();
		partner->prepareAttackMagicForAction(enemy->getPosition(), enemy, armCombatTarget);
		ok = check(partner->releasePreparedAttackMagic(enemy->getPosition(), enemy)
			&& !game.effectManager->effectList.empty()
			&& game.effectManager->effectList.back()->level == expectedLevel,
			"prepared partner attacks release the selected learned skill at its learned level") && ok;
	}
	const std::string command = "setnpcmagiclevel('Registered','learned-5.ini',2)";
	auto commandBytes = std::make_unique<char[]>(command.size());
	std::copy(command.begin(), command.end(), commandBytes.get());
	ok = check(game.script.runScript(commandBytes, static_cast<int>(command.size())) == LUA_OK,
		"execute the three-argument script skill-level command") && ok;
	ok = check(partner->getPartnerMagicList().size() == 5
		&& std::any_of(partner->attackOptions.begin(), partner->attackOptions.end(), [](const NPCAttackOption& option)
			{ return option.magic->iniName == "learned-5.ini" && option.learnedLevel == 2; })
		&& partner->attackLevel == 1 && partner->flyIni.empty(),
		"named skill level updates refresh the partner without replacing its basic attack or other levels") && ok;
	game.scriptAPI.addOneMagic("Registered", "summon-attack.ini");
	ok = check(partner->getPartnerMagicList().size() == 6 && saved.load(1)
		&& saved.findPrimaryMagic("learned-5.ini")->level == 2
		&& saved.findPrimaryMagic("summon-attack.ini") != nullptr
		&& game.magicManager.findPrimaryMagic("learned-5.ini") == nullptr,
		"script learning immediately updates the partner and its own persistent record") && ok;
	partner->flyIni = "summon-attack.ini";
	partner->npcMagic = game.magicManager.loadAttackMagic(partner->flyIni);
	partner->rebuildAttackOptions();
	ok = check(!partner->usesNativeAttackProtocol() && partner->attackOptions.size() == 6,
		"a configured native basic attack does not bypass learned skills or duplicate the same magic") && ok;
	auto ordinary = std::make_shared<NPC>();
	ordinary->npcMagic = partner->npcMagic;
	ok = check(ordinary->usesNativeAttackProtocol(), "ordinary NPCs retain the native release-frame attack protocol") && ok;
	saved.findPrimaryMagic("learned-5.ini")->exp = 123;
	ok = check(saved.save(1) && partner->setKindAndRelation(nkPartner, nrNeutral),
		"switch a registered partner with saved skill progress to neutral") && ok;
	const auto& neutralMagic = partner->getPartnerMagicList();
	ok = check(neutralMagic.size() == 6
		&& std::any_of(neutralMagic.begin(), neutralMagic.end(), [](const MagicInfo& info)
			{ return info.iniFile == "learned-5.ini" && info.level == 2 && info.exp == 123; }),
		"neutral viewing retains every learned skill, its level and experience") && ok;
	ok = check(partner->attackOptions.size() == 1 && partner->attackOptions[0].learnedLevel == 0
		&& partner->attackOptions[0].magic->iniName == partner->flyIni && partner->usesNativeAttackProtocol(),
		"neutral viewing preserves the configured basic attack and its release-frame protocol") && ok;
	partner->applyTemporaryOppositeRelation(5000);
	ok = check(partner->relation == nrHostile && partner->usesNativeAttackProtocol()
		&& partner->attackOptions.size() == 1,
		"temporary relation changes retain the neutral partner's cached attack timing") && ok;
	partner->clearTemporaryOppositeRelation();
	INIReader neutralSnapshot;
	partner->saveToIni(&neutralSnapshot, "NPC000");
	auto loadedNeutral = std::make_shared<NPC>();
	loadedNeutral->initFromIni(&neutralSnapshot, "NPC000");
	const auto& loadedMagic = loadedNeutral->getPartnerMagicList();
	ok = check(loadedNeutral->relation == nrNeutral && loadedMagic.size() == 6
		&& std::any_of(loadedMagic.begin(), loadedMagic.end(), [](const MagicInfo& info)
			{ return info.iniFile == "learned-5.ini" && info.level == 2 && info.exp == 123; })
		&& loadedNeutral->attackOptions.size() == 1 && loadedNeutral->usesNativeAttackProtocol(),
		"loading a neutral partner retains displayed progress and its original combat options") && ok;
	game.scriptAPI.addOneMagic("Registered", "learned-5.ini");
	ok = check(partner->getPartnerMagicList().size() == 6 && partner->usesNativeAttackProtocol(),
		"script refresh of an existing neutral skill retains its list and attack timing") && ok;
	ok = check(partner->setKindAndRelation(nkPartner, nrFriendly)
		&& partner->getPartnerMagicList().size() == 6 && partner->attackOptions.size() == 6
		&& !partner->usesNativeAttackProtocol(),
		"returning to friendly restores the existing learned-skill combat choices") && ok;
	partner->applyTemporaryOppositeRelation(5000);
	ok = check(partner->relation == nrHostile && !partner->usesNativeAttackProtocol()
		&& partner->attackOptions.size() == 6,
		"temporary relation changes retain the friendly partner's cached learned-skill timing") && ok;
	partner->clearTemporaryOppositeRelation();
	ok = check(saved.load(1) && saved.findPrimaryMagic("learned-5.ini")->level == 2
		&& saved.findPrimaryMagic("learned-5.ini")->exp == 123,
		"viewing, loading and relation changes leave the saved skill progress intact") && ok;
	for (const int originalRelation : { nrFriendly, nrNeutral, nrHostile })
	{
		for (int trigger : { 0, 1 })
		{
			for (int exitMode : { 0, 1, 2 })
			{
				partner->relation = originalRelation;
				partner->rebuildAttackOptions();
				partner->applyTemporaryOppositeRelation(1000);
				if (trigger == 0) partner->updateEquipmentAttributes(false);
				else game.scriptAPI.addOneMagic("Registered", "learned-5.ini");
				const int temporaryRelation = originalRelation == nrHostile ? nrFriendly : nrHostile;
				ok = check(partner->relation == temporaryRelation
					&& partner->attackOptions.size() == (temporaryRelation == nrFriendly ? 6 : 1),
					"equipment and script refresh use the temporary relation's existing combat policy") && ok;
				if (exitMode == 0)
				{
					partner->updateMagicRuntimeStateTimers(999);
					ok = check(partner->relation == temporaryRelation,
						"opposite relation remains active before its expiry") && ok;
					partner->updateMagicRuntimeStateTimers(1);
				}
				else if (exitMode == 1) partner->clearTemporaryOppositeRelation();
				else partner->applyTemporaryOppositeRelation(1000);
				ok = check(partner->relation == originalRelation && partner->changeToOppositeMilliseconds == 0
					&& partner->attackOptions.size() == (originalRelation == nrFriendly ? 6 : 1)
					&& partner->usesNativeAttackProtocol() == (originalRelation != nrFriendly),
					"every opposite-relation exit restores the original learned combat choices and timing") && ok;
				const auto& restoredMagic = partner->getPartnerMagicList();
				ok = check(originalRelation == nrHostile ? restoredMagic.empty()
					: restoredMagic.size() == 6 && std::any_of(restoredMagic.begin(), restoredMagic.end(), [](const MagicInfo& info)
						{ return info.iniFile == "learned-5.ini" && info.level == 2 && info.exp == 123; }),
					"relation restoration retains learned progress and neutral display permissions") && ok;
			}
		}
	}
	partner->relation = nrFriendly;
	partner->rebuildAttackOptions();
	partner->prepareImmediateAttackPlan(enemy, partner->attackOptions.front(), enemy->getPosition());
	const bool planWasActive = partner->actionPlan.isActive();
	partner->clearTemporaryOppositeRelation();
	ok = check(planWasActive && partner->actionPlan.isActive(),
		"clearing an inactive opposite relation leaves the current combat plan intact") && ok;
	ok = check(saved.load(1) && saved.findPrimaryMagic("learned-5.ini")->level == 2
		&& saved.findPrimaryMagic("learned-5.ini")->exp == 123,
		"opposite-relation restoration does not write or reset learned skill progress") && ok;
	partner->flyIni.clear();
	partner->npcMagic.reset();
	partner->rebuildAttackOptions();
	INIReader snapshot;
	partner->saveToIni(&snapshot, "NPC000");
	auto loadedPartner = std::make_shared<NPC>();
	loadedPartner->initFromIni(&snapshot, "NPC000");
	ok = check(loadedPartner->getPartnerMagicList().size() == 6
		&& std::any_of(loadedPartner->attackOptions.begin(), loadedPartner->attackOptions.end(), [](const NPCAttackOption& option)
			{ return option.magic->iniName == "learned-5.ini" && option.learnedLevel == 2; }),
		"loading a saved partner restores its learned skills and individual levels") && ok;
	partner->kind = nkBattle;
	partner->reloadPartnerMagic();
	ok = check(partner->getPartnerMagicList().empty() && partner->attackOptions.empty(),
		"a same-name ordinary NPC does not acquire player-character skills") && ok;
	partner->kind = nkPartner;
	partner->reloadPartnerMagic();
	ok = check(partner->getPartnerMagicList().size() == 6, "returning partners reload their saved learned skills") && ok;
	game.global.data.characterIndex = 1;
	partner->reloadPartnerMagic();
	ok = check(partner->getPartnerMagicList().empty(), "the active player record cannot also be used as a partner record") && ok;
	game.global.data.characterIndex = 0;
	game.npcManager->freeResource();
	game.effectManager->clearEffect();
	ok = writeSave("magic1.ini", "[Head]\nCount=0\n") && ok;
	game.global.feature.partnerCharacterSystem = restoreAttributes;
	game.global.feature.nativeNpcAttackAtAnimationEnd = nativeProtocol;
	return ok;
}

bool checkPartnerFollowWithDisabledAI(GameManager& game)
{
	const Point originalPlayerPosition = game.player->getPosition();
	game.player->setPosition({ 20, 10 });
	game.global.data.NPCAI = false;
	auto partner = addPartner(game, "AI follow partner");
	partner->setPosition({ 10, 10 });
	NPCActionRes movement;
	movement.imagePackage = std::make_shared<IMPImage>();
	movement.imagePackage->directions = 8;
	movement.imagePackage->interval = 100;
	movement.imagePackage->frame.resize(16);
	partner->res.stand = partner->res.walk = partner->res.run = movement;
	partner->setTime(1000);
	partner->beginStand();
	partner->nextFollowCheckTime = 1;
	auto enemy = std::make_shared<NPC>();
	enemy->kind = nkBattle;
	enemy->relation = nrHostile;
	enemy->npcName = "AI follow target";
	enemy->life = 100;
	enemy->setPosition({ 10, 12 });
	game.npcManager->addNPC(enemy);
	partner->currentCombatTarget = enemy;
	partner->lastCombatTarget = enemy;
	partner->lastKnownCombatTarget = enemy;
	partner->hasLastKnownCombatTargetPosition = true;
	partner->actionPlan.state = npsApproaching;
	partner->actionPlan.planTarget = enemy;
	partner->destGE = enemy;
	partner->actionManager->update(1);
	bool ok = check(!partner->isAIEnabled() && partner->isFollower()
		&& (partner->isWalking() || partner->isRunning()),
		"global AI disable preserves the partner's actual owner-follow movement");
	ok = check(partner->currentCombatTarget.expired() && partner->lastCombatTarget.expired()
		&& partner->lastKnownCombatTarget.expired() && !partner->actionPlan.isActive()
		&& partner->destGE.expired(),
		"disabled combat memory and destination cannot block partner following") && ok;
	partner->currentCombatTarget = enemy;
	partner->actionPlan.state = npsApproaching;
	partner->actionPlan.planTarget = enemy;
	const UTime stepTime = partner->stepLastTime * 2;
	partner->setTime(partner->getTime() + stepTime);
	partner->actionManager->update(stepTime);
	ok = check(partner->currentCombatTarget.expired() && !partner->actionPlan.isActive()
		&& !partner->stepList.empty()
		&& game.map->calDistance(partner->stepList.back(), game.player->getPosition())
			<= game.global.getPartnerFollowRadius(),
		"moving partners discard combat work and keep following with global AI disabled") && ok;
	if (!partner->stepList.empty())
	{
		const Point issuedDestination = partner->stepList.back();
		partner->setAIDisabled(true);
		game.player->setPosition({ 26, 18 });
		for (int step = 0; step < 32 && (partner->isWalking() || partner->isRunning()); ++step)
		{
			const UTime elapsed = partner->stepLastTime * 2;
			partner->setTime(partner->getTime() + elapsed);
			partner->actionManager->update(elapsed);
		}
		ok = check(partner->isStanding() && partner->getPosition() == issuedDestination,
			"local AI disable completes the issued follow path without replanning toward the moving owner") && ok;
		game.player->setPosition({ 20, 10 });
	}
	partner->stopMovement();
	partner->setPosition({ 10, 10 });
	partner->setAIDisabled(true);
	partner->nextFollowCheckTime = 1;
	partner->actionManager->update(1);
	ok = check(!partner->isFollowAIEnabled() && partner->isStanding(),
		"per-character AI disable prevents partner follow decisions") && ok;

	for (const bool localDisabled : { false, true })
	{
		partner->setAIDisabled(localDisabled);
		partner->haveAsyncDest = true;
		partner->gotoExDest = { 10, 18 };
		partner->beginWalk(partner->gotoExDest);
		ok = check(!partner->isFollowAIEnabled() && partner->isWalking(),
			"explicit asynchronous script movement bypasses both AI switches") && ok;
		for (int step = 0; step < 32 && partner->isWalking(); ++step)
		{
			const UTime elapsed = partner->stepLastTime * 2;
			partner->setTime(partner->getTime() + elapsed);
			partner->actionManager->update(elapsed);
		}
		ok = check(partner->getPosition() == partner->gotoExDest && partner->isStanding(),
			"partner following cannot replace the script's explicit destination") && ok;
		partner->haveAsyncDest = false;
		partner->setPosition({ 10, 10 });
	}
	partner->setAIDisabled(false);
	partner->destinationMapPosition = { 40, 40 };
	partner->fixedPathTilePositions = { { 10, 10 }, { 10, 18 } };
	partner->nextFollowCheckTime = 1;
	partner->actionManager->update(1);
	ok = check(partner->isFollowAIEnabled() && (partner->isWalking() || partner->isRunning())
		&& !partner->stepList.empty()
		&& game.map->calDistance(partner->stepList.back(), game.player->getPosition())
			<= game.global.getPartnerFollowRadius(),
		"stored destination and fixed-path settings preserve existing owner-follow priority") && ok;
	partner->stopMovement();
	partner->setPosition({ 10, 10 });
	partner->destinationMapPosition = { 0, 0 };
	partner->fixedPathTilePositions.clear();
	enemy->relation = nrFriendly;
	for (const int kind : { nkNormal, nkBattle })
	{
		partner->kind = kind;
		partner->relation = nrHostile;
		partner->followNPC = enemy->npcName;
		game.global.data.NPCAI = true;
		ok = check(partner->isFollower(), "AI follow gate has a real named target") && ok;
		game.global.data.NPCAI = false;
		partner->nextFollowCheckTime = 1;
		partner->actionManager->update(1);
		ok = check(!partner->isFollowAIEnabled() && partner->isStanding(),
			"global AI disable still blocks ordinary FollowNPC and enemy pursuit") && ok;
	}
	partner->kind = nkPartner;
	partner->relation = nrFriendly;
	partner->followNPC.clear();
	partner->setPosition({ 1, 1 });
	game.inEvent = true;
	ok = check(!partner->tryRegroupWithPlayer(), "AI-disabled regroup still respects script events") && ok;
	game.inEvent = false;
	partner->haveAsyncDest = true;
	ok = check(!partner->tryRegroupWithPlayer(), "regroup cannot replace asynchronous script movement") && ok;
	partner->haveAsyncDest = false;
	partner->fixedPathTilePositions = { { 1, 1 }, { 2, 2 } };
	ok = check(!partner->tryRegroupWithPlayer(), "regroup cannot replace a fixed path") && ok;
	partner->fixedPathTilePositions.clear();
	partner->setAIDisabled(true);
	ok = check(!partner->tryRegroupWithPlayer(), "per-character AI disable also blocks distant regroup") && ok;
	partner->setAIDisabled(false);
	auto control = std::make_shared<Effect>();
	game.player->beginControlCharacter(partner, control);
	ok = check(!partner->isFollowAIEnabled() && !partner->tryRegroupWithPlayer(),
		"controlled characters never use autonomous partner follow or regroup") && ok;
	game.player->endControlCharacter();
	ok = check(partner->tryRegroupWithPlayer()
		&& game.map->calDistance(partner->getPosition(), game.player->getPosition()) <= 3,
		"global AI disable preserves distant partner regroup") && ok;
	game.npcManager->removeNPCOnlyFromList(partner);
	game.npcManager->removeNPCOnlyFromList(enemy);
	game.player->setPosition(originalPlayerPosition);
	game.global.data.NPCAI = true;
	return ok;
}

bool checkSummonAttackPersistence(GameManager& game, const std::shared_ptr<NPC>& shared,
	const std::shared_ptr<NPC>& partnerOwner, int award)
{
	bool ok = true;
	auto magic = std::make_shared<Magic>();
	magic->initFromIni("summon-attack.ini");
	if (!check(magic->loadSucceeded, "summon attack persistence fixture loads")) return false;
	for (int route = 0; route < 6; ++route)
	{
		game.effectManager->freeResource();
		auto owner = route < 2 ? std::static_pointer_cast<NPC>(game.player)
			: route < 4 ? partnerOwner : addPartner(game, "DepartedSummoner");
		auto ownership = std::make_shared<Effect>();
		ownership->user = owner;
		ownership->magic.npcFile = "summon.ini";
		ownership->magic.maxCount = 10;
		ok = check(ownership->beginSummon({ 10, 10 }), "summon before saving its lingering attack") && ok;
		auto summon = ownership->summonedNPC.lock();
		if (summon == nullptr) continue;
		auto projectile = std::make_shared<Effect>();
		projectile->level = 1;
		projectile->user = summon;
		projectile->initFromMagic(magic);
		projectile->launcherKind = lkFriend;
		projectile->damage = 10000;
		game.effectManager->addEffect(projectile);
		game.effectManager->addDelayedMagic(magic, summon, { 10, 10 }, { 12, 12 },
			1, lkFriend, nullptr, 500);
		if (route % 2 == 0)
		{
			summon->res.death.imagePackage = std::make_shared<IMPImage>();
			summon->res.death.imagePackage->directions = 8;
			summon->res.death.imagePackage->interval = 100;
			summon->res.death.imagePackage->frame.resize(8);
			summon->life = 0;
			summon->beginDie();
		}
		else ownership->clearSummonedNPC(true);
		game.npcManager->removeNPCOnlyFromList(summon);
		ownership.reset();
		if (route == 0)
		{
			const auto snapshot = game.effectManager->captureCasterSnapshot(owner);
			game.effectManager->replaceCasterReferences(owner, snapshot);
			ok = check(snapshot != nullptr && summon->getExperienceOwner() == snapshot
				&& projectile->user.lock() == summon,
				"character switching snapshots an owner referenced only through a summon") && ok;
		}
		if (route == 2)
		{
			const auto snapshot = game.effectManager->captureCasterSnapshot(summon);
			ok = check(snapshot != nullptr && snapshot->getExperienceOwner() == owner,
				"standalone caster snapshots retain summon experience ownership") && ok;
		}
		if (route >= 4)
		{
			owner->life = 0;
			game.npcManager->removeNPCOnlyFromList(owner);
		}
		const std::string ownerName = owner->npcName;
		std::weak_ptr<NPC> originalSummon = summon;
		std::weak_ptr<NPC> originalOwner = owner;
		ok = check(game.effectManager->save(), "save lingering summon projectile to disk") && ok;
		projectile.reset();
		summon.reset();
		owner.reset();
		ok = check(game.effectManager->load() && originalSummon.expired()
			&& (route < 4 || originalOwner.expired()), "reload replaces original summon and detached owner objects") && ok;
		// A second disk round trip must retain the restored ownership as well.
		ok = check(game.effectManager->save() && game.effectManager->load(), "resave restored summon ownership") && ok;
		if (!check(game.effectManager->effectList.size() == 1, "one lingering attack survives reload"))
		{
			ok = false;
			continue;
		}
		projectile = game.effectManager->effectList.front();
		auto caster = std::dynamic_pointer_cast<NPC>(projectile->user.lock());
		auto restoredOwner = caster != nullptr ? caster->getExperienceOwner() : nullptr;
		ok = check(caster != nullptr && caster->npcName == "Summon"
			&& caster->summonedByMagicEffect.expired() && restoredOwner != nullptr
			&& restoredOwner != caster && restoredOwner->npcName == ownerName
			&& game.effectManager->getPendingDelayedMagicUser(0) == caster,
			"projectile and delayed attack preserve their actual caster and separate experience owner") && ok;
		const int playerBefore = game.player->exp;
		const int sharedBefore = shared->exp;
		auto victim = std::make_shared<NPC>();
		victim->kind = nkBattle;
		victim->relation = nrHostile;
		victim->life = 1;
		victim->exp = 10;
		victim->directHurt(projectile);
		victim->awardDefeatedNpcExperience(projectile);
		ok = check(victim->life <= 0 && game.player->exp == playerBefore + award
			&& shared->exp == sharedBefore + award,
			"summon exits, save/reload, then projectile kills: player and shared partner gain experience once") && ok;
	}
	game.effectManager->freeResource();
	for (int invalid = 0; invalid < 4; ++invalid)
	{
		INIReader saved(SaveFileManager::CurrentPath() + EFFECT_INI);
		ok = check(saved.GetInteger("Head", "DetachedCasterCount", 0) == 2,
			"detached owner uses the existing deduplicated caster collection") && ok;
		if (invalid == 0)
		{
			saved.Remove("DetachedCaster001", "SummonExperienceOwnerReferenceKind");
			saved.Remove("DetachedCaster001", "SummonExperienceOwnerReferenceIndex");
		}
		else
		{
			saved.SetInteger("DetachedCaster001", "SummonExperienceOwnerReferenceIndex",
				invalid == 1 ? 0 : invalid == 2 ? 999 : 1);
			if (invalid == 3)
			{
				saved.SetInteger("DetachedCaster002", "SummonExperienceOwnerReferenceKind", 4);
				saved.SetInteger("DetachedCaster002", "SummonExperienceOwnerReferenceIndex", 0);
			}
		}
		game.effectManager->loadFromIni(saved);
		if (!check(game.effectManager->effectList.size() == 1, "legacy or malformed owner references keep the attack loadable"))
		{
			ok = false;
			continue;
		}
		auto caster = std::dynamic_pointer_cast<NPC>(game.effectManager->effectList.front()->user.lock());
		ok = check(caster != nullptr && caster->getExperienceOwner() != nullptr
			&& (invalid == 3 || caster->summonExperienceOwner == nullptr),
			"missing, self, out-of-range and cyclic owner references do not create owner cycles") && ok;
		std::weak_ptr<NPC> casterProbe = caster;
		std::weak_ptr<NPC> ownerProbe = caster != nullptr ? caster->summonExperienceOwner : nullptr;
		caster.reset();
		game.effectManager->freeResource();
		ok = check(casterProbe.expired() && ownerProbe.expired(), "loaded owner graph is released after its last attack") && ok;
	}
	return ok;
}
}

namespace
{
bool checkPartnerKillExperienceSource()
{
	auto& manifest = const_cast<ResourceManifest&>(ResourceManager::instance().getActiveManifest());
	const auto originalMode = manifest.defeatedNpcExperienceMode;
	const bool originallyDefined = manifest.defeatedNpcExperienceModeDefined;
	manifest.defeatedNpcExperienceModeDefined = true;
	GameManager game;
	game.player->level = 10;
	game.player->levelUpExp = 1000000;
	auto killer = addPartner(game, "Experience source");
	killer->level = 3;
	bool ok = true;
	for (const auto& [mode, expected] : {
		std::make_pair(DefeatedNpcExperienceMode::MoonShadowLevelDifference, 63),
		std::make_pair(DefeatedNpcExperienceMode::NewSwordLevelDifference, 64),
		std::make_pair(DefeatedNpcExperienceMode::LevelProductWithBonus, 50) })
	{
		manifest.defeatedNpcExperienceMode = mode;
		game.player->exp = 0;
		auto victim = std::make_shared<NPC>();
		victim->kind = nkBattle;
		victim->relation = nrHostile;
		victim->level = 5;
		victim->awardDefeatedNpcExperience(nullptr, killer);
		ok = check(game.player->exp == expected * Config::experienceMultiplier,
			"native formulas use the credited partner's level and legacy rewards use the hero's level") && ok;
	}
	manifest.defeatedNpcExperienceMode = originalMode;
	manifest.defeatedNpcExperienceModeDefined = originallyDefined;
	return ok;
}

bool checkRegisteredNeutralGrowth(const std::filesystem::path& root)
{
	bool ok = write(root / "ini/level/neutral-growth.ini",
		"[Head]\nLevels=4\n"
		"[Level1]\nLifeMax=100\nThewMax=80\nManaMax=60\nAttack=10\nLevelUpExp=100\n"
		"[Level2]\nLifeMax=140\nThewMax=100\nManaMax=90\nAttack=20\nLevelUpExp=200\n"
		"[Level3]\nLifeMax=180\nThewMax=120\nManaMax=110\nAttack=30\nLevelUpExp=300\n"
		"[Level4]\nLifeMax=200\nThewMax=140\nManaMax=130\nAttack=40\nLevelUpExp=0\n");
	auto& manifest = const_cast<ResourceManifest&>(ResourceManager::instance().getActiveManifest());
	const auto previousThreshold = manifest.levelUpThresholdMode;
	const bool previousThresholdDefined = manifest.levelUpThresholdModeDefined;
	for (const auto mode : { LevelUpThresholdMode::GreaterThan, LevelUpThresholdMode::GreaterThanOrEqual })
	{
		manifest.levelUpThresholdMode = mode;
		manifest.levelUpThresholdModeDefined = true;
		GameManager game;
		game.global.data.characterIndex = 0;
		game.global.feature.partnerCharacterSystem = true;
		game.player->levelUpExp = 0;
		ok = writeSave("player1.ini", "[Init]\nName=Registered\nLevel=1\nExp=10\nLevelUpExp=100\n"
			"LifeMax=100\nThewMax=80\nManaMax=60\nAttack=10\nLevelIni=neutral-growth.ini\nMoney=777\n") && ok;
		ok = writeSave("player2.ini", "[Init]\nName=Shared\nLevel=1\nLifeMax=100\n") && ok;
		ok = writeSave("goods1.ini", "[Head]\nCount=0\n") && ok;
		ok = writeSave("goods2.ini", "[Head]\nCount=0\n") && ok;
		ok = writeSave(GLOBAL_INI, std::string("[Save]\nEngineVersion=") + JxqyBuildVersion::EngineVersion + "\n") && ok;
		auto neutral = addPartner(game, "Registered");
		neutral->kind = nkNormal;
		neutral->relation = nrNeutral;
		neutral->level = 0;
		neutral->npcLevelList.clear();
		neutral->attack = 1;
		neutral->life = 10;
		neutral->thew = 11;
		neutral->mana = 12;
		ok = check(neutral->setKindAndRelation(nkPartner, nrNeutral)
			&& neutral->level == 1 && neutral->exp == 10 && neutral->levelUpExp == 100
			&& neutral->npcLevelList.size() == 4 && neutral->attack == 10
			&& neutral->life == 10 && neutral->thew == 11 && neutral->mana == 12,
			"registered neutral joining restores growth data without healing") && ok;
		auto friendly = addPartner(game, "Shared");
		friendly->exp = 10;
		auto ordinary = addPartner(game, "UnregisteredNeutral");
		ordinary->relation = nrNeutral;
		ordinary->canLevelUp = 1;
		auto ordinaryFriendly = addPartner(game, "UnregisteredFriendly");
		ordinaryFriendly->canLevelUp = 1;
		game.scriptAPI.addExp(90);
		const bool strict = mode == LevelUpThresholdMode::GreaterThan;
		ok = check(neutral->exp == 100 && friendly->exp == 100
			&& neutral->level == (strict ? 1 : 2) && game.player->levelUpExp == 0
			&& neutral->canLevelUp == 0 && ordinary->exp == 0 && ordinaryFriendly->exp == 0,
			"script experience shares once with registered partners at the existing threshold even when the hero is capped") && ok;
		if (strict) game.scriptAPI.addExp(1);
		ok = check(neutral->level == 2 && neutral->life == neutral->getLifeMax()
			&& neutral->thew == neutral->getThewMax() && neutral->mana == neutral->getManaMax(),
			"a registered neutral level-up refills resources") && ok;
		game.scriptAPI.addExp(150);
		const int grownExperience = strict ? 251 : 250;
		ok = check(neutral->level == 3 && neutral->exp == grownExperience && neutral->attack == 30
			&& !neutral->isLivingPartner(), "neutral growth retains cumulative experience without granting friendly mechanics") && ok;
		neutral->life = 31;
		neutral->thew = 32;
		neutral->mana = 33;
		neutral->updatePartnerRecovery(15000);
		ok = check(neutral->life == 31 && neutral->thew == 32 && neutral->mana == 33,
			"registered neutral growth does not enable passive recovery") && ok;
		for (int amount : { 0, -10 }) game.scriptAPI.addExp(amount);
		neutral->life = 0;
		game.scriptAPI.addExp(7);
		ok = check(neutral->exp == grownExperience && neutral->life == 0,
			"nonpositive rewards and dead partners do not receive shared experience") && ok;
		neutral->life = 31;
		neutral->isVisibleByVariable = false;
		game.scriptAPI.addExp(7);
		neutral->isVisibleByVariable = true;
		game.global.feature.partnerCharacterSystem = false;
		game.scriptAPI.addExp(7);
		neutral->addPartnerExperience(7);
		game.global.feature.partnerCharacterSystem = true;
		ok = check(neutral->exp == grownExperience, "hidden partners and disabled character restoration retain their experience permissions") && ok;
		ok = check(game.partnerManager.save(0), "neutral growth saves through the existing character and partner files") && ok;
		INIReader character(SaveFileManager::CurrentPath() + "player1.ini");
		ok = check(character.GetInteger("Init", "Level", 0) == 3
			&& character.GetInteger("Init", "Exp", 0) == grownExperience
			&& character.GetInteger("Init", "Attack", 0) == 30
			&& character.GetInteger("Init", "Money", 0) == 777,
			"neutral character snapshots retain growth and unrelated character fields") && ok;
		game.partnerManager.extractPartnerListFromNPCManager();
		game.partnerManager.transferPartnerListToNPCManager();
		ok = check(game.partnerManager.load(0), "neutral grown partner reloads after map transfer") && ok;
		auto reloaded = game.npcManager->findNPC("Registered");
		if (!check(reloaded.size() == 1, "the grown neutral partner remains in the party"))
		{
			ok = false;
			continue;
		}
		neutral = reloaded.front();
		ok = check(neutral->relation == nrNeutral && neutral->level == 3 && neutral->exp == grownExperience
			&& neutral->life == 31 && neutral->thew == 32 && neutral->mana == 33,
			"ordinary neutral loading preserves grown experience and current resources") && ok;
		ok = check(neutral->setKindAndRelation(nkNormal, nrNeutral), "a grown neutral partner departs") && ok;
		neutral->level = 0;
		neutral->exp = 0;
		neutral->life = 20;
		ok = check(neutral->setKindAndRelation(nkPartner, nrNeutral) && neutral->level == 3
			&& neutral->exp == grownExperience && neutral->life == 20,
			"neutral rejoining restores saved growth without healing") && ok;
		ok = check(neutral->setKindAndRelation(nkPartner, nrFriendly)
			&& neutral->setKindAndRelation(nkPartner, nrNeutral) && neutral->exp == grownExperience,
			"relation changes preserve the grown character experience") && ok;
		neutral->level = 1;
		neutral->levelUpExp = 1000000;
		neutral->exp = 0;
		game.player->level = 1;
		game.player->levelUpExp = 1000000;
		game.player->exp = 0;
		auto victim = std::make_shared<NPC>();
		victim->kind = nkBattle;
		victim->relation = nrHostile;
		victim->level = 4;
		victim->exp = 11;
		victim->awardDefeatedNpcExperience(nullptr, game.player);
		const int awarded = game.player->exp;
		ok = check(awarded > 0 && neutral->exp == awarded,
			"kill experience shares exactly one already-scaled award with a registered neutral partner") && ok;
		victim->awardDefeatedNpcExperience(nullptr, game.player);
		ok = check(game.player->exp == awarded && neutral->exp == awarded,
			"repeat death settlement does not duplicate shared experience") && ok;
		ok = writeSave("player1.ini", "[Init]\nName=Registered\nLevel=3\nLifeMax=180\nLevelIni=neutral-growth.ini\n") && ok;
		neutral->level = 3;
		neutral->exp = 123;
		neutral->attack = 77;
		neutral->life = 31;
		neutral->levelUpExp = 0;
		neutral->npcLevelIni.clear();
		neutral->npcLevelList.clear();
		neutral->restorePartnerAttributes();
		ok = check(neutral->level == 3 && neutral->exp == 123 && neutral->attack == 77
			&& neutral->life == 31 && neutral->levelUpExp == 300 && neutral->npcLevelList.size() == 4,
			"same-level neutral legacy data loads its missing character level table without replacing saved progress") && ok;
		ok = writeSave("player1.ini", "[Init]\nName=Registered\nLevel=1\nLifeMax=100\nLevelIni=neutral-growth.ini\n") && ok;
		neutral->exp = 250;
		neutral->npcLevelIni.clear();
		neutral->npcLevelList.clear();
		neutral->levelUpExp = 0;
		neutral->restorePartnerAttributes();
		ok = check(neutral->level == 3 && neutral->exp == 250 && neutral->attack == 77
			&& neutral->life == 31 && neutral->levelUpExp == 300,
			"a higher map level retains its attributes while loading the registered growth table") && ok;
		neutral->npcLevelIni.clear();
		neutral->npcLevelList.clear();
		neutral->levelUpExp = 999;
		neutral->restorePartnerAttributes();
		ok = check(neutral->levelUpExp == 999 && neutral->exp == 250,
			"loading a missing neutral level table preserves an already configured positive threshold") && ok;
		neutral->levelUpExp = 300;
		neutral->addPartnerExperience(100);
		ok = check(neutral->level == 4 && neutral->exp == 350 && neutral->attack == 87,
			"a registered neutral map role can grow beyond its initial character record") && ok;
	}
	manifest.levelUpThresholdMode = previousThreshold;
	manifest.levelUpThresholdModeDefined = previousThresholdDefined;
	return ok;
}
}

namespace
{
bool checkCombinedPartnerLifecycle(const std::filesystem::path& root)
{
	bool ok = write(root / "partneridx.ini", u8"[Init]\n1=张琳心\n2=张如梦\n3=杨瑛\n")
		&& write(root / "ini/level/cross-level.ini",
			"[Head]\nLevels=3\n[Level1]\nLifeMax=100\nThewMax=100\nManaMax=100\nAttack=10\nLevelUpExp=100\n"
			"[Level2]\nLifeMax=120\nThewMax=110\nManaMax=110\nAttack=15\nLevelUpExp=200\n"
			"[Level3]\nLifeMax=140\nThewMax=120\nManaMax=120\nAttack=20\nLevelUpExp=0\n")
		&& write(root / "ini/goods/cross-hand.ini",
			"[Init]\nName=CrossHand\nKind=1\nPart=hand\nLifeMax=40\nAttack=5\nFlyIni=cross-attack.ini\nAddMagicEffectPercent=20\n")
		&& write(root / "ini/magic/cross-attack.ini", "[Init]\nName=CrossAttack\nMoveKind=2\nSpeed=10\nLifeFrame=100\n")
		&& write(root / "ini/magic/cross-known.ini", "[Init]\nName=CrossKnown\nMoveKind=2\nSpeed=10\nLifeFrame=100\n")
		&& write(root / "ini/magic/cross-new.ini", "[Init]\nName=CrossNew\nMoveKind=2\nSpeed=10\nLifeFrame=100\n");
	const std::string names[] = { u8"张琳心", u8"张如梦", u8"杨瑛" };
	for (int index = 1; index <= 3; ++index)
	{
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.global.data.characterIndex = 0;
		game.global.data.mapName = "fixture.map";
		game.varList.ensureInitialized();
		game.map->data = std::make_shared<MapData>();
		game.map->data->head.width = game.map->data->head.height = 64;
		game.map->data->tile.assign(64, std::vector<MapTile>(64));
		game.map->createDataMap();
		game.player->npcName = u8"独孤剑";
		game.player->levelUpExp = 0;
		const auto& characterName = names[index - 1];
		ok = writeSave("player" + std::to_string(index) + ".ini", "[Init]\nName=" + characterName
			+ "\nKind=2\nLevel=1\nExp=10\nLevelUpExp=100\nLife=100\nLifeMax=100\nThew=100\nThewMax=100\nMana=100\nManaMax=100\nAttack=10\nLevelIni=cross-level.ini\nMoney=500\n") && ok;
		ok = writeSave("goods" + std::to_string(index) + ".ini", "[Head]\nCount=0\n") && ok;
		ok = writeSave("magic" + std::to_string(index) + ".ini",
			"[Head]\nCount=1\n[1]\nIniFile=cross-known.ini\nLevel=2\nExp=37\n") && ok;
		ok = writeSave(GLOBAL_INI, std::string("[Save]\nEngineVersion=") + JxqyBuildVersion::EngineVersion + "\n") && ok;
		auto partner = addPartner(game, characterName);
		partner->kind = nkNormal;
		partner->relation = nrNeutral;
		partner->level = 0;
		partner->life = 30;
		const std::string join = "setnpckind('" + characterName + "',3)\nsetnpcrelation('" + characterName + "',2)";
		auto scriptBytes = std::make_unique<char[]>(join.size());
		std::copy(join.begin(), join.end(), scriptBytes.get());
		ok = check(game.script.runScript(scriptBytes, static_cast<int>(join.size())) == LUA_OK
			&& partner->level == 1 && partner->life == 30 && partner->canChangePartnerEquipment(),
			"story kind/relation commands join each registered neutral character without healing") && ok;
		const int bag = game.goodsManager.storeBegin();
		auto& item = game.goodsManager.goodsList[bag];
		item.iniFile = "cross-hand.ini";
		item.number = 1;
		item.goods = std::make_shared<Goods>();
		item.goods->initFromIni(item.iniFile);
		ok = check(game.partnerManager.equipOnePlayerGoodsOnPartner(partner, bag, 4)
			&& game.goodsManager.getItemNum("cross-hand.ini") == 0
			&& partner->getLifeMax() == 140 && partner->getAttack() == 15,
			"neutral equipment applies one copy of attributes and consumes one shared item") && ok;
		game.scriptAPI.addOneMagic(characterName, "cross-new.ini");
		game.scriptAPI.setNpcMagicLevel(characterName, "cross-new.ini", 3);
		game.scriptAPI.addExp(101);
		ok = check(partner->level == 2 && partner->exp == 111 && partner->getLifeMax() == 160
			&& partner->getAttack() == 20 && partner->life == 160,
			"neutral learning and shared growth retain cumulative experience and apply growth plus equipment once") && ok;
		for (int repeat = 0; repeat < 3; ++repeat) partner->updateEquipmentAttributes(false);
		ok = check(partner->getLifeMax() == 160 && partner->getAttack() == 20
			&& partner->attackOptions.size() == 1 && partner->attackOptions[0].magic->iniName == "cross-attack.ini"
			&& partner->attackOptions[0].learnedLevel == 0,
			"recalculation does not stack equipment or add viewed neutral skills to combat choices") && ok;
		game.partnerManager.extractPartnerListFromNPCManager();
		game.partnerManager.transferPartnerListToNPCManager();
		ok = check(game.partnerManager.save(0) && game.partnerManager.load(0), "combined neutral state survives map carry and partner persistence") && ok;
		const auto found = game.npcManager->findNPC(characterName);
		if (!check(found.size() == 1, "the combined lifecycle retains exactly one target companion"))
		{
			ok = false;
			continue;
		}
		partner = found.front();
		ok = check(partner->level == 2 && partner->exp == 111 && partner->getLifeMax() == 160
			&& partner->getAttack() == 20 && partner->handEquip == "cross-hand.ini",
			"partner reload retains growth, equipment and their combined attributes") && ok;
		ok = check(partner->setKindAndRelation(nkNormal, nrNeutral), "registered neutral departure records the combined state") && ok;
		game.npcManager->removeNPCOnlyFromList(partner);
		game.scriptAPI.playerChange(index);
		auto* known = game.magicManager.findPrimaryMagic("cross-known.ini");
		auto* learned = game.magicManager.findPrimaryMagic("cross-new.ini");
		ok = check(game.global.data.characterIndex == index && game.player->npcName == characterName
			&& game.player->level == 2 && game.player->exp == 111 && game.player->getLifeMax() == 160
			&& game.player->getAttack() == 20 && known && known->level == 2 && known->exp == 37
			&& learned && learned->level == 3 && game.goodsManager.getItemNum("cross-hand.ini") == 1,
			"becoming protagonist restores each character's own growth, gear and learned progress") && ok;
		game.scriptAPI.playerChange(0);
		partner->level = 0;
		partner->exp = 0;
		partner->life = 30;
		partner->lifeMax = 100;
		partner->attack = 1;
		game.npcManager->addNPC(partner);
		ok = check(partner->setKindAndRelation(nkPartner, nrNeutral) && partner->level == 2
			&& partner->exp == 111 && partner->life == 30 && partner->getLifeMax() == 160
			&& partner->getAttack() == 20 && partner->handEquip == "cross-hand.ini",
			"returning from protagonist restores neutral progress without healing or stacking gear") && ok;
		const auto& displayed = partner->getPartnerMagicList();
		ok = check(displayed.size() == 2 && std::any_of(displayed.begin(), displayed.end(), [](const MagicInfo& info)
			{ return info.iniFile == "cross-known.ini" && info.level == 2 && info.exp == 37; }),
			"the original learned level and experience survive the complete neutral/protagonist cycle") && ok;
		partner->life = 100;
		ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 4)
			&& game.goodsManager.getItemNum("cross-hand.ini") == 1 && partner->getLifeMax() == 120
			&& partner->getAttack() == 15 && partner->life == 60,
			"final unequip returns one item and removes only its attribute contribution") && ok;
		if (index == 1)
		{
			auto friendly = addPartner(game, "UnregisteredDrugRecipient");
			for (const bool restore : { false, true })
			{
				game.global.feature.partnerCharacterSystem = restore;
				for (const bool shareMedicine : { false, true })
				{
					game.global.feature.sharePartnerDrugEffects = shareMedicine;
					for (int flags = 0; flags < 4; ++flags)
					{
						game.player->life = 1;
						partner->life = friendly->life = 50;
						auto& drug = game.goodsManager.goodsList[bag + 1];
						drug.iniFile = "cross-drug.ini";
						drug.number = 1;
						drug.goods = std::make_shared<Goods>();
						drug.goods->kind = gkDrug;
						drug.goods->life = 10;
						drug.goods->fighterFriendHasDrugEffect = flags & 1;
						drug.goods->followPartnerHasDrugEffect = flags & 2;
						const bool neutralShared = (flags & 1) == 0 && (flags & 2) != 0;
						ok = check(game.goodsManager.useItem(bag + 1)
							&& !game.goodsManager.goodsListExists(bag + 1)
							&& partner->life == (neutralShared ? 60 : 50)
							&& friendly->life == (shareMedicine || flags != 0 ? 60 : 50),
							"medicine sharing and item recipient flags apply once independently of the character system") && ok;
					}
				}
			}
		}
		ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "combined companion verification never initializes video") && ok;
	}
	return ok;
}
}

std::string readSave(const std::string& fileName)
{
	std::unique_ptr<char[]> bytes;
	int length = 0;
	return File::readFile(SaveFileManager::CurrentPath() + fileName, bytes, length) && bytes && length > 0
		? std::string(bytes.get(), length) : std::string();
}

bool writePartnerAuditRecords(GameManager& game, int index, const std::string& name)
{
	const std::string suffix = std::to_string(index);
	return writeSave("player" + suffix + ".ini", "[Init]\nName=" + name
		+ "\nKind=2\nLevel=1\nExp=" + std::to_string(index * 11)
		+ "\nLevelUpExp=100\nLife=30\nLifeMax=100\nThew=21\nThewMax=100\nMana=12\nManaMax=100\n"
		"Attack=10\nLevelIni=cross-level.ini\nMoney=500\n")
		&& writeSave("goods" + suffix + ".ini", "[Head]\nCount=2\n[1]\nIniFile=audit-token-" + suffix
			+ ".ini\nNumber=" + std::to_string(index + 1) + "\n[" + std::to_string(game.goodsManager.equipIndex(0) + 1)
			+ "]\nIniFile=audit-head-" + suffix + ".ini\nNumber=1\n")
		&& writeSave("magic" + suffix + ".ini", "[Head]\nCount=1\n[1]\nIniFile=audit-skill-" + suffix
			+ ".ini\nLevel=" + std::to_string(index + 1) + "\nExp=" + std::to_string(31 + index) + "\n");
}

bool preparePartnerAuditResources(const std::filesystem::path& root)
{
	bool ok = write(root / "partneridx.ini", u8"[Init]\n1=张琳心\n2=张如梦\n3=杨瑛\n")
		&& write(root / "ini/level/cross-level.ini",
			"[Head]\nLevels=3\n[Level1]\nLifeMax=100\nThewMax=100\nManaMax=100\nAttack=10\nLevelUpExp=100\n"
			"[Level2]\nLifeMax=120\nThewMax=110\nManaMax=110\nAttack=15\nLevelUpExp=200\n"
			"[Level3]\nLifeMax=140\nThewMax=120\nManaMax=120\nAttack=20\nLevelUpExp=0\n")
		&& write(root / "ini/magic/cross-attack.ini", "[Init]\nName=CrossAttack\nMoveKind=2\nSpeed=10\nLifeFrame=100\n");
	for (int index = 1; index <= 3; ++index)
	{
		const std::string suffix = std::to_string(index);
		ok = write(root / ("ini/goods/audit-head-" + suffix + ".ini"),
			"[Init]\nName=AuditHead\nKind=1\nPart=head\nLifeMax=" + std::to_string(index * 10) + "\n") && ok;
		ok = write(root / ("ini/goods/audit-token-" + suffix + ".ini"), "[Init]\nName=AuditToken\nKind=0\nLife=1\n") && ok;
		ok = write(root / ("ini/magic/audit-skill-" + suffix + ".ini"),
			"[Init]\nName=AuditSkill\nMoveKind=2\nSpeed=10\nLifeFrame=100\n") && ok;
	}
	return ok;
}

bool checkPartnerSaveCompatibility(const std::filesystem::path& root)
{
	bool ok = preparePartnerAuditResources(root);
	struct VersionCase
	{
		const char* writer;
		const char* reader;
		bool accepted;
	};
	for (const VersionCase version : {
		VersionCase{ "1.0.9", "1.0.9", false }, { "1.1.4", "1.1.4", true },
		{ "1.2.1", "1.2.0", true }, { "1.2.1", "1.2.1", true },
		{ "999.0.0", "1.2.0", true }, { "999.0.0", "999.0.0", false },
		{ "1.2.1", "broken", false }, { "1.2.1", "999.0.0", false } })
	{
		std::string failure;
		ok = check(SaveVersionCompatibility::validateEngineVersion(version.writer, version.reader, false, failure) == version.accepted
			&& failure.empty() == version.accepted, "save admission preserves supported legacy writers and minimum-reader boundaries") && ok;
	}
	const std::string characterName = u8"张琳心";
	// Handwritten fields shared with the 1.2.1 writer, rather than serializing with the reader under test.
	for (const std::string version : { std::string("1.1.4"), std::string("1.2.1"), std::string(JxqyBuildVersion::EngineVersion) })
	{
		for (const int relation : { nrFriendly, nrNeutral })
		{
			File::setActiveSaveNamespace("partner-compat-" + version + "-" + std::to_string(relation));
			GameManager game;
			game.global.feature.partnerCharacterSystem = true;
			game.global.data.characterIndex = 0;
			game.global.data.mapName = "fixture.map";
			game.player->npcName = u8"独孤剑";
			game.player->levelUpExp = 0;
			game.varList.ensureInitialized();
			game.traps.resetToEmpty();
			ok = writePartnerAuditRecords(game, 1, characterName) && ok;
			ok = writeSave(GLOBAL_INI, "[Save]\nEngineVersion=" + version
				+ (version == "1.1.4" ? "\n" : "\nMinimumReaderVersion=1.2.0\n")) && ok;
			ok = writeSave("partner0.ini", "[Head]\nCount=1\n[Partner000]\nName=" + characterName
				+ "\nKind=3\nRelation=" + std::to_string(relation)
				+ "\nLevel=1\nExp=11\nLevelUpExp=100\nLife=30\nLifeMax=100\nThew=21\nThewMax=100\nMana=12\nManaMax=100\n"
				"Attack=10\nCanEquip=0\nCanLevelUp=0\nFlyIni=cross-attack.ini\nLevelIni="
				+ (relation == nrNeutral ? std::string() : "cross-level.ini")
				+ "\nHeadEquip=" + (version == "1.1.4" ? std::string() : "audit-head-1.ini") + "\n") && ok;
			const std::string magicBefore = readSave("magic1.ini");
			ok = check(game.partnerManager.load(0), "old/current companion fixture loads") && ok;
			const auto partners = game.npcManager->findNPC(characterName);
			if (!check(partners.size() == 1, "old/current save retains one registered companion"))
			{
				ok = false;
				continue;
			}
			auto partner = partners.front();
			const auto& skills = partner->getPartnerMagicList();
			ok = check(partner->relation == relation && partner->headEquip == "audit-head-1.ini"
				&& partner->getLifeMax() == 110 && partner->life == 30 && partner->thew == 21 && partner->mana == 12
				&& partner->exp == 11 && !partner->npcLevelList.empty() && skills.size() == 1
				&& skills.front().level == 2 && skills.front().exp == 32 && readSave("magic1.ini") == magicBefore,
				"legacy migration and 1.2.1/current loads preserve resources, cumulative experience and learned progress") && ok;
			game.scriptAPI.addExp(101);
			ok = check(partner->level == 2 && partner->exp == 112 && partner->getLifeMax() == 130,
				"old/current companions grow once using the recovered level table and cumulative experience") && ok;
			ok = check(game.saveGame(0), "old/current companion can be saved through the normal runtime writer") && ok;
			INIReader global(SaveFileManager::CurrentPath() + GLOBAL_INI);
			ok = check(global.Get("Save", "EngineVersion", "") == JxqyBuildVersion::EngineVersion
				&& global.Get("Save", "MinimumReaderVersion", "") == JxqyBuildVersion::MinimumSaveReaderEngineVersion,
				"resaving advances the writer while retaining the existing minimum-reader contract") && ok;
			ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 0)
				&& game.saveGame(0) && game.partnerManager.load(0), "active unequip saves and reloads after old-save admission") && ok;
			const auto reloaded = game.npcManager->findNPC(characterName);
			INIReader character(SaveFileManager::CurrentPath() + "player1.ini");
			INIReader goods(SaveFileManager::CurrentPath() + "goods1.ini");
			ok = check(reloaded.size() == 1 && reloaded.front()->headEquip.empty()
				&& reloaded.front()->level == 2 && reloaded.front()->exp == 112
				&& game.goodsManager.getItemNum("audit-head-1.ini") == 1
				&& character.GetInteger("Init", "Exp", 0) == 112 && goods.GetInteger("1", "Number", 0) == 2
				&& readSave("magic1.ini") == magicBefore,
				"upgraded saves retain deliberate unequip, one returned item, personal inventory and unchanged skill progress") && ok;
		}
	}
	// Missing current records may use templates; present empty or malformed records must not silently become templates.
	for (int recordCase = 0; recordCase < 8; ++recordCase)
	{
		File::setActiveSaveNamespace("partner-record-boundary-" + std::to_string(recordCase));
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.global.data.characterIndex = 0;
		ok = writePartnerAuditRecords(game, 1, characterName) && ok;
		const std::string playerTemplate = readSave("player1.ini");
		const std::string goodsTemplate = readSave("goods1.ini");
		ok = write(root / "ini/save/player1.ini", playerTemplate) && write(root / "ini/save/goods1.ini", goodsTemplate) && ok;
		if (recordCase == 0) ok = File::removeFile(SaveFileManager::CurrentPath() + "player1.ini") && ok;
		if (recordCase == 1) ok = File::removeFile(SaveFileManager::CurrentPath() + "goods1.ini") && ok;
		if (recordCase == 2) ok = writeSave("goods1.ini", "[Head]\nCount=0\n") && ok;
		if (recordCase == 3) ok = writeSave("goods1.ini", "[Head]\nCount=-1\n") && ok;
		if (recordCase == 4) ok = writeSave("player1.ini", "[Init]\nName=WrongCharacter\nLevel=1\nLifeMax=100\n") && ok;
		if (recordCase == 5) ok = writeSave("player1.ini", "") && ok;
		if (recordCase == 6) ok = writeSave("goods1.ini", "") && ok;
		if (recordCase == 7) ok = writeSave("player1.ini", "[Init]\nName=" + characterName + "\nLevel=broken\nLifeMax=100\n") && ok;
		const std::string playerBefore = readSave("player1.ini");
		const std::string goodsBefore = readSave("goods1.ini");
		auto partner = addPartner(game, characterName);
		partner->kind = nkNormal;
		partner->relation = nrNeutral;
		partner->level = 0;
		partner->life = 30;
		ok = check(partner->setKindAndRelation(nkPartner, nrNeutral), "record boundary keeps the story companion present") && ok;
		const bool valid = recordCase <= 2;
		ok = check(partner->canSelectPartnerEquipment() == valid,
			"equipment entry requires a prepared record and keeps legitimate empty equipment selectable") && ok;
		ok = check(game.partnerManager.saveCharacterSnapshot(partner) == valid,
			"only missing or valid empty character/equipment records permit normal writeback") && ok;
		if (valid)
		{
			ok = check(partner->headEquip == (recordCase == 2 ? "" : "audit-head-1.ini") && partner->life == 30,
				"missing records use templates while a valid empty equipment record remains empty without healing") && ok;
		}
		else
		{
			ok = check(readSave("player1.ini") == playerBefore && readSave("goods1.ini") == goodsBefore,
				"invalid character or equipment records block writeback and retain exact bytes") && ok;
			if (recordCase == 3 || recordCase == 6)
			{
				ok = check(!game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 0)
					&& game.goodsManager.getItemNum("audit-head-1.ini") == 0,
					"unresolved equipment records also block inventory transfer") && ok;
			}
			ok = writeSave("player1.ini", playerTemplate) && writeSave("goods1.ini", goodsTemplate) && ok;
			partner->finishPartnerJoin();
			ok = check(partner->canSelectPartnerEquipment() && partner->headEquip == "audit-head-1.ini",
				"repairing the record and completing the join restores equipment entry and the actual item") && ok;
		}
	}
	for (int magicCase = 0; magicCase < 4; ++magicCase)
	{
		File::setActiveSaveNamespace("partner-magic-boundary-" + std::to_string(magicCase));
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.varList.ensureInitialized();
		ok = writePartnerAuditRecords(game, 1, characterName) && ok;
		if (magicCase == 0) ok = File::removeFile(SaveFileManager::CurrentPath() + "magic1.ini") && ok;
		if (magicCase == 1) ok = writeSave("magic1.ini", "[Head]\nCount=0\n") && ok;
		if (magicCase == 2) ok = writeSave("magic1.ini", "") && ok;
		if (magicCase == 3) ok = writeSave("magic1.ini", "[Head]\nCount=-1\n") && ok;
		const auto magicBefore = readSave("magic1.ini");
		auto partner = addPartner(game, characterName);
		partner->relation = nrNeutral;
		ok = check(partner->getPartnerMagicList().empty() && readSave("magic1.ini") == magicBefore,
			"viewing missing, valid empty or invalid skills never invents skills or writes the record") && ok;
		const std::string script = "addonemagic('" + characterName + "','audit-skill-1.ini'); assign('LearnContinued',1)";
		auto bytes = std::make_unique<char[]>(script.size());
		std::copy(script.begin(), script.end(), bytes.get());
		const int result = game.script.runScript(bytes, static_cast<int>(script.size()));
		ok = check(magicCase < 2 ? result == LUA_OK && partner->getPartnerMagicList().size() == 1
			: result != LUA_OK && readSave("magic1.ini") == magicBefore && game.varList.getInteger("LearnContinued") == 0,
			"script learning accepts absent/valid-empty skill records but stops without overwriting invalid records") && ok;
	}
	File::setActiveSaveNamespace("partner-mechanics");
	return ok;
}

bool checkConcurrentPartnerIsolation()
{
	File::setActiveSaveNamespace("partner-concurrent-isolation");
	bool ok = true;
	{
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.global.data.characterIndex = 0;
		game.global.data.mapName = "fixture.map";
		game.player->npcName = u8"独孤剑";
		game.player->levelUpExp = 0;
		game.varList.ensureInitialized();
		game.traps.resetToEmpty();
		const std::string names[] = { u8"张琳心", u8"张如梦", u8"杨瑛" };
		std::shared_ptr<NPC> partners[3];
		for (int index = 1; index <= 3; ++index)
		{
			ok = writePartnerAuditRecords(game, index, names[index - 1]) && ok;
			auto partner = addPartner(game, names[index - 1]);
			partner->kind = nkNormal;
			partner->relation = nrNeutral;
			partner->level = 0;
			ok = partner->setKindAndRelation(nkPartner, index == 2 ? nrFriendly : nrNeutral) && ok;
			partners[index - 1] = partner;
		}
		const auto secondMagicBefore = readSave("magic2.ini");
		game.scriptAPI.addOneMagic(names[0], "cross-new.ini");
		game.scriptAPI.setNpcMagicLevel(names[0], "cross-new.ini", 4);
		game.scriptAPI.addOneMagic(names[2], "cross-new.ini");
		game.scriptAPI.setNpcMagicLevel(names[2], "cross-new.ini", 3);
		const int bag = game.goodsManager.storeBegin();
		ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(partners[0], 0)
			&& game.partnerManager.exchangePlayerBagWithPartnerEquipment(partners[1], bag, 0, true)
			&& game.partnerManager.equipOnePlayerGoodsOnPartner(partners[0], bag, 0),
			"two simultaneous companions can exchange one copy of their equipment through the shared bag") && ok;
		const std::string equipment[] = { "audit-head-2.ini", "audit-head-1.ini", "audit-head-3.ini" };
		game.scriptAPI.addExp(101);
		for (int index = 0; index < 3; ++index)
		{
			const auto& skills = partners[index]->getPartnerMagicList();
			ok = check(partners[index]->level == 2 && partners[index]->exp == (index + 1) * 11 + 101
				&& partners[index]->headEquip == equipment[index] && skills.size() == (index == 1 ? 1 : 2)
				&& skills.front().iniFile == "audit-skill-" + std::to_string(index + 1) + ".ini"
				&& skills.front().level == index + 2 && skills.front().exp == 32 + index,
				"concurrent growth and targeted learning preserve each companion's own equipment, skill level and experience") && ok;
		}
		ok = check(readSave("magic2.ini") == secondMagicBefore && game.magicManager.findPrimaryMagic("audit-skill-1.ini") == nullptr,
			"other companion and protagonist skill records are unaffected by named learning") && ok;
		for (int index = 0; index < 3; ++index)
		{
			auto partner = partners[index];
			ok = partner->setKindAndRelation(nkNormal, nrNeutral) && ok;
			game.npcManager->removeNPCOnlyFromList(partner);
			game.scriptAPI.playerChange(index + 1);
			const auto* learned = game.magicManager.findPrimaryMagic("audit-skill-" + std::to_string(index + 1) + ".ini");
			ok = check(game.global.data.characterIndex == index + 1 && game.player->npcName == names[index]
				&& learned && learned->level == index + 2 && learned->exp == 32 + index
				&& game.goodsManager.goodsList[game.goodsManager.equipIndex(0)].iniFile == equipment[index],
				"each protagonist switch loads the selected character's own learned progress and swapped equipment") && ok;
			game.scriptAPI.addExp(7);
			game.scriptAPI.playerChange(0);
			partner->life = 30;
			game.npcManager->addNPC(partner);
			ok = check(partner->setKindAndRelation(nkPartner, nrNeutral) && partner->life == 30
				&& partner->exp == (index + 1) * 11 + 101 + (index + 1) * 7,
				"departed protagonists rejoin with their own cumulative progress and no neutral refill") && ok;
		}
		ok = check(game.saveGame(0) && game.partnerManager.load(0), "the simultaneous party saves and reloads after all three protagonist round trips") && ok;
		for (int index = 0; index < 3; ++index)
		{
			const auto found = game.npcManager->findNPC(names[index]);
			INIReader character(SaveFileManager::CurrentPath() + "player" + std::to_string(index + 1) + ".ini");
			INIReader goods(SaveFileManager::CurrentPath() + "goods" + std::to_string(index + 1) + ".ini");
			ok = check(found.size() == 1 && found.front()->exp == (index + 1) * 11 + 122
				&& found.front()->headEquip == equipment[index] && found.front()->getLifeMax() == 120 + (index == 0 ? 20 : index == 1 ? 10 : 30)
				&& character.Get("Init", "Name", "") == names[index]
				&& character.GetInteger("Init", "Exp", 0) == (index + 1) * 11 + 122
				&& goods.GetInteger("1", "Number", 0) == index + 2,
				"simultaneous character records remain isolated with one actor, one equipment bonus and one reward per event") && ok;
		}
		ok = check(game.goodsManager.getItemNum("audit-head-1.ini") == 0
			&& game.goodsManager.getItemNum("audit-head-2.ini") == 0 && game.goodsManager.getItemNum("audit-head-3.ini") == 0,
			"all three equipped items remain absent from the shared protagonist bag") && ok;
	}
	File::setActiveSaveNamespace("partner-mechanics");
	return ok;
}

bool checkTemporaryPartnerLifecycle()
{
	bool ok = true;
	for (const int relation : { nrFriendly, nrNeutral, nrHostile })
	{
		File::setActiveSaveNamespace("partner-temporary-lifecycle-" + std::to_string(relation));
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.global.feature.nativeNpcAttackAtAnimationEnd = true;
		game.global.data.characterIndex = 0;
		ok = writePartnerAuditRecords(game, 1, u8"张琳心") && ok;
		auto partner = addPartner(game, u8"张琳心");
		partner->relation = relation;
		partner->flyIni = "cross-attack.ini";
		partner->npcMagic = game.magicManager.loadAttackMagic(partner->flyIni);
		partner->rebuildAttackOptions();
		const auto magicBefore = readSave("magic1.ini");
		partner->applyTemporaryOppositeRelation(1000);
		partner->updateEquipmentAttributes(false);
		game.npcManager->clearNPC(false);
		ok = check(game.partnerManager.isActivePartner(partner) && partner->changeToOppositeMilliseconds == 1000
			&& partner->relation == (relation == nrHostile ? nrFriendly : nrHostile),
			"map NPC clearing carries the same companion and its remaining temporary relation") && ok;
		ok = check(game.partnerManager.save(0), "saving an active temporary relation succeeds") && ok;
		INIReader snapshot(SaveFileManager::CurrentPath() + "partner0.ini");
		ok = check(snapshot.GetInteger("Partner000", "Relation", -1) == relation
			&& partner->changeToOppositeMilliseconds == 1000 && readSave("magic1.ini") == magicBefore,
			"saving writes the original relation without ending the live timer or changing learned progress") && ok;
		ok = check(game.partnerManager.load(0), "a companion saved during a temporary relation reloads") && ok;
		const auto found = game.npcManager->findNPC(u8"张琳心");
		if (!check(found.size() == 1, "temporary-state reload retains one actor"))
		{
			ok = false;
			continue;
		}
		auto loaded = found.front();
		ok = check(!game.partnerManager.isActivePartner(partner) && loaded->relation == relation
			&& loaded->changeToOppositeMilliseconds == 0 && loaded->attackOptions.size() == (relation == nrFriendly ? 2 : 1)
			&& loaded->usesNativeAttackProtocol() == (relation != nrFriendly),
			"loading ends the temporary relation and rebuilds only the original faction's attack policy") && ok;
		partner->clearTemporaryOppositeRelation();
		ok = check(!game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 0)
			&& loaded->relation == relation && readSave("magic1.ini") == magicBefore,
			"stale actors retained across load cannot mutate the new party or skill records") && ok;
		partner->applyTemporaryOppositeRelation(1000);
		partner->freeResource();
		ok = check(partner->changeToOppositeMilliseconds == 0 && partner->relation == relation
			&& loaded->relation == relation && readSave("magic1.ini") == magicBefore,
			"freeing the retired actor clears its timer without changing the current party or learned record") && ok;
		loaded->applyTemporaryOppositeRelation(1000);
		loaded->res.death.imagePackage = std::make_shared<IMPImage>();
		loaded->res.death.imagePackage->directions = 1;
		loaded->res.death.imagePackage->interval = 50;
		loaded->res.death.imagePackage->frame.resize(10);
		loaded->life = 0;
		loaded->handleDeath();
		INIReader dead;
		loaded->saveToIni(&dead, "Partner000");
		auto reloadedDead = std::make_shared<NPC>();
		reloadedDead->initFromIni(&dead, "Partner000");
		ok = check(loaded->isDying() && reloadedDead->life == 0 && reloadedDead->isDying()
			&& reloadedDead->relation == relation && reloadedDead->changeToOppositeMilliseconds == 0
			&& !reloadedDead->canViewPartnerDetails() && readSave("magic1.ini") == magicBefore,
			"death during a temporary relation persists death and the original relation without revival or skill writeback") && ok;
	}
	File::setActiveSaveNamespace("partner-mechanics");
	return ok;
}

int executePartnerScript(GameManager& game, const std::string& script)
{
	auto bytes = std::make_unique<char[]>(script.size());
	std::copy(script.begin(), script.end(), bytes.get());
	return game.script.runScript(bytes, static_cast<int>(script.size()));
}

bool checkScriptRelationDuringTemporaryState()
{
	bool ok = true;
	for (const bool restoreAttributes : { false, true })
	{
		for (const int original : { nrFriendly, nrNeutral, nrHostile })
		{
			for (int rejoin : { 0, 1 })
			{
				File::setActiveSaveNamespace("partner-script-relation-" + std::to_string(restoreAttributes)
					+ "-" + std::to_string(original) + "-" + std::to_string(rejoin));
				GameManager game;
				game.global.feature.partnerCharacterSystem = restoreAttributes;
				game.global.feature.nativeNpcAttackAtAnimationEnd = true;
				game.global.data.characterIndex = 0;
				ok = writePartnerAuditRecords(game, 1, u8"张琳心") && ok;
				auto partner = addPartner(game, u8"张琳心");
				if (!restoreAttributes) partner->kind = nkNormal;
				partner->relation = original;
				partner->flyIni = "cross-attack.ini";
				partner->npcMagic = game.magicManager.loadAttackMagic(partner->flyIni);
				partner->rebuildAttackOptions();
				const auto magicBefore = readSave("magic1.ini");
				partner->applyTemporaryOppositeRelation(1000);
				const int requested = original == nrNeutral ? nrFriendly : nrNeutral;
				std::string script;
				if (rejoin) script = u8"setnpckind('张琳心',1); setnpckind('张琳心',3); ";
				script += u8"setnpcrelation('张琳心'," + std::to_string(requested) + ")";
				const int result = executePartnerScript(game, script);
				INIReader snapshot;
				partner->saveToIni(&snapshot, "Partner000");
				partner->updateMagicRuntimeStateTimers(1000);
				const size_t expectedOptions = restoreAttributes && requested == nrFriendly ? 2 : 1;
				ok = check(result == LUA_OK && snapshot.GetInteger("Partner000", "Relation", -1) == requested
					&& partner->relation == requested && partner->changeToOppositeMilliseconds == 0
					&& partner->attackOptions.size() == expectedOptions && readSave("magic1.ini") == magicBefore,
					"explicit story relation persists across save and timer expiry with or without registered-partner features") && ok;
				auto loaded = std::make_shared<NPC>();
				loaded->initFromIni(&snapshot, "Partner000");
				ok = check(loaded->relation == requested && loaded->changeToOppositeMilliseconds == 0
					&& loaded->attackOptions.size() == expectedOptions,
					"loading the story relation retains its new attack policy without resurrecting an old timer") && ok;
			}
		}
	}
	for (const int original : { nrFriendly, nrNeutral, nrHostile })
	{
		File::setActiveSaveNamespace("partner-script-relation-boundary-" + std::to_string(original));
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		game.global.data.characterIndex = 0;
		ok = writePartnerAuditRecords(game, 1, u8"张琳心") && ok;
		auto partner = addPartner(game, u8"张琳心");
		partner->relation = original;
		partner->life = 37;
		partner->applyTemporaryOppositeRelation(1000);
		const int temporary = partner->relation;
		game.scriptNPC = partner;
		ok = check(executePartnerScript(game, u8"setnpckind('张琳心',3); setnpckind('',3); addnpcproperty('张琳心','Kind',0)") == LUA_OK
			&& partner->relation == temporary && partner->changeToOppositeMilliseconds == 1000 && partner->life == 37,
			"idempotent named, owner and property kind commands preserve the active temporary relation without healing") && ok;
		ok = check(executePartnerScript(game, u8"addnpcproperty('张琳心','Relation',0)") == LUA_OK,
			"an explicit relation property can commit the currently effective temporary relation") && ok;
		INIReader snapshot;
		partner->saveToIni(&snapshot, "Partner000");
		partner->updateMagicRuntimeStateTimers(1000);
		ok = check(partner->relation == temporary && partner->changeToOppositeMilliseconds == 0
			&& snapshot.GetInteger("Partner000", "Relation", -1) == temporary,
			"explicitly keeping the effective relation makes it permanent even when its numeric value is unchanged") && ok;
		partner->relation = original;
		partner->applyTemporaryOppositeRelation(1000);
		const int lifeBeforeRestore = partner->life;
		ok = check(executePartnerScript(game, u8"setnpcrelation('张琳心'," + std::to_string(original) + ")") == LUA_OK
			&& partner->relation == original && partner->changeToOppositeMilliseconds == 0 && partner->life == lifeBeforeRestore,
			"explicitly restoring the original relation does not count as a fresh join or refill resources") && ok;
		partner->applyTemporaryOppositeRelation(1000);
		ok = check(executePartnerScript(game, u8"addnpcproperty('张琳心','Kind',-2)") == LUA_OK
			&& partner->kind == nkBattle && partner->relation == original && partner->changeToOppositeMilliseconds == 0,
			"a real kind-only departure ends the temporary effect and keeps the original permanent relation") && ok;
		partner->applyTemporaryOppositeRelation(1000);
		ok = check(executePartnerScript(game, "setallnpcisenemy()") == LUA_OK && partner->changeToOppositeMilliseconds == 0,
			"the batch enemy command explicitly sets a permanent battle relation") && ok;
		INIReader batchSnapshot;
		partner->saveToIni(&batchSnapshot, "NPC000");
		partner->updateMagicRuntimeStateTimers(1000);
		ok = check(partner->kind == nkBattle && partner->relation == nrHostile && partner->changeToOppositeMilliseconds == 0
			&& batchSnapshot.GetInteger("NPC000", "Relation", -1) == nrHostile,
			"batch enemy conversion persists its hostile relation and cancels the previous temporary timer") && ok;
		game.scriptNPC.reset();
	}
	{
		File::setActiveSaveNamespace("partner-script-explicit-join");
		GameManager game;
		game.global.feature.partnerCharacterSystem = true;
		ok = writePartnerAuditRecords(game, 1, u8"张琳心") && ok;
		auto partner = addPartner(game, u8"张琳心");
		partner->kind = nkNormal;
		partner->relation = nrHostile;
		partner->applyTemporaryOppositeRelation(1000);
		ok = check(partner->setKindAndRelation(nkPartner, nrFriendly) && partner->kind == nkPartner
			&& partner->relation == nrFriendly && partner->changeToOppositeMilliseconds == 0,
			"an explicit combined join keeps its requested friendly relation instead of inheriting the old hostile base") && ok;
	}
	File::setActiveSaveNamespace("partner-mechanics");
	return ok;
}

bool checkTemporaryRelationWriteFailure()
{
	bool ok = true;
	for (const int original : { nrFriendly, nrNeutral })
	{
		for (int commandIndex = 0; commandIndex < 6; ++commandIndex)
		{
			File::setActiveSaveNamespace("partner-temporary-write-failure-" + std::to_string(original) + "-" + std::to_string(commandIndex));
			GameManager game;
			game.global.feature.partnerCharacterSystem = true;
			game.global.data.characterIndex = 0;
			game.varList.ensureInitialized();
			ok = writePartnerAuditRecords(game, 1, u8"张琳心") && ok;
			auto partner = addPartner(game, u8"张琳心");
			partner->relation = original;
			partner->exp = 77;
			partner->life = 37;
			partner->flyIni = "cross-attack.ini";
			partner->npcMagic = game.magicManager.loadAttackMagic(partner->flyIni);
			ok = game.partnerManager.restoreCharacterEquipment(*partner, 1) && ok;
			partner->applyTemporaryOppositeRelation(1000);
			partner->updateEquipmentAttributes(false);
			auto target = std::make_shared<NPC>();
			target->kind = nkBattle;
			target->relation = nrFriendly;
			target->life = 100;
			game.npcManager->addNPC(target);
			partner->currentCombatTarget = target;
			if (!check(!partner->attackOptions.empty(), "failure fixture has a real configured attack candidate"))
			{
				ok = false;
				continue;
			}
			partner->prepareImmediateAttackPlan(target, partner->attackOptions.front(), target->getPosition());
			const auto goodsBefore = readSave("goods1.ini");
			const auto playerBefore = readSave("player1.ini");
			const auto magicBefore = readSave("magic1.ini");
			const std::string invalidGoods = "[Head]\nCount=-1\n";
			ok = writeSave("goods1.ini", invalidGoods) && ok;
			const int requested = original == nrFriendly ? nrNeutral : nrHostile;
			const std::string commands[] = {
				u8"setnpckind('张琳心',1)", "setnpckind('',1)",
				u8"setnpcrelation('张琳心'," + std::to_string(requested) + ")",
				u8"addnpcproperty('张琳心','Kind',-2)",
				u8"addnpcproperty('张琳心','Relation'," + std::to_string(requested - partner->relation) + ")", "setallnpcisenemy()" };
			const std::string script = commands[commandIndex] + "; assign('DepartureContinued',1)";
			game.scriptNPC = partner;
			ok = check(partner->actionPlan.isActive() && executePartnerScript(game, script) != LUA_OK
				&& game.varList.getInteger("DepartureContinued") == 0 && partner->kind == nkPartner
				&& partner->relation == nrHostile && partner->changeToOppositeMilliseconds == 1000
				&& partner->life == 37 && partner->exp == 77 && partner->headEquip == "audit-head-1.ini"
				&& partner->actionPlan.isActive() && partner->currentCombatTarget.lock() == target
				&& target->relation == nrFriendly
				&& readSave("player1.ini") == playerBefore && readSave("goods1.ini") == invalidGoods
				&& readSave("magic1.ini") == magicBefore,
				"failed permanent changes retain temporary faction, timer, combat plan and records and stop the Lua scene") && ok;
			INIReader failed;
			partner->saveToIni(&failed, "Partner000");
			ok = check(failed.GetInteger("Partner000", "Relation", -1) == original,
				"a rejected change retains the original relation used by persistence and eventual restoration") && ok;
			ok = writeSave("goods1.ini", goodsBefore) && ok;
			ok = check(executePartnerScript(game, script) == LUA_OK && game.varList.getInteger("DepartureContinued") == 1
				&& partner->kind == (commandIndex == 0 || commandIndex == 1 || commandIndex == 3 || commandIndex == 5 ? nkBattle : nkPartner)
				&& partner->relation == (commandIndex == 5 ? nrHostile : commandIndex == 0 || commandIndex == 1 || commandIndex == 3 ? original : requested)
				&& partner->changeToOppositeMilliseconds == 0 && !partner->actionPlan.isActive()
				&& readSave("magic1.ini") == magicBefore,
				"repairing the record permits the same command to retry and only then discard the old temporary state") && ok;
			INIReader saved(SaveFileManager::CurrentPath() + "player1.ini");
			ok = check(saved.GetInteger("Init", "Exp", 0) == 77,
				"departure under a temporary hostile relation saves the original partner's latest cumulative progress") && ok;
			game.scriptNPC.reset();
		}
	}
	File::setActiveSaveNamespace("partner-mechanics");
	return ok;
}

bool runPartnerMechanicsTests()
{
	const int previousExperienceMultiplier = Config::experienceMultiplier;
	Config::experienceMultiplier = 3;
	// No renderer, window or game loop: exercise the real runtime objects directly.
	const auto root = makeUniqueTestDirectory("jxqy_partner_mechanics");
	File::setAssetsCollectionRoot(root.string());
	File::setActiveResourceRoot(root.string());
	File::setResourceFallbackRoots({});
	File::setPlatformStateParentForTests(root.string());
	File::setActiveSaveNamespace("partner-mechanics");
	bool ok = write(root / "partneridx.ini", "[Init]\n1=Registered\n2=Shared\n")
		&& write(root / "map/fixture.map", "headless map presence fixture")
		&& write(root / "ini/save/player1.ini", "[Init]\nName=Registered\nLevel=1\nLifeMax=100\nThewMax=100\nManaMax=100\nExp=0\nLevelUpExp=100\nAttack=10\nMoney=123\nCanRun=1\n")
		&& write(root / "ini/save/player2.ini", "[Init]\nName=Shared\nLevel=1\nLifeMax=100\nExp=0\nLevelUpExp=100\n")
		&& write(root / "ini/goods/head.ini", "[Init]\nName=Head\nKind=1\nPart=head\nLifeMax=40\nAttack=5\n")
		&& write(root / "ini/npc/summon.ini", "[Init]\nName=Summon\nKind=1\nRelation=0\nLife=100\nLifeMax=100\n")
		&& write(root / "ini/magic/summon-attack.ini", "[Init]\nName=SummonAttack\nMoveKind=2\nLifeFrame=100\n[Level1]\nMoveKind=2\nSpeed=10\n")
		&& write(root / "ini/level/missing-next.ini", "[Head]\nLevels=2\n[Level1]\nLifeMax=100\nLevelUpExp=100\n")
		&& write(root / "ini/level/empty-next.ini", "[Head]\nLevels=2\n[Level1]\nLifeMax=100\nLevelUpExp=100\n[Level2]\nLifeMax=0\n")
		&& write(root / "ini/level/last-level.ini", "[Head]\nLevels=2\n[Level1]\nLifeMax=100\nLevelUpExp=100\n[Level2]\nLifeMax=120\nLevelUpExp=0\n")
		&& write(root / "ini/npc/fresh.ini", "[Init]\nName=Fresh\nKind=3\nRelation=0\nLife=1\nLifeMax=90\nThew=0\nThewMax=80\nMana=0\nManaMax=70\n");
	{
		GameManager game;
		ok = check(SDL_Init(0) && SDL_WasInit(SDL_INIT_VIDEO) == 0, "initialize only SDL main-thread bookkeeping") && ok;
		game.global.data.mapName = "fixture.map";
		game.traps.resetToEmpty();
		game.varList.ensureInitialized();
		game.global.data.NPCAI = true;
		game.global.data.PartnerCombat = true;
		game.global.data.characterIndex = 0;
		game.inEvent = false;
		game.map->data = std::make_shared<MapData>();
		game.map->data->head.width = 64;
		game.map->data->head.height = 64;
		game.map->data->tile.assign(64, std::vector<MapTile>(64));
		game.map->createDataMap();
		game.player->setPosition({ 32, 32 });
		ok = checkPartnerFollowWithDisabledAI(game) && ok;
		auto partner = addPartner(game, "Registered");
		partner->life = partner->thew = partner->mana = 10;
		partner->updatePartnerRecovery(5000);
		ok = check(partner->life == 10, "recovery waits five seconds") && ok;
		partner->updatePartnerRecovery(1000);
		ok = check(partner->life == 12 && partner->thew == 14 && partner->mana == 13,
			"all three recovery rates use effective maxima") && ok;
		partner->poisoned = true;
		partner->updatePartnerRecovery(10000);
		ok = check(partner->life == 12, "poison pauses and resets recovery") && ok;
		partner->poisoned = false;
		game.inEvent = true;
		partner->updatePartnerRecovery(10000);
		ok = check(partner->mana == 13, "script events pause recovery") && ok;
		game.inEvent = false;
		for (bool* abnormal : { &partner->frozen, &partner->petrified })
		{
			*abnormal = true;
			partner->updatePartnerRecovery(10000);
			ok = check(partner->life == 12 && partner->thew == 14 && partner->mana == 13,
				"freeze and petrification pause all recovery") && ok;
			*abnormal = false;
			partner->updatePartnerRecovery(5000);
			ok = check(partner->life == 12, "clearing an abnormal state starts a fresh quiet period") && ok;
		}
		auto recoveryEnemy = std::make_shared<NPC>();
		recoveryEnemy->kind = nkBattle;
		recoveryEnemy->relation = nrHostile;
		recoveryEnemy->life = 100;
		partner->currentCombatTarget = recoveryEnemy;
		partner->updatePartnerRecovery(10000);
		ok = check(partner->life == 12, "a live combat target blocks recovery") && ok;
		partner->currentCombatTarget.reset();
		partner->haveAsyncDest = true;
		partner->updatePartnerRecovery(10000);
		ok = check(partner->life == 12, "script-directed movement blocks recovery") && ok;
		partner->haveAsyncDest = false;
		game.global.data.NPCAI = false;
		partner->updatePartnerRecovery(10000);
		ok = check(partner->life == 12, "disabled NPC AI does not recover") && ok;
		game.global.data.NPCAI = true;
		partner->life = partner->thew = partner->mana = 99;
		partner->updatePartnerRecovery(15000);
		ok = check(partner->life == 100 && partner->thew == 100 && partner->mana == 100,
			"long game frames clamp all recovery to effective maxima") && ok;
		partner->life = 99;
		partner->updatePartnerRecovery(0);
		ok = check(partner->life == 99, "paused game time and cleared full-value fractions cannot heal") && ok;
		partner->lifeMax = 3;
		partner->life = 1;
		partner->resetPartnerRecovery();
		partner->updatePartnerRecovery(5000);
		for (int i = 0; i < 20; ++i) partner->updatePartnerRecovery(1000);
		ok = check(partner->life == 2, "fractional recovery works for low maxima") && ok;
		partner->lifeMax = 100;
		partner->kind = nkNormal;
		ok = check(partner->setKindAndRelation(nkPartner, nrFriendly)
			&& partner->life == 100 && partner->thew == 100 && partner->mana == 100, "joining refills resources") && ok;
		partner->life = 25;
		partner->setKindAndRelation(nkPartner, nrFriendly);
		ok = check(partner->life == 25, "repeating membership does not heal") && ok;
		partner->setKindAndRelation(nkNormal, nrFriendly);
		partner->setKindAndRelation(nkPartner, nrFriendly);
		ok = check(partner->life == 100, "real rejoining refills again") && ok;
		partner->life = 0;
		partner->finishPartnerJoin();
		ok = check(partner->life == 0, "joining never revives a dead partner") && ok;
		partner->life = 25;
		game.npcManager->addNPC("fresh.ini", 10, 10, 0);
		const auto fresh = game.npcManager->findNPC("Fresh").front();
		ok = check(fresh->life == 90 && fresh->mana == 70 && fresh->thew == 80, "resource spawn is a real join") && ok;
		ok = check(game.partnerManager.save(0) && game.partnerManager.load(0), "ordinary partner save/load succeeds") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(partner->life == 25, "ordinary reload preserves current resources") && ok;
		partner->setPosition({ 1, 1 });
		game.inEvent = true;
		ok = check(!partner->tryRegroupWithPlayer(), "regroup cannot bypass scripts") && ok;
		game.inEvent = false;
		ok = check(!partner->canDoAction(acWalk) && !partner->canDoAction(acAWalk)
			&& partner->tryRegroupWithPlayer()
			&& game.map->calDistance(partner->getPosition(), game.player->getPosition()) <= 3, "distant normal follower regroups") && ok;
		partner->setPosition({ 1, 1 });
		partner->disableMoveMilliseconds = 1000;
		ok = check(!partner->tryRegroupWithPlayer(), "regroup still respects an explicit movement lock") && ok;
		partner->disableMoveMilliseconds = 0;
		partner->isPartnerBlockingPlayer = true;
		ok = check(!partner->tryRegroupWithPlayer(), "stationary partner is not teleported") && ok;
		partner->isPartnerBlockingPlayer = false;
		game.global.feature.partnerCharacterSystem = true;
		partner->canEquip = 0;
		ok = check(partner->canChangePartnerEquipment(), "registered partner can equip without CanEquip") && ok;
		const int bagIndex = game.goodsManager.storeBegin();
		auto& item = game.goodsManager.goodsList[bagIndex];
		item.iniFile = "head.ini";
		item.number = 1;
		item.goods = std::make_shared<Goods>();
		item.goods->initFromIni("head.ini");
		ok = check(game.partnerManager.equipOnePlayerGoodsOnPartner(partner, bagIndex, 0), "registered partner equips inventory item") && ok;
		partner->exp = 45;
		partner->npcLevelIni = "level-test.ini";
		ok = check(game.partnerManager.saveCharacterSnapshots(), "character and equipment snapshots save") && ok;
		INIReader character(SaveFileManager::CurrentPath() + "player1.ini");
		INIReader equipment(SaveFileManager::CurrentPath() + "goods1.ini");
		ok = check(character.GetInteger("Init", "Exp", 0) == 45 && character.GetInteger("Init", "Money", 0) == 123
			&& character.GetInteger("Init", "LifeMax", 0) == 100
			&& equipment.Get(std::to_string(game.goodsManager.equipIndex(0) + 1), "IniFile", "") == "head.ini",
			"snapshot preserves player-only fields and excludes equipment maxima") && ok;
		partner->setKindAndRelation(nkNormal, nrFriendly);
		partner->exp = 9999;
		partner->headEquip.clear();
		partner->updateEquipmentAttributes(false);
		partner->setKindAndRelation(nkPartner, nrFriendly);
		ok = check(partner->exp == 45 && partner->headEquip == "head.ini" && partner->life == 140,
			"same-level rejoin restores experience and equipment, then refills") && ok;
		partner->life = 30;
		ok = check(game.partnerManager.save(0) && game.partnerManager.load(0), "new-sword partner reload") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(partner->life == 30 && partner->getLifeMax() == 140 && partner->exp == 45,
			"new-sword reload neither heals nor doubles equipment") && ok;
		const std::string headSlot = std::to_string(game.goodsManager.equipIndex(0) + 1);
		INIReader stackedEquipment = equipment;
		stackedEquipment.SetInteger(headSlot, "Number", 4);
		ok = check(stackedEquipment.saveToFile(SaveFileManager::CurrentPath() + "goods1.ini")
			&& game.partnerManager.saveCharacterSnapshots(), "snapshot migrates legacy stacked companion equipment") && ok;
		INIReader normalizedEquipment(SaveFileManager::CurrentPath() + "goods1.ini");
		const std::string firstBagSlot = std::to_string(game.goodsManager.storeBegin() + 1);
		ok = check(normalizedEquipment.GetInteger(headSlot, "Number", 0) == 1
			&& normalizedEquipment.Get(firstBagSlot, "IniFile", "") == "head.ini"
			&& normalizedEquipment.GetInteger(firstBagSlot, "Number", 0) == 3
			&& partner->life == 30, "companion snapshot preserves surplus copies and current life") && ok;
		for (int i = game.goodsManager.storeBegin(); i <= game.goodsManager.storeEnd(); ++i)
		{
			stackedEquipment.Set(std::to_string(i + 1), "IniFile", "occupied.ini");
			stackedEquipment.SetInteger(std::to_string(i + 1), "Number", 1);
		}
		ok = check(stackedEquipment.saveToFile(SaveFileManager::CurrentPath() + "goods1.ini")
			&& game.partnerManager.saveCharacterSnapshots(), "a full companion record retains its old surplus while saving") && ok;
		INIReader fullEquipment(SaveFileManager::CurrentPath() + "goods1.ini");
		ok = check(fullEquipment.GetInteger(headSlot, "Number", 0) == 4
			&& !game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 0)
			&& partner->headEquip == "head.ini" && game.goodsManager.getItemNum("head.ini") == 0,
			"unresolved companion surplus is preserved and blocks unequip before inventory changes") && ok;
		ok = equipment.saveToFile(SaveFileManager::CurrentPath() + "goods1.ini") && ok;
		for (int firstOperation = 0; firstOperation < 2; ++firstOperation)
		{
			INIReader legacy;
			legacy.SetInteger("Head", "Count", 1);
			partner->saveToIni(&legacy, "Partner000");
			legacy.Set("Partner000", "HeadEquip", "");
			legacy.SetInteger("Partner000", "Life", 30);
			legacy.SetInteger("Partner000", "Thew", 21);
			legacy.SetInteger("Partner000", "Mana", 12);
			ok = legacy.saveToFile(SaveFileManager::CurrentPath() + "partner0.ini") && ok;
			ok = writeSave(GLOBAL_INI, "[Save]\nEngineVersion=1.1.4\n") && ok;
			ok = check(game.partnerManager.load(0), "legacy companion load imports the character equipment record") && ok;
			partner = game.npcManager->findNPC("Registered").front();
			ok = check(partner->headEquip == "head.ini" && partner->getLifeMax() == 140
				&& partner->life == 30 && partner->thew == 21 && partner->mana == 12,
				"legacy equipment migration preserves all current resource values") && ok;
			if (firstOperation == 0)
			{
				ok = check(game.partnerManager.save(0), "first legacy save succeeds") && ok;
			}
			else
			{
				game.scriptAPI.playerChange(1);
				ok = check(game.global.data.characterIndex == 1 && game.goodsManager.getItemNum("head.ini") == 1,
					"first legacy protagonist change retains exactly one equipped item") && ok;
				game.scriptAPI.playerChange(0);
			}
			INIReader savedEquipment(SaveFileManager::CurrentPath() + "goods1.ini");
			ok = check(savedEquipment.Get(headSlot, "IniFile", "") == "head.ini"
				&& savedEquipment.GetInteger(headSlot, "Number", 0) == 1,
				"first legacy writeback never clears equipment") && ok;
		}
		INIReader incompleteLegacy(SaveFileManager::CurrentPath() + "partner0.ini");
		incompleteLegacy.SetInteger("Partner000", "Level", 0);
		ok = incompleteLegacy.saveToFile(SaveFileManager::CurrentPath() + "partner0.ini") && ok;
		ok = check(game.partnerManager.load(0), "legacy attributes and equipment can both be restored") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(partner->level == 1 && partner->life == 140 && partner->thew == 100 && partner->mana == 100,
			"actual attribute restoration refills only after legacy equipment is included") && ok;
		ok = writeSave("goods1.ini", "[Head]\nCount=1\n[" + headSlot + "]\nIniFile=missing.ini\nNumber=1\n") && ok;
		ok = check(game.partnerManager.load(0), "invalid legacy equipment retains the companion instead of discarding the party") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(!partner->canChangePartnerEquipment() && !game.partnerManager.saveCharacterSnapshots(),
			"unresolved legacy equipment blocks destructive writeback and inventory transfers") && ok;
		const auto execute = [&](const std::string& source)
		{
			auto bytes = std::make_unique<char[]>(source.size());
			std::copy(source.begin(), source.end(), bytes.get());
			return game.script.runScript(bytes, static_cast<int>(source.size()));
		};
		for (const std::string& command : { "setnpckind('Registered',1)", "setnpcrelation('Registered',1)",
			"setnpckind('',1)", "addnpcproperty('Registered','Kind',-2)" })
		{
			game.scriptNPC = partner;
			game.varList.setInteger("DepartureContinued", 0);
			ok = check(execute(command + "; assign('DepartureContinued',1)") != LUA_OK
				&& game.varList.getInteger("DepartureContinued") == 0
				&& partner->kind == nkPartner && partner->relation == nrFriendly,
				"failed partner writeback stops the Lua scene and preserves membership") && ok;
		}
		game.scriptNPC.reset();
		game.varList.setInteger("DepartureContinued", 0);
		ok = check(execute("pcall(setnpckind,'Registered',1); assign('DepartureContinued',1)") != LUA_OK
			&& game.varList.getInteger("DepartureContinued") == 0,
			"catching a departure error cannot execute another registered command") && ok;
		ok = check(execute("pcall(setnpckind,'Registered',1); return") != LUA_OK,
			"catching a departure error cannot report the scene as completed") && ok;
		ok = write(root / "script/common/departure-child.txt", "setnpckind('Registered',1)") && ok;
		for (const std::string& command : { "runscript('departure-child.txt')",
			"randrun('DepartureChance','departure-child.txt','departure-child.txt')" })
		{
			game.varList.setInteger("DepartureContinued", 0);
			ok = check(execute(command + "; assign('DepartureContinued',1)") != LUA_OK
				&& game.varList.getInteger("DepartureContinued") == 0,
				"failed departure in a child script also stops its parent scene") && ok;
		}
		ok = check(execute("assign('AfterDepartureFailure',1)") == LUA_OK
			&& game.varList.getInteger("AfterDepartureFailure") == 1,
			"a failed departure does not poison the next independent script") && ok;
		ok = check(!game.saveGame(0), "unresolved equipment also rejects a complete save") && ok;
		INIReader rejectedSave(SaveFileManager::CurrentPath() + GLOBAL_INI);
		ok = check(rejectedSave.Get("Save", "EngineVersion", "") == "1.1.4",
			"failed migration never advances metadata past the legacy equipment boundary") && ok;
		ok = equipment.saveToFile(SaveFileManager::CurrentPath() + "goods1.ini") && ok;
		ok = check(game.partnerManager.load(0), "valid legacy equipment can be loaded again") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(game.saveGame(0), "complete save succeeds after legacy equipment is restored") && ok;
		INIReader migratedSave(SaveFileManager::CurrentPath() + GLOBAL_INI);
		ok = check(migratedSave.Get("Save", "EngineVersion", "") == JxqyBuildVersion::EngineVersion, "successful migration advances existing save metadata") && ok;
		ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(partner, 0)
			&& game.partnerManager.save(0) && game.partnerManager.load(0), "deliberately unequipped new save reloads") && ok;
		partner = game.npcManager->findNPC("Registered").front();
		ok = check(partner->headEquip.empty() && game.goodsManager.getItemNum("head.ini") == 1,
			"new saves do not resurrect removed equipment or duplicate inventory") && ok;
		ok = check(game.partnerManager.equipOnePlayerGoodsOnPartner(partner, bagIndex, 0), "restore equipment for subsequent round trips") && ok;
		auto shared = addPartner(game, "Shared");
		auto killer = addPartner(game, "Killer");
		killer->canLevelUp = 1;
		auto other = addPartner(game, "Other");
		other->canLevelUp = 1;
		game.player->levelUpExp = 100000;
		game.player->exp = 0;
		auto enemy = std::make_shared<NPC>();
		enemy->kind = nkBattle;
		enemy->relation = nrHostile;
		enemy->exp = 10;
		enemy->awardDefeatedNpcExperience(nullptr, killer);
		const int award = game.player->exp;
		ok = check(award > 0 && killer->exp == award && other->exp == 0 && shared->exp == award,
			"registered party shares once while only the eligible unregistered killer grows") && ok;
		enemy->awardDefeatedNpcExperience(nullptr, killer);
		ok = check(game.player->exp == award, "same death cannot award twice") && ok;
		game.global.feature.partnerCharacterSystem = false;
		enemy->defeatedExperienceAwarded = false;
		killer->canLevelUp = 0;
		enemy->awardDefeatedNpcExperience(nullptr, killer);
		ok = check(killer->exp == award && shared->exp == award && game.player->exp == award * 2,
			"common mode respects CanLevelUp and has no team sharing") && ok;
		killer->canLevelUp = 1;
		for (int route = 0; route < 4; ++route)
		{
			auto victim = std::make_shared<TestNPC>();
			victim->kind = nkBattle;
			victim->relation = nrHostile;
			victim->life = 1;
			victim->lifeMax = 100;
			victim->exp = 10;
			victim->noAddBody = true;
			auto effect = std::make_shared<Effect>();
			effect->user = killer;
			effect->launcherKind = lkFriend;
			effect->damage = 10000;
			effect->level = 1;
			const int before = game.player->exp;
			if (route == 0) victim->hurt(effect, 0);
			else if (route == 1) victim->directHurt(effect);
			else if (route == 2)
			{
				victim->poisoned = true;
				victim->poisonedLastTime = 1000;
				victim->poisonedBy = killer;
				victim->tick(250);
			}
			else
			{
				auto summon = std::make_shared<NPC>();
				auto ownership = std::make_shared<Effect>();
				ownership->user = killer;
				summon->summonedByMagicEffect = ownership;
				effect->user = summon;
				victim->directHurt(effect);
			}
			ok = check(victim->life <= 0 && game.player->exp == before + award,
				"normal, direct, poison and summoned kills share reward attribution") && ok;
			victim->awardDefeatedNpcExperience(effect);
			ok = check(game.player->exp == before + award, "lethal damage settles only once") && ok;
		}
		auto fallen = addPartner(game, "Fallen");
		fallen->life = 0;
		game.npcManager->removeNPCOnlyFromList(fallen);
		auto lingering = std::make_shared<Effect>();
		lingering->user = fallen;
		lingering->launcherKind = lkFriend;
		auto lingeringVictim = std::make_shared<NPC>();
		lingeringVictim->relation = nrHostile;
		lingeringVictim->exp = 10;
		const int beforeLingering = game.player->exp;
		lingeringVictim->awardDefeatedNpcExperience(lingering);
		ok = check(game.player->exp == beforeLingering + award && fallen->exp == 0,
			"a fallen partner's outstanding attack still credits the player without growing the dead partner") && ok;
		fallen->kind = nkBattle;
		lingeringVictim->defeatedExperienceAwarded = false;
		lingeringVictim->awardDefeatedNpcExperience(lingering);
		ok = check(game.player->exp == beforeLingering + award, "ordinary friendly fighters are not companion killers") && ok;
		game.global.feature.partnerCharacterSystem = true;
		shared->levelUpExp = 100000;
		for (int route = 0; route < 4; ++route)
		{
			auto ownership = std::make_shared<Effect>();
			ownership->user = route < 2 ? std::static_pointer_cast<NPC>(game.player) : killer;
			ownership->magic.npcFile = "summon.ini";
			ownership->magic.maxCount = 10;
			ok = check(ownership->beginSummon({ 10, 10 }), "create a real summon for delayed rewards") && ok;
			auto summon = ownership->summonedNPC.lock();
			if (summon == nullptr) continue;
			auto projectile = std::make_shared<Effect>();
			projectile->user = summon;
			projectile->launcherKind = lkFriend;
			projectile->damage = 10000;
			projectile->level = 1;
			auto poisonVictim = std::make_shared<TestNPC>();
			poisonVictim->kind = nkBattle;
			poisonVictim->relation = nrHostile;
			poisonVictim->life = 1;
			poisonVictim->lifeMax = 100;
			poisonVictim->exp = 10;
			poisonVictim->noAddBody = true;
			poisonVictim->poisoned = true;
			poisonVictim->poisonedLastTime = 1000;
			poisonVictim->rememberPoisonSource(summon);
			if (route % 2 == 1)
			{
				INIReader poisonSave;
				poisonVictim->saveToIni(&poisonSave, "Victim");
				poisonVictim = std::make_shared<TestNPC>();
				poisonVictim->initFromIni(&poisonSave, "Victim");
				ok = check(!poisonVictim->poisonedByCharacterName.empty(),
					"poison persistence records the summon owner rather than the temporary summon") && ok;
			}
			if (route % 2 == 0)
			{
				summon->res.death.imagePackage = std::make_shared<IMPImage>();
				summon->res.death.imagePackage->directions = 8;
				summon->res.death.imagePackage->interval = 100;
				summon->res.death.imagePackage->frame.resize(8);
				summon->life = 0;
				summon->beginDie();
			}
			else ownership->clearSummonedNPC(true);
			game.npcManager->removeNPCOnlyFromList(summon);
			ownership.reset();
			ok = check(summon->summonedByMagicEffect.expired() && projectile->user.lock() == summon,
				"summon cleanup removes the live link without replacing the actual attack caster") && ok;
			const int playerBefore = game.player->exp;
			const int partnerBefore = shared->exp;
			auto projectileVictim = std::make_shared<NPC>();
			projectileVictim->kind = nkBattle;
			projectileVictim->relation = nrHostile;
			projectileVictim->life = 1;
			projectileVictim->exp = 10;
			projectileVictim->directHurt(projectile);
			projectile.reset();
			summon.reset();
			poisonVictim->tick(250);
			if (game.player->exp != playerBefore + award * 2 || shared->exp != partnerBefore + award * 2)
			{
				std::cerr << "summon route=" << route << " player delta=" << game.player->exp - playerBefore
					<< " partner delta=" << shared->exp - partnerBefore << " expected=" << award * 2
					<< " poison source=" << poisonVictim->poisonedByCharacterName << '\n';
			}
			ok = check(game.player->exp == playerBefore + award * 2 && shared->exp == partnerBefore + award * 2,
				"player and partner summons retain projectile and poison rewards after death or expiration") && ok;
		}
		ok = checkSummonAttackPersistence(game, shared, killer, award) && ok;
		killer->attack = 50;
		killer->exp = 0;
		killer->level = 1;
		killer->levelUpExp = 100;
		killer->lifeMax = 100;
		killer->addPartnerExperience(250);
		ok = check(killer->level == 3 && killer->attack == 60 && killer->life == 140,
			"multiple level gains preserve bonuses and refill resources") && ok;
		killer->npcLevelList.clear();
		killer->level = 1;
		killer->addPartnerExperience(1000);
		ok = check(killer->level == 1, "missing level table does not force upgrades") && ok;
		for (const auto* table : { "missing-next.ini", "empty-next.ini", "last-level.ini" })
		{
			killer->level = 1;
			killer->levelUpExp = 100;
			killer->exp = 0;
			killer->lifeMax = 100;
			killer->life = 17;
			killer->loadLevel(table);
			killer->addPartnerExperience(250);
			const bool validLastLevel = std::string(table) == "last-level.ini";
			ok = check(validLastLevel ? (killer->level == 2 && killer->life == 120 && killer->levelUpExp == 0)
				: (killer->level == 1 && killer->life == 17),
				"missing or empty target records never upgrade or refill; a valid final level may have a zero next threshold") && ok;
		}
		auto healer = addPartner(game, "Healer");
		healer->life = 10;
		healer->res.magic.imagePackage = std::make_shared<IMPImage>();
		healer->res.magic.imagePackage->directions = 8;
		healer->res.magic.imagePackage->interval = 100;
		healer->res.magic.imagePackage->frame.resize(8);
		healer->magicToUseWhenLifeLow = std::make_shared<Magic>();
		healer->magicToUseWhenLifeLow->loadSucceeded = true;
		healer->magicToUseWhenLifeLow->level[1].moveKind = mmkPoint;
		game.global.data.PartnerCombat = false;
		ok = check(!game.npcManager->scheduleBattleAction(healer), "healer respects partner combat switch") && ok;
		game.global.data.PartnerCombat = true;
		ok = check(game.npcManager->scheduleBattleAction(healer) && healer->isMagicing(),
			"configured low-life spell works without normal attack assets") && ok;
		game.global.feature.partnerCharacterSystem = true;
		game.global.feature.sharePartnerDrugEffects = true;
		partner->life = 10;
		partner->thew = 0;
		partner->mana = 0;
		auto& drug = game.goodsManager.goodsList[bagIndex];
		drug.iniFile = "drug.ini";
		drug.number = 2;
		drug.goods = std::make_shared<Goods>();
		drug.goods->kind = gkDrug;
		drug.goods->life = 20;
		drug.goods->thew = 10;
		drug.goods->mana = 15;
		drug.goods->lifeMax = 5;
		const int previousMaximum = partner->lifeMax;
		game.player->life = game.player->getLifeMax();
		ok = check(game.goodsManager.useItem(bagIndex) && drug.number == 1
			&& partner->life == 30 && partner->thew == 10 && partner->mana == 15 && partner->lifeMax == previousMaximum,
			"full player can share instant medicine without duplicating permanent gains") && ok;
		drug.goods->followPartnerHasDrugEffect = 1;
		ok = check(game.goodsManager.useItem(bagIndex) && partner->life == 50 && partner->lifeMax == previousMaximum + 5,
			"explicit medicine sharing retains permanent effects without duplicate application") && ok;
		for (int effect = 1; effect <= 3; ++effect)
		{
			drug.iniFile = "cure.ini";
			drug.number = 1;
			drug.goods = std::make_shared<Goods>();
			drug.goods->kind = gkDrug;
			drug.goods->effectType = effect;
			drug.goods->fighterFriendHasDrugEffect = 1;
			drug.goods->followPartnerHasDrugEffect = 1;
			partner->frozen = partner->poisoned = partner->petrified = true;
			ok = check(game.goodsManager.useItem(bagIndex) && !game.goodsManager.goodsListExists(bagIndex)
				&& partner->frozen == (effect != 1) && partner->poisoned == (effect != 2)
				&& partner->petrified == (effect != 3), "one shared medicine cures only its configured state") && ok;
		}
		partner->frozen = partner->poisoned = partner->petrified = false;
		const int partnerMaximum = partner->getLifeMax();
		const int partnerAttack = partner->getAttack();
		partner->setKindAndRelation(nkNormal, nrFriendly);
		game.npcManager->removeNPCOnlyFromList(partner);
		game.scriptAPI.playerChange(1);
		ok = check(game.global.data.characterIndex == 1 && game.player->exp == partner->exp
			&& game.player->getLifeMax() == partnerMaximum && game.player->getAttack() == partnerAttack
			&& game.goodsManager.getItemNum("head.ini") == 1,
			"changing to a departed partner restores grown attributes and one copy of equipment") && ok;
		game.player->exp += 7;
		const int switchedExperience = game.player->exp;
		game.scriptAPI.playerChange(0);
		game.npcManager->addNPC(partner);
		partner->setKindAndRelation(nkPartner, nrFriendly);
		ok = check(game.global.data.characterIndex == 0 && partner->exp == switchedExperience
			&& partner->getLifeMax() == partnerMaximum && partner->headEquip == "head.ini",
			"returning from protagonist retains same-level experience and equipment") && ok;
		game.npcManager->freeResource();
		ok = checkLearnedPartnerMagic(game, root) && ok;
	}
	{
		GameManager game;
		game.global.data.characterIndex = 0;
		auto neutral = addPartner(game, "Neutral");
		neutral->setKindAndRelation(nkPartner, nrNeutral);
		neutral->canEquip = 1;
		neutral->canLevelUp = 1;
		neutral->life = neutral->thew = neutral->mana = 10;
		ok = check(neutral->canChangePartnerEquipment() && !neutral->isLivingPartner(),
			"explicit neutral equipment permission is independent from friendly partner mechanics") && ok;
		neutral->updatePartnerRecovery(15000);
		neutral->addPartnerExperience(1000);
		ok = check(neutral->life == 10 && neutral->thew == 10 && neutral->mana == 10
			&& neutral->exp == 0 && neutral->level == 1,
			"allowing neutral equipment does not grant recovery or partner experience") && ok;
		neutral->canEquip = 0;
		ok = check(!neutral->canChangePartnerEquipment(), "neutral followers without equipment permission remain read-only") && ok;
		neutral->canEquip = 1;
		neutral->headEquip = "head.ini";
		neutral->updateEquipmentAttributes(false);
		game.partnerManager.extractPartnerListFromNPCManager();
		ok = check(game.partnerManager.findPartnersFromNPCManager().empty(), "neutral partner is carried outside the map list") && ok;
		game.partnerManager.transferPartnerListToNPCManager();
		ok = check(game.partnerManager.isActivePartner(neutral) && neutral->relation == nrNeutral
			&& neutral->headEquip == "head.ini", "neutral transfer preserves identity, relation and equipment") && ok;
		ok = check(game.partnerManager.save(0) && game.partnerManager.load(0), "neutral equipped companion saves and reloads") && ok;
		const auto reloaded = game.partnerManager.findPartnersFromNPCManager();
		ok = check(reloaded.size() == 1 && reloaded.front()->relation == nrNeutral
			&& reloaded.front()->canChangePartnerEquipment() && reloaded.front()->headEquip == "head.ini",
			"neutral equipment permission and worn item survive the existing partner format") && ok;
		if (!reloaded.empty())
		{
			neutral = reloaded.front();
			game.global.feature.partnerCharacterSystem = true;
			neutral->npcName = "Registered";
			neutral->canEquip = 0;
			ok = check(neutral->getPartnerCharacterIndex() == 1 && neutral->canChangePartnerEquipment(),
				"registered neutral partners can equip without CanEquip") && ok;
			ok = writeSave("player1.ini", "[Init]\nName=Registered\nLevel=20\nLife=400\nLifeMax=500\nAttack=222\nMoney=777\n") && ok;
			ok = writeSave("goods1.ini", "[Head]\nCount=0\n") && ok;
			ok = check(game.partnerManager.saveCharacterSnapshot(neutral), "neutral registered equipment record saves") && ok;
			INIReader character(SaveFileManager::CurrentPath() + "player1.ini");
			INIReader equipment(SaveFileManager::CurrentPath() + "goods1.ini");
			const std::string headSlot = std::to_string(game.goodsManager.equipIndex(0) + 1);
			ok = check(equipment.Get(headSlot, "IniFile", "") == "head.ini"
				&& equipment.GetInteger(headSlot, "Number", 0) == 1
				&& character.GetInteger("Init", "Level", 0) == 20
				&& character.GetInteger("Init", "Life", 0) == 400
				&& character.GetInteger("Init", "Attack", 0) == 222
				&& character.GetInteger("Init", "Money", 0) == 777,
				"neutral equipment writes back without replacing the registered character's attributes") && ok;
			neutral->headEquip.clear();
			neutral->updateEquipmentAttributes(false);
			ok = check(neutral->setKindAndRelation(nkPartner, nrFriendly) && neutral->headEquip.empty()
				&& neutral->level == 20, "becoming friendly retains a neutral companion's deliberate unequip") && ok;
			ok = check(neutral->setKindAndRelation(nkNormal, nrNeutral), "leave before joining as a neutral partner") && ok;
			neutral->level = 1;
			neutral->attack = 7;
			neutral->lifeMax = neutral->thewMax = neutral->manaMax = 100;
			neutral->life = 70;
			neutral->thew = 11;
			neutral->mana = 12;
			ok = writeSave("goods1.ini", "[Head]\nCount=1\n[" + headSlot + "]\nIniFile=head.ini\nNumber=1\n") && ok;
			ok = check(neutral->setKindAndRelation(nkPartner, nrNeutral)
				&& neutral->canChangePartnerEquipment() && neutral->canEquip == 0
				&& neutral->headEquip == "head.ini" && neutral->getLifeMax() == 540
				&& neutral->level == 20 && neutral->attack == 222
				&& neutral->life == 70 && neutral->thew == 11 && neutral->mana == 12,
				"neutral joining restores character growth and equipment without healing") && ok;
			game.global.feature.partnerCharacterSystem = false;
			ok = check(!neutral->canChangePartnerEquipment(), "disabled restoration retains explicit neutral equipment permission") && ok;
			game.global.feature.partnerCharacterSystem = true;
			neutral->characterEquipmentSynchronized = false;
			ok = check(!neutral->canChangePartnerEquipment(), "unresolved registered neutral equipment remains protected") && ok;
			neutral->characterEquipmentSynchronized = true;
			neutral->life = 0;
			ok = check(!neutral->canChangePartnerEquipment(), "dead registered neutral partners cannot equip") && ok;
			neutral->life = 70;
			ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(neutral, 0)
				&& neutral->headEquip.empty() && game.goodsManager.getItemNum("head.ini") == 1,
				"registered neutral partners return one worn item to the shared bag") && ok;
			ok = check(neutral->setKindAndRelation(nkPartner, nrNeutral) && neutral->headEquip.empty()
				&& neutral->life == 30, "repeating neutral membership does not restore deliberately removed equipment") && ok;
			ok = check(neutral->setKindAndRelation(nkNormal, nrNeutral), "neutral departure saves equipment without CanEquip") && ok;
			INIReader departedEquipment(SaveFileManager::CurrentPath() + "goods1.ini");
			ok = check(departedEquipment.Get(headSlot, "IniFile", "").empty()
				&& departedEquipment.GetInteger(headSlot, "Number", -1) == 0
				&& neutral->setKindAndRelation(nkPartner, nrNeutral) && neutral->headEquip.empty(),
				"neutral departure and rejoining retain deliberate unequip in the character record") && ok;
			const int bagIndex = game.goodsManager.storeBegin();
			ok = check(game.partnerManager.equipOnePlayerGoodsOnPartner(neutral, bagIndex, 0)
				&& neutral->headEquip == "head.ini" && game.goodsManager.getItemNum("head.ini") == 0,
				"registered neutral partners equip exactly one shared inventory item") && ok;
			game.partnerManager.extractPartnerListFromNPCManager();
			game.partnerManager.transferPartnerListToNPCManager();
			ok = check(neutral->headEquip == "head.ini" && neutral->canChangePartnerEquipment(),
				"registered neutral equipment survives a map transfer") && ok;
			ok = writeSave(GLOBAL_INI, std::string("[Save]\nEngineVersion=") + JxqyBuildVersion::EngineVersion + "\n") && ok;
			ok = check(game.partnerManager.save(0), "registered neutral equipment saves through the existing partner format") && ok;
			ok = writeSave("goods1.ini", "[Head]\nCount=0\n") && ok;
			ok = check(game.partnerManager.load(0), "registered neutral partner reloads") && ok;
			neutral = game.npcManager->findNPC("Registered").front();
			ok = check(neutral->headEquip == "head.ini" && neutral->canChangePartnerEquipment()
				&& neutral->life == 70 && neutral->level == 20 && neutral->attack == 222,
				"ordinary neutral loading trusts partner equipment slots and preserves current attributes") && ok;
			ok = check(game.partnerManager.unequipPartnerGoodsToPlayerBag(neutral, 0)
				&& neutral->setKindAndRelation(nkPartner, nrFriendly) && neutral->headEquip.empty()
				&& game.goodsManager.getItemNum("head.ini") == 1,
				"neutral to friendly transition retains a deliberate unequip without duplicating items") && ok;
			ok = check(neutral->setKindAndRelation(nkPartner, nrNeutral), "friendly partner becomes neutral") && ok;
			neutral->life = 10;
			neutral->headEquip.clear();
			neutral->updateEquipmentAttributes(false);
			INIReader legacyNeutral;
			legacyNeutral.SetInteger("Head", "Count", 1);
			neutral->saveToIni(&legacyNeutral, "Partner000");
			ok = legacyNeutral.saveToFile(SaveFileManager::CurrentPath() + "partner0.ini") && ok;
			ok = writeSave("goods1.ini", "[Head]\nCount=1\n[" + headSlot + "]\nIniFile=head.ini\nNumber=1\n") && ok;
			ok = writeSave(GLOBAL_INI, "[Save]\nEngineVersion=1.1.4\n") && ok;
			ok = check(game.partnerManager.load(0), "legacy neutral partner equipment loads") && ok;
			neutral = game.npcManager->findNPC("Registered").front();
			ok = check(neutral->headEquip == "head.ini" && neutral->life == 10 && neutral->canChangePartnerEquipment(),
				"legacy neutral equipment imports the character record without healing") && ok;
			ok = writeSave(GLOBAL_INI, std::string("[Save]\nEngineVersion=") + JxqyBuildVersion::EngineVersion + "\n") && ok;
		}
		game.npcManager->freeResource();
		game.global.feature.partnerCharacterSystem = true;
		game.global.data.characterIndex = 0;
		auto multiplierShared = addPartner(game, "Shared");
		auto multiplierKiller = addPartner(game, "MultiplierKiller");
		auto multiplierOther = addPartner(game, "MultiplierOther");
		multiplierKiller->canLevelUp = multiplierOther->canLevelUp = 1;
		multiplierKiller->level = 2;
		multiplierShared->levelUpExp = multiplierKiller->levelUpExp = 1000000;
		game.player->level = 3;
		game.player->levelUpExp = 1000000;
		for (int multiplier : { 1, 2, 3 })
		{
			Config::experienceMultiplier = multiplier;
			for (int storedExperience : { 10, 0 })
			{
				for (bool partnerKill : { false, true })
				{
					game.player->exp = multiplierShared->exp = multiplierKiller->exp = multiplierOther->exp = 0;
					auto victim = std::make_shared<NPC>();
					victim->kind = nkBattle;
					victim->relation = nrHostile;
					victim->level = 4;
					victim->exp = storedExperience;
					auto owner = partnerKill ? multiplierKiller : std::static_pointer_cast<NPC>(game.player);
					victim->awardDefeatedNpcExperience(nullptr, owner);
					const int playerAward = (storedExperience == 0 ? 12 : 10) * multiplier;
					const int killerAward = partnerKill ? (storedExperience == 0 ? 8 : 10) * multiplier : 0;
					ok = check(game.player->exp == playerAward && multiplierShared->exp == playerAward &&
						multiplierKiller->exp == killerAward && multiplierOther->exp == 0,
						"player choices scale shared and killer-owned rewards using each recipient's fallback level") && ok;
					victim->awardDefeatedNpcExperience(nullptr, owner);
					ok = check(game.player->exp == playerAward && multiplierShared->exp == playerAward &&
						multiplierKiller->exp == killerAward,
						"each multiplier still settles a defeated NPC only once") && ok;
				}
			}
		}
		game.npcManager->freeResource();
	}
	ok = checkPartnerKillExperienceSource() && ok;
	ok = checkRegisteredNeutralGrowth(root) && ok;
	ok = checkCombinedPartnerLifecycle(root) && ok;
	ok = checkPartnerSaveCompatibility(root) && ok;
	ok = checkConcurrentPartnerIsolation() && ok;
	ok = checkTemporaryPartnerLifecycle() && ok;
	ok = preparePartnerAuditResources(root) && ok;
	ok = checkScriptRelationDuringTemporaryState() && ok;
	ok = checkTemporaryRelationWriteFailure() && ok;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "story relation regression never initializes video") && ok;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "compatibility, isolation and temporary-state checks never initialize video") && ok;
	Config::experienceMultiplier = previousExperienceMultiplier;
	File::setActiveSaveNamespace("");
	File::setPlatformStateParentForTests("");
	std::error_code error;
	std::filesystem::remove_all(root, error);
	return ok;
}
