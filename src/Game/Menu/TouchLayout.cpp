#include "TouchLayout.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace TouchLayout
{
namespace
{
constexpr int ReferenceShortSide = 500;
constexpr int RoundControlEdgeAllowance = 9;
constexpr std::size_t Group = index(Control::FastInteractions);

bool present(const Rect& bounds)
{
	return bounds.w > 0 && bounds.h > 0;
}

bool sameBounds(const Rect& first, const Rect& second)
{
	return std::tie(first.x, first.y, first.w, first.h) == std::tie(second.x, second.y, second.w, second.h);
}

int proportional(int value, int numerator, int denominator)
{
	return static_cast<int>(std::lround(static_cast<double>(value) * numerator / denominator));
}

Rect centered(int x, int y, int width, int height)
{
	return { x - width / 2, y - height / 2, width, height };
}

Rect resized(const Rect& bounds, int width)
{
	return centered(bounds.x + bounds.w / 2, bounds.y + bounds.h / 2,
		width, std::max(1, proportional(bounds.h, width, bounds.w)));
}

bool inside(const Rect& bounds, const Rect& area)
{
	return bounds.x >= area.x && bounds.y >= area.y
		&& bounds.x + bounds.w <= area.x + area.w
		&& bounds.y + bounds.h <= area.y + area.h;
}

Rect customRoundControlArea(const Inputs& inputs, const Rect& bounds)
{
	const Rect& window = inputs.logicalWindow;
	// Keep very small controls at least half visible at the edge of the game view.
	const int allowance = std::min(RoundControlEdgeAllowance, std::min(bounds.w, bounds.h) / 2);
	return { window.x - allowance, window.y - allowance,
		window.w + 2 * allowance, window.h + 2 * allowance };
}

bool tooClose(const Rect& first, bool firstGroup, const Rect& second, bool secondGroup, int gap)
{
	if (!present(first) || !present(second))
	{
		return false;
	}
	if (firstGroup && secondGroup)
	{
		return first.x < second.x + second.w + gap && first.x + first.w + gap > second.x
			&& first.y < second.y + second.h + gap && first.y + first.h + gap > second.y;
	}
	if (firstGroup)
	{
		return tooClose(second, false, first, true, gap);
	}
	const double firstX = first.x + first.w * 0.5;
	const double firstY = first.y + first.h * 0.5;
	const double radius = std::min(first.w, first.h) * 0.5;
	const double dx = secondGroup
		? firstX - std::clamp(firstX, static_cast<double>(second.x), static_cast<double>(second.x + second.w))
		: firstX - (second.x + second.w * 0.5);
	const double dy = secondGroup
		? firstY - std::clamp(firstY, static_cast<double>(second.y), static_cast<double>(second.y + second.h))
		: firstY - (second.y + second.h * 0.5);
	const double clearance = radius + gap + (secondGroup ? 0.0 : std::min(second.w, second.h) * 0.5);
	return dx * dx + dy * dy < clearance * clearance;
}

Rect groupBounds(const std::array<Rect, 4>& rows)
{
	Rect group{};
	for (const auto& row : rows)
	{
		if (!present(row))
		{
			continue;
		}
		if (!present(group))
		{
			group = row;
			continue;
		}
		const int right = std::max(group.x + group.w, row.x + row.w);
		const int bottom = std::max(group.y + group.h, row.y + row.h);
		group.x = std::min(group.x, row.x);
		group.y = std::min(group.y, row.y);
		group.w = right - group.x;
		group.h = bottom - group.y;
	}
	return group;
}

std::array<Rect, 4> normalizeRows(std::array<Rect, 4> rows)
{
	std::array<std::size_t, 4> order{ 0, 1, 2, 3 };
	std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b)
	{
		return rows[a].y < rows[b].y;
	});
	std::optional<int> bottom;
	for (auto index : order)
	{
		auto& row = rows[index];
		if (present(row))
		{
			if (bottom && row.y < *bottom)
			{
				row.y = *bottom + 1;
			}
			bottom = row.y + row.h;
		}
	}
	return rows;
}

void setGroupRows(Layout& layout, const std::array<Rect, 4>& rows, const Rect& source)
{
	const Rect& destination = layout.controls[Group];
	if (!present(source) || !present(destination))
	{
		layout.fastInteractions = {};
		return;
	}
	for (std::size_t index = 0; index < rows.size(); ++index)
	{
		const Rect& row = rows[index];
		if (!present(row))
		{
			continue;
		}
		const int left = proportional(row.x - source.x, destination.w, source.w);
		const int right = proportional(row.x + row.w - source.x, destination.w, source.w);
		const int top = proportional(row.y - source.y, destination.h, source.h);
		const int bottom = proportional(row.y + row.h - source.y, destination.h, source.h);
		layout.fastInteractions[index] = {
			destination.x + left, destination.y + top, right - left, bottom - top
		};
	}
}

