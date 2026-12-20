#include "Game.h"
#include "../Engine/Engine.h"
#include "Config/Config.h"
#include "GameManager/GameManager.h"
#include "Menu/ControllerPromptPresenter.h"
#include "Menu/SystemNotice.h"
#include "Menu/UIFocusManager.h"
#include "Menu/YesNo.h"
#include "Scene/MainScene.h"
#include "../File/File.h"
#include "../Input/GamepadConnectionObserver.h"
#include "../Input/InputAction.h"
#include "../Resource/ResourceManager.h"
#include "../Resource/ResourceSelectScene.h"
#include "../Resource/FontCatalog.h"
#include <optional>

namespace
{
struct ControllerHint
{
	GameInput::GamepadConnectionObserver connections;
	ControllerPromptTextureCache textures;
	bool pending = false;
	bool forWorld = false;
	Uint64 visibleUntil = 0;
};
std::optional<ControllerHint> controllerHint;
constexpr char GameFontPath[] = "font/font.ttf";
constexpr char EngineFontPath[] = "engine/font/font.ttf";

class CloseConfirmationScope final
{
public:
	CloseConfirmationScope(
		bool& confirmationActive,
		Element& sceneRoot) :
		confirmationActive(confirmationActive),
		sceneRoot(sceneRoot)
	{
	}

	~CloseConfirmationScope() noexcept
	{
		if (confirmation != nullptr)
		{
			try
			{
				sceneRoot.removeChild(confirmation);
			}
			catch (...)
			{
			}
			confirmation = nullptr;
		}
		confirmationActive = false;
	}

	void attach(const PElement& attachedConfirmation) noexcept
	{
		confirmation = attachedConfirmation;
	}

private:
	bool& confirmationActive;
	Element& sceneRoot;
	PElement confirmation;
};

void drawControllerHint(Engine* engine)
{
	const Uint64 now = SDL_GetTicks();
	if (!controllerHint->pending && now >= controllerHint->visibleUntil)
	{
		return;
	}
	GameManager* gameManager = GameManager::getInstance();
	if (controllerHint->forWorld != (gameManager != nullptr))
	{
		controllerHint->pending = false;
		controllerHint->visibleUntil = 0;
		return;
	}
	if (gameManager != nullptr && (gameManager->inThread.load()
		|| gameManager->controller == nullptr
		|| !gameManager->controller->canShowWorldControllerHint()))
	{
		return;
	}
	if (controllerHint->pending)
	{
		controllerHint->pending = false;
		controllerHint->visibleUntil = now + 4000;
		controllerHint->textures.itemTextTextures.clear();
	}
	auto options = ControllerPromptPresenter::bottomBarOptions(engine);
	options.y = 8;
	if (gameManager != nullptr && gameManager->menu != nullptr)
	{
		const auto& notice = gameManager->menu->systemNotice;
		if (notice != nullptr && notice->visible)
		{
			int width = 0, height = 0;
			engine->getWindowSize(width, height);
			const int below = notice->rect.y + notice->rect.h + 4;
			if (notice->rect.y < options.y + options.height && below + options.height <= height)
			{
				options.y = std::max(options.y, below);
			}
		}
	}
	const auto labels = gameManager != nullptr
		? ControllerPromptPresenter::formatItems(ControllerPromptPresenter::worldPromptItems(
			gameManager->global.feature.allowFriendlyMagicTargets),
			ControllerPromptPresenter::captureTheme(engine->inputActions()))
		: std::vector<std::string>{"手柄已连接"};
	ControllerPromptPresenter::draw(engine, labels, options, controllerHint->textures);
}

void handleGlobalInputActions(Engine* engine)
{
	if (engine == nullptr)
	{
		return;
	}

	const GameInput::PhysicalInputManager& inputManager =
		engine->inputActions();
	GameManager* gameManager = GameManager::getInstance();
	if (controllerHint)
	{
		const auto count = inputManager.registeredGamepadCount();
		if (controllerHint->connections.update(count, inputManager.gamepadAdditionRevision())
			&& gameManager == nullptr)
		{
			controllerHint->pending = true;
			controllerHint->forWorld = false;
		}
		else if (count == 0)
		{
			controllerHint->pending = false;
			controllerHint->visibleUntil = 0;
		}
	}

	const bool toggleTouchControls = engine->consumeInputAction(
		GameInput::InputAction::ToggleTouchControls);

	if (gameManager != nullptr && gameManager->controller != nullptr)
	{
		// Visibility policy, recovery contacts and an explicit toggle are applied
		// as one frame transaction before queued pointer events are dispatched.
		gameManager->processGlobalInputFrame(toggleTouchControls);
	}
}

bool showApplicationCloseConfirmation(Element& sceneRoot)
{
	static bool confirmationActive = false;
	if (confirmationActive)
	{
		return false;
	}

	const auto* resourceList = dynamic_cast<const ResourceSelectScene*>(&sceneRoot);
	if (resourceList && resourceList->canExitFromMainList())
	{
		return true;
	}

	confirmationActive = true;
	CloseConfirmationScope confirmationScope(
		confirmationActive,
		sceneRoot);
	auto confirmation = std::make_shared<YesNo>("是否退出游戏");
	if (confirmation->yes == nullptr || confirmation->no == nullptr ||
		confirmation->label == nullptr)
	{
		GameLog::write("Game: application close confirmation UI is unavailable\n");
		return true;
	}

	confirmationScope.attach(confirmation);
	sceneRoot.addChild(confirmation);
	const unsigned int confirmationResult = confirmation->run();
	return (confirmationResult & erOK) != 0;
}
}

