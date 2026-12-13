#include "NPCActionWalk.h"
#include "../NPC.h"
#include "../../../Image/IMP.h"

NPCActionWalk::NPCActionWalk(NPC* npc)
    : NPCActionMove(npc, acWalk, acAWalk)
{
}

// 获取行走动作图像
_shared_image NPCActionWalk::getActionImage(int* offsetx, int* offsety)
{
    if (shouldDisplayFightAction(acWalk, acAWalk))
    {
        return IMP::loadImageForDirection(_npc->res.awalk.imagePackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
    }
    return IMP::loadImageForDirection(_npc->res.walk.imagePackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
}

// 获取行走动作阴影图像
_shared_image NPCActionWalk::getActionShadow(int* offsetx, int* offsety)
{
    if (shouldDisplayFightAction(acWalk, acAWalk))
    {
        return IMP::loadImageForDirection(_npc->res.awalk.shadowPackage, _npc->direction,
            _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
    }
    return IMP::loadImageForDirection(_npc->res.walk.shadowPackage, _npc->direction,
        _npc->getTime() - _npc->actionBeginTime, offsetx, offsety);
}

// 获取行走动作时长
UTime NPCActionWalk::getActionTime() const
{
    if (isFightActionAvailable(acWalk, acAWalk))
    {
        return IMP::getIMPImageActionTime(_npc->res.awalk.imagePackage);
    }
    return IMP::getIMPImageActionTime(_npc->res.walk.imagePackage);
}
