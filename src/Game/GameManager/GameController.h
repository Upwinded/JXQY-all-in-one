#pragma once
#include "../../Element/Element.h"
#include "../Menu/TouchLayout.h"

#include <array>
#include <cstdint>
#include <set>

class JoystickPanel;
class SkillsPanel;
class GameElement;
class NPC;
class Goods;
struct GoodsInfo;
class GamepadWorldRuntimeTestAccess;
struct NextAction;
enum class WorldInteractionIntent;

namespace GameInput
{
enum class InputAction : std::uint8_t;
struct GamepadAxisState;
}

class GameController :
	public Element
{
#if defined(JXQY_ENABLE_AUTOMATION_HOOKS)
	friend class GameplayAutomationSession;
#endif
	friend class GamepadWorldRuntimeTestAccess;
	friend class SpatialCoverageTestAccess;
	friend class MobileExternalInputRuntimeTestAccess;
public:
	static constexpr int KeyboardAutoInteractionTileDistance = 13;
	static constexpr int FastInteractionTileDistance = 3;

	GameController();
	virtual ~GameController();

	void freeResource();
	void init();
	virtual void onChildCallBack(PElement child);
	virtual void onEvent();
	virtual void onUpdate();
	bool canShowWorldControllerHint() const;
	virtual bool onHandleEvent(AEvent & e);
#if defined(JXQY_ENABLE_AUTOMATION_HOOKS)
	bool onHandleEvent(AEvent&& event)
	{
		return onHandleEvent(event);
	}
#endif
	void setTouchControlsVisible(bool visible);
	void toggleTouchControls();
	bool areTouchControlsVisible() const { return touchControlsVisible; }
	void cancelControllerWorldInteraction(bool stopCurrentMovement = true);
	void cancelTouchControlInput();
	void cancelWorldViewportInput();
	TouchLayout::Inputs getTouchLayoutInputs() const;
	std::array<bool, TouchLayout::ControlCount> drawTouchLayoutPreview(const TouchLayout::Layout& layout);
	void applyTouchLayout();
	void beginTouchLayoutEditing();
	void endTouchLayoutEditing();
	void syncTouchControlsDrawing();
	bool synchronizeInputLifecycle();
	void processPhysicalInputFrame();
	std::shared_ptr<NPC> getFriendlyMagicTarget();

protected:
	virtual bool shouldUpdateChild(PElement child) override;
	virtual void onPreviewPointerEvent(AEvent& event) override;
	bool acceptsPointerContact(EventTouchID id) const override;

public:
	bool MouseAlreadyDown = false;

	std::shared_ptr<JoystickPanel> joystickPanel = nullptr;
	std::shared_ptr<SkillsPanel> skillPanel = nullptr;
	void setFastSelectBtn(
		int index,
		bool sVisible,
		std::string str = "",
		bool hostile = false);

private:
	class TouchControlsLayer;
	std::shared_ptr<TouchControlsLayer> touchControlsLayer;
	int _last_magic_index = -1;
	bool touchControlsVisible;
	std::uint32_t activeGamepadInstanceID = 0;
	std::uint64_t observedInputLifecycleRevision = 0;
	bool worldInputContextObserved = false;
	bool worldInputWasEnabled = false;
	bool mouseWorldInputSuppressedUntilRelease = false;
	std::weak_ptr<GameElement> controllerFocusedTarget;
	std::weak_ptr<NPC> controllerFriendlyTarget;
	bool controllerFriendlyTargetChosen = false;
	std::weak_ptr<NPC> touchFriendlyTarget;
	int touchFriendlySkillIndex = -1;
	Point touchFriendlyDirection = { 0, 0 };
	std::set<EventTouchID> virtualControlPointerTransactions;
	std::set<EventTouchID> blockedLayoutContacts;
	TouchLayout::Inputs authoredTouchLayout;
	std::array<bool, 4> authoredFastButtonStretch{};
	std::array<int, 4> authoredFastButtonFontSize{};
	bool fitFastInteractionLabels = false;
	bool touchLayoutEditing = false;
	bool touchLayoutJumpAvailable = true;
	bool touchLayoutMinimapAvailable = true;
	struct MedicinePress
	{
		EventTouchID contact = TOUCH_UNTOUCHEDID;
		std::weak_ptr<Goods> goods;
	};
	std::array<MedicinePress, 3> pressedMedicine{};
	struct FastInteractionPressBinding
	{
		std::weak_ptr<GameElement> target;
		int destinationKind = 0;
		bool useRightScript = false;
		bool touchMovement = false;
		bool active = false;
	};
	std::array<FastInteractionPressBinding, 4>
		fastInteractionPressBindings;
		
	void handlePhysicalInput();
	bool canHandleWorldInput() const;
	void handlePhysicalMovement(float axisX, float axisY, float magnitude, bool running);
	void handlePhysicalAttack(bool running);
	void handlePhysicalSkill(int skillIndex, float aimX, float aimY, float aimMagnitude);
	bool isFriendlyTargetSkill(int skillIndex) const;
	std::shared_ptr<NPC> findFriendlyTargetForAim(float aimX, float aimY);
	std::shared_ptr<NPC> findTouchFriendlyTarget(int skillIndex, Point direction);
	void clearFriendlyMagicTargets();
	void cycleControllerFriendlyTarget();
	void handlePhysicalJump(float axisX, float axisY, float magnitude);
	void useQuickItem(int slotIndex);
	const GoodsInfo* getTouchMedicine(int slot) const;
	void updateTouchMedicine();
	void prepareLegacyWorldAction();
	bool tryToggleLegacySit();
	bool submitLegacyWorldAction(NextAction& action, bool touchMovement = false);
	void handleLegacyHeldMouseMovement(
		bool leftMousePressed,
		bool pointerInputOwnedByUI);
	void handleLegacyKeyboardMovement(
		bool up, bool down, bool left, bool right, bool running);
	void dispatchPhysicalWorldAction(
		GameInput::InputAction action,
		const GameInput::GamepadAxisState& axes);
	bool queueControllerInteraction(WorldInteractionIntent intent, bool running);
	void cycleControllerInteractionTarget();
	void cancelPendingControllerInteraction(bool clearTarget);
	void validateControllerFocusedTarget();
	void resetTouchControlsInputState();
	void cancelTouchControlPointerTransactions();
	void isolateHeldMouseForTouchControlsVisibilityChange(
		bool leftMousePressed);
	void toggleMinimap();
	Point getPlayerRelativePosition(float angle, float distance, float xFactor);

};
