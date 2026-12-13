#include "ScriptAPI.h"
#include "../Game.h"
#include "ScriptRuntimeSupport.h"
#include "../GameManager/GameManager.h"
#include "../GameManager/RuntimeSaveGenerationPolicy.h"
#include "../GameManager/SaveFileManager.h"
#include "../Data/SaveIniPersistence.h"
#include "../Data/SaveVersionCompatibility.h"
#include "../../Resource/ResourceManager.h"
#include "../../Engine/Engine.h"
#include "../../File/INIReader.h"
#include "../../File/log.h"
#include "../../libconvert/libconvert.h"

using ScriptRuntime::FunctionScopeExit;
using ScriptRuntime::ownerCheckpointCanContinue;
using ScriptRuntime::resolveLegacyMapFolderName;

namespace ScriptRuntime
{
bool ownerCheckpointCanContinue(
	const std::function<bool()>& ownerCheckpoint) noexcept
{
	if (!ownerCheckpoint)
	{
		return true;
	}
	try
	{
		return ownerCheckpoint();
	}
	catch (...)
	{
		return false;
	}
}

std::string resolveLegacyMapFolderName(const std::string& fileName)
{
	std::string mapFolderName = convert::extractFileName(fileName);
	std::unique_ptr<char[]> mapNames;
	int mapNamesLength = 0;
	if (File::readFile(
			std::string(INI_MAP_FOLDER) + INI_MAP_NAME_LIST,
			mapNames,
			mapNamesLength,
			1024 * 1024) &&
		mapNamesLength > 0 &&
		mapNames != nullptr)
	{
		INIReader ini(mapNames);
		if (ini.ParseError() == 0)
		{
			mapFolderName = ini.Get(
				"Init",
				mapFolderName,
				mapFolderName);
		}
	}
	return mapFolderName;
}
}

namespace ScriptLoading
{
struct PreparedSaveResources
{
	Map::PreparedLoadCandidate map;
	NPCManager::PreparedLoad npc;
	PreparedObjectLoad object;
	std::string mapFolderName;
	bool npcFallbackUsed = false;
	bool objectFallbackUsed = false;

	bool isValid() const noexcept
	{
		return map.isValid() && npc.isValid() &&
			object.isPrepared();
	}
};
}