ScopedGameInputRegistration::ScopedGameInputRegistration(
	bool confirmWindowClose,
	bool enableControllerHints)
{
	resetUIFocusInputPresentation();
	if (enableControllerHints)
	{
		controllerHint.emplace();
		Element::setFrameOverlayDrawHandler(drawControllerHint);
	}
	Element::setWindowCloseConfirmationHandler(
		confirmWindowClose
			? Element::WindowCloseConfirmationHandler(
				  showApplicationCloseConfirmation)
			: Element::WindowCloseConfirmationHandler(
				  [](Element&)
				  {
					  return true;
				  }));
	Element::setFrameGlobalInputHandler(
		handleGlobalInputActions);
	Element::setFrameInputEventHandler(
		[](const AEvent& event, Engine* engine)
		{
			notifyUIFocusInputEvent(event, engine);
		});
	Element::setFrameSemanticInputHandler(
		[](Engine* engine)
		{
			return dispatchPhysicalUIActions(engine);
		});
	Element::setFrameGameplayInputHandler(
		[](Engine*)
		{
			GameManager* gameManager = GameManager::getInstance();
			if (gameManager != nullptr && gameManager->controller != nullptr)
			{
				gameManager->controller->processPhysicalInputFrame();
			}
		});
	Element::setInputContextTransitionHandler(
		[]()
		{
			Engine* engine = Engine::getInstance();
			if (engine != nullptr)
			{
				engine->releasePhysicalInputsForContextTransition();
			}
		});
}

ScopedGameInputRegistration::~ScopedGameInputRegistration()
{
	Element::setFrameOverlayDrawHandler({});
	controllerHint.reset();
	resetUIFocusInputPresentation();
	Element::setInputContextTransitionHandler({});
	Element::setFrameGameplayInputHandler({});
	Element::setFrameSemanticInputHandler({});
	Element::setFrameInputEventHandler({});
	Element::setFrameGlobalInputHandler({});
	Element::setWindowCloseConfirmationHandler({});
}

void ScopedGameInputRegistration::requestWorldControllerHint()
{
	if (controllerHint && Engine::getInstance()->inputActions().registeredGamepadCount() > 0)
	{
		controllerHint->pending = true;
		controllerHint->forWorld = true;
	}
}

Game::Game()
{
}

Game::~Game()
{
	Engine::getInstance()->destroyEngine();
}

void Game::setAssetsArg(const std::string& arg)
{
	assetsArg = arg;
}

void Game::setResourcePackIdArg(const std::string& arg)
{
	resourcePackIdArg = arg;
}

void Game::setSkipStartupVideos(bool skip)
{
	skipStartupVideos = skip;
}

void Game::setAutoStartNewGame(bool enabled)
{
	autoStartNewGame = enabled;
}

