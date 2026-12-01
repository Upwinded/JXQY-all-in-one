#include "SpatialRuntimeFixture.h"
#include "../Image/IMP.h"
#include <array>
#include <cstring>
#include <functional>
#include <type_traits>

namespace
{
using namespace SpatialRuntimeFixture;
constexpr std::array<Role, 5> roles{Role::Player, Role::NPC, Role::Partner, Role::Controlled, Role::Summoned};

bool executeLua(Script &script, const std::string &source)
{
    auto data = std::make_unique<char[]>(source.size());
    std::memcpy(data.get(), source.data(), source.size());
    return script.runScript(data, static_cast<int>(source.size())) == 0;
}

bool writeScript(const std::string &name, const std::string &source)
{
    return writeResourceFixture("script/map/spatial-cancel/" + name, source.data(), source.size());
}

bool queueScript(GameManager &game, const std::string &name)
{
    ScriptTask task;
    task.type = stScript;
    task.scriptName = name;
    task.scriptMapName = "spatial-cancel";
    return game.addScriptTask(task);
}

bool expectScene(const Scene &scene, Point position, const std::string &context,
                 const std::vector<SpatialTestQueries::ExpectedActor> &additional = {})
{
    auto actors = additional;
    actors.push_back({scene.actor.get(), position, std::nullopt});
    if (scene.actor != scene.game.player)
        actors.push_back({scene.game.player.get(), Point{34, 34}, std::nullopt});
    return SpatialTestQueries::checkCompleteState(scene.game.map->spatialIndex, actors, {}, context);
}

template <class Base> class WaitingActor : public Base
{
  public:
    int frames = 0;
    int depth = 0;
    bool frameLimitReached = false;
    bool rejectNestedInitialization = false;
    bool recorded = false;
    Point interruptionPosition{};
    Point beforeCallback{};
    NPCRes fixtureAnimations;
    std::function<void(int)> beforeFrame;
    std::function<void()> afterFrame;

    void loadSpecialAction(const std::string &fileName) override
    {
        this->res.special = fixtureAnimations.stand;
        this->res.special.imageFile = fileName;
    }

  protected:
    bool onInitial() override
    {
        return !rejectNestedInitialization || depth == 0;
    }

    void onRun() override
    {
        ++depth;
        struct DepthScope
        {
            int &depth;
            ~DepthScope()
            {
                --depth;
            }
        } depthScope{depth};
        while (this->logicRunning && frames < 2000)
        {
            ++frames;
            if (beforeFrame)
                beforeFrame(depth);
            gm->setTime(gm->getTime() + 25);
            SpatialCoverageTestAccess::advance(*this, 25);
            const Point before = this->getPosition();
            gm->runScriptTaskList();
            if (afterFrame)
                afterFrame();
            if (!recorded && gm->varList.getInteger("InterruptionApplied") == 1)
            {
                recorded = true;
                beforeCallback = before;
                interruptionPosition = this->getPosition();
                // Restore only synthetic animation after observing the loaded position.
                this->res = fixtureAnimations;
            }
        }
        if (this->logicRunning)
        {
            frameLimitReached = true;
            this->result |= erInitError;
            this->setRunning(false);
        }
    }
};

template <class Base> std::shared_ptr<WaitingActor<Base>> replaceActor(Scene &scene)
{
    auto actor = std::make_shared<WaitingActor<Base>>();
    initializeActor(actor, {10, 12});
    actor->npcName = scene.actor->npcName;
    actor->kind = scene.actor->kind;
    actor->relation = scene.actor->relation;
    if constexpr (std::is_same<Base, Player>::value)
    {
        scene.game.controller->removeChild(scene.game.player);
        scene.game.player = actor;
        scene.game.npcManager->setPlayer(actor);
        scene.game.controller->addChild(actor);
    }
    else
    {
        scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(scene.actor) - 1);
        scene.game.npcManager->addNPC(actor);
    }
    scene.actor = actor;
    scene.game.map->createDataMap();
    scene.game.mapFolderName = "spatial-cancel";
    scene.game.global.data.mapName = "spatial-cancel.map";
    scene.game.varList.setInteger("InterruptionApplied", 0);
    scene.game.varList.setInteger("InnerFinished", 0);
    scene.game.varList.setInteger("OuterFinished", 0);
    actor->fixtureAnimations = actor->res;
    return actor;
}

