#include "../Game/Menu/Option.h"
#include "../Resource/ResourceManager.h"
#include "SpatialRuntimeFixture.h"
#include <SDL3_image/SDL_image.h>
#include <cstring>

namespace
{
bool require(bool passed, const std::string &message)
{
	if (!passed)
		std::cerr << "FAIL more settings: " << message << '\n';
	return passed;
}

bool activate(Option &option, const std::string &name)
{
	return option.focusManager.focusNode(name) && option.handleUIAction(UIAction::Confirm);
}

bool sameButtonPixels(const SDL_Surface &first, const SDL_Surface &second)
{
	if (first.w != second.w || first.h != second.h || first.format != second.format)
		return false;
	const auto rowBytes = static_cast<size_t>(first.w) * SDL_BYTESPERPIXEL(first.format);
	for (int row = 0; row < first.h; ++row)
	{
		const auto *firstRow = static_cast<const char *>(first.pixels) + row * first.pitch;
		const auto *secondRow = static_cast<const char *>(second.pixels) + row * second.pitch;
		if (std::memcmp(firstRow, secondRow, rowBytes) != 0)
			return false;
	}
	return true;
}

bool checkOriginalSettingsSkin(Option &entry, SDL_Renderer *renderer, Point viewport,
                               const std::filesystem::path &output, const std::string &key, bool captureStates)
{
	if (!require(entry.moreSettingsButton && entry.rtnBtn, key + " loads both settings buttons"))
		return false;
	auto &button = *entry.moreSettingsButton;
	const Rect &back = entry.rtnBtn->rect;
	const bool vertical = key == "XJXQY";
	const int gap = vertical ? back.y - button.rect.y - button.rect.h : back.x - button.rect.x - button.rect.w;
	const int expectedGap = vertical ? 22 : key == "YYCS" ? 29 : 24;
	bool ok = require(gap == expectedGap, key + " retains the space between settings buttons");
	ok = require(button.image[0] && !button.image[1] && button.image[2],
	             key + " loads the normal and pressed frames and uses the normal frame on hover") && ok;
	entry.visible = true;
	const SDL_Rect scene{0, 0, viewport.x, viewport.y};
	const SDL_Rect bounds{button.rect.x, button.rect.y, button.rect.w, button.rect.h};
	const std::string filename = key + (viewport.x == 1280 ? "" : "-" + std::to_string(viewport.x)) + "-original";
	const auto render = [&](const char *state)
	{
		Engine::getInstance()->renderClear(20, 26, 25, 255);
		entry.drawAll();
		if (captureStates || *state == '\0')
		{
			auto image = make_shared_surface(SDL_RenderReadPixels(renderer, &scene));
			ok = require(image && IMG_SavePNG(image.get(), (output / (filename + state + ".png")).u8string().c_str()),
			             key + " captures original settings entry " + state) && ok;
		}
		return make_shared_surface(SDL_RenderReadPixels(renderer, &bounds));
	};
	const auto normal = render("");
	button.touchingID = TOUCH_MOUSEID;
	const auto hovered = render("-hover");
	button.touchingDownID = TOUCH_MOUSEID;
	const auto pressed = render("-pressed");
	button.touchingID = button.touchingDownID = TOUCH_UNTOUCHEDID;
	button.setFocused(true);
	const auto focused = render("-focused");
	button.setFocused(false);
	ok = require(normal && hovered && sameButtonPixels(*normal, *hovered),
	             key + " shows the same button texture on hover") && ok;
	ok = require(normal && pressed && !sameButtonPixels(*normal, *pressed),
	             key + " visibly switches to the pressed frame") && ok;
	return require(normal && focused && !sameButtonPixels(*normal, *focused),
	               key + " gives the textured entry a visible controller focus") && ok;
}

class MoreSettingsProbe : public Option
{
public:
	using Option::Option;
	void resize(Point viewport)
	{
		SpatialCoverageTestAccess::exchangeLogicalSize(viewport);
		onWindowResize(viewport.x, viewport.y);
	}
};

bool checkMovementPermissions()
{
	bool ok = true;
	const bool previousRun = Config::ignoreRunDisabled;
	const bool previousJump = Config::ignoreJumpDisabled;
	for (const bool ignoreRun : {false, true})
	{
		for (const bool ignoreJump : {false, true})
		{
			Config::ignoreRunDisabled = ignoreRun;
			Config::ignoreJumpDisabled = ignoreJump;
			for (const bool jumping : {false, true})
			{
				SpatialRuntimeFixture::Scene scene(SpatialRuntimeFixture::Role::Player);
				scene.game.global.feature.ignoreRunDisabled = false;
				scene.game.scriptAPI.disableRun();
				scene.game.scriptAPI.disableJump();
				if (jumping)
				{
					scene.game.player->beginJump({11, 12});
					ok = require(scene.actor->isJumping() == ignoreJump,
					             "jump preference controls the actual jump action independently") && ok;
				}
				else
				{
					scene.game.player->beginRun({11, 12});
					ok = require(scene.actor->isRunning() == ignoreRun,
					             "run preference controls the actual run action independently") && ok;
				}
				ok = require(!scene.game.player->canRun && !scene.game.player->canJump,
				             "preferences leave original script permissions intact") && ok;
			}
		}
	}
	Config::ignoreRunDisabled = previousRun;
	Config::ignoreJumpDisabled = previousJump;
	return ok;
}
} // namespace

