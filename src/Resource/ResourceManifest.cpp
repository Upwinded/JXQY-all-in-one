#include "ResourceManifest.h"
#include "ResourceIniReader.h"

#if !defined(JXQY_RESOURCE_MANIFEST_BUFFER_ONLY)
#include "../File/File.h"
#include "../File/log.h"
#endif

#include <set>
#include <cmath>
#include <climits>
#include <cstdlib>

namespace
{
std::string toLowerAscii(std::string value)
{
	for (char& ch : value)
	{
		if (ch >= 'A' && ch <= 'Z')
		{
			ch = static_cast<char>(ch + ('a' - 'A'));
		}
	}
	return value;
}

std::string trimAscii(std::string value)
{
	while (!value.empty() && (value.front() == ' ' || value.front() == '\t' ||
		value.front() == '\r' || value.front() == '\n'))
	{
		value.erase(value.begin());
	}
	while (!value.empty() && (value.back() == ' ' || value.back() == '\t' ||
		value.back() == '\r' || value.back() == '\n'))
	{
		value.pop_back();
	}
	return value;
}

bool hasIniKey(
	const ResourceIniReader& ini,
	const std::string& section,
	const std::string& key)
{
	return ini.hasKey(section, key);
}

bool tryParseFiniteNonNegativeDouble(
	const std::string& text,
	double& value)
{
	if (text.empty())
	{
		return false;
	}
	char* end = nullptr;
	const double parsed = std::strtod(text.c_str(), &end);
	if (end == text.c_str() || *end != '\0' ||
		!std::isfinite(parsed) || parsed < 0.0)
	{
		return false;
	}
	value = parsed;
	return true;
}

std::vector<std::string> splitCommaSeparated(
	const std::string& value)
{
	std::vector<std::string> result;
	std::size_t start = 0;
	while (start <= value.size())
	{
		const std::size_t separator = value.find(',', start);
		result.push_back(
			separator == std::string::npos
				? value.substr(start)
				: value.substr(start, separator - start));
		if (separator == std::string::npos)
		{
			break;
		}
		start = separator + 1;
	}
	return result;
}
}

#if !defined(JXQY_RESOURCE_MANIFEST_BUFFER_ONLY)
bool ResourceManifest::loadFromFile(const std::string& relativePath)
{
	std::unique_ptr<char[]> buffer;
	int len = File::readFile(relativePath, buffer);
	if (buffer == nullptr || len <= 0)
	{
		GameLog::write("ResourceManifest: can not open %s\n", relativePath.c_str());
		return false;
	}
	return loadFromBuffer(buffer.get(), len);
}
#endif

const char* defeatedNpcExperienceModeToString(DefeatedNpcExperienceMode mode)
{
	switch (mode)
	{
	case DefeatedNpcExperienceMode::StoredExperience: return "StoredExperience";
	case DefeatedNpcExperienceMode::LevelProductWithBonus: return "LevelProductWithBonus";
	case DefeatedNpcExperienceMode::MoonShadowLevelDifference: return "MoonShadowLevelDifference";
	case DefeatedNpcExperienceMode::NewSwordLevelDifference: return "NewSwordLevelDifference";
	}
	return "";
}