bool testSynchronousPlayerCancellation()
{
    if (!writeEmptyMap())
        return false;
    bool ok = true;
    int cases = 0;
    for (const bool running : {false, true})
        for (int operation = 0; operation < 6; ++operation)
        {
            Scene scene(Role::Player);
            auto actor = replaceActor<Player>(scene);
            if (operation == 5)
                actor->disableMoveMilliseconds = 1000;
            const Point expected = operation == 1 ? Point{10, 12} : Point{22, 24};
            if (operation == 3)
            {
                scene.game.global.data.characterIndex = 0;
                if (!scene.game.player->save(1) || !scene.game.magicManager.save(1) || !scene.game.goodsManager.save(1))
                    return false;
            }
            const std::string prefix = operation == 2   ? "loadmap('spatial-coverage.map');"
                                       : operation == 3 ? "playerchange(1);"
                                                        : "";
            const std::string interrupt = prefix + "setplayerpos(" + std::to_string(expected.x) + "," +
                                          std::to_string(expected.y) +
                                          ");setplayerdir(6);assign('InterruptionApplied',1);";
            if (!writeScript("interrupt.lua", interrupt) ||
                !writeScript("nested.lua", "playergoto(14,18);assign('InnerFinished',1);"))
                return false;
            bool nestedQueued = false;
            actor->beforeFrame = [&](int depth)
            {
                if (operation == 4 && depth == 2 && !nestedQueued)
                    nestedQueued = queueScript(scene.game, "interrupt.lua");
            };
            if (!queueScript(scene.game, operation == 4 ? "nested.lua" : "interrupt.lua"))
                return false;
            scene.game.inEvent = true;
            const bool executed = executeLua(scene.game.script, std::string(running ? "playerrunto" : "playergoto") +
                                                                    "(10,18);assign('OuterFinished',1);");
            scene.game.inEvent = false;
            const std::string context = "sync-player/" + std::to_string(operation) + (running ? "/run" : "/walk");
            ok = check(executed && !actor->frameLimitReached && actor->recorded &&
                           actor->interruptionPosition == expected &&
                           scene.game.varList.getInteger("OuterFinished") == 1 &&
                           (operation != 4 || (nestedQueued && scene.game.varList.getInteger("InnerFinished") == 1)),
                       context + "/real Lua completes after cancellation") &&
                 ok;
            ok = check(actor->getPosition() == expected && actor->getOffset().is_zero() && actor->isStanding() &&
                           actor->direction == 6 && actor->stepList.empty(),
                       context + "/old wait cannot move or turn the relocated actor") &&
                 ok;
            if (operation == 1)
                ok = check(actor->beforeCallback == expected, context + "/same tile really cancels a live move") && ok;
            if (operation == 5)
                ok = check(actor->frames == 1, context + "/blocked retry wait ends in the cancellation frame") && ok;
            ok = expectScene(scene, expected, context + "/immediate") && ok;
            scene.advance(10000);
            ok = expectScene(scene, expected, context + "/old deadline") && ok;
            ++cases;
        }
    std::cout << "SPATIAL_CANCEL synchronous_player cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testSynchronousNpcCancellation()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool running : {false, true})
        {
            Scene scene(role);
            auto actor = replaceActor<NPC>(scene);
            if (!writeScript("npc-interrupt.lua", "setnpcpos('CoverageActor',22,24);setnpcdir('CoverageActor',6);"
                                                  "assign('InterruptionApplied',1);") ||
                !queueScript(scene.game, "npc-interrupt.lua"))
                return false;
            scene.game.inEvent = true;
            const bool executed =
                executeLua(scene.game.script, std::string(running ? "npcrunto" : "npcgoto") +
                                                  "('CoverageActor',10,18);assign('OuterFinished',1);");
            scene.game.inEvent = false;
            const std::string context = std::string(roleName(role)) + (running ? "/sync-run" : "/sync-walk");
            ok = check(executed && !actor->frameLimitReached && actor->recorded &&
                           scene.game.varList.getInteger("OuterFinished") == 1 &&
                           actor->interruptionPosition == Point{22, 24} && actor->getPosition() == Point{22, 24} &&
                           actor->direction == 6 && actor->isStanding(),
                       context + "/named NPC wait ends without restoring the old target") &&
                 ok;
            scene.advance(10000);
            ok = expectScene(scene, {22, 24}, context + "/old deadline") && ok;
            ++cases;
        }
    std::cout << "SPATIAL_CANCEL synchronous_npc cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testUncancelledWaits()
{
    bool ok = true;
    int cases = 0;
    for (const bool running : {false, true})
        for (int operation = 0; operation < 4; ++operation)
        {
            Scene scene(Role::Player);
            auto actor = replaceActor<Player>(scene);
            bool attempted = false;
            bool failurePreservedAction = false;
            std::shared_ptr<NPC> blocker;
            if (operation == 0 || operation == 3)
            {
                if (operation == 3)
                {
                    blocker = std::make_shared<NPC>();
                    initializeActor(blocker, {14, 18});
                    blocker->npcName = "OccupiedNestedGoal";
                    scene.game.npcManager->addNPC(blocker);
                }
                if (!writeScript("normal-nested.lua", "playergoto(14,18);assign('InnerFinished',1);") ||
                    !queueScript(scene.game, "normal-nested.lua"))
                    return false;
            }
            else
            {
                actor->beforeFrame = [&](int)
                {
                    if (attempted)
                        return;
                    attempted = true;
                    const auto revision = actor->actionManager->getActionRevision();
                    std::string reason;
                    const bool loaded =
                        operation == 1 ? scene.game.map->load("map/missing-cancel.map") : actor->load(999, &reason);
                    failurePreservedAction = !loaded && revision == actor->actionManager->getActionRevision();
                };
            }
            scene.game.inEvent = true;
            const bool executed = executeLua(scene.game.script, std::string(running ? "playerrunto" : "playergoto") +
                                                                    "(10,18);assign('OuterFinished',1);");
            scene.game.inEvent = false;
            const std::string context = "uncancelled/" + std::to_string(operation) + (running ? "/run" : "/walk");
            ok = check(executed && !actor->frameLimitReached && actor->getPosition() == Point{10, 18} &&
                           actor->isStanding() && scene.game.varList.getInteger("OuterFinished") == 1 &&
                           (operation == 0 || operation == 3 ? scene.game.varList.getInteger("InnerFinished") == 1
                                                             : attempted && failurePreservedAction),
                       context + "/normal nesting and failed preparations preserve the original wait") &&
                 ok;
            const std::vector<SpatialTestQueries::ExpectedActor> others =
                blocker ? std::vector<SpatialTestQueries::ExpectedActor>{{blocker.get(), Point{14, 18}, std::nullopt}}
                        : std::vector<SpatialTestQueries::ExpectedActor>{};
            ok = expectScene(scene, {10, 18}, context, others) && ok;
            ++cases;
        }
    std::cout << "SPATIAL_CANCEL uncancelled_waits cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testNonMovementWaits()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const auto mode : {ScriptSpecialActionMode::Replace, ScriptSpecialActionMode::Overlay})
            for (const bool deleting : {false, true})
            {
                Scene scene(role);
                auto actor = replaceActor<NPC>(scene);
                scene.game.global.specialActionMode = mode;
                const UTime duration = IMP::getIMPImageActionTime(actor->fixtureAnimations.stand.imagePackage);
                bool removed = false;
                if (deleting)
                {
                    actor->beforeFrame = [&](int)
                    {
                        if (!removed)
                        {
                            removed = true;
                            scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(actor) - 1);
                            scene.game.varList.setInteger("InterruptionApplied", 1);
                        }
                    };
                }
                else if (!writeScript("special-interrupt.lua",
                                      "setnpcpos('CoverageActor',22,24);assign('InterruptionApplied',1);") ||
                         !queueScript(scene.game, "special-interrupt.lua"))
                    return false;
                scene.game.inEvent = true;
                actor->doSpecialAction("in-memory-special.asf");
                scene.game.inEvent = false;
                const std::string context = std::string(roleName(role)) +
                                            "/mode=" + std::to_string(static_cast<int>(mode)) +
                                            (deleting ? "/delete-special-wait" : "/place-special-wait");
                ok = check(actor->recorded && !actor->frameLimitReached,
                           context + "/real callback ran during action wait") &&
                     ok;
                if (deleting)
                {
                    ok = check(!actor->isSceneOwned() && actor->frames <= 2,
                               context + "/deletion still ends all waits") &&
                         ok;
                    ok = SpatialTestQueries::checkCompleteState(
                             scene.game.map->spatialIndex, {{scene.game.player.get(), Point{34, 34}, std::nullopt}}, {},
                             context) &&
                         ok;
                }
                else
                {
                    ok = check(!actor->isDoingSpecialAction() && actor->frames * 25 >= duration &&
                                   actor->interruptionPosition == Point{22, 24},
                               context + "/placement does not return before the special action finishes") &&
                         ok;
                    ok = expectScene(scene, {22, 24}, context) && ok;
                }
                ++cases;
            }
    std::cout << "SPATIAL_CANCEL non_movement_wait cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

enum class Binding
{
    Bounce,
    Forced,
    Carry,
    Attached,
    Transport
};

std::shared_ptr<Effect> bindActor(Scene &scene, Binding binding)
{
    auto effect = std::make_shared<Effect>();
    effect->level = 1;
    effect->doing = ekFlying;
    effect->lifeTime = 10000;
    effect->user = scene.actor;
    effect->position = scene.actor->getPosition();
    effect->dest = {20, 20};
    effect->flyingDirection = {64, 0};
    effect->launcherKind = lkSelf;
    effect->magic.level[1].moveKind = binding == Binding::Transport ? mmkTransport : mmkFly;
    scene.game.effectManager->effectList.push_back(effect);
    if (binding == Binding::Bounce)
    {
        effect->magic.bounce = 120;
        scene.actor->applyBounceFromEffect(*effect);
    }
    else if (binding == Binding::Forced)
        scene.actor->beginMagicForcedMove({20, 12}, 128, scene.game.player, nullptr, 1, lkSelf, 0, 0, 0, 0);
    else if (binding == Binding::Carry)
    {
        effect->magic.carryUser = 1;
        effect->attachCarryUser(scene.actor);
    }
    else if (binding == Binding::Attached)
    {
        effect->magic.carryUser = 4;
        effect->carryUserActive = true;
        effect->user = scene.game.player;
        effect->handleCarryUser4AfterHit(scene.actor);
    }
    else
        scene.actor->applyTransportEffect(effect);
    return effect;
}

bool bindingActive(const Scene &scene, Binding binding, const Effect &effect)
{
    return binding == Binding::Bounce   ? scene.actor->isBouncing()
           : binding == Binding::Forced ? scene.actor->isMagicForcedMoving()
                                        : effect.controlsDisplacementOf(*scene.actor);
}

template <class Base> bool testTransportWait(Role role, bool running)
{
    Scene scene(role);
    auto actor = replaceActor<Base>(scene);
    std::shared_ptr<Effect> effect;
    actor->beforeFrame = [&](int)
    {
        if (!effect)
        {
            effect = bindActor(scene, Binding::Transport);
            effect->lifeTime = 50;
        }
    };
    actor->afterFrame = [&]()
    {
        if (effect && !effect->transportFinished)
            SpatialCoverageTestAccess::advance(*effect, 25);
    };
    const bool player = std::is_same<Base, Player>::value;
    const std::string command = player ? (running ? "playerrunto" : "playergoto") : (running ? "npcrunto" : "npcgoto");
    scene.game.inEvent = true;
    const bool executed = executeLua(scene.game.script, command + (player ? "(10,18);" : "('CoverageActor',10,18);") +
                                                            "assign('OuterFinished',1);");
    scene.game.inEvent = false;
    const std::string context =
        std::string(roleName(role)) + (running ? "/transport-wait/run" : "/transport-wait/walk");
    bool ok = check(executed && effect && effect->transportFinished && !actor->frameLimitReached &&
                        actor->frames <= 4 && scene.game.varList.getInteger("OuterFinished") == 1 &&
                        actor->getPosition() == Point{20, 20} && actor->isStanding() && actor->stepList.empty(),
                    context + "/natural arrival ends the live synchronous wait and continues Lua");
    scene.advance(10000);
    if (effect)
        SpatialCoverageTestAccess::advance(*effect, 10000);
    return expectScene(scene, {20, 20}, context + "/old deadline") && ok;
}

bool testTransportCancelsSynchronousWaits()
{
    bool ok = true;
    for (const bool running : {false, true})
    {
        ok = testTransportWait<Player>(Role::Player, running) && ok;
        ok = testTransportWait<NPC>(Role::NPC, running) && ok;
        ok = testTransportWait<NPC>(Role::Partner, running) && ok;
    }
    std::cout << "SPATIAL_CANCEL transport_wait cases=6 passed=" << ok << '\n';
    return ok;
}

bool testBoundMovementAdmission()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : roles)
        for (const auto binding :
             {Binding::Bounce, Binding::Forced, Binding::Carry, Binding::Attached, Binding::Transport})
            for (int movement = 0; movement < 11; ++movement)
            {
                Scene scene(role);
                auto effect = bindActor(scene, binding);
                if (!check(bindingActive(scene, binding, *effect), "binding fixture is really active"))
                    return false;
                const auto revision = scene.actor->actionManager->getActionRevision();
                const auto beginTime = scene.actor->actionBeginTime;
                const auto offset = scene.actor->getOffset();
                switch (movement)
                {
                case 0:
                    scene.actor->beginWalk({10, 18});
                    break;
                case 1:
                    scene.actor->beginRun({10, 18}, true);
                    break;
                case 2:
                    scene.actor->beginJump({10, 18}, true);
                    break;
                case 3:
                    scene.actor->actionManager->beginOffsetWalk({8, 4}, 6);
                    break;
                case 4:
                    scene.actor->fixedPathTilePositions = {{10, 12}, {12, 18}};
                    scene.actor->beginFixedPathWalk();
                    break;
                case 5:
                    scene.actor->beginRandWalkFromActionPath(false, 6, 3, false);
                    break;
                case 6:
                    scene.actor->setDestinationMapPosition({12, 18});
                    scene.actor->tryMoveToDestinationMapPosition();
                    break;
                case 7:
                    scene.actor->beginFollowWalk({12, 18});
                    break;
                case 8:
                    scene.actor->beginFollowRun({12, 18});
                    break;
                case 9:
                    scene.actor->changeRadiusStep({12, 18}, 3, true);
                    break;
                case 10:
                    scene.actor->beginRetreatStep({8, 12}, nullptr, 3);
                    break;
                }
                const std::string context = std::string(roleName(role)) +
                                            "/binding=" + std::to_string(static_cast<int>(binding)) +
                                            "/move=" + std::to_string(movement);
                ok = check(scene.actor->actionManager->getActionRevision() == revision &&
                               scene.actor->actionBeginTime == beginTime && scene.actor->getOffset().x == offset.x &&
                               scene.actor->getOffset().y == offset.y && scene.actor->stepList.empty() &&
                               bindingActive(scene, binding, *effect),
                           context + "/rejected movement preserves the external controller") &&
                     ok;
                ok = expectScene(scene, {10, 12}, context + "/no new reservation") && ok;
                scene.actor->cancelExternalDisplacement();
                scene.actor->actionManager->forceChangeAction(acStand);
                scene.actor->beginWalk({10, 14});
                ok = check(scene.actor->isWalking(), context + "/movement works after release") && ok;
                ++cases;
            }
    std::cout << "SPATIAL_CANCEL bound_admission cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testTransportFinishesExistingPlans()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : roles)
        for (const auto action : {acWalk, acRun, acJump})
        {
            Scene scene(role);
            auto effect = bindActor(scene, Binding::Transport);
            effect->lifeTime = 50;
            // Inject an already accepted plan through the dispatcher: natural
            // completion must clean it even after normal admission is fixed.
            scene.actor->stepList =
                action == acJump ? std::deque<Point>{{10, 18}} : std::deque<Point>{{10, 14}, {10, 16}, {10, 18}};
            scene.actor->actionManager->restartActionIgnoringTransitions(action);
            if (action == acJump)
            {
                // Forced dispatch bypasses admission. Retain a real fixture duration
                // instead of letting the new movement gate produce a zero-time jump.
                scene.actor->actionLastTime = IMP::getIMPImageActionTime(scene.actor->res.jump.imagePackage);
            }
            if (!check(scene.actor->isWalking() || scene.actor->isRunning() || scene.actor->isJumping(),
                       "transport completion fixture really has an active plan"))
                return false;
            const UTime elapsed = action == acJump ? scene.actor->actionLastTime / 2 : 100;
            scene.advance(elapsed);
            if (!check(scene.actor->isWalking() || scene.actor->isRunning() ||
                           (scene.actor->isJumping() && scene.actor->getJumpState() == jsJumping),
                       "old plan is still active when transport finishes"))
                return false;
            if (role == Role::Player)
            {
                scene.game.player->nextAction = std::make_shared<NextAction>();
                scene.game.player->nextAction->action = acWalk;
                scene.game.player->nextAction->dest = {10, 18};
            }
            SpatialCoverageTestAccess::advance(*effect, elapsed);
            const std::string context =
                std::string(roleName(role)) + "/transport-finish/" + std::to_string(static_cast<int>(action));
            ok = check(effect->transportFinished && !scene.actor->isTransporting() &&
                           scene.actor->getPosition() == Point{20, 20} && scene.actor->getOffset().is_zero() &&
                           scene.actor->isStanding() && scene.actor->stepList.empty() &&
                           (role != Role::Player || scene.game.player->nextAction == nullptr),
                       context + "/arrival ends the old plan and queued movement") &&
                 ok;
            ok = expectScene(scene, {20, 20}, context + "/arrival") && ok;
            for (int frame = 0; frame < 1000 && !scene.actor->isStanding(); ++frame)
                scene.advance(20);
            scene.advance(10000);
            SpatialCoverageTestAccess::advance(*effect, 10000);
            ok = check(scene.actor->getPosition() == Point{20, 20}, context + "/old path cannot pull back") && ok;
            ok = expectScene(scene, {20, 20}, context + "/old deadline") && ok;
            ++cases;
        }
    std::cout << "SPATIAL_CANCEL transport_finish cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testNestedActionWaits()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool running : {false, true})
            for (const auto mode : {ScriptSpecialActionMode::Replace, ScriptSpecialActionMode::Overlay})
                for (int operation = 0; operation < 3; ++operation)
                {
                    Scene scene(role);
                    auto actor = replaceActor<NPC>(scene);
                    scene.game.global.specialActionMode = mode;
                    const UTime duration = IMP::getIMPImageActionTime(actor->fixtureAnimations.stand.imagePackage);
                    const bool deleting = operation == 2;
                    const Point expected = operation == 1 ? Point{20, 20} : Point{22, 24};
                    if (!writeScript("nested-action.lua", "npcspecialaction('CoverageActor','in-memory-special.asf');"
                                                          "assign('InnerFinished',1);") ||
                        !writeScript("nested-place.lua",
                                     "setnpcpos('CoverageActor',22,24);assign('InterruptionApplied',1);") ||
                        !queueScript(scene.game, "nested-action.lua"))
                        return false;
                    bool interrupted = false;
                    bool innerReturnObserved = false;
                    bool actionActiveAtInnerReturn = false;
                    UTime actionStart = 0;
                    UTime innerWaitElapsed = 0;
                    std::shared_ptr<Effect> effect;
                    actor->beforeFrame = [&](int depth)
                    {
                        if (depth != 2 || interrupted)
                            return;
                        actionStart = actor->getTime();
                        if (operation == 0)
                            interrupted = queueScript(scene.game, "nested-place.lua");
                        else if (operation == 1)
                        {
                            effect = bindActor(scene, Binding::Transport);
                            effect->lifeTime = 50;
                            interrupted = true;
                        }
                        else
                        {
                            scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(actor) - 1);
                            interrupted = true;
                        }
                    };
                    actor->afterFrame = [&]()
                    {
                        if (effect && !effect->transportFinished)
                            SpatialCoverageTestAccess::advance(*effect, 25);
                        if (!innerReturnObserved && scene.game.varList.getInteger("InnerFinished") == 1)
                        {
                            innerReturnObserved = true;
                            actionActiveAtInnerReturn = actor->isDoingSpecialAction();
                            innerWaitElapsed = actor->getTime() - actionStart;
                        }
                    };
                    scene.game.inEvent = true;
                    const bool executed =
                        executeLua(scene.game.script, std::string(running ? "npcrunto" : "npcgoto") +
                                                          "('CoverageActor',10,18);assign('OuterFinished',1);");
                    scene.game.inEvent = false;
                    const std::string context = std::string(roleName(role)) + (running ? "/run" : "/walk") +
                                                "/nested-action/mode=" + std::to_string(static_cast<int>(mode)) +
                                                "/operation=" + std::to_string(operation);
                    ok = check(executed && interrupted && innerReturnObserved && !actor->frameLimitReached &&
                                   scene.game.varList.getInteger("OuterFinished") == 1,
                               context + "/both Lua calls return") &&
                         ok;
                    if (deleting)
                    {
                        ok = check(!actor->isSceneOwned() && actor->frames <= 3,
                                   context + "/deletion ends the nested action and outer movement waits") &&
                             ok;
                        ok = SpatialTestQueries::checkCompleteState(
                                 scene.game.map->spatialIndex, {{scene.game.player.get(), Point{34, 34}, std::nullopt}},
                                 {}, context) &&
                             ok;
                    }
                    else
                    {
                        ok = check(!actionActiveAtInnerReturn,
                                   context + "/Lua after the action waits for its actual completion") &&
                             ok;
                        if (mode == ScriptSpecialActionMode::Replace)
                            ok = check(innerWaitElapsed >= duration,
                                       context + "/preserved animation runs for its full duration") &&
                                 ok;
                        ok = check(actor->getPosition() == expected && actor->isStanding() &&
                                       (operation != 1 || (effect && effect->transportFinished)),
                                   context + "/outer movement stays cancelled at the new position") &&
                             ok;
                        ok = expectScene(scene, expected, context + "/immediate") && ok;
                        scene.advance(10000);
                        ok = expectScene(scene, expected, context + "/old deadline") && ok;
                    }
                    ++cases;
                }
    std::cout << "SPATIAL_CANCEL nested_action_wait cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testReverseNestedWaits()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool running : {false, true})
            for (const auto mode : {ScriptSpecialActionMode::Replace, ScriptSpecialActionMode::Overlay})
                for (int operation = 0; operation < 4; ++operation)
                {
                    Scene scene(role);
                    auto actor = replaceActor<NPC>(scene);
                    scene.game.global.specialActionMode = mode;
                    const UTime start = actor->getTime();
                    const UTime duration = IMP::getIMPImageActionTime(actor->fixtureAnimations.stand.imagePackage);
                    const std::string move = std::string(running ? "npcrunto" : "npcgoto") +
                                             "('CoverageActor',10,18);assign('InnerFinished',1);";
                    if (!writeScript("reverse-move.lua", move) ||
                        !writeScript("reverse-place.lua",
                                     "setnpcpos('CoverageActor',22,24);assign('InterruptionApplied',1);") ||
                        !queueScript(scene.game, "reverse-move.lua"))
                        return false;
                    bool interrupted = false;
                    std::shared_ptr<Effect> effect;
                    actor->beforeFrame = [&](int depth)
                    {
                        if (depth != 2 || interrupted || operation == 3)
                            return;
                        if (operation == 0)
                            interrupted = queueScript(scene.game, "reverse-place.lua");
                        else if (operation == 1)
                        {
                            effect = bindActor(scene, Binding::Transport);
                            effect->lifeTime = 50;
                            interrupted = true;
                        }
                        else
                        {
                            scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(actor) - 1);
                            interrupted = true;
                        }
                    };
                    actor->afterFrame = [&]()
                    {
                        if (effect && !effect->transportFinished)
                            SpatialCoverageTestAccess::advance(*effect, 25);
                    };
                    scene.game.inEvent = true;
                    const bool executed = executeLua(
                        scene.game.script,
                        "npcspecialaction('CoverageActor','in-memory-special.asf');assign('OuterFinished',1);");
                    scene.game.inEvent = false;
                    const std::string context = std::string(roleName(role)) + (running ? "/run" : "/walk") +
                                                "/reverse/mode=" + std::to_string(static_cast<int>(mode)) +
                                                "/operation=" + std::to_string(operation);
                    ok = check(executed && !actor->frameLimitReached &&
                                   scene.game.varList.getInteger("InnerFinished") == 1 &&
                                   scene.game.varList.getInteger("OuterFinished") == 1,
                               context + "/both Lua calls finish") &&
                         ok;
                    if (operation == 2)
                    {
                        ok = check(!actor->isSceneOwned() && actor->frames <= 3,
                                   context + "/deletion stops both waits") &&
                             ok;
                        ok = SpatialTestQueries::checkCompleteState(
                                 scene.game.map->spatialIndex, {{scene.game.player.get(), Point{34, 34}, std::nullopt}},
                                 {}, context) &&
                             ok;
                    }
                    else
                    {
                        ok = check(!actor->isDoingSpecialAction(),
                                   context + "/outer Lua waits for actual animation completion") &&
                             ok;
                        if (mode == ScriptSpecialActionMode::Replace)
                            ok = check(actor->getTime() - start >= duration,
                                       context + "/preserved Replace animation finishes in full") &&
                                 ok;
                        const Point expected = operation == 0   ? Point{22, 24}
                                               : operation == 1 ? Point{20, 20}
                                                                : Point{10, 18};
                        ok = expectScene(scene, expected, context + "/immediate") && ok;
                        scene.advance(10000);
                        ok = expectScene(scene, expected, context + "/old deadline") && ok;
                    }
                    ++cases;
                }
    std::cout << "SPATIAL_CANCEL reverse_nested_wait cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testOverlayNestedMovementWaits()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool running : {false, true})
            for (const bool outerOverlay : {false, true})
                for (const bool hiding : {false, true})
                {
                    Scene scene(role);
                    auto actor = replaceActor<NPC>(scene);
                    scene.game.global.specialActionMode = ScriptSpecialActionMode::Overlay;
                    actor->fixtureAnimations.stand.imagePackage->interval = 1000;
                    actor->disableMoveMilliseconds = 20000;
                    actor->visibleVariableName = "WaitVisibility";
                    actor->visibleVariableValue = 1;
                    scene.game.varList.setInteger("WaitVisibility", 1);
                    const UTime start = actor->getTime();
                    const UTime duration = IMP::getIMPImageActionTime(actor->fixtureAnimations.stand.imagePackage);
                    const std::string move = std::string(running ? "npcrunto" : "npcgoto") +
                                             "('CoverageActor',10,18);assign('InnerFinished',1);" +
                                             (hiding ? "assign('WaitVisibility',1);" : "");
                    if (!writeScript("overlay-move.lua", move) ||
                        !writeScript("hide-wait.lua", "assign('WaitVisibility',0);"))
                        return false;
                    bool moveStarted = false;
                    bool returned = false;
                    bool hiddenQueued = false;
                    UTime moveStart = start;
                    UTime moveElapsed = 0;
                    actor->beforeFrame = [&](int depth)
                    {
                        if (depth != (outerOverlay ? 2 : 1))
                            return;
                        if (!moveStarted)
                        {
                            moveStarted = true;
                            moveStart = actor->getTime();
                        }
                        if (hiding && !hiddenQueued)
                            hiddenQueued = queueScript(scene.game, "hide-wait.lua");
                    };
                    actor->afterFrame = [&]()
                    {
                        if (!returned && scene.game.varList.getInteger("InnerFinished") == 1)
                        {
                            returned = true;
                            moveElapsed = actor->getTime() - moveStart;
                        }
                    };
                    if (outerOverlay && !queueScript(scene.game, "overlay-move.lua"))
                        return false;
                    scene.game.inEvent = true;
                    const bool executed = executeLua(
                        scene.game.script,
                        outerOverlay ? "npcspecialaction('CoverageActor','long-special.asf');assign('OuterFinished',1);"
                                     : move);
                    scene.game.inEvent = false;
                    if (!returned && scene.game.varList.getInteger("InnerFinished") == 1)
                    {
                        returned = true;
                        moveElapsed = actor->getTime() - moveStart;
                    }
                    const std::string context = std::string(roleName(role)) + (running ? "/run" : "/walk") +
                                                "/overlay=" + std::to_string(outerOverlay) +
                                                "/hidden=" + std::to_string(hiding);
                    ok = check(executed && moveStarted && returned && !actor->frameLimitReached,
                               context + "/movement finishes without the frame cap") &&
                         ok;
                    ok = check(hiding ? hiddenQueued && moveElapsed <= 100 : moveElapsed >= 2000 && moveElapsed <= 2100,
                               context + "/movement uses its own visibility and blocked timeout") &&
                         ok;
                    if (outerOverlay)
                        ok = check(scene.game.varList.getInteger("OuterFinished") == 1 &&
                                       !actor->isDoingSpecialAction() && actor->getTime() - start >= duration,
                                   context + "/outer animation keeps its own duration") &&
                             ok;
                    if (hiding)
                        ok = check(scene.game.varList.getInteger("WaitVisibility") == 1,
                                   context + "/Lua after movement can reveal the actor") &&
                             ok;
                    // Apply the reveal after a standalone movement returns too.
                    scene.advance(25);
                    ok = expectScene(scene, {10, 12}, context + "/complete index") && ok;
                    ++cases;
                }
    std::cout << "SPATIAL_CANCEL overlay_nested_movement cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testNestedTerminalWaits()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool outerMovement : {false, true})
            for (int terminal = 0; terminal < 3; ++terminal)
            {
                Element::resetApplicationQuitState();
                Scene scene(role);
                auto actor = replaceActor<NPC>(scene);
                scene.game.global.specialActionMode = ScriptSpecialActionMode::Replace;
                actor->rejectNestedInitialization = terminal == 2;
                bool stopped = false;
                actor->beforeFrame = [&](int depth)
                {
                    if (depth != 2 || stopped)
                        return;
                    stopped = true;
                    if (terminal == 0)
                        scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(actor) - 1);
                    else if (terminal == 1)
                        Element::requestApplicationQuit();
                };
                const std::string movement = "npcgoto('CoverageActor',10,18);";
                const std::string animation = "npcspecialaction('CoverageActor','in-memory-special.asf');";
                if (!writeScript("terminal-inner.lua",
                                 (outerMovement ? animation : movement) + "assign('InnerFinished',1);") ||
                    !queueScript(scene.game, "terminal-inner.lua"))
                    return false;
                scene.game.inEvent = true;
                const bool executed = executeLua(scene.game.script,
                                                 (outerMovement ? movement : animation) + "assign('OuterFinished',1);");
                scene.game.inEvent = false;
                const auto result = actor->getResult();
                const std::string context = std::string(roleName(role)) + "/terminal=" + std::to_string(terminal) +
                                            "/outer-movement=" + std::to_string(outerMovement);
                ok = check(!actor->frameLimitReached && actor->frames <= 3,
                           context + "/terminal stop does not resume an outer wait") &&
                     ok;
                if (terminal == 0)
                {
                    ok = check(stopped && executed && !actor->isSceneOwned() &&
                                   scene.game.varList.getInteger("InnerFinished") == 1 &&
                                   scene.game.varList.getInteger("OuterFinished") == 1,
                               context + "/deletion still continues Lua") &&
                         ok;
                    ok = SpatialTestQueries::checkCompleteState(
                             scene.game.map->spatialIndex, {{scene.game.player.get(), Point{34, 34}, std::nullopt}}, {},
                             context) &&
                         ok;
                }
                else
                {
                    ok = check(terminal == 1 ? stopped && (result & erExit) != 0 : (result & erInitError) != 0,
                               context + "/terminal result propagates") &&
                         ok;
                    ok = expectScene(scene, {10, 12}, context + "/index") && ok;
                }
                Element::resetApplicationQuitState();
                ++cases;
            }
    std::cout << "SPATIAL_CANCEL nested_terminal_wait cases=" << cases << " passed=" << ok << '\n';
    return ok;
}