namespace
{
using ScriptLoading::PreparedSaveResources;
constexpr const char* CompatibleEmptyNpcListSourcePath =
	"__compatible_empty_npc_list__.npc";
constexpr const char* CompatibleEmptyObjectListSourcePath =
	"__compatible_empty_object_list__.obj";
bool npcOrObjectListExists(const std::string& fileName)
{
	return !fileName.empty() &&
		(File::fileExist(
				SaveFileManager::CurrentPath() + fileName) ||
			File::fileExist(
				std::string(INI_SAVE_FOLDER) + fileName));
}

const std::vector<std::uint8_t>& compatibleEmptyEntityListBytes()
{
	static const std::string text =
		"[Head]\n"
		"Count=0\n";
	static const std::vector<std::uint8_t> bytes(
		text.cbegin(),
		text.cend());
	return bytes;
}

bool validateSaveCompatibility(
	const std::string& generationDirectory,
	bool initialTemplate,
	std::string& failureMessage)
{
	failureMessage.clear();
	std::shared_ptr<INIReader> globalIni;
	const SaveIniPersistence::ReadStatus readStatus =
		SaveIniPersistence::read(
			generationDirectory + GLOBAL_INI,
			globalIni);
	if (readStatus == SaveIniPersistence::ReadStatus::Missing)
	{
		failureMessage = u8"存档目录缺少 game.ini";
		return false;
	}
	if (readStatus != SaveIniPersistence::ReadStatus::Loaded ||
		globalIni == nullptr)
	{
		failureMessage =
			u8"存档状态文件 game.ini 无法读取或格式错误";
		return false;
	}

	const std::string engineVersion = globalIni->Get("Save", "EngineVersion", "1.0.0");
	if (!SaveVersionCompatibility::validateEngineVersion(engineVersion,
		globalIni->Get("Save", "MinimumReaderVersion", engineVersion), initialTemplate, failureMessage))
	{
		return false;
	}
	const auto& manifest = ResourceManager::instance().getActiveManifest();
	return SaveVersionCompatibility::validateResourceVersion(
		globalIni->Get("Save", "ResourceVersion", "1.0.0"),
		manifest.releaseMetadata.displayVersion,
		manifest.minimumCompatibleSaveResourceVersion,
		initialTemplate, failureMessage);
}

bool prepareSaveResources(
	GameManager* gameManager,
	const std::string& preparedDirectory,
	PreparedSaveResources& preparedResources,
	const std::function<bool()>& preparationCheckpoint,
	std::string& failureMessage)
{
	preparedResources = PreparedSaveResources{};
	failureMessage.clear();
	if (gameManager == nullptr ||
		gameManager->map == nullptr ||
		gameManager->npcManager == nullptr ||
		gameManager->objectManager == nullptr)
	{
		failureMessage = u8"存档加载组件不可用";
		return false;
	}
	SaveFileManager::CurrentPathScope generationPath(
		preparedDirectory);
	if (!generationPath.valid())
	{
		failureMessage = u8"存档运行目录无效";
		return false;
	}
	INIReader globalIni(
		SaveFileManager::CurrentPath() + GLOBAL_INI);
	if (globalIni.ParseError() != 0)
	{
		failureMessage = u8"存档状态文件 game.ini 无法解析";
		return false;
	}

	const std::string mapName =
		globalIni.Get("State", "Map", "");
	const std::string npcName =
		globalIni.Get("State", "Npc", "");
	const std::string objectName =
		globalIni.Get("State", "Obj", "");
	if (mapName.empty())
	{
		failureMessage = u8"存档状态未记录地图文件（State.Map 为空）";
		return false;
	}
	if ((!npcName.empty() &&
			!SaveFileManager::IsSafeEntityListFileName(npcName)) ||
		(!objectName.empty() &&
			!SaveFileManager::IsSafeEntityListFileName(objectName)))
	{
		failureMessage = u8"存档包含不安全的 NPC 或物件清单路径";
		return false;
	}
	if (!SaveFileManager::AreEntityListFileNamesDistinct(
			npcName,
			objectName))
	{
		failureMessage = u8"存档的 NPC 与物件清单使用了同一文件名";
		return false;
	}
	if (preparationCheckpoint && !preparationCheckpoint())
	{
		return false;
	}
	preparedResources.mapFolderName =
		resolveLegacyMapFolderName(mapName);
	const std::string fallbackMpcFolder =
		preparedResources.mapFolderName.empty()
			? std::string()
			: "mpc\\map\\" +
				preparedResources.mapFolderName + "\\";
	if (!Map::prepareLoadCandidate(
			std::string(MAP_FOLDER) + mapName,
			preparedResources.map,
			preparationCheckpoint,
			fallbackMpcFolder))
	{
		failureMessage = std::string(u8"地图文件无法读取：") + mapName;
		return false;
	}

	const bool missingNpcList =
		!npcOrObjectListExists(npcName);
	if (missingNpcList)
	{
		GameLog::write(
			"ScriptAPI: compatible save is missing NPC list %s; preparing an empty list\n",
			npcName.c_str());
	}
	if (preparationCheckpoint && !preparationCheckpoint())
	{
		return false;
	}
	bool npcPrepared = missingNpcList
			? gameManager->npcManager->
				prepareExactResourceBytes(
					npcName.empty()
						? CompatibleEmptyNpcListSourcePath
						: npcName,
					compatibleEmptyEntityListBytes(),
					preparedResources.npc)
			: gameManager->npcManager->prepareLoad(
				npcName,
				preparedResources.npc,
				true);
	preparedResources.npcFallbackUsed =
		npcPrepared && !npcName.empty() &&
		(missingNpcList || preparedResources.npc.needsNormalization());
	if (!npcPrepared)
	{
		if (preparationCheckpoint && !preparationCheckpoint())
		{
			return false;
		}
		GameLog::write(
			"ScriptAPI: ignored unreadable NPC list %s; preparing an empty list\n",
			npcName.c_str());
		npcPrepared = gameManager->npcManager->
			prepareExactResourceBytes(
				CompatibleEmptyNpcListSourcePath,
				compatibleEmptyEntityListBytes(),
				preparedResources.npc);
		preparedResources.npcFallbackUsed = npcPrepared;
		if (!npcPrepared)
		{
			failureMessage = u8"无法建立兼容的空 NPC 清单";
			return false;
		}
	}

	const bool missingObjectList =
		!npcOrObjectListExists(objectName);
	if (missingObjectList)
	{
		GameLog::write(
			"ScriptAPI: compatible save is missing object list %s; preparing an empty list\n",
			objectName.c_str());
	}
	if (preparationCheckpoint && !preparationCheckpoint())
	{
		return false;
	}
	bool objectPrepared = missingObjectList
			? gameManager->objectManager->
				prepareExactResourceBytes(
					objectName.empty()
						? CompatibleEmptyObjectListSourcePath
						: objectName,
					compatibleEmptyEntityListBytes(),
					preparedResources.object)
			: gameManager->objectManager->prepareLoad(
				objectName,
				preparedResources.object,
				true);
	preparedResources.objectFallbackUsed =
		objectPrepared && !objectName.empty() &&
		(missingObjectList || preparedResources.object.needsNormalization());
	if (!objectPrepared)
	{
		if (preparationCheckpoint && !preparationCheckpoint())
		{
			return false;
		}
		GameLog::write(
			"ScriptAPI: ignored unreadable object list %s; preparing an empty list\n",
			objectName.c_str());
		objectPrepared = gameManager->objectManager->
			prepareExactResourceBytes(
				CompatibleEmptyObjectListSourcePath,
				compatibleEmptyEntityListBytes(),
				preparedResources.object);
		preparedResources.objectFallbackUsed = objectPrepared;
		if (!objectPrepared)
		{
			failureMessage = u8"无法建立兼容的空物件清单";
			return false;
		}
	}
	if (preparationCheckpoint && !preparationCheckpoint())
	{
		return false;
	}
	if (!preparedResources.isValid())
	{
		failureMessage = u8"存档地图或实体资源准备不完整";
		return false;
	}
	return true;
}

bool saveGenerationCancellationRequested(
	const SaveGenerationPolicy& policy) noexcept
{
	if (!policy.cancellationRequested)
	{
		return false;
	}
	try
	{
		return policy.cancellationRequested();
	}
	catch (...)
	{
		return true;
	}
}

SaveGenerationResult prepareLoadGeneration(
	int index,
	const SaveGenerationPolicy& policy,
	std::string& preparedDirectory,
	std::string& failureMessage)
{
	std::string sourceDirectory = index == 0
		? std::string(INI_SAVE_FOLDER)
		: (index < 0 || index == SaveSlots::Automatic
			? std::string(SAVE_AUTO_FOLDER)
			: convert::formatString(SAVE_FOLDER, index));

	if (!validateSaveCompatibility(sourceDirectory, index == 0, failureMessage))
	{
		SaveGenerationResult result;
		result.error = SaveGenerationError::GameIniInvalid;
		result.errorPath = sourceDirectory + GLOBAL_INI;
		return result;
	}
	preparedDirectory = SAVE_CURRENT_FOLDER;
	File::DirectoryCopyLimits limits;
	limits.maximumFileCount = policy.limits.maximumFileCount;
	limits.maximumTotalBytes = policy.limits.maximumTotalBytes;
	limits.maximumSingleFileBytes = policy.limits.maximumSingleFileBytes;
	if (!File::overwriteDirectoryFiles(
			sourceDirectory,
			preparedDirectory,
			{ SAVE_LIST_FILE },
			policy.cancellationRequested,
			limits))
	{
		SaveGenerationResult result;
		result.error =
			saveGenerationCancellationRequested(policy)
				? SaveGenerationError::Cancelled
				: SaveGenerationError::PublicationFailed;
		result.sourceDirectory = sourceDirectory;
		result.destinationDirectory = preparedDirectory;
		result.errorPath = preparedDirectory;
		return result;
	}
	SaveGenerationResult result;
	result.sourceDirectory = sourceDirectory;
	result.destinationDirectory = preparedDirectory;
	return result;
}

GameLoading::LoadingTaskResult loadingFailure(
	const std::string& operation,
	const SaveGenerationResult& result)
{
	return GameLoading::LoadingTaskResult::failure(
		operation + ": " +
		SaveFileManager::DescribeSaveGenerationError(
			result.error) +
		(result.errorPath.empty()
			? std::string()
			: " (" + result.errorPath + ")"));
}
}