bool checkMoreSettingsController(Option &option)
{
	bool ok = require(option.isMoreSettings(), "full settings mode");
	const auto oldMode = Config::touchMoveMode;
	const bool oldStance = Config::showCombatStance;
	option.selectSettingsPage(1);
	for (int index = 0; index < 3; ++index)
	{
		const char *names[] = {"walkChoice", "runChoice", "automaticChoice"};
		ok = require(activate(option, names[index]) && static_cast<int>(Config::touchMoveMode) == index,
		             "movement choice applies through controller confirmation") &&
		     ok;
	}
	for (int attempt = 0; !option.getComponentByName("combatStanceButton")->visible && attempt < 12; ++attempt)
		ok = require(activate(option, "nextSettingsButton"), "next page reveals combat stance") && ok;
	ok = require(activate(option, "combatStanceButton") && Config::showCombatStance != oldStance,
	             "combat stance preference applies") &&
	     ok;
	ok = require(activate(option, "combatStanceButton") && Config::showCombatStance == oldStance,
	             "combat stance preference restores") &&
	     ok;
	const auto enemyButtons = option.getComponentByName<FlatTextButton>("combatEnemyTargetsButton");
	for (int attempt = 0; enemyButtons && !enemyButtons->visible && attempt < 12; ++attempt)
		ok = require(activate(option, "nextSettingsButton"), "next page reveals enemy buttons") && ok;
	const bool oldEnemyButtons = Config::showEnemyButtonsInCombat;
	ok = require(enemyButtons && activate(option, enemyButtons->name) && Config::showEnemyButtonsInCombat != oldEnemyButtons
	                 && Config::showCombatStance == oldStance, "enemy buttons toggle independently of combat stance") && ok;
	ok = require(enemyButtons && activate(option, enemyButtons->name) && Config::showEnemyButtonsInCombat == oldEnemyButtons,
	             "enemy buttons preference restores through the menu") && ok;
	const auto nameDigits = option.getComponentByName<FlatTextButton>("hideNpcQuickSelectDigitsButton");
	for (int attempt = 0; nameDigits && !nameDigits->visible && attempt < 12; ++attempt)
		ok = require(activate(option, "nextSettingsButton"), "next page reveals the quick-select name preference") && ok;
	const bool oldNameDigits = Config::hideNpcQuickSelectDigits;
	ok = require(nameDigits && activate(option, nameDigits->name) && Config::hideNpcQuickSelectDigits != oldNameDigits,
	             "NPC name digit filtering toggles through the menu") && ok;
	ok = require(nameDigits && activate(option, nameDigits->name) && Config::hideNpcQuickSelectDigits == oldNameDigits,
	             "NPC name digit filtering restores through the menu") && ok;
	for (const auto &name : {"ignoreRunDisabledButton", "ignoreJumpDisabledButton"})
	{
		auto button = option.getComponentByName<FlatTextButton>(name);
		for (int attempt = 0; button && !button->visible && attempt < 12; ++attempt)
		{
			ok = require(activate(option, "nextSettingsButton"), "next page reveals movement restrictions") && ok;
		}
		bool &preference = std::string(name) == "ignoreRunDisabledButton"
			? Config::ignoreRunDisabled : Config::ignoreJumpDisabled;
		const bool previous = preference;
		ok = require(button && activate(option, name) && preference != previous,
		             "movement restriction preference toggles through the real settings control") && ok;
		ok = require(button && activate(option, name) && preference == previous,
		             "movement restriction preference restores through the real settings control") && ok;
	}
	option.selectSettingsPage(0);
	const float volume = Config::getMusicVolume();
	ok = require(activate(option, "musicMuteButton") && (Config::getMusicVolume() == 0) == (volume > 0),
	             "music mute uses existing configuration") &&
	     ok;
	Config::setMusicVolume(volume);
	const auto zoom = option.getComponentByName<FlatTextButton>("worldZoomButton");
	for (int attempt = 0; zoom && !zoom->visible && attempt < 12; ++attempt)
	{
		ok = require(activate(option, "nextSettingsButton"), "next page reveals the world view setting") && ok;
	}
	const int oldZoom = Config::worldZoomPercent;
	Config::worldZoomPercent = 100;
	for (int expected : { 125, 150, 100 })
	{
		ok = require(zoom && activate(option, zoom->name) && Config::worldZoomPercent == expected,
			"world view cycles through the three supported presets") && ok;
	}
	Config::worldZoomPercent = oldZoom;
	option.selectSettingsPage(2);
	const int oldReduction = Config::partyDamageReductionPercent;
	const bool oldEvadeSync = Config::evadeAttachedNegativeEffects;
	auto reduction = option.getComponentByName<FlatTextButton>("partyDamageReductionButton");
	for (int attempt = 0; reduction && !reduction->visible && attempt < 12; ++attempt)
	{
		ok = require(activate(option, "nextSettingsButton"), "next page reveals party damage reduction") && ok;
	}
	Config::partyDamageReductionPercent = 0;
	for (int expected : { 10, 20, 30, 40, 50, 0 })
	{
		ok = require(reduction && activate(option, reduction->name) && Config::partyDamageReductionPercent == expected,
			"party damage reduction cycles through all six supported values") && ok;
	}
	auto evadeSync = option.getComponentByName<FlatTextButton>("evadeAttachedEffectsButton");
	for (int attempt = 0; evadeSync && !evadeSync->visible && attempt < 12; ++attempt)
	{
		ok = require(activate(option, "nextSettingsButton"), "next page reveals attached status evasion") && ok;
	}
	Config::evadeAttachedNegativeEffects = false;
	ok = require(evadeSync && activate(option, evadeSync->name) && Config::evadeAttachedNegativeEffects
			&& activate(option, evadeSync->name) && !Config::evadeAttachedNegativeEffects,
		"attached status evasion can be enabled and disabled through the real settings control") && ok;
	Config::partyDamageReductionPercent = oldReduction;
	Config::evadeAttachedNegativeEffects = oldEvadeSync;
	for (int attempt = 0; !option.cheatSettingsButton->visible && attempt < 12; ++attempt)
	{
		ok = require(activate(option, "nextSettingsButton"), "next page reveals additional rows") && ok;
	}

	ok = require(activate(option, "cheatSettingsButton") && option.focusManager.focusNode("cheat-mode"),
	             "cheat submenu opens from full settings") &&
	     ok;
	ok = require(option.handleUIAction(UIAction::Cancel) && option.getSettingsPage() == 2 &&
	                 option.focusManager.getFocusedNodeId() == "cheatSettingsButton",
	             "cheat submenu returns to the same row") &&
	     ok;
	Config::touchMoveMode = oldMode;
	Config::showCombatStance = oldStance;
	return ok;
}

