#include "SpatialRuntimeFixture.h"
#include "../Game/Config/Config.h"
#include "MapV3ContractFixture.h"
#include "../Game/Data/NPCPersistence.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
using namespace SpatialRuntimeFixture;
constexpr std::array<Role, 5> roles{Role::Player, Role::NPC, Role::Partner, Role::Controlled, Role::Summoned};

class SpeedScope
{
  public:
    SpeedScope() : previous(Config::getGameSpeed())
    {
    }
    ~SpeedScope()
    {
        Config::setGameSpeed(previous);
    }

  private:
    float previous;
};

bool testWalkRunGeometry()
{
    SpeedScope speedScope;
    int cases = 0;
    for (const auto role : roles)
        for (const bool running : {false, true})
            for (const bool fighting : {false, true})
                for (const int parity : {0, 1})
                    for (int direction = 0; direction < 8; ++direction)
                        for (const float speed : {SPEED_TIME_MIN, SPEED_TIME_DEFAULT, SPEED_TIME_MAX})
                        {
                            Config::setGameSpeed(speed);
                            const Point origin{10, 12 + parity};
                            Scene scene(role, origin);
                            const Point destination = Map::getSubPoint(origin, direction);
                            scene.actor->fightState.set(fighting);
                            if (running)
                                scene.actor->beginRun(destination, true);
                            else
                                scene.actor->beginWalk(destination);
                            const std::string context =
                                std::string(running ? "run" : "walk") + "/direction=" + std::to_string(direction) +
                                "/row=" + std::to_string(parity) + "/fight=" + std::to_string(fighting) +
                                "/speed=" + std::to_string(speed);
                            if (!check((running ? scene.actor->isRunning() : scene.actor->isWalking()) &&
                                           scene.actor->stepLastTime > 0,
                                       context + "/start"))
                                return false;
                            const UTime half = scene.actor->stepLastTime;
                            if (!scene.expect(origin, destination, context + "/outgoing"))
                                return false;
                            scene.advance(half - 1);
                            if (!scene.expect(origin, destination, context + "/before-crossing"))
                                return false;
                            scene.advance(1);
                            if (!check(scene.actor->getPosition() == destination, context + "/actual crossing") ||
                                !scene.expect(destination, origin, context + "/incoming"))
                                return false;
                            scene.advance(half - 1);
                            if (!scene.expect(destination, origin, context + "/before-centering"))
                                return false;
                            scene.advance(1);
                            if (!check(scene.actor->isStanding() && scene.actor->getPosition() == destination &&
                                           scene.actor->getOffset().is_zero(),
                                       context + "/finish") ||
                                !scene.expect(destination, std::nullopt, context + "/finished"))
                                return false;
                            scene.advance(2000);
                            if (!scene.expect(destination, std::nullopt, context + "/old-deadline"))
                                return false;
                            ++cases;
                        }
    std::cout << "SPATIAL_MATRIX walk_run_geometry cases=" << cases << " passed=1\n";
    return true;
}

