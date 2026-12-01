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
	inputs.safeArea = { 0, 0, width, height };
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

bool checkCustomTouchLayoutConflicts()
{
	using namespace TouchLayout;
	const auto attack = index(Control::Attack);
	const auto jump = index(Control::Jump);
	const auto group = index(Control::FastInteractions);
	Inputs inputs;
	inputs.safeArea = { 0, 0, 500, 500 };
	inputs.controls[attack] = { 300, 260, 40, 40 };
	inputs.controls[jump] = { 360, 260, 40, 40 };
	inputs.fastInteractions = {
		Rect{ 50, 30, 100, 20 }, Rect{ 50, 110, 100, 20 },
		Rect{ 50, 190, 100, 20 }, Rect{ 50, 270, 100, 20 }
	};
	const Rect groupPlacement{ 50, 30, 100, 260 };
	Settings settings;
	settings.overrides[jump] = toPlacement({ 340, 260, 40, 40 }, inputs.safeArea);
	const auto adjacent = preview(inputs, settings);
	bool ok = check(adjacent.valid && !adjacent.conflicts[attack] && !adjacent.conflicts[jump],
		"touching circular hit areas are allowed in a custom layout");
	settings.overrides[jump] = toPlacement({ 339, 260, 40, 40 }, inputs.safeArea);
	const auto overlapping = preview(inputs, settings);
	ok = check(!overlapping.valid && overlapping.conflicts[attack] && overlapping.conflicts[jump]
		&& !overlapping.conflicts[group], "a true overlap flags both affected controls") && ok;

	settings = {};
	settings.overrides[group] = toPlacement(groupPlacement, inputs.safeArea);
	settings.overrides[attack] = toPlacement({ 75, 60, 30, 30 }, inputs.safeArea);
	inputs.occupiedAreas = { { 125, 145, 20, 30 } };
	const auto betweenRows = preview(inputs, settings);
	ok = check(betweenRows.valid && !betweenRows.conflicts[attack] && !betweenRows.conflicts[group],
		"a button and HUD can use empty gutters within the interaction group") && ok;
	settings.overrides[attack] = toPlacement({ 75, 45, 30, 30 }, inputs.safeArea);
	const auto onRow = preview(inputs, settings);
	ok = check(!onRow.valid && onRow.conflicts[group] && onRow.conflicts[attack]
		&& !onRow.conflicts[jump], "overlapping a real interaction row flags the group and the button") && ok;
	settings.overrides[attack] = toPlacement({ -1, 60, 30, 30 }, inputs.safeArea);
	const auto outside = preview(inputs, settings);
	ok = check(!outside.valid && outside.conflicts[attack] && !outside.conflicts[group],
		"custom controls still have to fit within the safe area") && ok;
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
	ok = check(defaults.valid && defaults.arranged && defaults.controls[index(Control::Skill5)].w > 0
		&& defaults.controls[index(Control::Medicine1)].w == 0,
		"default layout shows five skills and zero medicines") && ok;

	for (const Point size : { Point{ 640, 480 }, Point{ 1100, 500 }, Point{ 1280, 720 } })
	{
		const Inputs inputs = touchLayoutInputs(size.x, size.y);
		for (int skillCount = 3; skillCount <= 5; ++skillCount)
		{
			for (int medicineCount = 0; medicineCount <= 3; ++medicineCount)
			{
				Settings settings;
				settings.skillCount = skillCount;
				settings.medicineCount = medicineCount;
				const auto layout = resolve(inputs, settings);
				bool correct = layout.valid;
				for (int slot = 0; slot < 5; ++slot)
				{
					correct = correct && ((layout.controls[index(Control::Skill1) + slot].w > 0) == (slot < skillCount));
				}
				for (int slot = 0; slot < 3; ++slot)
				{
					const auto& medicine = layout.controls[index(Control::Medicine1) + slot];
					correct = correct && ((medicine.w > 0) == (slot < medicineCount))
						&& (medicine.w == 0 || medicine.x >= size.x / 2);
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

	Inputs notched = phone;
	notched.safeArea = { 52, 5, 1000, 480 };
	Settings maximum;
	maximum.medicineCount = 3;
	const auto fitted = resolve(notched, maximum);
	ok = check(fitted.valid && fitted.controls[index(Control::Joystick)].x >= 52
		&& fitted.controls[index(Control::Medicine3)].w > 0,
		"automatic arrangement preserves all keys in a landscape inset safe area") && ok;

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
	edited.overrides[index(Control::Minimap)] = toPlacement(movedMap, phone.safeArea);
	edited.overrides[groupIndex] = toPlacement(movedGroup, phone.safeArea);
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

	edited.overrides[groupIndex] = toPlacement(defaults.controls[index(Control::Joystick)], phone.safeArea);
	const auto conflicting = preview(phone, edited);
	const auto recovered = resolve(phone, edited);
	ok = check(!conflicting.valid && recovered.valid && !recovered.overridden[groupIndex]
		&& recovered.controls[groupIndex].x == oldGroup.x,
		"editor exposes conflicting placements while play uses the valid automatic layout") && ok;
	return ok;
}
}

int main()
{
	bool ok = checkCustomTouchLayoutConflicts();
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