bool runMoreSettingsRuntimeTests()
{
	SpatialRuntimeFixture::ResourceScope scope;
	if (!SDL_Init(0) || !TTF_Init())
		return false;
	const auto assets = std::filesystem::current_path() / "assets";
	const char *artifactDirectory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
	const auto output = artifactDirectory ? std::filesystem::u8path(artifactDirectory) / "more-settings"
	                                     : std::filesystem::current_path() / "output/more-settings-20261116";
	std::filesystem::create_directories(output);
	File::setAssetsCollectionRoot(assets.u8string());
	Engine::getInstance()->setFontName((assets / "engine/font/font.ttf").u8string());
	auto surface = make_shared_surface(SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_ARGB8888));
	auto *renderer = SDL_CreateSoftwareRenderer(surface.get());
	if (!renderer)
		return false;
	auto *previousRenderer = SpatialCoverageTestAccess::exchangeRenderer(renderer);
	const auto previousSize = SpatialCoverageTestAccess::exchangeLogicalSize({1280, 720});
	const bool previousReady = SpatialCoverageTestAccess::exchangeFrameReady(true);
	const auto oldMode = Config::touchMoveMode;
	const bool oldStance = Config::showCombatStance;
	const bool oldTheme = Config::useQingyuUi;
	const bool oldEnemyButtons = Config::showEnemyButtonsInCombat;
	const bool oldNameDigits = Config::hideNpcQuickSelectDigits;
	const bool oldIgnoreRun = Config::ignoreRunDisabled;
	const bool oldIgnoreJump = Config::ignoreJumpDisabled;
	const int oldZoom = Config::worldZoomPercent;
	const int oldReduction = Config::partyDamageReductionPercent;
	const bool oldEvadeSync = Config::evadeAttachedNegativeEffects;
	const auto oldTouchLayout = Config::touchLayout;
	const bool oldShowVirtualButtons = Config::showVirtualButtons;
	const float oldMusicVolume = Config::getMusicVolume();
	const float oldSoundVolume = Config::getSoundVolume();
	const auto attack = TouchLayout::index(TouchLayout::Control::Attack);
	const auto medicine = TouchLayout::index(TouchLayout::Control::Medicine1);
	const auto map = TouchLayout::index(TouchLayout::Control::Minimap);
	const auto interactions = TouchLayout::index(TouchLayout::Control::FastInteractions);
	Config::worldZoomPercent = 150;
	Config::partyDamageReductionPercent = 40;
	Config::evadeAttachedNegativeEffects = true;
	Config::touchLayout = {};
	Config::touchLayout.skillCount = 4;
	Config::touchLayout.skillSlots = { 1, 2, 4, 0, 3 };
	Config::touchLayout.medicineCount = 3;
	Config::touchLayout.overrides[attack] = TouchLayout::Placement{
		TouchLayout::Anchor::BottomRight, 133, 112, 96
	};
	Config::touchLayout.overrides[map] = TouchLayout::Placement{
		TouchLayout::Anchor::BottomRight, 165, 320, 68
	};
	Config::touchLayout.overrides[interactions] = TouchLayout::Placement{
		TouchLayout::Anchor::BottomRight, 340, 292, 535
	};
	Config::touchMoveMode = Config::TouchMoveMode::Walk;
	Config::showCombatStance = false;
	Config::showEnemyButtonsInCombat = true;
	Config::hideNpcQuickSelectDigits = true;
	Config::ignoreRunDisabled = true;
	Config::ignoreJumpDisabled = true;
	Config::setMusicVolume(0.53f);
	Config::setSoundVolume(0.59f);
	const bool preferencesSaved = Config::save();
	Config::touchMoveMode = Config::TouchMoveMode::Automatic;
	Config::showCombatStance = true;
	Config::showEnemyButtonsInCombat = false;
	Config::hideNpcQuickSelectDigits = false;
	Config::ignoreRunDisabled = false;
	Config::ignoreJumpDisabled = false;
	Config::worldZoomPercent = 100;
	Config::partyDamageReductionPercent = 0;
	Config::evadeAttachedNegativeEffects = false;
	Config::touchLayout = {};
	Config::setMusicVolume(0.0f);
	Config::setSoundVolume(0.0f);
	Config::load();
	bool ok = require(preferencesSaved, "write the shared preferences") &&
	          require(Config::getMusicVolume() == 0.53f && Config::getSoundVolume() == 0.59f,
	                  "music 53% and sound 59% keep their exact percentages after save and reload");
	Config::setMusicVolume(oldMusicVolume);
	Config::setSoundVolume(oldSoundVolume);
	ok = require(Config::touchMoveMode == Config::TouchMoveMode::Walk && !Config::showCombatStance,
	             "new preferences persist through existing config save and reload") && ok;
	ok = require(Config::showEnemyButtonsInCombat, "enemy button visibility persists across reload") && ok;
	ok = require(Config::hideNpcQuickSelectDigits, "NPC name digit filtering persists across reload") && ok;
	ok = require(Config::ignoreRunDisabled && Config::ignoreJumpDisabled,
	             "movement restriction preferences persist in the shared application configuration") && ok;
	ok = require(Config::partyDamageReductionPercent == 40 && Config::evadeAttachedNegativeEffects,
		"both combat preferences persist in the shared application configuration") && ok;
	const auto& touchLayout = Config::touchLayout;
	ok = require(Config::worldZoomPercent == 150 && touchLayout.skillCount == 4
			&& touchLayout.skillSlots == std::array<int, 5>{ 1, 2, 4, 0, 3 }
			&& touchLayout.medicineCount == 3
			&& touchLayout.overrides[attack] && touchLayout.overrides[attack]->anchor == TouchLayout::Anchor::BottomRight
			&& touchLayout.placementFormat == TouchLayout::PlacementFormat::Pixels
			&& touchLayout.overrides[attack]->insetX == 133 && touchLayout.overrides[attack]->insetY == 112
			&& touchLayout.overrides[attack]->diameter == 96
			&& touchLayout.overrides[map] && touchLayout.overrides[map]->insetY == 320
			&& touchLayout.overrides[interactions] && touchLayout.overrides[interactions]->diameter == 535,
		"world view and the complete touch layout round-trip through the shared configuration") && ok;
	Config::touchLayout.overrides[attack].reset();
	ok = require(Config::save(), "save restored touch positions") && ok;
	Config::load();
	ok = require(!Config::touchLayout.overrides[attack], "restoring touch positions clears a saved override") && ok;
	const std::string legacy = "[game]\n[TouchLayout]\nVersion=1\nPreset=Compact\n"
		"VisibleSkillSlots=2,3,5\nMedicineEnabled=1\nMedicineSlot=2\n"
		"[TouchLayout.attackBtn]\nAnchor=BottomRight\nInsetX=2660\nInsetY=2240\nDiameter=1920\n"
		"[TouchLayout.medicineBtn]\nAnchor=BottomLeft\nInsetX=2600\nInsetY=6300\nDiameter=1240\n";
	ok = require(File::writeSharedApplicationFile(CONFIG_INI, legacy.data(), static_cast<int>(legacy.size())),
		"write a legacy compact touch layout to migrate") && ok;
	Config::load();
	ok = require(Config::touchLayout.skillCount == 3 &&
			Config::touchLayout.skillSlots == std::array<int, 5>{ 1, 2, 4, 0, 3 } &&
			Config::touchLayout.medicineCount == 1 &&
			Config::touchLayout.overrides[attack] && !Config::touchLayout.overrides[medicine],
		"the legacy layout preserves skill slots and enables the first medicine button at its default position") && ok;
	std::string original = legacy;
	original.replace(original.find("Preset=Compact"), sizeof("Preset=Compact") - 1, "Preset=Original");
	ok = require(File::writeSharedApplicationFile(CONFIG_INI, original.data(), static_cast<int>(original.size())),
		"write a legacy original layout with an inactive compact setup") && ok;
	Config::load();
	ok = require(Config::touchLayout.skillCount == 5 && Config::touchLayout.medicineCount == 0 &&
			Config::touchLayout.overrides[attack] && !Config::touchLayout.overrides[medicine],
		"the original layout retains editable positions and keeps five skills and no medicines") && ok;
	Config::migrateTouchLayout({ 0, 0, 1100, 500 }, { 0, 0, 1100, 500 });
	Config::load();
	ok = require(touchLayout.placementFormat == TouchLayout::PlacementFormat::Pixels
			&& touchLayout.overrides[attack] && touchLayout.overrides[attack]->insetX == 133
			&& touchLayout.overrides[attack]->insetY == 112 && touchLayout.overrides[attack]->diameter == 96,
		"version 1 positions are saved as pixels as soon as the window exists") && ok;
	for (int version : { 2, 3 })
	{
		const std::string ratios = "[Other]\nMarker=keep\n[TouchLayout]\nVersion=" + std::to_string(version) +
			"\nMedicineCount=1\n[TouchLayout.medicineBtn1]\nAnchor=BottomRight\nInsetX=2000\nInsetY=3000\nDiameter=1200\n";
		ok = require(File::writeSharedApplicationFile(CONFIG_INI, ratios.data(), static_cast<int>(ratios.size())),
			"write a ratio-based medicine placement") && ok;
		Config::load();
		ok = require(Config::save(), "save before a game window exists") && ok;
		Config::load();
		ok = require(static_cast<int>(touchLayout.placementFormat) == version && touchLayout.overrides[medicine]
				&& touchLayout.overrides[medicine]->diameter == 1200,
			"an early settings save preserves the version and unconverted values") && ok;
		Config::migrateTouchLayout({ 20, 10, 1060, 450 }, { 0, 0, 1100, 500 });
		std::unique_ptr<char[]> migrated;
		int length = 0;
		ok = require(File::readSharedApplicationFile(CONFIG_INI, migrated, length),
			"read migrated layout without saving the preferences again") && ok;
		const INIReader written(migrated);
		ok = require(written.GetInteger("TouchLayout", "Version", 0) == 4
				&& written.GetInteger("TouchLayout.medicineBtn1", "InsetX", 0) == (version == 2 ? 110 : 100)
				&& written.GetInteger("TouchLayout.medicineBtn1", "InsetY", 0) == (version == 2 ? 175 : 150)
				&& written.GetInteger("TouchLayout.medicineBtn1", "Diameter", 0) == (version == 2 ? 54 : 60)
				&& written.Get("Other", "Marker", "") == "keep",
			"migration immediately writes pixels in the current format and preserves unrelated sections") && ok;
		Config::load();
		Config::migrateTouchLayout({ 0, 0, 1100, 825 }, { 0, 0, 1100, 825 });
		const auto& restored = touchLayout.overrides[medicine];
		ok = require(touchLayout.placementFormat == TouchLayout::PlacementFormat::Pixels && restored
				&& restored->anchor == TouchLayout::Anchor::BottomRight
				&& restored->insetX == (version == 2 ? 110 : 100)
				&& restored->insetY == (version == 2 ? 175 : 150)
				&& restored->diameter == (version == 2 ? 54 : 60),
			"saved version 4 survives reload at a different short side without a second conversion") && ok;
	}
	const std::string malformed = "[game]\nWorldZoomPercent=999\nPartyDamageReductionPercent=33\n"
		"EvadeAttachedNegativeEffects=invalid\n"
		"[TouchLayout]\nVersion=2\n"
		"SkillCount=3\nSkillSlots=2,2,5\nMedicineCount=2\nMedicineSlots=3,3\n"
		"[TouchLayout.attackBtn]\nAnchor=Other\nInsetX=30\nInsetY=40\nDiameter=50\n";
	ok = require(File::writeSharedApplicationFile(CONFIG_INI, malformed.data(), static_cast<int>(malformed.size())),
		"write invalid touch layout and world view preferences") && ok;
	Config::load();
	ok = require(Config::worldZoomPercent == 100 && Config::touchLayout.skillCount == 3
			&& Config::touchLayout.skillSlots == std::array<int, 5>{ 0, 1, 2, 3, 4 }
			&& Config::touchLayout.medicineCount == 2
			&& !Config::touchLayout.overrides[attack],
		"duplicate skill bindings default to distinct slots while valid button counts are retained") && ok;
	ok = require(Config::partyDamageReductionPercent == 20,
		"an unsupported damage reduction falls back to the twenty percent default") && ok;
	ok = require(Config::evadeAttachedNegativeEffects,
		"an invalid status evasion preference falls back to enabled") && ok;
	ok = require(Config::save(), "save the touch layout with fixed medicine slot bindings") && ok;
	std::unique_ptr<char[]> savedConfig;
	int savedConfigLength = 0;
	ok = require(File::readSharedApplicationFile(CONFIG_INI, savedConfig, savedConfigLength) &&
			!INIReader(savedConfig).HasKey("TouchLayout", "MedicineSlots"),
		"saving fixed medicine buttons clears an obsolete custom binding list") && ok;
	Config::evadeAttachedNegativeEffects = false;
	ok = require(Config::save(), "save an explicit choice to use independent status evasion") && ok;
	Config::evadeAttachedNegativeEffects = true;
	Config::load();
	ok = require(!Config::evadeAttachedNegativeEffects,
		"an explicit choice to disable status evasion persists across reload") && ok;
	ok = require(File::writeSharedApplicationFile(CONFIG_INI, "[game]\n", 7),
	             "write an older shared configuration without the new preferences") && ok;
	Config::partyDamageReductionPercent = 50;
	Config::evadeAttachedNegativeEffects = false;
	Config::load();