bool isMedicine(std::size_t control)
{
	return control >= index(Control::Medicine1) && control <= index(Control::Medicine3);
}

bool hasClearance(const Rect& bounds, std::size_t control, const Inputs& inputs, const Layout& layout, int gap)
{
	for (const auto& occupied : inputs.occupiedAreas)
	{
		if (tooClose(bounds, control == Group, occupied, true, gap))
		{
			return false;
		}
	}
	for (std::size_t other = 0; other < ControlCount; ++other)
	{
		if (other != control && tooClose(bounds, control == Group, layout.controls[other], other == Group, gap))
		{
			return false;
		}
	}
	return true;
}

void validateHitAreas(Layout& layout, const Inputs& inputs)
{
	const auto hitsOccupiedArea = [&](const Rect& bounds, bool rectangular)
	{
		return std::any_of(inputs.occupiedAreas.begin(), inputs.occupiedAreas.end(),
			[&](const Rect& occupied) { return tooClose(bounds, rectangular, occupied, true, 0); });
	};
	for (std::size_t control = 0; control < Group; ++control)
	{
		const Rect& bounds = layout.controls[control];
		if (!present(bounds))
		{
			continue;
		}
		const Rect area = layout.overridden[control] ? customRoundControlArea(inputs, bounds) : inputs.logicalWindow;
		if (!inside(bounds, area) || hitsOccupiedArea(bounds, false))
		{
			layout.conflicts[control] = true;
		}
		for (std::size_t other = control + 1; other < Group; ++other)
		{
			if (tooClose(bounds, false, layout.controls[other], false, 0))
			{
				layout.conflicts[control] = layout.conflicts[other] = true;
			}
		}
	}
	for (const Rect& row : layout.fastInteractions)
	{
		if (!present(row))
		{
			continue;
		}
		if (!inside(row, inputs.logicalWindow) || hitsOccupiedArea(row, true))
		{
			layout.conflicts[Group] = true;
		}
		for (std::size_t control = 0; control < Group; ++control)
		{
			if (tooClose(row, true, layout.controls[control], false, 0))
			{
				layout.conflicts[Group] = layout.conflicts[control] = true;
			}
		}
	}
	layout.valid = std::none_of(layout.conflicts.begin(), layout.conflicts.end(),
		[](bool conflict) { return conflict; });
}

std::optional<Rect> findPosition(Rect bounds, std::size_t control, const Rect& area, const Inputs& inputs,
	const Layout& layout, int gap, bool tryMinimumSize)
{
	if (bounds.w > area.w || bounds.h > area.h)
	{
		return std::nullopt;
	}
	const int x = std::clamp(bounds.x, area.x, area.x + area.w - bounds.w);
	const int y = std::clamp(bounds.y, area.y, area.y + area.h - bounds.h);
	const auto accepts = [&](int offsetX, int offsetY)
	{
		bounds.x = std::clamp(x + offsetX, area.x, area.x + area.w - bounds.w);
		bounds.y = std::clamp(y + offsetY, area.y, area.y + area.h - bounds.h);
		return hasClearance(bounds, control, inputs, layout, gap);
	};
	if (accepts(0, 0))
	{
		return bounds;
	}

	std::optional<Rect> nearest;
	double best = 0.0;
	const auto tryPosition = [&](int offsetX, int offsetY)
	{
		if (!accepts(offsetX, offsetY))
		{
			return;
		}
		const double dx = bounds.x - x;
		const double dy = bounds.y - y;
		const double squared = dx * dx + dy * dy;
		if (!nearest || squared < best)
		{
			nearest = bounds;
			best = squared;
		}
	};
	if (control == Group)
	{
		// The rectangular column can normally fit against a HUD or button
		// edge. Try those gaps before traversing the full area at minimum size.
		std::vector<int> horizontal{ 0, area.x - x, area.x + area.w - bounds.w - x };
		std::vector<int> vertical{ 0, area.y - y, area.y + area.h - bounds.h - y };
		const auto addEdges = [&](const Rect& obstacle)
		{
			if (present(obstacle))
			{
				horizontal.push_back(obstacle.x - gap - bounds.w - x);
				horizontal.push_back(obstacle.x + obstacle.w + gap - x);
				vertical.push_back(obstacle.y - gap - bounds.h - y);
				vertical.push_back(obstacle.y + obstacle.h + gap - y);
			}
		};
		for (const auto& obstacle : inputs.occupiedAreas)
		{
			addEdges(obstacle);
		}
		for (const auto& obstacle : layout.controls)
		{
			addEdges(obstacle);
		}
		for (const int dy : vertical)
		{
			for (const int dx : horizontal)
			{
				tryPosition(dx, dy);
			}
		}
		if (nearest || !tryMinimumSize)
		{
			return nearest;
		}
	}

	// Check progressively farther from the requested position. Keep the
	// nearest valid position in the first ring that can fit the control.
	const int step = std::max(2, gap / 2);
	const int range = std::max(area.w, area.h);
	for (int distance = step; distance < range + step; distance += step)
	{
		for (int offset = -distance; offset <= distance; offset += step)
		{
			tryPosition(-distance, offset);
			tryPosition(distance, offset);
			tryPosition(offset, -distance);
			tryPosition(offset, distance);
		}
		if (nearest)
		{
			return nearest;
		}
	}
	return std::nullopt;
}

