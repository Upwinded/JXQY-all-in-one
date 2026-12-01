#pragma once
#include "../Game/Data/NPCManager.h"

namespace SceneFixtureMembers
{
inline void add(NPCManager &manager, const std::shared_ptr<NPC> &actor)
{
    if (!actor)
        return;
    const bool visibleByVariable = actor->isVisibleByVariable;
    manager.addNPC(actor, true);
    actor->isVisibleByVariable = visibleByVariable;
    if (!visibleByVariable)
        actor->removeFromDataMap();
}

inline void replace(NPCManager &manager, const std::vector<std::shared_ptr<NPC>> &actors)
{
    // Test list permutations use the same temporary transfer as retained partners.
    // Deletion behavior is exercised separately through deleteNPC.
    const auto previous = manager.npcList;
    for (const auto &actor : previous)
        manager.removeNPCOnlyFromList(actor);
    for (const auto &actor : actors)
        add(manager, actor);
}
} // namespace SceneFixtureMembers
