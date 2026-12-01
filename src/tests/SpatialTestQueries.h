#pragma once
#include "../Game/Data/MapSpatialIndex.h"
#include <iostream>
#include <string>

namespace SpatialTestQueries
{
struct ExpectedActor
{
    const NPC *actor = nullptr;
    std::optional<Point> occupied;
    std::optional<Point> reserved;
};

struct ExpectedObject
{
    const Object *object = nullptr;
    std::optional<Point> occupied;
};

// Expectations come from the scenario/reference model, never collectSpatialFootprint().
// This deliberately scans a small test map; production movement does not use it.
inline bool checkCompleteState(const MapSpatialIndex &index, const std::vector<ExpectedActor> &actors,
                               const std::vector<ExpectedObject> &objects, const std::string &context,
                               bool reportFailure = true)
{
    for (int y = 0; y < index.height(); ++y)
    {
        for (int x = 0; x < index.width(); ++x)
        {
            const Point position{x, y};
            for (const auto category : {NPCSpatialCategory::Occupied, NPCSpatialCategory::Reserved})
            {
                std::vector<const NPC *> expected;
                for (const auto &actor : actors)
                {
                    const auto &tile = category == NPCSpatialCategory::Occupied ? actor.occupied : actor.reserved;
                    if (tile == position)
                        expected.push_back(actor.actor);
                }
                std::vector<const NPC *> actual;
                index.visitNPCsAt(position, category,
                                  [&](const auto &actor)
                                  {
                                      actual.push_back(actor.get());
                                      return SpatialVisitControl::Continue;
                                  });
                std::sort(expected.begin(), expected.end(), std::less<const NPC *>());
                std::sort(actual.begin(), actual.end(), std::less<const NPC *>());
                if (actual != expected || index.countNPCsAt(position, category) != expected.size())
                {
                    if (reportFailure)
                        std::cerr << "FAILED: " << context << " tile=(" << x << ',' << y << ") category="
                                  << (category == NPCSpatialCategory::Occupied ? "current" : "reserved")
                                  << " expected=" << expected.size() << " actual=" << actual.size() << '\n';
                    return false;
                }
            }
            std::vector<const Object *> expected;
            for (const auto &object : objects)
                if (object.occupied == position)
                    expected.push_back(object.object);
            std::vector<const Object *> actual;
            index.visitObjectsAt(position,
                                 [&](const auto &object)
                                 {
                                     actual.push_back(object.get());
                                     return SpatialVisitControl::Continue;
                                 });
            std::sort(expected.begin(), expected.end(), std::less<const Object *>());
            std::sort(actual.begin(), actual.end(), std::less<const Object *>());
            if (actual != expected || index.countObjectsAt(position) != expected.size())
            {
                if (reportFailure)
                    std::cerr << "FAILED: " << context << " tile=(" << x << ',' << y
                              << ") category=object expected=" << expected.size() << " actual=" << actual.size()
                              << '\n';
                return false;
            }
        }
    }
    return true;
}

inline std::size_t countActorAt(const MapSpatialIndex &index, Point position, NPCSpatialCategory category,
                                const std::shared_ptr<NPC> &actor)
{
    std::size_t count = 0;
    index.visitNPCsAt(position, category,
                      [&](const auto &candidate)
                      {
                          if (candidate == actor)
                              ++count;
                          return SpatialVisitControl::Continue;
                      });
    return count;
}

inline std::size_t countObjectAt(const MapSpatialIndex &index, Point position, const std::shared_ptr<Object> &object)
{
    std::size_t count = 0;
    index.visitObjectsAt(position,
                         [&](const auto &candidate)
                         {
                             if (candidate == object)
                                 ++count;
                             return SpatialVisitControl::Continue;
                         });
    return count;
}

inline std::size_t countReservations(const MapSpatialIndex &index)
{
    std::size_t count = 0;
    for (int y = 0; y < index.height(); ++y)
        for (int x = 0; x < index.width(); ++x)
            count += index.countNPCsAt({x, y}, NPCSpatialCategory::Reserved);
    return count;
}
} // namespace SpatialTestQueries
