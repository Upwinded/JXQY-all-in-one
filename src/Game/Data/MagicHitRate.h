#pragma once

#include <algorithm>
#include <limits>

enum class OrdinaryMagicDamageRules
{
	Shared,
	Sword2,
	MoonShadow,
	NewSword
};

inline bool usesLevelBasedMagicDamageRules(OrdinaryMagicDamageRules rules)
{
	return rules == OrdinaryMagicDamageRules::MoonShadow || rules == OrdinaryMagicDamageRules::NewSword;
}

inline int magicPoisonDamagePerTick(OrdinaryMagicDamageRules rules, int targetLevel)
{
	if (rules == OrdinaryMagicDamageRules::NewSword)
	{
		return targetLevel < 16 ? 3 : 5;
	}
	return 10;
}

inline bool isSword2MagicDamageEvaded(int attackerEvade, int targetEvade, int roll)
{
	return roll <= static_cast<long long>(targetEvade) - attackerEvade;
}

inline bool isSword2MagicHurtRoll(int targetEvade, int roll)
{
	return roll >= static_cast<long long>(targetEvade) + 50;
}

inline bool isSword2MagicStatusHit(int targetEvade, int magicLevel, int roll)
{
	return roll > static_cast<long long>(targetEvade) - 10LL * magicLevel;
}

inline bool isMoonShadowAndNewSwordMagicDamageHit(
	int attackerEvade, int attackerLevel, int targetEvade, int targetLevel, int roll)
{
	const long long evadeDifference = static_cast<long long>(attackerEvade) - targetEvade;
	const long long levels = static_cast<long long>(attackerLevel) + targetLevel;
	return roll < std::max(30LL, 60 + 2 * evadeDifference - levels / 5);
}

inline int moonShadowAndNewSwordHurtRollMaximum(int targetEvade)
{
	return static_cast<int>(std::clamp(static_cast<long long>(targetEvade) + 50,
		0LL, static_cast<long long>(std::numeric_limits<int>::max())));
}

inline bool isMoonShadowAndNewSwordMagicHurtRoll(int evadeRoll, int chanceRoll)
{
	return evadeRoll <= chanceRoll;
}

// Damage evasion stays within 5..70 percent on the shared ratio curve.
inline int calculateMagicDamageHitPercent(int attackerEvade, int targetEvade)
{
	attackerEvade = std::max(attackerEvade, 0);
	targetEvade = std::max(targetEvade, 0);
	float hitRatio = 0.1f;
	if (targetEvade >= attackerEvade)
	{
		// Equal zero evades use the equal-evade rate without dividing by zero.
		hitRatio += targetEvade > 0
			? static_cast<float>(attackerEvade) / static_cast<float>(targetEvade) * 0.5f
			: 0.5f;
	}
	else
	{
		const float advantage = (static_cast<float>(attackerEvade)
			- static_cast<float>(targetEvade)) / 100.0f;
		hitRatio += 0.5f + std::min(advantage, 1.0f) * 0.4f;
	}
	return std::clamp(static_cast<int>(hitRatio * 100.0f), 30, 95);
}

inline bool isMagicDamageHit(int attackerEvade, int targetEvade, int rollInclusive0To99)
{
	return rollInclusive0To99 < calculateMagicDamageHitPercent(attackerEvade, targetEvade);
}

inline int calculateMagicAbnormalStateHitPercent(int attackerEvade, int targetEvade)
{
	return calculateMagicDamageHitPercent(attackerEvade, targetEvade) - 10;
}

inline bool isMagicAbnormalStateHit(int attackerEvade, int targetEvade, int rollInclusive0To99)
{
	return rollInclusive0To99 < calculateMagicAbnormalStateHitPercent(attackerEvade, targetEvade);
}

inline bool shouldBeginHurtActionAfterMagicDamage(
	int rollInclusive0To3,
	bool handledSpecialEffect,
	bool immobilized,
	bool petrified)
{
	return rollInclusive0To3 == 0
		&& !handledSpecialEffect
		&& !immobilized
		&& !petrified;
}