void Game::setAutomationHooksEnabled(bool enabled)
{
	automationHooksEnabled = enabled;
}

void Game::addStartupIntegerVariable(const std::string& name, int value)
{
	startupIntegerVariables.push_back({ name, value });
}

void Game::addExpectedIntegerVariable(const std::string& name, int value)
{
	expectedIntegerVariables.push_back({ name, value });
}

void Game::setExitAfterNewGameScript(bool enabled)
{
	exitAfterNewGameScript = enabled;
}

void Game::setPostNewGameAutomationWaitMilliseconds(int milliseconds)
{
	postNewGameAutomationWaitMilliseconds = milliseconds > 0 ? milliseconds : 0;
}

void Game::setEditorRunScene(
	const EditorRun::SceneTarget& target,
	const EditorRun::PreparedResourcePhase& preparedResources,
	EditorRun::RuntimeTraceWriter* writer)
{
	editorRunMode = true;
	editorRunTarget = target;
	editorRunPreparedResources = preparedResources;
	runtimeTraceWriter = writer;
}

EditorRunGameFailure Game::getEditorRunFailure() const noexcept
{
	return editorRunFailure;
}

const EditorRun::SceneApplicationResult&
	Game::getEditorRunSceneApplicationResult() const noexcept
{
	return editorRunSceneApplicationResult;
}