bool testMovementSpeedChanges()
{
    SpeedScope speedScope;
    const Point previousSize = SpatialCoverageTestAccess::exchangeLogicalSize({640, 480});
    const auto runCases = []()
    {
        int cases = 0;
        for (const auto role : {Role::Player, Role::NPC, Role::Partner})
        for (const auto movement : {acWalk, acRun, acJump})
        for (const int direction : {0, 6, 7})
        for (const float initialSpeed : {float(SPEED_TIME_MIN), float(SPEED_TIME_DEFAULT), float(SPEED_TIME_MAX)})
        for (const float nextSpeed : {float(SPEED_TIME_MIN), float(SPEED_TIME_DEFAULT), float(SPEED_TIME_MAX)})
        for (int phase = 0; phase < 3; ++phase)
        {
            if (initialSpeed == nextSpeed)
                continue;
            Config::setGameSpeed(initialSpeed);
            Scene scene(role);
            scene.game.map->data->head.width = 80;
            scene.game.map->data->head.height = 81;
            scene.game.map->data->tile.assign(81, std::vector<MapTile>(80));
            const Point origin{40, 40};
            const bool jumping = movement == acJump;
            Point destination = Map::getSubPoint(origin, direction);
            if (jumping)
                for (int step = 1; step < 4; ++step)
                    destination = Map::getSubPoint(destination, direction);
            scene.actor->setPosition(origin);
            scene.game.map->createDataMap();
            if (role != Role::Player)
                scene.game.camera->followNPC = scene.actor;
            if (jumping)
                scene.actor->beginJump(destination, true);
            else if (movement == acRun)
                scene.actor->beginRun(destination, true);
            else
                scene.actor->beginWalk(destination);
            const UTime duration = jumping ? scene.actor->actionLastTime : scene.actor->stepLastTime * 2;
            const UTime switchTime = phase == 0 ? duration / (jumping ? 6 : 4)
                : phase == 1 ? duration * (jumping ? 2 : 3) / 4
                : jumping ? 2 * duration / 3 - 1 : duration - 2;
            const PointEx from = Map::getTilePositionEx(origin, {}, {}, {});
            const PointEx to = Map::getTilePositionEx(destination, {}, {}, {});
            const auto actorWorld = [&]()
            {
                return Map::getTilePositionEx(scene.actor->getPosition(), {}, {}, {}) + scene.actor->getOffset();
            };
            const auto cameraWorld = [&]()
            {
                return Map::getTilePositionEx(scene.game.camera->position, {}, {}, {}) + scene.game.camera->offset;
            };
            const auto near = [](PointEx actual, PointEx expected)
            {
                return std::abs(actual.x - expected.x) < 0.05f && std::abs(actual.y - expected.y) < 0.05f;
            };
            const std::string context = std::string(roleName(role)) + "/speed-change/action=" + std::to_string(static_cast<int>(movement))
                + "/direction=" + std::to_string(direction)
                + "/speed=" + std::to_string(initialSpeed) + "->" + std::to_string(nextSpeed)
                + "/phase=" + std::to_string(phase);
            scene.advance(switchTime);
            SpatialCoverageTestAccess::advance(*scene.game.camera, 0);
            const PointEx before = actorWorld();
            const PointEx cameraBefore = cameraWorld();
            const auto revision = scene.actor->actionManager->getActionRevision();
            Config::setGameSpeed(nextSpeed);
            scene.advance(0);
            SpatialCoverageTestAccess::advance(*scene.game.camera, 0);
            if (!check(near(actorWorld(), before) && near(cameraWorld(), cameraBefore) &&
                scene.actor->actionManager->getActionRevision() == revision, context + "/zero-time continuity"))
                return false;
            for (UTime elapsed = switchTime + 1; elapsed <= duration + 1; ++elapsed)
            {
                scene.advance(1);
                SpatialCoverageTestAccess::advance(*scene.game.camera, 1);
                // The accepted step/jump keeps its original timing and confirmed destination.
                const float progress = jumping
                    ? std::clamp((static_cast<float>(elapsed) - duration / 3) / (duration / 3), 0.0f, 1.0f)
                    : std::min(1.0f, static_cast<float>(elapsed) / duration);
                const PointEx expected{from.x + (to.x - from.x) * progress, from.y + (to.y - from.y) * progress};
                if (!check(near(actorWorld(), expected) && near(cameraWorld(), expected),
                    context + "/continuous trajectory at " + std::to_string(elapsed) + "ms"))
                    return false;
            }
            if (!check(scene.actor->isStanding() && scene.actor->getPosition() == destination &&
                scene.actor->getOffset().is_zero(), context + "/confirmed destination") ||
                !scene.expect(destination, std::nullopt, context + "/final footprint"))
                return false;
            ++cases;
        }
        std::cout << "SPEED_CHANGE cases=" << cases << " passed=1\n";
        return true;
    };
    const bool result = runCases();
    SpatialCoverageTestAccess::exchangeLogicalSize(previousSize);
    return result;
}

enum class Motion
{
    WalkOut,
    WalkIn,
    RunOut,
    RunIn,
    HurtWalkOut,
    HurtWalkIn,
    HurtRunOut,
    HurtRunIn,
    JumpUp,
    JumpAir,
    Offset,
    Bounce,
    Forced,
    Carry,
    Attached,
    Transport
};

constexpr std::array<Motion, 16> motions{
    Motion::WalkOut,    Motion::WalkIn,    Motion::RunOut,   Motion::RunIn,    Motion::HurtWalkOut, Motion::HurtWalkIn,
    Motion::HurtRunOut, Motion::HurtRunIn, Motion::JumpUp,   Motion::JumpAir,  Motion::Offset,      Motion::Bounce,
    Motion::Forced,     Motion::Carry,     Motion::Attached, Motion::Transport};

const char *motionName(Motion motion)
{
    switch (motion)
    {
    case Motion::WalkOut:
        return "walk-out";
    case Motion::WalkIn:
        return "walk-in";
    case Motion::RunOut:
        return "run-out";
    case Motion::RunIn:
        return "run-in";
    case Motion::HurtWalkOut:
        return "hurt-walk-out";
    case Motion::HurtWalkIn:
        return "hurt-walk-in";
    case Motion::HurtRunOut:
        return "hurt-run-out";
    case Motion::HurtRunIn:
        return "hurt-run-in";
    case Motion::JumpUp:
        return "jump-up";
    case Motion::JumpAir:
        return "jump-air";
    case Motion::Offset:
        return "offset";
    case Motion::Bounce:
        return "bounce";
    case Motion::Forced:
        return "forced";
    case Motion::Carry:
        return "carry";
    case Motion::Attached:
        return "attached";
    case Motion::Transport:
        return "transport";
    }
    return "unknown";
}

struct StartedMotion
{
    Point occupied{10, 12};
    std::optional<Point> reserved;
    Point cancelPosition{10, 12};
    std::shared_ptr<Effect> effect;
};

