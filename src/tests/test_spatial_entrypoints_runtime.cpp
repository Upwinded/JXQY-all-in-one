#include "SpatialRuntimeFixture.h"
#include "../Game/Menu/JoystickPanel.h"
#include "../Game/Menu/SkillsPanel.h"
#include "../Component/Joystick.h"
#include <cstdlib>

namespace
{
using namespace SpatialRuntimeFixture;

bool finishPlannedPath(Scene &scene, const std::string &context)
{
    const auto route = scene.actor->stepList;
    if (!check(!route.empty(), context + "/actual nonempty route"))
        return false;
    Point previous = scene.actor->getPosition();
    scene.actor->isAIDisabled = true; // Let this accepted route finish without scheduling another AI decision.
    for (const Point next : route)
    {
        const UTime half = scene.actor->stepLastTime;
        if (!scene.expect(previous, next, context + "/outgoing"))
            return false;
        scene.advance(half);
        if (!check(scene.actor->getPosition() == next, context + "/crossing") ||
            !scene.expect(next, previous, context + "/incoming"))
            return false;
        scene.advance(half);
        previous = next;
    }
    return check(scene.actor->isStanding() && scene.actor->getPosition() == route.back(),
                 context + "/route completes") &&
           scene.expect(route.back(), std::nullopt, context + "/finished route");
}

bool testAIEntryPoints()
{
    int cases = 0;
    for (int mode = 0; mode < 7; ++mode)
    {
        Scene scene;
        scene.actor->isAIDisabled = false;
        scene.game.global.data.NPCAI = true;
        std::srand(20261110 + mode);
        const std::string context = "AI-entry=" + std::to_string(mode);
        if (mode == 0)
        {
            scene.actor->strollIntent = nsiGo;
            scene.actor->fixedPathTilePositions = {{10, 12}, {12, 18}};
            scene.game.npcManager->npcAutoAction();
        }
        else if (mode == 1 || mode == 2)
        {
            scene.actor->strollIntent = nsiStroll;
            if (mode == 2)
                scene.actor->kind = nkFlyingAnimal;
            scene.game.npcManager->npcAutoAction();
        }
        else if (mode == 3)
            scene.actor->beginFollowWalk({12, 18});
        else if (mode == 4)
            scene.actor->beginFollowRun({12, 18});
        else if (mode == 5)
        {
            if (!check(scene.actor->beginRetreatWalk({8, 12}, nullptr, 3), context + "/retreat starts"))
                return false;
        }
        else if (!check(scene.actor->changeRadiusStep({12, 18}, 3, true), context + "/radius movement starts"))
            return false;
        if (!check(scene.actor->isWalking() || scene.actor->isRunning(), context + "/real moving action") ||
            !finishPlannedPath(scene, context))
            return false;
        ++cases;
    }
    for (const bool allBlocked : {false, true})
    {
        Scene scene(Role::Partner, {1, 1});
        scene.actor->isAIDisabled = false;
        scene.game.global.data.NPCAI = true;
        scene.actor->beginWalk({1, 3});
        std::vector<SpatialTestQueries::ExpectedActor> blockers;
        if (allBlocked)
        {
            for (int radius = 1; radius <= 3; ++radius)
                for (int direction = 0; direction < 8; ++direction)
                {
                    Point point = scene.game.player->getPosition();
                    for (int step = 0; step < radius; ++step)
                        point = Map::getSubPoint(point, direction);
                    scene.game.map->data->tile[point.y][point.x].obstacle = 0x80;
                }
        }
        const bool regrouped = scene.actor->tryRegroupWithPlayer();
        if (!check(regrouped != allBlocked, "partner regroup handles a full surrounding ring"))
            return false;
        if (allBlocked)
        {
            if (!scene.expect(Point{1, 1}, Point{1, 3}, "failed regroup preserves accepted old step"))
                return false;
        }
        else
        {
            if (!check(scene.actor->isStanding() && scene.actor->stepList.empty() &&
                           scene.game.map->calDistance(scene.actor->getPosition(), scene.game.player->getPosition()) <=
                               3,
                       "regroup uses a legal near-player tile and clears its old route") ||
                !scene.expect(scene.actor->getPosition(), std::nullopt, "regroup clears old current/reserved tiles"))
                return false;
        }
        ++cases;
    }
    std::cout << "SPATIAL_ENTRY ai_and_regroup cases=" << cases << " passed=1\n";
    return true;
}

bool testInputEntryPoints()
{
    int cases = 0;
    for (const auto role : {Role::Player, Role::Controlled})
        for (int input = 0; input < 3; ++input)
            for (const bool missingRun : {false, true})
            {
                Scene scene(role);
                scene.game.global.data.canInput = true;
                if (missingRun)
                {
                    scene.actor->res.run = {};
                    scene.actor->res.arun = {};
                }
                const Point origin{10, 12};
                const Point destination{11, 12};
                auto &controller = *scene.game.controller;
                std::shared_ptr<Joystick> joystick;
                if (input == 0)
                    SpatialCoverageTestAccess::keyboard(controller, true);
                else if (input == 1)
                    SpatialCoverageTestAccess::physical(controller, true);
                else
                {
                    controller.joystickPanel = std::make_shared<JoystickPanel>();
                    controller.joystickPanel->removeAllChild();
                    joystick = std::make_shared<Joystick>();
                    joystick->rect = {350, 100, 100, 100};
                    joystick->setRange(100);
                    controller.joystickPanel->joystick = joystick;
                    controller.joystickPanel->addChild(joystick);
                    controller.skillPanel = std::make_shared<SkillsPanel>();
                    controller.setTouchControlsVisible(true);
                    joystick->onMouseLeftDown(450, 150);
                    controller.onEvent();
                }
                const std::string context = std::string(roleName(role)) + "/input=" + std::to_string(input) +
                                            "/missing-run=" + std::to_string(missingRun);
                if (!check(scene.game.player->nextAction != nullptr &&
                               scene.game.player->nextAction->dest == destination &&
                               (scene.game.player->nextAction->action == (missingRun ? acAWalk : acARun) ||
                                scene.game.player->nextAction->action == (missingRun ? acWalk : acRun)),
                           context + "/input queues action for the real actor"))
                    return false;
                SpatialCoverageTestAccess::advance(*scene.game.player, 1);
                if (!check(scene.actor->isWalking() || scene.actor->isRunning(), context + "/queued action starts") ||
                    !scene.expect(origin, destination, context + "/accepted footprint"))
                    return false;
                for (int frame = 0; frame < 1000 && !scene.actor->isStanding(); ++frame)
                {
                    scene.advance(10);
                    const Point point = scene.actor->getPosition();
                    if (!check(point == origin || point == destination, context + "/one accepted tile"))
                        return false;
                    const auto reserved = scene.actor->isStanding()
                                              ? std::optional<Point>{}
                                              : std::optional<Point>{point == origin ? destination : origin};
                    if (!scene.expect(point, reserved, context + "/input-driven frame"))
                        return false;
                }
                if (!check(scene.actor->isStanding() && scene.actor->getPosition() == destination,
                           context + "/input-driven movement completes"))
                    return false;
                if (joystick)
                    joystick->resetInput();
                ++cases;
            }
    std::cout << "SPATIAL_ENTRY keyboard_physical_virtual cases=" << cases << " passed=1\n";
    return true;
}

bool testOriginalResourceProfiles()
{
    const auto assets = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "assets";
    int cases = 0;
    for (const std::string package : {"jxqy2", "yycs", "xjxqy"})
    {
        const auto root = assets / package;
        if (!check(std::filesystem::exists(root / "game_profile.ini"), "required original resource profile " + package))
            return false;
        File::setResourceFallbackRoots({root.u8string()});
        struct ResetFallbacks
        {
            ~ResetFallbacks()
            {
                File::setResourceFallbackRoots({});
            }
        } reset;
        ResourceManifest manifest;
        if (!check(manifest.loadFromFile("game_profile.ini"), "load actual feature profile " + package))
            return false;
        Scene scene(Role::Player);
        scene.game.global.applyResourceManifestFeatures(manifest);
        std::vector<std::filesystem::path> maps;
        for (const auto &entry : std::filesystem::directory_iterator(root / "map"))
            if (entry.is_regular_file() && entry.path().extension() == ".map")
                maps.push_back(entry.path());
        std::sort(maps.begin(), maps.end());
        const int initialIndex = std::filesystem::exists(root / "ini/save/player0.ini") ? 0 : -1;
        if (!check(!maps.empty() && scene.game.map->load("map/" + maps.front().filename().u8string()) &&
                       scene.game.player->loadInitialTemplate(initialIndex),
                   "load actual map/player resources " + package))
            return false;
        Point origin{};
        Point destination{};
        bool found = false;
        for (int y = 2; y < scene.game.map->data->head.height - 2 && !found; ++y)
            for (int x = 2; x < scene.game.map->data->head.width - 2 && !found; ++x)
            {
                const Point point{x, y};
                const Point neighbor = Map::getSubPoint(point, 6);
                if (scene.game.map->canWalk(point) && scene.game.map->canWalkDirectlyTo(point, 6))
                    origin = point, destination = neighbor, found = true;
            }
        if (!check(found, "actual original map has an adjacent walkable pair " + package))
            return false;
        for (const bool running : {false, true})
        {
            scene.actor->setPosition(origin);
            scene.actor->thew = scene.actor->getThewMax();
            if (running)
                scene.actor->beginRun(destination, true);
            else
                scene.actor->beginWalk(destination);
            if (!finishPlannedPath(scene, package + (running ? "/actual run" : "/actual walk")))
                return false;
            ++cases;
        }
        std::cout << "SPATIAL_RESOURCE package=" << package << " map=" << maps.front().filename().u8string()
                  << " walk_run=passed\n";
    }
    std::cout << "SPATIAL_ENTRY actual_original_resources cases=" << cases << " passed=1\n";
    return true;
}
} // namespace

bool runSpatialEntryPointsRuntimeTests()
{
    ResourceScope resource;
    bool ok = testAIEntryPoints();
    ok = testInputEntryPoints() && ok;
    return ok;
}

bool runSpatialOriginalResourceTests()
{
    ResourceScope resource;
    return testOriginalResourceProfiles();
}
