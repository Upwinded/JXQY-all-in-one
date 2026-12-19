#include "NPCActionMove.h"
#include "../NPC.h"
#include "../Player.h"
#include "../../GameManager/GameManager.h"

NPCActionMove::NPCActionMove(NPC* npc, NPCActionType normal, NPCActionType fight)
    : NPCActionBase(npc), normalType(normal), fightType(fight)
{
}

void NPCActionMove::selectAnimation(bool refreshDuration)
{
    const auto animation = isFightActionAvailable(normalType, fightType) ? fightType : normalType;
    if (refreshDuration || _npc->nowAction != animation)
    {
        _npc->nowAction = animation;
        _npc->actionLastTime = _npc->getActionTime(animation);
    }
}

void NPCActionMove::playSound()
{
    _npc->playSound(isFightActionAvailable(normalType, fightType) ? fightType : normalType);
}

void NPCActionMove::updateStepDuration()
{
    calStepLastTime(normalType == acRun ? _npc->getAdjustedRunSpeed() : _npc->getAdjustedWalkSpeed());
}

bool NPCActionMove::isCurrentMovement() const
{
    const auto current = _npc->actionManager->getCurrentActionType();
    return current == normalType || current == fightType;
}

void NPCActionMove::enter()
{
    // 从中断恢复移动的情况（如受击后恢复）
    if (_npc->resumingMove)
    {
        _npc->resumingMove = false;
        _npc->direction = _npc->savedDirection;
        _npc->stepState = _npc->savedStepState;
        _npc->stepBeginTime += _npc->getTime() - _npc->hurtBeginStepTime;

        if (_npc->savedStepState == ssIn && _npc->savedReservedPosition.has_value())
        {
            _previousPosition = *_npc->savedReservedPosition;
        }
        else
        {
            _previousPosition = _npc->position;
        }

        selectAnimation(true);
        _npc->actionBeginTime = _npc->getTime();
        _npc->cancelMoveResumeState();
        return;
    }

    // 新开始移动的情况
    _npc->clearStep();
    if (_npc->stepList.empty())
    {
        _npc->beginStand();
        return;
    }

    _npc->offset = { 0, 0 };
    _npc->stepState = ssOut;
    _npc->stepBeginTime = _npc->getTime();
    _npc->actionBeginTime = _npc->getTime();
    _previousPosition = _npc->position;

    selectAnimation(true);
    updateStepDuration();
    _npc->synchronizeSpatialFootprint();
    playSound();
}

void NPCActionMove::update(UTime frameTime)
{
    const auto revision = _npc->actionManager->getActionRevision();
    if (normalType == acWalk)
    {
        if (auto player = dynamic_cast<Player*>(_npc))
        {
            player->recoverWhenStandingOrWalking();
        }
    }
    selectAnimation(false);
    // 动画循环播放，到达动作时长后重新播放并播放音效
    if (_npc->getTime() - _npc->actionBeginTime >= _npc->actionLastTime)
    {
        playSound();
        _npc->actionBeginTime += _npc->actionLastTime;
    }

    // 步进状态机循环处理
    while (1)
    {
        if (_npc->getTime() - _npc->stepBeginTime < _npc->stepLastTime)
        {
            break;
        }

        if (_npc->stepState == ssIn)
        {
            processStepIn();
        }
        else if (_npc->stepState == ssOut)
        {
            if (_npc->stepList.empty())
            {
                _npc->beginStand();
                return;
            }
            processStepOut();
        }
        else
        {
            break;
        }

        if (_npc->actionManager->getActionRevision() != revision || !isCurrentMovement()) return;
    }
    updateOffset();
}

void NPCActionMove::exit()
{
    if (!_npc->resumingMove) _npc->clearStep();
}

bool NPCActionMove::canTransitionTo(NPCActionType type) const
{
    return type != normalType && type != fightType;
}

void NPCActionMove::retarget()
{
    if (_npc->stepList.empty())
    {
        _npc->beginStand();
        return;
    }
    _npc->offset = { 0, 0 };
    _npc->stepState = ssOut;
    // A queued move accepted at the tile center continues the existing
    // clock. Keep the fraction of this frame already spent on the next step.
    _npc->stepBeginTime = _npc->processingStepIn
        ? _npc->stepBeginTime + _npc->stepLastTime : _npc->getTime();
    _previousPosition = _npc->position;
    _npc->direction = _npc->getDirection(_npc->stepList[0]);
    updateStepDuration();
    _npc->synchronizeSpatialFootprint();
    selectAnimation(true);
    updateOffset();
}