StartedMotion startMotion(Scene &scene, Motion motion)
{
    StartedMotion state;
    state.occupied = state.cancelPosition = scene.actor->getPosition();
    const Point next{state.occupied.x, state.occupied.y + 2};
    const bool running = motion == Motion::RunOut || motion == Motion::RunIn || motion == Motion::HurtRunOut ||
                         motion == Motion::HurtRunIn;
    const bool incoming = motion == Motion::WalkIn || motion == Motion::RunIn || motion == Motion::HurtWalkIn ||
                          motion == Motion::HurtRunIn;
    const bool hurt = motion == Motion::HurtWalkOut || motion == Motion::HurtWalkIn || motion == Motion::HurtRunOut ||
                      motion == Motion::HurtRunIn;
    if (motion <= Motion::HurtRunIn)
    {
        if (running)
            scene.actor->beginRun(next, true);
        else
            scene.actor->beginWalk(next);
        state.reserved = next;
        if (incoming)
        {
            scene.advance(scene.actor->stepLastTime);
            state.reserved = state.occupied;
            state.occupied = next;
            state.cancelPosition = next;
        }
        if (hurt)
            scene.actor->beginHurt();
    }
    else if (motion == Motion::JumpUp || motion == Motion::JumpAir)
    {
        const Point landing{state.occupied.x, state.occupied.y + 8};
        scene.actor->beginJump(landing, true);
        state.reserved = landing;
        if (motion == Motion::JumpAir)
        {
            scene.advance(scene.actor->actionLastTime / 2);
            // Exact travel is covered separately; this case checks all index entries
            // against the live current tile and the independently fixed landing.
            state.occupied = scene.actor->getPosition();
            state.cancelPosition = landing;
        }
    }
    else if (motion == Motion::Offset)
    {
        scene.actor->actionManager->beginOffsetWalk({8.0f, 4.0f}, 6);
        scene.advance(1);
    }
    else if (motion == Motion::Forced)
    {
        scene.actor->beginMagicForcedMove({20, 12}, 128, scene.game.player, nullptr, 1, lkSelf, 0, 0, 0, 0);
    }
    else
    {
        state.effect = std::make_shared<Effect>();
        state.effect->level = 1;
        state.effect->fileName = "spatial-binding.ini";
        state.effect->magic.iniName = state.effect->fileName;
        state.effect->magic.loadSucceeded = true;
        state.effect->doing = ekFlying;
        state.effect->lifeTime = 10000;
        state.effect->speed = 0;
        state.effect->position = state.occupied;
        state.effect->dest = {20, 20};
        state.effect->user = scene.actor;
        state.effect->flyingDirection = {64, 0};
        state.effect->launcherKind = lkSelf;
        state.effect->magic.level[1].moveKind = motion == Motion::Transport ? mmkTransport : mmkFly;
        scene.game.effectManager->effectList.push_back(state.effect);
        if (motion == Motion::Bounce)
        {
            state.effect->magic.bounce = 120;
            scene.actor->applyBounceFromEffect(*state.effect);
        }
        else if (motion == Motion::Carry)
        {
            state.effect->magic.carryUser = 1;
            state.effect->attachCarryUser(scene.actor);
        }
        else if (motion == Motion::Attached)
        {
            state.effect->magic.carryUser = 4;
            state.effect->carryUserActive = true;
            state.effect->user = scene.game.player;
            state.effect->handleCarryUser4AfterHit(scene.actor);
        }
        else
        {
            scene.actor->applyTransportEffect(state.effect);
        }
    }
    return state;
}

bool verifyStarted(const Scene &scene, Motion motion, const StartedMotion &state)
{
    bool active = true;
    if (motion == Motion::WalkOut || motion == Motion::WalkIn)
        active = scene.actor->isWalking();
    else if (motion == Motion::RunOut || motion == Motion::RunIn)
        active = scene.actor->isRunning();
    else if (motion >= Motion::HurtWalkOut && motion <= Motion::HurtRunIn)
        active = scene.actor->isHurting() && scene.actor->resumingMove;
    else if (motion == Motion::JumpUp || motion == Motion::JumpAir)
        active = scene.actor->isJumping();
    else if (motion == Motion::Offset)
        active = scene.actor->isWalking();
    else if (motion == Motion::Bounce)
        active = scene.actor->isBouncing();
    else if (motion == Motion::Forced)
        active = scene.actor->isMagicForcedMoving();
    else
        active = state.effect && state.effect->controlsDisplacementOf(*scene.actor);
    return check(active, std::string(roleName(scene.role)) + "/" + motionName(motion) + "/fixture entered real motion");
}
bool testRelocationMatrix()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : motions)
            for (const bool samePosition : {false, true})
            {
                Scene scene(role);
                auto state = startMotion(scene, motion);
                if (!verifyStarted(scene, motion, state))
                    return false;
                const std::string context = std::string(motionName(motion)) + (samePosition ? "/same" : "/new");
                if (!scene.expect(state.occupied, state.reserved, context + "/before"))
                    return false;
                const Point destination = samePosition ? scene.actor->getPosition() : Point{22, 24};
                scene.actor->relocateTo(destination, role == Role::Player ? NPCRelocationReason::ScriptPlayerPosition
                                                                          : NPCRelocationReason::ScriptNPCPosition);
                if (!check(scene.actor->getPosition() == destination && !scene.actor->hasExternalDisplacement() &&
                               scene.actor->stepList.empty() && !scene.actor->resumingMove,
                           context + "/cleaned") ||
                    !scene.expect(destination, std::nullopt, context + "/immediate"))
                    return false;
                if (motion == Motion::Transport)
                {
                    INIReader savedEffects;
                    scene.game.effectManager->saveToIni(savedEffects);
                    if (!check(savedEffects.GetInteger("Head", "Count", -1) == 0,
                               context + "/same-frame serialization excludes canceled transport"))
                        return false;
                }
                for (const UTime elapsed : {UTime{1}, UTime{2500}, UTime{10000}})
                {
                    if (state.effect)
                        SpatialCoverageTestAccess::advance(*state.effect, elapsed);
                    scene.advance(elapsed);
                    if (!check(scene.actor->getPosition() == destination, context + "/no pullback") ||
                        !scene.expect(destination, std::nullopt, context + "/after-old-update"))
                        return false;
                }
                ++cases;
            }
    std::cout << "SPATIAL_MATRIX relocation cases=" << cases << " passed=1\n";
    return true;
}

