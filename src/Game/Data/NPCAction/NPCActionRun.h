#pragma once

#include "NPCActionMove.h"

class NPCActionRun : public NPCActionMove
{
public:
    NPCActionRun(NPC* npc);
    _shared_image getActionImage(int* offsetx, int* offsety) override;
    _shared_image getActionShadow(int* offsetx, int* offsety) override;
    UTime getActionTime() const override;
};