bool ResourceManifest::loadFromBuffer(const char* data, int len)
{
	if (data == nullptr || len <= 0)
	{
		return false;
	}

	const ResourceIniReader ini(
		data,
		static_cast<std::size_t>(len));

	id = ini.get("Game", "Id", id);
	name = ini.get("Game", "Name", name);
	installDirectory = trimAscii(ini.get("Game", "InstallDirectory", ""));
	author = trimAscii(ini.get("Game", "Author", author));
	releaseMetadata.displayVersion =
		trimAscii(ini.get("Game", "Version", ""));
	typeDefined = hasIniKey(ini, "Game", "Type");
	if (typeDefined)
	{
		type = static_cast<int>(
			ini.getInteger("Game", "Type", type));
	}
	useWav = ini.getBoolean("Game", "UseWav", useWav);

	defeatedNpcExperienceModeDefined = false;
	const std::string experienceMode = toLowerAscii(trimAscii(
		ini.get("Experience", "DefeatedNpcExperienceMode", "")));
	if (!experienceMode.empty())
	{
		for (const auto mode : { DefeatedNpcExperienceMode::StoredExperience,
			DefeatedNpcExperienceMode::LevelProductWithBonus,
			DefeatedNpcExperienceMode::MoonShadowLevelDifference,
			DefeatedNpcExperienceMode::NewSwordLevelDifference })
		{
			if (experienceMode == toLowerAscii(defeatedNpcExperienceModeToString(mode)))
			{
				defeatedNpcExperienceMode = mode;
				defeatedNpcExperienceModeDefined = true;
				break;
			}
		}
	}

	levelUpThresholdModeDefined =
		hasIniKey(ini, "Experience", "LevelUpThresholdMode");
	if (levelUpThresholdModeDefined)
	{
		const std::string mode = toLowerAscii(trimAscii(
			ini.get("Experience", "LevelUpThresholdMode", "")));
		if (mode == "greaterthanorequal")
		{
			levelUpThresholdMode =
				LevelUpThresholdMode::GreaterThanOrEqual;
		}
		else if (mode == "greaterthan")
		{
			levelUpThresholdMode = LevelUpThresholdMode::GreaterThan;
		}
		else
		{
			levelUpThresholdModeDefined = false;
		}
	}

	supportMagicExperienceMode.reset();
	const std::string supportExperienceMode = toLowerAscii(trimAscii(
		ini.get("Experience", "SupportMagicExperienceMode", "")));
	if (supportExperienceMode == "disabled")
	{
		supportMagicExperienceMode = SupportMagicExperienceMode::Disabled;
	}
	else if (supportExperienceMode == "oneffectend")
	{
		supportMagicExperienceMode = SupportMagicExperienceMode::OnEffectEnd;
	}
	else if (supportExperienceMode == "oncast")
	{
		supportMagicExperienceMode = SupportMagicExperienceMode::OnCast;
	}

	const long openingPlayer = ini.getInteger("OpeningGrowth", "PlayerIndex", -1);
	const long openingLevel = ini.getInteger("OpeningGrowth", "Level", 0);
	openingGrowthPlayerIndex = openingPlayer >= 0 && openingPlayer <= INT_MAX ? static_cast<int>(openingPlayer) : -1;
	openingGrowthLevel = openingLevel > 0 && openingLevel <= INT_MAX ? static_cast<int>(openingLevel) : 0;
	openingGrowthLevelFile = trimAscii(ini.get("OpeningGrowth", "LevelFile", ""));

	partnerFollowRadiusDefined =
		hasIniKey(ini, "Gameplay", "PartnerFollowRadius");
	if (partnerFollowRadiusDefined)
	{
		const long configuredRadius = ini.getInteger(
			"Gameplay", "PartnerFollowRadius", partnerFollowRadius);
		if (configuredRadius < 0 || configuredRadius > INT_MAX)
		{
			partnerFollowRadiusDefined = false;
		}
		else
		{
			partnerFollowRadius = static_cast<int>(configuredRadius);
		}
	}
	partnerFollowRunRadiusDefined =
		hasIniKey(ini, "Gameplay", "PartnerFollowRunRadius");
	if (partnerFollowRunRadiusDefined)
	{
		const long configuredRadius = ini.getInteger(
			"Gameplay", "PartnerFollowRunRadius", partnerFollowRunRadius);
		if (configuredRadius < 0 || configuredRadius > INT_MAX)
		{
			partnerFollowRunRadiusDefined = false;
		}
		else
		{
			partnerFollowRunRadius = static_cast<int>(configuredRadius);
		}
	}

	double configuredRunSpeed = 0.0;
	runSpeedPixelsPerSecond = tryParseFiniteNonNegativeDouble(
		trimAscii(ini.get("Gameplay", "RunSpeedPixelsPerSecond", "")), configuredRunSpeed)
		&& configuredRunSpeed <= INT_MAX && std::floor(configuredRunSpeed) == configuredRunSpeed
		? static_cast<int>(configuredRunSpeed) : 0;

	magicTimingMode = MagicTimingMode::FixedMilliseconds;
	magicTimingModeDefined = tryParseMagicTimingMode(
		ini.get("Combat", "MagicTimingMode", ""), magicTimingMode);

	combatDamageProfile.reset();
	const std::string damageProfile = toLowerAscii(trimAscii(ini.get("Combat", "DamageProfile", "")));
	if (damageProfile == "jxqy2") combatDamageProfile = OrdinaryMagicDamageRules::Sword2;
	else if (damageProfile == "yycs") combatDamageProfile = OrdinaryMagicDamageRules::MoonShadow;
	else if (damageProfile == "xjxqy") combatDamageProfile = OrdinaryMagicDamageRules::NewSword;
	else if (damageProfile == "shared") combatDamageProfile = OrdinaryMagicDamageRules::Shared;
	else if (toLowerAscii(id) == "xiaoxiangxing_1_022")
	{
		// Existing installations used a Sword2 content type for this Moon Shadow MOD.
		combatDamageProfile = OrdinaryMagicDamageRules::MoonShadow;
	}

	minimumMagicDamage = 10;
	minimumMagicDamageDefined =
		hasIniKey(ini, "Combat", "MinimumMagicDamage");
	if (minimumMagicDamageDefined)
	{
		const long configuredMinimum = ini.getInteger(
			"Combat", "MinimumMagicDamage", minimumMagicDamage);
		if (configuredMinimum < 0 || configuredMinimum > INT_MAX)
		{
			minimumMagicDamageDefined = false;
		}
		else
		{
			minimumMagicDamage = static_cast<int>(configuredMinimum);
		}
	}

	magicEffectCalculationModeDefined =
		hasIniKey(ini, "Combat", "MagicEffectCalculationMode");
	if (magicEffectCalculationModeDefined)
	{
		const std::string mode = toLowerAscii(trimAscii(
			ini.get("Combat", "MagicEffectCalculationMode", "")));
		if (mode == "replaceattack")
		{
			magicEffectCalculationMode =
				MagicEffectCalculationMode::ReplaceAttack;
		}
		else if (mode == "addtoattack")
		{
			magicEffectCalculationMode =
				MagicEffectCalculationMode::AddToAttack;
		}
		else
		{
			magicEffectCalculationModeDefined = false;
		}
	}

	invalidActionReleaseFrameRatioKeys.clear();
	const auto loadReleaseRatio = [&](const char* key, ActionReleaseFrameRatio fallback,
		ActionReleaseFrameRatio& ratio, bool& defined, std::string& sourceId)
	{
		ratio = fallback;
		defined = false;
		sourceId.clear();
		if (hasIniKey(ini, "Combat", key))
		{
			defined = tryParseActionReleaseFrameRatio(ini.get("Combat", key, ""), ratio);
			if (defined)
			{
				sourceId = id;
			}
			else
			{
				invalidActionReleaseFrameRatioKeys.emplace_back(key);
			}
		}
	};
	loadReleaseRatio("AttackReleaseFrameRatio", { 2, 3 }, attackReleaseFrameRatio,
		attackReleaseFrameRatioDefined, attackReleaseFrameRatioSourceId);
	loadReleaseRatio("SpecialAttackReleaseFrameRatio", { 1, 3 }, specialAttackReleaseFrameRatio,
		specialAttackReleaseFrameRatioDefined, specialAttackReleaseFrameRatioSourceId);
	loadReleaseRatio("MagicReleaseFrameRatio", { 4, 5 }, magicReleaseFrameRatio,
		magicReleaseFrameRatioDefined, magicReleaseFrameRatioSourceId);

	scriptPlayerName = trimAscii(ini.get("Script", "PlayerName", ""));
	moveScreenProfile = ScriptMoveScreenProfile::CSharp;
	const std::string cameraProfile = toLowerAscii(trimAscii(ini.get("Script", "MoveScreenProfile", "")));
	moveScreenProfileDefined = cameraProfile == "native" || cameraProfile == "csharp";
	if (cameraProfile == "native") moveScreenProfile = ScriptMoveScreenProfile::Native;

	npcActionProfileDefined =
		hasIniKey(ini, "Script", "NpcActionProfile");
	if (npcActionProfileDefined)
	{
		const std::string profile = toLowerAscii(trimAscii(
			ini.get("Script", "NpcActionProfile", "")));
		if (profile == "legacy")
		{
			npcActionProfile = ScriptNpcActionProfile::Legacy;
		}
		else if (profile == "yycs")
		{
			npcActionProfile = ScriptNpcActionProfile::Yycs;
		}
		else if (profile == "xjxqy")
		{
			npcActionProfile = ScriptNpcActionProfile::Xjxqy;
		}
		else
		{
			npcActionProfileDefined = false;
		}
	}

	npcRuntimeProfileDefined =
		hasIniKey(ini, "Script", "NpcRuntimeProfile");
	if (npcRuntimeProfileDefined)
	{
		const std::string profile = toLowerAscii(trimAscii(
			ini.get("Script", "NpcRuntimeProfile", "")));
		if (profile == "legacy")
		{
			npcRuntimeProfile = ScriptNpcRuntimeProfile::Legacy;
		}
		else if (profile == "trilogy")
		{
			npcRuntimeProfile = ScriptNpcRuntimeProfile::Trilogy;
		}
		else
		{
			npcRuntimeProfileDefined = false;
		}
	}

	specialActionModeDefined =
		hasIniKey(ini, "Script", "SpecialActionMode");
	if (specialActionModeDefined)
	{
		const std::string mode = toLowerAscii(trimAscii(
			ini.get("Script", "SpecialActionMode", "")));
		if (mode == "replace")
		{
			specialActionMode = ScriptSpecialActionMode::Replace;
		}
		else if (mode == "overlay")
		{
			specialActionMode = ScriptSpecialActionMode::Overlay;
		}
		else
		{
			specialActionModeDefined = false;
		}
	}

	addLifeModeDefined = hasIniKey(ini, "Script", "AddLifeMode");
	if (addLifeModeDefined)
	{
		const std::string mode = toLowerAscii(trimAscii(
			ini.get("Script", "AddLifeMode", "")));
		if (mode == "playerrules")
		{
			addLifeMode = ScriptAddLifeMode::PlayerRules;
		}
		else if (mode == "directclamp")
		{
			addLifeMode = ScriptAddLifeMode::DirectClamp;
		}
		else
		{
			addLifeModeDefined = false;
		}
	}

	levelUpMessageDefined = hasIniKey(ini, "LevelUp", "Message");
	levelUpMessage = ini.get(
		"LevelUp", "Message", "{name}的等级得到提升！");
	levelUpEffectMode = toLowerAscii(trimAscii(
		ini.get("LevelUp", "EffectMode", "Append"))) == "replace"
		? LevelUpEffectMode::Replace : LevelUpEffectMode::Append;
	levelUpEffectsResolved = false;
	levelUpMaleEffectCandidates.clear();
	levelUpFemaleEffectCandidates.clear();
	levelUpRandomEffects.clear();
	for (std::string effect : splitCommaSeparated(
		ini.get("LevelUp", "RandomEffects", "")))
	{
		effect = trimAscii(effect);
		if (!effect.empty())
		{
			levelUpRandomEffects.push_back(effect);
		}
	}
	levelUpMaleEffect = trimAscii(ini.get(
		"LevelUp", "MaleEffect", ""));
	levelUpFemaleEffect = trimAscii(ini.get(
		"LevelUp", "FemaleEffect", ""));

	dependencyId =
		ini.get("Resource", "DependencyId", dependencyId);
	resourceOnly = ini.getBoolean(
		"Resource", "ResourceOnly", false);
	textEncodingConverted = ini.getBoolean(
		"Resource", "TextEncodingConverted", false);

	uiBaseId = ini.get("UI", "BaseId", uiBaseId);
	uiProfile = ini.get("UI", "Profile", uiProfile);
	preferLocalUi =
		ini.getBoolean("UI", "PreferLocal", preferLocalUi);

	features.clear();
	for (const auto& featureName :
		ini.sectionKeys("Features"))
	{
		features[toLowerAscii(featureName)] =
			ini.getBoolean(
				"Features",
				featureName,
				false);
	}

	saveNamespace =
		ini.get("Save", "Namespace", saveNamespace);
	minimumCompatibleSaveResourceVersion = trimAscii(
		ini.get("Save", "MinimumCompatibleResourceVersion", "1.0.0"));

	releaseMetadata.releaseDate =
		trimAscii(ini.get("Release", "Date", ""));
	releaseMetadata.minimumEngineVersion =
		trimAscii(
			ini.get(
				"Release",
				"MinimumEngineVersion",
				""));
	releaseMetadata.coverPath =
		trimAscii(ini.get("Release", "Cover", ""));
	releaseMetadata.descriptionFilePath =
		trimAscii(
			ini.get(
				"Release",
				"DescriptionFile",
				""));
	releaseMetadata.installedArtifactCrc32 =
		trimAscii(
			ini.get(
				"Release",
				"InstalledArtifactCrc32",
				""));
	releaseMetadata.installedIncrementalArtifactCrc32 =
		trimAscii(
			ini.get(
				"Release",
				"InstalledIncrementalArtifactCrc32",
				""));
	releaseMetadata.installedIncrementalChainCrc32s =
		trimAscii(
			ini.get(
				"Release",
				"InstalledIncrementalChainCrc32s",
				""));

	std::string videos =
		ini.get("Startup", "Videos", "");
	startupVideos.clear();
	if (!videos.empty())
	{
		auto parts = splitCommaSeparated(videos);
		for (auto& part : parts)
		{
			// 去除首尾空白
			while (!part.empty() && (part.front() == ' ' || part.front() == '\t'))
			{
				part.erase(part.begin());
			}
			while (!part.empty() && (part.back() == ' ' || part.back() == '\t' || part.back() == '\r' || part.back() == '\n'))
			{
				part.pop_back();
			}
			if (!part.empty())
			{
				startupVideos.push_back(part);
			}
		}
	}

	titleMenu = ini.get("Title", "Menu", titleMenu);
	titleNewYearMenu =
		ini.get(
			"Title",
			"NewYearMenu",
			titleNewYearMenu);
	titleMusic = ini.get("Title", "Music", titleMusic);
	titleTeamVideo =
		ini.get(
			"Title",
			"TeamVideo",
			titleTeamVideo);
	teamInfoFile =
		ini.get("Team", "InfoFile", teamInfoFile);

	newGameScript =
		ini.get("NewGame", "Script", newGameScript);

	return true;
}