GameLoading::LoadingTaskResult ScriptAPI::finishPreparedGameLoad(
	const std::string& preparedDirectory,
	ScriptLoading::PreparedSaveResources& preparedResources,
	const std::function<bool()>& ownerCheckpoint)
{
	PreparedSaveLoadCallbacks preparedCallbacks{};
	preparedCallbacks.mapFolderName =
		preparedResources.mapFolderName;
	preparedCallbacks.npcFallbackUsed =
		preparedResources.npcFallbackUsed;
	preparedCallbacks.objectFallbackUsed =
		preparedResources.objectFallbackUsed;
	preparedCallbacks.commitMap =
		[this, &preparedResources](
			const std::function<void()>& beforeMutation,
			const std::function<bool()>& preparationCheckpoint)
		{
			return gameManager->map->commitPreparedLoadCandidate(
				std::move(preparedResources.map),
				beforeMutation,
				preparationCheckpoint);
		};
	preparedCallbacks.commitNpc =
		[this, &preparedResources](
			const std::function<bool()>& preparationCheckpoint)
		{
			return gameManager->npcManager->commitPreparedLoad(
				preparedResources.npc,
				true,
				{},
				preparationCheckpoint);
		};
	preparedCallbacks.commitObject =
		[this, &preparedResources](
			const std::function<bool()>& preparationCheckpoint)
		{
			return gameManager->objectManager->commitPreparedLoad(
				std::move(preparedResources.object),
				{},
				preparationCheckpoint);
		};
	const auto generationLoad =
		[this,
		 &preparedDirectory,
		 &preparedCallbacks](
			const std::string& generationDirectory,
			const std::function<bool()>& checkpoint)
		{
			const bool usePreparedResources =
				generationDirectory == preparedDirectory;
			return loadGameFromGeneration(
				generationDirectory,
				checkpoint,
				usePreparedResources,
				usePreparedResources,
				usePreparedResources
					? preparedCallbacks
					: PreparedSaveLoadCallbacks{});
		};
	return finishGameLoad(preparedDirectory, ownerCheckpoint, generationLoad);
}