bool testNestedWaitUnwinding()
{
    bool ok = true;
    int cases = 0;
    for (const auto role : {Role::NPC, Role::Partner})
        for (const bool outerMovement : {false, true})
        {
            Scene scene(role);
            auto actor = replaceActor<NPC>(scene);
            scene.game.global.specialActionMode = ScriptSpecialActionMode::Replace;
            bool entered = false;
            bool caught = false;
            actor->beforeFrame = [&](int depth)
            {
                if (depth == 2)
                    throw std::runtime_error("nested event wait unwind fixture");
                if (entered)
                    return;
                entered = true;
                try
                {
                    if (outerMovement)
                        actor->doSpecialAction("in-memory-special.asf");
                    else
                        actor->goTo({10, 18});
                }
                catch (const std::runtime_error &)
                {
                    caught = true;
                }
            };
            scene.game.inEvent = true;
            if (outerMovement)
                actor->goTo({10, 18});
            else
                actor->doSpecialAction("in-memory-special.asf");
            scene.game.inEvent = false;
            const std::string context =
                std::string(roleName(role)) + "/unwind/outer-movement=" + std::to_string(outerMovement);
            ok = check(caught && !actor->frameLimitReached && actor->frames <= 3,
                       context + "/unwinding aborts the old outer wait") &&
                 ok;
            actor->beforeFrame = {};
            const UTime start = actor->getTime();
            const UTime duration = IMP::getIMPImageActionTime(actor->fixtureAnimations.stand.imagePackage);
            actor->doSpecialAction("fresh-special.asf");
            ok = check(!actor->frameLimitReached && !actor->isDoingSpecialAction() &&
                           actor->getTime() - start >= duration,
                       context + "/a fresh wait works after unwinding") &&
                 ok;
            ++cases;
        }
    std::cout << "SPATIAL_CANCEL nested_wait_unwind cases=" << cases << " passed=" << ok << '\n';
    return ok;
}
} // namespace

bool runSpatialMovementCancellationTests()
{
    ResourceScope resource;
    SaveFileManager::CurrentPathScope savePath("save/spatial-cancellation");
    if (!savePath.valid())
        return false;
    Element::resetApplicationQuitState();
    bool ok = testSynchronousPlayerCancellation();
    ok = testSynchronousNpcCancellation() && ok;
    ok = testUncancelledWaits() && ok;
    ok = testNonMovementWaits() && ok;
    ok = testTransportCancelsSynchronousWaits() && ok;
    ok = testBoundMovementAdmission() && ok;
    ok = testTransportFinishesExistingPlans() && ok;
    ok = testNestedActionWaits() && ok;
    ok = testReverseNestedWaits() && ok;
    ok = testOverlayNestedMovementWaits() && ok;
    ok = testNestedTerminalWaits() && ok;
    return testNestedWaitUnwinding() && ok;
}