ResourceManifest ResourceManifest::createDefault(const std::string& root)
{
	ResourceManifest manifest;
	manifest.resourceRoot = root;
	manifest.id = "JXQY2";
	manifest.name = "Sword Heroes' Fate";
	manifest.author = "";
	manifest.releaseMetadata = {};
	manifest.type = 0;
	manifest.typeDefined = true;
	manifest.useWav = false;
	manifest.defeatedNpcExperienceMode =
		DefeatedNpcExperienceMode::StoredExperience;
	manifest.defeatedNpcExperienceModeDefined = false;
	manifest.levelUpThresholdMode =
		LevelUpThresholdMode::GreaterThanOrEqual;
	manifest.levelUpThresholdModeDefined = false;
	manifest.partnerFollowRadius = 1;
	manifest.partnerFollowRadiusDefined = false;
	manifest.partnerFollowRunRadius = 5;
	manifest.partnerFollowRunRadiusDefined = false;
	manifest.minimumMagicDamage = 10;
	manifest.minimumMagicDamageDefined = false;
	manifest.magicEffectCalculationMode =
		MagicEffectCalculationMode::ReplaceAttack;
	manifest.magicEffectCalculationModeDefined = false;
	manifest.npcActionProfile = ScriptNpcActionProfile::Legacy;
	manifest.npcActionProfileDefined = false;
	manifest.npcRuntimeProfile = ScriptNpcRuntimeProfile::Legacy;
	manifest.npcRuntimeProfileDefined = false;
	manifest.specialActionMode = ScriptSpecialActionMode::Replace;
	manifest.specialActionModeDefined = false;
	manifest.addLifeMode = ScriptAddLifeMode::PlayerRules;
	manifest.addLifeModeDefined = false;
	manifest.levelUpMessage = "{name}的等级得到提升！";
	manifest.levelUpRandomEffects.clear();
	manifest.levelUpMaleEffect = "";
	manifest.levelUpFemaleEffect = "";
	manifest.dependencyId = "";
	manifest.resourceOnly = false;
	manifest.textEncodingConverted = false;
	manifest.uiBaseId = "";
	manifest.uiProfile = "";
	manifest.preferLocalUi = true;
	manifest.features.clear();
	manifest.saveNamespace = "";
	manifest.startupVideos = { "logo.avi", "title.avi" };
	manifest.titleMenu = "ini\\ui\\title\\title.menu.ini";
	manifest.titleMusic = "ks64.mp3";
	manifest.titleTeamVideo = "team.avi";
	manifest.teamInfoFile = "";
	manifest.newGameScript = "newgame.txt";
	return manifest;
}

