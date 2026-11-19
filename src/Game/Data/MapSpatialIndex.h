#pragma once
#include "SpatialOccupancy.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

class NPC;
class Object;

enum class NPCSpatialCategory
{
    Occupied,
    Reserved
};
enum class SpatialVisitControl
{
    Continue,
    Stop
};

struct SpatialTileRegion
{
    int left = 0;
    int top = 0;
    int right = -1;
    int bottom = -1;
};

class MapSpatialIndex
{
  public:
    MapSpatialIndex();
    ~MapSpatialIndex() = default;
    MapSpatialIndex(MapSpatialIndex &&) noexcept = default;
    MapSpatialIndex &operator=(MapSpatialIndex &&) noexcept = default;
    MapSpatialIndex(const MapSpatialIndex &) = delete;
    MapSpatialIndex &operator=(const MapSpatialIndex &) = delete;

    void prepareDimensions(int width, int height);
    void clear();
    void clearTileContents();
    void reserveNPCRegistrations(std::size_t count);
    void reserveObjectRegistrations(std::size_t count);
    void registerNPC(const std::shared_ptr<NPC> &actor);
    void registerObject(const std::shared_ptr<Object> &object);
    void unregisterNPC(const NPC &actor);
    void unregisterObject(const Object &object);
    void synchronizeNPC(const NPC &actor, const NPCSpatialFootprint &desired);
    void synchronizeObject(const Object &object, Point position);

    bool containsReservation(const NPC &actor, Point position) const;
    std::size_t countNPCsAt(Point position, NPCSpatialCategory category) const;
    std::size_t countObjectsAt(Point position) const;
    int width() const noexcept
    {
        return mapWidth;
    }
    int height() const noexcept
    {
        return mapHeight;
    }

    template <class Visitor> void visitNPCsAt(Point position, NPCSpatialCategory category, Visitor &&visitor) const
    {
        const auto *tile = findTile(position);
        if (tile)
            visitEntries(category == NPCSpatialCategory::Occupied ? tile->characters : tile->reservations, visitor);
    }

    template <class Visitor>
    void visitNPCsInRegion(SpatialTileRegion region, bool includeReservations, Visitor &&visitor) const
    {
        clip(region);
        for (int y = region.top; y <= region.bottom; ++y)
        {
            for (int x = region.left; x <= region.right; ++x)
            {
                const auto *tile = findTileUnchecked({x, y});
                if (!tile)
                    continue;
                if (!visitEntries(tile->characters, visitor))
                    return;
                if (includeReservations && !visitEntries(tile->reservations, visitor))
                    return;
            }
        }
    }

    template <class Visitor> void visitObjectsAt(Point position, Visitor &&visitor) const
    {
        const auto *tile = findTile(position);
        if (tile)
            visitEntries(tile->objects, visitor);
    }

    template <class Visitor> void visitObjectsInRegion(SpatialTileRegion region, Visitor &&visitor) const
    {
        clip(region);
        for (int y = region.top; y <= region.bottom; ++y)
        {
            for (int x = region.left; x <= region.right; ++x)
            {
                const auto *tile = findTileUnchecked({x, y});
                if (tile && !visitEntries(tile->objects, visitor))
                    return;
            }
        }
    }

  private:
    struct Tile
    {
        std::vector<std::weak_ptr<NPC>> characters;
        std::vector<std::weak_ptr<NPC>> reservations;
        std::vector<std::weak_ptr<Object>> objects;
        bool empty() const
        {
            return characters.empty() && reservations.empty() && objects.empty();
        }
    };
    struct NPCRegistration
    {
        std::weak_ptr<NPC> actor;
        NPCSpatialFootprint footprint;
    };
    struct ObjectRegistration
    {
        std::weak_ptr<Object> object;
        std::optional<Point> position;
    };

    int mapWidth = 0;
    int mapHeight = 0;
    std::vector<uint32_t> grid;
    std::vector<Tile> tiles;
    std::vector<uint32_t> freeTiles;
    std::unordered_map<const NPC *, NPCRegistration> characters;
    std::unordered_map<const Object *, ObjectRegistration> objects;

    bool contains(Point position) const
    {
        return position.x >= 0 && position.y >= 0 && position.x < mapWidth && position.y < mapHeight;
    }
    std::size_t tileNumber(Point position) const
    {
        return static_cast<std::size_t>(position.y) * mapWidth + position.x;
    }
    const Tile *findTile(Point position) const
    {
        return contains(position) ? findTileUnchecked(position) : nullptr;
    }
    const Tile *findTileUnchecked(Point position) const
    {
        const uint32_t index = grid[tileNumber(position)];
        return index == 0 ? nullptr : &tiles[index];
    }
    Tile &obtainTile(Point position);
    void releaseEmptyTile(std::optional<Point> position);
    void clip(SpatialTileRegion &region) const;
    void migrateNPC(NPCRegistration &registration, NPCSpatialFootprint desired);
    void migrateObject(ObjectRegistration &registration, std::optional<Point> position);

    template <class T, class Visitor>
    static bool visitEntries(const std::vector<std::weak_ptr<T>> &entries, Visitor &visitor)
    {
        for (const auto &reference : entries)
        {
            if (const auto entity = reference.lock())
            {
                if (visitor(entity) == SpatialVisitControl::Stop)
                    return false;
            }
        }
        return true;
    }
};
