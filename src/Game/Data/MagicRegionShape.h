#pragma once

#include <algorithm>
#include <vector>
#include "../GameTypes.h"
#include "TileGeometry.h"

struct MagicRegionFixedTile
{
	Point position = { 0, 0 };
	int delayMilliseconds = 0;
};

inline int normalizeMagicRegionDirection(int direction)
{
	return TileGeometry::normalizeDirection(direction);
}

inline Point getMagicRegionSubPoint(Point from, int direction)
{
	return TileGeometry::neighbor(from, direction);
}

inline int getMagicRegionShapeRange(int level)
{
	level = std::clamp(level, 1, MAGIC_MAX_LEVEL);
	return 3 + ((level - 1) / 3) * 2;
}

inline std::vector<MagicRegionFixedTile> getWaveMagicRegionTiles(Point origin, int direction, int level)
{
	const int forward = normalizeMagicRegionDirection(direction);
	const int side = normalizeMagicRegionDirection(forward + 2);
	const int rows = getMagicRegionShapeRange(level);
	std::vector<MagicRegionFixedTile> tiles;
	tiles.reserve(rows * 5);
	Point row = getMagicRegionSubPoint(origin, forward);
	for (int i = 0; i < 2; ++i) row = getMagicRegionSubPoint(row, side + 4);
	for (int i = 0; i < rows; ++i)
	{
		Point tile = row;
		for (int j = 0; j < 5; ++j)
		{
			tiles.push_back({tile, i * 60});
			tile = getMagicRegionSubPoint(tile, side);
		}
		row = getMagicRegionSubPoint(row, forward);
	}
	return tiles;
}

inline std::vector<MagicRegionFixedTile> getVTypeMagicRegionTiles(Point origin, int direction, int level)
{
	const int normalizedDirection = normalizeMagicRegionDirection(direction);
	const int count = getMagicRegionShapeRange(level);
	const int delayPerStepMilliseconds = 60;

	std::vector<MagicRegionFixedTile> tiles;
	tiles.reserve(count > 0 ? 1 + (count - 1) * 2 : 0);

	Point center = getMagicRegionSubPoint(origin, normalizedDirection);
	tiles.push_back({ center, 0 });

	Point leftTile = center;
	Point rightTile = center;
	for (int i = 1; i < count; i++)
	{
		leftTile = getMagicRegionSubPoint(leftTile, normalizedDirection - 1);
		rightTile = getMagicRegionSubPoint(rightTile, normalizedDirection + 1);
		int delayMilliseconds = i * delayPerStepMilliseconds;
		tiles.push_back({ leftTile, delayMilliseconds });
		tiles.push_back({ rightTile, delayMilliseconds });
	}

	return tiles;
}