bool ResourceManifest::isValid() const
{
	return !trimAscii(id).empty();
}

std::vector<std::string> ResourceManifest::getLevelUpEffectCandidates(int sex) const
{
	if (levelUpEffectsResolved)
	{
		return sex == 2 ? levelUpFemaleEffectCandidates : levelUpMaleEffectCandidates;
	}
	const std::string& effect = sex == 2 ? levelUpFemaleEffect : levelUpMaleEffect;
	return effect.empty() ? levelUpRandomEffects : std::vector<std::string>{ effect };
}

bool ResourceManifest::isBaseGame() const
{
	return !resourceOnly && getDependencyIds().empty() &&
		typeDefined && type >= 0 && type <= 2;
}

bool ResourceManifest::isFeatureEnabled(const std::string& featureName, bool defaultValue) const
{
	auto feature = features.find(toLowerAscii(featureName));
	return feature != features.end() ? feature->second : defaultValue;
}

bool ResourceManifest::resolvedEquipmentSexRestriction() const
{
	return isFeatureEnabled("EquipmentSexRestriction", type == 2);
}

bool ResourceManifest::resolvedSharePartnerDrugEffects() const
{
	return isBaseGame() || isFeatureEnabled("SharePartnerDrugEffects");
}

std::vector<std::string> ResourceManifest::getDependencyIds() const
{
	std::vector<std::string> result;
	std::set<std::string> seenIds;
	for (std::string dependency :
		splitCommaSeparated(dependencyId))
	{
		dependency = trimAscii(dependency);
		if (dependency.empty())
		{
			continue;
		}
		if (seenIds.insert(toLowerAscii(dependency)).second)
		{
			result.push_back(dependency);
		}
	}
	return result;
}

