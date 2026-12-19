#pragma once


#include "../../File/INIReader.h"
#include "../GameTypes.h"
#include "../Menu/TouchLayout.h"
#include "../../Engine/WindowTypes.h"
#include "../../Input/InputBindingResolver.h"


class Config
{
public:
	enum class TouchMoveMode
	{
		Walk,
		Run,
		Automatic
	};
	static TouchMoveMode touchMoveMode;
	static TouchLayout::Settings touchLayout;
	static GameInput::InputBindingResolver gamepadBindings;
	static bool saveGamepadBindings(const GameInput::InputBindingResolver& bindings);
	static bool showVirtualButtons;
	static int worldZoomPercent;
	static bool messagesAvoidDialogs;
	static bool showCombatStance;
	static bool showEnemyButtonsInCombat;
	static bool hideNpcQuickSelectDigits;
	static bool ignoreRunDisabled;
	static bool ignoreJumpDisabled;
	Config();
	virtual ~Config();

    static FullScreenMode fullScreenMode;
    static FullScreenSolutionMode fullScreenSolutionMode;
	static bool playerAlpha;

	// 防界面卡死的加载方式
	// Android（MIUI14开发版）下多线程会造成卡顿，不清楚原因
	static bool loadAsync;

	// 移动端是否启用外部资源目录扫描（用户在资源选择页切换，持久化到 config.ini）。
	static bool externalResourcesEnabled;
	static bool automaticUpdateCheckEnabled;
#if defined(__ANDROID__)
	static bool closeAndroidProcessOnExit;
#endif
	static bool useQingyuUi;
	static bool automaticSaveEnabled;
	static int experienceMultiplier;
	static int partyDamageReductionPercent;
	static bool evadeAttachedNegativeEffects;
	static std::string fontId;

	static void load();
	static void migrateTouchLayout(const Rect& safeArea, const Rect& window);
	static bool save();
	static float getMusicVolume();
	static float getSoundVolume();
	static float setMusicVolume(float volume);
	static float setSoundVolume(float volume);
	static void setMusicMuted(bool muted);
	static void setSoundMuted(bool muted);

	static void getWindowSize(int& w, int& h);
	static void setDefaultWindowSize(int w, int h);
	static void setDesktopDisplaySettings(
		const DesktopDisplaySettings& settings);

	static float getGameSpeed();
	static float setGameSpeed(float speed);

	static int display;

private:
	static int windowWidth;
	static int windowHeight;

	static float gameSpeed;

	static int convSpeedToInt(float speed);
	static float convSpeedTofloat(int speed);
};
