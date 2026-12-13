#include "NPCActionJump.h"
#include "../NPC.h"
#include "../ProjectedMovement.h"
#include "../Player.h"
#include "../../GameManager/GameManager.h"
#include "../../Config/Config.h"
#include "../../../Image/IMP.h"
#include <cmath>

NPCActionJump::NPCActionJump(NPC* npc)
    : NPCActionBase(npc)
{
}

void NPCActionJump::enter()
{
    _npc->destGE.reset();
    _npc->offset = { 0, 0 };
    _npc->actionBeginTime = _npc->getTime();
    _stepAdded = false;
    _origin = _landing = _npc->position;
    _departed = false;
    
    _lockedJumpAction = isFightActionAvailable(acJump, acAJump)
        ? acAJump
        : acJump;
    if (_lockedJumpAction == acAJump)
    {
        _npc->nowAction = acAJump;
        _npc->actionLastTime = _npc->getActionTime(acAJump);
    }
    else
    {
        _npc->nowAction = acJump;
        _npc->actionLastTime = _npc->getActionTime(acJump);
    }
    
    if (_npc->stepList.size() > 0)
    {
        Point step = _npc->stepList[0];
        _npc->flyingDirection = Map::getTilePosition(step, _npc->position, { 0, 0 }, { 0, 0 });
        if (canJumpToDest())
        {
            _landing = step;
            _stepAdded = true;
            _npc->synchronizeSpatialFootprint();
        }
        else
        {
            clearJumpDest();
        }
    }
    else
    {
        _npc->flyingDirection = { 0, 0 };
    }
    
    PointEx jumpVector = { (float)_npc->flyingDirection.x, (float)_npc->flyingDirection.y };
    // Keep the travel calculation paired with this jump's fixed animation duration.
    _jumpGameSpeed = Config::getGameSpeed();
    _jumpSpeed = getProjectedMovementSpeedForDuration(jumpVector, (float)(_npc->actionLastTime / 3), _jumpGameSpeed);
    _npc->jumpSpeed = _jumpSpeed;
    _npc->jumpState = jsUp;

    playSound();
}

UTime NPCActionJump::getElapsedTime() const
{
    return _npc->getTime() - _npc->actionBeginTime;
}

bool NPCActionJump::canJumpToDest() const
{
    if (_npc->stepList.empty())
    {
        return false;
    }
    Point dest = _npc->stepList[0];
    return gm->map->canWalkForActor(dest, std::dynamic_pointer_cast<NPC>(_npc->getMySharedPtr()));
}

void NPCActionJump::clearJumpDest()
{
    _npc->stepList.clear();
    _npc->flyingDirection = { 0, 0 };
}

void NPCActionJump::updateJumpDownPhase()
{
    finalizePlacement(true);
}

void NPCActionJump::finalizePlacement(bool naturalLanding)
{
    if (_npc->jumpState == jsDown) return;
    const Point destination = _stepAdded && (naturalLanding || _departed) ? _landing : _origin;
    _npc->jumpState = jsDown;
    _stepAdded = false;
    _npc->stepList.clear();
    _npc->commitDisplacement({ destination, { 0.0f, 0.0f }, std::nullopt }, DisplacementContinuity::Discontinuous);
}

Point NPCActionJump::positionForWorldSave() const
{
    return _stepAdded && _departed ? _landing : _npc->jumpState == jsDown ? _npc->getPosition() : _origin;
}

void NPCActionJump::updateJumpMiddlePhase(UTime frameTime)
{
    _departed = _stepAdded;
    const UTime elapsed = _npc->jumpState != jsJumping
        ? getElapsedTime() - _npc->actionLastTime / 3 : frameTime;
    const PointEx vector = { static_cast<float>(_npc->flyingDirection.x), static_cast<float>(_npc->flyingDirection.y) };
    Point nextPosition = _npc->getPosition();
    PointEx nextOffset = _npc->getOffset();
    if (_jumpSpeed > 0.0f && elapsed > 0 && getProjectedMovementLength(vector) > 0.0f)
    {
        const float distance = getProjectedFrameDistance(_jumpSpeed, static_cast<float>(elapsed), _jumpGameSpeed);
        nextOffset = advanceProjectedMovement(nextOffset, vector, distance);
        _npc->getNewPosition(nextPosition, nextOffset, &nextPosition, &nextOffset);
    }
    _npc->jumpState = jsJumping;
    _npc->commitDisplacement({ nextPosition, nextOffset, getReservedPosition() }, DisplacementContinuity::Continuous);
}

void NPCActionJump::updateJumpUpPhase()
{
    _npc->jumpState = jsUp;
}

void NPCActionJump::handleJumpCompletion(bool isPlayer)
{
    updateJumpDownPhase();
    
    if (isPlayer)
    {
        NPC* npc = _npc;
        int trapIndex = -1;
        Player* player = dynamic_cast<Player*>(npc);
        if (player)
        {
            player->resetRecoveryTime(npc->getTime());
        }
        
        if (gm->map->haveTraps(npc->position))
        {
            trapIndex = gm->map->getTrapIndex(npc->position);
            if (player)
            {
                player->nextAction = nullptr;
            }
        }
        npc->actionManager->forceChangeAction(NPCActionType::acStand);
        if (trapIndex != -1)
        {
            gm->runTrapScript(trapIndex);
        }
    }
    else
    {
        _npc->actionManager->forceChangeAction(NPCActionType::acStand);
    }
}

void NPCActionJump::update(UTime frameTime)
{
    const bool isPlayer = (_npc->kind == nkPlayer);
    const UTime elapsed = getElapsedTime();
    const UTime actionTime = _npc->actionLastTime;
    
    if (elapsed > actionTime)
    {
        handleJumpCompletion(isPlayer);
    }
    else if (elapsed > 2 * actionTime / 3)
    {
        updateJumpDownPhase();
    }
    else if (elapsed > actionTime / 3)
    {
        updateJumpMiddlePhase(frameTime);
    }
    else
    {
        updateJumpUpPhase();
    }
}

void NPCActionJump::exit()
{
    finalizePlacement(false);
}

bool NPCActionJump::canTransitionTo(NPCActionType type) const
{
    if (type == acHurt || type == acDeath || type == acHide)
    {
        return _npc->jumpState != jsJumping;
    }
    return false;
}

_shared_image NPCActionJump::getActionImage(int* offsetx, int* offsety)
{
    if (_lockedJumpAction == acAJump)
    {
        return IMP::loadImageForDirection(_npc->res.ajump.imagePackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety, true);
    }
    return IMP::loadImageForDirection(_npc->res.jump.imagePackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety, true);
}

_shared_image NPCActionJump::getActionShadow(int* offsetx, int* offsety)
{
    if (_lockedJumpAction == acAJump)
    {
        return IMP::loadImageForDirection(_npc->res.ajump.shadowPackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety, true);
    }
    return IMP::loadImageForDirection(_npc->res.jump.shadowPackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety, true);
}

UTime NPCActionJump::getActionTime() const
{
    if (_lockedJumpAction == acAJump)
    {
        return IMP::getIMPImageActionTime(_npc->res.ajump.imagePackage);
    }
    return IMP::getIMPImageActionTime(_npc->res.jump.imagePackage);
}

void NPCActionJump::playSound()
{
    if (_lockedJumpAction == acAJump)
    {
        _npc->playSound(acAJump);
    }
    else
    {
        _npc->playSound(acJump);
    }
}

std::optional<Point> NPCActionJump::getReservedPosition() const
{
    return _stepAdded ? std::optional<Point>(_landing) : std::nullopt;
}