bool testVisibilityAndRemovalMatrix()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : motions)
        {
            Scene scene(role);
            auto state = startMotion(scene, motion);
            if (!verifyStarted(scene, motion, state))
                return false;
            const std::string context = std::string(motionName(motion)) + "/visibility";
            scene.actor->setScriptHidden(true);
            if (!scene.expect(std::nullopt, std::nullopt, context + "/script-hidden"))
                return false;
            scene.game.map->createDataMap();
            if (!scene.expect(std::nullopt, std::nullopt, context + "/hidden-rebuild"))
                return false;
            scene.actor->setScriptHidden(false);
            if (!scene.expect(state.occupied, state.reserved, context + "/script-shown"))
                return false;
            scene.actor->visibleVariableName = "CoverageVisible";
            scene.actor->visibleVariableValue = 1;
            scene.actor->updateVisibleByVariable();
            if (!scene.expect(std::nullopt, std::nullopt, context + "/variable-hidden"))
                return false;
            scene.game.varList.setInteger("CoverageVisible", 1);
            scene.actor->updateVisibleByVariable();
            if (!scene.expect(state.occupied, state.reserved, context + "/variable-shown"))
                return false;
            if (role != Role::Player)
            {
                scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(scene.actor) - 1);
                if (!scene.expect(std::nullopt, std::nullopt, context + "/deleted"))
                    return false;
                if (state.effect)
                    SpatialCoverageTestAccess::advance(*state.effect, 10000);
                scene.advance(10000);
                scene.actor->setPosition({25, 25}, false);
                if (!check(!scene.actor->isSceneOwned(), context + "/owner cleared") ||
                    !scene.expect(std::nullopt, std::nullopt, context + "/retained-deleted-reference"))
                    return false;
            }
            ++cases;
        }
    std::cout << "SPATIAL_MATRIX visibility_removal cases=" << cases << " passed=1\n";
    return true;
}

bool testExternalTakeoverMatrix()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto previous : motions)
            for (const auto next : {Motion::Bounce, Motion::Forced, Motion::Carry, Motion::Attached, Motion::Transport})
            {
                Scene scene(role);
                auto oldState = startMotion(scene, previous);
                if (!verifyStarted(scene, previous, oldState))
                    return false;
                auto newState = startMotion(scene, next);
                if (!verifyStarted(scene, next, newState))
                    return false;
                const std::string context =
                    std::string(roleName(role)) + "/" + motionName(previous) + "->" + motionName(next);
                if (oldState.effect && previous != Motion::Bounce)
                    if (!check(!oldState.effect->controlsDisplacementOf(*scene.actor),
                               context + "/old binding released"))
                        return false;
                if (next != Motion::Bounce && next != Motion::Forced)
                {
                    if (!check(!scene.actor->isBouncing() && !scene.actor->isMagicForcedMoving(),
                               context + "/old physical movement released"))
                    {
                        const Point before = scene.actor->getPosition();
                        const PointEx beforeOffset = scene.actor->getOffset();
                        scene.advance(100);
                        const Point after = scene.actor->getPosition();
                        const PointEx afterOffset = scene.actor->getOffset();
                        std::cerr << "TAKEOVER_TRACE before=" << before.x << ',' << before.y << '/' << beforeOffset.x
                                  << ',' << beforeOffset.y << " after=" << after.x << ',' << after.y << '/'
                                  << afterOffset.x << ',' << afterOffset.y << '\n';
                        return false;
                    }
                }
                if (!check(!scene.actor->resumingMove && scene.actor->stepList.empty(),
                           context + "/old planned path released"))
                    return false;
                if (!scene.expect(scene.actor->getPosition(), std::nullopt, context + "/after takeover"))
                    return false;
                scene.actor->relocateTo({26, 26}, NPCRelocationReason::ScriptNPCPosition);
                for (const auto elapsed : {UTime{1}, UTime{10000}})
                {
                    if (oldState.effect)
                        SpatialCoverageTestAccess::advance(*oldState.effect, elapsed);
                    if (newState.effect)
                        SpatialCoverageTestAccess::advance(*newState.effect, elapsed);
                    scene.advance(elapsed);
                    if (!check(scene.actor->getPosition() == Point{26, 26},
                               context + "/old writers cannot pull back") ||
                        !scene.expect(Point{26, 26}, std::nullopt, context + "/after deadlines"))
                        return false;
                }
                ++cases;
            }
    std::cout << "SPATIAL_MATRIX external_takeover cases=" << cases << " passed=1\n";
    return true;
}

