#include "NPCActionBase.h"
#include "../Map.h"
#include "../NPC.h"
#include "../Player.h"
#include "../../GameManager/GameManager.h"
#include "../../Config/Config.h"
#include "../../../Image/IMP.h"
#include <algorithm>
#include <cmath>

// 构造函数，初始化关联的NPC对象
NPCActionBase::NPCActionBase(NPC* npc)
    : _npc(npc)
{
}

// 判断是否可以从当前动作转换到指定动作，默认允许所有转换
bool NPCActionBase::canTransitionTo(NPCActionType type) const
{
    return true;
}

// 获取当前动作的图像资源及偏移量，默认返回空
_shared_image NPCActionBase::getActionImage(int* offsetx, int* offsety)
{
    return nullptr;
}

// 获取当前动作的阴影图像及偏移量，默认返回空
_shared_image NPCActionBase::getActionShadow(int* offsetx, int* offsety)
{
    return nullptr;
}

// 获取当前动作的持续时间，默认返回0
UTime NPCActionBase::getActionTime() const
{
    return 0;
}

// 播放当前动作的音效，默认空实现
void NPCActionBase::playSound()
{
}

// 判断战斗动作是否可用（处于战斗状态且动作资源可用）
bool NPCActionBase::isFightActionAvailable(NPCActionType normalAction, NPCActionType fightAction) const
{
    bool fightActionAvailable = _npc->canDoAction(fightAction);
    if (_npc->fightState.get() && fightActionAvailable)
    {
        return true;
    }
    if (fightActionAvailable && !_npc->canDoAction(normalAction))
    {
        return true;
    }
    return false;
}

bool NPCActionBase::shouldDisplayFightAction(NPCActionType normalAction, NPCActionType fightAction) const
{
    if (dynamic_cast<Player*>(_npc) && !Config::showCombatStance && _npc->canDoAction(normalAction))
    {
        return false;
    }
    return isFightActionAvailable(normalAction, fightAction);
}

// 尝试处理玩家的下一个移动动作（行走/跑步切换）
// resetCurrentPath: 是否重置当前路径
// setRecoveryWhenSwitchToWalk: 切换到行走时是否设置恢复时间
bool NPCActionBase::tryHandleMoveNextAction(Player* player, bool resetCurrentPath, bool setRecoveryWhenSwitchToWalk)
{
    if (player == nullptr || player->nextAction == nullptr)
    {
        return false;
    }
    auto action = player->nextAction->action;
    const bool evaluateRunThewForPath = player->nextAction->evaluateRunThewForPath;
    bool isWalkAction = (action == acWalk || action == acAWalk);
    bool isRunAction = (action == acRun || action == acARun);
    if (!isWalkAction && !(isRunAction && (!player->isRunDisabled() || evaluateRunThewForPath)))
    {
        return false;
    }

    Point dest = player->nextAction->dest;
    player->nextDest = player->nextAction->destKind;
    player->nextDestUseRightScript = player->nextAction->useRightScript;
    player->nextDestStrictWorldInteraction = player->nextAction->strictWorldInteraction;
    player->nextDestRequestedRunning = isRunAction;
    player->destGE = player->nextAction->destGE;
    player->nextAction = nullptr;

    if (isWalkAction && setRecoveryWhenSwitchToWalk)
    {
        player->resetRecoveryTime(_npc->getTime());
    }

    if (!resetCurrentPath)
    {
        if (evaluateRunThewForPath)
        {
            return player->moveToWithRunThewBudget(dest, true);
        }
        if (isWalkAction)
        {
            return player->changeWalk(dest);
        }
        else
        {
            return player->changeRun(dest);
        }
    }

    NPC* npc = _npc;
    const auto revision = npc->actionManager->getActionRevision();
    bool success = false;
    if (evaluateRunThewForPath)
    {
        success = player->moveToWithRunThewBudget(dest, true);
    }
    else if (isWalkAction)
    {
        success = player->changeWalk(dest);
    }
    else
    {
        success = player->changeRun(dest);
    }
    
    if (npc->actionManager->getActionRevision() != revision) return true;
    if (!success)
    {
        npc->clearStep();
        npc->offset = { 0, 0 };
        npc->stepList.resize(0);
    }
    
    return success;
}

// 根据实际下一格的投影距离计算每步持续时间。
void NPCActionBase::calStepLastTime(float speed)
{
    if (_npc == nullptr)
    {
        return;
    }
    if (speed <= 0.0f)
    {
        speed = 0.1f;
    }
    float stepDistance = 1.0f;
    Point stepPosition = !_npc->stepList.empty() ? _npc->stepList.front() : Map::getSubPoint(_npc->position, _npc->direction);
    if ((getActionType() == acRun || getActionType() == acARun) && gm->global.runSpeedPixelsPerSecond > 0)
    {
        const auto delta = Map::getTilePosition(stepPosition, _npc->position);
        // Each tile step has an outgoing and an incoming half.
        const double halfStepMilliseconds = std::hypot(static_cast<double>(delta.x), static_cast<double>(delta.y))
            * 500.0 / gm->global.runSpeedPixelsPerSecond / _npc->getMoveSpeedFold()
            * SPEED_TIME_DEFAULT / Config::getGameSpeed();
        _npc->stepLastTime = static_cast<UTime>(std::max(1.0, std::round(halfStepMilliseconds)));
        return;
    }
    stepDistance = Map::getTileDistance(_npc->position, { 0.0f, 0.0f }, stepPosition, { 0.0f, 0.0f });
    if (stepDistance <= 0.0f)
    {
        stepDistance = 1.0f;
    }
    auto tempStepLastTime = (0.5f / speed / (float)Config::getGameSpeed());
    // Even at script-defined speeds, each half-step must advance the movement clock.
    _npc->stepLastTime = static_cast<UTime>(std::max(1.0f, std::round(stepDistance * tempStepLastTime)));
}

std::optional<NPCActionBase::ChaseTarget> NPCActionBase::resolveChaseTarget(
    const std::shared_ptr<NPC>& target) const
{
    if (!_npc->isCombatTargetValid(target)) return std::nullopt;

    ChaseTarget chase{ target->position, _npc->canSee(target->position) };
    if (chase.visible)
    {
        _npc->rememberCombatTargetPosition(target);
    }
    else
    {
        auto lastPosition = _npc->getCombatTargetMemoryPosition(target);
        if (!lastPosition) return std::nullopt;
        chase.position = *lastPosition;
    }

    auto distance = gm->map->calDistance(_npc->position, chase.position);
    if (distance > _npc->visionRadius * 2 || (!chase.visible && distance <= 1))
    {
        return std::nullopt;
    }
    return chase;
}

NPCActionType NPCActionBase::chooseFollowMovement(Point destination) const
{
    const auto distance = gm->map->calDistance(_npc->position, destination);
    const bool partner = _npc->kind == nkPartner;
    const int radius = partner ? gm->global.getPartnerFollowRadius() : NPC_FOLLOW_RADIUS;
    const int runRadius = partner ? gm->global.getPartnerFollowRunRadius() : NPC_FOLLOW_RADIUS_RUN;
    // The run radius starts pursuit. Match a walking leader for the last
    // step so the partner doesn't run into the tile being vacated.
    const bool catchingUp = partner && _npc->isRunning() && distance > radius
        && (distance - radius > 1 || !gm->player->isWalking());
    if ((distance > runRadius || catchingUp) && _npc->canDoAction(acRun)) return acRun;
    return distance > radius ? acWalk : acStand;
}
