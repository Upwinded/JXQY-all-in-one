#include "Config.h"
#include "GameSpeedMapping.h"
#include "../../Engine/Engine.h"
#include "../../File/log.h"
#include "../../File/File.h"
#include "../../Engine/LogicalResolutionPolicy.h"

FullScreenMode Config::fullScreenMode = FullScreenMode::window;
FullScreenSolutionMode Config::fullScreenSolutionMode = FullScreenSolutionMode::original;
bool Config::playerAlpha = true;
#ifdef __ANDROID__
bool Config::loadAsync = false;
#else
bool Config::loadAsync = true;
#endif
bool Config::externalResourcesEnabled = false;
bool Config::useQingyuUi = false;
bool Config::automaticSaveEnabled = false;
Config::TouchMoveMode Config::touchMoveMode = Config::TouchMoveMode::Automatic;
bool Config::showCombatStance = true;
bool Config::showEnemyButtonsInCombat = false;
bool Config::ignoreRunDisabled = false;
bool Config::ignoreJumpDisabled = false;
int Config::experienceMultiplier = 2;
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
	useQingyuUi = ini.GetBoolean("game", "qingyuui", false);
	automaticSaveEnabled = ini.GetBoolean("game", "automaticsave", false);
	const std::string pointMove = ini.Get("game", "touchmovemode", "automatic");
	touchMoveMode = pointMove == "walk" ? TouchMoveMode::Walk
		: pointMove == "run" ? TouchMoveMode::Run : TouchMoveMode::Automatic;
	showCombatStance = ini.GetBoolean("game", "showcombatstance", true);
	showEnemyButtonsInCombat = ini.GetBoolean("game", "showenemybuttonsincombat", false);
	ignoreRunDisabled = ini.GetBoolean("game", "ignorerundisabled", false);
	ignoreJumpDisabled = ini.GetBoolean("game", "ignorejumpdisabled", false);
	const std::string multiplier = ini.Get("game", "experiencemultiplier", "2");
	experienceMultiplier = multiplier == "1" ? 1 : multiplier == "3" ? 3 : 2;
	fontId = ini.Get("game", "font", "default");

	auto speed = ini.GetInteger("game", "speed", convSpeedToInt(SPEED_TIME_DEFAULT));
	gameSpeed = convSpeedTofloat(speed);

	float musicVolume = ((float)ini.GetInteger("game", "musicvolume", 100)) / 100.0f;
	float soundVolume = ((float)ini.GetInteger("game", "soundvolume", 100)) / 100.0f;
	if (musicVolume < 0.0f)
	{
		musicVolume = 0.0f;
	}
	else if (musicVolume > 1.0f)
	{
		musicVolume = 1.0f;
	}
	Engine::getInstance()->setBGMVolume(musicVolume);
	if (soundVolume < 0.0f)
	{
		soundVolume = 0.0f;
	}
	else if (soundVolume > 1.0f)
	{
		soundVolume = 1.0f;
	}
	Engine::getInstance()->setSoundVolume(soundVolume);
}

void Config::save()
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
	ini.SetBoolean("game", "qingyuui", useQingyuUi);
	ini.SetBoolean("game", "automaticsave", automaticSaveEnabled);
	ini.Set("game", "touchmovemode", touchMoveMode == TouchMoveMode::Walk ? "walk"
		: touchMoveMode == TouchMoveMode::Run ? "run" : "automatic");
	ini.SetBoolean("game", "showcombatstance", showCombatStance);
	ini.SetBoolean("game", "showenemybuttonsincombat", showEnemyButtonsInCombat);
	ini.SetBoolean("game", "ignorerundisabled", ignoreRunDisabled);
	ini.SetBoolean("game", "ignorejumpdisabled", ignoreJumpDisabled);
	if (experienceMultiplier < 1 || experienceMultiplier > 3)
	{
		experienceMultiplier = 2;
	}
	ini.SetInteger("game", "experiencemultiplier", experienceMultiplier);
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
	ini.SetInteger("game", "musicvolume", (int)(musicVolume * 100));
	ini.SetInteger("game", "soundvolume", (int)(soundVolume * 100));
	ini.SetInteger("game", "windowwidth", windowWidth);
	ini.SetInteger("game", "windowheight", windowHeight);
	ini.SetInteger("game", "display", display);
	std::string configText = ini.saveToString();
	if (!File::writeSharedApplicationFile(CONFIG_INI, configText.data(),
		static_cast<int>(configText.size())))
	{
		GameLog::write("Can not save shared application config %s\n", CONFIG_INI);
	}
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
	Engine::getInstance()->setBGMVolume(volume);
	return getMusicVolume();
}

float Config::setSoundVolume(float volume)
{
	Engine::getInstance()->setSoundVolume(volume);
	return getSoundVolume();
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
