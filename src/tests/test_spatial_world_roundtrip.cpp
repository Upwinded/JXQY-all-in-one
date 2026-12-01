#include "SpatialRuntimeFixture.h"

namespace
{
using namespace SpatialRuntimeFixture;

bool testWorldJumpRoundTrips()
{
    if (!check(writeEmptyMap(), "write actual V3 map for full world round trips"))
        return false;
    int cases = 0;
    for (const auto role : {Role::Player, Role::NPC, Role::Partner})
        for (int phase = 0; phase < 3; ++phase)
            for (const bool asynchronous : {false, true})
            {
                Scene scene(role);
                scene.game.global.data.mapName = "spatial-coverage.map";
                scene.game.traps.beginMapVisit();
                scene.game.varList.setInteger("CoverageWorld", 17);
                scene.actor->beginJump({10, 20}, true);
                if (!check(scene.actor->isJumping(), "round-trip fixture really starts jumping"))
                    return false;
                if (phase == 1)
                    scene.advance(scene.actor->actionLastTime / 2);
                else if (phase == 2)
                    scene.advance(scene.actor->actionLastTime * 2);
                const Point before = scene.actor->getPosition();
                const Point expected = phase == 0 ? Point{10, 12} : Point{10, 20};
                const auto animations = scene.actor->res;
                const auto revision = scene.actor->actionManager->getActionRevision();
                const std::string context = std::string(roleName(role)) + "/phase=" + std::to_string(phase) +
                                            (asynchronous ? "/async" : "/sync");
                if (!check(scene.game.saveGame(2) && scene.actor->getPosition() == before &&
                               scene.actor->actionManager->getActionRevision() == revision,
                           context + "/full save preserves live motion"))
                    return false;
                scene.actor->relocateTo({28, 28}, NPCRelocationReason::ScriptNPCPosition);
                scene.game.varList.setInteger("CoverageWorld", 0);
                const bool loaded = asynchronous ? scene.game.scriptAPI.loadGameAsync(2) : scene.game.loadGame(2);
                if (!check(loaded && scene.game.varList.getInteger("CoverageWorld") == 17,
                           context + "/full world load succeeds"))
                    return false;
                std::shared_ptr<NPC> restored = scene.game.player;
                if (role != Role::Player)
                {
                    const auto matches = scene.game.npcManager->findNPC("CoverageActor");
                    if (!check(matches.size() == 1, context + "/exactly one restored world actor"))
                        return false;
                    restored = matches.front();
                    if (!check(!scene.actor->isSceneOwned(), context + "/old retained actor leaves the scene"))
                        return false;
                }
                if (!check(restored->getPosition() == expected && restored->isStanding() &&
                               restored->getOffset().is_zero() && !restored->resumingMove && restored->stepList.empty(),
                           context + "/loaded phase position and cleared transient motion"))
                    return false;
                std::vector<SpatialTestQueries::ExpectedActor> expectedActors{{restored.get(), expected, std::nullopt}};
                if (role != Role::Player)
                    expectedActors.push_back({scene.game.player.get(), Point{34, 34}, std::nullopt});
                if (!SpatialTestQueries::checkCompleteState(scene.game.map->spatialIndex, expectedActors, {},
                                                            context + "/complete restored grid"))
                    return false;
                // Synthetic animation is a fixture resource. Validate the loaded state first,
                // then supply only its frames to exercise real movement after the actual load.
                restored->res = animations;
                const Point destination = Map::getSubPoint(expected, 6);
                restored->beginWalk(destination);
                if (!check(restored->isWalking(), context + "/loaded actor can start a fresh move"))
                    return false;
                SpatialCoverageTestAccess::advance(*restored, restored->stepLastTime * 2);
                SpatialCoverageTestAccess::advance(*restored, 10000);
                if (!check(restored->getPosition() == destination && restored->isStanding(),
                           context + "/loaded actor finishes the next move"))
                    return false;
                expectedActors[0].occupied = destination;
                if (!SpatialTestQueries::checkCompleteState(scene.game.map->spatialIndex, expectedActors, {},
                                                            context + "/grid after continuing loaded game"))
                    return false;
                ++cases;
            }
    std::cout << "SPATIAL_WORLD jump_roundtrip cases=" << cases << " passed=1\n";
    return true;
}
} // namespace

bool runSpatialWorldRoundTripTests()
{
    ResourceScope resource;
    Element::resetApplicationQuitState();
    return testWorldJumpRoundTrips();
}
