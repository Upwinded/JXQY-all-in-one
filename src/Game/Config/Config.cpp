#include "Config.h"
#include "GameSpeedMapping.h"
#include "../../Engine/Engine.h"
#include "../../File/log.h"
#include "../../File/File.h"
#include "../../Engine/LogicalResolutionPolicy.h"

#include <cmath>
#include <algorithm>
#include <sstream>

namespace
{
constexpr int TouchLayoutVersion = static_cast<int>(TouchLayout::PlacementFormat::Pixels);
constexpr long MaximumTouchLayoutUnits = 100000;
constexpr const char* TouchLayoutSection = "TouchLayout";
constexpr const char* GamepadSection = "GamepadBindings";

GameInput::InputBindingResolver loadGamepadBindings(const INIReader& ini)
{
	using Resolver = GameInput::InputBindingResolver;
	Resolver result;
	if (ini.GetInteger(GamepadSection, "Version", 0) != 1) return result;
	// A partial file is usable only if the missing defaults still form a
	// complete permutation. Never let a duplicate key orphan an action.
	std::array<bool, GameInput::InputActionCount> assigned{};
	for (const auto& entry : Resolver::editable)
	{
		const auto key = ini.Get(GamepadSection, entry.name, entry.defaultKey);
		const auto slot = std::find_if(Resolver::editable.begin(), Resolver::editable.end(),
			[&](const auto& candidate) { return key == candidate.defaultKey; });
		if (slot == Resolver::editable.end() || assigned[static_cast<std::size_t>(slot->action)])
		{
			GameLog::write("Invalid gamepad mapping for %s, using defaults\n", entry.name);
			return {};
		}
		assigned[static_cast<std::size_t>(slot->action)] = true;
		result.exchange(entry.action, result.ownerOf(slot->action));
	}
	if (ini.GetBoolean(GamepadSection, "SwapConfirmCancel", false)) result.swapConfirm();
	return result;
}
float unmutedMusicVolume = 1.0f;
float unmutedSoundVolume = 1.0f;
#if defined(__MOBILE__)
constexpr bool DefaultShowVirtualButtons = true;
#else
constexpr bool DefaultShowVirtualButtons = false;
#endif

void loadSkillSlots(const std::string& text, std::size_t minimum, std::array<int, MAGIC_TOOLBAR_COUNT>& slots)
{
	std::istringstream values(text);
	std::array<int, MAGIC_TOOLBAR_COUNT> selected{};
	std::array<bool, MAGIC_TOOLBAR_COUNT> used{};
	std::size_t index = 0;
	while (true)
	{
		int slot = 0;
		if (!(values >> slot) || slot < 1 || slot > MAGIC_TOOLBAR_COUNT || used[slot - 1])
		{
			return;
		}
		selected[index++] = slot - 1;
		used[slot - 1] = true;
		if ((values >> std::ws).eof())
		{
			break;
		}
		if (index == selected.size() || values.get() != ',')
		{
			return;
		}
	}
	if (index < minimum)
	{
		return;
	}
	for (std::size_t slot = 0; slot < used.size(); ++slot)
	{
		if (!used[slot])
		{
			selected[index++] = static_cast<int>(slot);
		}
	}
	slots = selected;
}

std::string skillSlotsText(const std::array<int, MAGIC_TOOLBAR_COUNT>& slots)
{
	std::ostringstream values;
	for (std::size_t index = 0; index < slots.size(); ++index)
	{
		if (index > 0)
		{
			values << ',';
		}
		values << slots[index] + 1;
	}
	return values.str();
}

TouchLayout::Settings loadTouchLayout(const INIReader& ini)
{
	TouchLayout::Settings settings;
	const long version = ini.GetInteger(TouchLayoutSection, "Version", 0);
	if (version < 1 || version > TouchLayoutVersion)
	{
		return settings;
	}
	settings.placementFormat = version == 1 ? TouchLayout::PlacementFormat::SafeAreaRatio
		: static_cast<TouchLayout::PlacementFormat>(version);
	if (version == 1)
	{
		if (ini.Get(TouchLayoutSection, "Preset", "") == "Compact")
		{
			settings.skillCount = 3;
			loadSkillSlots(ini.Get(TouchLayoutSection, "VisibleSkillSlots", ""), 3, settings.skillSlots);
			settings.medicineCount = ini.GetBoolean(TouchLayoutSection, "MedicineEnabled", false) ? 1 : 0;
		}
	}
	else
	{
		const long skillCount = ini.GetInteger(TouchLayoutSection, "SkillCount", settings.skillCount);
		if (skillCount >= 3 && skillCount <= static_cast<long>(settings.skillSlots.size()))
		{
			settings.skillCount = static_cast<int>(skillCount);
		}
		const long medicineCount = ini.GetInteger(TouchLayoutSection, "MedicineCount", settings.medicineCount);
		if (medicineCount >= 0 && medicineCount <= GOODS_TOOLBAR_COUNT)
		{
			settings.medicineCount = static_cast<int>(medicineCount);
		}
		loadSkillSlots(ini.Get(TouchLayoutSection, "SkillSlots", ""), settings.skillCount, settings.skillSlots);
	}

	for (std::size_t index = 0; index < settings.overrides.size(); ++index)
	{
		const auto control = static_cast<TouchLayout::Control>(index);
		const std::string section = std::string(TouchLayoutSection) + "." + TouchLayout::controlName(control);
		const auto anchor = ini.Get(section, "Anchor", "");
		const long x = ini.GetInteger(section, "InsetX", -1);
		const long y = ini.GetInteger(section, "InsetY", -1);
		const long diameter = ini.GetInteger(section, "Diameter", 0);
		const long maximumSize = version == TouchLayoutVersion || control == TouchLayout::Control::FastInteractions
			? MaximumTouchLayoutUnits : TouchLayout::LegacyCoordinateUnit;
		if ((anchor == "BottomLeft" || anchor == "BottomRight")
			&& x >= 0 && x <= MaximumTouchLayoutUnits
			&& y >= 0 && y <= MaximumTouchLayoutUnits
			&& diameter > 0 && diameter <= maximumSize)
		{
			settings.overrides[index] = TouchLayout::Placement{
				anchor == "BottomLeft" ? TouchLayout::Anchor::BottomLeft : TouchLayout::Anchor::BottomRight,
				static_cast<int>(x), static_cast<int>(y), static_cast<int>(diameter)
			};
		}
	}
	return settings;
}

void saveTouchLayout(INIReader& ini, const TouchLayout::Settings& settings)
{
	// Before the first gameplay window is available, keep any pending legacy values in their original units.
	ini.SetInteger(TouchLayoutSection, "Version", static_cast<int>(settings.placementFormat));
	ini.SetInteger(TouchLayoutSection, "SkillCount", settings.skillCount);
	ini.Set(TouchLayoutSection, "SkillSlots", skillSlotsText(settings.skillSlots));
	ini.SetInteger(TouchLayoutSection, "MedicineCount", settings.medicineCount);
	for (const char* key : { "Preset", "VisibleSkillSlots", "MedicineEnabled", "MedicineSlot", "MedicineSlots" })
	{
		ini.Remove(TouchLayoutSection, key);
	}
	for (const char* key : { "Anchor", "InsetX", "InsetY", "Diameter" })
	{
		ini.Remove("TouchLayout.medicineBtn", key);
	}
	for (std::size_t index = 0; index < settings.overrides.size(); ++index)
	{
		const std::string section = std::string(TouchLayoutSection) + "."
			+ TouchLayout::controlName(static_cast<TouchLayout::Control>(index));
		if (const auto& placement = settings.overrides[index])
		{
			ini.Set(section, "Anchor", placement->anchor == TouchLayout::Anchor::BottomLeft ? "BottomLeft" : "BottomRight");
			ini.SetInteger(section, "InsetX", placement->insetX);
			ini.SetInteger(section, "InsetY", placement->insetY);
			ini.SetInteger(section, "Diameter", placement->diameter);
		}
		else
		{
			for (const char* key : { "Anchor", "InsetX", "InsetY", "Diameter" })
			{
				ini.Remove(section, key);
			}
		}
	}
}

bool writeConfig(INIReader& ini)
{
	std::string configText = ini.saveToString();
	if (!File::writeSharedApplicationFile(CONFIG_INI, configText.data(),
		static_cast<int>(configText.size())))
	{
		GameLog::write("Can not save shared application config %s\n", CONFIG_INI);
		return false;
	}
	return true;
}
}