// 到达目标格子后的处理，依次检查玩家逻辑、战斗AI、跟随逻辑，然后提交下一步
void NPCActionMove::processStepIn()
{
    const auto revision = _npc->actionManager->getActionRevision();
    struct StepInProcessingGuard
    {
        NPC* npc;
        explicit StepInProcessingGuard(NPC* value) : npc(value)
        {
            npc->processingStepIn = true;
        }
        ~StepInProcessingGuard()
        {
            npc->processingStepIn = false;
        }
    } stepInGuard(_npc);

    // 从地图数据中移除上一步位置
    _npc->clearStep();

    bool canWalkNextStep = false;
    // 弹出已完成的步进
    if (!_npc->stepList.empty())
    {
        _npc->stepList.pop_front();
    }

    Player* player = dynamic_cast<Player*>(_npc);

    // 依次检查：玩家踏入逻辑 -> 战斗AI -> 跟随逻辑
    StepResult result = handlePlayerStepIn(player);
    if (result == StepResult::Terminated || _npc->actionManager->getActionRevision() != revision)
    {
        return;
    }

    if (_npc->finishScriptMoveAtOccupiedDestination())
    {
        return;
    }

    result = handleBattleStepIn(player);
    if (result == StepResult::Terminated || _npc->actionManager->getActionRevision() != revision)
    {
        return;
    }

    result = handleFollowerStepIn(player, canWalkNextStep);
    if (result == StepResult::Terminated || _npc->actionManager->getActionRevision() != revision)
    {
        return;
    }
    if (isCurrentMovement())
    {
        // Only reconsider the unreserved tail after events on this tile.
        if (normalType == acWalk) _npc->tryShortenScriptWalk();
        commitNextStep(player, canWalkNextStep);
    }
}

// 玩家踏入时检查陷阱、NPC交互（攻击/对话/物体触发）、下一个动作
StepResult NPCActionMove::handlePlayerStepIn(Player* player)
{
    if (!player)
    {
        return StepResult::Continue;
    }

    // 检查是否踩到陷阱
    if (gm->map->haveTraps(_npc->position))
    {
        NPC* npc = _npc;
        int trapIndex = gm->map->getTrapIndex(npc->position);
        player->nextAction = nullptr;
        if (normalType == acRun || npc->isRunning())
        {
            player->resetRecoveryTime(npc->getTime());
        }
        npc->stepList.resize(0);
        npc->actionBeginTime = npc->stepBeginTime + npc->stepLastTime;
        npc->offset = { 0, 0 };
        npc->beginStand();
        gm->runTrapScript(trapIndex);
        return StepResult::Terminated;
    }

    // 统一由 Player 处理旧兼容路径与严格手柄交互的到达重验。
    if (player->nextAction == nullptr && player->nextDest != ndNone
        && player->handleQueuedInteractionAtCurrentPosition())
    {
        return StepResult::Terminated;
    }

    // 检查是否有下一个移动动作需要处理
    if (tryHandleMoveNextAction(player, false, normalType == acRun))
    {
        return StepResult::Terminated;
    }

    // 如果下一个动作不是移动类型，则停止移动
    if (player->nextAction != nullptr)
    {
        auto action = player->nextAction->action;
        bool isMoveAction = (action == acWalk || action == acAWalk || action == acRun || action == acARun);
        if (!isMoveAction)
        {
            _npc->stepList.resize(0);
            _npc->offset = { 0, 0 };
            if (normalType == acRun || _npc->isRunning())
            {
                player->resetRecoveryTime(_npc->getTime());
            }
            _npc->beginStand();
            return StepResult::Terminated;
        }
    }

    return StepResult::Continue;
}


StepResult NPCActionMove::handleFollowerStepIn(Player* player, bool& canWalkNextStep)
{
    // Only the running action excludes player follow commands.
    if ((normalType == acRun && player) || !_npc->isFollowAIEnabled()) return StepResult::Continue;
    auto leader = _npc->resolveFollowTarget();
    if (!leader || NPC::shouldPrioritizeCombatMovement(
        _npc->kind, gm->global.data.PartnerCombat, _npc->hasActiveCombatWork()))
    {
        return StepResult::Continue;
    }

    if (_npc->isFollowAttack(leader) && _npc->kind != nkPartner)
    {
        if (!_npc->isAIEnabled()) return StepResult::Continue;
        const auto chase = resolveChaseTarget(leader);
        if (!chase)
        {
            _npc->stepList.clear();
            _npc->clearCombatTargetMemory();
            _npc->beginStand();
            return StepResult::Terminated;
        }
        _npc->offset = { 0, 0 };
        if (chase->visible && _npc->evaluateAndPlan(leader) && _npc->executeActionPlan(leader))
        {
            // Replanning can keep this movement active. Commit its next step
            // so the same tile entry is not processed again in this frame.
            return isCurrentMovement() ? StepResult::Continue : StepResult::Terminated;
        }
        _npc->changeFollowAttack(chase->position);
    }
    else
    {
        _npc->offset = { 0, 0 };
        const auto movement = chooseFollowMovement(leader->position);
        if (movement == acStand)
        {
            _npc->beginStand();
            return StepResult::Terminated;
        }
        if (_npc->kind == nkPartner)
        {
            const int radius = gm->global.getPartnerFollowRadius();
            auto& route = _npc->stepList;
            // A temporary reservation at a narrow exit can force a long detour.
            // Recheck those routes as the leader clears the passage.
            const int directSteps = Map::calDistance(_npc->position, leader->position) - radius;
            if (movement == normalType && !route.empty()
                && static_cast<int>(route.size()) <= directSteps + 1
                && Map::calDistance(route.back(), leader->position) <= radius
                && gm->map->canWalk(route.back()) && gm->map->canSee(route.back(), leader->position)
                && gm->map->canWalkDirectlyTo(_npc->position, _npc->getDirection(route.front())))
            {
                canWalkNextStep = true;
                return StepResult::Continue;
            }
            route.clear();
            _npc->startRadiusMove(leader->position, radius, movement == acRun, _previousPosition);
            canWalkNextStep = !route.empty();
            return StepResult::Continue;
        }
        _npc->stepList.clear();
        if (movement == acRun)
        {
            _npc->changeFollowRun(leader->position);
        }
        else
        {
            _npc->changeFollowWalk(leader->position);
        }
    }
    canWalkNextStep = !_npc->stepList.empty();
    return StepResult::Continue;
}