bool ScriptAPI::loadGameAsync(int index)
{
	gameManager->clearLastLoadFailureMessage();
	if (engine == nullptr)
	{
		gameManager->setLastLoadFailureMessage(
			u8"游戏引擎尚未初始化，无法读档");
		return false;
	}
	if (engine->isApplicationQuitRequested())
	{
		return false;
	}
	SaveFileManager::OperationScope loadOperation;
	const SaveGenerationPolicy policy =
		createRuntimeSaveGenerationPolicy();
	std::string preparedDirectory;
	SaveGenerationResult preparationResult;
	PreparedSaveResources preparedResources;
	std::string resourcePreparationFailure;
	const std::string statusText = u8"读取游戏中";
	GameLoading::ExclusiveLoadingRunner::Worker worker =
		[this,
		 index,
		 &policy,
		 &preparedDirectory,
		 &preparationResult,
		 &preparedResources,
		 &resourcePreparationFailure](
			const GameLoading::LoadingCancellationToken& cancellationToken)
		{
			if (cancellationToken.isCancellationRequested())
			{
				return GameLoading::LoadingTaskResult::cancellation();
			}
			SaveGenerationPolicy workerPolicy =
				policy;
			workerPolicy.cancellationRequested =
				[cancellationToken]()
				{
					return cancellationToken.isCancellationRequested();
				};
			preparationResult = prepareLoadGeneration(
				index,
				workerPolicy,
				preparedDirectory,
				resourcePreparationFailure);
			if (preparationResult.error ==
				SaveGenerationError::Cancelled)
			{
				return GameLoading::LoadingTaskResult::cancellation(
					"Save preparation was cancelled.");
			}
			if (!preparationResult.succeeded())
			{
				return resourcePreparationFailure.empty()
					? loadingFailure(u8"存档复制失败", preparationResult)
					: GameLoading::LoadingTaskResult::failure(resourcePreparationFailure);
			}
			const std::function<bool()> preparationCheckpoint =
				[cancellationToken]()
				{
					return !cancellationToken.
						isCancellationRequested();
				};
			return prepareSaveResources(
					gameManager,
					preparedDirectory,
					preparedResources,
					preparationCheckpoint,
					resourcePreparationFailure)
				? GameLoading::LoadingTaskResult::success()
				: (cancellationToken.isCancellationRequested()
					? GameLoading::LoadingTaskResult::cancellation(
						"Save resource preparation was cancelled.")
					: GameLoading::LoadingTaskResult::failure(
						resourcePreparationFailure.empty()
							? std::string(u8"存档资源准备失败")
							: resourcePreparationFailure));
		};
	std::function<GameLoading::LoadingTaskResult(
		const std::function<bool()>&)> successFinalizer =
		[this,
		 &preparedDirectory,
		 &preparedResources](
			const std::function<bool()>& ownerCheckpoint)
		{
			return finishPreparedGameLoad(preparedDirectory, preparedResources, ownerCheckpoint);
		};
	const GameLoading::LoadingTaskResult result =
		runExclusiveLoadingTask(statusText, worker, successFinalizer);
	if (!result.succeeded())
	{
		GameLog::write(
			"ScriptAPI: async save load failed: %s\n",
			result.message.c_str());
		if (result.status == GameLoading::LoadingTaskStatus::Failed)
		{
			gameManager->setLastLoadFailureMessage(
				result.message.empty()
					? std::string(u8"读档失败，未提供详细原因")
					: result.message);
		}
		if (!preparedDirectory.empty())
		{
			discardPartialWorldAfterFailedCommit();
			if (!engine->isApplicationQuitRequested()) returnToTitle();
		}
	}
	else
	{
		gameManager->clearLastLoadFailureMessage();
	}
	return result.succeeded();
}

