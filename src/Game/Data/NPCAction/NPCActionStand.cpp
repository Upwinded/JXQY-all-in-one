#include <cmath>
#include "../../../Engine/Engine.h"
#include "NPCActionStand.h"
#include "../NPC.h"
#include "../Player.h"
#include "../../GameManager/GameManager.h"
#include "../../../Image/IMP.h"


NPCActionStand::NPCActionStand(NPC* npc)
    : NPCActionBase(npc)
{
}

void NPCActionStand::enter()
{
    auto* player = dynamic_cast<Player*>(_npc);
    if (player == nullptr || player->nextDest == ndNone
        || (!player->nextDestStrictWorldInteraction && player->nextDest != ndTalk))
    {
        _npc->destGE.reset();
    }
    _npc->clearStep();
    _npc->cancelMoveResumeState();
    _npc->stepList.resize(0);
    _npc->offset = { 0, 0 };
    _useAlternate = false;
    _npc->actionBeginTime = _npc->getTime();
    
    if (isFightActionAvailable(acStand, acAStand))
    {
        _npc->nowAction = acAStand;
        _npc->actionLastTime = _npc->getActionTime(acAStand);
    }
    else
    {
        _npc->nowAction = acStand;
        _npc->actionLastTime = _npc->getActionTime(acStand);
    }
    playSound();
}

void NPCActionStand::update(UTime frameTime)
{
    Player* player = dynamic_cast<Player*>(_npc);
    if (player)
    {
        player->recoverWhenStandingOrWalking();
        if (player->logicRunning)
        {
            player->haveAsyncDest = false;
        }
    }

    if (_npc->haveAsyncDest)
    {
        if (_npc->position != _npc->gotoExDest)
        {
            if (gm->map->canWalk(_npc->gotoExDest))
            {
                _npc->beginWalk(_npc->gotoExDest);
                return;
            }
        }
        else
        {
            _npc->haveAsyncDest = false;
        }
    }

    bool npcAIEnabled = _npc->isAIEnabled();
    if (npcAIEnabled && player == nullptr &&
        (_npc->kind == nkBattle || (_npc->kind == nkPartner && gm->global.data.PartnerCombat)))
    {
        if (_npc->tryKeepDistanceWhenFriendDeath())
        {
            return;
        }
        if (_npc->getTime() - _npc->lastBattleScanTime >= NPC_BATTLE_SCAN_INTERVAL)
        {
            _npc->lastBattleScanTime = _npc->getTime();
            auto selfPtr = std::dynamic_pointer_cast<NPC>(_npc->getMySharedPtr());
            bool actionHandled = gm->npcManager->scheduleBattleAction(selfPtr);
            if (actionHandled)
            {
                return;
            }
        }
    }

	bool hasCombatWork = _npc->hasActiveCombatWork();
	if (_npc->isFollowAIEnabled() && _npc->hasFollowTarget() && !hasCombatWork)
	{
		UTime now = _npc->getTime();
		auto scheduleFollowCheck = [&]()
		{
			const int jitter = NPC_FOLLOW_INTERVAL_RANDOM_RANGE > 0
				? _npc->engine->getRand(NPC_FOLLOW_INTERVAL_RANDOM_RANGE - 1) : 0;
			_npc->nextFollowCheckTime = now + NPC_FOLLOW_INTERVAL + jitter;
		};
		if (_npc->nextFollowCheckTime == 0) scheduleFollowCheck();
		// A little slack avoids starting and stopping on every single tile.
		// Keep the regular retry interval when the previous search failed.
		const bool fallingBehind = _npc->kind == nkPartner && gm->player && gm->map
			&& gm->map->calDistance(_npc->position, gm->player->getPosition()) - 1 > gm->global.getPartnerFollowRadius()
			&& (_npc->lastPathFindFailTime == 0 || now - _npc->lastPathFindFailTime >= NPC_FOLLOW_INTERVAL);
		if (now >= _npc->nextFollowCheckTime || fallingBehind)
		{
			auto leader = _npc->resolveFollowTarget();
			if (leader && _npc->isFollowAttack(leader) && _npc->kind != nkPartner)
			{
				const auto chase = resolveChaseTarget(leader);
				if (!chase)
				{
					_npc->clearCombatTargetMemory();
					_npc->beginStand();
				}
				else if (!chase->visible || !(_npc->evaluateAndPlan(leader) && _npc->executeActionPlan(leader)))
				{
					_npc->beginFollowAttack(chase->position);
				}
			}
			else if (leader)
			{
				const auto movement = chooseFollowMovement(leader->position);
				if (movement == acRun) _npc->beginFollowRun(leader->position);
				else if (movement == acWalk) _npc->beginFollowWalk(leader->position);
			}
			_npc->lastTimeTryingToFollow = now;
			scheduleFollowCheck();
			if (leader) return;
		}
	}

    if (player == nullptr && _npc->tryMoveToDestinationMapPosition())
    {
        return;
    }

    const UTime currentTime = _npc->getTime();
    if (currentTime >= _npc->actionBeginTime
        && currentTime - _npc->actionBeginTime >= _npc->actionLastTime)
    {
        _npc->actionBeginTime += _npc->actionLastTime;
        
        if (isFightActionAvailable(acStand, acAStand))
        {
            _npc->nowAction = acAStand;
            _npc->actionLastTime = _npc->getActionTime(acAStand);
            playSound();
        }
        else
        {
            if (!_useAlternate && _npc->canDoAction(acStand1) && _npc->engine->getRand(5) == 0)
            {
                _npc->nowAction = acStand1;
                _npc->actionLastTime = _npc->getActionTime(acStand1);
                _useAlternate = true;
            }
            else
            {
                _npc->nowAction = acStand;
                _npc->actionLastTime = _npc->getActionTime(acStand);
                _useAlternate = false;
            }
            playSound();
        }
    }
}