bool testSameEffectBindings()
{
    int cases = 0;
    for (const auto role : roles)
        for (const int order : {0, 1, 2, 3})
        {
            Scene scene(role);
            auto state = startMotion(scene, order == 2 ? Motion::Carry : Motion::Transport);
            if (!verifyStarted(scene, order == 2 ? Motion::Carry : Motion::Transport, state))
                return false;
            auto& effect = *state.effect;
            effect.magic.carryUser = 4;
            if (order == 2)
            {
                effect.magic.level[1].moveKind = mmkTransport;
                scene.actor->applyTransportEffect(state.effect);
            }
            else if (order == 1)
            {
                effect.carryUserActive = true;
                if (!check(effect.handleCarryUser4AfterHit(scene.actor), "same effect attachment accepted"))
                    return false;
            }
            else if (order == 3)
                scene.actor->applyTransportEffect(state.effect);
            else
            {
                effect.attachCarryUser(scene.actor);
                effect.attachCarryUser(scene.actor);
            }
            const std::string context = std::string(roleName(role)) + "/same-effect/" + std::to_string(order);
            if (!check(scene.actor->isTransporting() && !effect.transportFinished &&
                           (effect.result & erLifeExhaust) == 0,
                       context + "/transport retained") ||
                !check(order == 1 || order == 3 || effect.carryUserActive,
                       context + "/carry retained") ||
                !check(scene.actor->displacementEffects.size() == 1 &&
                           scene.actor->displacementEffects.front().lock() == state.effect,
                       context + "/one reverse binding") ||
                !scene.expect(scene.actor->getPosition(), std::nullopt, context))
                return false;
            scene.actor->relocateTo({26, 26}, NPCRelocationReason::ScriptNPCPosition);
            SpatialCoverageTestAccess::advance(effect, 10000);
            scene.advance(10000);
            if (!check(scene.actor->getPosition() == Point{26, 26}, context + "/explicit relocation releases all") ||
                !scene.expect(Point{26, 26}, std::nullopt, context + "/after deadline"))
                return false;
            ++cases;
        }
    std::cout << "SPATIAL_MATRIX same_effect cases=" << cases << " passed=1\n";
    return true;
}

bool testDeathAndRevivalMatrix()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : motions)
        {
            Scene scene(role);
            auto state = startMotion(scene, motion);
            if (!verifyStarted(scene, motion, state))
                return false;
            const std::string context = std::string(roleName(role)) + "/" + motionName(motion) + "/death-revival";
            const auto revision = scene.actor->actionManager->getActionRevision();
            scene.actor->beginDie();
            if (role == Role::Player && motion == Motion::JumpAir)
            {
                if (!check(scene.actor->isJumping() && scene.actor->actionManager->getActionRevision() == revision,
                           context + "/player airborne death transition remains deferred") ||
                    !scene.expect(state.occupied, state.reserved, context + "/rejected airborne death"))
                    return false;
                scene.advance(scene.actor->actionLastTime * 2);
                scene.actor->beginDie();
            }
            if (!check(scene.actor->isDying(), context + "/death starts") ||
                !scene.expect(state.cancelPosition, std::nullopt, context + "/visible death keeps its current entry"))
                return false;
            if (state.effect)
                SpatialCoverageTestAccess::advance(*state.effect, 10);
            scene.advance(scene.actor->actionLastTime + 1);
            if (!check(scene.actor->isHiding(), context + "/death animation finishes") ||
                !scene.expect(std::nullopt, std::nullopt, context + "/hidden corpse has no character entry"))
                return false;
            scene.actor->reviveFromDeath();
            if (!check(scene.actor->isStanding() && scene.actor->getPosition() == state.cancelPosition,
                       context + "/revived at finalized position") ||
                !scene.expect(state.cancelPosition, std::nullopt, context + "/revived once"))
                return false;
            if (state.effect)
                SpatialCoverageTestAccess::advance(*state.effect, 10000);
            scene.advance(10000);
            if (!check(scene.actor->getPosition() == state.cancelPosition,
                       context + "/no old movement after revival") ||
                !scene.expect(state.cancelPosition, std::nullopt, context + "/old deadline"))
                return false;
            ++cases;
        }
    std::cout << "SPATIAL_MATRIX death_revival cases=" << cases << " passed=1\n";
    return true;
}