DefeatedNpcExperienceMode
ResourceManifest::resolvedDefeatedNpcExperienceMode() const
{
	if (defeatedNpcExperienceModeDefined)
	{
		return defeatedNpcExperienceMode;
	}
	return type == 0
		? DefeatedNpcExperienceMode::StoredExperience
		: DefeatedNpcExperienceMode::LevelProductWithBonus;
}

LevelUpThresholdMode ResourceManifest::resolvedLevelUpThresholdMode() const
{
	if (levelUpThresholdModeDefined)
	{
		return levelUpThresholdMode;
	}
	return type == 1 || type == 2
		? LevelUpThresholdMode::GreaterThan
		: LevelUpThresholdMode::GreaterThanOrEqual;
}

SupportMagicExperienceMode ResourceManifest::resolvedSupportMagicExperienceMode() const
{
	return supportMagicExperienceMode.value_or(type == 2
		? SupportMagicExperienceMode::OnEffectEnd
		: SupportMagicExperienceMode::Disabled);
}

int ResourceManifest::resolvedPartnerFollowRadius() const
{
	if (partnerFollowRadiusDefined)
	{
		return partnerFollowRadius;
	}
	return type == 1 || type == 2 ? 2 : 1;
}

int ResourceManifest::resolvedPartnerFollowRunRadius() const
{
	return partnerFollowRunRadiusDefined ? partnerFollowRunRadius : 5;
}

