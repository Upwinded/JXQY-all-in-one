#include "../Game/Data/MobileTouchInteraction.h"
#include "../Game/Data/PlayerMovementIntent.h"
#include "../Game/Menu/TouchLayout.h"
#include "../Component/ItemTouchPolicy.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
bool check(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool checkDirectionList(
	const std::vector<int>& actual,
	const std::vector<int>& expected,
	const char* message)
{
	if (actual == expected)
	{
		return true;
	}

	std::cerr << "FAILED: " << message << " actual:";
	for (int direction : actual)
	{
		std::cerr << ' ' << direction;
	}
	std::cerr << " expected:";
	for (int direction : expected)
	{
		std::cerr << ' ' << direction;
	}
	std::cerr << '\n';
	return false;
}

TouchLayout::Inputs touchLayoutInputs(int width, int height)
{
	using TouchLayout::Control;
	using TouchLayout::index;
	TouchLayout::Inputs inputs;
	inputs.logicalWindow = { 0, 0, width, height };
	inputs.controls[index(Control::Joystick)] = { 40, height - 270, 240, 240 };
	inputs.controls[index(Control::Attack)] = { width - 80, height - 90, 75, 75 };
	constexpr std::array<Point, 5> skillInsets{
		Point{ 230, 85 }, Point{ 205, 160 }, Point{ 155, 220 },
		Point{ 155, 100 }, Point{ 100, 170 }
	};
	for (std::size_t i = 0; i < skillInsets.size(); ++i)
	{
		inputs.controls[index(Control::Skill1) + i] = {
			width - skillInsets[i].x, height - skillInsets[i].y, 75, 75
		};
	}
	inputs.controls[index(Control::Jump)] = { width - 80, height - 340, 75, 75 };
	inputs.controls[index(Control::Sit)] = { width - 80, height - 245, 75, 75 };
	inputs.controls[index(Control::Minimap)] = { width - 150, height - 300, 75, 75 };
	for (std::size_t i = 0; i < inputs.fastInteractions.size(); ++i)
	{
		inputs.fastInteractions[i] = { width - 480, height - 206 - static_cast<int>(i) * 57, 260, 55 };
	}
	inputs.occupiedAreas = { { width / 2 - 214, 0, 428, 41 }, { width / 2 - 320, height - 69, 640, 69 } };
	return inputs;
}

bool circleOverlap(const Rect& first, const Rect& second)
{
	const double dx = (first.x + first.w * 0.5) - (second.x + second.w * 0.5);
	const double dy = (first.y + first.h * 0.5) - (second.y + second.h * 0.5);
	const double radii = (std::min(first.w, first.h) + std::min(second.w, second.h)) * 0.5;
	return dx * dx + dy * dy < radii * radii;
}

bool checkAuthoredTouchPositions()
{
	using namespace TouchLayout;
	const auto attack = index(Control::Attack);
	const auto skill = index(Control::Skill1);
	Inputs inputs;
	inputs.logicalWindow = { 0, 0, 640, 480 };
	inputs.controls[attack] = { 400, 388, 75, 75 };
	inputs.controls[skill] = { 322, 388, 75, 75 };
	inputs.occupiedAreas = { { 220, 380, 99, 84 } };
	const auto layout = resolve(inputs, Settings{});
	bool ok = check(layout.valid && !layout.arranged && layout.controls[skill].x == 322,
		"authored controls keep their positions with small gaps and no actual overlap");

	const auto jump = index(Control::Jump);
	inputs.occupiedAreas.clear();
	inputs.controls[attack] = { 300, 260, 40, 40 };
	inputs.controls[skill] = { 344, 260, 40, 40 };
	inputs.controls[jump] = { 400, 320, 40, 40 };
	const Rect savedJump{ 328, 224, 40, 40 };
	Settings settings;
	settings.overrides[jump] = toPlacement(savedJump, inputs.logicalWindow);
	const auto customized = preview(inputs, settings);
	ok = check(customized.valid && customized.overridden[jump]
		&& customized.controls[jump].x == savedJump.x && customized.controls[jump].y == savedJump.y
		&& customized.controls[skill].x == 348,
		"a valid layout saved with the previous default spacing retains its custom position") && ok;
	return ok;
}

bool checkTouchLayoutEdges()
{
	using namespace TouchLayout;
	const auto joystick = index(Control::Joystick);
	const auto attack = index(Control::Attack);
	bool ok = true;
	for (const Point size : { Point{ 640, 480 }, Point{ 1100, 500 }, Point{ 1280, 720 } })
	{
		Inputs inputs;
		inputs.logicalWindow = { 0, 0, size.x, size.y };
		inputs.controls[joystick] = { 40, 100, 240, 240 };
		inputs.controls[attack] = { size.x - 80, 120, 75, 75 };
		const Rect draggedJoystick{ -100, size.y, 240, 240 };
		const Rect draggedAttack{ size.x, -100, 75, 75 };
		const Rect left = clampCustomBounds(draggedJoystick, Control::Joystick, inputs);
		const Rect right = clampCustomBounds(draggedAttack, Control::Attack, inputs);
		const Rect smallRight = clampCustomBounds({ size.x, 100, 45, 45 }, Control::Skill1, inputs);
		const Rect rows = clampCustomBounds({ -100, size.y, 112, 60 }, Control::FastInteractions, inputs);
		Settings settings;
		settings.overrides[joystick] = toPlacement(left, inputs.logicalWindow);
		settings.overrides[attack] = toPlacement(right, inputs.logicalWindow);
		const auto layout = resolve(inputs, settings);
		ok = check(layout.valid && layout.overridden[joystick] && layout.overridden[attack]
			&& layout.controls[joystick].x == -9 && layout.controls[joystick].y + 240 == size.y + 9
			&& layout.controls[attack].x + 75 == size.x + 9 && layout.controls[attack].y == -9
			&& smallRight.x + 45 == size.x + 9
			&& rows.x == 0 && rows.y == size.y - 60,
			"joystick and action keys share the same edge allowance while interaction rows stay inside") && ok;

		settings.overrides[joystick] = toPlacement({ left.x - 1, left.y, left.w, left.h }, inputs.logicalWindow);
		ok = check(preview(inputs, settings).conflicts[joystick],
			"a saved placement beyond the bare edge allowance is rejected") && ok;
	}
	return ok;
}

bool checkSwappedTouchLayoutAndMigration()
{
	using namespace TouchLayout;
	constexpr auto joystick = index(Control::Joystick);
	constexpr auto attack = index(Control::Attack);
	Inputs inputs;
	inputs.logicalWindow = { 0, 0, 1111, 500 };
	inputs.controls[joystick] = { 22, 260, 160, 160 };
	inputs.controls[attack] = { 1031, 350, 60, 60 };
	const Rect oldSafeArea{ 52, 15, 1000, 460 };
	const Rect oldJoystick{ 52, 225, 160, 160 };
	const Rect oldAttack{ 992, 350, 60, 60 };
	Settings settings;
	settings.placementFormat = PlacementFormat::SafeAreaRatio;
	settings.overrides[joystick] = Placement{ Anchor::BottomLeft, 1739, 3696, 3478 };
	settings.overrides[attack] = Placement{ Anchor::BottomRight, 652, 2065, 1304 };
	rebaseLegacyPlacements(settings, {}, inputs.logicalWindow);
	bool ok = check(settings.placementFormat == PlacementFormat::SafeAreaRatio,
		"migration waits for the actual safe area before converting a legacy layout");
	rebaseLegacyPlacements(settings, oldSafeArea, inputs.logicalWindow);
	const auto migrated = resolve(inputs, settings);
	ok = check(migrated.valid && settings.placementFormat == PlacementFormat::Pixels
		&& migrated.controls[joystick].x == oldJoystick.x && migrated.controls[joystick].y == oldJoystick.y
		&& migrated.controls[joystick].w == oldJoystick.w && migrated.controls[attack].x == oldAttack.x
		&& migrated.controls[attack].y == oldAttack.y && migrated.controls[attack].w == oldAttack.w,
		"migration preserves positions and sizes from an inset device layout") && ok;

	const Rect rightJoystick{ 960, 310, 160, 160 };
	const Rect leftAttack{ -9, 350, 60, 60 };
	settings.overrides[joystick] = toPlacement(rightJoystick, inputs.logicalWindow);
	settings.overrides[attack] = toPlacement(leftAttack, inputs.logicalWindow);
	ok = check(settings.overrides[joystick]->anchor == Anchor::BottomRight
		&& settings.overrides[attack]->anchor == Anchor::BottomLeft,
		"swapped controls are each anchored to their actual side") && ok;
	const auto swapped = resolve(inputs, settings);
	inputs.logicalWindow.w = 1222;
	inputs.controls[attack].x += 111;
	const auto wide = resolve(inputs, settings);
	ok = check(swapped.valid && wide.valid && swapped.controls[joystick].x == rightJoystick.x
		&& wide.controls[joystick].x == rightJoystick.x + 111
		&& wide.controls[joystick].y == rightJoystick.y && wide.controls[joystick].w == rightJoystick.w
		&& swapped.controls[attack].x == leftAttack.x && wide.controls[attack].x == leftAttack.x
		&& wide.controls[attack].y == leftAttack.y && wide.controls[attack].w == leftAttack.w,
		"a wider screen preserves the left and right offsets, bottom offsets, and sizes") && ok;
	inputs.logicalWindow.h = 825;
	const auto tall = resolve(inputs, settings);
	ok = check(tall.valid && tall.controls[joystick].x == rightJoystick.x + 111
		&& tall.controls[joystick].y == rightJoystick.y + 325 && tall.controls[joystick].w == rightJoystick.w
		&& tall.controls[attack].x == leftAttack.x && tall.controls[attack].y == leftAttack.y + 325
		&& tall.controls[attack].w == leftAttack.w, "changing the short side preserves logical pixel offsets and sizes") && ok;
	return ok;
}

bool checkWindowRatioMigration()
{
	using namespace TouchLayout;
	const Rect normal{ 100, 200, 75, 75 };
	bool ok = true;
	for (const Control key : { Control::Skill1, Control::Medicine1, Control::Jump, Control::Sit, Control::Attack, Control::Minimap })
	{
		Rect button = normal;
		for (int width = 80; width <= 120; width += 5)
		{
			button = resizeControl(key, button, normal, 1);
			ok = check(button.w == width && button.h == width && button.x + width / 2 == 137 && button.y + width / 2 == 237,
				"button size changes by five pixels while keeping its center") && ok;
		}
		ok = check(resizeControl(key, button, normal, 1).w == 120
			&& resizeControl(key, button, normal, -1).w == 115, "button width stops at 120 pixels") && ok;
		Rect legacy{ 88, 188, 99, 99 };
		for (int width : { 104, 109, 114, 119, 120 })
		{
			legacy = resizeControl(key, legacy, normal, 1);
			ok = check(legacy.w == width, "odd legacy sizes align at the 120 pixel limit") && ok;
		}
		const Rect large{ 70, 170, 130, 130 };
		const Rect small{ 110, 210, 55, 55 };
		ok = check(resizeControl(key, large, normal, 1).w == 130 && resizeControl(key, large, normal, -1).w == 125
			&& resizeControl(key, small, normal, -1).w == 55 && resizeControl(key, small, normal, 1).w == 60,
			"out-of-range legacy sizes only step toward the new range") && ok;
	}
	const Rect stick{ 0, 0, 240, 240 };
	const Rect group{ 0, 0, 260, 224 };
	ok = check(resizeControl(Control::Joystick, stick, stick, 1).w == 252
		&& resizeControl(Control::FastInteractions, group, group, 1).w == 273,
		"the joystick and interaction group retain their own proportions") && ok;
	const auto skill = index(Control::Skill1);
	const auto medicine = index(Control::Medicine1);
	Inputs inputs;
	inputs.logicalWindow = { 0, 0, 1100, 500 };
	inputs.controls[skill] = { 840, 350, 75, 75 };
	Settings settings;
	settings.medicineCount = 1;
	settings.placementFormat = PlacementFormat::WindowRatio;
	settings.overrides[skill] = Placement{ Anchor::BottomRight, 5000, 2500, 1500 };
	settings.overrides[medicine] = Placement{ Anchor::BottomRight, 1200, 3000, 1200 };
	rebaseLegacyPlacements(settings, {}, {});
	ok = check(settings.placementFormat == PlacementFormat::WindowRatio,
		"window ratios remain untouched before a window exists") && ok;
	rebaseLegacyPlacements(settings, { 25, 10, 1000, 450 }, inputs.logicalWindow);
	const auto migrated = preview(inputs, settings);
	ok = check(settings.placementFormat == PlacementFormat::Pixels && migrated.valid
		&& migrated.controls[skill].w == 75 && migrated.controls[medicine].w == 60
		&& migrated.controls[medicine].x == 1010 && migrated.controls[medicine].y == 320,
		"version 3 uses the full window short side, including an old manually placed medicine key") && ok;
	inputs.logicalWindow = { 0, 0, 1280, 825 };
	rebaseLegacyPlacements(settings, inputs.logicalWindow, inputs.logicalWindow);
	const auto resized = resolve(inputs, settings);
	ok = check(resized.valid && resized.overridden[medicine] && resized.controls[medicine].w == 60
		&& resized.controls[medicine].x == 1190 && resized.controls[medicine].y == 645
		&& resized.controls[skill].w == 75 && resized.controls[skill].x == 993 && resized.controls[skill].y == 663,
		"pixel placements preserve both offsets after a second window change without another conversion") && ok;
	return ok;
}

bool checkMigratedLayoutWithAutomaticControls()
{
	using namespace TouchLayout;
	const auto map = index(Control::Minimap);
	const auto skill = index(Control::Skill2);
	const auto medicine = index(Control::Medicine1);
	const auto group = index(Control::FastInteractions);
	Settings settings;
	settings.medicineCount = 1;
	settings.placementFormat = PlacementFormat::WindowRatio;
	settings.overrides[map] = Placement{ Anchor::BottomRight, 2582, 2752, 909 };
	const auto tall = touchLayoutInputs(1100, 825);
	rebaseLegacyPlacements(settings, {}, tall.logicalWindow);
	const auto edited = preview(tall, settings);
	const auto game = resolve(tall, settings);
	bool ok = check(edited.valid && game.valid && game.overridden[map] && game.controls[map].x == 850
		&& game.controls[map].y == 561 && game.controls[map].w == 75 && game.controls[medicine].w == 75
		&& !circleOverlap(game.controls[map], game.controls[medicine]),
		"the automatic medicine key avoids a map position saved before the default diameter changed");

	settings = {};
	settings.skillCount = 3;
	settings.medicineCount = 1;
	settings.placementFormat = PlacementFormat::WindowRatio;
	settings.overrides[skill] = Placement{ Anchor::BottomLeft, 10980, 2460, 1500 };
	const auto wide = touchLayoutInputs(1100, 500);
	rebaseLegacyPlacements(settings, {}, wide.logicalWindow);
	const auto result = resolve(wide, settings);
	ok = check(result.valid && result.overridden[skill] && result.controls[skill].x == 512
		&& result.controls[skill].y == 340 && result.controls[skill].w == 75
		&& result.controls[group].w > 0 && result.fastInteractions[0].w > 0,
		"automatic interaction rows keep a migrated skill anchored one pixel left of center") && ok;

	settings.overrides[medicine] = settings.overrides[skill];
	const auto conflict = preview(wide, settings);
	ok = check(!conflict.valid && conflict.conflicts[skill] && conflict.conflicts[medicine],
		"automatic placement never moves either of two overlapping custom buttons") && ok;
	settings.overrides[medicine] = Placement{ Anchor::BottomRight, 800, 80, 1200 };
	ok = check(!preview(wide, settings).valid, "an invalid custom diameter cannot be cleared by rearranging defaults") && ok;
	return ok;
}

bool checkCustomTouchLayoutConflicts()
{
	using namespace TouchLayout;
	const auto attack = index(Control::Attack);
	const auto jump = index(Control::Jump);
	const auto group = index(Control::FastInteractions);
	Inputs inputs;
	inputs.logicalWindow = { 0, 0, 500, 500 };
	inputs.controls[attack] = { 300, 260, 40, 40 };
	inputs.controls[jump] = { 360, 260, 40, 40 };
	inputs.fastInteractions = {
		Rect{ 50, 30, 100, 20 }, Rect{ 50, 110, 100, 20 },
		Rect{ 50, 190, 100, 20 }, Rect{ 50, 270, 100, 20 }
	};
	const Rect groupPlacement{ 50, 30, 100, 260 };
	Settings settings;
	settings.overrides[jump] = toPlacement({ 340, 260, 40, 40 }, inputs.logicalWindow);
	const auto adjacent = preview(inputs, settings);
	bool ok = check(adjacent.valid && !adjacent.conflicts[attack] && !adjacent.conflicts[jump],
		"touching circular hit areas are allowed in a custom layout");
	settings.overrides[jump] = toPlacement({ 339, 260, 40, 40 }, inputs.logicalWindow);
	const auto overlapping = preview(inputs, settings);
	ok = check(!overlapping.valid && overlapping.conflicts[attack] && overlapping.conflicts[jump]
		&& !overlapping.conflicts[group], "a true overlap flags both affected controls") && ok;

	settings = {};
	settings.overrides[group] = toPlacement(groupPlacement, inputs.logicalWindow);
	settings.overrides[attack] = toPlacement({ 75, 60, 30, 30 }, inputs.logicalWindow);
	inputs.occupiedAreas = { { 125, 145, 20, 30 } };
	const auto betweenRows = preview(inputs, settings);
	ok = check(betweenRows.valid && !betweenRows.conflicts[attack] && !betweenRows.conflicts[group],
		"a button and HUD can use empty gutters within the interaction group") && ok;
	settings.overrides[attack] = toPlacement({ 75, 45, 30, 30 }, inputs.logicalWindow);
	const auto onRow = preview(inputs, settings);
	ok = check(!onRow.valid && onRow.conflicts[group] && onRow.conflicts[attack]
		&& !onRow.conflicts[jump], "overlapping a real interaction row flags the group and the button") && ok;
	settings.overrides[attack] = toPlacement({ -10, 60, 30, 30 }, inputs.logicalWindow);
	const auto outside = preview(inputs, settings);
	ok = check(!outside.valid && outside.conflicts[attack] && !outside.conflicts[group],
		"custom controls stay within the allowed extent of the game view") && ok;
	return ok;
}

bool checkTouchLayout()
{
	using namespace TouchLayout;
	bool ok = true;
	const Inputs phone = touchLayoutInputs(1100, 500);
	const auto defaults = resolve(phone, Settings{});
	ok = check(circleOverlap(phone.controls[index(Control::Skill3)], phone.controls[index(Control::Skill5)]),
		"common resource positions include an authored circle overlap") && ok;

	for (const Point size : { Point{ 640, 480 }, Point{ 1100, 500 }, Point{ 1100, 825 }, Point{ 1280, 720 } })
	{
		const Inputs inputs = touchLayoutInputs(size.x, size.y);
		const auto matchesAuthoredLayout = [&inputs](const Layout& layout)
		{
			const auto sameRect = [](const Rect& a, const Rect& b)
			{
				return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
			};
			return layout.valid && !layout.arranged
				&& std::equal(layout.controls.begin(), layout.controls.begin() + index(Control::FastInteractions),
					inputs.controls.begin(), sameRect)
				&& std::equal(layout.fastInteractions.begin(), layout.fastInteractions.end(),
					inputs.fastInteractions.begin(), sameRect);
		};
		ok = check(matchesAuthoredLayout(preview(inputs, Settings{})) && matchesAuthoredLayout(resolve(inputs, Settings{})),
			"an unchanged layout keeps every authored control and interaction row in preview and gameplay") && ok;
		for (int skillCount = 3; skillCount <= 5; ++skillCount)
		{
			for (int medicineCount = 0; medicineCount <= 3; ++medicineCount)
			{
				if (skillCount == 5 && medicineCount == 0)
				{
					continue;
				}
				Settings settings;
				settings.skillCount = skillCount;
				settings.medicineCount = medicineCount;
				const auto shown = preview(inputs, settings);
				const auto layout = resolve(inputs, settings);
				bool correct = shown.valid && layout.valid;
				for (int slot = 0; slot < 5; ++slot)
				{
					correct = correct && ((layout.controls[index(Control::Skill1) + slot].w > 0) == (slot < skillCount));
				}
				for (int slot = 0; slot < 3; ++slot)
				{
					const auto& medicine = layout.controls[index(Control::Medicine1) + slot];
					correct = correct && ((medicine.w > 0) == (slot < medicineCount))
						&& (medicine.w == 0 || medicine.x >= size.x / 2);
					if (slot < medicineCount)
					{
						const auto& skill = layout.controls[index(Control::Skill1)];
						const auto& previewed = shown.controls[index(Control::Medicine1) + slot];
						ok = check(medicine.w == skill.w && medicine.h == skill.h
							&& previewed.w == skill.w && previewed.h == skill.h,
							"default medicine and skill buttons have the same size in preview and play") && ok;
					}
				}
				const Rect& group = layout.controls[index(Control::FastInteractions)];
				correct = correct && group.w > 0;
				for (const Rect& row : layout.fastInteractions)
				{
					correct = correct && row.h > 0 && row.x >= group.x && row.y >= group.y
						&& row.x + row.w <= group.x + group.w && row.y + row.h <= group.y + group.h;
				}
				for (std::size_t first = 0; first < index(Control::FastInteractions); ++first)
				{
					const Rect& a = layout.controls[first];
					if (a.w <= 0)
					{
						continue;
					}
					correct = correct && a.x >= 0 && a.y >= 0 && a.x + a.w <= size.x && a.y + a.h <= size.y;
					for (std::size_t second = first + 1; second < index(Control::FastInteractions); ++second)
					{
						const Rect& b = layout.controls[second];
						correct = correct && (b.w <= 0 || !circleOverlap(a, b));
					}
				}
				if (!correct)
				{
					std::cerr << "Layout " << size.x << 'x' << size.y << ": " << skillCount
						<< " skills, " << medicineCount << " medicines\n";
				}
				ok = check(correct, "each count combination fits without overlapping, with all medicines on the right") && ok;
			}
		}
	}

	Inputs custom = phone;
	for (int slot = 0; slot < 5; ++slot)
	{
		auto& skill = custom.controls[index(Control::Skill1) + slot];
		skill.w = skill.h = 68;
	}
	Settings customSettings;
	customSettings.skillCount = 4;
	customSettings.medicineCount = 2;
	const auto customLayout = resolve(custom, customSettings);
	ok = check(customLayout.valid && customLayout.controls[index(Control::Medicine1)].w == 68
		&& customLayout.controls[index(Control::Medicine2)].w == 68,
		"both a vacant skill position and an extra medicine key use the resource's skill diameter") && ok;
	customSettings.overrides[index(Control::Medicine1)] = toPlacement({ 320, 60, 60, 60 }, custom.logicalWindow);
	const auto saved = resolve(custom, customSettings);
	ok = check(saved.valid && saved.overridden[index(Control::Medicine1)]
		&& saved.controls[index(Control::Medicine1)].w == 60 && saved.controls[index(Control::Medicine2)].w == 68,
		"an existing medicine size override wins without changing the other default buttons") && ok;

	Settings reassigned;
	reassigned.skillCount = 3;
	reassigned.skillSlots = { 4, 0, 2, 1, 3 };
	reassigned.medicineCount = 2;
	const auto replacement = resolve(phone, reassigned);
	ok = check(replacement.valid && replacement.controls[index(Control::Skill5)].w > 0
		&& replacement.controls[index(Control::Skill1)].w > 0
		&& replacement.controls[index(Control::Skill3)].w > 0
		&& replacement.controls[index(Control::Skill2)].w == 0
		&& replacement.controls[index(Control::Skill4)].w == 0,
		"three visible keys keep the selected weapon slot identities") && ok;

	Settings edited;
	const Rect movedMap{ 1000, 30, 60, 60 };
	const auto groupIndex = index(Control::FastInteractions);
	const Rect oldGroup = defaults.controls[groupIndex];
	const int newGroupHeight = static_cast<int>(std::lround(oldGroup.h * 145.0 / oldGroup.w));
	const Rect movedGroup{ 12, 8, 145, newGroupHeight };
	edited.overrides[index(Control::Minimap)] = toPlacement(movedMap, phone.logicalWindow);
	edited.overrides[groupIndex] = toPlacement(movedGroup, phone.logicalWindow);
	const auto previewed = preview(phone, edited);
	const Rect& resultingGroup = previewed.controls[groupIndex];
	const Rect& resultingMap = previewed.controls[index(Control::Minimap)];
	ok = check(previewed.valid && previewed.overridden[groupIndex] && previewed.overridden[index(Control::Minimap)]
		&& resultingGroup.x == movedGroup.x && resultingGroup.y == movedGroup.y && resultingGroup.w == movedGroup.w
		&& resultingMap.x == movedMap.x && resultingMap.y == movedMap.y && resultingMap.w == movedMap.w,
		"minimap and the whole interaction group can be moved and resized independently") && ok;
	for (std::size_t row = 0; row < previewed.fastInteractions.size(); ++row)
	{
		const auto& oldRow = defaults.fastInteractions[row];
		const auto& newRow = previewed.fastInteractions[row];
		const double expectedY = resultingGroup.y + (oldRow.y - oldGroup.y)
			* (static_cast<double>(resultingGroup.h) / oldGroup.h);
		ok = check(newRow.x == resultingGroup.x && newRow.w == resultingGroup.w
			&& std::abs(newRow.y - expectedY) <= 1.0 && newRow.h > 0,
			"all four interaction rows move and scale together") && ok;
	}

	edited.overrides[groupIndex] = toPlacement(defaults.controls[index(Control::Joystick)], phone.logicalWindow);
	const auto conflicting = preview(phone, edited);
	const auto recovered = resolve(phone, edited);
	ok = check(!conflicting.valid && recovered.valid && recovered.arranged && !recovered.overridden[groupIndex]
		&& !recovered.overridden[index(Control::Minimap)],
		"editor exposes conflicting placements while play uses the valid automatic layout") && ok;
	return ok;
}
}