FullScreenMode Config::fullScreenMode = FullScreenMode::window;
FullScreenSolutionMode Config::fullScreenSolutionMode = FullScreenSolutionMode::original;
bool Config::playerAlpha = true;
#ifdef __ANDROID__
bool Config::loadAsync = false;
#else
bool Config::loadAsync = true;
#endif
bool Config::externalResourcesEnabled = false;
bool Config::automaticUpdateCheckEnabled = true;
#if defined(__ANDROID__)
bool Config::closeAndroidProcessOnExit = false;
#endif
bool Config::useQingyuUi = false;
bool Config::automaticSaveEnabled = false;
Config::TouchMoveMode Config::touchMoveMode = Config::TouchMoveMode::Automatic;
TouchLayout::Settings Config::touchLayout;
GameInput::InputBindingResolver Config::gamepadBindings;
bool Config::showVirtualButtons = DefaultShowVirtualButtons;
int Config::worldZoomPercent = 100;
bool Config::messagesAvoidDialogs = true;
bool Config::showCombatStance = true;
bool Config::showEnemyButtonsInCombat = false;
bool Config::hideNpcQuickSelectDigits = false;
bool Config::ignoreRunDisabled = false;
bool Config::ignoreJumpDisabled = false;
int Config::experienceMultiplier = 2;
int Config::partyDamageReductionPercent = 20;
bool Config::evadeAttachedNegativeEffects = true;
std::string Config::fontId = "default";
int Config::windowWidth = DEFAULT_WINDOW_WIDTH;
int Config::windowHeight = DEFAULT_WINDOW_HEIGHT;
float Config::gameSpeed = SPEED_TIME_DEFAULT;
int Config::display = 0;

