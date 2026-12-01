#include "SpatialRuntimeFixture.h"
#include <array>
#include <new>
#include <random>
#include <type_traits>

namespace
{
using namespace SpatialRuntimeFixture;
using SpatialTestQueries::ExpectedActor;
using SpatialTestQueries::ExpectedObject;

bool testBoundariesAndAliasing()
{
    GameManager game;
    MapSpatialIndex index;
    auto first = std::make_shared<NPC>();
    auto second = std::make_shared<NPC>();
    auto object = std::make_shared<Object>();
    index.prepareDimensions(7, 3);
    index.synchronizeNPC(*first, {Point{0, 0}, Point{6, 2}});
    index.synchronizeObject(*object, {0, 0});
    bool ok = SpatialTestQueries::checkCompleteState(index, {}, {}, "unregistered synchronization");
    index.registerNPC(first);
    index.registerNPC(second);
    index.registerObject(object);
    index.synchronizeNPC(*first, {Point{0, 0}, Point{6, 2}});
    index.synchronizeNPC(*second, {Point{6, 2}, Point{0, 0}});
    index.synchronizeObject(*object, {0, 0});
    ok = SpatialTestQueries::checkCompleteState(
             index, {{first.get(), Point{0, 0}, Point{6, 2}}, {second.get(), Point{6, 2}, Point{0, 0}}},
             {{object.get(), Point{0, 0}}}, "opposite non-square corners") &&
         ok;
    index.synchronizeNPC(*first, {Point{6, 2}, Point{0, 0}});
    index.synchronizeNPC(*second, {Point{6, 2}, Point{6, 2}});
    index.synchronizeObject(*object, {6, 2});
    ok = SpatialTestQueries::checkCompleteState(
             index, {{first.get(), Point{6, 2}, Point{0, 0}}, {second.get(), Point{6, 2}, Point{6, 2}}},
             {{object.get(), Point{6, 2}}}, "swapped and shared current/reserved/object tiles") &&
         ok;
    for (const Point invalid : {Point{-1, 0}, Point{0, -1}, Point{7, 0}, Point{0, 3}, Point{INT_MAX, INT_MIN}})
    {
        int visits = 0;
        index.visitNPCsAt(invalid, NPCSpatialCategory::Occupied,
                          [&](const auto &)
                          {
                              ++visits;
                              return SpatialVisitControl::Continue;
                          });
        index.visitObjectsAt(invalid,
                             [&](const auto &)
                             {
                                 ++visits;
                                 return SpatialVisitControl::Continue;
                             });
        ok = check(visits == 0 && index.countNPCsAt(invalid, NPCSpatialCategory::Reserved) == 0 &&
                       index.countObjectsAt(invalid) == 0,
                   "out-of-map queries are empty") &&
             ok;
    }
    index.synchronizeNPC(*first, {Point{-1, 0}, Point{7, 0}});
    index.synchronizeNPC(*second, {Point{0, 3}, Point{0, -1}});
    index.synchronizeObject(*object, {7, 3});
    ok = SpatialTestQueries::checkCompleteState(index, {}, {}, "invalid desired tiles remove old entries") && ok;
    index.synchronizeNPC(*first, {Point{3, 1}, Point{3, 1}});
    index.synchronizeObject(*object, {3, 1});
    index.clearTileContents();
    ok = SpatialTestQueries::checkCompleteState(index, {}, {}, "cleared tiles") && ok;
    index.synchronizeNPC(*first, {Point{3, 1}, Point{3, 1}});
    index.synchronizeObject(*object, {3, 1});
    ok = SpatialTestQueries::checkCompleteState(index, {{first.get(), Point{3, 1}, Point{3, 1}}},
                                                {{object.get(), Point{3, 1}}}, "same footprint replays after clear") &&
         ok;
    for (const auto dimensions : {Point{2, 9}, Point{0, 0}, Point{-3, 4}, Point{9, 2}})
    {
        index.prepareDimensions(dimensions.x, dimensions.y);
        ok = check(index.width() == std::max(0, dimensions.x) && index.height() == std::max(0, dimensions.y),
                   "dimension replacement uses the requested rectangular grid") &&
             ok;
        index.synchronizeNPC(*first, {Point{0, 0}, Point{1, 1}});
        index.synchronizeObject(*object, {0, 0});
        ok = SpatialTestQueries::checkCompleteState(index, {}, {}, "dimension replacement drops registrations") && ok;
    }
    index.clear();
    return check(index.width() == 0 && index.height() == 0, "clear releases dimensions") && ok;
}

bool testVisitOrderAndStop()
{
    GameManager game;
    MapSpatialIndex index;
    index.prepareDimensions(6, 4);
    std::array<std::shared_ptr<NPC>, 3> actors = {std::make_shared<NPC>(), std::make_shared<NPC>(),
                                                  std::make_shared<NPC>()};
    std::array<std::shared_ptr<Object>, 2> objects = {std::make_shared<Object>(), std::make_shared<Object>()};
    for (const auto &actor : actors)
    {
        index.registerNPC(actor);
        index.synchronizeNPC(*actor, {Point{2, 1}, Point{1, 2}});
    }
    for (const auto &object : objects)
    {
        index.registerObject(object);
        index.synchronizeObject(*object, {2, 1});
    }
    const auto collect = [&](SpatialTileRegion region, bool reserved, int stopAfter = 0)
    {
        std::vector<const NPC *> result;
        index.visitNPCsInRegion(region, reserved,
                                [&](const auto &actor)
                                {
                                    result.push_back(actor.get());
                                    return stopAfter > 0 && result.size() == static_cast<std::size_t>(stopAfter)
                                               ? SpatialVisitControl::Stop
                                               : SpatialVisitControl::Continue;
                                });
        return result;
    };
    const std::vector<const NPC *> order{actors[0].get(), actors[1].get(), actors[2].get()};
    auto both = order;
    both.insert(both.end(), order.begin(), order.end());
    bool ok = check(collect({-10, -10, 50, 50}, true) == both,
                    "clipped region preserves row/column, category and insertion order");
    ok = check(collect({0, 0, 5, 3}, false) == order, "region can omit all reservations") && ok;
    for (int stop = 1; stop <= 6; ++stop)
        ok = check(collect({-1, -1, 99, 99}, true, stop) == std::vector<const NPC *>(both.begin(), both.begin() + stop),
                   "Stop leaves the visitor immediately across tiles and categories") &&
             ok;
    for (const auto region :
         {SpatialTileRegion{-9, -8, -1, -1}, SpatialTileRegion{6, 4, 9, 9}, SpatialTileRegion{4, 2, 1, 0}})
        ok = check(collect(region, true).empty(), "empty or disjoint clipped regions do not visit") && ok;
    index.synchronizeNPC(*actors[0], {Point{2, 1}, Point{1, 2}});
    ok = check(collect({2, 1, 2, 1}, false) == order, "no-op synchronization preserves tie order") && ok;
    index.synchronizeNPC(*actors[0], {Point{3, 1}, Point{1, 2}});
    index.synchronizeNPC(*actors[0], {Point{2, 1}, Point{1, 2}});
    ok = check(collect({2, 1, 2, 1}, false) ==
                   std::vector<const NPC *>{actors[1].get(), actors[2].get(), actors[0].get()},
               "leaving and reentering appends without reordering existing occupants") &&
         ok;
    std::vector<const Object *> visitedObjects;
    index.visitObjectsInRegion({-9, -9, 99, 99},
                               [&](const auto &object)
                               {
                                   visitedObjects.push_back(object.get());
                                   return SpatialVisitControl::Continue;
                               });
    ok = check(visitedObjects == std::vector<const Object *>{objects[0].get(), objects[1].get()},
               "object region visitors preserve insertion order") &&
         ok;
    int stopped = 0;
    index.visitObjectsInRegion({0, 0, 5, 3},
                               [&](const auto &)
                               {
                                   ++stopped;
                                   return SpatialVisitControl::Stop;
                               });
    ok = check(stopped == 1, "object region Stop returns immediately") && ok;
    actors[1].reset();
    objects[0].reset();
    ok = check(collect({2, 1, 2, 1}, false) == std::vector<const NPC *>{actors[2].get(), actors[0].get()} &&
                   index.countObjectsAt({2, 1}) == 1,
               "expired weak references do not visit or contribute to live counts") &&
         ok;
    return ok;
}

template <class T> bool testSameAddressReuse()
{
    GameManager game;
    MapSpatialIndex index;
    index.prepareDimensions(9, 5);
    typename std::aligned_storage<sizeof(T), alignof(T)>::type storage;
    std::shared_ptr<T> entity;
    bool ok = true;
    for (int repetition = 0; repetition < 4; ++repetition)
    {
        entity = std::shared_ptr<T>(new (&storage) T(),
                                    [](T *value)
                                    {
                                        value->~T();
                                    });
        if constexpr (std::is_same<T, NPC>::value)
        {
            index.registerNPC(entity);
            index.synchronizeNPC(*entity, {Point{repetition, 1}, Point{repetition, 2}});
            ok = SpatialTestQueries::checkCompleteState(index,
                                                        {{entity.get(), Point{repetition, 1}, Point{repetition, 2}}},
                                                        {}, "NPC control-block reuse") &&
                 ok;
        }
        else
        {
            index.registerObject(entity);
            index.synchronizeObject(*entity, {repetition, 1});
            ok = SpatialTestQueries::checkCompleteState(index, {}, {{entity.get(), Point{repetition, 1}}},
                                                        "object control-block reuse") &&
                 ok;
        }
        entity.reset();
        ok = SpatialTestQueries::checkCompleteState(index, {}, {}, "expired reused owner") && ok;
    }
    return ok;
}

bool testReferenceSequences()
{
    GameManager game;
    constexpr int actorCount = 16;
    constexpr int objectCount = 8;
    for (unsigned seed = 20261110; seed < 20261118; ++seed)
    {
        MapSpatialIndex index;
        int width = 13;
        int height = 7;
        index.prepareDimensions(width, height);
        std::mt19937 random(seed);
        std::array<std::shared_ptr<NPC>, actorCount> actors;
        std::array<std::shared_ptr<Object>, objectCount> objects;
        std::array<bool, actorCount> actorRegistered{};
        std::array<bool, objectCount> objectRegistered{};
        std::vector<ExpectedActor> expectedActors;
        std::vector<ExpectedObject> expectedObjects;
        for (auto &actor : actors)
        {
            actor = std::make_shared<NPC>();
            expectedActors.push_back({actor.get(), std::nullopt, std::nullopt});
        }
        for (auto &object : objects)
        {
            object = std::make_shared<Object>();
            expectedObjects.push_back({object.get(), std::nullopt});
        }
        const auto legal = [&](Point point) -> std::optional<Point>
        {
            return point.x >= 0 && point.y >= 0 && point.x < width && point.y < height ? std::optional<Point>(point)
                                                                                       : std::nullopt;
        };
        std::vector<std::string> trace;
        for (int step = 0; step < 2000; ++step)
        {
            const auto operation = random() % 10;
            const auto actorIndex = random() % actorCount;
            const auto objectIndex = random() % objectCount;
            const Point point{static_cast<int>(random() % (width + 3)) - 1,
                              static_cast<int>(random() % (height + 3)) - 1};
            const Point reserved{static_cast<int>(random() % (width + 3)) - 1,
                                 static_cast<int>(random() % (height + 3)) - 1};
            trace.push_back(std::to_string(operation) + ":" + std::to_string(actorIndex) + ":" +
                            std::to_string(objectIndex) + "@" + std::to_string(point.x) + "," +
                            std::to_string(point.y));
            auto &actor = expectedActors[actorIndex];
            auto &object = expectedObjects[objectIndex];
            switch (operation)
            {
            case 0:
                index.registerNPC(actors[actorIndex]);
                actorRegistered[actorIndex] = true;
                break;
            case 1:
            case 9:
                index.synchronizeNPC(*actors[actorIndex], {point, reserved});
                if (actorRegistered[actorIndex])
                {
                    actor.occupied = legal(point);
                    actor.reserved = legal(reserved);
                }
                break;
            case 2:
                index.unregisterNPC(*actors[actorIndex]);
                actorRegistered[actorIndex] = false;
                actor.occupied.reset();
                actor.reserved.reset();
                break;
            case 3:
                index.registerObject(objects[objectIndex]);
                objectRegistered[objectIndex] = true;
                break;
            case 4:
                index.synchronizeObject(*objects[objectIndex], point);
                if (objectRegistered[objectIndex])
                    object.occupied = legal(point);
                break;
            case 5:
                index.unregisterObject(*objects[objectIndex]);
                objectRegistered[objectIndex] = false;
                object.occupied.reset();
                break;
            case 6:
                index.clearTileContents();
                for (auto &entry : expectedActors)
                    entry.occupied.reset(), entry.reserved.reset();
                for (auto &entry : expectedObjects)
                    entry.occupied.reset();
                break;
            case 7:
            case 8:
                width = operation == 7 ? static_cast<int>(random() % 14) : 0;
                height = operation == 7 ? static_cast<int>(random() % 9) : 0;
                if (operation == 7)
                    index.prepareDimensions(width, height);
                else
                    index.clear();
                actorRegistered.fill(false);
                objectRegistered.fill(false);
                for (auto &entry : expectedActors)
                    entry.occupied.reset(), entry.reserved.reset();
                for (auto &entry : expectedObjects)
                    entry.occupied.reset();
                break;
            }
            const std::string context = "reference seed=" + std::to_string(seed) + " operation=" + std::to_string(step);
            if (!SpatialTestQueries::checkCompleteState(index, expectedActors, expectedObjects, context))
            {
                for (std::size_t prior = step > 24 ? step - 24 : 0; prior < trace.size(); ++prior)
                    std::cerr << prior << '=' << trace[prior] << '\n';
                return false;
            }
        }
        std::cout << "SPATIAL_MODEL seed=" << seed << " operations=2000 passed=1\n";
    }
    return true;
}

bool testOracleRejectsIncorrectStates()
{
    GameManager game;
    MapSpatialIndex index;
    index.prepareDimensions(4, 5);
    auto actor = std::make_shared<NPC>();
    auto wrongActor = std::make_shared<NPC>();
    auto object = std::make_shared<Object>();
    index.registerNPC(actor);
    index.synchronizeNPC(*actor, {Point{1, 1}, Point{1, 2}});
    index.registerObject(object);
    index.synchronizeObject(*object, {2, 2});
    const std::vector<ExpectedActor> correct{{actor.get(), Point{1, 1}, Point{1, 2}}};
    const std::vector<ExpectedObject> correctObjects{{object.get(), Point{2, 2}}};
    bool ok = SpatialTestQueries::checkCompleteState(index, correct, correctObjects, "oracle positive control");
    ok = check(!SpatialTestQueries::checkCompleteState(index, {}, correctObjects, "extra actor", false) &&
                   !SpatialTestQueries::checkCompleteState(index, {{actor.get(), Point{1, 1}, std::nullopt}},
                                                           correctObjects, "extra reservation", false) &&
                   !SpatialTestQueries::checkCompleteState(index, {{wrongActor.get(), Point{1, 1}, Point{1, 2}}},
                                                           correctObjects, "wrong identity", false) &&
                   !SpatialTestQueries::checkCompleteState(index, correct, {{object.get(), Point{2, 3}}},
                                                           "wrong object tile", false),
               "independent oracle rejects missing/extra/wrong-identity/wrong-tile expectations") &&
         ok;
    index.clearTileContents();
    return check(!SpatialTestQueries::checkCompleteState(index, correct, correctObjects, "missing entries", false),
                 "oracle detects an omitted index write") &&
           ok;
}
} // namespace

bool runMapSpatialIndexTests()
{
    ResourceScope resource;
    bool ok = testBoundariesAndAliasing();
    ok = testVisitOrderAndStop() && ok;
    ok = testSameAddressReuse<NPC>() && ok;
    ok = testSameAddressReuse<Object>() && ok;
    ok = testOracleRejectsIncorrectStates() && ok;
    return testReferenceSequences() && ok;
}