void NPCActionStand::exit()
{
}

bool NPCActionStand::canTransitionTo(NPCActionType type) const
{
    return type != acStand && type != acStand1 && type != acAStand;
}

_shared_image NPCActionStand::getActionImage(int* offsetx, int* offsety)
{
    const UTime currentTime = _npc->getTime();
    const UTime elapsedTime = currentTime >= _npc->actionBeginTime
        ? currentTime - _npc->actionBeginTime
        : 0;
    if (shouldDisplayFightAction(acStand, acAStand))
    {
        return IMP::loadImageForDirection(_npc->res.astand.imagePackage, _npc->direction,
            elapsedTime, offsetx, offsety);
    }
    
    if (_useAlternate && _npc->canDoAction(acStand1))
    {
        return IMP::loadImageForDirection(_npc->res.stand1.imagePackage, _npc->direction,
            elapsedTime, offsetx, offsety);
    }
    
    return IMP::loadImageForDirection(_npc->res.stand.imagePackage, _npc->direction,
        elapsedTime, offsetx, offsety);
}

_shared_image NPCActionStand::getActionShadow(int* offsetx, int* offsety)
{
    const UTime currentTime = _npc->getTime();
    const UTime elapsedTime = currentTime >= _npc->actionBeginTime
        ? currentTime - _npc->actionBeginTime
        : 0;
    if (shouldDisplayFightAction(acStand, acAStand))
    {
        return IMP::loadImageForDirection(_npc->res.astand.shadowPackage, _npc->direction,
            elapsedTime, offsetx, offsety);
    }
    
    if (_useAlternate && _npc->canDoAction(acStand1))
    {
        return IMP::loadImageForDirection(_npc->res.stand1.shadowPackage, _npc->direction,
            elapsedTime, offsetx, offsety);
    }
    
    return IMP::loadImageForDirection(_npc->res.stand.shadowPackage, _npc->direction,
        elapsedTime, offsetx, offsety);
}

UTime NPCActionStand::getActionTime() const
{
    if (isFightActionAvailable(acStand, acAStand))
    {
        return IMP::getIMPImageActionTime(_npc->res.astand.imagePackage);
    }
    
    if (_useAlternate && _npc->canDoAction(acStand1))
    {
        return IMP::getIMPImageActionTime(_npc->res.stand1.imagePackage);
    }
    
    return IMP::getIMPImageActionTime(_npc->res.stand.imagePackage);
}

void NPCActionStand::playSound()
{
    if (isFightActionAvailable(acStand, acAStand))
    {
        _npc->playSound(acAStand);
    }
    else if (_useAlternate)
    {
        _npc->playSound(acStand1);
    }
    else
    {
        _npc->playSound(acStand);
    }
}