Config::Config()
{
}

Config::~Config()
{
}

void Config::load()
{
	GameLog::write("load config \n");
	std::unique_ptr<char[]> configData;
	int configLength = 0;
	File::readSharedApplicationFile(CONFIG_INI, configData, configLength);
	INIReader ini(configData);
	gamepadBindings = loadGamepadBindings(ini);
#ifdef __MOBILE__
    fullScreenMode = FullScreenMode::fullScreen;
    fullScreenSolutionMode = FullScreenSolutionMode::adjust;
    windowWidth = MOBILE_DEFAULT_WINDOW_WIDTH;
    windowHeight = MOBILE_DEFAULT_WINDOW_HEIGHT;
#else
	long fullScreenModeValue = ini.GetInteger("game", "fullscreenmode", (int)fullScreenMode);
	if (fullScreenModeValue >= (int)FullScreenMode::window &&
		fullScreenModeValue <= (int)FullScreenMode::fullScreen)
	{
		fullScreenMode = (FullScreenMode)fullScreenModeValue;
	}
	long fullScreenSolutionModeValue = ini.GetInteger("game", "fullscreensolutionmode",
		(int)fullScreenSolutionMode);
	if (fullScreenSolutionModeValue >= (int)FullScreenSolutionMode::original &&
		fullScreenSolutionModeValue <= (int)FullScreenSolutionMode::forceToUseSetting)
	{
		fullScreenSolutionMode = (FullScreenSolutionMode)fullScreenSolutionModeValue;
	}
    windowWidth = ini.GetInteger("game", "windowwidth", windowWidth);
    windowHeight = ini.GetInteger("game", "windowheight", windowHeight);
	display = ini.GetInteger("game", "display", display);
#endif
	LogicalResolutionPolicy::constrain(windowWidth, windowHeight);
	playerAlpha = ini.GetBoolean("game", "playeralpha", playerAlpha);
	loadAsync = ini.GetBoolean("game", "loadAsync", loadAsync);
	externalResourcesEnabled = ini.GetBoolean("game", "externalresources", externalResourcesEnabled);
	automaticUpdateCheckEnabled = ini.GetBoolean("game", "automaticupdatecheck", true);
#if defined(__ANDROID__)
	closeAndroidProcessOnExit = ini.GetBoolean("game", "closeandroidprocessonexit", false);
#endif
	useQingyuUi = ini.GetBoolean("game", "qingyuui", false);
	automaticSaveEnabled = ini.GetBoolean("game", "automaticsave", false);
	const std::string pointMove = ini.Get("game", "touchmovemode", "automatic");
	touchMoveMode = pointMove == "walk" ? TouchMoveMode::Walk
		: pointMove == "run" ? TouchMoveMode::Run : TouchMoveMode::Automatic;
	const long zoom = ini.GetInteger("game", "WorldZoomPercent", 100);
	worldZoomPercent = zoom == 125 || zoom == 150 ? static_cast<int>(zoom) : 100;
	messagesAvoidDialogs = ini.GetBoolean("game", "messagesavoiddialogs", true);
	touchLayout = loadTouchLayout(ini);
	showVirtualButtons = ini.GetBoolean("game", "showvirtualbuttons", DefaultShowVirtualButtons);
	showCombatStance = ini.GetBoolean("game", "showcombatstance", true);
	showEnemyButtonsInCombat = ini.GetBoolean("game", "showenemybuttonsincombat", false);
	hideNpcQuickSelectDigits = ini.GetBoolean("game", "hidenpcquickselectdigits", false);
	ignoreRunDisabled = ini.GetBoolean("game", "ignorerundisabled", false);
	ignoreJumpDisabled = ini.GetBoolean("game", "ignorejumpdisabled", false);
	const std::string multiplier = ini.Get("game", "experiencemultiplier", "2");
	experienceMultiplier = multiplier == "1" ? 1 : multiplier == "3" ? 3 : 2;
	const long reduction = ini.GetInteger("game", "PartyDamageReductionPercent", 20);
	partyDamageReductionPercent = reduction >= 0 && reduction <= 50 && reduction % 10 == 0
		? static_cast<int>(reduction) : 20;
	evadeAttachedNegativeEffects = ini.GetBoolean("game", "EvadeAttachedNegativeEffects", true);
	fontId = ini.Get("game", "font", "default");

	auto speed = ini.GetInteger("game", "speed", convSpeedToInt(SPEED_TIME_DEFAULT));
	gameSpeed = convSpeedTofloat(speed);

	// Keep zero as the effective volume for older clients. Remember each channel separately.
	const auto unmutedVolume = [&](const char* key)
	{
		const long percent = ini.GetInteger("game", key, 100);
		return percent > 0 && percent <= 100 ? percent / 100.0f : 1.0f;
	};
	unmutedMusicVolume = unmutedVolume("musicvolumebeforemute");
	unmutedSoundVolume = unmutedVolume("soundvolumebeforemute");
	setMusicVolume(std::clamp(ini.GetInteger("game", "musicvolume", 100), 0L, 100L) / 100.0f);
	setSoundVolume(std::clamp(ini.GetInteger("game", "soundvolume", 100), 0L, 100L) / 100.0f);
}

