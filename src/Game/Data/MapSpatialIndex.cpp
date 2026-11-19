#include "MapSpatialIndex.h"
#include "NPC.h"
#include "Object.h"

namespace
{
template <class T> void eraseReference(std::vector<std::weak_ptr<T>> &entries, const std::weak_ptr<T> &reference)
{
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&](const auto &entry)
                                 {
                                     return !entry.owner_before(reference) && !reference.owner_before(entry);
                                 }),
                  entries.end());
}

template <class T> void prepareEntry(std::vector<std::weak_ptr<T>> &entries)
{
    if (entries.size() == entries.capacity())
        entries.reserve(std::max<std::size_t>(1, entries.capacity() * 2));
}

template <class T> std::size_t liveCount(const std::vector<std::weak_ptr<T>> &entries)
{
    return std::count_if(entries.begin(), entries.end(),
                         [](const auto &entry)
                         {
                             return !entry.expired();
                         });
}
} // namespace

MapSpatialIndex::MapSpatialIndex() : tiles(1)
{
}

MapSpatialIndex::Tile &MapSpatialIndex::obtainTile(Point position)
{
    auto &index = grid[tileNumber(position)];
    if (index == 0)
    {
        if (freeTiles.empty())
        {
            index = static_cast<uint32_t>(tiles.size());
            tiles.emplace_back();
            freeTiles.reserve(tiles.capacity());
        }
        else
        {
            index = freeTiles.back();
            freeTiles.pop_back();
        }
    }
    return tiles[index];
}

void MapSpatialIndex::releaseEmptyTile(std::optional<Point> position)
{
    if (!position)
        return;
    auto &index = grid[tileNumber(*position)];
    if (index != 0 && tiles[index].empty())
    {
        freeTiles.push_back(index);
        index = 0;
    }
}

void MapSpatialIndex::clip(SpatialTileRegion &region) const
{
    region.left = std::max(0, region.left);
    region.top = std::max(0, region.top);
    region.right = std::min(mapWidth - 1, region.right);
    region.bottom = std::min(mapHeight - 1, region.bottom);
}

void MapSpatialIndex::clear()
{
    *this = MapSpatialIndex();
}

void MapSpatialIndex::prepareDimensions(int width, int height)
{
    mapWidth = std::max(0, width);
    mapHeight = std::max(0, height);
    if (tiles.empty())
        tiles.resize(1);
    grid.resize(static_cast<std::size_t>(mapWidth) * mapHeight);
    clearTileContents();
    characters.clear();
    objects.clear();
}

void MapSpatialIndex::clearTileContents()
{
    std::fill(grid.begin(), grid.end(), 0);
    freeTiles.clear();
    freeTiles.reserve(tiles.size());
    for (std::size_t index = 1; index < tiles.size(); ++index)
    {
        tiles[index].characters.clear();
        tiles[index].reservations.clear();
        tiles[index].objects.clear();
        freeTiles.push_back(static_cast<uint32_t>(index));
    }
    for (auto &item : characters)
        item.second.footprint = {};
    for (auto &item : objects)
        item.second.position.reset();
}

void MapSpatialIndex::reserveNPCRegistrations(std::size_t count)
{
    characters.reserve(count);
    tiles.reserve(std::max(tiles.size(), count * 2 + objects.size() + 1));
    freeTiles.reserve(tiles.capacity());
}

void MapSpatialIndex::reserveObjectRegistrations(std::size_t count)
{
    objects.reserve(count);
    tiles.reserve(std::max(tiles.size(), characters.size() * 2 + count + 1));
    freeTiles.reserve(tiles.capacity());
}

void MapSpatialIndex::registerNPC(const std::shared_ptr<NPC> &actor)
{
    if (!actor)
        return;
    auto found = characters.find(actor.get());
    if (found != characters.end() && found->second.actor.expired())
    {
        migrateNPC(found->second, {});
        characters.erase(found);
    }
    characters.try_emplace(actor.get(), NPCRegistration{actor, {}});
}