bool testActionAndLockTransitions()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : {Motion::WalkOut, Motion::WalkIn, Motion::RunOut, Motion::RunIn, Motion::HurtWalkOut,
                                  Motion::HurtRunIn, Motion::JumpUp, Motion::JumpAir})
            for (const auto action : {acAttack, acMagic, acSit, acSpecial})
            {
                Scene scene(role);
                const auto state = startMotion(scene, motion);
                if (!verifyStarted(scene, motion, state))
                    return false;
                const auto revision = scene.actor->actionManager->getActionRevision();
                const auto beginTime = scene.actor->actionBeginTime;
                const auto path = scene.actor->stepList;
                const auto direction = scene.actor->direction;
                const bool rejected = motion == Motion::HurtWalkOut || motion == Motion::HurtRunIn ||
                                      motion == Motion::JumpUp || motion == Motion::JumpAir;
                // Exercise the real dispatcher independently from skill admission; skill
                // ownership/admission is covered by the existing magic runtime suites.
                scene.actor->actionManager->changeAction(action);
                const std::string context =
                    std::string(motionName(motion)) + "/action=" + std::to_string(static_cast<int>(action));
                if (rejected)
                {
                    if (!check(scene.actor->actionManager->getActionRevision() == revision &&
                                   scene.actor->actionBeginTime == beginTime && scene.actor->stepList == path &&
                                   scene.actor->direction == direction,
                               context + "/rejected transition preserves state") ||
                        !scene.expect(state.occupied, state.reserved, context + "/rejected footprint"))
                        return false;
                }
                else
                {
                    if (!check(scene.actor->actionManager->getCurrentActionType() == action,
                               context + "/accepted transition") ||
                        !scene.expect(state.occupied, std::nullopt, context + "/accepted footprint"))
                        return false;
                    scene.actor->relocateTo({25, 25}, NPCRelocationReason::ScriptNPCPosition);
                    scene.advance(10000);
                    if (!scene.expect(Point{25, 25}, std::nullopt, context + "/after old deadline"))
                        return false;
                }
                ++cases;
            }
    for (const auto role : roles)
        for (const auto motion : {Motion::WalkOut, Motion::RunIn, Motion::JumpUp, Motion::JumpAir})
            for (int lock = 0; lock < 4; ++lock)
            {
                Scene scene(role);
                const auto state = startMotion(scene, motion);
                const auto beforeTime = scene.actor->getTime();
                const auto beforeOffset = scene.actor->getOffset();
                if (lock == 0)
                    scene.actor->immobilized = true, scene.actor->immobilizedLastTime = 1000;
                if (lock == 1)
                    scene.actor->petrified = true, scene.actor->petrifiedLastTime = 1000;
                if (lock == 2)
                    scene.actor->disableMoveMilliseconds = 1000;
                if (lock == 3)
                    scene.actor->frozen = true, scene.actor->frozenLastTime = 1000;
                scene.advance(10);
                const std::string context = std::string(motionName(motion)) + "/lock=" + std::to_string(lock);
                if (!check(scene.actor->getTime() == beforeTime + (lock == 3 ? 5 : 0),
                           context + "/existing action-clock pause or slowdown") ||
                    !scene.expect(state.occupied, state.reserved, context + "/locked footprint"))
                    return false;
                if (lock != 3 &&
                    !check(scene.actor->getOffset().x == beforeOffset.x && scene.actor->getOffset().y == beforeOffset.y,
                           context + "/paused offset"))
                    return false;
                scene.actor->relocateTo({23, 23}, NPCRelocationReason::ScriptNPCPosition);
                if (!check((lock != 0 || scene.actor->immobilized) && (lock != 1 || scene.actor->petrified) &&
                               (lock != 2 || scene.actor->disableMoveMilliseconds > 0) &&
                               (lock != 3 || scene.actor->frozen),
                           context + "/relocation preserves abnormal state") ||
                    !scene.expect(Point{23, 23}, std::nullopt, context + "/relocated while locked"))
                    return false;
                ++cases;
            }
    std::cout << "SPATIAL_MATRIX actions_and_locks cases=" << cases << " passed=1\n";
    return true;
}

