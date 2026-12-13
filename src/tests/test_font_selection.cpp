#include "../Resource/FontCatalog.h"
#include "../Resource/ResourceSelectScene.h"
#include "../Engine/Engine.h"
#include "../Game/Config/Config.h"
#include "../Game/Menu/SystemNotice.h"
#include "../Game/Menu/Dialog.h"
#include "../File/File.h"
#include "TestTemporaryDirectory.h"

#include <SDL3_image/SDL_image.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

class FontSelectionTestAccess
{
public:
	static bool engineFontMatches(const std::vector<char>& expected)
	{
		const auto* engine = Engine::getInstance();
		return engine->fontBuffer && engine->fontData &&
			SDL_GetIOSize(engine->fontData) == static_cast<Sint64>(expected.size()) &&
			std::memcmp(engine->fontBuffer.get(), expected.data(), expected.size()) == 0;
	}
	static bool engineCursorEmpty()
	{
		return Engine::getInstance()->cursorImage.image.empty();
	}
	static void resizeDialog(Dialog& dialog, int width, int height)
	{
		dialog.onWindowResize(width, height);
	}
	static void startDialog(Dialog& dialog)
	{
		dialog.logicRunning = true;
	}
	static bool dialogRunning(const Dialog& dialog)
	{
		return dialog.logicRunning;
	}
	static void advanceTalk(TalkLabel& label, UTime elapsed)
	{
		label.setTime(label.getTime() + elapsed);
		label.onUpdate();
	}
	static void setLogicalSize(int width, int height)
	{
		Engine::getInstance()->EngineBase::width = width;
		Engine::getInstance()->EngineBase::height = height;
	}
	static SDL_Renderer* exchangeRenderer(SDL_Renderer* value)
	{
		return Engine::renderer.exchange(value);
	}
	static bool fallbackCached()
	{
		return !Engine::getInstance()->fallbackFontCache.empty();
	}
	static bool settings(ResourceSelectScene& scene, int width, int height)
	{
		setLogicalSize(width, height);
		scene.rect = { 0, 0, width, height };
		scene.updateLayout(width, height);
		scene.createControls();
		scene.configureFocus();
		scene.showDisplaySettings(true);
		return scene.displaySettingsVisible && scene.fontChoices.size() == 3 &&
			scene.displaySettingsNextButtons[4] && scene.displaySettingsNextButtons[4]->visible;
	}
	static bool selectNext(ResourceSelectScene& scene)
	{
		return scene.focusManager.focusNode("display-settings-next-4") &&
			scene.handleUIAction(UIAction::Confirm);
	}
	static bool toggleAutomaticUpdateCheck(ResourceSelectScene& scene)
	{
		return scene.focusManager.focusNode("display-settings-next-" +
			std::to_string(ResourceSelectScene::AutomaticUpdateCheckSettingsRow)) &&
			scene.handleUIAction(UIAction::Confirm);
	}
	static bool pendingAutomaticUpdateCheck(const ResourceSelectScene& scene)
	{
		return scene.pendingAutomaticUpdateCheckEnabled;
	}
	static bool restoreDefaults(ResourceSelectScene& scene)
	{
		return scene.focusManager.focusNode("display-settings-default") &&
			scene.handleUIAction(UIAction::Confirm);
	}
	static bool catalogCheckRequiresManualAction(ResourceSelectScene& scene)
	{
		using State = ResourceSelectScene::CatalogCheckState;
		return scene.onInitial() && scene.catalogCheckState == State::NotChecked &&
			scene.catalogCheckRunner == nullptr &&
			scene.focusManager.focusNode("check-updates") &&
			scene.handleUIAction(UIAction::Confirm) && scene.catalogCheckState != State::NotChecked;
	}
	static bool apply(ResourceSelectScene& scene)
	{
		return scene.focusManager.focusNode("display-settings-apply") &&
			scene.handleUIAction(UIAction::Confirm);
	}
	static std::string pending(const ResourceSelectScene& scene)
	{
		return scene.pendingFontId;
	}
	static const std::string& status(const ResourceSelectScene& scene)
	{
		return scene.displaySettingsStatusText;
	}
	static bool failed(const ResourceSelectScene& scene)
	{
		return scene.displaySettingsStatusText.find(u8"字体不可用") != std::string::npos;
	}
	static void reopen(ResourceSelectScene& scene)
	{
		scene.showDisplaySettings(true);
	}
	static bool cancel(ResourceSelectScene& scene)
	{
		return scene.handleUIAction(UIAction::Cancel) && !scene.displaySettingsVisible;
	}
	static bool layout(ResourceSelectScene& scene, int width, int height, bool desktop)
	{
		setLogicalSize(width, height);
		scene.rect = { 0, 0, width, height };
		if (desktop && scene.desktopDisplays.empty()) scene.desktopDisplays.push_back({});
		if (!desktop) scene.desktopDisplays.clear();
		scene.setDisplaySettingsControlsVisible(true);
		scene.updateLayout(width, height);
		const auto font = scene.getDisplaySettingsPreviousButtonRect(4);
		const auto value = scene.getDisplaySettingsRowValueRect(4);
		const auto action = scene.getDisplaySettingsApplyButtonRect();
		const auto clearCache = scene.getDisplaySettingsClearCacheButtonRect();
		const auto back = scene.getDisplaySettingsBackButtonRect();
		constexpr int updateRow = ResourceSelectScene::AutomaticUpdateCheckSettingsRow;
		const auto& update = scene.displaySettingsPreviousButtons[updateRow];
		int updateLabelWidth = 0;
		int updateLabelHeight = 0;
		const bool updateLabelFits = update && Engine::getInstance()->measureText(u8"自动检查更新", 14,
			updateLabelWidth, updateLabelHeight) &&
			updateLabelWidth <= update->rect.x - scene.panelX - scene.panelPadding - 12;
		const int minimumOptionHeight = height >= 480 ? 42 : 24;
		return font.w > 0 && font.h >= minimumOptionHeight && value.w > 0 && font.y >= 0 &&
			font.y + font.h <= action.y - 16 && value.x + value.w <= width &&
			updateLabelFits && update->visible && update->activated &&
			update->rect.h == font.h && update->rect.y >= font.y + font.h &&
			update->rect.y + update->rect.h <= action.y - 24 &&
			scene.displaySettingsClearCacheButton->visible && clearCache.w >= 44 && clearCache.h == 36 &&
			clearCache.x >= action.x + action.w && clearCache.x + clearCache.w <= back.x &&
			back.x + back.w <= width && clearCache.y + clearCache.h <= height;
	}
	static void draw(ResourceSelectScene& scene)
	{
		scene.drawAll();
	}
};

