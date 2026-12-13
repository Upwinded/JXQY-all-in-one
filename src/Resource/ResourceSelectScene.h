#pragma once

#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../Component/FlatTextButton.h"
#include "../Element/Element.h"
#include "../Engine/WindowTypes.h"
#include "ResourceManager.h"
#include "ResourcePackList.h"
#include "FontCatalog.h"
#include "../Game/Menu/ControllerPromptPresenter.h"
#include "../Game/Menu/UIFocusManager.h"
#include "../Game/Loading/ExclusiveLoadingRunner.h"
#include "../Update/HttpsDownload.h"
#include "../Update/OnlineUpdateCatalog.h"
#include "../Update/ResourceDownloadPreparation.h"
#include "../Update/ResourceInstallTransaction.h"
#include "../Update/ResourcePackageArchive.h"
#include "../Game/GameManager/SavePackage.h"

struct SaveFileSelection;

class GamepadEssentialUITestAccess;
class GamepadSurfaceContractTestAccess;
class FontSelectionTestAccess;

class ResourceSelectScene : public Element
{
	friend class GamepadEssentialUITestAccess;
	friend class GamepadSurfaceContractTestAccess;
	friend class FontSelectionTestAccess;
public:
	explicit ResourceSelectScene(const std::string& preferredGameId = "");
	virtual ~ResourceSelectScene();

	static void cleanupProgramUpdateCacheAtStartup();
	bool canExitFromMainList() const;
	void freeResource();
	virtual void onChildCallBack(PElement child) override;

private:
	std::string preferredGameId;

	struct ResourceInstallConfirmationItem
	{
		std::string title;
		std::string version;
		std::string releaseNotes;
		std::string targetDirectoryName;
		bool replacing = false;
		std::uint64_t downloadSize = 0;
		std::size_t incrementalChainStartIndex = 0;
		OnlineUpdate::ResourceDownloadPlan::ArtifactKind artifactKind =
			OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Full;
	};

	struct ResourceInstallConfirmation
	{
		std::string requestedGameId;
		std::string collectionRoot;
		std::uint64_t totalDownloadBytes = 0;
		bool requestedResourceInstalled = false;
		bool requestedVersionMatches = false;
		OnlineUpdate::RequestedResourceDownloadMode requestedDownloadMode =
			OnlineUpdate::RequestedResourceDownloadMode::IfNeeded;
		bool includesCommon = false;
		bool updateInstalled = false;
		std::size_t completedItems = 0;
		std::uint64_t completedBytes = 0;
		OnlineUpdate::InstalledResourceRootMap installedResourceRoots;
		std::vector<OnlineUpdate::ResourceInstallTarget> targets;
		std::vector<ResourceInstallConfirmationItem> items;
		std::map<std::filesystem::path, std::uint64_t> partialDownloadFiles;
	};

	enum class ResourceInstallOperation
	{
		OnlineDownload,
		ResourceImport,
		ProgramDownload,
		ResourceRemoval,
		SaveManagement,
		SaveTransfer
	};

	enum class ResourceInstallProgressStage
	{
		Downloading,
		ValidatingAndExtracting,
		Staging
	};

	enum class ResourcePackageImportKind
	{
		Full,
		Incremental
	};

	enum class ResourceImportWorkerStage
	{
		PreparingArchive,
		MaterializingIncremental
	};

	struct ResourceInstallWorkerResult
	{
		bool includesCommon = false;
		ResourceInstallOperation operation =
			ResourceInstallOperation::OnlineDownload;
		std::atomic<std::uint64_t> completedBytes{ 0 };
		std::atomic<std::size_t> packageIndex{ 0 };
		std::atomic<ResourceInstallProgressStage> progressStage{
			ResourceInstallProgressStage::Downloading };
		std::size_t packageCount = 0;
		std::uint64_t totalBytes = 0;
		OnlineUpdate::ResourceDownloadPreparationResult preparation;
		OnlineUpdate::CommonDownloadPreparationResult commonPreparation;
		OnlineUpdate::ProgramDownloadPreparationResult programPreparation;
		OnlineUpdate::ResourcePackageArchiveResult programPackageResult;
		OnlineUpdate::ImportedResourcePackageArchiveResult importedPackage;
		OnlineUpdate::ResourcePackageArchiveResult importedMaterialization;
		ResourceImportWorkerStage resourceImportStage =
			ResourceImportWorkerStage::PreparingArchive;
		std::string preparedProgramPath;
		std::string programFailureMessage;
		bool programReady = false;
		OnlineUpdate::ResourceInstallTransactionResult transaction;
		SavePackage::Package savePackage;
	};