bool testMapReplacementMatrix()
{
    if (!check(writeEmptyMap(), "write real map for displacement replacement"))
        return false;
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : motions)
        {
            Scene scene(role);
            const auto state = startMotion(scene, motion);
            if (!verifyStarted(scene, motion, state))
                return false;
            const auto oldMap = scene.game.map->data;
            const auto revision = scene.actor->actionManager->getActionRevision();
            const std::string context = std::string(motionName(motion)) + "/map replacement";
            if (!check(!scene.game.scriptAPI.loadMap("missing-spatial-coverage.map", false) &&
                           scene.game.map->data == oldMap &&
                           scene.actor->actionManager->getActionRevision() == revision,
                       context + "/preparation failure retains old motion") ||
                !scene.expect(state.occupied, state.reserved, context + "/failed preparation"))
                return false;
            if (!check(scene.game.scriptAPI.loadMap("spatial-coverage.map", false),
                       context + "/actual successful map replacement"))
                return false;
            const bool retained = role == Role::Player || role == Role::Partner;
            if (retained)
            {
                if (!check((scene.actor->isStanding() || scene.actor->isHurting()) && !scene.actor->resumingMove &&
                               scene.actor->stepList.empty() && !scene.actor->hasExternalDisplacement() &&
                               scene.actor->getPosition() == state.cancelPosition,
                           context + "/retained actor exits old motion") ||
                    !scene.expect(state.cancelPosition, std::nullopt, context + "/retained grid"))
                    return false;
            }
            else
            {
                if (!check(!scene.actor->isSceneOwned(), context + "/ordinary actor leaves old map") ||
                    !scene.expect(std::nullopt, std::nullopt, context + "/departed grid"))
                    return false;
            }
            if (state.effect)
                SpatialCoverageTestAccess::advance(*state.effect, 10000);
            scene.advance(10000);
            if (!scene.expect(retained ? std::optional<Point>(state.cancelPosition) : std::nullopt, std::nullopt,
                              context + "/old references after map commit"))
                return false;
            ++cases;
        }
    std::cout << "SPATIAL_MATRIX map_replacement cases=" << cases << " passed=1\n";
    return true;
}

bool testScriptPositionEntryPoints()
{
    int cases = 0;
    for (const auto role : roles)
        for (const auto motion : motions)
            for (int command = 0; command < 4; ++command)
            {
                Scene scene(role);
                auto state = startMotion(scene, motion);
                if (!verifyStarted(scene, motion, state))
                    return false;
                const Point before = scene.actor->getPosition();
                const Point expected =
                    role == Role::Partner && command == 1
                        ? Map::getSubPoint(scene.game.player->getPosition(),
                                           GameElement::normalizeDir(scene.game.player->direction + 4))
                        : Point{command == 3 ? before.x : 22, 24};
                const std::string name = "'" + scene.actor->npcName + "'";
                std::string source;
                if (command == 0)
                    source = "setnpcpos(" + name + ",22,24);";
                if (command == 1)
                    source = "setplayerpos(" + name + ",22,24);";
                if (command == 2)
                    source = "addnpcproperty(" + name + ",'MapX'," + std::to_string(22 - before.x) + ");" +
                             "addnpcproperty(" + name + ",'MapY'," + std::to_string(24 - before.y) + ");";
                if (command == 3)
                    source = "setnpcpos(" + name + ",-1,24);";
                source += "assign('CoveragePositionContinued',1);";
                auto bytes = std::make_unique<char[]>(source.size());
                std::copy(source.begin(), source.end(), bytes.get());
                const std::string context = std::string(motionName(motion)) + "/lua-entry=" + std::to_string(command);
                const auto result = scene.game.script.runScript(bytes, static_cast<int>(source.size()));
                if (!check(result == LUA_OK && scene.game.varList.getInteger("CoveragePositionContinued") == 1 &&
                               scene.actor->getPosition() == expected && !scene.actor->hasExternalDisplacement() &&
                               !scene.actor->resumingMove,
                           context + "/actual Lua position entry") ||
                    !scene.expect(expected, std::nullopt, context + "/immediate complete grid"))
                {
                    const auto actual = scene.actor->getPosition();
                    std::cerr << "LUA_POSITION role=" << roleName(role) << " source=" << source << " status=" << result
                              << " actor=" << scene.actor->npcName << " actual=" << actual.x << ',' << actual.y
                              << " external=" << scene.actor->hasExternalDisplacement()
                              << " resuming=" << scene.actor->resumingMove << '\n';
                    return false;
                }
                if (state.effect)
                    SpatialCoverageTestAccess::advance(*state.effect, 10000);
                scene.advance(10000);
                if (!check(scene.actor->getPosition() == expected, context + "/no stale writer") ||
                    !scene.expect(expected, std::nullopt, context + "/old deadline"))
                    return false;
                ++cases;
            }
    std::cout << "SPATIAL_MATRIX lua_position_entries cases=" << cases << " passed=1\n";
    return true;
}

bool testCapacityAndPartnerTransfer()
{
    Scene scene(Role::Partner);
    const auto state = startMotion(scene, Motion::HurtRunIn);
    const auto begin = scene.actor->actionBeginTime;
    for (int repeat = 0; repeat < 4; ++repeat)
    {
        scene.game.partnerManager.extractPartnerListFromNPCManager();
        if (!scene.expect(std::nullopt, std::nullopt, "partner temporary extraction"))
            return false;
        scene.game.partnerManager.transferPartnerListToNPCManager();
        if (!check(scene.actor->isHurting() && scene.actor->resumingMove && scene.actor->actionBeginTime == begin,
                   "temporary partner transfer preserves Hurt half-step and clock") ||
            !scene.expect(state.occupied, state.reserved, "partner temporary reinsertion"))
            return false;
    }
    scene.actor->relocateTo({10, 12}, NPCRelocationReason::PartnerRegroup);
    std::vector<std::shared_ptr<NPC>> extras;
    std::vector<SpatialTestQueries::ExpectedActor> expected;
    for (int count = 1; count < NPCPersistence::MaximumRuntimeNpcCount; ++count)
    {
        auto actor = std::make_shared<NPC>();
        actor->setPosition({0, 0}, false);
        scene.game.npcManager->addNPC(actor);
        extras.push_back(actor);
        expected.push_back({actor.get(), Point{0, 0}, std::nullopt});
    }
    scene.game.npcManager->addNPC(scene.actor);
    auto rejected = std::make_shared<NPC>();
    rejected->setPosition({2, 2}, false);
    scene.game.npcManager->addNPC(rejected);
    return check(scene.game.npcManager->npcList.size() == NPCPersistence::MaximumRuntimeNpcCount &&
                     !rejected->isSceneOwned(),
                 "capacity rejects a new actor and keeps duplicate membership unique") &&
           scene.expect(Point{10, 12}, std::nullopt, "complete capacity grid", expected);
}