void MapSpatialIndex::registerObject(const std::shared_ptr<Object> &object)
{
    if (!object)
        return;
    auto found = objects.find(object.get());
    if (found != objects.end() && found->second.object.expired())
    {
        migrateObject(found->second, std::nullopt);
        objects.erase(found);
    }
    objects.try_emplace(object.get(), ObjectRegistration{object, std::nullopt});
}

void MapSpatialIndex::unregisterNPC(const NPC &actor)
{
    auto found = characters.find(&actor);
    if (found == characters.end())
        return;
    migrateNPC(found->second, {});
    characters.erase(found);
}

void MapSpatialIndex::unregisterObject(const Object &object)
{
    auto found = objects.find(&object);
    if (found == objects.end())
        return;
    migrateObject(found->second, std::nullopt);
    objects.erase(found);
}

void MapSpatialIndex::synchronizeNPC(const NPC &actor, const NPCSpatialFootprint &desired)
{
    auto found = characters.find(&actor);
    if (found != characters.end())
        migrateNPC(found->second, desired);
}

void MapSpatialIndex::synchronizeObject(const Object &object, Point position)
{
    auto found = objects.find(&object);
    if (found != objects.end())
        migrateObject(found->second, contains(position) ? std::optional<Point>(position) : std::nullopt);
}

void MapSpatialIndex::migrateNPC(NPCRegistration &registration, NPCSpatialFootprint desired)
{
    if (desired.occupiedPosition && !contains(*desired.occupiedPosition))
        desired.occupiedPosition.reset();
    if (desired.reservedPosition && !contains(*desired.reservedPosition))
        desired.reservedPosition.reset();
    const auto previous = registration.footprint;
    const bool moveCurrent = previous.occupiedPosition != desired.occupiedPosition;
    const bool moveReservation = previous.reservedPosition != desired.reservedPosition;
    if (!moveCurrent && !moveReservation)
        return;

    if (moveCurrent && desired.occupiedPosition)
        prepareEntry(obtainTile(*desired.occupiedPosition).characters);
    if (moveReservation && desired.reservedPosition)
        prepareEntry(obtainTile(*desired.reservedPosition).reservations);
    if (moveCurrent && previous.occupiedPosition)
        eraseReference(tiles[grid[tileNumber(*previous.occupiedPosition)]].characters, registration.actor);
    if (moveReservation && previous.reservedPosition)
        eraseReference(tiles[grid[tileNumber(*previous.reservedPosition)]].reservations, registration.actor);
    if (moveCurrent && desired.occupiedPosition)
        obtainTile(*desired.occupiedPosition).characters.push_back(registration.actor);
    if (moveReservation && desired.reservedPosition)
        obtainTile(*desired.reservedPosition).reservations.push_back(registration.actor);
    registration.footprint = desired;
    releaseEmptyTile(previous.occupiedPosition);
    releaseEmptyTile(previous.reservedPosition);
}

void MapSpatialIndex::migrateObject(ObjectRegistration &registration, std::optional<Point> position)
{
    if (registration.position == position)
        return;
    if (position)
        prepareEntry(obtainTile(*position).objects);
    const auto previous = registration.position;
    if (previous)
        eraseReference(tiles[grid[tileNumber(*previous)]].objects, registration.object);
    if (position)
        obtainTile(*position).objects.push_back(registration.object);
    registration.position = position;
    releaseEmptyTile(previous);
}

bool MapSpatialIndex::containsReservation(const NPC &actor, Point position) const
{
    auto found = characters.find(&actor);
    return found != characters.end() && found->second.footprint.reservedPosition == position;
}

std::size_t MapSpatialIndex::countNPCsAt(Point position, NPCSpatialCategory category) const
{
    const auto *tile = findTile(position);
    return tile ? liveCount(category == NPCSpatialCategory::Occupied ? tile->characters : tile->reservations) : 0;
}

std::size_t MapSpatialIndex::countObjectsAt(Point position) const
{
    const auto *tile = findTile(position);
    return tile ? liveCount(tile->objects) : 0;
}