bool engineFontMatchesForTests(const std::vector<char>& expected)
{
	return FontSelectionTestAccess::engineFontMatches(expected);
}

bool engineCursorEmptyForTests()
{
	return FontSelectionTestAccess::engineCursorEmpty();
}

namespace
{
bool check(bool condition, const char* message)
{
	if (!condition) std::cerr << "FAIL: " << message << '\n';
	return condition;
}
void write(const std::filesystem::path& path, const std::string& value)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream stream(path, std::ios::binary);
	stream.write(value.data(), static_cast<std::streamsize>(value.size()));
}
std::string imagePixels(Engine* engine, const _shared_image& image)
{
	int width = 0, height = 0;
	if (!image || !engine->getImageSize(image, width, height)) return {};
	std::unique_ptr<char[]> pixels;
	const int length = engine->saveImageToPixels(image, width, height, pixels);
	return length > 0 && pixels ? std::string(pixels.get(), length) : std::string();
}

bool hasGlyph(const std::unique_ptr<char[]>& data, int length, Uint32 code)
{
	auto* stream = SDL_IOFromConstMem(data.get(), static_cast<std::size_t>(length));
	auto* font = stream ? TTF_OpenFontIO(stream, true, 28) : nullptr;
	const bool present = font && TTF_FontHasGlyph(font, code);
	if (font)
	{
		TTF_CloseFont(font);
	}
	return present;
}

}

