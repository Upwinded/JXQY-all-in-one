#include "MagicTransport.h"

#include "TileGeometry.h"

Point getMagicTransportNeighbor(Point from, int direction)
{
	return TileGeometry::neighbor(from, direction);
}

std::optional<Point> resolveMagicTransportDestination(Point preferred, const std::function<bool(Point)>& canStand)
{
	if (!canStand)
	{
		return std::nullopt;
	}
	if (canStand(preferred))
	{
		return preferred;
	}

	for (int direction = 0; direction < 8; direction++)
	{
		Point candidate = getMagicTransportNeighbor(preferred, direction);
		if (canStand(candidate))
		{
			return candidate;
		}
	}

	return std::nullopt;
}