	enum class ResourceInstallDialogState
	{
		Hidden,
		ChoosingImportType,
		Confirming,
		BrowsingSaves,
		ConfirmingSaveRemoval,
		ChoosingSaveExport,
		ConfirmingSaveImport,
		SelectingSaveFile,
		TransferringSaves,
		Downloading,
		Cancelling,
		ChoosingDownloadRetention,
		ReadyToRestart,
		Completed,
		Failed
	};

	virtual bool onInitial();
	void onRun() override;
	virtual void onDraw();
	virtual void onDrawEnd() override;
	virtual void onExit();
	virtual bool onHandleEvent(AEvent& event);
	bool onHandleMouseWheel(AEvent& event) override;
	bool onPointerInteractionCanceled(EventTouchID pointerId) override;
	void onAllPointerInteractionsCanceled() override;
	virtual bool onHandleUIAction(UIAction action) override;
	virtual void onWindowResize(int width, int height) override;

	void createControls();
	void buildResourceList();
	void rebuildResourceEntries();
	void sortResourceEntriesByDisplayOrder(std::size_t firstEntry);
	void sortResourceEntriesAfterCatalogMerge(std::size_t firstOnlineEntry);
	void updateSelectedResourceDetails(int selectedIndex);
	void beginOnlineCatalogCheck();
	void pollOnlineCatalogCheck();
	void finishOnlineCatalogCheck(
		const GameLoading::ExclusiveLoadingCompletion& completion);
	void presentPendingProgramUpdateDialog();
	void refreshCheckUpdatesButton();
	void refreshProgramActionButton();
	void exitApplication();
	void activateCheckUpdatesButton();
	void activateProgramActionButton();
	void refreshOnlineActionButton();
	void refreshResourceManagementButtons();
	void showResourcePackageImportMenu();
	void beginResourcePackageImportSelection(ResourcePackageImportKind kind);
	void pollResourcePackageImportSelection();
	void beginResourcePackageImportPreparation(const std::string& archivePath);
	bool buildResourceImportConfirmation(
		const OnlineUpdate::ImportedResourcePackageMetadata& package,
		ResourcePackageImportKind kind,
		ResourceInstallConfirmation& confirmation,
		std::string& errorText) const;
	void startConfirmedResourceImport();
	bool cleanupPendingResourceImportWorkspace();
	bool beginResourceDownloadConfirmation(bool promptedByEntry = false);
	void beginInstalledUpdateConfirmation();
	void showResourceDownloadConfirmation(ResourceInstallConfirmation confirmation, bool promptedByEntry);
	void activateResourceDialogBack();
	void beginProgramDownloadConfirmation();
	void beginResourceRemovalConfirmation();
	void beginSaveManagement();
	void chooseSaveExport();
	void selectSaveFile(bool exporting);
	void pollSaveFileSelection();
	void startSaveTransfer(const std::string& path);
	void finishSaveTransfer(const GameLoading::ExclusiveLoadingCompletion& completion);
	bool resolveSaveTransferGame(const std::string& saveNamespace,
		const std::string& gameId = "");
	std::filesystem::path saveTransferRoot() const;
	bool saveImportOverwrites() const;
	void executeResourceRemoval();
	void executeSaveRemoval();
	void activateResourceDialogPrimary();
	void activateResourceDialogSecondary();
	bool buildResourceInstallConfirmation(
		int selectedIndex,
		ResourceInstallConfirmation& confirmation,
		std::string& errorText,
		bool forceReinstallIfCurrent = true) const;
	bool buildPlannedResourceConfirmation(
		const OnlineUpdate::ResourceDownloadPlan& plan, bool considerCommon,
		ResourceInstallConfirmation& confirmation, std::string& errorText) const;
	void startConfirmedResourceDownload();
	void startPreparedProgramUpdate();
	void pollResourceInstall();
	void finishResourceInstall(
		const GameLoading::ExclusiveLoadingCompletion& completion);
	void cancelResourceInstall();
	void showDownloadRetentionChoice();
	void finishDownloadCancellation(bool clearFiles);
	void dismissResourceInstallDialog();
	void refreshResourceInstallDialogControls();
	void moveResourceInstallConfirmationPage(int offset);
	int resourceInstallItemsPerPage() const;
	void configureFocus();
	bool navigateResourceSelection(UIFocusDirection direction);
	void moveSelection(int offset);
	void confirmSelection();
	void enterSelectedResource(int selectedIndex);
	void hideSemanticFocus();
	bool restoreSemanticFocus();
	void updateFocusPresentation();
	void synchronizeSemanticFocusWithInput();
	bool shouldShowControllerPrompts() const;
	ControllerPromptDrawOptions controllerPromptOptions() const;
	void loadSceneImages();
	void updateLayout(int width, int height);
	void updateControlLayout();
	void showCheatHelp(bool keepSemanticFocus);
	void hideCheatHelp(bool keepSemanticFocus);
	void showExternalResourceDialog(bool keepSemanticFocus);
	void hideExternalResourceDialog(bool keepSemanticFocus);
	void confirmExternalResourceDialog();
	void showDisplaySettings(bool keepSemanticFocus);
	void hideDisplaySettings(bool keepSemanticFocus);
	void refreshDisplaySettingsOptions();
	void rebuildDisplayResolutionOptions();
	void cycleDisplaySetting(int row, int offset);
	void applyPendingDisplaySettings();
	void resetPendingDisplaySettings();
	void clearDownloadCache();
	static bool cleanupProgramUpdateCache();
	void setDisplaySettingsControlsVisible(bool visible);
	void updateDisplaySettingsControlLayout();
	int firstDisplaySettingsRow() const;
	void setMainControlsAvailable(bool available);
	Rect getExitButtonRect() const;
	Rect getCheatHelpButtonRect() const;
	Rect getCheckUpdatesButtonRect() const;
	Rect getDisplaySettingsButtonRect() const;
	Rect getProgramActionButtonRect() const;
	Rect getHeaderTitleRect() const;
	Rect getOnlineActionButtonRect() const;
	Rect getResourceRemoveButtonRect() const;
	Rect getSaveManagementButtonRect() const;
	Rect getDisplaySettingsRowValueRect(int row) const;
	Rect getDisplaySettingsPreviousButtonRect(int row) const;
	Rect getDisplaySettingsNextButtonRect(int row) const;
	Rect getDisplaySettingsApplyButtonRect() const;
	Rect getDisplaySettingsDefaultButtonRect() const;
	Rect getDisplaySettingsClearCacheButtonRect() const;
	Rect getDisplaySettingsBackButtonRect() const;
	int getDialogAvailableHeight() const;
	Rect getCheatHelpDialogRect() const;
	Rect getCheatHelpCloseButtonRect() const;
	Rect getExternalResourceDialogRect() const;
	Rect getExternalResourceConfirmButtonRect() const;
	Rect getExternalResourceCancelButtonRect() const;
	Rect getResourceInstallDialogRect() const;
	static FlatTextButtonStyle makeHeaderActionButtonStyle(bool enabled = true);
	struct InstallButtonLayout;
	InstallButtonLayout getInstallButtonLayout() const;
	void configureInstallDialogFocus();
	Rect getResourceInstallPrimaryButtonRect() const;
	Rect getResourceInstallPreviousPageButtonRect() const;
	Rect getExternalLinkRect(int index) const;
	Rect getEnableExternalButtonRect() const;
	Rect getExternalResourcePathHintRect() const;
	Rect getCreditsTextAreaRect() const;
	Rect getScrollbarRect() const;
	void openExternalLink(int index);
	// 移动端"外部资源"开关点击处理：只有实际授权成功后才显示并保存为开启。
	void toggleExternalResources();
	void completeExternalPermissionRequest(bool permissionGranted);
	void refreshExternalResourcePresentation();
	void refreshExternalResourceDirectoryPath();
	// 实际执行外部资源重扫并刷新列表/焦点。
	void performExternalRescan();
	void drawBackground(int width, int height);
	void drawPanel();
	void drawDisplaySettingsPage();
	void drawCheatHelpOverlay();
	void drawExternalResourceOverlay();
	void drawResourceInstallOverlay();
	int layoutDetailTitle(int width);
	void drawResourceDetails();
	void drawInlineResourceDescription(const Rect& area, unsigned int color);
	void updateDescriptionScrollbar(const Rect& area, int page, int pageCount);
	bool handleResourceDescriptionTouch(AEvent& event);
	void turnInlineResourceDescriptionPage(int offset);
	void drawCover();
	void drawTextLine(const std::string& text, int x, int y, int fontSize,
		unsigned int color, int maxWidth, int minimumFontSize = 10);
	void drawWrappedDescription(const std::string& text, const Rect& target,
		int fontSize, unsigned int color);