void Config::migrateTouchLayout(const Rect& safeArea, const Rect& window)
{
	if (touchLayout.placementFormat == TouchLayout::PlacementFormat::Pixels)
	{
		return;
	}
	TouchLayout::rebaseLegacyPlacements(touchLayout, safeArea, window);
	if (touchLayout.placementFormat != TouchLayout::PlacementFormat::Pixels)
	{
		return;
	}

	// Only rewrite the layout. Other preferences may still be initializing.
	std::unique_ptr<char[]> configData;
	int configLength = 0;
	if (!File::readSharedApplicationFile(CONFIG_INI, configData, configLength))
	{
		GameLog::write("Can not read shared application config for touch layout migration\n");
		return;
	}
	INIReader ini(configData);
	saveTouchLayout(ini, touchLayout);
	writeConfig(ini);
}

bool Config::saveGamepadBindings(const GameInput::InputBindingResolver& bindings)
{
	std::unique_ptr<char[]> data;
	int length = 0;
	File::readSharedApplicationFile(CONFIG_INI, data, length);
	INIReader ini(data);
	ini.SetInteger(GamepadSection, "Version", 1);
	ini.SetBoolean(GamepadSection, "SwapConfirmCancel", bindings.swappedConfirm());
	for (const auto& entry : GameInput::InputBindingResolver::editable)
	{
		const auto* slot = bindings.entryFor(bindings.slotFor(entry.action));
		ini.Set(GamepadSection, entry.name, slot->defaultKey);
	}
	if (!writeConfig(ini)) return false;
	gamepadBindings = bindings;
	return true;
}