#if defined(__MOBILE__)
	ok = require(Config::showVirtualButtons, "older mobile configurations show virtual buttons by default") && ok;
#else
	ok = require(!Config::showVirtualButtons, "older desktop configurations hide virtual buttons by default") && ok;
#endif
	ok = require(!Config::ignoreRunDisabled && !Config::ignoreJumpDisabled,
	             "configuration without movement preferences respects both restrictions by default") && ok;
	ok = require(!Config::showEnemyButtonsInCombat, "older configurations hide combat enemy buttons by default") && ok;
	ok = require(!Config::hideNpcQuickSelectDigits, "older configurations keep digits in NPC quick-select names") && ok;
	ok = require(Config::worldZoomPercent == 100 && Config::touchLayout.skillCount == 5
			&& Config::touchLayout.medicineCount == 0,
		"older configurations use the original world view, five skills and no medicine buttons") && ok;
	ok = require(Config::partyDamageReductionPercent == 20 && Config::evadeAttachedNegativeEffects,
		"missing combat preferences default to twenty percent damage reduction and synchronized status evasion") && ok;
	ok = checkMovementPermissions() && ok;
	Config::touchMoveMode = Config::TouchMoveMode::Automatic;
	Config::showCombatStance = true;
	auto &resources = ResourceManager::instance();
	ok = require(resources.initialize(assets.u8string()), "initialize actual resources") && ok;
	for (const auto &key : {std::string("JXQY2"), std::string("XJXQY"), std::string("YYCS"), std::string("QINGYU")})
	{
		Config::useQingyuUi = key == "QINGYU";
		if (!resources.setActiveResourcePackById(key == "QINGYU" ? "YYCS" : key))
		{
			ok = false;
			continue;
		}
		File::setActiveSaveNamespace("more-settings-test-" + key);
		GameManager game;
		game.global.applyResourceManifestFeatures(resources.getActiveManifest());
		game.global.loadUiSettings();
		for (const Point viewport : {Point{1280, 720}, Point{1100, 500}, Point{1000, 500}, Point{800, 480},
				Point{640, 480}, Point{400, 360}, Point{320, 320}})
		{
			SpatialCoverageTestAccess::exchangeLogicalSize(viewport);
			{
				Option entry;
				ok = require(entry.isMoreSettings() == (key == "QINGYU"), key + " correct settings entry route") && ok;
				if (!entry.isMoreSettings())
				{
					ok = require(entry.moreSettingsButton && !entry.touchControlsButton && !entry.themeButton &&
					                 !entry.cheatSettingsButton && !entry.experienceMultiplierButton,
					             key + " original controls retained with one additional entry") &&
					     ok;
					if (viewport.x == 1280 || viewport.x == 640)
						ok = checkOriginalSettingsSkin(entry, renderer, viewport, output, key, artifactDirectory != nullptr) && ok;
				}
			}
			MoreSettingsProbe full(true);
			full.visible = true;
			if (viewport.x == 1280)
			{
				const bool previousTouchControls = game.controller->areTouchControlsVisible();
				const auto editor = full.getComponentByName("touchLayoutButton");
				const auto caption = full.getComponentByName("touchLayoutButtonCaption");
				if (key == "JXQY2")
				{
					for (const bool visible : { !previousTouchControls, previousTouchControls })
					{
						full.selectSettingsPage(1);
						ok = require(activate(full, "touchControlsButton"), "toggle virtual buttons through more settings") && ok;
						game.processGlobalInputFrame();
						ok = require(game.controller->areTouchControlsVisible() == visible,
							"the requested virtual button visibility applies on the next input frame") && ok;
						Config::showVirtualButtons = !visible;
						Config::load();
						GameController restartedController;
						ok = require(restartedController.areTouchControlsVisible() == visible,
							"saved virtual button visibility survives configuration reload and controller recreation") && ok;
					}
				}
				game.controller->setTouchControlsVisible(false);
				full.selectSettingsPage(1);
				ok = require(caption && caption->visible && editor && editor->visible && !editor->activated &&
						!full.focusManager.focusNode("touchLayoutButton"),
					key + " layout editor remains discoverable and inactive with touch controls off") && ok;
				game.controller->setTouchControlsVisible(true);
				full.selectSettingsPage(1);
				ok = require(caption && caption->visible && editor && editor->visible && editor->activated &&
						full.focusManager.focusNode("touchLayoutButton"),
					key + " enabling touch controls makes the existing layout editor focusable") && ok;
				game.controller->setTouchControlsVisible(previousTouchControls);
			}
			for (int page = 0; page < 3; ++page)
			{
				full.selectSettingsPage(page);
				std::vector<std::pair<std::string, Rect>> rectangles;
				for (const auto &definition : full.getComponentDefinitions())
				{
					auto control = full.getComponentByName(definition.name);
					if (!control || !control->visible || !control->activated)
						continue;
					ok = require(control->rect.x >= full.rect.x && control->rect.y >= full.rect.y &&
					                 control->rect.x + control->rect.w <= full.rect.x + full.rect.w &&
					                 control->rect.y + control->rect.h <= full.rect.y + full.rect.h,
					             key + " visible control remains inside panel: " + definition.name) &&
					     ok;
					if (!std::dynamic_pointer_cast<Button>(control) && !std::dynamic_pointer_cast<Scrollbar>(control))
						continue;
					for (const auto &[previousName, rectangle] : rectangles)
						ok = require(!(control->rect.x < rectangle.x + rectangle.w &&
						               rectangle.x < control->rect.x + control->rect.w &&
						               control->rect.y < rectangle.y + rectangle.h &&
						               rectangle.y < control->rect.y + control->rect.h),
						             key + " " + std::to_string(viewport.x) + " page " + std::to_string(page)
						                 + " controls do not overlap: " + definition.name + " / " + previousName) &&
						     ok;
					rectangles.push_back({definition.name, control->rect});
				}
				if (viewport.x == 1280 || ((viewport.x == 1000 || viewport.x == 800) && page == 1)
					|| ((viewport.x == 1100 || viewport.x == 640) && page == 2))
				{
					Engine::getInstance()->renderClear(20, 26, 25, 255);
					full.drawAll();
					const SDL_Rect crop{0, 0, viewport.x, viewport.y};
					auto image = make_shared_surface(SDL_RenderReadPixels(renderer, &crop));
					const auto name = key + "-more-" + std::to_string(page) + "-" + std::to_string(viewport.x) + ".png";
					ok = require(image && IMG_SavePNG(image.get(), (output / name).u8string().c_str()),
					             "capture actual full settings") &&
					     ok;
				}
			}
			ok = checkMoreSettingsController(full) && ok;
			full.selectSettingsPage(1);
			const auto jump = full.getComponentByName("ignoreJumpDisabledButton");
			for (int attempt = 0; jump && !jump->visible && attempt < 12; ++attempt)
			{
				ok = require(activate(full, "nextSettingsButton"), "next page reveals the jump warning") && ok;
			}
			Engine::getInstance()->renderClear(20, 26, 25, 255);
			full.drawAll();
			const SDL_Rect warningCrop{0, 0, viewport.x, viewport.y};
			auto warningImage = make_shared_surface(SDL_RenderReadPixels(renderer, &warningCrop));
			const auto warningName = key + "-movement-limits-" + std::to_string(viewport.x)
				+ "x" + std::to_string(viewport.y) + ".png";
			ok = require(jump && jump->visible && warningImage && IMG_SavePNG(warningImage.get(),
				(output / warningName).u8string().c_str()), "capture movement restrictions and visible warning") && ok;
			full.resize({800, 480});
			ok = require(full.isMoreSettings() && full.getSettingsPage() == 1
			                 && full.focusManager.getFocusedNodeId() == "controlPageButton",
			             key + " same-instance resizing retains the category and a valid focus") && ok;
			full.resize(viewport);
		}
	}
	Config::touchMoveMode = oldMode;
	Config::showCombatStance = oldStance;
	Config::useQingyuUi = oldTheme;
	Config::showEnemyButtonsInCombat = oldEnemyButtons;
	Config::hideNpcQuickSelectDigits = oldNameDigits;
	Config::ignoreRunDisabled = oldIgnoreRun;
	Config::ignoreJumpDisabled = oldIgnoreJump;
	Config::worldZoomPercent = oldZoom;
	Config::partyDamageReductionPercent = oldReduction;
	Config::evadeAttachedNegativeEffects = oldEvadeSync;
	Config::touchLayout = oldTouchLayout;
	Config::showVirtualButtons = oldShowVirtualButtons;
	SpatialCoverageTestAccess::exchangeFrameReady(previousReady);
	SpatialCoverageTestAccess::exchangeLogicalSize(previousSize);
	SpatialCoverageTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	std::cout << "More settings actual-resource routes, controls, persistence and geometry passed=" << ok << '\n';
	return ok;
}