	struct CachedTextImage
	{
		_shared_image image = nullptr;
		int width = 0;
		int height = 0;
	};

	struct SingleTextCache
	{
		std::string key;
		CachedTextImage value;
	};

	const CachedTextImage* getCachedTextImage(const std::string& text, int fontSize,
		unsigned int color, int maxWidth, int minimumFontSize, SingleTextCache* single = nullptr);
	void drawCenteredText(const std::string& text, int centerX, int y, int fontSize,
		unsigned int color, int maxWidth = -1, int minimumFontSize = 14, SingleTextCache* single = nullptr);

	static constexpr int ResourcePackItemHeight = 104;
	static constexpr int CompactMobileResourcePackItemHeight = 88;

	struct SelectedResourceDetails
	{
		int packIndex = -1;
		int localPackIndex = -1;
		std::string name;
		int titleWidth = 0;
		int titleFontSize = 0;
		int titleLineHeight = 0;
		UTime titleStartTime = 0;
		std::vector<std::string> titleLines;
		std::string resourceId;
		std::string version;
		std::string author;
		std::string releaseDate;
		std::string runStatus;
		std::string description;
		std::vector<std::string> descriptionLines;
		int descriptionWidth = 0;
		int descriptionPage = 0;
		int descriptionRows = 1;
		int descriptionPageCount = 1;
		std::string onlineVersion;
		bool onlineAvailable = false;
		bool onlineOnly = false;
		bool onlineVersionMatches = false;
		bool localVersionNewerThanOnline = false;
		bool hasPendingOnlineArtifacts = false;
		bool onlineRequiresNewerEngine = false;
		bool wasRecentlySelected = false;
		bool descriptionLoadedFromPack = false;
		bool coverLoadedFromPack = false;
	};

