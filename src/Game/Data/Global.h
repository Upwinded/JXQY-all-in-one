#pragma once

#include <string>
#include <map>
#include <vector>
#include "../GameTypes.h"
#include "../../File/INIReader.h"
#include "../../Resource/ResourceManifest.h"
#include "AttributePoints.h"
#include "MagicHitRate.h"
#include <array>

enum MapTime
{
	mtDay = 0,
	mtNight = 1,
	mtDusk = 2,
	mtDawn = 3,
};

struct GlobalData
{
	int state = gsNone;

	std::string mapName = "";
	std::string npcName = "";
	std::string objName = "";
	std::string bgmName = "";

	int characterIndex = -1;

	uint32_t asfStyle = 0xFFFFFF;
	uint32_t mpcStyle = 0xFFFFFF;
	uint32_t screenColor = 0xFFFFFF;

	uint32_t mainLum = 31;
	uint32_t fadeLum = 0;
	int mapTime = mtDay;

	std::string rainFile = "";
	bool waterEffect = false;
	bool snowShow = false;
	bool rainShow = false;

	bool NPCAI = true;
	bool PartnerCombat = true;
	bool canInput = true;
	bool saveDisabled = false;
	bool dropDisabled = false;
	bool scriptShowMapPos = false;

};

#define GAME_JXQY2 0
#define GAME_YYCS 1
#define GAME_XJXQY 2
#define GAME_CUSTOM 3

enum MenuResourceProfile
{
	mrpDefault = 0,
	mrpYycs = 1,
	mrpXjxqy = 2,
};

enum MapThumbnailLayoutProfile
{
	mtlpDefault = 0,
	mtlpYycs = 1,
	mtlpXjxqy = 2,
};

struct GameFeatureFlags
{
	bool qingyuUi = false;
	bool automaticSave = false;
	bool freezeVisualEffect = true;
	bool poisonVisualEffect = true;
	bool petrifyVisualEffect = true;
	bool nativeNpcAttackAtAnimationEnd = false;
	bool partnerCharacterSystem = false;
	bool allowFriendlyMagicTargets = true;
	bool sharePartnerHealingMagic = false;
	bool sharePartnerDrugEffects = false;
	bool equipmentSexRestriction = false;
	bool useThewWhenNormalRun = true;
	bool ignoreRunDisabled = false;
	bool lumAsBrightness = true;
	bool ambientLumOverlay = true;
	bool topButtonsLayout = false;
	bool extendedInventoryLayout = false;
	bool separateTalentSlots = false;
	bool magicLevelLimitFromDefinition = false;
	bool stateEquipIntegratedLayout = false;
	bool hideRightMenusWithIntegratedEquip = false;
	bool practiceMenuDisabled = false;
	bool magicButtonOpensIntegratedEquip = false;
	bool equipPlayerNameImages = false;
	bool characterPanelImages = false;
	bool partnerHeadMenu = false;
	bool largeMenuImages = false;
	bool rageSystem = false;
	bool rainSceneTint = false;
	int menuResourceProfile = mrpDefault;
	int mapThumbnailLayout = mtlpDefault;
};

struct GoodsListLayout
{
	int listType = 0;
	int storeBegin = 0;
	int storeEnd = GOODS_COUNT - 1;
	int bottomBegin = GOODS_COUNT;
	int bottomEnd = GOODS_COUNT + GOODS_TOOLBAR_COUNT - 1;
	int equipBegin = GOODS_COUNT + GOODS_TOOLBAR_COUNT;
	int equipEnd = GOODS_COUNT + GOODS_TOOLBAR_COUNT + GOODS_BODY_COUNT - 1;

	int storeCount() const;
	int bottomCount() const;
	int equipCount() const;
	int listLength() const;
	bool isStoreIndex(int index) const;
	bool isBottomIndex(int index) const;
	bool isEquipIndex(int index) const;
	int bottomIndex(int index) const;
	int equipIndex(int index) const;
	int bottomSlot(int index) const;
	int equipSlot(int index) const;
};

struct MagicListLayout
{
	int storeBegin = 0;
	int storeEnd = MAGIC_COUNT - 1;
	int bottomBegin = MAGIC_COUNT;
	int bottomEnd = MAGIC_COUNT + MAGIC_TOOLBAR_COUNT - 1;
	int practiceIndex = MAGIC_COUNT + MAGIC_TOOLBAR_COUNT;
	int hideStartIndex = 1000;
	int talentBegin = -1;
	int talentEnd = -1;

	int storeCount() const;
	int bottomCount() const;
	int listLength() const;
	bool isStoreIndex(int index) const;
	bool isBottomIndex(int index) const;
	bool isPracticeIndex(int index) const;
	int bottomIndex(int index) const;
	int bottomSlot(int index) const;
};

class Global
{
public:
	Global();
	virtual ~Global();

	bool useWav = false;
	int minimumMagicDamage = 10;
	MagicTimingMode magicTimingMode = MagicTimingMode::FixedMilliseconds;
	ActionReleaseFrameRatio attackReleaseFrameRatio{2, 3};
	ActionReleaseFrameRatio specialAttackReleaseFrameRatio{1, 3};
	ActionReleaseFrameRatio magicReleaseFrameRatio{4, 5};
	MagicEffectCalculationMode magicEffectCalculationMode =
		MagicEffectCalculationMode::ReplaceAttack;
	OrdinaryMagicDamageRules ordinaryMagicDamageRules = OrdinaryMagicDamageRules::Shared;
	int partnerFollowRadius = NPC_FOLLOW_RADIUS;
	int partnerFollowRunRadius = NPC_FOLLOW_RADIUS_RUN;
	int runSpeedPixelsPerSecond = 0;
	AttributePointRules attributePointRules;
	bool skillPointsEnabled = false;
	int skillPointLevelUpRatio = 0;
	int skillPointMaximum = 0;
	bool skillTreeEnabled = false;
	bool skillTreeUsesCharacterFiles = false;
	std::map<int, std::string> skillTreeFiles;
	LevelUpThresholdMode levelUpThresholdMode =
		LevelUpThresholdMode::GreaterThanOrEqual;
	SupportMagicExperienceMode supportMagicExperienceMode =
		SupportMagicExperienceMode::Disabled;
	ScriptMoveScreenProfile moveScreenProfile = ScriptMoveScreenProfile::CSharp;
	ScriptNpcActionProfile npcActionProfile =
		ScriptNpcActionProfile::Legacy;
	ScriptNpcRuntimeProfile npcRuntimeProfile =
		ScriptNpcRuntimeProfile::Legacy;
	ScriptSpecialActionMode specialActionMode =
		ScriptSpecialActionMode::Replace;
	ScriptAddLifeMode addLifeMode =
		ScriptAddLifeMode::PlayerRules;
	std::string scriptPlayerName;

	GameFeatureFlags feature;
	GoodsListLayout goodsLayout;
	MagicListLayout magicLayout;
	GlobalData data;

	// 覆盖顺序：通用默认值 -> UI.Profile 布局族 -> [Features] 显式开关。
	void applyResourceManifestFeatures(const ResourceManifest& manifest);
	void loadMagicDamageAffinities();
	int getMagicDamageAffinity(int magicBelong, int targetBelong) const;
	std::string resolveScriptCharacterName(const std::string& name) const;
	std::string resolveScriptText(const std::string& text) const;
	int getPartnerFollowRadius() const;
	int getPartnerFollowRunRadius() const;
	void loadUiSettings();
	bool setScreenColor(const std::string& value);
	bool load();
	bool save();

private:
	std::array<int, 14> magicConquerAffinities;
	std::array<int, 14> magicMatchAffinities;
};