bool testReentrantMovementScripts()
{
    if (!writeEmptyMap())
        return false;
    for (int operation = 0; operation < 3; ++operation)
        for (const bool running : {false, true})
        {
            Scene scene(Role::Player);
            if (operation == 2)
            {
                scene.actor->setPosition({22, 24});
                if (!check(scene.game.player->save(1) && scene.game.magicManager.save(1) &&
                               scene.game.goodsManager.save(1),
                           "prepare actual second character snapshots"))
                    return false;
                scene.actor->setPosition({10, 12});
            }
            scene.game.mapFolderName = "spatial-callback";
            scene.game.global.data.mapName = "spatial-callback.map";
            const std::string file = "callback-" + std::to_string(operation) + ".lua";
            const std::string script = (operation == 1   ? "loadmap('spatial-coverage.map');"
                                        : operation == 2 ? "playerchange(1);"
                                                         : "") +
                                       std::string("setplayerpos(22,24);add('SpatialCallbackRuns',1);");
            if (!writeResourceFixture("script/map/spatial-callback/" + file, script.data(), script.size()))
                return false;
            scene.game.traps.resetToEmpty();
            scene.game.traps.set("spatial-callback", 1, file);
            scene.game.map->data->tile[14][10].trap = 1;
            if (running)
                scene.actor->beginRun({10, 14}, true);
            else
                scene.actor->beginWalk({10, 14});
            scene.advance(scene.actor->stepLastTime * 2);
            scene.game.runScriptTaskList();
            const std::string context = "trap-callback=" + std::to_string(operation) + (running ? "/run" : "/walk");
            if (!check(scene.game.varList.getInteger("SpatialCallbackRuns") == 1 &&
                           scene.actor->getPosition() == Point{22, 24} &&
                           (operation != 2 || scene.game.global.data.characterIndex == 1),
                       context + "/actual script completes once") ||
                !scene.expect(Point{22, 24}, std::nullopt, context + "/old action returned"))
                return false;
            scene.advance(10000);
            if (!scene.expect(Point{22, 24}, std::nullopt, context + "/old deadline"))
                return false;
        }
    {
        Scene scene;
        scene.game.mapFolderName = "spatial-callback";
        const std::string script = "delnpc('CoverageActor');assign('DeletedDuringUpdate',1);";
        if (!writeResourceFixture("script/map/spatial-callback/delete.lua", script.data(), script.size()))
            return false;
        scene.actor->timerScriptFile = "delete.lua";
        scene.actor->timerScriptInterval = 1;
        scene.actor->beginWalk({10, 14});
        scene.advance(scene.actor->stepLastTime);
        if (!check(scene.game.varList.getInteger("DeletedDuringUpdate") == 1 && !scene.actor->isSceneOwned(),
                   "real timer script deletes the stepping NPC and continues Lua") ||
            !scene.expect(std::nullopt, std::nullopt, "deletion inside live NPC update"))
            return false;
        scene.advance(10000);
        if (!scene.expect(std::nullopt, std::nullopt, "deleted callback actor never reenters"))
            return false;
    }
    std::cout << "SPATIAL_MATRIX reentrant_scripts cases=7 passed=1\n";
    return true;
}
} // namespace

bool runMovementSpatialMatrixTests()
{
    ResourceScope resource;
    SaveFileManager::CurrentPathScope savePath("save/spatial-coverage");
    if (!savePath.valid())
        return false;
    Element::resetApplicationQuitState();
    bool ok = testWalkRunGeometry();
    ok = testMovementSpeedChanges() && ok;
    ok = testRelocationMatrix() && ok;
    ok = testVisibilityAndRemovalMatrix() && ok;
    ok = testExternalTakeoverMatrix() && ok;
    ok = testSameEffectBindings() && ok;
    ok = testDeathAndRevivalMatrix() && ok;
    ok = testActionAndLockTransitions() && ok;
    ok = testMapReplacementMatrix() && ok;
    ok = testScriptPositionEntryPoints() && ok;
    ok = testCapacityAndPartnerTransfer() && ok;
    return testReentrantMovementScripts() && ok;
}
