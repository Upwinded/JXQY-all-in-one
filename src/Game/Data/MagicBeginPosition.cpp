#include "MagicBeginPosition.h"

#include "TileGeometry.h"

bool shouldPreserveMagicZeroMoveDirection(const MagicBeginPositionRules& rules)
{
	return rules.beginAtUser || rules.beginAtUserAddDirectionOffset;
}

Point getMagicBeginPositionSubPoint(Point from, int direction)
{
	return TileGeometry::neighbor(from, direction);
}

void applyMagicBeginPositionRules(
	const MagicBeginPositionRules& rules,
	int directionToSource,
	int directionToDestination,
	int userDirection,
	Point& from,
	Point& to)
{
	if (rules.beginAtMouse)
	{
		if (from != to)
		{
			from = getMagicBeginPositionSubPoint(to, directionToSource);
		}
	}
	else if (rules.beginAtUser)
	{
		to = from;
	}
	else if (rules.beginAtUserAddDirectionOffset)
	{
		if (from != to)
		{
			to = getMagicBeginPositionSubPoint(from, directionToDestination);
		}
	}
	else if (rules.beginAtUserAddUserDirectionOffset)
	{
		to = getMagicBeginPositionSubPoint(from, userDirection);
	}
}
