#pragma once

#include "NPCActionBase.h"

class NPCActionJump : public NPCActionBase
{
public:
    NPCActionJump(NPC* npc);
    ~NPCActionJump() override = default;

    void enter() override;
    void update(UTime frameTime) override;
    void exit() override;

    NPCActionType getActionType() const override { return NPCActionType::acJump; }
    bool canTransitionTo(NPCActionType type) const override;

    _shared_image getActionImage(int* offsetx, int* offsety) override;
    _shared_image getActionShadow(int* offsetx, int* offsety) override;
    UTime getActionTime() const override;
    void playSound() override;

    std::optional<Point> getReservedPosition() const override;
    Point positionForWorldSave() const;

private:
    void updateJumpDownPhase();
    void updateJumpMiddlePhase(UTime frameTime);
    void updateJumpUpPhase();
    void handleJumpCompletion(bool isPlayer);
    UTime getElapsedTime() const;
    bool canJumpToDest() const;
    void clearJumpDest();
    void finalizePlacement(bool naturalLanding);
    
    float _jumpSpeed = 10.0f;
    float _jumpGameSpeed = 0.0f;
    bool _stepAdded = false;
    Point _origin = { 0, 0 };
    Point _landing = { 0, 0 };
    bool _departed = false;
    NPCActionType _lockedJumpAction = NPCActionType::acJump;
};