int Game::run()
{
	editorRunFailure = EditorRunGameFailure::None;
	editorRunSceneApplicationResult = {};
	Element::resetApplicationQuitState();
	GameLog::write("Game Run!\n");
	GameLog::write("Init Game Engine\n");
	int w = DEFAULT_WINDOW_WIDTH, h = DEFAULT_WINDOW_HEIGHT;
	if (!assetsArg.empty())
	{
		File::setAssetsCollectionRoot(assetsArg);
	}
	Config::load();
#ifdef __MOBILE__
	w = MOBILE_DEFAULT_WINDOW_WIDTH;
	h = MOBILE_DEFAULT_WINDOW_HEIGHT;
	Config::setDefaultWindowSize(w, h);
#endif

	if (Engine::getInstance() == nullptr)
	{
		if (editorRunMode)
		{
			editorRunFailure =
				EditorRunGameFailure::EngineInitialization;
		}
		return -1;
	}

	Engine::getInstance()->setControllerBindings(Config::gamepadBindings);
	Config::getWindowSize(w, h);

	if (Engine::getInstance()->init(gameTitle, w, h, Config::fullScreenMode, Config::fullScreenSolutionMode, Config::display) != initOK)
	{
		if (editorRunMode)
		{
			editorRunFailure =
				EditorRunGameFailure::EngineInitialization;
		}
		return -1;
	}

	if (Config::touchLayout.placementFormat != TouchLayout::PlacementFormat::Pixels)
	{
		Rect window{};
		Engine::getInstance()->getWindowSize(window.w, window.h);
		Config::migrateTouchLayout(Engine::getInstance()->getLogicalSafeArea(), window);
	}

	auto& resourceManager = ResourceManager::instance();
	bool bundledFontInstalled = false;
	const auto installGameFont = [&resourceManager, &bundledFontInstalled](bool preferActiveResource)
	{
		std::unique_ptr<char[]> fontData;
		int fontLength = 0;
		if (preferActiveResource && resourceManager.hasActiveResourceRoot() &&
			File::readActiveResourceFile(
				GameFontPath, fontData, fontLength) &&
			fontData != nullptr && fontLength > 0)
		{
			Engine::getInstance()->setFontFromMem(fontData, fontLength);
			bundledFontInstalled = false;
			GameLog::write("Game: loaded active resource font\n");
			return true;
		}
		if (bundledFontInstalled)
		{
			return true;
		}
		fontData.reset();
		fontLength = 0;
		if (File::readBundledApplicationFile(
				EngineFontPath, fontData, fontLength) &&
			fontData != nullptr && fontLength > 0)
		{
			Engine::getInstance()->setFontFromMem(fontData, fontLength);
			bundledFontInstalled = true;
			GameLog::write("Game: loaded bundled engine font\n");
			return true;
		}
		GameLog::write(
			"Game: engine font is unavailable (%s); continuing without a font\n",
			EngineFontPath);
		return false;
	};

	if (!editorRunMode)
	{
		installGameFont(false);
		auto* engine = Engine::getInstance();
		while (engine->isMainThread() && !engine->isApplicationQuitRequested())
		{
			engine->frameBegin();
			AEvent event;
			while (engine->getEvent(event) > 0)
			{
				if (event.eventType == ET_WINDOWCLOSE || event.eventType == ET_QUIT)
				{
					engine->requestApplicationQuit();
					return erExit;
				}
			}
			if (!engine->isFrameReady())
			{
				engine->delay(16);
				continue;
			}
			engine->getWindowSize(w, h);
			engine->fillRect(0, 0, w, h, 18, 14, 12, 255);
			const auto drawCenteredText = [engine, w](
				const std::string& text, int y, int size, unsigned int color)
			{
				auto image = engine->createText(text, size, color);
				int textWidth = 0;
				int textHeight = 0;
				if (engine->getImageSize(image, textWidth, textHeight))
				{
					engine->drawImage(image, (w - textWidth) / 2, y);
				}
			};
			drawCenteredText(u8"剑侠情缘", h / 2 - 56, 32, 0xFFD8B870);
			drawCenteredText(u8"正在加载资源", h / 2 + 12, 24, 0xFFF1E5CC);
			if (!engine->isFrameReady())
			{
				continue;
			}
			engine->frameEnd();
			if (engine->isApplicationActive() && !engine->isApplicationQuitRequested())
			{
				GameLog::write("Game: resource scan screen submitted\n");
				break;
			}
		}
		if (engine->isApplicationQuitRequested())
		{
			return erExit;
		}
	}

	// 初始化资源管理器：扫描资源包、读取 manifest、确定 active resource root。
	GameLog::write("Init ResourceManager\n");
	if (!resourceManager.initialize(assetsArg))
	{
		GameLog::write("ResourceManager: initialization did not produce a runnable resource state\n");
		if (editorRunMode)
		{
			editorRunFailure =
				EditorRunGameFailure::ResourceInitialization;
		}
		return -1;
	}

	if (!editorRunMode)
	{
		ResourceSelectScene::cleanupProgramUpdateCacheAtStartup();
	}

	if (!resourcePackIdArg.empty())
	{
		ModRelease::CompatibilityResult compatibility;
		if (!resourceManager.setActiveResourcePackById(
			resourcePackIdArg, &compatibility))
		{
			GameLog::write(
				"ResourceManager: failed to auto-select resource pack id %s (compatibility=%d)\n",
				resourcePackIdArg.c_str(),
				static_cast<int>(compatibility.status));
			GameLog::write(
				"ResourceManager: continuing without the requested pack; available routing remains active\n");
		}
	}

	// Editor-controlled termination must not block on the ordinary interactive
	// "exit game" modal. The editor already owns the stop decision and escalates
	// to a forced kill only when graceful shutdown does not complete.
	ScopedGameInputRegistration gameInputRegistration(
		!editorRunMode,
		!editorRunMode);

	// 如果发现多个资源包且尚未选择，需要先显示资源选择界面。
	const bool selectionWasRequired = resourceManager.needsSelection();
	if (selectionWasRequired)
	{
		if (editorRunMode)
		{
			GameLog::write(
				"ResourceManager: editor-run formal resources are empty; continuing with the editor overlay\n");
		}
		else
		{
			GameLog::write("Resource selection is required, showing selection scene\n");
			// 显示资源选择/导入界面。
			auto selectScene = std::make_shared<ResourceSelectScene>();
			unsigned int selectResult = selectScene->run();
			if ((selectResult & erExit) != 0)
			{
				return erExit;
			}
		}
	}
	if (!resourceManager.hasActiveResourceRoot())
	{
		// 编辑器运行允许只使用隔离 overlay；普通游戏在用户退出资源管理页且
		// 未选择任何包时按正常结束处理。
		GameLog::write(
			"ResourceManager: selection ended without a runnable active resource pack\n");
		if (!editorRunMode)
		{
			return 0;
		}
	}
	const auto installActiveResourcePresentation = [&]()
	{
		GameLog::write("Init Game Font\n");
		installGameFont(resourceManager.hasActiveResourceRoot());
		if (Config::fontId != ResourceFonts::DefaultFontId &&
			!File::activeResourceFileExist(GameFontPath))
		{
			auto selectedFont = ResourceFonts::loadGameFont(Config::fontId);
			if (selectedFont.data && selectedFont.length > 0)
			{
				Engine::getInstance()->setFontFromMem(selectedFont.data, selectedFont.length,
					std::move(selectedFont.fallback), selectedFont.fallbackLength);
				bundledFontInstalled = false;
			}
		}

		GameLog::write("Init Cursor\n");
		auto cursorImage = IMP::createIMPImage("asf\\ui\\common\\mouse.asf", false);
		if (cursorImage == nullptr)
		{
			cursorImage = IMP::createIMPImage("mpc\\ui\\common\\mouse.mpc", false);
		}
		Engine::getInstance()->setMouseFromImpImage(cursorImage);
	};
	installActiveResourcePresentation();

	if (editorRunMode)
	{
		GameLog::write("Game: apply editor-run saved scene\n");
		auto mainScene = std::make_shared<MainScene>(
			editorRunTarget,
			editorRunPreparedResources,
			runtimeTraceWriter);
		(void)mainScene->run();
		if (mainScene->hasEditorRunSceneApplicationResult())
		{
			editorRunSceneApplicationResult =
				mainScene->getEditorRunSceneApplicationResult();
		}
		else
		{
			editorRunSceneApplicationResult.error =
				EditorRun::SceneApplicationError::
					MissingRuntimeCallback;
			editorRunSceneApplicationResult.diagnosticCode =
				"editor_run.target.application_failed";
			editorRunSceneApplicationResult.message =
				"Editor-run scene application did not produce a result";
		}
		GameLog::write("Game End!\n");
		if (!editorRunSceneApplicationResult.succeeded())
		{
			editorRunFailure =
				EditorRunGameFailure::SceneApplication;
			return -1;
		}
		return 0;
	}

	if (autoStartNewGame)
	{
		GameLog::write("Game: auto start new game by launch argument\n");
		auto ms = std::make_shared<MainScene>(0);
		ms->setAutomationHooksEnabled(automationHooksEnabled);
		ms->setStartupIntegerVariables(startupIntegerVariables);
		ms->setExpectedIntegerVariables(expectedIntegerVariables);
		ms->setExitAfterNewGameScript(exitAfterNewGameScript);
		ms->setPostNewGameAutomationWaitMilliseconds(static_cast<UTime>(postNewGameAutomationWaitMilliseconds));
		int ret = ms->run();
		GameLog::write("Game End!\n");
		if (ms->hasAutomationCheckFailed())
		{
			return 65;
		}
		return ret == erOK ? 0 : ret;
	}

	for (;;)
	{
		GameLog::write("Begin Game Title\n");
		unsigned int titleResult = erNone;
		{
			auto title = std::make_shared<Title>(skipStartupVideos);
			titleResult = title->run();
		}
		if ((titleResult & erExit) != 0 ||
			Engine::getInstance()->isApplicationQuitRequested())
		{
			return erExit;
		}
		if ((titleResult & erReturnToResourceSelect) == 0)
		{
			GameLog::write("Game End!\n");
			return titleResult;
		}

		Engine::getInstance()->stopBGM();
		Engine::getInstance()->setMouseFromImpImage(nullptr);
		const std::string previousGameId = resourceManager.getActiveManifest().id;
		resourceManager.clearActiveResourcePack();
		installGameFont(false);
		{
			// A deliberate return always opens the list, including single-pack
			// collections and launches that restored a recent selection.
			auto selectScene = std::make_shared<ResourceSelectScene>(previousGameId);
			const unsigned int selectResult = selectScene->run();
			if ((selectResult & erExit) != 0 ||
				Engine::getInstance()->isApplicationQuitRequested())
			{
				return erExit;
			}
		}
		if (!resourceManager.hasActiveResourceRoot())
		{
			return 0;
		}
		installActiveResourcePresentation();
	}
}