bool ScriptAPI::loadGameFromGeneration(
	const std::string& generationDirectory,
	const std::function<bool()>& ownerCheckpoint,
	bool allowMissingNpcList,
	bool allowMissingObjectList,
	const PreparedSaveLoadCallbacks& preparedCallbacks)
{
	try
	{
		if (!ownerCheckpointCanContinue(
				ownerCheckpoint))
		{
			return false;
		}
		SaveFileManager::CurrentPathScope generationPath(
			generationDirectory);
		if (!generationPath.valid())
		{
			gameManager->setLastLoadFailureMessage(
				u8"运行存档目录无效");
			return false;
		}
		if (!File::fileExist(
				SaveFileManager::CurrentPath() + GLOBAL_INI))
		{
			gameManager->setLastLoadFailureMessage(
				u8"运行存档目录缺少 game.ini");
			return false;
		}
		return loadCurrentGame(
			ownerCheckpoint,
			allowMissingNpcList,
			allowMissingObjectList,
			preparedCallbacks);
	}
	catch (...)
	{
		GameLog::write(
			"ScriptAPI: exception while loading generation %s\n",
			generationDirectory.c_str());
		gameManager->setLastLoadFailureMessage(
			u8"读档过程中发生未处理异常");
		return false;
	}
}

GameLoading::LoadingTaskResult
ScriptAPI::finishGameLoad(
	const std::string& preparedDirectory,
	const std::function<bool()>& ownerCheckpoint,
	const std::function<bool(
		const std::string& generationDirectory,
		const std::function<bool()>& ownerCheckpoint)>&
			generationLoadOverride)
{
	try
	{
		if (!ownerCheckpointCanContinue(ownerCheckpoint))
		{
			return GameLoading::LoadingTaskResult::cancellation();
		}
		const auto previousMapData =
			gameManager != nullptr && gameManager->map != nullptr
				? gameManager->map->data
				: nullptr;
		const bool loaded = generationLoadOverride
			? generationLoadOverride(
				preparedDirectory,
				ownerCheckpoint)
			: loadGameFromGeneration(
				preparedDirectory,
				ownerCheckpoint,
				true,
				true);
		if (!loaded)
		{
			if (!ownerCheckpointCanContinue(ownerCheckpoint))
			{
				gameManager->clearLastLoadFailureMessage();
				if (gameManager != nullptr &&
					gameManager->map != nullptr &&
					gameManager->map->data != previousMapData)
				{
					discardPartialWorldAfterFailedCommit();
					if (engine == nullptr ||
						!engine->isApplicationQuitRequested())
					{
						returnToTitle();
					}
				}
				return GameLoading::LoadingTaskResult::cancellation(
					"Save load was cancelled.");
			}
			GameLog::write(
				"ScriptAPI: save load failed; discarding the partial world and returning to title\n");
			const std::string failureMessage =
				gameManager->getLastLoadFailureMessage().empty()
					? std::string(u8"存档内容加载失败")
					: gameManager->getLastLoadFailureMessage();
			gameManager->setLastLoadFailureMessage(failureMessage);
			discardPartialWorldAfterFailedCommit();
			returnToTitle();
			return GameLoading::LoadingTaskResult::failure(
				failureMessage);
		}

		gameManager->resetAutomaticSave();
		ScopedGameInputRegistration::requestWorldControllerHint();
		return GameLoading::LoadingTaskResult::success();
	}
	catch (...)
	{
		GameLog::write(
			"ScriptAPI: save load threw; discarding the partial world and returning to title\n");
		gameManager->setLastLoadFailureMessage(
			u8"读档提交时发生未处理异常");
		discardPartialWorldAfterFailedCommit();
		returnToTitle();
		return GameLoading::LoadingTaskResult::failure(
			gameManager->getLastLoadFailureMessage(),
			std::current_exception());
	}
}