bool runFontSelectionTests()
{
	const auto project = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const auto root = makeUniqueTestDirectory("jxqy-font-selection");
	if (!std::filesystem::equivalent(root.parent_path(), std::filesystem::temp_directory_path()))
	{
		std::cerr << "font test root is outside the temporary directory\n";
		return false;
	}
	const auto assets = root / "assets";
	std::filesystem::create_directories(assets / "engine/font");
	std::filesystem::create_directories(assets / "common/font");
	std::filesystem::create_directories(assets / "game/font");
	std::filesystem::copy_file(project / "assets/engine/font/font.ttf", assets / "engine/font/font.ttf");
	std::filesystem::copy_file(project / "assets/engine/font/founder-libian.ttf", assets / "engine/font/classic.ttf");
	write(assets / "engine/font/fonts.ini", u8"[Fonts]\nCount=4\n[Font0]\nId=classic\nName=原版经典字体\nFile=font/classic.ttf\n"
		"[Font1]\nId=classic\nName=Duplicate\nFile=font/classic.ttf\n"
		"[Font2]\nId=escape\nName=Escape\nFile=../engine/font/font.ttf\n"
		"[Font3]\nId=broken\nName=Broken\nFile=font/broken.ttf\n");
	write(assets / "engine/font/broken.ttf", "invalid font data");
	write(assets / "common/font/fonts.ini", "[Fonts]\nCount=1\n[Font0]\nId=classic\nName=Common replacement\nFile=font/classic.ttf\n");
	std::filesystem::copy_file(assets / "engine/font/font.ttf", assets / "common/font/classic.ttf");
	write(assets / "game/font/fonts.ini", "[Fonts]\nCount=0\n");
	File::configureUserDataRoot((root / "user").u8string(), assets.u8string());
	File::setAssetsCollectionRoot(assets.u8string());
	File::setActiveResourceRoot((assets / "game").u8string());
	File::setCommonResourceRoot((assets / "common").u8string());
	SDL_SetMainReady();
	bool ok = check(SDL_Init(0) && TTF_Init(), "initialize fonts without a video window");
	const auto choices = ResourceFonts::loadChoices();
	ok = check(choices.size() == 3 && choices.front().id == "default" && choices[1].name == u8"原版经典字体" &&
		choices.back().id == "broken",
		"the bundled engine owns UTF-8 choices; common and MOD lists cannot replace it; duplicate IDs and escaping paths are rejected") && ok;
	std::filesystem::rename(assets / "engine/font/fonts.ini", assets / "engine/font/fonts.saved.ini");
	ok = check(ResourceFonts::loadChoices().size() == 1, "a missing bundled font list retains only the default instead of loading the common list") && ok;
	std::filesystem::rename(assets / "engine/font/fonts.saved.ini", assets / "engine/font/fonts.ini");
	auto selected = ResourceFonts::loadGameFont("classic");
	ok = check(selected.data && selected.fallback && selected.length < selected.fallbackLength,
		"selected vector font owns the original font as its missing-glyph fallback") && ok;
	std::unique_ptr<char[]> bundledFont;
	int bundledFontLength = 0;
	ok = check(File::readBundledApplicationFile("engine/font/classic.ttf", bundledFont, bundledFontLength) &&
		selected.data && selected.length == bundledFontLength &&
		std::memcmp(selected.data.get(), bundledFont.get(), bundledFontLength) == 0,
		"a common font with the same path cannot replace the selected bundled font") && ok;
	std::filesystem::rename(assets / "engine/font/classic.ttf", assets / "engine/font/classic.saved.ttf");
	std::unique_ptr<char[]> unavailableFont;
	int unavailableFontLength = 0;
	auto unavailable = ResourceFonts::loadGameFont("classic");
	ok = check(!ResourceFonts::readChoice("classic", unavailableFont, unavailableFontLength) &&
		!unavailableFont && unavailableFontLength == 0 && unavailable.data && !unavailable.fallback &&
		unavailable.length == selected.fallbackLength,
		"a missing bundled choice falls back to the original font instead of a common replacement") && ok;
	std::filesystem::rename(assets / "engine/font/classic.saved.ttf", assets / "engine/font/classic.ttf");
	auto missing = ResourceFonts::loadGameFont("unknown");
	auto broken = ResourceFonts::loadGameFont("broken");
	ok = check(missing.data && broken.data && !missing.fallback && !broken.fallback &&
		missing.length == selected.fallbackLength && broken.length == missing.length,
		"unknown and corrupt font choices recover the unchanged original font") && ok;
	std::filesystem::copy_file(assets / "engine/font/font.ttf", assets / "game/font/font.ttf");
	auto forced = ResourceFonts::loadGameFont("classic");
	ok = check(forced.data && !forced.fallback && forced.length == missing.length &&
		std::memcmp(forced.data.get(), missing.data.get(), forced.length) == 0,
		"MOD-owned font/font.ttf overrides the global choice") && ok;
	std::filesystem::resize_file(assets / "game/font/font.ttf", 32 * 1024 * 1024 + 1);
	auto oversizedForced = ResourceFonts::loadGameFont("classic");
	ok = check(File::activeResourceFileExist("font/font.ttf") && oversizedForced.data &&
		!oversizedForced.fallback && oversizedForced.length == missing.length,
		"a MOD override rejected by the notice size limit still cannot enable the global font") && ok;
	std::filesystem::remove(assets / "game/font/font.ttf");
	const std::string previousFontId = Config::fontId;
	const bool previousAutomaticUpdateCheck = Config::automaticUpdateCheckEnabled;
	const auto configPath = root / "user/save/config.ini";
	write(configPath, "[game]\nfont=default\n");
	Config::automaticUpdateCheckEnabled = false;
	Config::load();
	ok = check(Config::automaticUpdateCheckEnabled, "existing configs default to automatic update checks") && ok;
	std::filesystem::remove(configPath);
	Config::fontId = "default";
	auto* engine = Engine::getInstance();
	auto surface = make_shared_surface(SDL_CreateSurface(800, 600, SDL_PIXELFORMAT_ARGB8888));
	auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	ok = check(renderer != nullptr, "create an isolated software renderer") && ok;
	if (renderer)
	{
		auto* previousRenderer = FontSelectionTestAccess::exchangeRenderer(renderer);
		engine->setFontName((assets / "engine/font/font.ttf").u8string());
		{
			ResourceSelectScene scene;
			ok = check(FontSelectionTestAccess::settings(scene, 640, 480), "open the shared settings font row") && ok;
			ok = check(FontSelectionTestAccess::selectNext(scene) && FontSelectionTestAccess::pending(scene) == "classic" &&
				Config::fontId == "default", "changing the font remains pending until Apply") && ok;
			ok = check(FontSelectionTestAccess::toggleAutomaticUpdateCheck(scene) &&
				!FontSelectionTestAccess::pendingAutomaticUpdateCheck(scene) && Config::automaticUpdateCheckEnabled,
				"turning off automatic update checks remains pending until Apply") && ok;
			ok = check(std::filesystem::create_directories(configPath), "block the isolated settings file with a directory") && ok;
			ok = check(FontSelectionTestAccess::apply(scene) &&
				FontSelectionTestAccess::status(scene) == u8"设置保存失败，请重试" &&
				FontSelectionTestAccess::pending(scene) == "classic",
				"semantic Apply reports write failure and keeps the pending selection for retry") && ok;
			ok = check(std::filesystem::remove(configPath), "unblock the settings file for retry") && ok;
			const bool retried = FontSelectionTestAccess::apply(scene);
			const auto& saveStatus = FontSelectionTestAccess::status(scene);
			ok = check(retried && Config::fontId == "classic" &&
				(saveStatus.find(u8"已保存") != std::string::npos || saveStatus.find(u8"已应用并保存") != std::string::npos),
				"semantic Confirm saves the selected font and reports success on retry") && ok;
			Config::fontId = "default";
			Config::automaticUpdateCheckEnabled = true;
			Config::load();
			ok = check(Config::fontId == "classic", "font choice survives config reload") && ok;
			ok = check(!Config::automaticUpdateCheckEnabled, "automatic update check preference survives config reload") && ok;
			ok = check(FontSelectionTestAccess::selectNext(scene) && FontSelectionTestAccess::pending(scene) == "broken" &&
				FontSelectionTestAccess::apply(scene) && FontSelectionTestAccess::failed(scene) && Config::fontId == "classic",
				"invalid font cannot replace the saved choice") && ok;
			ok = check(FontSelectionTestAccess::cancel(scene), "Cancel leaves the settings page") && ok;
			FontSelectionTestAccess::reopen(scene);
			ok = check(FontSelectionTestAccess::pending(scene) == "classic", "reopening restores the saved choice") && ok;
			ok = check(!FontSelectionTestAccess::pendingAutomaticUpdateCheck(scene) &&
				FontSelectionTestAccess::restoreDefaults(scene) && FontSelectionTestAccess::pendingAutomaticUpdateCheck(scene) &&
				FontSelectionTestAccess::cancel(scene) && !Config::automaticUpdateCheckEnabled,
				"restoring defaults enables the pending option and Cancel keeps the saved preference") && ok;
			FontSelectionTestAccess::reopen(scene);
			for (const auto& size : { std::pair<int, int>{400, 360}, {640, 480}, {1100, 500},
				{640, 519}, {640, 520}, {1280, 720} })
			{
				for (bool desktop : { true, false })
				{
					ok = check(FontSelectionTestAccess::layout(scene, size.first, size.second, desktop),
						"settings keep taller option rows clear of the compact footer") && ok;
				}
			}
			FontSelectionTestAccess::layout(scene, 640, 480, true);
			FontSelectionTestAccess::draw(scene);
			if (const char* directory = std::getenv("JXQY_FONT_SELECTION_EVIDENCE"))
			{
				const SDL_Rect captureBounds = { 0, 0, 640, 480 };
				auto capture = make_shared_surface(SDL_RenderReadPixels(renderer, &captureBounds));
				ok = check(capture && IMG_SavePNG(capture.get(), (std::filesystem::u8path(directory) / "settings-font-row.png").u8string().c_str()),
					"capture the production settings page through the software renderer") && ok;
			}
			ok = check(FontSelectionTestAccess::catalogCheckRequiresManualAction(scene),
				"opening the resource page skips automatic checks and the manual button still checks") && ok;
		}
		selected = ResourceFonts::loadGameFont("classic");
		const std::string rare = u8"龘";
		ok = check(!hasGlyph(selected.data, selected.length, 0x9F98) &&
			hasGlyph(selected.fallback, selected.fallbackLength, 0x9F98),
			"the fallback test character is absent from the classic font and present in the original font") && ok;
		auto without = engine->createTextWithFontData(selected.data.get(), selected.length, rare, 28, 0xFFFFFFFF, 0);
		auto with = engine->createTextWithFontData(selected.data.get(), selected.length, rare, 28, 0xFFFFFFFF, 0,
			selected.fallback.get(), selected.fallbackLength);
		ok = check(with && !imagePixels(engine, with).empty() && imagePixels(engine, with) != imagePixels(engine, without),
			"owned notice-font rendering uses the original glyph instead of the vector font's missing glyph") && ok;
		engine->setFontFromMem(selected.data, selected.length, std::move(selected.fallback), selected.fallbackLength);
		auto cached = engine->createText(rare, 28, 0xFFFFFFFF);
		ok = check(cached && FontSelectionTestAccess::fallbackCached(), "cached game fonts attach the fallback font") && ok;
		cached.reset(); with.reset(); without.reset();
		auto ownedFont = ResourceFonts::loadGameFont("classic");
		for (int size : { 12, 16, 18, 20, 21, 24, 30, 40 })
		{
			int width = 0, height = 0, measuredWidth = 0, measuredHeight = 0;
			auto text = engine->createText(u8"剑侠", size, 0xFFFFFFFF);
			auto notice = engine->createTextWithFontData(ownedFont.data.get(), ownedFont.length,
				u8"剑侠", size, 0xFFFFFFFF, 0, ownedFont.fallback.get(), ownedFont.fallbackLength);
			ok = check(text && engine->getImageSize(text, width, height) && width > 0 && height > 0 &&
				engine->measureText(u8"剑侠", size, measuredWidth, measuredHeight) &&
				measuredWidth == width && measuredHeight == height &&
				imagePixels(engine, text) == imagePixels(engine, notice),
				"classic glyphs, text measurement and owned notice fonts agree at small and enlarged sizes") && ok;
		}
		{
			for (int size : { 12, 40 })
			{
				const int wrapWidth = size * 4 + 1;
				auto wrapped = engine->createTextWithFontData(ownedFont.data.get(), ownedFont.length,
					u8"江湖路远且行且看", size, 0xFFFFFFFF, wrapWidth,
					ownedFont.fallback.get(), ownedFont.fallbackLength);
				int width = 0, height = 0, lineWidth = 0, lineHeight = 0;
				ok = check(wrapped && engine->getImageSize(wrapped, width, height) && width <= wrapWidth &&
					engine->measureText(u8"江湖", size, lineWidth, lineHeight) && height > lineHeight,
					"classic notice wrapping uses the requested display width at small and enlarged sizes") && ok;
			}
		}
		{
			write(assets / "game/ini/ui/dialog/dialog.menu.ini",
				"[menu]\nname=Dialog\nwindow=ini/ui/dialog/window.ini\n"
				"[component1]\ntype=TalkLabel\nname=label\nfile=ini/ui/dialog/label.ini\n");
			write(assets / "game/ini/ui/dialog/window.ini", "[Init]\nWidth=400\nHeight=100\n");
			write(assets / "game/ini/ui/dialog/headfile.ini", "[Portrait]\n");
			write(assets / "game/ini/ui/dialog/label.ini",
				"[Init]\nWidth=380\nHeight=60\nFont=20\nLineCount=1\nCharactersPerLine=4\n");
			Dialog dialog;
			FontSelectionTestAccess::startDialog(dialog);
			dialog.setTalkStr(u8"甲乙丙丁<enter>戊己庚辛");
			auto label = dialog.getComponentByName<TalkLabel>("label");
			ok = check(label != nullptr, "load the production dialogue with an isolated menu") && ok;
			if (label)
			{
				label->showAllImmediately();
				FontSelectionTestAccess::resizeDialog(dialog, 1280, 720);
				label = dialog.getComponentByName<TalkLabel>("label");
				ok = check(label && label->isPageComplete(),
					"resizing a completed dialogue keeps it fully revealed") && ok;
				dialog.handleUIAction(UIAction::Confirm);
				label->showAllImmediately();
				FontSelectionTestAccess::resizeDialog(dialog, 960, 600);
				dialog.handleUIAction(UIAction::Confirm);
				ok = check(!FontSelectionTestAccess::dialogRunning(dialog),
					"resizing the second page preserves its page index and completion") && ok;
				FontSelectionTestAccess::startDialog(dialog);
				dialog.setTalkStr(u8"甲乙丙丁戊己庚辛");
				label = dialog.getComponentByName<TalkLabel>("label");
				label->setCharInterval(60);
				FontSelectionTestAccess::advanceTalk(*label, 125);
				const int before = label->getDisplayedCharacterCount();
				FontSelectionTestAccess::resizeDialog(dialog, 1280, 720);
				label = dialog.getComponentByName<TalkLabel>("label");
				ok = check(before == 2 && label->getDisplayedCharacterCount() == before && !label->isPageComplete(),
					"resizing a partially typed dialogue preserves the revealed characters") && ok;
				FontSelectionTestAccess::advanceTalk(*label, 60);
				ok = check(label->getDisplayedCharacterCount() == before + 1,
					"typing continues at the same interval after resizing") && ok;
				label->showAllImmediately();
				write(assets / "game/ini/ui/dialog/label.ini",
					"[Init]\nWidth=380\nHeight=60\nFont=20\nLineCount=1\nCharactersPerLine=3\n");
				FontSelectionTestAccess::resizeDialog(dialog, 960, 600);
				label = dialog.getComponentByName<TalkLabel>("label");
				ok = check(label->getDisplayedCharacterCount() == 1 && !label->isPageComplete(),
					"repagination anchors to the last revealed character instead of the old page number") && ok;
			}
		}
		engine->setFontName("");
		ok = check(!FontSelectionTestAccess::fallbackCached(), "switching fonts releases the previous fallback cache") && ok;
		FontSelectionTestAccess::exchangeRenderer(previousRenderer);
		SDL_DestroyRenderer(renderer);
	}
	Config::fontId = previousFontId;
	Config::automaticUpdateCheckEnabled = previousAutomaticUpdateCheck;
	ok = check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "font selection verification never starts the video subsystem") && ok;
	TTF_Quit();
	SDL_Quit();
	std::filesystem::remove_all(root);
	return ok;
}
