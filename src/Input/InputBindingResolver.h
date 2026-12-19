#pragma once

#include "InputAction.h"

#include <array>
#include <utility>

namespace GameInput
{
// The device state machine produces the original slots, including its chord
// suppression and trigger hysteresis. Only world slots may trade places.
// A menu action sharing the same physical button keeps its own slot.
class InputBindingResolver
{
public:
	struct Binding
	{
		InputAction action;
		const char* name;
		const char* defaultKey;
		const char* caption;
	};

	inline static constexpr std::array<Binding, 12> editable =
	{{
		{ InputAction::AttackPrimary, "AttackPrimary", "West", u8"普通攻击" },
		{ InputAction::InteractPrimary, "InteractPrimary", "South", u8"交谈 / 互动" },
		{ InputAction::CastSkill1, "CastSkill1", "RightTrigger", u8"武功一" },
		{ InputAction::CastSkill2, "CastSkill2", "North", u8"武功二" },
		{ InputAction::CastSkill3, "CastSkill3", "East", u8"武功三" },
		{ InputAction::CastSkill4, "CastSkill4", "RightShoulder+South", u8"武功四" },
		{ InputAction::CastSkill5, "CastSkill5", "RightShoulder+East", u8"武功五" },
		{ InputAction::UseQuickItem1, "UseQuickItem1", "RightShoulder+LeftShoulder", u8"快捷物品一" },
		{ InputAction::UseQuickItem2, "UseQuickItem2", "RightShoulder+West", u8"快捷物品二" },
		{ InputAction::UseQuickItem3, "UseQuickItem3", "RightShoulder+North", u8"快捷物品三" },
		{ InputAction::CycleInteractionTarget, "CycleInteractionTarget", "LeftTrigger", u8"切换附近目标" },
		{ InputAction::ToggleSit, "ToggleSit", "RightStickButton", u8"打坐 / 起身" }
	}};

	constexpr InputBindingResolver()
	{
		for (std::size_t i = 0; i < slots.size(); ++i)
		{
			slots[i] = static_cast<InputAction>(i);
		}
	}

	constexpr InputAction slotFor(InputAction action) const
	{
		const auto index = static_cast<std::size_t>(action);
		return index < slots.size() ? slots[index] : InputAction::Count;
	}

	InputAction ownerOf(InputAction slot) const
	{
		for (const auto& entry : editable)
		{
			if (slotFor(entry.action) == slot) return entry.action;
		}
		return InputAction::Count;
	}

	static const Binding* entryFor(InputAction action)
	{
		for (const auto& entry : editable)
		{
			if (entry.action == action) return &entry;
		}
		return nullptr;
	}

	bool exchange(InputAction first, InputAction second)
	{
		if (!entryFor(first) || !entryFor(second)) return false;
		std::swap(slots[static_cast<std::size_t>(first)], slots[static_cast<std::size_t>(second)]);
		return true;
	}

	bool swappedConfirm() const
	{
		return slotFor(InputAction::Confirm) == InputAction::Cancel;
	}

	void swapConfirm()
	{
		std::swap(slots[static_cast<std::size_t>(InputAction::Confirm)],
			slots[static_cast<std::size_t>(InputAction::Cancel)]);
	}

	bool operator==(const InputBindingResolver& other) const { return slots == other.slots; }
	bool operator!=(const InputBindingResolver& other) const { return !(*this == other); }

private:
	std::array<InputAction, InputActionCount> slots{};
};
}