bool ScriptAPI::loadGame(int index)
{
	gameManager->clearLastLoadFailureMessage();
	if (engine == nullptr)
	{
		gameManager->setLastLoadFailureMessage(
			u8"游戏引擎尚未初始化，无法读档");
		return false;
	}
	if (!engine->isMainThread())
	{
		gameManager->setLastLoadFailureMessage(
			u8"读档必须在游戏主线程执行");
		GameLog::write(
			"ScriptAPI: save commit must run on the SDL main thread\n");
		return false;
	}
	if (engine->isApplicationQuitRequested())
	{
		return false;
	}
	presentSynchronousLoadingStatusFrame(u8"读取游戏中");
	SaveFileManager::OperationScope loadOperation;
	const SaveGenerationPolicy policy =
		createRuntimeSaveGenerationPolicy();
	std::string preparedDirectory;
	std::string resourcePreparationFailure;
	const SaveGenerationResult preparation =
		prepareLoadGeneration(
			index,
			policy,
			preparedDirectory,
			resourcePreparationFailure);
	if (!preparation.succeeded())
	{
		GameLog::write(
			"ScriptAPI: save preparation failed index=%d error=%s path=%s\n",
			index,
			SaveFileManager::DescribeSaveGenerationError(
				preparation.error),
			preparation.errorPath.c_str());
		gameManager->setLastLoadFailureMessage(
			!resourcePreparationFailure.empty() ? resourcePreparationFailure :
			std::string(u8"存档复制失败：") +
				SaveFileManager::DescribeSaveGenerationError(
					preparation.error) +
				(preparation.errorPath.empty()
					? std::string()
					: std::string(" (") + preparation.errorPath + ")"));
		if (!preparedDirectory.empty())
		{
			discardPartialWorldAfterFailedCommit();
			returnToTitle();
		}
		return false;
	}
	PreparedSaveResources preparedResources;
	if (!prepareSaveResources(
			gameManager,
			preparedDirectory,
			preparedResources,
			{},
			resourcePreparationFailure))
	{
		GameLog::write(
			"ScriptAPI: save resource preparation failed index=%d\n",
			index);
		gameManager->setLastLoadFailureMessage(
			resourcePreparationFailure.empty()
				? std::string(u8"存档资源准备失败")
				: resourcePreparationFailure);
		discardPartialWorldAfterFailedCommit();
		returnToTitle();
		return false;
	}
	const auto commitResult = finishPreparedGameLoad(preparedDirectory, preparedResources, {});
	if (!commitResult.succeeded())
	{
		GameLog::write(
			"ScriptAPI: save commit failed index=%d message=%s\n",
			index,
			commitResult.message.c_str());
		if (gameManager->getLastLoadFailureMessage().empty())
		{
			gameManager->setLastLoadFailureMessage(
				commitResult.message.empty()
					? std::string(u8"存档提交失败")
					: commitResult.message);
		}
		return false;
	}
	gameManager->clearLastLoadFailureMessage();
	return true;
}