std::optional<Rect> placeControl(const Rect& preferred, std::size_t control, const Inputs& inputs,
	const Layout& layout, int shortSide, int gap)
{
	Rect area = inputs.logicalWindow;
	if (isMedicine(control))
	{
		area.x += area.w / 2;
		area.w -= area.w / 2;
	}
	const int size = std::min(preferred.w, area.w);
	const int minimum = std::min(size, proportional(control == Group ? 112 : 44, shortSide, ReferenceShortSide));
	const int step = std::max(1, gap * 2);
	for (int width = size; width >= std::max(1, minimum); width = std::max(minimum, width - step))
	{
		const auto position = findPosition(resized(preferred, width), control, area, inputs, layout, gap,
			width == minimum);
		if (position)
		{
			return position;
		}
		if (width == minimum)
		{
			break;
		}
	}
	return std::nullopt;
}

std::array<Rect, ControlCount> requestedControls(const Inputs& inputs, const Settings& settings, int shortSide)
{
	auto requested = inputs.controls;
	constexpr std::size_t firstSkill = index(Control::Skill1);
	const int skillCount = std::clamp(settings.skillCount, 3, 5);
	const int medicineCount = std::clamp(settings.medicineCount, 0, 3);
	std::array<int, 5> skillSlots = settings.skillSlots;
	auto sorted = skillSlots;
	std::sort(sorted.begin(), sorted.end());
	if (sorted != Settings{}.skillSlots)
	{
		skillSlots = Settings{}.skillSlots;
	}
	for (std::size_t slot = 0; slot < skillSlots.size(); ++slot)
	{
		requested[firstSkill + slot] = {};
	}
	for (int key = 0; key < skillCount; ++key)
	{
		const auto slot = firstSkill + skillSlots[key];
		if (present(inputs.controls[slot]))
		{
			const auto& position = inputs.controls[firstSkill + key];
			requested[slot] = present(position) ? position : inputs.controls[slot];
		}
	}
	const auto skills = inputs.controls.begin() + firstSkill;
	const auto endSkills = skills + skillSlots.size();
	const auto firstAvailable = std::find_if(skills, endSkills, present);
	const int skillDiameter = firstAvailable != endSkills ? firstAvailable->w : 75;
	for (int key = 0; key < 3; ++key)
	{
		Rect& medicine = requested[index(Control::Medicine1) + key];
		medicine = {};
		if (key >= medicineCount)
		{
			continue;
		}
		const int vacantPosition = skillCount + key;
		const Rect& area = inputs.logicalWindow;
		if (vacantPosition < 5 && present(inputs.controls[firstSkill + vacantPosition]))
		{
			medicine = inputs.controls[firstSkill + vacantPosition];
		}
		else
		{
			medicine = centered(area.x + area.w - proportional(68 + key * 74, shortSide, ReferenceShortSide),
				area.y + area.h - proportional(144, shortSide, ReferenceShortSide), skillDiameter, skillDiameter);
		}
	}
	return requested;
}