int ResourceManifest::resolvedMinimumMagicDamage() const
{
	return minimumMagicDamageDefined ? minimumMagicDamage : 10;
}

OrdinaryMagicDamageRules ResourceManifest::resolvedCombatDamageProfile() const
{
	if (combatDamageProfile.has_value())
	{
		return *combatDamageProfile;
	}
	if (!typeDefined)
	{
		return OrdinaryMagicDamageRules::Shared;
	}
	switch (type)
	{
	case 0: return OrdinaryMagicDamageRules::Sword2;
	case 1: return OrdinaryMagicDamageRules::MoonShadow;
	case 2: return OrdinaryMagicDamageRules::NewSword;
	default: return OrdinaryMagicDamageRules::Shared;
	}
}

MagicEffectCalculationMode ResourceManifest::resolvedMagicEffectCalculationMode() const
{
	if (magicEffectCalculationModeDefined)
	{
		return magicEffectCalculationMode;
	}
	return resolvedCombatDamageProfile() == OrdinaryMagicDamageRules::NewSword
		? MagicEffectCalculationMode::AddToAttack : MagicEffectCalculationMode::ReplaceAttack;
}

ScriptNpcActionProfile ResourceManifest::resolvedNpcActionProfile() const
{
	if (npcActionProfileDefined)
	{
		return npcActionProfile;
	}
	if (type == 1)
	{
		return ScriptNpcActionProfile::Yycs;
	}
	if (type == 2)
	{
		return ScriptNpcActionProfile::Xjxqy;
	}
	return ScriptNpcActionProfile::Legacy;
}

ScriptNpcRuntimeProfile ResourceManifest::resolvedNpcRuntimeProfile() const
{
	if (npcRuntimeProfileDefined)
	{
		return npcRuntimeProfile;
	}
	return type == 1 || type == 2
		? ScriptNpcRuntimeProfile::Trilogy
		: ScriptNpcRuntimeProfile::Legacy;
}

ScriptSpecialActionMode ResourceManifest::resolvedSpecialActionMode() const
{
	if (specialActionModeDefined)
	{
		return specialActionMode;
	}
	return type == 1 || type == 2
		? ScriptSpecialActionMode::Overlay
		: ScriptSpecialActionMode::Replace;
}

ScriptAddLifeMode ResourceManifest::resolvedAddLifeMode() const
{
	if (addLifeModeDefined)
	{
		return addLifeMode;
	}
	return type == 1 || type == 2
		? ScriptAddLifeMode::DirectClamp
		: ScriptAddLifeMode::PlayerRules;
}
