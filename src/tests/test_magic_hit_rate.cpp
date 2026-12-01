#include "../Game/Data/MagicHitRate.h"

#include <iostream>
#include <limits>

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
}

int main()
{
	bool ok = true;

	struct RatioCase
	{
		int attackerEvade;
		int targetEvade;
		int expectedHits;
	};
	for (const auto& sample : {
		RatioCase{100, 100, 60}, RatioCase{83, 183, 32},
		RatioCase{121, 225, 36}, RatioCase{9, 121, 30},
		RatioCase{100, 300, 30}, RatioCase{100, 500, 30},
		RatioCase{121, 9, 95}, RatioCase{0, 100, 30},
		RatioCase{0, 0, 60}, RatioCase{50, 0, 80},
		RatioCase{-10, 100, 30},
		RatioCase{std::numeric_limits<int>::max(), 1, 95},
		RatioCase{std::numeric_limits<int>::min(), std::numeric_limits<int>::max(), 30}})
	{
		int hits = 0;
		int abnormalHits = 0;
		for (int roll = 0; roll < 100; ++roll)
		{
			const bool hit = isMagicDamageHit(sample.attackerEvade, sample.targetEvade, roll);
			const bool abnormalHit = isMagicAbnormalStateHit(sample.attackerEvade, sample.targetEvade, roll);
			hits += hit;
			abnormalHits += abnormalHit;
			ok = check(!abnormalHit || hit, "a shared miss roll cannot apply negative states") && ok;
		}
		ok = check(hits == sample.expectedHits && abnormalHits == sample.expectedHits - 10,
			"damage evasion is 5..70 percent and abnormal evasion is exactly ten points higher") && ok;
	}
	ok = check(isMagicDamageHit(0, 100, 29) && !isMagicDamageHit(0, 100, 30)
		&& isMagicAbnormalStateHit(0, 100, 19) && !isMagicAbnormalStateHit(0, 100, 20),
		"maximum evasion keeps exact 30 and 20 percent minimum hit rates") && ok;
	ok = check(isMagicDamageHit(100, 100, 59) && !isMagicDamageHit(100, 100, 60)
		&& isMagicAbnormalStateHit(100, 100, 49) && !isMagicAbnormalStateHit(100, 100, 50),
		"inclusive 0..99 rolls give exact 60 and 50 percent rates at equal evade") && ok;

	ok = check(shouldBeginHurtActionAfterMagicDamage(0, false, false, false),
		"one of four reference rolls begins the hurt action") && ok;
	ok = check(!shouldBeginHurtActionAfterMagicDamage(1, false, false, false)
		&& !shouldBeginHurtActionAfterMagicDamage(2, false, false, false)
		&& !shouldBeginHurtActionAfterMagicDamage(3, false, false, false),
		"the other three reference rolls keep the current action") && ok;
	ok = check(!shouldBeginHurtActionAfterMagicDamage(0, true, false, false),
		"special-effect reactions keep their dedicated action") && ok;
	ok = check(!shouldBeginHurtActionAfterMagicDamage(0, false, true, false),
		"immobilized targets do not enter the hurt action") && ok;
	ok = check(!shouldBeginHurtActionAfterMagicDamage(0, false, false, true),
		"petrified targets do not enter the hurt action") && ok;

	int sword2EqualEvade = 0;
	int sword2Hurt = 0;
	int sword2StatusHits = 0;
	for (int roll = 0; roll < 100; ++roll)
	{
		sword2EqualEvade += isSword2MagicDamageEvaded(100, 100, roll);
		sword2Hurt += isSword2MagicHurtRoll(25, roll);
		sword2StatusHits += isSword2MagicStatusHit(100, 5, roll);
		ok = check(!isSword2MagicDamageEvaded(101, 100, roll)
			&& isSword2MagicDamageEvaded(0, 99, roll)
			&& !isSword2MagicHurtRoll(50, roll),
			"Sword2 compare uses both inclusive evade and hurt thresholds") && ok;
	}
	ok = check(sword2EqualEvade == 1 && sword2Hurt == 25,
		"Sword2 equal evade has one reduced roll and evade 25 has 25 hurt rolls") && ok;
	ok = check(sword2StatusHits == 49
		&& !isSword2MagicStatusHit(100, 5, 50) && isSword2MagicStatusHit(100, 5, 51)
		&& isSword2MagicStatusHit(9, 1, 0) && !isSword2MagicStatusHit(109, 1, 99),
		"Sword2 status roll must exceed target evade minus ten times the spell level") && ok;

	int wolfHits = 0;
	int heroHurt = 0;
	for (int roll = 0; roll <= 100; ++roll)
	{
		wolfHits += isMoonShadowAndNewSwordMagicDamageHit(171, 38, 167, 38, roll);
		for (int evadeRoll = 0; evadeRoll <= moonShadowAndNewSwordHurtRollMaximum(167); ++evadeRoll)
		{
			heroHurt += isMoonShadowAndNewSwordMagicHurtRoll(evadeRoll, roll);
		}
	}
	ok = check(wolfHits == 53 && heroHurt == 5151 && moonShadowAndNewSwordHurtRollMaximum(167) == 217,
		"the Dunhuang matchup has 53 hits per 101 rolls and 5151 hurt pairs per 22018 pairs") && ok;
	ok = check(isMoonShadowAndNewSwordMagicDamageHit(100, 50, 100, 50, 39)
		&& !isMoonShadowAndNewSwordMagicDamageHit(100, 50, 100, 50, 40)
		&& isMoonShadowAndNewSwordMagicDamageHit(0, 50, 100, 50, 29)
		&& !isMoonShadowAndNewSwordMagicDamageHit(0, 50, 100, 50, 30)
		&& isMoonShadowAndNewSwordMagicDamageHit(150, 50, 100, 50, 100),
		"original level-based hit threshold has a floor of 30 and can reach a guaranteed hit") && ok;
	ok = check(magicPoisonDamagePerTick(OrdinaryMagicDamageRules::MoonShadow, 15) == 10
		&& magicPoisonDamagePerTick(OrdinaryMagicDamageRules::NewSword, 15) == 3
		&& magicPoisonDamagePerTick(OrdinaryMagicDamageRules::NewSword, 16) == 5,
		"New Sword poison switches damage at the target's level 16") && ok;

	return ok ? 0 : 1;
}
