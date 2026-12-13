#pragma once

#include <functional>
#include <optional>
#include <QMainWindow>
#include <QAction>
#include <QMdiSubWindow>
#include <QLabel>
#include <QStringList>
#include <QDragEnterEvent>
#include <QHash>
#include <QPointer>
#include <QSet>
#include "AssetsPathSwitchParticipant.h"
#include "CloseTransactionParticipant.h"
#include "ThemeManager.h"
#include "../core/GameProfile.h"
#include "../core/DesktopFileAssociationManager.h"
#include "../core/ProjectManager.h"
#include "../core/ProjectDocumentRegistry.h"
#include "../core/SavedSceneLaunchPreparation.h"

namespace Ui
{
class MainWindow;
}

class QActionGroup;
class QDockWidget;
class QMenu;
class QStackedWidget;
class QUndoStack;
class ProjectExplorerWidget;
class DesktopRunPanel;
class DesktopRunSessionCoordinator;
class ScriptEditorWindow;
class StoryGraphWindow;
class MapEditorWindow;
class MapFileEditor;
class MagicEditorWindow;
class GoodsShopEditorWindow;
class DialogueEditorWindow;
class NpcDataEditorWindow;
class MenuEditorWindow;
class ImageEditorWindow;
class BatchConvertWindow;
struct ProjectDocumentSessionState;
struct ProjectAssetMigrationContext;
struct StoryGraphNode;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr, const QString& initialProjectPath = {});
    ~MainWindow();

    // Programmatic counterpart of the resources-directory action. The change
    // is committed only when every open editor accepts and resolves it.
    bool requestAssetsPathChange(const QString& path);
    bool requestActiveResourcePackChange(
        const QString& resourcePackId,
        const QString& resourcePackEntryKey = QString());
    bool createProject(const QString& filePath);
    bool createProject(
        const QString& filePath,
        const ProjectResourceConfiguration& resourceConfiguration);
    bool applyProjectResourceConfiguration(
        const ProjectResourceConfiguration& resourceConfiguration);
    bool openProject(const QString& filePath);
    bool openStartupFileArguments(const QStringList& fileArguments);
#ifdef JXQY_EDITOR_ENABLE_TEST_HOOKS
    std::function<void(const PreparedSavedSceneLaunch&)> inspectPlaytestLaunch;
#endif
    void repairDesktopFileAssociations();
    // Called after QApplication::exec() returns. This performs only
    // non-blocking process/thread stop requests before process-exit policy is
    // evaluated.
    void prepareForApplicationExit();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onProjectRuntimeConfiguration();
    void onBatchConvert();
    void onExportAndroidExternalResource();
    void onOpenImageEditor();
    void onOpenMapEditor();
    void onOpenMenuEditor();
    void onOpenScriptEditor();
    void onOpenMagicEditor();
    void onOpenGoodsShopEditor();
    void onOpenDialogueEditor();
    void onOpenNpcDataEditor();
    void onOpenResourceProfileEditor();
    void onCheckAssetReferences();
    void onFindProjectScripts();
    void onSetAssetsPath();
    void onSelectGame();
    void onNewGame();
    void onImportGame();
    void onFileAssociations();
    void onOpenAboutDialog();
    void onSubWindowActivated(QMdiSubWindow* window);
    void onUndoCurrentDocument();
    void onRedoCurrentDocument();
    void onCloseCurrentWindow();
    void onOpenRecentFile();
    void onClearRecentFiles();
    void onDarkTheme();
    void onLightTheme();
    void onThemeChanged(ThemeManager::Theme theme);
    void onLanguageSelected();
    bool openFileByType(const QString& fileName);