bool Config::save()
{
	LogicalResolutionPolicy::constrain(windowWidth, windowHeight);
	std::unique_ptr<char[]> configData;
	int configLength = 0;
	File::readSharedApplicationFile(CONFIG_INI, configData, configLength);
	INIReader ini(configData);
	ini.SetInteger("game", "fullscreenmode", (int)fullScreenMode);
    ini.SetInteger("game", "fullscreensolutionmode", (int)fullScreenSolutionMode);
	ini.SetBoolean("game", "loadAsync", loadAsync);
	ini.SetBoolean("game", "playeralpha", playerAlpha);
	ini.SetBoolean("game", "externalresources", externalResourcesEnabled);
	ini.SetBoolean("game", "automaticupdatecheck", automaticUpdateCheckEnabled);
#if defined(__ANDROID__)
	ini.SetBoolean("game", "closeandroidprocessonexit", closeAndroidProcessOnExit);
#endif
	ini.SetBoolean("game", "qingyuui", useQingyuUi);
	ini.SetBoolean("game", "automaticsave", automaticSaveEnabled);
	ini.Set("game", "touchmovemode", touchMoveMode == TouchMoveMode::Walk ? "walk"
		: touchMoveMode == TouchMoveMode::Run ? "run" : "automatic");
	ini.SetInteger("game", "WorldZoomPercent", worldZoomPercent);
	ini.SetBoolean("game", "messagesavoiddialogs", messagesAvoidDialogs);
	saveTouchLayout(ini, touchLayout);
	ini.SetBoolean("game", "showvirtualbuttons", showVirtualButtons);
	ini.SetBoolean("game", "showcombatstance", showCombatStance);
	ini.SetBoolean("game", "showenemybuttonsincombat", showEnemyButtonsInCombat);
	ini.SetBoolean("game", "hidenpcquickselectdigits", hideNpcQuickSelectDigits);
	ini.SetBoolean("game", "ignorerundisabled", ignoreRunDisabled);
	ini.SetBoolean("game", "ignorejumpdisabled", ignoreJumpDisabled);
	if (experienceMultiplier < 1 || experienceMultiplier > 3)
	{
		experienceMultiplier = 2;
	}
	ini.SetInteger("game", "experiencemultiplier", experienceMultiplier);
	ini.SetInteger("game", "PartyDamageReductionPercent", partyDamageReductionPercent);
	ini.SetBoolean("game", "EvadeAttachedNegativeEffects", evadeAttachedNegativeEffects);
	ini.Set("game", "font", fontId);
	float musicVolume = Engine::getInstance()->getBGMVolume();
	float soundVolume = Engine::getInstance()->getSoundVolume();
	//ini.SetReal("game", "speed", gameSpeed);
	ini.SetInteger("game", "speed", convSpeedToInt(gameSpeed));
	if (musicVolume < 0.0f)
	{
		musicVolume = 0.0f;
	}
	else if (musicVolume > 1.0f)
	{
		musicVolume = 1.0f;
	}
	if (soundVolume < 0.0f)
	{
		soundVolume = 0.0f;
	}
	else if (soundVolume > 1.0f)
	{
		soundVolume = 1.0f;
	}
	ini.SetInteger("game", "musicvolume", std::lround(musicVolume * 100.0f));
	ini.SetInteger("game", "soundvolume", std::lround(soundVolume * 100.0f));
	ini.SetInteger("game", "musicvolumebeforemute", std::lround(unmutedMusicVolume * 100.0f));
	ini.SetInteger("game", "soundvolumebeforemute", std::lround(unmutedSoundVolume * 100.0f));
	ini.SetInteger("game", "windowwidth", windowWidth);
	ini.SetInteger("game", "windowheight", windowHeight);
	ini.SetInteger("game", "display", display);
	return writeConfig(ini);
}