	struct ResourceSelectionEntry
	{
		int localPackIndex = -1;
		std::string gameId;
		std::string title;
		std::string author;
		std::string localVersion;
		std::string onlineVersion;
		std::string releaseNotes;
		std::string configurationErrorText;
		bool onlineAvailable = false;
		bool localVersionNewerThanOnline = false;
		bool hasPendingOnlineArtifacts = false;
		bool requiresNewerEngine = false;
		bool onlineRequiresNewerEngine = false;
		bool wasRecentlySelected = false;
		bool configurationError = false;

		bool isOnlineOnly() const noexcept
		{
			return localPackIndex < 0 && !configurationError;
		}
	};

	struct CatalogCheckWorkerResult
	{
		using Endpoint = OnlineUpdate::CatalogMirrorSelectionResult;

		Endpoint resource;
		Endpoint application;
	};

	enum class CatalogCheckState
	{
		NotChecked,
		Checking,
		Ready,
		Failed
	};

	std::map<std::string, CachedTextImage> textCache;
	SingleTextCache installProgressCache;
	_shared_image backgroundImage = nullptr;
	_shared_image itemFrameImage = nullptr;
	_shared_image selectedItemFrameImage = nullptr;
	_shared_image detailCoverImage = nullptr;
	std::shared_ptr<ResourcePackList> resourceList;
	std::shared_ptr<FlatTextButton> exitButton;
	std::shared_ptr<FlatTextButton> cheatHelpButton;
	std::shared_ptr<FlatTextButton> checkUpdatesButton;
	std::shared_ptr<FlatTextButton> programActionButton;
	std::shared_ptr<FlatTextButton> onlineActionButton;
	std::shared_ptr<FlatTextButton> resourceRemoveButton;
	std::shared_ptr<FlatTextButton> saveManagementButton;
	std::shared_ptr<FlatTextButton> saveExportButton;
	std::shared_ptr<FlatTextButton> saveImportButton;
	std::shared_ptr<FlatTextButton> displaySettingsButton;
	static constexpr int FontSettingsRow = 4;
	static constexpr int AutomaticUpdateCheckSettingsRow = FontSettingsRow + 1;
#if defined(__MOBILE__)
	static constexpr int FirstDisplaySettingsRow = FontSettingsRow;
#else
	static constexpr int FirstDisplaySettingsRow = 0;
#endif
#if defined(__ANDROID__)
	static constexpr int AndroidExitSettingsRow = AutomaticUpdateCheckSettingsRow + 1;
	static constexpr int DisplaySettingsRowCount = AndroidExitSettingsRow + 1;
	bool pendingCloseAndroidProcessOnExit = false;
#else
	static constexpr int DisplaySettingsRowCount = AutomaticUpdateCheckSettingsRow + 1;
#endif
	bool pendingAutomaticUpdateCheckEnabled = true;
	std::array<std::shared_ptr<FlatTextButton>, DisplaySettingsRowCount>
		displaySettingsPreviousButtons;
	std::array<std::shared_ptr<FlatTextButton>, DisplaySettingsRowCount>
		displaySettingsNextButtons;
	std::vector<ResourceFonts::FontChoice> fontChoices;
	std::string pendingFontId;
	std::shared_ptr<FlatTextButton> displaySettingsApplyButton;
	std::shared_ptr<FlatTextButton> displaySettingsDefaultButton;
	std::shared_ptr<FlatTextButton> displaySettingsClearCacheButton;
	std::shared_ptr<FlatTextButton> displaySettingsBackButton;
	std::shared_ptr<FlatTextButton> cheatHelpCloseButton;
	PElement descriptionFocusArea;
	std::shared_ptr<FlatScrollbar> descriptionScrollbar;
	std::shared_ptr<FlatTextButton> externalResourceConfirmButton;
	std::shared_ptr<FlatTextButton> externalResourceCancelButton;
	std::shared_ptr<FlatTextButton> resourceInstallPrimaryButton;
	std::shared_ptr<FlatTextButton> resourceInstallSecondaryButton;
	std::shared_ptr<FlatTextButton> resourceInstallBackButton;
	std::shared_ptr<FlatTextButton> resourceInstallPreviousPageButton;
	std::shared_ptr<FlatTextButton> resourceInstallNextPageButton;
	std::shared_ptr<FlatTextButton> enableExternalButton;
	std::vector<std::shared_ptr<FlatTextButton>> externalLinkButtons;
	UIFocusManager focusManager;
	ControllerPromptTextureCache controllerPromptTextureCache;
	int startY = 120;
	int startX = 80;
	int contentWidth = 0;
	int listHeight = 0;
	int panelX = 0;
	int panelY = 0;
	int panelWidth = 0;
	int panelHeight = 0;
	int panelPadding = 32;
	int minimumListHeight = 104;
	int narrowDetailHeight = 96;
	int detailGap = 12;
	Rect resourceListArea = { 0, 0, 0, 0 };
	Rect detailArea = { 0, 0, 0, 0 };
	Rect detailTitleArea = { 0, 0, 0, 0 };
	Rect detailBodyArea = { 0, 0, 0, 0 };
	Rect inlineDescriptionArea = {};
	EventTouchID descriptionTouchId = TOUCH_UNTOUCHEDID;
	Point descriptionTouchStart = {};
	Rect coverArea = { 0, 0, 0, 0 };
	bool wideDetailLayout = false;
	bool compactVerticalLayout = false;
	bool compactMobileLayout = false;
	SelectedResourceDetails selectedDetails;
	bool semanticFocusVisible = false;
	bool dispatchingKeyboardUIAction = false;
	bool keyboardSemanticFocus = false;
	bool cheatHelpVisible = false;
	bool externalResourceDialogVisible = false;
	bool displaySettingsVisible = false;
	std::vector<DesktopDisplayInfo> desktopDisplays;
	std::vector<DesktopDisplayResolution> displayResolutionOptions;
	DesktopDisplaySettings pendingDisplaySettings;
	std::string displaySettingsStatusText;
	std::vector<ResourceSelectionEntry> resourceEntries;
	OnlineUpdate::Catalog onlineCatalog;
	OnlineUpdate::Catalog onlineApplicationCatalog;
	OnlineUpdate::CatalogMirrorSources onlineResourceCatalogSources;
	OnlineUpdate::CatalogMirrorSources onlineApplicationCatalogSources;
	std::unique_ptr<GameLoading::ExclusiveLoadingRunner> catalogCheckRunner;
	std::shared_ptr<CatalogCheckWorkerResult> catalogCheckWorkerResult;
	CatalogCheckState catalogCheckState = CatalogCheckState::NotChecked;
	std::size_t installedUpdateCount = 0;
	std::string installedUpdateNotice;
	std::string catalogStatusText;
	bool programUpdateDialogPending = false;
	ResourceInstallDialogState resourceInstallDialogState =
		ResourceInstallDialogState::Hidden;
	ResourceInstallOperation resourceInstallOperation =
		ResourceInstallOperation::OnlineDownload;
	ResourceInstallConfirmation pendingResourceInstall;
	ResourceManager::ResourceRemovalPlan pendingResourceRemoval;
	ResourceManager::ResourceRemovalSavePolicy pendingResourceRemovalSavePolicy =
		ResourceManager::ResourceRemovalSavePolicy::Unselected;
	std::vector<ResourceManager::SaveNamespaceInfo> saveNamespaceEntries;
	int selectedSaveNamespaceIndex = 0;
	enum class SaveTransferAction
	{
		Inspect,
		Export,
		Import
	};
	SaveTransferAction saveTransferAction = SaveTransferAction::Inspect;
	SavePackage::GameIdentity saveTransferGame;
	std::shared_ptr<SavePackage::Package> pendingSavePackage;
	std::shared_ptr<SaveFileSelection> saveFileSelection;
	std::vector<int> saveExportSlots;
	int selectedTransferSlot = 0;
	bool saveImportWillOverwrite = false;
	std::unique_ptr<GameLoading::ExclusiveLoadingRunner>
		resourceInstallRunner;
	std::shared_ptr<ResourceInstallWorkerResult>
		resourceInstallWorkerResult;
	std::string pendingProgramPackagePath;
	std::string resourceInstallDialogMessage;
	int resourceInstallConfirmationPage = 0;
	bool pendingDownloadUsesMeteredNetwork = false;
	bool pendingMeteredDownloadConfirmed = false;
	bool manualResourceDownloadCancellation = false;
	bool resourceUpdatePromptedByEntry = false;
	bool resourcePackageImportSelectionPending = false;
	ResourcePackageImportKind resourcePackageImportKind =
		ResourcePackageImportKind::Full;
	OnlineUpdate::ImportedResourcePackageMetadata pendingImportedPackage;
	enum class ExternalResourcePresentationState
	{
		Disabled,
		PermissionRequired,
		WaitingForPermission,
		Enabled
	};
	ExternalResourcePresentationState externalResourcePresentationState =
		ExternalResourcePresentationState::Disabled;
	std::string externalResourceDirectoryPath;
	// 移动端：开关跳转权限设置页后，等待 Activity 明确报告授权流程完成。
	bool pendingExternalRescan = false;
};
