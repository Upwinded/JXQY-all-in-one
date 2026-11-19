#pragma once

#include "../../Resource/ResourceManifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <climits>

// StoredExperience uses the legacy level product for hostile battle NPCs with zero Exp.
inline constexpr float FallbackPracticeKillFraction = 0.2222f;
inline constexpr float FallbackUseKillFraction = 0.0333f;

inline bool usesLevelDifferenceExperience(DefeatedNpcExperienceMode mode)
{
	return mode == DefeatedNpcExperienceMode::MoonShadowLevelDifference ||
		mode == DefeatedNpcExperienceMode::NewSwordLevelDifference;
}

inline int calculateLevelDifferenceExperience(DefeatedNpcExperienceMode mode,
	int recipientLevel, int defeatedNpcLevel, int experienceBonus)
{
	// Indexed by recipient level minus defeated level, from -10 to +10.
	static constexpr std::array<float, 21> moonShadowRates = {
		300, 260, 215, 172, 142, 115, 90, 70, 50, 35, 25,
		17, 10, 6, 4, 3, 2, 1, 0.5f, 0.3f, 0.2f
	};
	static constexpr std::array<float, 21> newSwordRates = {
		300, 260, 215, 172, 142, 115, 90, 70, 50, 35, 25,
		17, 10, 4, 3, 2, 1, 0.8f, 0.5f, 0.3f, 0.2f
	};
	const bool newSword = mode == DefeatedNpcExperienceMode::NewSwordLevelDifference;
	const auto& rates = newSword ? newSwordRates : moonShadowRates;
	const auto difference = std::clamp(static_cast<long long>(recipientLevel) - defeatedNpcLevel, -10LL, 10LL);
	const auto levelFactor = [](int level)
	{
		return std::pow(1.125, std::max(1, level) - 1);
	};
	const double rate = rates[static_cast<std::size_t>(difference + 10)];
	const double base = std::max(1.0, std::floor(rate * levelFactor(recipientLevel)));
	double bonus = newSword ? 1.0 : 0.0;
	if (experienceBonus > 0 && (!newSword || experienceBonus < 200))
	{
		bonus = std::floor(experienceBonus * levelFactor(defeatedNpcLevel));
	}
	return static_cast<int>(std::min<double>(INT_MAX, base + bonus));
}

inline int calculateDefeatedNpcBaseExperience(
	const ResourceManifest& manifest,
	int recipientLevel,
	int defeatedNpcLevel,
	int defeatedNpcStoredExperience,
	int defeatedNpcExperienceBonus,
	bool defeatedNpcIsHostileBattleNpc = false,
	bool* usedLevelProductFallback = nullptr)
{
	if (usedLevelProductFallback != nullptr)
	{
		*usedLevelProductFallback = false;
	}
	const auto mode = manifest.resolvedDefeatedNpcExperienceMode();
	if (usesLevelDifferenceExperience(mode))
	{
		return calculateLevelDifferenceExperience(
			mode, recipientLevel, defeatedNpcLevel, defeatedNpcExperienceBonus);
	}
	if (mode == DefeatedNpcExperienceMode::StoredExperience)
	{
		if (defeatedNpcStoredExperience != 0 ||
			!defeatedNpcIsHostileBattleNpc)
		{
			return std::max(0, defeatedNpcStoredExperience);
		}
		if (usedLevelProductFallback != nullptr)
		{
			*usedLevelProductFallback = true;
		}
	}

	const long long levelProduct =
		static_cast<long long>(std::max(0, recipientLevel)) *
		static_cast<long long>(std::max(0, defeatedNpcLevel));
	const long long withBonus = levelProduct +
		static_cast<long long>(defeatedNpcExperienceBonus);
	constexpr long long MinimumLevelProductExperience = 4;
	return static_cast<int>(std::min<long long>(
		INT_MAX,
		std::max<long long>(MinimumLevelProductExperience, withBonus)));
}

inline double scaleAutomaticExperience(
	int baseExperience,
	double multiplier)
{
	if (baseExperience <= 0 || !std::isfinite(multiplier) || multiplier <= 0.0)
	{
		return 0.0;
	}
	return std::min(
		static_cast<double>(INT_MAX),
		static_cast<double>(baseExperience) * multiplier);
}

inline int roundAutomaticExperience(double scaledExperience)
{
	if (!std::isfinite(scaledExperience) || scaledExperience <= 0.0)
	{
		return 0;
	}
	return static_cast<int>(std::min<long long>(
		INT_MAX,
		std::llround(scaledExperience)));
}

inline int floorAutomaticExperience(
	double scaledExperience,
	double fraction)
{
	if (!std::isfinite(scaledExperience) || scaledExperience <= 0.0 ||
		!std::isfinite(fraction) || fraction <= 0.0)
	{
		return 0;
	}
	return static_cast<int>(std::min<double>(
		INT_MAX,
		std::floor(scaledExperience * fraction)));
}
