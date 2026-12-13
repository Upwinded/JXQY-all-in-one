#include "NPCActionRun.h"
#include "../NPC.h"
#include "../../../Image/IMP.h"

NPCActionRun::NPCActionRun(NPC* npc)
    : NPCActionMove(npc, acRun, acARun)
{
}

_shared_image NPCActionRun::getActionImage(int* offsetx, int* offsety)
{
    if (shouldDisplayFightAction(acRun, acARun))
    {
        return IMP::loadImageForDirection(_npc->res.arun.imagePackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
    }
    return IMP::loadImageForDirection(_npc->res.run.imagePackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
}

_shared_image NPCActionRun::getActionShadow(int* offsetx, int* offsety)
{
    if (shouldDisplayFightAction(acRun, acARun))
    {
        return IMP::loadImageForDirection(_npc->res.arun.shadowPackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
    }
    return IMP::loadImageForDirection(_npc->res.run.shadowPackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
}

UTime NPCActionRun::getActionTime() const
{
    if (isFightActionAvailable(acRun, acARun))
    {
        return IMP::getIMPImageActionTime(_npc->res.arun.imagePackage);
    }
    return IMP::getIMPImageActionTime(_npc->res.run.imagePackage);
}