bool ScriptAPI::loadCurrentGame(
	const std::function<bool()>& ownerCheckpoint,
	bool allowMissingNpcList,
	bool allowMissingObjectList,
	const PreparedSaveLoadCallbacks& preparedCallbacks)
{
	File::ResourceLookupScope resourceLookup;
	stopMusic();

	gameManager->initAllTime();
	gameManager->setPaused(true);
	FunctionScopeExit pauseCleanup(
		[this]()
		{
			gameManager->setPaused(false);
		});
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	if (!gameManager->global.load())
	{
		gameManager->setLastLoadFailureMessage(
			u8"存档状态文件 game.ini 无法读取或格式错误");
		return false;
	}
	gameManager->global.loadUiSettings();
	gameManager->goodsManager.configureLayout();
	gameManager->magicManager.configureLayout();
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}
	std::string tempNpcName = gameManager->global.data.npcName;
	std::string tempObjName = gameManager->global.data.objName;
	const bool savedRainShow = gameManager->global.data.rainShow;
	const std::string savedRainFile = gameManager->global.data.rainFile;
	if ((!tempNpcName.empty() &&
			!SaveFileManager::IsSafeEntityListFileName(tempNpcName)) ||
		(!tempObjName.empty() &&
			!SaveFileManager::IsSafeEntityListFileName(tempObjName)))
	{
		gameManager->setLastLoadFailureMessage(
			u8"存档包含不安全的 NPC 或物件清单路径");
		return false;
	}
	if (!SaveFileManager::AreEntityListFileNamesDistinct(
			tempNpcName,
			tempObjName))
	{
		gameManager->setLastLoadFailureMessage(
			u8"存档的 NPC 与物件清单使用了同一文件名");
		return false;
	}
	if (!loadMapWithFailurePolicy(
			gameManager->global.data.mapName,
			false,
			false,
			ownerCheckpoint,
			preparedCallbacks.commitMap,
			false,
			preparedCallbacks.mapFolderName,
			MapActorResetMode::ReplaceAllForSaveLoad))
	{
		if (!ownerCheckpointCanContinue(ownerCheckpoint))
		{
			return false;
		}
		gameManager->setLastLoadFailureMessage(
			std::string(u8"地图加载失败：") +
				gameManager->global.data.mapName);
		return false;
	}
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}
	gameManager->global.data.npcName = tempNpcName;
	gameManager->global.data.objName = tempObjName;
	// Loading a map stops its rain; a full save load must restore the saved
	// rain settings before rebuilding Weather below.
	gameManager->global.data.rainShow = savedRainShow;
	gameManager->global.data.rainFile = savedRainFile;
	std::string auxiliaryFailureReason;
	if (!gameManager->traps.load(&auxiliaryFailureReason))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible trap data: %s\n",
			auxiliaryFailureReason.c_str());
		std::string templateFailureReason;
		if (!gameManager->traps.loadInitialTemplate(
				&templateFailureReason))
		{
			GameLog::write(
				"ScriptAPI: initial trap template unavailable; using an empty trap table: %s\n",
				templateFailureReason.c_str());
			gameManager->traps.resetToEmpty();
		}
		if (!gameManager->traps.save())
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的机关数据");
			return false;
		}
	}

	gameManager->effectManager->freeResource();

	if (!gameManager->varList.load(&auxiliaryFailureReason))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible variable data: %s\n",
			auxiliaryFailureReason.c_str());
		gameManager->varList.clearExcept({});
		if (!gameManager->varList.save())
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的变量数据");
			return false;
		}
	}
	// Only legacy or damaged optional memo data needs normalization.
	bool memoNeedsNormalization = false;
	if (!gameManager->memo.load(true, &memoNeedsNormalization))
	{
		GameLog::write(
			"ScriptAPI: ignored unreadable optional memo data\n");
		gameManager->memo.clear();
	}
	if (memoNeedsNormalization && !gameManager->memo.save())
	{
		GameLog::write("ScriptAPI: could not normalize optional memo data\n");
	}

	std::string playerFailureReason;
	if (!gameManager->player->load(
			gameManager->global.data.characterIndex,
			&playerFailureReason))
	{
		GameLog::write(
			"ScriptAPI: incompatible player data; loading the initial template: %s\n",
			playerFailureReason.c_str());
		std::string templateFailureReason;
		if (!gameManager->player->loadInitialTemplate(
				gameManager->global.data.characterIndex,
				&templateFailureReason))
		{
			gameManager->setLastLoadFailureMessage(
				std::string(u8"玩家数据损坏，初始模板也无法读取：") +
					templateFailureReason);
			return false;
		}
		const Point fallbackPosition =
			gameManager->map->clampToWalkable(
				gameManager->player->getPosition());
		gameManager->player->forceBeginStand();
		gameManager->player->setPosition(
			fallbackPosition,
			false);
		gameManager->player->setOffset({ 0, 0 });
		gameManager->player->visible = true;
		if (!gameManager->player->save(
				gameManager->global.data.characterIndex))
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的玩家数据");
			return false;
		}
	}
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	if (!gameManager->magicManager.load(
			gameManager->global.data.characterIndex,
			&auxiliaryFailureReason))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible magic data: %s\n",
			auxiliaryFailureReason.c_str());
		// Defer attribute/equipment reconstruction until Goods has loaded, just
		// as on the successful Magic load path.
		gameManager->magicManager.freeResource();
		if (!gameManager->magicManager.save(
				gameManager->global.data.characterIndex))
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的武功数据");
			return false;
		}
	}

	if (!gameManager->goodsManager.load(
			gameManager->global.data.characterIndex,
			&auxiliaryFailureReason))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible goods data: %s\n",
			auxiliaryFailureReason.c_str());
		gameManager->goodsManager.clearItem(false);
		if (!gameManager->goodsManager.save(
				gameManager->global.data.characterIndex))
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的物品数据");
			return false;
		}
	}
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	if (!gameManager->partnerManager.load(
			gameManager->global.data.characterIndex,
			&auxiliaryFailureReason))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible partner data: %s\n",
			auxiliaryFailureReason.c_str());
		gameManager->partnerManager.clearCurrentPartners();
		if (!gameManager->partnerManager.save(
				gameManager->global.data.characterIndex))
		{
			gameManager->setLastLoadFailureMessage(
				u8"无法修复损坏的伙伴数据");
			return false;
		}
	}

	const std::string& npcListName =
		gameManager->global.data.npcName;
	const bool missingNpcList =
		allowMissingNpcList &&
		!npcOrObjectListExists(npcListName);
	bool npcFallbackUsed =
		preparedCallbacks.npcFallbackUsed ||
		(missingNpcList && !npcListName.empty());
	if (missingNpcList && !preparedCallbacks.commitNpc)
	{
		GameLog::write(
			"ScriptAPI: compatible save is missing NPC list %s; loading an empty list\n",
			npcListName.c_str());
	}
	bool npcLoaded = preparedCallbacks.commitNpc
		? preparedCallbacks.commitNpc(ownerCheckpoint)
		: (missingNpcList
			? gameManager->npcManager->
				loadExactResourceBytes(
					npcListName.empty()
						? CompatibleEmptyNpcListSourcePath
						: npcListName,
					compatibleEmptyEntityListBytes(),
					true,
					{},
					ownerCheckpoint)
			: gameManager->npcManager->load(
				npcListName,
				true,
				{},
				ownerCheckpoint));
	if (!npcLoaded && !preparedCallbacks.commitNpc &&
		ownerCheckpointCanContinue(ownerCheckpoint))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible NPC list %s; loading an empty list\n",
			npcListName.c_str());
		npcLoaded = gameManager->npcManager->
			loadExactResourceBytes(
				CompatibleEmptyNpcListSourcePath,
				compatibleEmptyEntityListBytes(),
				true,
				{},
				ownerCheckpoint);
		npcFallbackUsed = npcLoaded && !npcListName.empty();
	}
	if (!npcLoaded)
	{
		if (!ownerCheckpointCanContinue(ownerCheckpoint))
		{
			return false;
		}
		gameManager->setLastLoadFailureMessage(
			u8"兼容的空 NPC 清单提交失败");
		return false;
	}
	if (npcFallbackUsed &&
		!gameManager->npcManager->save(npcListName))
	{
		gameManager->setLastLoadFailureMessage(
			u8"无法修复损坏的 NPC 清单");
		return false;
	}

	const std::string& objectListName =
		gameManager->global.data.objName;
	const bool missingObjectList =
		allowMissingObjectList &&
		!npcOrObjectListExists(objectListName);
	bool objectFallbackUsed =
		preparedCallbacks.objectFallbackUsed ||
		(missingObjectList && !objectListName.empty());
	if (missingObjectList && !preparedCallbacks.commitObject)
	{
		GameLog::write(
			"ScriptAPI: compatible save is missing object list %s; loading an empty list\n",
			objectListName.c_str());
	}
	bool objectLoaded = preparedCallbacks.commitObject
		? preparedCallbacks.commitObject(ownerCheckpoint)
		: (missingObjectList
			? gameManager->objectManager->
				loadExactResourceBytes(
					objectListName.empty()
						? CompatibleEmptyObjectListSourcePath
						: objectListName,
					compatibleEmptyEntityListBytes(),
					{},
					ownerCheckpoint)
			: gameManager->objectManager->load(
				objectListName,
				{},
				ownerCheckpoint));
	if (!objectLoaded && !preparedCallbacks.commitObject &&
		ownerCheckpointCanContinue(ownerCheckpoint))
	{
		GameLog::write(
			"ScriptAPI: ignored incompatible object list %s; loading an empty list\n",
			objectListName.c_str());
		objectLoaded = gameManager->objectManager->
			loadExactResourceBytes(
				CompatibleEmptyObjectListSourcePath,
				compatibleEmptyEntityListBytes(),
				{},
				ownerCheckpoint);
		objectFallbackUsed =
			objectLoaded && !objectListName.empty();
	}
	if (!objectLoaded)
	{
		if (!ownerCheckpointCanContinue(ownerCheckpoint))
		{
			return false;
		}
		gameManager->setLastLoadFailureMessage(
			u8"兼容的空物件清单提交失败");
		return false;
	}
	if (objectFallbackUsed &&
		!gameManager->objectManager->save(objectListName))
	{
		gameManager->setLastLoadFailureMessage(
			u8"无法修复损坏的物件清单");
		return false;
	}
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	if (!gameManager->effectManager->load() &&
		!gameManager->effectManager->save())
	{
		gameManager->setLastLoadFailureMessage(
			u8"无法修复损坏的特效数据");
		return false;
	}

	if (gameManager->map->data != nullptr)
	{
		gameManager->map->createDataMap();
	}

	gameManager->weather->reset();

	gameManager->clearMenu();
	gameManager->loadScriptRuntimeState();
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	gameManager->weather->setFadeLum(gameManager->global.data.fadeLum);

	pauseCleanup.run();
	playMusic(gameManager->global.data.bgmName);
	if (!ownerCheckpointCanContinue(
			ownerCheckpoint))
	{
		return false;
	}

	gameManager->weather->setSnowVisible(gameManager->global.data.snowShow);
	if (gameManager->global.data.rainShow)
	{
		if (gameManager->global.data.rainFile.empty())
		{
			gameManager->weather->setRainWeather(wtLightning);
		}
		else
		{
			gameManager->weather->setRainWeather(wtCustomRain, gameManager->global.data.rainFile);
		}
	}

	gameManager->weather->setLum(gameManager->global.data.mainLum);
	gameManager->weather->setTime(gameManager->global.data.mapTime);
	gameManager->menu->applyLayoutByGameType();
	gameManager->menu->updateAfterGameLoad();

	setPlayerScn(false);

	// All load commits run on the owner thread after any prepare worker joins.
	gameManager->camera->snapToFollowTarget();
	gameManager->camera->differencePosition = { 0.0, 0.0 };
	int viewportWidth = 0;
	int viewportHeight = 0;
	engine->getWindowSize(viewportWidth, viewportHeight);
	if (!gameManager->map->warmVisibleTextures(
			viewportWidth,
			viewportHeight,
			gameManager->camera->position,
			ownerCheckpoint,
			8))
	{
		if (!ownerCheckpointCanContinue(ownerCheckpoint))
		{
			return false;
		}
		GameLog::write(
			"ScriptAPI: visible map texture warm-up was incomplete; continuing load\n");
	}

	return true;
}
