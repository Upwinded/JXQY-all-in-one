#pragma once

#include "../../Types/ElementTypes.h"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace TouchLayout
{
enum class Control
{
	Joystick,
	Attack,
	Skill1,
	Skill2,
	Skill3,
	Skill4,
	Skill5,
	Jump,
	Sit,
	Medicine1,
	Medicine2,
	Medicine3,
	Minimap,
	FastInteractions,
	Count
};

enum class Anchor
{
	BottomLeft,
	BottomRight
};

constexpr std::size_t index(Control control)
{
	return static_cast<std::size_t>(control);
}

inline constexpr std::size_t ControlCount = index(Control::Count);
inline constexpr int CoordinateUnit = 10000;

struct Placement
{
	Anchor anchor = Anchor::BottomLeft;
	int insetX = 0;
	int insetY = 0;
	int diameter = 0;
};

struct Settings
{
	int skillCount = 5;
	std::array<int, 5> skillSlots = { 0, 1, 2, 3, 4 };
	int medicineCount = 0;
	std::array<std::optional<Placement>, ControlCount> overrides{};
	bool usesLegacySafeArea = false;
};

struct Inputs
{
	Rect logicalWindow{};
	std::array<Rect, ControlCount> controls{};
	std::array<Rect, 4> fastInteractions{};
	std::vector<Rect> occupiedAreas;
};

struct Layout
{
	std::array<Rect, ControlCount> controls{};
	std::array<Rect, 4> fastInteractions{};
	std::array<bool, ControlCount> overridden{};
	std::array<bool, ControlCount> conflicts{};
	bool arranged = false;
	bool valid = false;
};

// Preview retains the edited positions when they conflict. Runtime resolution
// instead falls back to automatic placement and retains saved adjustments.
Layout preview(const Inputs& inputs, const Settings& settings);
Layout resolve(const Inputs& inputs, const Settings& settings);
Rect clampCustomBounds(Rect bounds, Control control, const Inputs& inputs);
Placement toPlacement(const Rect& bounds, const Rect& window);
void rebaseLegacyPlacements(Settings& settings, const Rect& safeArea, const Rect& window);
const char* controlName(Control control);
}