int main()
{
	bool ok = checkCustomTouchLayoutConflicts();
	ok = checkAuthoredTouchPositions() && ok;
	ok = checkTouchLayoutEdges() && ok;
	ok = checkSwappedTouchLayoutAndMigration() && ok;
	ok = checkWindowRatioMigration() && ok;
	ok = checkMigratedLayoutWithAutomaticControls() && ok;
	ok = checkTouchLayout() && ok;

	ok = check(shouldDeferMobileRightScriptChoice("primary.lua", "right.lua"),
		"both primary and right scripts defer touch choice until finger-up") && ok;
	ok = check(!shouldDeferMobileRightScriptChoice("", "right.lua"),
		"right-only script keeps immediate primary fallback path") && ok;
	ok = check(!shouldDeferMobileRightScriptChoice("primary.lua", ""),
		"primary-only script does not defer") && ok;
	const int smallItemTolerance =
		ItemTouchPolicy::calculateLongPressMoveTolerance(30, 38);
	const int largeItemTolerance =
		ItemTouchPolicy::calculateLongPressMoveTolerance(60, 75);
	ok = check(smallItemTolerance == 7,
		"small item hint uses one quarter of its shorter edge") && ok;
	ok = check(largeItemTolerance == 12,
		"large item hint caps movement tolerance at 12 pixels") && ok;
	ok = check(ItemTouchPolicy::isWithinLongPressMoveTolerance(
		smallItemTolerance, 0, smallItemTolerance),
		"item hint keeps a touch exactly at its movement tolerance") && ok;
	ok = check(!ItemTouchPolicy::isWithinLongPressMoveTolerance(
		smallItemTolerance + 1, 0, smallItemTolerance),
		"item hint rejects movement beyond its tolerance") && ok;
	ok = check(!ItemTouchPolicy::isWithinLongPressMoveTolerance(
		50000, 50000, smallItemTolerance),
		"large item-hint movement does not overflow into the tolerance") && ok;

	ok = check(!shouldUseMobileRightScript(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS - 1, 0, 0),
		"short touch keeps primary script") && ok;
	ok = check(shouldUseMobileRightScript(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS, 0, 0),
		"long press without movement uses right script") && ok;
	ok = check(shouldUseMobileRightScript(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS, MOBILE_RIGHT_SCRIPT_MOVE_TOLERANCE_PIXELS, 0),
		"movement exactly at tolerance still uses right script") && ok;
	ok = check(!shouldUseMobileRightScript(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS, MOBILE_RIGHT_SCRIPT_MOVE_TOLERANCE_PIXELS + 1, 0),
		"movement beyond tolerance keeps primary script") && ok;
	ok = check(!shouldUseMobileRightScript(MOBILE_RIGHT_SCRIPT_LONG_PRESS_MS, 50000, 50000),
		"large movement does not overflow into right-script selection") && ok;

	ok = check(!isMobileJoystickDirectionActive(0, 4, 100),
		"mobile joystick ignores movement inside the dead zone") && ok;
	ok = check(isMobileJoystickDirectionActive(0, 5, 100),
		"mobile joystick direction activates at the current dead-zone edge") && ok;
	std::optional<uint64_t> runExitCandidateBeginTime;
	MobileJoystickMovementState movementState = MobileJoystickMovementState::Idle;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 13, 240, 0, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Walk,
		"mobile joystick starts walking beyond the dead zone") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 41, 240, 0, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Walk,
		"mobile joystick stays walking below the run-entry threshold") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 42, 240, 0, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run,
		"mobile joystick enters running above the upper hysteresis threshold") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 31, 240, 0, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run,
		"mobile joystick stays running above the run-exit threshold") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 30, 240, 1000, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run,
		"mobile joystick starts the run-exit delay in the walk zone") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 30, 240, 1299, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run,
		"mobile joystick keeps running before the run-exit delay elapses") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 31, 240, 1299, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run
		&& !runExitCandidateBeginTime.has_value(),
		"mobile joystick cancels the run-exit delay above the exit threshold") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 30, 240, 1300, runExitCandidateBeginTime);
	movementState = getMobileJoystickMovementState(
		movementState, 0, 30, 240, 1600, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Walk,
		"mobile joystick exits running after 300 ms in the walk zone") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 42, 240, 1600, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Run,
		"mobile joystick re-enters running without a delay") && ok;
	movementState = getMobileJoystickMovementState(
		movementState, 0, 30, 240, 1700, runExitCandidateBeginTime);
	movementState = getMobileJoystickMovementState(
		movementState, 0, 12, 240, 1701, runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Idle,
		"mobile joystick returns to idle immediately at the dead-zone edge") && ok;
	movementState = getMobileJoystickMovementState(
		MobileJoystickMovementState::Run, 0, 20, 0, 1800,
		runExitCandidateBeginTime);
	ok = check(movementState == MobileJoystickMovementState::Idle
		&& !runExitCandidateBeginTime.has_value(),
		"mobile joystick invalid range resets movement state") && ok;
	ok = check(!isMobileJoystickDirectionActive(0, 20, 0),
		"mobile joystick ignores invalid range") && ok;

	ok = checkDirectionList(getMobileJoystickDirectionCandidates(0, 15, 100), { 0, 1, 7 },
		"mobile joystick keeps current down direction candidate order") && ok;
	ok = checkDirectionList(getMobileJoystickDirectionCandidates(-20, 0, 100), { 2, 3, 1 },
		"mobile joystick keeps current left direction candidate order") && ok;
	ok = checkDirectionList(getMobileJoystickDirectionCandidates(0, -20, 100), { 4, 5, 3 },
		"mobile joystick keeps current up direction candidate order") && ok;
	ok = checkDirectionList(getMobileJoystickDirectionCandidates(20, 0, 100), { 6, 7, 5 },
		"mobile joystick keeps current right direction candidate order") && ok;
	ok = checkDirectionList(getMobileJoystickDirectionCandidates(4, 0, 100), {},
		"mobile joystick direction list is empty inside the dead zone") && ok;

	ok = check(shouldUseRunForPlayerMoveIntent(false, 1, true, true),
		"WalkIsRun promotes a walk intent when running is available") && ok;
	ok = check(!shouldUseRunForPlayerMoveIntent(false, 0, true, true),
		"disabled WalkIsRun keeps the original walk intent") && ok;
	ok = check(shouldUseRunForPlayerMoveIntent(true, 0, true, true),
		"an explicit run intent remains running when available") && ok;
	ok = check(!shouldUseRunForPlayerMoveIntent(false, 1, false, true),
		"CanRun=0 keeps WalkIsRun movement as a walk intent") && ok;
	ok = check(!shouldUseRunForPlayerMoveIntent(true, 1, false, true),
		"CanRun=0 downgrades an explicit run intent to walking") && ok;
	ok = check(!shouldUseRunForPlayerMoveIntent(false, 1, true, false),
		"insufficient thew keeps WalkIsRun movement as walking") && ok;
	ok = check(!shouldUseRunForPlayerMoveIntent(true, 0, true, false),
		"insufficient thew downgrades an explicit run intent to walking") && ok;

	return ok ? 0 : 1;
}
