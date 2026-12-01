#include "SpatialTestQueries.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/GameManager/SaveFileManager.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <new>
#include <set>
#include <type_traits>

class MovementSpatialRuntimeTestAccess
{
  public:
    static void advance(Element &element, UTime elapsed)
    {
        element.setTime(element.getTime() + elapsed);
        element.frameTime = elapsed;
        element.onUpdate();
    }
};

namespace
{
bool check(bool condition, const char *message)
{
    if (!condition)
        std::cerr << "FAILED: " << message << '\n';
    return condition;
}

class ResourceRoot
{
  public:
    ResourceRoot() : previousRoot(File::getActiveResourceRoot()), previousNamespace(File::getActiveSaveNamespace())
    {
        path =
            std::filesystem::temp_directory_path() /
            ("jxqy-spatial-regression-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(path);
        File::setActiveResourceRoot(path.u8string());
        File::setActiveSaveNamespace("");
    }
    ~ResourceRoot()
    {
        File::setActiveResourceRoot(previousRoot);
        File::setActiveSaveNamespace(previousNamespace);
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

  private:
    std::filesystem::path path;
    std::string previousRoot;
    std::string previousNamespace;
};

template <class Base> class FrameActor : public Base
{
  public:
    bool removeDuringWait = false;
    int waitedFrames = 0;
    void advance(UTime elapsed)
    {
        MovementSpatialRuntimeTestAccess::advance(*this, elapsed);
    }

  protected:
    void onRun() override
    {
        if (removeDuringWait)
            gm->npcManager->deleteNPC(
                gm->npcManager->findNPCIndex(std::dynamic_pointer_cast<NPC>(this->getMySharedPtr())) - 1);
        while (this->logicRunning && waitedFrames < 100)
        {
            ++waitedFrames;
            gm->setTime(gm->getTime() + 50);
            advance(50);
        }
        if (this->logicRunning)
        {
            this->result |= erInitError;
            this->setRunning(false);
        }
    }
};

class FrameEffect : public Effect
{
  public:
    void advance(UTime elapsed)
    {
        MovementSpatialRuntimeTestAccess::advance(*this, elapsed);
    }
};

void prepareMap(GameManager &game)
{
    game.global.data.NPCAI = false;
    game.varList.ensureInitialized();
    game.map->data = std::make_shared<MapData>();
    game.map->data->head.width = game.map->data->head.height = 40;
    game.map->data->tile.assign(40, std::vector<MapTile>(40));
    game.map->createDataMap();
    game.player->setPosition({30, 30}, false);
}

void initializeActor(const std::shared_ptr<NPC> &actor, Point position = {4, 4})
{
    actor->kind = nkNormal;
    actor->npcName = "SpatialActor";
    actor->life = actor->lifeMax = actor->thew = actor->mana = 10000;
    actor->walkSpeed = 1;
    actor->pathFinder = pfBest;
    actor->isAIDisabled = true;
    NPCActionRes animation;
    animation.imagePackage = std::make_shared<IMPImage>();
    animation.imagePackage->directions = 8;
    animation.imagePackage->interval = 60;
    animation.imagePackage->frame.resize(48);
    actor->res.stand = actor->res.walk = actor->res.run = actor->res.jump = actor->res.hurt = animation;
    actor->setPosition(position, false);
    actor->actionManager->restartActionIgnoringTransitions(acStand);
}

std::shared_ptr<FrameActor<NPC>> addActor(GameManager &game)
{
    auto actor = std::make_shared<FrameActor<NPC>>();
    initializeActor(actor);
    game.npcManager->addNPC(actor);
    return actor;
}

std::shared_ptr<FrameActor<Player>> replacePlayer(GameManager &game)
{
    auto player = std::make_shared<FrameActor<Player>>();
    game.controller->removeChild(game.player);
    game.player = player;
    game.npcManager->setPlayer(player);
    game.controller->addChild(player);
    initializeActor(player);
    player->kind = nkPlayer;
    player->info.lifeMax = player->info.thewMax = player->info.manaMax = 10000;
    game.map->createDataMap();
    return player;
}

std::size_t allEntriesFor(const MapSpatialIndex &index, const std::shared_ptr<NPC> &actor)
{
    std::size_t entries = 0;
    index.visitNPCsInRegion({0, 0, index.width() - 1, index.height() - 1}, true,
                            [&](const auto &candidate)
                            {
                                if (candidate == actor)
                                    ++entries;
                                return SpatialVisitControl::Continue;
                            });
    return entries;
}

bool testOwnershipAndDeletion()
{
    GameManager game;
    prepareMap(game);
    auto actor = std::make_shared<FrameActor<NPC>>();
    initializeActor(actor);
    bool ok =
        check(allEntriesFor(game.map->spatialIndex, actor) == 0, "positioning an unowned NPC does not enter the scene");
    game.npcManager->addNPC(actor);
    game.npcManager->addNPC(actor);
    ok = check(game.npcManager->npcList.size() == 1 && allEntriesFor(game.map->spatialIndex, actor) == 1,
               "duplicate registration keeps one manager member and one current tile") &&
         ok;
    actor->removeDuringWait = true;
    actor->goTo({4, 10});
    ok = check(actor->waitedFrames == 0 && !actor->isSceneOwned() && actor->getPosition() == Point{4, 4} &&
                   actor->stepList.empty() && allEntriesFor(game.map->spatialIndex, actor) == 0,
               "deletion inside script movement ends its wait and removes current and reserved tiles") &&
         ok;
    actor->setPosition({8, 8}, false);
    actor->advance(1000);
    ok = check(allEntriesFor(game.map->spatialIndex, actor) == 0,
               "a retained deleted NPC cannot register itself again") &&
         ok;
    return ok;
}

bool testJumpPlacement()
{
    bool ok = true;
    for (const int mode : {0, 1, 2, 3, 4})
    {
        GameManager game;
        prepareMap(game);
        auto actor = addActor(game);
        actor->beginJump({4, 12}, true);
        const Point landing = actor->stepList.front();
        ok = check(landing == Point{4, 12} && !game.map->canWalk(landing),
                   "jump reserves its confirmed landing before takeoff") &&
             ok;
        if (mode != 0)
            actor->advance(actor->actionLastTime / 2);
        if (mode == 2)
        {
            actor->relocateTo({9, 9}, NPCRelocationReason::ScriptNPCPosition);
        }
        else if (mode == 3)
        {
            actor->advance(actor->actionLastTime * 2);
        }
        else
        {
            if (mode == 4)
            {
                auto forcedOccupant = std::make_shared<NPC>();
                forcedOccupant->setPosition(landing, false);
                game.npcManager->addNPC(forcedOccupant);
            }
            actor->actionManager->forceChangeAction(acStand);
        }
        const Point expected = mode == 0 ? Point{4, 4} : mode == 2 ? Point{9, 9} : landing;
        actor->advance(2000);
        ok = check(actor->isStanding() && actor->getPosition() == expected && actor->getOffset().is_zero() &&
                       allEntriesFor(game.map->spatialIndex, actor) == 1 &&
                       !game.map->spatialIndex.containsReservation(*actor, landing),
                   "jump interruption uses origin before takeoff, landing in air, or the explicit new position") &&
             ok;
    }
    {
        GameManager game;
        prepareMap(game);
        auto actor = addActor(game);
        auto blocker = std::make_shared<NPC>();
        blocker->setPosition({4, 12}, false);
        game.npcManager->addNPC(blocker);
        actor->beginJump({4, 12}, true);
        ok =
            check(actor->stepList.front() != blocker->getPosition(), "jump planning rejects an NPC-occupied landing") &&
            ok;
        actor->actionManager->forceChangeAction(acStand);
        game.npcManager->deleteNPC(game.npcManager->findNPCIndex(blocker) - 1);
        game.map->data->tile[8][4].obstacle = 0x62;
        actor->beginJump({4, 12}, true);
        actor->advance(actor->actionLastTime * 2);
        ok = check(actor->getPosition() == Point{4, 12} && actor->isStanding(),
                   "a large update that skips the middle animation still lands naturally") &&
             ok;
    }
    return ok;
}

bool testVisibilityLandingAndControlRemoval()
{
    bool ok = true;
    for (const bool airborne : {false, true})
    {
        GameManager game;
        prepareMap(game);
        auto actor = addActor(game);
        actor->beginJump({4, 12}, true);
        if (airborne)
            actor->advance(actor->actionLastTime / 2);
        actor->setScriptHidden(true);
        auto blocker = std::make_shared<NPC>();
        blocker->setPosition({4, 12}, false);
        game.npcManager->addNPC(blocker);
        actor->setScriptHidden(false);
        actor->actionManager->forceChangeAction(acStand);
        ok =
            check(
                actor->getPosition() == (airborne ? Point{4, 12} : Point{4, 4}) &&
                    allEntriesFor(game.map->spatialIndex, actor) == 1,
                "a lost preflight reservation cancels at origin, while an airborne jump keeps its confirmed landing") &&
            ok;
    }
    for (int state : {0, 1, 2})
    {
        GameManager game;
        prepareMap(game);
        auto actor = addActor(game);
        auto control = std::make_shared<Effect>();
        game.player->beginControlCharacter(actor, control);
        if (state == 0)
            actor->isVisibleByVariable = false;
        if (state == 1)
            actor->nowAction = acHide;
        if (state == 2)
            actor->nowAction = acDeath;
        game.camera->position = {1, 1};
        game.npcManager->deleteNPC(0);
        ok = check(game.camera->position == game.player->getPosition() && game.camera->followNPC.expired() &&
                       allEntriesFor(game.map->spatialIndex, actor) == 0,
                   "deleting an ineligible controlled actor ends its raw control binding before removing scene "
                   "membership") &&
             ok;
    }
    return ok;
}

bool testHurtVisibilityAndTransfer()
{
    bool ok = true;
    for (const bool running : {false, true})
    {
        GameManager game;
        prepareMap(game);
        auto actor = addActor(game);
        actor->kind = nkPartner;
        if (running)
            actor->beginRun({4, 12}, true);
        else
            actor->beginWalk({4, 12});
        const auto reservation = actor->getStepPositions().front();
        actor->beginHurt();
        const UTime hurtBegin = actor->actionBeginTime;
        actor->setScriptHidden(true);
        ok = check(allEntriesFor(game.map->spatialIndex, actor) == 0, "hidden Hurt actor has no map entries") && ok;
        game.map->createDataMap();
        actor->setScriptHidden(false);
        game.partnerManager.extractPartnerListFromNPCManager();
        game.partnerManager.transferPartnerListToNPCManager();
        ok = check(actor->isHurting() && actor->resumingMove && actor->actionBeginTime == hurtBegin &&
                       game.map->spatialIndex.containsReservation(*actor, reservation) &&
                       allEntriesFor(game.map->spatialIndex, actor) == 2,
                   "Hurt reservation and clock survive hide/show, rebuild and temporary partner transfer") &&
             ok;
        actor->cancelPlannedMovement();
        ok = check(actor->isHurting() && actor->actionBeginTime == hurtBegin && !actor->resumingMove,
                   "canceling saved movement preserves the ordinary Hurt visual and clock") &&
             ok;
        actor->advance(actor->actionLastTime + 1);
        ok = check(actor->getPosition() == Point{4, 4} && actor->stepList.empty() &&
                       SpatialTestQueries::countReservations(game.map->spatialIndex) == 0,
                   "Hurt cannot restore a canceled half-step") &&
             ok;
    }
    return ok;
}

std::shared_ptr<FrameEffect> makeCarry(GameManager &game)
{
    auto effect = std::make_shared<FrameEffect>();
    effect->level = 1;
    effect->doing = ekFlying;
    effect->lifeTime = 10000;
    effect->position = {12, 12};
    effect->speed = 0;
    effect->user = game.player;
    effect->magic.carryUser = 4;
    effect->carryUserActive = true;
    effect->magic.level[1].moveKind = mmkFly;
    game.effectManager->effectList.push_back(effect);
    return effect;
}

bool testDisplacementBindings()
{
    GameManager game;
    prepareMap(game);
    auto actor = addActor(game);
    auto other = std::make_shared<FrameActor<NPC>>();
    initializeActor(other, {6, 4});
    game.npcManager->addNPC(other);
    actor->beginJump({4, 12}, true);
    actor->advance(actor->actionLastTime / 2);
    auto effect = makeCarry(game);
    bool ok = check(effect->handleCarryUser4AfterHit(actor) && effect->handleCarryUser4AfterHit(other),
                    "carrying fixture attaches two real NPCs");
    effect->advance(25);
    ok = check(actor->getPosition() == Point{4, 12} && actor->hasExternalDisplacement(),
               "attachment captures its offset after completing the old jump") &&
         ok;
    actor->relocateTo({9, 9}, NPCRelocationReason::ScriptNPCPosition);
    ok = check(!effect->controlsDisplacementOf(*actor) && !actor->hasExternalDisplacement() &&
                   effect->controlsDisplacementOf(*other),
               "explicit placement detaches only the selected target synchronously") &&
         ok;
    effect->advance(25);
    ok = check(actor->getPosition() == Point{9, 9}, "the old effect cannot pull a relocated target back") && ok;
    game.npcManager->deleteNPC(game.npcManager->findNPCIndex(other) - 1);
    effect->advance(25);
    ok = check(!effect->controlsDisplacementOf(*other) && allEntriesFor(game.map->spatialIndex, other) == 0,
               "deleting a bound NPC removes the effect link and cannot recreate occupancy") &&
         ok;
    auto transport = std::make_shared<FrameEffect>();
    transport->level = 1;
    transport->magic.level[1].moveKind = mmkTransport;
    transport->user = actor;
    actor->applyTransportEffect(transport);
    actor->relocateTo(actor->getPosition(), NPCRelocationReason::ScriptNPCPosition);
    ok = check(!actor->isTransporting() && !actor->hasExternalDisplacement() && (transport->result & erLifeExhaust) &&
                   !transport->controlsDisplacementOf(*actor),
               "same-position relocation cancels transport before the next frame or save") &&
         ok;
    return ok;
}

bool testWorldSavePositions()
{
    bool ok = true;
    for (int role : {0, 1, 2})
    {
        for (bool airborne : {false, true})
        {
            GameManager game;
            prepareMap(game);
            std::shared_ptr<NPC> actor;
            std::shared_ptr<FrameActor<Player>> player;
            std::shared_ptr<FrameActor<NPC>> npc;
            if (role == 0)
                actor = player = replacePlayer(game);
            else
                actor = npc = addActor(game);
            if (role == 2)
                actor->kind = nkPartner;
            actor->beginJump({4, 12}, true);
            if (airborne)
            {
                if (player)
                    player->advance(actor->actionLastTime / 2);
                else
                    npc->advance(actor->actionLastTime / 2);
            }
            const Point before = actor->getPosition();
            const Point expected = airborne ? Point{4, 12} : Point{4, 4};
            std::string file;
            std::string section;
            bool saved = false;
            if (role == 0)
            {
                saved = player->save(7);
                file = std::string(PLAYER_INI_NAME) + "7" + PLAYER_INI_EXT;
                section = "Init";
            }
            else if (role == 1)
            {
                file = "spatial-jump.npc";
                section = "NPC000";
                saved = game.npcManager->save(file);
            }
            else
            {
                saved = game.partnerManager.save(-1);
                file = std::string(PARTNER_INI_NAME) + PARTNER_INI_EXT;
                section = "Partner000";
            }
            INIReader serialized(SaveFileManager::CurrentPath() + file);
            INIReader detached;
            actor->saveToIni(&detached, "Caster");
            ok = check(saved && serialized.GetInteger(section, "MapX", -1) == expected.x &&
                           serialized.GetInteger(section, "MapY", -1) == expected.y && actor->getPosition() == before &&
                           actor->isJumping() && detached.GetInteger("Caster", "MapX", -1) == before.x &&
                           detached.GetInteger("Caster", "MapY", -1) == before.y,
                       "all world save owners use jump origin/landing without changing live or detached-caster "
                       "coordinates") &&
                 ok;
        }
    }
    return ok;
}

bool testPlayerReloadAndPhysicalCaster()
{
    GameManager game;
    prepareMap(game);
    auto player = replacePlayer(game);
    bool ok = check(player->save(8), "save player snapshot for occupancy reload");
    player->setPosition({8, 8}, false);
    ok = check(player->load(8) && player->getPosition() == Point{4, 4} &&
                   game.map->spatialIndex.countNPCsAt({8, 8}, NPCSpatialCategory::Occupied) == 0 &&
                   allEntriesFor(game.map->spatialIndex, player) == 1,
               "reloading the same Player removes its old actual registration") &&
         ok;
    initializeActor(player);
    player->kind = nkPlayer;
    player->beginJump({4, 12}, true);
    const auto revision = player->actionManager->getActionRevision();
    ok = check(!player->load(9999) && player->isJumping() && player->actionManager->getActionRevision() == revision &&
                   game.map->spatialIndex.containsReservation(*player, {4, 12}),
               "failed player parsing preserves the existing motion and occupancy") &&
         ok;
    player->actionManager->forceChangeAction(acStand);
    auto target = addActor(game);
    target->magicForcedMove.active = true;
    target->magicForcedMove.caster = player;
    target->bounceCollisionLauncher = player;
    player->attack = 73;
    player->info.attack = 73;
    const int previousAttack = player->getAttack();
    auto outgoing = game.effectManager->captureCasterSnapshot(player);
    ok = check(outgoing != nullptr, "physical caster references alone require an outgoing character snapshot") && ok;
    if (outgoing)
    {
        game.effectManager->replaceCasterReferences(player, outgoing);
        std::weak_ptr<NPC> lifetime = outgoing;
        outgoing.reset();
        player->attack = 900;
        player->info.attack = 900;
        auto retained = std::dynamic_pointer_cast<NPC>(target->magicForcedMove.caster.lock());
        ok = check(retained && retained.get() != player.get() && retained->getAttack() == previousAttack &&
                       retained->getAttack() != player->getAttack() &&
                       target->bounceCollisionLauncher.lock() == retained,
                   "physical states retain the outgoing actor instead of reading the reused Player") &&
             ok;
        target->clearMagicForcedMoveState();
        target->clearBounceState();
        retained.reset();
        ok = check(!target->magicForcedMove.retainedCasterSnapshot && !target->bounceCollisionLauncherSnapshot,
                   "clearing physical states releases their retained caster snapshots") &&
             ok;
        ok = check(lifetime.expired(), "the outgoing snapshot expires after its final physical reference clears") && ok;
    }
    auto summon = std::make_shared<NPC>();
    summon->summonExperienceOwner = player;
    game.npcManager->addNPC(summon);
    target->magicForcedMove.caster = summon;
    auto summonOwnerSnapshot = game.effectManager->captureCasterSnapshot(player);
    game.effectManager->replaceCasterReferences(player, summonOwnerSnapshot);
    ok = check(summonOwnerSnapshot && target->magicForcedMove.caster.lock() == summon &&
                   !target->magicForcedMove.retainedCasterSnapshot &&
                   summon->getExperienceOwner() == summonOwnerSnapshot,
               "physical references to a live summon retain its identity and replace only the outgoing experience "
               "owner") &&
         ok;
    return ok;
}

enum class PhysicalMoveCompletion
{
    Natural,
    Relocate,
    Replace
};

bool testDelayedPhysicalCasterLifetime()
{
    bool ok = true;
    for (const bool forced : {false, true})
    {
        for (const auto completion :
             {PhysicalMoveCompletion::Natural, PhysicalMoveCompletion::Relocate, PhysicalMoveCompletion::Replace})
        {
            const std::string scenario = std::string(forced ? "forced" : "bounce") + "/" +
                                         (completion == PhysicalMoveCompletion::Natural    ? "natural"
                                          : completion == PhysicalMoveCompletion::Relocate ? "relocate"
                                                                                           : "replace");
            const auto verify = [&](bool condition, const char *message)
            {
                return check(condition, (scenario + ": " + message).c_str());
            };
            GameManager game;
            prepareMap(game);
            auto player = replacePlayer(game);
            auto target = addActor(game);
            target->setPosition({8, 4});
            auto projectile = std::make_shared<FrameEffect>();
            projectile->level = 1;
            projectile->doing = ekFlying;
            projectile->lifeTime = 10000;
            projectile->user = player;
            projectile->position = {8, 4};
            projectile->flyingDirection = {64, 0};
            projectile->launcherKind = lkSelf;
            projectile->magic.bounce = 120;
            projectile->magic.linkedLevel[1].bounceFly = 4;
            projectile->magic.linkedLevel[1].bounceFlySpeed = 128;
            auto ending = std::make_shared<Magic>();
            ending->loadSucceeded = true;
            ending->level[1].moveKind = mmkPoint;
            ending->level[1].lifeFrame = 10;
            projectile->magic.linkedLevel[1].bounceFlyEndMagic = ending;
            game.effectManager->effectList.push_back(projectile);
            auto outgoing = game.effectManager->captureCasterSnapshot(player);
            ok = verify(outgoing && outgoing->detachedEffectCaster, "capture an actual outgoing caster snapshot") && ok;
            game.effectManager->replaceCasterReferences(player, outgoing);
            std::weak_ptr<NPC> lifetime = outgoing;
            const NPC *identity = outgoing.get();
            outgoing.reset();
            if (forced)
                target->applyBounceFlyFromEffect(*projectile);
            else
                target->applyBounceFromEffect(*projectile);
            game.effectManager->freeResource();
            projectile.reset();
            ok = verify(!lifetime.expired() &&
                            (forced
                                 ? target->isMagicForcedMoving() &&
                                       target->magicForcedMove.caster.lock() == lifetime.lock() &&
                                       target->magicForcedMove.retainedCasterSnapshot == lifetime.lock()
                                 : target->isBouncing() && target->bounceCollisionLauncher.lock() == lifetime.lock() &&
                                       target->bounceCollisionLauncherSnapshot == lifetime.lock()),
                        "a hit after character switching retains the caster after its projectile is destroyed") &&
                 ok;
            if (completion == PhysicalMoveCompletion::Natural)
            {
                target->advance(10000);
                target->advance(10000);
                ok = verify(!target->isBouncing() && !target->isMagicForcedMoving() &&
                                !target->magicForcedMove.retainedCasterSnapshot &&
                                !target->bounceCollisionLauncherSnapshot &&
                                game.effectManager->effectList.size() == (forced ? 1u : 0u),
                            "natural completion releases the physical state and dispatches end magic once") &&
                     ok;
                if (forced && !game.effectManager->effectList.empty())
                    ok = verify(game.effectManager->effectList.front()->user.lock().get() == identity,
                                "end magic uses the outgoing caster snapshot") &&
                         ok;
                game.effectManager->freeResource();
                ok = verify(lifetime.expired(), "the snapshot expires after the final physical or end effect") && ok;
            }
            else if (completion == PhysicalMoveCompletion::Relocate)
            {
                target->relocateTo(target->getPosition(), NPCRelocationReason::ScriptNPCPosition);
                target->advance(10000);
                ok = verify(lifetime.expired() && !target->isBouncing() && !target->isMagicForcedMoving() &&
                                game.effectManager->effectList.empty(),
                            "explicit placement releases the snapshot without dispatching canceled end magic") &&
                     ok;
            }
            else
            {
                const auto previousCaster = forced ? target->magicForcedMove.caster : target->bounceCollisionLauncher;
                target->beginMagicForcedMove({16, 4}, 128, previousCaster, nullptr, 1, lkSelf, 0, 0, 0, 0);
                ok = verify(!lifetime.expired() && target->isMagicForcedMoving() &&
                                target->magicForcedMove.retainedCasterSnapshot == lifetime.lock(),
                            "replacement locks the incoming caster before clearing the old physical state") &&
                     ok;
                target->beginMagicForcedMove({18, 4}, 128, player, nullptr, 1, lkSelf, 0, 0, 0, 0);
                ok = verify(lifetime.expired() && target->magicForcedMove.caster.lock() == player &&
                                !target->magicForcedMove.retainedCasterSnapshot &&
                                game.effectManager->effectList.empty(),
                            "replacement with a live caster releases the old snapshot and keeps a weak reference") &&
                     ok;
            }
        }
    }
    return ok;
}

bool testChainedPhysicalCasterLifetime()
{
    GameManager game;
    prepareMap(game);
    auto player = replacePlayer(game);
    auto first = addActor(game);
    first->relation = nrHostile;
    auto second = addActor(game);
    second->kind = nkBattle;
    second->relation = nrHostile;
    second->setPosition({8, 4});
    first->beginMagicForcedMove({10, 4}, 128, player, nullptr, 1, lkSelf, 0, 0, 1, 2, true);
    auto outgoing = game.effectManager->captureCasterSnapshot(player);
    game.effectManager->replaceCasterReferences(player, outgoing);
    std::weak_ptr<NPC> lifetime = outgoing;
    outgoing.reset();
    first->advance(10000);
    bool ok = check(!first->isMagicForcedMoving() && first->lastMagicForcedMoveTouchTargetCount == 1 &&
                        second->isMagicForcedMoving() && !lifetime.expired() &&
                        second->magicForcedMove.caster.lock() == lifetime.lock() &&
                        second->magicForcedMove.retainedCasterSnapshot == lifetime.lock(),
                    "chained physical movement retains the outgoing caster after the parent move finishes");
    second->relocateTo(second->getPosition(), NPCRelocationReason::ScriptNPCPosition);
    ok = check(lifetime.expired(), "canceling the last chained move releases the outgoing caster") && ok;
    return ok;
}

bool testLivePhysicalCasterReferences()
{
    bool ok = true;
    for (const bool self : {false, true})
    {
        GameManager game;
        prepareMap(game);
        auto target = addActor(game);
        auto caster = self ? std::static_pointer_cast<NPC>(target) : std::static_pointer_cast<NPC>(game.player);
        target->beginMagicForcedMove({12, 4}, 128, caster, nullptr, 1, lkSelf, 0, 0, 0, 0);
        ok = check(target->isMagicForcedMoving() && target->magicForcedMove.caster.lock() == caster &&
                       !target->magicForcedMove.retainedCasterSnapshot,
                   "live and self casters remain weak in forced movement") &&
             ok;
        FrameEffect incoming;
        incoming.level = 1;
        incoming.user = caster;
        incoming.position = target->getPosition();
        incoming.flyingDirection = {64, 0};
        incoming.magic.bounce = 120;
        target->applyBounceFromEffect(incoming);
        ok = check(target->isBouncing() && target->bounceCollisionLauncher.lock() == caster &&
                       !target->bounceCollisionLauncherSnapshot,
                   "live and self casters remain weak in bounce movement") &&
             ok;
        incoming.user.reset();
        caster.reset();
        std::weak_ptr<NPC> lifetime = target;
        game.npcManager->deleteNPC(game.npcManager->findNPCIndex(target) - 1);
        target.reset();
        ok = check(lifetime.expired(), "a self caster does not keep the removed actor alive") && ok;
    }
    return ok;
}

bool testIndexOwnershipAndReuse()
{
    MapSpatialIndex index;
    index.prepareDimensions(32, 32);
    bool ok = true;
    std::aligned_storage_t<sizeof(NPC), alignof(NPC)> storage;
    for (int pass = 0; pass < 4; ++pass)
    {
        auto actor = std::shared_ptr<NPC>(new (&storage) NPC(),
                                          [](NPC *value)
                                          {
                                              value->~NPC();
                                          });
        index.registerNPC(actor);
        index.synchronizeNPC(*actor, {Point{pass + 1, 1}, Point{pass + 1, 2}});
        ok = check(index.countNPCsAt({pass + 1, 1}, NPCSpatialCategory::Occupied) == 1,
                   "same-address new ownership replaces expired registrations") &&
             ok;
        actor.reset();
    }
    std::vector<std::shared_ptr<NPC>> actors;
    for (int i = 0; i < 96; ++i)
    {
        auto actor = std::make_shared<NPC>();
        actors.push_back(actor);
        index.registerNPC(actor);
        index.synchronizeNPC(*actor, {Point{i % 24, i / 24 + 4}, Point{i % 24, i / 24 + 8}});
    }
    for (const auto &actor : actors)
        index.synchronizeNPC(*actor, {Point{5, 5}, Point{5, 6}});
    ok = check(index.countNPCsAt({5, 5}, NPCSpatialCategory::Occupied) == actors.size() &&
                   index.countNPCsAt({5, 6}, NPCSpatialCategory::Reserved) == actors.size(),
               "pool growth and converging crowds preserve one entry per registration") &&
         ok;
    index.clearTileContents();
    for (const auto &actor : actors)
        index.synchronizeNPC(*actor, {Point{6, 6}, std::nullopt});
    ok = check(index.countNPCsAt({5, 5}, NPCSpatialCategory::Occupied) == 0 &&
                   index.countNPCsAt({6, 6}, NPCSpatialCategory::Occupied) == actors.size(),
               "clearing tile contents also clears actual footprints so resynchronization writes entries back") &&
         ok;
    for (const auto &actor : actors)
        index.unregisterNPC(*actor);
    ok = check(index.countNPCsAt({6, 6}, NPCSpatialCategory::Occupied) == 0,
               "unregister uses actual stored coordinates") &&
         ok;
    return ok;
}
} // namespace

bool runMovementSpatialRuntimeTests()
{
    ResourceRoot root;
    SaveFileManager::CurrentPathScope savePath("save/spatial-regression");
    if (!savePath.valid())
        return false;
    Element::resetApplicationQuitState();
    bool ok = testOwnershipAndDeletion();
    ok = testJumpPlacement() && ok;
    ok = testVisibilityLandingAndControlRemoval() && ok;
    ok = testHurtVisibilityAndTransfer() && ok;
    ok = testDisplacementBindings() && ok;
    ok = testWorldSavePositions() && ok;
    ok = testPlayerReloadAndPhysicalCaster() && ok;
    ok = testDelayedPhysicalCasterLifetime() && ok;
    ok = testChainedPhysicalCasterLifetime() && ok;
    ok = testLivePhysicalCasterReferences() && ok;
    ok = testIndexOwnershipAndReuse() && ok;
    return ok;
}