bool applyPlacement(Rect& bounds, const Placement& placement, const Rect& window, int shortSide, bool group)
{
	if ((placement.anchor != Anchor::BottomLeft && placement.anchor != Anchor::BottomRight)
		|| placement.diameter <= 0 || placement.insetX < 0 || placement.insetY < 0
		|| placement.insetX > window.w || placement.insetY > window.h
		|| placement.diameter > (group ? window.w : shortSide))
	{
		return false;
	}
	const int width = placement.diameter;
	const int height = group ? proportional(bounds.h, width, bounds.w) : width;
	const int x = placement.anchor == Anchor::BottomLeft
		? window.x + placement.insetX : window.x + window.w - placement.insetX;
	bounds = centered(x, window.y + window.h - placement.insetY, width, height);
	return present(bounds);
}

Layout buildLayout(const Inputs& inputs, const Settings& settings, bool preferAuthoredPositions)
{
	Layout result{};
	const int shortSide = std::min(inputs.logicalWindow.w, inputs.logicalWindow.h);
	if (shortSide <= 0)
	{
		return result;
	}
	const auto rows = normalizeRows(inputs.fastInteractions);
	const Rect group = groupBounds(rows);
	auto requested = requestedControls(inputs, settings, shortSide);
	requested[Group] = group;
	const int gap = std::max(2, proportional(8, shortSide, ReferenceShortSide));
	// Place round controls first so the nearby interactions can choose a free
	// column without changing individual rows or displacing the attack keys.
	for (std::size_t control = 0; control < ControlCount; ++control)
	{
		if (!present(requested[control]))
		{
			continue;
		}
		const Rect& preferred = requested[control];
		const bool keepPreferred = preferAuthoredPositions && control != Group && !isMedicine(control)
			&& inside(preferred, inputs.logicalWindow) && hasClearance(preferred, control, inputs, result, 0);
		const auto position = keepPreferred ? std::optional<Rect>{ preferred }
			: placeControl(preferred, control, inputs, result, shortSide, gap);
		result.conflicts[control] = !position;
		result.controls[control] = position.value_or(Rect{});
		const Rect authored = control == Group ? groupBounds(inputs.fastInteractions) : inputs.controls[control];
		result.arranged = result.arranged || !sameBounds(result.controls[control], authored);
	}
	for (std::size_t control = 0; control < ControlCount; ++control)
	{
		if (present(result.controls[control]) && settings.overrides[control])
		{
			result.overridden[control] = true;
			Rect placement = result.controls[control];
			if (applyPlacement(placement, *settings.overrides[control], inputs.logicalWindow, shortSide, control == Group))
			{
				result.controls[control] = placement;
			}
			else
			{
				result.conflicts[control] = true;
			}
		}
	}
	const bool placementFailed = std::any_of(result.conflicts.begin(), result.conflicts.end(),
		[](bool conflict) { return conflict; });
	setGroupRows(result, rows, group);
	validateHitAreas(result, inputs);
	if (preferAuthoredPositions || result.valid || placementFailed)
	{
		return result;
	}

	// Both normal arrangements failed. A new default size can put an automatic
	// control on a saved position. Only move automatic controls, keeping the
	// player's placements and the original resource positions fixed.
	bool moved = false;
	for (std::size_t control = 0; control < ControlCount; ++control)
	{
		const Rect& bounds = result.controls[control];
		if (!result.conflicts[control] || result.overridden[control]
			|| (control != Group && !isMedicine(control) && sameBounds(bounds, inputs.controls[control])))
		{
			continue;
		}
		const auto position = placeControl(bounds, control, inputs, result, shortSide, gap);
		if (position)
		{
			result.controls[control] = *position;
			moved = true;
		}
	}
	if (moved)
	{
		result.arranged = true;
		result.conflicts = {};
		setGroupRows(result, rows, group);
		validateHitAreas(result, inputs);
	}
	return result;
}

Layout previewCustomLayout(const Inputs& inputs, const Settings& settings)
{
	Layout result = buildLayout(inputs, settings, true);
	if (!result.valid)
	{
		// An override saved with the previous spacing can depend on those default positions.
		Layout spaced = buildLayout(inputs, settings, false);
		if (spaced.valid)
		{
			return spaced;
		}
	}
	return result;
}
}

