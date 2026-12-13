#pragma once

#include "NPCActionBase.h"

// Walking and running share the same two-phase tile movement and reservations.
class NPCActionMove : public NPCActionBase
{
public:
    void enter() override;
    void update(UTime frameTime) override;
    void exit() override;
    NPCActionType getActionType() const override
    {
        return normalType;
    }
    bool canTransitionTo(NPCActionType type) const override;
    std::optional<Point> getReservedPosition() const override;
    void retarget() override;
    void playSound() override;

protected:
    NPCActionMove(NPC* npc, NPCActionType normal, NPCActionType fight);
    void processStepIn();
    void processStepOut();
    void updateOffset();

private:
    void selectAnimation(bool refreshDuration);
    void updateStepDuration();
    bool isCurrentMovement() const;
    StepResult handlePlayerStepIn(Player* player);
    StepResult handleBattleStepIn(Player* player);
    StepResult handleFollowerStepIn(Player* player, bool& canWalkNextStep);
    bool canPassCorner() const;
    void commitNextStep(Player* player, bool canWalkNextStep);

    const NPCActionType normalType;
    const NPCActionType fightType;
    Point _previousPosition = { -1, -1 };
};
