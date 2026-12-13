#pragma once

#include "../../Types/ElementTypes.h"
#include <algorithm>
#include <cstdint>
#include <limits>

namespace TileGeometry
{
inline int normalizeDirection(int direction)
{
	return ((direction % 8) + 8) % 8;
}

inline Point neighbor(Point from, int direction)
{
	// Staggered rows. Directions 0 and 4 move vertically by two rows.
	static constexpr Point evenRowOffsets[] =
	{
		{ 0, 2 }, { -1, 1 }, { -1, 0 }, { -1, -1 },
		{ 0, -2 }, { 0, -1 }, { 1, 0 }, { 0, 1 }
	};
	const int index = normalizeDirection(direction);
	Point delta = evenRowOffsets[index];
	if (from.y % 2 != 0 && index % 2 != 0)
	{
		++delta.x;
	}

	const auto addCoordinate = [](int value, int offset)
	{
		return static_cast<int>(std::clamp<std::int64_t>(
			static_cast<std::int64_t>(value) + offset,
			(std::numeric_limits<int>::min)(), (std::numeric_limits<int>::max)()));
	};
	return { addCoordinate(from.x, delta.x), addCoordinate(from.y, delta.y) };
}
}
