#pragma once

#include "../../Types/ElementTypes.h"
#include <algorithm>
#include <cstdint>

struct WorldViewport
{
	Rect screen = {};
	Rect source = {};

	static WorldViewport centered(int width, int height, int zoomPercent)
	{
		const Rect screen = { 0, 0, width, height };
		if (width <= 0 || height <= 0 || (zoomPercent != 125 && zoomPercent != 150))
		{
			return { screen, screen };
		}
		const auto inset = [zoomPercent](int extent)
		{
			return std::min((extent - 1) / 2,
				static_cast<int>((std::int64_t(extent) * (zoomPercent - 100) + zoomPercent) / (2 * zoomPercent)));
		};
		const int left = inset(width);
		const int top = inset(height);
		return { screen, { left, top, width - 2 * left, height - 2 * top } };
	}

	bool isZoomed() const
	{
		return source.x != 0 || source.y != 0;
	}

	bool operator==(const WorldViewport& other) const
	{
		return screen.w == other.screen.w && screen.h == other.screen.h
			&& source.x == other.source.x && source.y == other.source.y;
	}

	PointEx screenToWorldCanvas(PointEx point) const
	{
		if (!isZoomed()) return point;
		return {
			source.x + point.x * source.w / screen.w,
			source.y + point.y * source.h / screen.h
		};
	}

	PointEx worldCanvasToScreen(PointEx point) const
	{
		if (!isZoomed()) return point;
		return {
			(point.x - source.x) * screen.w / source.w,
			(point.y - source.y) * screen.h / source.h
		};
	}
};