Layout preview(const Inputs& inputs, const Settings& settings)
{
	const Settings defaults;
	if (present(inputs.logicalWindow) && settings.skillCount == defaults.skillCount
		&& settings.skillSlots == defaults.skillSlots && settings.medicineCount == defaults.medicineCount
		&& std::none_of(settings.overrides.begin(), settings.overrides.end(),
			[](const auto& placement) { return placement.has_value(); }))
	{
		// The unchanged layout uses the same resource rectangles as before editing was added.
		Layout result;
		result.controls = inputs.controls;
		std::fill(result.controls.begin() + index(Control::Medicine1),
			result.controls.begin() + index(Control::Medicine3) + 1, Rect{});
		result.controls[Group] = groupBounds(inputs.fastInteractions);
		result.fastInteractions = inputs.fastInteractions;
		result.valid = true;
		return result;
	}
	return previewCustomLayout(inputs, settings);
}

Layout resolve(const Inputs& inputs, const Settings& settings)
{
	Layout result = preview(inputs, settings);
	if (result.valid)
	{
		return result;
	}
	Settings fallback = settings;
	fallback.overrides = {};
	result = previewCustomLayout(inputs, fallback);
	while (!result.valid && fallback.medicineCount > 0)
	{
		--fallback.medicineCount;
		result = previewCustomLayout(inputs, fallback);
	}
	return result;
}

Rect resizeControl(Control control, const Rect& current, const Rect& original, int direction)
{
	if (!present(original) || !present(current))
	{
		return current;
	}
	// A migrated size outside the current limits can step back into range without reversing the requested change.
	const int minimum = std::min(current.w, (original.w * 3 + 3) / 4);
	const bool button = control != Control::Joystick && control != Control::FastInteractions;
	const int maximum = std::max(current.w, button ? 120 : original.w * 5 / 4);
	const int step = button ? 5 : std::max(1, original.w / 20);
	const int width = std::clamp(current.w + direction * step, minimum, maximum);
	if (width == current.w)
	{
		return current;
	}
	return centered(current.x + current.w / 2, current.y + current.h / 2,
		width, std::max(1, proportional(original.h, width, original.w)));
}

Rect clampCustomBounds(Rect bounds, Control control, const Inputs& inputs)
{
	const Rect area = control == Control::FastInteractions ? inputs.logicalWindow : customRoundControlArea(inputs, bounds);
	bounds.x = std::clamp(bounds.x, area.x, area.x + std::max(0, area.w - bounds.w));
	bounds.y = std::clamp(bounds.y, area.y, area.y + std::max(0, area.h - bounds.h));
	return bounds;
}

Placement toPlacement(const Rect& bounds, const Rect& window)
{
	if (!present(window))
	{
		return {};
	}
	const int x = bounds.x + bounds.w / 2 - window.x;
	const int fromBottom = window.y + window.h - (bounds.y + bounds.h / 2);
	const bool left = x <= window.w / 2;
	return { left ? Anchor::BottomLeft : Anchor::BottomRight, left ? x : window.w - x, fromBottom, bounds.w };
}

void rebaseLegacyPlacements(Settings& settings, const Rect& safeArea, const Rect& window)
{
	const bool fromSafeArea = settings.placementFormat == PlacementFormat::SafeAreaRatio;
	const Rect& source = fromSafeArea ? safeArea : window;
	if (settings.placementFormat == PlacementFormat::Pixels || !present(source) || !present(window))
	{
		return;
	}
	const int shortSide = std::min(source.w, source.h);
	const auto pixels = [shortSide](int value) { return proportional(value, shortSide, LegacyCoordinateUnit); };
	const int bottomInset = window.y + window.h - source.y - source.h;
	for (auto& placement : settings.overrides)
	{
		if (!placement)
		{
			continue;
		}
		const bool wasLeft = placement->anchor == Anchor::BottomLeft;
		const int oldInset = pixels(placement->insetX);
		const int x = source.x - window.x + (wasLeft ? oldInset : source.w - oldInset);
		// An off-screen placement on a narrower display can still fit later on its original side.
		const bool left = fromSafeArea && x >= 0 && x <= window.w ? x <= window.w / 2 : wasLeft;
		placement = Placement{ left ? Anchor::BottomLeft : Anchor::BottomRight,
			left ? x : window.w - x, bottomInset + pixels(placement->insetY), pixels(placement->diameter) };
	}
	settings.placementFormat = PlacementFormat::Pixels;
}

const char* controlName(Control control)
{
	constexpr std::array<const char*, ControlCount> names = {
		"joystick", "attackBtn", "skillBtn1", "skillBtn2", "skillBtn3", "skillBtn4", "skillBtn5",
		"rightJumpBtn", "sitBtn", "medicineBtn1", "medicineBtn2", "medicineBtn3", "minimapBtn", "fastInteractions"
	};
	return index(control) < names.size() ? names[index(control)] : "";
}
}