private:
    template<typename Editor>
    std::optional<bool> openInEmptyEditor(const QString& path, bool (Editor::*open)(const QString&));
    struct PreparedAssetsPathSwitch
    {
        AssetsPathSwitchParticipant* participant = nullptr;
        AssetsPathSwitchParticipant::Decision decision =
            AssetsPathSwitchParticipant::Decision::Cancelled;
        QString originalPath;
        QString targetPath;
    };

    struct PreparedEditorClose
    {
        CloseTransactionParticipant* participant = nullptr;
        ClosePlan plan;
        QPointer<QMdiSubWindow> subWindow;
    };

    void updateRecentFileActions();
    void addRecentFile(const QString& fileName);
    QMdiSubWindow* createMdiSubWindow(
        QWidget* widget,
        const QString& title,
        bool authoringSurface = true);
    void setupProjectExplorer();
    void setupWorkspaceHome();
    void setupWorkspaceActions();
    void showProfilePage(bool publishing, bool exportNow = false);
    void openProfileText(const QString& path);
    bool manageGames(const QString& root);
    bool createGame(const QString& root);
    bool importGame(const QString& root);
    bool enterAddedGame(const QString& root, const QString& id, const QString& target);
    bool deleteGame(const ResourcePackSelection& game);
    QString gameName() const;
    void updateWorkspaceHome();
    void setupDesktopRun();
    void compactDesktopRunDock();
    bool hasPlayableDirectory() const;
    void refreshDesktopRunProjectContext();
    struct PlaytestTarget
    {
        QString actionText;
        QString description;
        std::function<void()> launch;
    };
    PlaytestTarget currentPlaytestTarget();
    void refreshPlaytestTargetPresentation();
    void populateSceneMenu(QMenu* menu);
    void updateDesktopRunActionStates();
    ProjectRuntimeConfiguration playtestConfiguration() const;
    QString directorySettingsKey() const;
    void rememberCatalogSelection(QWidget* editor);
    QString lastCatalogPath(bool magic) const;
    void openMapDialogue(bool chooseMap);
    QString recentFilesSettingsKey() const;
    bool confirmPendingEdits(const QString& exportRoot, QWidget* excluded = nullptr);
    static QList<ProjectDocumentState> editorDocuments(QWidget* editor);
    bool prepareDependencyChange(const QByteArray& manifestBytes);
    bool confirmDependencyIssues(const QString& operation);
    void refreshDependencyDocuments(const ProjectDocumentSessionState& session);
    void finishDependencyReload();
    void refreshGameIdentity();
    void rememberDirectoryDocuments();
    std::optional<ProjectScene> chooseDirectoryPlaytestScene(
        const QString& knownMap = {}, const MapFileEditor* loadedMap = nullptr,
        const QPoint& preferredStart = QPoint(-1, -1), std::optional<ProjectDocumentType> currentList = {});
    MapEditorWindow* openSceneMap(const QString& mapPath) const;
    bool useOpenSceneLists(ProjectScene& scene) const;
    std::optional<ProjectScene> defaultContentPlaytestScene(const QString& title);
    SavedSceneLaunchPreparationResult preparePlaytestLaunch(
        const ProjectScene& scene, EditorRun::TargetKind targetKind,
        const QList<DesktopRunDocumentSnapshot>& snapshots) const;
    ProjectDocumentRegistry desktopRunDocumentRegistry() const;
    QList<DesktopRunDocumentSnapshot>
        desktopRunDocumentSnapshots(ProjectScene* currentScene = nullptr) const;
    void chooseDesktopGameExecutable();
    void playtestActiveTarget();
    bool runSavedScene(const QString& sceneId);
    bool runCurrentMap(MapEditorWindow* window, const QPoint& startTile = QPoint(-1, -1));
    bool runCurrentEntityList(NpcDataEditorWindow* window);
    bool runCurrentScript(ScriptEditorWindow* window);
    bool runCurrentMagic(MagicEditorWindow* window);
    bool runCurrentGoodsShop(GoodsShopEditorWindow* window);
    bool runCurrentDialogue(DialogueEditorWindow* window);
    void restorePlaytestEditingPosition();
    void showStoryGraph(ScriptEditorWindow* window);
    bool refreshStoryGraphAnalysis(bool showErrors);
    bool openStoryGraphSourceLocation(
        const StoryGraphNode& node);
    bool desktopRunPrerequisitesReady(
        const QString& failureTitle);
    bool startPreparedDesktopRunTarget(
        SavedSceneLaunchPreparationResult preparation,
        const QString& failureTitle,
        const QString& preparingStatus);
    bool currentTargetVirtualPath(
        const QString& absolutePath,
        const QString& activeContentRoot,
        QString& virtualPath,
        QString& diagnosticCode) const;
    bool currentPlayableTargetVirtualPath(
        const QString& absolutePath,
        const QString& activeContentRoot,
        QString& virtualPath,
        QString& diagnosticCode) const;
    void clearDesktopRunSessionSelection();
    void synchronizeStoryGraphRuntimeTraceSession();
    bool openDesktopRunSourceLocation(
        const QString& sessionId,
        const QString& virtualPath,
        quint32 line,
        quint32 column);
    QString desktopExecutableErrorText(
        int errorValue) const;
    void showPlaytestProblem(
        const QString& title,
        const QString& message,
        const QString& details = QString());
    void refreshProjectWorkspace();
    void refreshProjectDocumentList();
    void configureScriptDocumentWindow(
        ScriptEditorWindow* window, QMdiSubWindow* subWindow);
    void configureMapDocumentPaths(MapEditorWindow* window);
    void configureMapDocumentWindow(
        MapEditorWindow* window, QMdiSubWindow* subWindow);
    void configureMagicDocumentWindow(
        MagicEditorWindow* window, QMdiSubWindow* subWindow);
    void configureContentAuthoring(MagicEditorWindow* window);
    void configureContentAuthoring(GoodsShopEditorWindow* window);
    void configureContentAuthoring(DialogueEditorWindow* window);
    bool prepareContentFileMutation(const QString& ownerPath, const QStringList& paths, QString& error);
    void refreshContentFileDocuments(QWidget* owner, const QStringList& paths);
    void handleResourceAction(const QString& action, const QString& source, const QString& relative);
    void openContentReference(const QString& path, int line);
    void editBoundScript(const QString& path, QWidget* propertyDialog);
    void configureGoodsShopDocumentWindow(
        GoodsShopEditorWindow* window, QMdiSubWindow* subWindow);
    void configureDialogueDocumentWindow(
        DialogueEditorWindow* window, QMdiSubWindow* subWindow);
    void configureNpcDataDocumentWindow(
        NpcDataEditorWindow* window, QMdiSubWindow* subWindow);
    void configureMenuDocumentWindow(
        MenuEditorWindow* window, QMdiSubWindow* subWindow);
    void configureImageDocumentWindow(
        ImageEditorWindow* window, QMdiSubWindow* subWindow);
    bool canDocumentWindowAdoptPath(
        QWidget* owner,
        const QString& currentFilePath,
        const QString& targetFilePath);
    void synchronizeScriptDocumentWindow(
        ScriptEditorWindow* window,
        QMdiSubWindow* subWindow,
        const QString& filePath,
        bool dirty);
    void synchronizeDocumentWindow(
        QMdiSubWindow* subWindow,
        const QList<ProjectDocumentState>& documents);
    void unregisterDocumentWindow(QMdiSubWindow* subWindow);
    bool activateRegisteredDocument(const QString& filePath);
    bool openDialogueReference(
        const QString& scriptPath, const QString& section,
        int line, int column);
    bool openDialogueFile(
        const QString& talkPath, const QString& section,
        const QString& callerScriptPath = QString(),
        int callerLine = 0, int callerColumn = 0,
        bool allowNewDialogue = false);
    void openDialogueFromScript(ScriptEditorWindow* window);
    void openDialogueFromNpcScript(
        const QString& scriptPath, const QString& npcName);
    bool returnToDialogueCaller(
        const QString& scriptPath, int line, int column);
    ProjectDocumentSessionState captureProjectDocumentSession() const;
    void updateProjectDocumentSession();
    int restoreProjectDocumentSession(const ProjectDocumentSessionState* reload = nullptr);
    bool applyProjectSettings(bool applyAssetsPath = true);
    void captureProjectWindowPlacement();
    void applyProjectWindowPlacement();
    QString activeAssetsPath() const;
    QString resourceCollectionRoot() const;
    void resolveDirectoryForPack(ResourcePackSelection& selection) const;
    bool switchGameDirectory(
        const ResourcePackSelection& selection,
        const ResourcePackSelection* gameToTrash = nullptr);
    QString trashGameDirectory(const ResourcePackSelection& game) const;
    bool persistGameDirectory(const ResourcePackSelection& selection);
    bool prepareAssetsPathChange(
        const QString& activeContentRoot,
        const QString& resourceCollectionRoot,
        QList<PreparedAssetsPathSwitch>& prepared,
        const QList<PreparedEditorClose>& closingEditors = {});
    bool persistAssetsPathSetting(const QString& path, const QVariantMap& gameSelection = {});
    void commitAssetsPathChange(
        const QList<PreparedAssetsPathSwitch>& prepared);
    bool resolveProjectResourceContext(
        const QString& resourceCollectionRoot,
        const QString& requestedResourcePackId,
        const QString& requestedResourcePackEntryKey,
        bool allowUserSelection,
        ResourcePackSelection& selection);
    bool validateProjectResourceConfiguration(
        const QString& projectFilePath,
        const ProjectResourceConfiguration& resourceConfiguration,
        ProjectResourceConfiguration& resolvedConfiguration,
        ResourcePackSelection& selection);
    bool createProjectInternal(
        const QString& filePath,
        const ProjectResourceConfiguration& resourceConfiguration,
        const ResourcePackSelection* selection);
    bool configureProjectAssetMigration(BatchConvertWindow* window);
    bool beginProjectAssetMigration(
        const ProjectAssetMigrationContext& context,
        QString& errorMessage);
    bool finishProjectAssetMigration(
        const ProjectAssetMigrationContext& context,
        bool published,
        QString& errorMessage);
    void setProjectAssetMigrationInProgress(bool inProgress);
    void updateResourceProfileEditors();
    bool prepareEditorCloseTransaction(QList<PreparedEditorClose>& prepared,
                                       bool keepResourceProfileEditors = false);
    void commitEditorCloseTransaction(
        const QList<PreparedEditorClose>& prepared);
    void updateWindowTitle();
    QAction* activeDocumentEditAction(bool undo) const;
    QUndoStack* activeDocumentUndoStack() const;
    QWidget* activeDocumentFocusTarget() const;
    bool canExecuteActiveDocumentEditCommand(bool undo) const;
    void executeActiveDocumentEditCommand(bool undo);
    void updateEditActionStates();
    void updateSaveActionStates();
    void connectDocumentEditCommandState(QWidget* widget);
    void setupLanguageMenu();
    void retranslateDynamicUi();
    bool recoverFileTransactions(const QString& assetsPath);

    Ui::MainWindow* ui;

    QLabel* statusLabel;

    static constexpr int maxRecentFiles = 8;
    QStringList recentFiles;
    QList<QAction*> recentFileActions;
    QMenu* languageMenu = nullptr;
    QActionGroup* languageActionGroup = nullptr;
    QHash<QString, QAction*> languageActions;
    QDockWidget* projectExplorerDock = nullptr;
    ProjectExplorerWidget* projectExplorerWidget = nullptr;
    QDockWidget* desktopRunDock = nullptr;
    DesktopRunPanel* desktopRunPanel = nullptr;
    DesktopRunSessionCoordinator* desktopRunCoordinator =
        nullptr;
    QAction* desktopRunAction = nullptr;
    QAction* desktopRunStopAction = nullptr;
    QPointer<QWidget> lastDocumentFocusWidget;
    QWidget* workspaceHome = nullptr;
    QStackedWidget* workspaceStack = nullptr;
    QByteArray defaultDockState;
    QAction* currentGameAction = nullptr;
    QPointer<QMdiSubWindow> playtestReturnSubWindow;
    QPointer<QWidget> playtestReturnFocusWidget;
    ProjectDocumentRegistry documentRegistry;
    DesktopFileAssociationManager desktopFileAssociationManager;
    QHash<QString, QPointer<QMdiSubWindow>> documentWindows;
    QHash<QMdiSubWindow*, QSet<QString>> documentKeysByWindow;
    ProjectDocumentSessionState dependencyReload;
    std::optional<ProjectDocumentSessionState> deferredDependencyReload;
    QPointer<QMdiSubWindow> storyGraphSubWindow;
    QPointer<StoryGraphWindow> storyGraphWindow;
    QPointer<ScriptEditorWindow> storyGraphSourceWindow;
    quint64 nextStoryGraphGeneration = 0;
    bool restoringProjectDocumentSession = false;
    bool closingApplication = false;
    bool projectAssetMigrationInProgress = false;
    QList<SavedSceneResolvedReference>
        currentDesktopRunReferences;
    QList<SavedSceneResolvedReference>
        pendingDesktopRunReferences;
    QString currentDesktopRunReferenceSessionId;
    QString currentDesktopRunSessionId;
    // True from an accepted Preparing transition until sessionPrepared or an
    // explicit preparation failure. This keeps both session consumers unbound
    // until the current run has published its workspace.
    bool desktopRunSessionBindingPending = false;
    int lastProjectDocumentRestoreFailureCount = 0;
    ResourcePackSelection directorySelection;
};