StepResult NPCActionMove::handleBattleStepIn(Player* player)
{
    if (!player && _npc->isAIEnabled() &&
        (_npc->kind == nkBattle || (_npc->kind == nkPartner && gm->global.data.PartnerCombat)))
    {
        auto self = std::dynamic_pointer_cast<NPC>(_npc->getMySharedPtr());
        if (gm->npcManager->scheduleBattleAction(self) && !isCurrentMovement())
        {
            return StepResult::Terminated;
        }
    }
    return StepResult::Continue;
}

bool NPCActionMove::canPassCorner() const
{
    if (_npc->direction % 2 != 0 || _npc->kind == nkFlyingAnimal) return true;
    int first = _npc->direction + 1;
    int second = _npc->direction - 1;
    _npc->limitDir(&first);
    _npc->limitDir(&second);
    return gm->map->canPass(gm->map->getSubPoint(_npc->position, first)) &&
        gm->map->canPass(gm->map->getSubPoint(_npc->position, second));
}

void NPCActionMove::commitNextStep(Player* player, bool canWalkNextStep)
{
    const bool running = normalType == acRun;
    if (!_npc->stepList.empty() && _npc->canEnterMoveStep(_npc->stepList.front()))
    {
        const bool spendThew = running && player && !scripted && !player->ignoresRunThewCost();
        if (spendThew && player->thew < RUN_THEW_COST)
        {
            player->resetRecoveryTime(_npc->getTime());
            if (player->continueMapMoveByWalking()) return;
            _npc->stepList.clear();
            _npc->beginStand();
            gm->showMessage("体力不足");
            return;
        }
        _npc->direction = _npc->getDirection(_npc->stepList.front());
        canWalkNextStep = canPassCorner();
        if (canWalkNextStep)
        {
            _npc->stepState = ssOut;
            if (spendThew) player->thew -= RUN_THEW_COST;
            // Preserve the order of the timer and spatial updates for each direction.
            const bool odd = _npc->direction % 2 != 0;
            if (odd) _npc->stepBeginTime += _npc->stepLastTime;
            _npc->synchronizeSpatialFootprint();
            _npc->direction = _npc->getDirection(_npc->stepList.front());
            if (!odd) _npc->stepBeginTime += _npc->stepLastTime;
            updateStepDuration();
        }
    }
    if (!canWalkNextStep)
    {
        if (tryHandleMoveNextAction(player, true, running)) return;
        if (player && (running || _npc->isRunning()))
        {
            player->resetRecoveryTime(_npc->getTime());
        }
        _npc->stepList.clear();
        _npc->beginStand();
    }
}

// 离开当前格子，更新位置和地图数据
void NPCActionMove::processStepOut()
{
    _previousPosition = _npc->position;
    const Point destination = _npc->stepList.front();
    _npc->stepState = ssIn;
    _npc->stepBeginTime += _npc->stepLastTime;
    _npc->commitDisplacement({ destination, _npc->offset, _previousPosition }, DisplacementContinuity::Continuous);
}

// 获取当前占用的格子位置（用于地图数据管理）
std::optional<Point> NPCActionMove::getReservedPosition() const
{
    if (_npc->stepState == ssOut)
    {
        if (!_npc->stepList.empty()) return _npc->stepList.front();
    }
    else if (!_npc->processingStepIn && _previousPosition.x >= 0 && _previousPosition.y >= 0) return _previousPosition;
    return std::nullopt;
}

// 计算当前步进的像素偏移量实现平滑移动
void NPCActionMove::updateOffset()
{
    _npc->calOffset(_npc->getTime() - _npc->stepBeginTime, _npc->stepLastTime);
}