float Config::getMusicVolume()
{
	return Engine::getInstance()->getBGMVolume();
}

float Config::getSoundVolume()
{
	return Engine::getInstance()->getSoundVolume();
}

float Config::setMusicVolume(float volume)
{
	if (volume > 0.0f) unmutedMusicVolume = volume;
	Engine::getInstance()->setBGMVolume(volume);
	return getMusicVolume();
}

float Config::setSoundVolume(float volume)
{
	if (volume > 0.0f) unmutedSoundVolume = volume;
	Engine::getInstance()->setSoundVolume(volume);
	return getSoundVolume();
}

void Config::setMusicMuted(bool muted)
{
	setMusicVolume(muted ? 0.0f : unmutedMusicVolume);
}

void Config::setSoundMuted(bool muted)
{
	setSoundVolume(muted ? 0.0f : unmutedSoundVolume);
}

void Config::getWindowSize(int& w, int& h)
{
	LogicalResolutionPolicy::constrain(windowWidth, windowHeight);
	w = windowWidth;
	h = windowHeight;
}

void Config::setDefaultWindowSize(int w, int h)
{
	windowWidth = LogicalResolutionPolicy::constrainWidth(w);
	windowHeight = LogicalResolutionPolicy::constrainHeight(h);
}

void Config::setDesktopDisplaySettings(
	const DesktopDisplaySettings& settings)
{
	display = settings.displayIndex < 0 ? 0 : settings.displayIndex;
	windowWidth = LogicalResolutionPolicy::constrainWidth(settings.width);
	windowHeight = LogicalResolutionPolicy::constrainHeight(settings.height);
	fullScreenMode = settings.fullScreenMode;
	fullScreenSolutionMode = settings.fullScreenSolutionMode;
}

float Config::getGameSpeed()
{
	return gameSpeed;
}

float Config::setGameSpeed(float speed)
{
	if (speed <= SPEED_TIME_MIN)
	{
		gameSpeed = SPEED_TIME_MIN;
	}
	else if(speed >= SPEED_TIME_MAX)
	{
		gameSpeed = SPEED_TIME_MAX;
	}
	else
	{
		gameSpeed = speed;
	}
	return gameSpeed;
}

float Config::convSpeedTofloat(int speed)
{
	return GameSpeedMapping::fromPosition(speed, 0, 100);
}

int Config::convSpeedToInt(float speed)
{
	return GameSpeedMapping::toPosition(speed, 0, 100);
}
