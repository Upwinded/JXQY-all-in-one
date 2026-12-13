#pragma once

#include "NPCActionMove.h"

class NPCActionWalk : public NPCActionMove
{
public:
    NPCActionWalk(NPC* npc);
    _shared_image getActionImage(int* offsetx, int* offsety) override;
    _shared_image getActionShadow(int* offsetx, int* offsety) override;
    UTime getActionTime() const override;
    using NPCActionMove::processStepIn;
    using NPCActionMove::processStepOut;
    using NPCActionMove::updateOffset;
};
