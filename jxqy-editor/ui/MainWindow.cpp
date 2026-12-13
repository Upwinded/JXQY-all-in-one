#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "BatchConvertWindow.h"
#include "AndroidExternalResourcePackageDialog.h"
#include "ImageEditorWindow.h"
#include "MapEditorWindow.h"
#include "MagicEditorWindow.h"
#include "GoodsShopEditorWindow.h"
#include "DialogueEditorWindow.h"
#include "MenuEditorWindow.h"
#include "../core/MenuPageContext.h"
#include "ScriptEditorWindow.h"
#include "StoryGraphWindow.h"
#include "NpcDataEditorWindow.h"
#include "ResourceProfileEditorWindow.h"
#include "AssetReferenceDialog.h"
#include "ScriptProjectSearchDialog.h"
#include "ProjectExplorerWidget.h"
#include "ProjectRuntimeConfigurationDialog.h"
#include "FilePickerHelper.h"
#include "DesktopRunPanel.h"
#include "FileAssociationDialog.h"
#include "AboutDialog.h"
#include "DarkMdiSubWindow.h"
#include "ThemeManager.h"
#include "AssetsPathSwitchParticipant.h"
#include "CloseTransactionParticipant.h"
#include "../core/Util.h"
#include "../core/ScriptConverter.h"
#include "../core/MapFileEditor.h"
#include "../core/MapSceneLists.h"
#include "../core/ProjectManager.h"
#include "../core/WindowPlacement.h"
#include "../core/EditorSettings.h"
#include "../core/TranslationManager.h"
#include "../core/DurableFileTransaction.h"
#include "../core/EditorAssetPath.h"
#include "../core/AssetReferenceScanner.h"
#include "../core/DesktopRunCurrentTarget.h"
#include "../core/DesktopRunSessionBase.h"
#include "../core/DesktopRunSessionCoordinator.h"
#include "../core/FocusedContentPlaytest.h"
#include "../core/INIFileEditor.h"
#include "../core/StoryGraphResourceContext.h"
#include "../../src/Resource/ResourceCatalog.h"

#include <QApplication>
#include <QAbstractSpinBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QComboBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QStackedWidget>
#include <QPushButton>
#include <QToolButton>
#include <QToolBar>
#include <QMdiSubWindow>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSettings>
#include <QUrl>
#include <QFileInfo>
#include <QDir>
#include <QCloseEvent>
#include <QMessageBox>
#include <QProgressDialog>
#include <QActionGroup>
#include <QBrush>
#include <QPainter>
#include <QEvent>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QKeySequence>
#include <QMenu>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QDockWidget>
#include <QTimer>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QTextDocument>
#include <QUndoStack>

#include <limits>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>

static QSettings createSettings()
{
    return EditorSettings::create();
}

static QIcon playtestIcon(bool stop, ThemeManager::Theme theme)
{
    QPixmap icon(48, 48);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const bool dark = theme == ThemeManager::Theme::Dark;
    if (stop)
    {
        painter.setBrush(dark ? QColor("#ff827a") : QColor("#b83630"));
        painter.drawRoundedRect(QRectF(10, 10, 28, 28), 3, 3);
    }
    else
    {
        painter.setBrush(dark ? QColor("#78d8a4") : QColor("#167644"));
        painter.drawPolygon(QPolygonF{{11, 6}, {41, 24}, {11, 42}});
    }
    painter.end();
    return QIcon(icon);
}

static bool isWalkableTile(const MapFileEditor& map, const QPoint& tile)
{
    constexpr int walkBlocked = static_cast<int>(TileObstacle::Trans) |
        static_cast<int>(TileObstacle::Obstacle);
    return (map.getTileObstacle(tile.x(), tile.y()) & walkBlocked) == 0;
}

struct MapFileProbe
{
    bool readable = false;
    bool supported = false;
    bool binarySignature = false;
    bool editableText = false;
    QString errorString;
};

static bool isLikelyEditableTextSample(
    QByteArray bytes,
    bool sampleMayEndMidCharacter)
{
    if (bytes.contains('\0'))
        return false;

    for (const char byte : bytes)
    {
        const unsigned char value = static_cast<unsigned char>(byte);
        if ((value < 0x20 && value != '\t' && value != '\n' &&
             value != '\r' && value != '\f') ||
            value == 0x7f)
        {
            return false;
        }
    }

    if (bytes.startsWith("\xEF\xBB\xBF"))
        bytes.remove(0, 3);
    if (bytes.isEmpty())
        return true;

    const int maximumTrailingBytesToIgnore =
        sampleMayEndMidCharacter ? 3 : 0;
    for (int trailingBytes = 0;
         trailingBytes <= maximumTrailingBytesToIgnore;
         ++trailingBytes)
    {
        const qsizetype candidateSize =
            bytes.size() - trailingBytes;
        if (candidateSize <= 0)
            break;
        const auto* data = reinterpret_cast<const uint8_t*>(
            bytes.constData());
        if (Util::isUtf8(
                data, static_cast<size_t>(candidateSize)))
        {
            return true;
        }
    }

    const int maximumGbkTrailingBytesToIgnore =
        sampleMayEndMidCharacter ? 1 : 0;
    for (int trailingBytes = 0;
         trailingBytes <= maximumGbkTrailingBytesToIgnore;
         ++trailingBytes)
    {
        const qsizetype candidateSize =
            bytes.size() - trailingBytes;
        if (candidateSize <= 0)
            break;
        const std::string source(
            bytes.constData(),
            static_cast<size_t>(candidateSize));
        const std::string converted =
            Util::gbkToUtf8(source);
        if (!converted.empty() &&
            Util::isUtf8(
                reinterpret_cast<const uint8_t*>(
                    converted.data()),
                converted.size()))
        {
            return true;
        }
    }
    return false;
}

static MapFileProbe probeMapFile(
    const QString& filePath)
{
    constexpr qint64 MaximumEditableTextMapSize =
        32 * 1024 * 1024;

    MapFileProbe probe;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        probe.errorString = file.errorString();
        return probe;
    }

    const QByteArray header =
        file.read(MAP_EDITOR_HEADSTR_LEN);
    if (file.error() != QFileDevice::NoError)
    {
        probe.errorString = file.errorString();
        return probe;
    }

    probe.readable = true;
    probe.supported = MapFileEditor::isMapData(
        reinterpret_cast<const uint8_t*>(
            header.constData()),
        static_cast<size_t>(header.size()));
    probe.binarySignature =
        header.startsWith("MAP File Ver");
    if (probe.supported || probe.binarySignature)
        return probe;
    if (file.size() > MaximumEditableTextMapSize)
        return probe;

    if (!file.seek(0))
    {
        probe.readable = false;
        probe.errorString = file.errorString();
        return probe;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
    {
        probe.readable = false;
        probe.errorString = file.errorString();
        return probe;
    }
    probe.editableText =
        isLikelyEditableTextSample(
            bytes,
            false);
    return probe;
}

MainWindow::MainWindow(QWidget* parent, const QString& initialProjectPath)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    qApp->installEventFilter(this);
    setupProjectExplorer();
    setupWorkspaceHome();

    setAcceptDrops(true);

    statusLabel = new QLabel(tr("就绪 - 拖放文件到此处可直接打开"), this);
    statusLabel->setObjectName(QStringLiteral("mainStatusLabel"));
    ui->statusBar->addWidget(statusLabel, 1);
    setupDesktopRun();
    setupWorkspaceActions();
    defaultDockState = saveState();

    for (int i = 0; i < maxRecentFiles; ++i)
    {
        auto action = new QAction(this);
        action->setVisible(false);
        connect(action, &QAction::triggered, this, &MainWindow::onOpenRecentFile);
        recentFileActions.append(action);
        ui->recentFilesMenu->insertAction(ui->clearRecentAction, action);
    }

    connect(ui->batchConvertAction, &QAction::triggered, this, &MainWindow::onBatchConvert);
    connect(
        ui->exportAndroidExternalResourceAction,
        &QAction::triggered,
        this,
        &MainWindow::onExportAndroidExternalResource);
    auto* saveContent = new QAction(tr("保存"), this);
    saveContent->setObjectName("saveCurrentContentAction");
    saveContent->setEnabled(false);
    saveContent->setIcon(style()->standardIcon(QStyle::SP_DialogSaveButton));
    saveContent->setToolTip(tr("保存当前编辑页"));
    saveContent->setShortcut(QKeySequence::Save);
    ui->fileMenu->insertAction(ui->saveAsAction, saveContent);
    ui->mainToolBar->insertAction(ui->saveAllAction, saveContent);
    connect(saveContent, &QAction::triggered, this, [this]()
    {
        const auto* sub = ui->mdiArea->activeSubWindow();
        if (!sub) return;
        QWidget* document = sub->widget();
        if (auto* menu = qobject_cast<MenuEditorWindow*>(document)) menu->saveCurrentPage();
        else if (auto* magic = qobject_cast<MagicEditorWindow*>(document)) magic->saveFile();
        else if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(document)) goods->saveFile();
        else if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(document)) dialogue->saveFile();
        else if (qobject_cast<MapEditorWindow*>(document)) QMetaObject::invokeMethod(document, "onSaveMap", Qt::DirectConnection);
        else if (document->metaObject()->indexOfMethod("onSave()") >= 0) QMetaObject::invokeMethod(document, "onSave", Qt::DirectConnection);
        else if (document->metaObject()->indexOfMethod("onSaveFile()") >= 0) QMetaObject::invokeMethod(document, "onSaveFile", Qt::DirectConnection);
    });

    connect(ui->runtimeConfigurationAction, &QAction::triggered,
        this, &MainWindow::onProjectRuntimeConfiguration);
    connect(ui->openImageEditorAction, &QAction::triggered, this, &MainWindow::onOpenImageEditor);
    connect(ui->openMapEditorAction, &QAction::triggered, this, &MainWindow::onOpenMapEditor);
    connect(ui->openMenuEditorAction, &QAction::triggered, this, &MainWindow::onOpenMenuEditor);
    connect(ui->openScriptEditorAction, &QAction::triggered, this, &MainWindow::onOpenScriptEditor);
    connect(ui->openMagicEditorAction, &QAction::triggered, this, &MainWindow::onOpenMagicEditor);
    connect(ui->openGoodsShopEditorAction, &QAction::triggered, this, &MainWindow::onOpenGoodsShopEditor);
    connect(ui->openDialogueEditorAction, &QAction::triggered, this, &MainWindow::onOpenDialogueEditor);
    connect(ui->openNpcDataEditorAction, &QAction::triggered, this, &MainWindow::onOpenNpcDataEditor);
    connect(ui->openResourceProfileEditorAction, &QAction::triggered, this, &MainWindow::onOpenResourceProfileEditor);
    connect(ui->assetReferenceCheckAction, &QAction::triggered,
        this, &MainWindow::onCheckAssetReferences);
    connect(ui->scriptProjectSearchAction, &QAction::triggered,
        this, &MainWindow::onFindProjectScripts);
    connect(ui->setAssetsPathAction, &QAction::triggered, this, &MainWindow::onSetAssetsPath);
    connect(ui->selectGameAction, &QAction::triggered, this, &MainWindow::onSelectGame);
    connect(ui->fileAssociationAction, &QAction::triggered,
        this, &MainWindow::onFileAssociations);
#ifndef Q_OS_WIN
    ui->fileAssociationAction->setVisible(false);
#endif
    connect(ui->exitAction, &QAction::triggered, this, &QMainWindow::close);
    connect(ui->undoAction, &QAction::triggered,
        this, &MainWindow::onUndoCurrentDocument);
    connect(ui->redoAction, &QAction::triggered,
        this, &MainWindow::onRedoCurrentDocument);
    connect(ui->closeCurrentAction, &QAction::triggered, this, &MainWindow::onCloseCurrentWindow);
    connect(ui->aboutAction, &QAction::triggered, this, &MainWindow::onOpenAboutDialog);
    connect(ui->clearRecentAction, &QAction::triggered, this, &MainWindow::onClearRecentFiles);
    connect(ui->mdiArea, &QMdiArea::subWindowActivated, this, &MainWindow::onSubWindowActivated);
    connect(qApp, &QApplication::focusChanged,
        this, [this](QWidget*, QWidget* current)
        {
            QMdiSubWindow* activeSubWindow =
                ui->mdiArea->activeSubWindow();
            QWidget* documentWidget =
                activeSubWindow
                ? activeSubWindow->widget()
                : nullptr;
            if (documentWidget && current &&
                (current == documentWidget ||
                 documentWidget->isAncestorOf(current)))
            {
                lastDocumentFocusWidget = current;
            }
            // focusChanged can be emitted while Qt is destroying a modal
            // dialog's focused child. Defer document-tree inspection until
            // widget teardown has completed to avoid reentrant access.
            QMetaObject::invokeMethod(
                this,
                &MainWindow::updateEditActionStates,
                Qt::QueuedConnection);
        });

    connect(ui->darkThemeAction, &QAction::triggered, this, &MainWindow::onDarkTheme);
    connect(ui->lightThemeAction, &QAction::triggered, this, &MainWindow::onLightTheme);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &MainWindow::onThemeChanged);

    setupLanguageMenu();

    onThemeChanged(ThemeManager::instance().currentTheme());

    QSettings settings = createSettings();
    const QString savedResourceDirectory = settings.value("assetsPath").toString();
    const auto savedGame = settings.value("gameDirectorySelection").toMap();
    if (!savedGame.isEmpty() &&
        savedGame.value("collectionRoot").toString() == savedResourceDirectory)
    {
        directorySelection = ResourcePackScanner::resolveActivePack(
            savedResourceDirectory, savedGame.value("gameId").toString(),
            savedGame.value("entryKey").toString());
        if (!directorySelection.isReady() ||
            EditorAssetPath::comparisonKey(directorySelection.activeRoot) !=
                EditorAssetPath::comparisonKey(savedGame.value("activeRoot").toString()))
        {
            directorySelection = {};
            if (QFileInfo(savedResourceDirectory).isDir())
                directorySelection.collectionRoot = savedResourceDirectory;
        }
    }
    else
    {
        directorySelection = ResourcePackScanner::resolveActivePack(
            savedResourceDirectory, QString());
        resolveDirectoryForPack(directorySelection);
    }
    recentFiles = settings.value(recentFilesSettingsKey()).toStringList();
    updateRecentFileActions();

    bool restoredProject = false;
    if (!initialProjectPath.isEmpty() && QFileInfo::exists(initialProjectPath))
    {
        restoredProject = ProjectManager::instance().openProject(initialProjectPath) &&
            applyProjectSettings();
        if (!restoredProject)
            ProjectManager::instance().closeProject();
    }

    if (!restoredProject)
    {
        const QByteArray savedGeometry = settings.value("windowGeometry").toByteArray();
        const QByteArray savedState = settings.value("windowState").toByteArray();
        if (!savedGeometry.isEmpty())
            restoreGeometry(savedGeometry);
        if (!savedState.isEmpty())
            restoreState(savedState);
        else
            desktopRunDock->hide();
    }

    recoverFileTransactions(activeAssetsPath());
    updateWindowTitle();
    refreshProjectWorkspace();
    if (!restoredProject)
        restoreProjectDocumentSession();
    refreshDesktopRunProjectContext();
    QTimer::singleShot(
        0,
        this,
        &MainWindow::compactDesktopRunDock);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    // MDI teardown can change focus and activate another tab after this destructor.
    disconnect(qApp, nullptr, this, nullptr);
    disconnect(ui->mdiArea, &QMdiArea::subWindowActivated, this, &MainWindow::onSubWindowActivated);
    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        disconnect(subWindow, nullptr, this, nullptr);
        if (QWidget* widget = subWindow->widget())
            disconnect(widget, nullptr, this, nullptr);
        if (auto* batchWindow =
                qobject_cast<BatchConvertWindow*>(subWindow->widget()))
        {
            batchWindow->clearProjectMigrationCallbacks();
        }
    }
    delete ui;
}

void MainWindow::prepareForApplicationExit()
{
    if (storyGraphWindow)
        storyGraphWindow->cancelAnalysis();
    if (desktopRunCoordinator)
        desktopRunCoordinator->prepareForApplicationExit();
}

void MainWindow::setupWorkspaceActions()
{
    currentGameAction = new QAction(this);
    currentGameAction->setObjectName("currentGameAction");
    ui->mainToolBar->insertAction(ui->openResourceProfileEditorAction, currentGameAction);
    connect(currentGameAction, &QAction::triggered, this, &MainWindow::onSelectGame);
    connect(ui->newGameAction, &QAction::triggered, this, &MainWindow::onNewGame);
    connect(ui->importGameAction, &QAction::triggered, this, &MainWindow::onImportGame);
    connect(ui->openDocumentAction, &QAction::triggered, this, [this]()
    {
        const auto path = QFileDialog::getOpenFileName(this, tr("打开文件"), activeAssetsPath());
        if (!path.isEmpty()) openFileByType(path);
    });
    connect(ui->saveAsAction, &QAction::triggered, this, [this]()
    {
        auto* sub = ui->mdiArea->activeSubWindow();
        if (!sub) return;
        auto* document = sub->widget();
        QMetaObject::invokeMethod(document, qobject_cast<MapEditorWindow*>(document)
            ? "onSaveMapAs" : "onSaveAs", Qt::DirectConnection);
    });
    connect(ui->saveAllAction, &QAction::triggered, this, [this]()
    {
        if (confirmPendingEdits({}))
            ui->statusBar->showMessage(tr("所有修改已保存"), 3000);
    });
    connect(ui->publishInfoAction, &QAction::triggered, this, [this]() { showProfilePage(true); });
    connect(ui->publishPackageAction, &QAction::triggered, this, [this]() { showProfilePage(true, true); });
    connect(ui->editProfileTextAction, &QAction::triggered, this, [this]()
    {
        openProfileText(ResourcePackScanner::manifestPath(activeAssetsPath()));
    });
    connect(ui->sceneMenu, &QMenu::aboutToShow, this, [this]()
    {
        populateSceneMenu(ui->sceneMenu);
        if (ui->sceneMenu->isEmpty())
            ui->sceneMenu->addAction(ui->runtimeConfigurationAction);
    });
    connect(ui->runHistoryAction, &QAction::triggered, this, [this]()
    {
        desktopRunDock->show();
        desktopRunDock->raise();
        if (auto* details = desktopRunPanel->findChild<QToolButton*>("desktopRunDetailsToggleButton"))
            details->setChecked(true);
    });
    connect(ui->restoreLayoutAction, &QAction::triggered, this, [this]()
    {
        restoreState(defaultDockState);
        projectExplorerDock->setVisible(!activeAssetsPath().isEmpty());
        desktopRunDock->hide();
        ui->mainToolBar->show();
    });
    connect(ui->usageAction, &QAction::triggered, this, [this]()
    {
        QMessageBox::information(this, tr("使用说明"),
            tr("在“游戏”菜单中选择资源目录，打开已有游戏，或新建游戏和 MOD。\n\n"
               "双击左侧的文件，或从“内容编辑”选择编辑器。保存依赖资源时，会在当前游戏中创建副本。\n\n"
               "从“试玩”选择场景，在“发布”中填写版本信息并生成资源包。"));
    });
}

void MainWindow::setupLanguageMenu()
{
    languageMenu = new QMenu(this);
    languageMenu->setObjectName(QStringLiteral("languageMenu"));
    languageActionGroup = new QActionGroup(this);
    languageActionGroup->setExclusive(true);

    for (const TranslationManager::Language& language : TranslationManager::supportedLanguages())
    {
        QAction* action = languageMenu->addAction(language.nativeName);
        action->setObjectName(QStringLiteral("language_%1_Action").arg(language.localeName));
        action->setCheckable(true);
        action->setData(language.localeName);
        languageActionGroup->addAction(action);
        languageActions.insert(language.localeName, action);
        connect(action, &QAction::triggered, this, &MainWindow::onLanguageSelected);
    }

    ui->windowMenu->addSeparator();
    ui->windowMenu->addMenu(languageMenu);
    ui->windowMenu->addMenu(ui->themeMenu);
    ui->windowMenu->addAction(ui->restoreLayoutAction);
    retranslateDynamicUi();
}

void MainWindow::retranslateDynamicUi()
{
    if (auto* save = findChild<QAction*>("saveCurrentContentAction"))
    {
        save->setText(tr("保存"));
        save->setToolTip(tr("保存当前编辑页"));
    }
    if (languageMenu)
        languageMenu->setTitle(tr("语言(&L)"));

    const QString localeName = TranslationManager::instance().currentLocaleName();
    if (languageActions.contains(localeName))
        languageActions.value(localeName)->setChecked(true);

    QMdiSubWindow* currentSubWindow =
        ui->mdiArea->activeSubWindow();
    if (!currentSubWindow)
        currentSubWindow = ui->mdiArea->currentSubWindow();
    if (currentSubWindow)
        statusLabel->setText(currentSubWindow->windowTitle());
    else
        statusLabel->setText(tr("就绪 - 拖放文件到此处可直接打开"));
    QTimer::singleShot(
        0,
        this,
        [this]()
        {
            QMdiSubWindow* currentSubWindow =
                ui->mdiArea->activeSubWindow();
            if (!currentSubWindow)
                currentSubWindow =
                    ui->mdiArea->currentSubWindow();
            if (currentSubWindow)
            {
                statusLabel->setText(
                    currentSubWindow->windowTitle());
            }
            else
            {
                statusLabel->setText(
                    tr("就绪 - 拖放文件到此处可直接打开"));
            }
        });
    if (projectExplorerDock)
        projectExplorerDock->setWindowTitle(tr("资源"));
    if (desktopRunDock)
        desktopRunDock->setWindowTitle(tr("试玩"));
    if (desktopRunStopAction)
    {
        desktopRunStopAction->setText(tr("停止试玩"));
        desktopRunStopAction->setStatusTip(
            tr("停止当前试玩"));
    }
    for (QMdiSubWindow* subWindow :
         ui->mdiArea->subWindowList())
    {
        if (auto* choose = subWindow->findChild<QAction*>("chooseDialogueMapAction"))
            choose->setText(tr("选择其他地图…"));
        if (QToolButton* button =
                subWindow->findChild<QToolButton*>(
                    QStringLiteral(
                        "scriptAdvancedDebugButton")))
        {
            button->setText(tr("脚本分析与运行记录"));
            button->setToolTip(
                tr("查看剧情流程及本次试玩记录；不提供暂停、断点或运行中改写变量"));
        }
        if (QAction* action =
                subWindow->findChild<QAction*>(
                    QStringLiteral(
                        "storyGraphCurrentScriptAction")))
        {
            action->setText(tr("脚本分析与运行记录"));
            action->setToolTip(
                tr("查看剧情流程及本次试玩记录；不提供暂停、断点或运行中改写变量"));
        }
        if (QPushButton* button =
                subWindow->findChild<QPushButton*>(
                    QStringLiteral("editCurrentDialogueButton")))
        {
            button->setText(tr("编辑当前对话"));
            button->setToolTip(
                tr("把光标放在 talk(\"段落\") 调用所在行后打开对话"));
        }
    }
    refreshPlaytestTargetPresentation();
    updateWindowTitle();
}

void MainWindow::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        ui->retranslateUi(this);
        retranslateDynamicUi();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::onLanguageSelected()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (!action)
        return;

    const QString requestedLocale = action->data().toString();
    TranslationManager& manager = TranslationManager::instance();
    const QString previousLocale = manager.currentLocaleName();
    if (requestedLocale == previousLocale)
        return;

    if (!manager.setLanguage(requestedLocale))
    {
        retranslateDynamicUi();
        QMessageBox::warning(this, tr("语言切换失败"), manager.lastError());
        return;
    }

    retranslateDynamicUi();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel)
    {
        auto* control = qobject_cast<QWidget*>(watched);
        if (control && ui->mdiArea->isAncestorOf(control) &&
            (qobject_cast<QAbstractSpinBox*>(control) || qobject_cast<QComboBox*>(control)) &&
            !control->hasFocus() && !control->isAncestorOf(QApplication::focusWidget()))
        {
            event->ignore();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QMdiSubWindow* MainWindow::createMdiSubWindow(
    QWidget* widget,
    const QString& title,
    bool authoringSurface)
{
    auto mainWindowKeys = QKeySequence::keyBindings(QKeySequence::Save);
    mainWindowKeys.append(ui->openDocumentAction->shortcut());
    mainWindowKeys.append(ui->saveAllAction->shortcut());
    for (auto* action : widget->findChildren<QAction*>())
    {
        if (action->objectName() == "magicPlaytestAction" ||
            action->objectName() == "goodsShopPlaytestAction" ||
            action->objectName() == "dialoguePlaytestAction")
        {
            action->setVisible(false);
        }
        auto keys = action->shortcuts();
        const auto oldSize = keys.size();
        for (const auto& key : mainWindowKeys)
            keys.removeAll(key);
        if (keys.size() != oldSize)
            action->setShortcuts(keys);
        if (action->shortcutContext() == Qt::WindowShortcut)
            action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    }
    for (auto* shortcut : widget->findChildren<QShortcut*>())
        if (mainWindowKeys.contains(shortcut->key()))
            shortcut->setEnabled(false);

    auto subWindow = new DarkMdiSubWindow(ui->mdiArea);
    subWindow->setProperty(
        "editorAuthoringSurface",
        authoringSurface);
    const bool authoringSurfaceBlocked =
        authoringSurface &&
        projectAssetMigrationInProgress;
    subWindow->setEnabled(
        !authoringSurfaceBlocked);
    subWindow->setWidget(widget);
    subWindow->setWindowTitle(widget->windowTitle().isEmpty()
        ? title : widget->windowTitle());
    connect(widget, &QWidget::windowTitleChanged,
        subWindow, &QMdiSubWindow::setWindowTitle);
    connect(subWindow, &QWidget::windowTitleChanged, this,
        [this, subWindow](const QString& translatedTitle)
        {
            if (ui->mdiArea->activeSubWindow() == subWindow ||
                ui->mdiArea->currentSubWindow() == subWindow)
                statusLabel->setText(translatedTitle);
        });
    subWindow->setAttribute(Qt::WA_DeleteOnClose);
    subWindow->setMinimumSize(widget->minimumSize());
    ui->mdiArea->addSubWindow(subWindow);
    updateWorkspaceHome();
    connect(subWindow, &QObject::destroyed, this, [this]()
    {
        QTimer::singleShot(0, this, [this]() { updateWorkspaceHome(); updateSaveActionStates(); });
    });
    connectDocumentEditCommandState(widget);
    updateEditActionStates();
    return subWindow;
}

void MainWindow::setupWorkspaceHome()
{
    // The inactive home page must not force the window taller when run details open.
    auto* homeScroll = new QScrollArea(ui->centralWidget);
    homeScroll->setFrameShape(QFrame::NoFrame);
    homeScroll->setWidgetResizable(true);
    auto* homeContents = new QWidget;
    homeScroll->setWidget(homeContents);
    workspaceHome = homeScroll;
    workspaceHome->setObjectName("workspaceHome");
    workspaceStack = new QStackedWidget(ui->centralWidget);
    ui->centralWidget->layout()->removeWidget(ui->mdiArea);
    workspaceStack->addWidget(workspaceHome);
    workspaceStack->addWidget(ui->mdiArea);
    ui->centralWidget->layout()->addWidget(workspaceStack);
    auto* outer = new QVBoxLayout(homeContents);
    outer->addStretch();
    auto* card = new QWidget(homeContents);
    card->setMinimumWidth(440);
    card->setMaximumWidth(660);
    auto* layout = new QVBoxLayout(card);
    layout->setSpacing(16);
    auto* title = new QLabel(card);
    title->setObjectName("workspaceHeading");
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    QFont titleFont = title->font();
    titleFont.setPointSize(20);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);
    auto* summary = new QLabel(card);
    summary->setObjectName("workspaceGameSummary");
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    layout->addWidget(summary);
    auto* context = new QLabel(card);
    context->setObjectName("workspaceResourceContext");
    context->setTextFormat(Qt::PlainText);
    context->setTextInteractionFlags(Qt::TextSelectableByMouse);
    context->setWordWrap(true);
    layout->addWidget(context);

    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    auto* shortcuts = new QHBoxLayout();
    const auto buttonFor = [card](QAction* action)
    {
        auto* button = new QPushButton(action->text(), card);
        button->setObjectName("home_" + action->objectName());
        button->setEnabled(action->isEnabled());
        connect(action, &QAction::changed, button, [action, button]()
        {
            button->setText(action->text());
            button->setEnabled(action->isEnabled());
        });
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        return button;
    };
    const QList<QAction*> entries = {ui->openMapEditorAction, ui->openMenuEditorAction,
        ui->openScriptEditorAction, ui->openImageEditorAction, ui->openMagicEditorAction,
        ui->openGoodsShopEditorAction, ui->openDialogueEditorAction, ui->openNpcDataEditorAction};
    for (int index = 0; index < entries.size(); ++index)
    {
        auto* button = buttonFor(entries[index]);
        button->setProperty("contentEntry", true);
        button->setMinimumHeight(44);
        grid->addWidget(button, index / 2, index % 2);
    }
    layout->addLayout(grid);
    auto* startGrid = new QGridLayout();
    startGrid->setSpacing(12);
    auto* choose = buttonFor(ui->setAssetsPathAction);
    choose->setMinimumHeight(46);
    startGrid->addWidget(choose, 0, 0, 1, 2);
    auto* add = buttonFor(ui->newGameAction);
    auto* importButton = buttonFor(ui->importGameAction);
    add->setMinimumHeight(46);
    importButton->setMinimumHeight(46);
    startGrid->addWidget(add, 1, 0);
    startGrid->addWidget(importButton, 1, 1);
    startGrid->addWidget(buttonFor(ui->editProfileTextAction), 2, 0, 1, 2);
    layout->addLayout(startGrid);
    shortcuts->addWidget(buttonFor(ui->selectGameAction));
    shortcuts->addWidget(buttonFor(ui->batchConvertAction));
    auto* recentDocuments = new QToolButton(card);
    recentDocuments->setObjectName("workspaceRecentDocuments");
    recentDocuments->setPopupMode(QToolButton::InstantPopup);
    recentDocuments->setMenu(ui->recentFilesMenu);
    shortcuts->addWidget(recentDocuments);
    auto* recentDirectories = new QToolButton(card);
    recentDirectories->setObjectName("workspaceRecentDirectories");
    recentDirectories->setPopupMode(QToolButton::InstantPopup);
    auto* recentMenu = new QMenu(recentDirectories);
    recentDirectories->setMenu(recentMenu);
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu]()
    {
        recentMenu->clear();
        const auto current = activeAssetsPath();
        for (const auto& path : createSettings().value("recentGameDirectories").toStringList())
        {
            if (path == current) continue;
            GameProfile profile;
            profile.loadFromFile(ResourcePackScanner::manifestPath(path));
            auto* action = recentMenu->addAction(profile.name.isEmpty() ? QDir::toNativeSeparators(path)
                : profile.name + "    " + QDir::toNativeSeparators(path));
            action->setEnabled(QFileInfo(path).isDir());
            connect(action, &QAction::triggered, this, [this, path]() { requestAssetsPathChange(path); });
        }
        if (recentMenu->isEmpty())
            recentMenu->addAction(tr("还没有打开过目录"))->setEnabled(false);
    });
    shortcuts->addWidget(recentDirectories);
    shortcuts->addStretch();
    layout->addLayout(shortcuts);
    auto* homePlay = new QPushButton(tr("试玩"), card);
    homePlay->setObjectName("homePlay");
    layout->addWidget(homePlay);
    connect(homePlay, &QPushButton::clicked, this, &MainWindow::playtestActiveTarget);
    outer->addWidget(card, 0, Qt::AlignHCenter);
    outer->addStretch();
    updateWorkspaceHome();
}

void MainWindow::updateWorkspaceHome()
{
    if (!workspaceHome) return;
    const bool empty = ui->mdiArea->subWindowList().isEmpty();
    workspaceStack->setCurrentWidget(empty ? workspaceHome : ui->mdiArea);
    if (!empty) return;
    const bool project = ProjectManager::instance().isProjectOpen();
    const QString directory = activeAssetsPath();
    const bool editing = !directory.isEmpty() && (project || directorySelection.hasActivePack());
    const bool loose = !editing && !directory.isEmpty();
    const bool repair = loose && ResourcePackScanner::hasManifest(directory);
    const QString root = resourceCollectionRoot();
    const bool collection = !root.isEmpty();
    workspaceHome->findChild<QLabel*>("workspaceHeading")->setText(editing
        ? (project ? QFileInfo(directory).fileName() : gameName())
        : repair ? tr("游戏配置无效") : loose ? tr("素材目录")
        : collection ? tr("选择或新建游戏") : tr("打开游戏资源"));
    auto* summary = workspaceHome->findChild<QLabel*>("workspaceGameSummary");
    QStringList details;
    if (editing && !project)
    {
        const auto& profile = directorySelection.activePack.profile;
        const auto version = QString::fromStdString(profile.releaseMetadata.displayVersion).trimmed();
        if (!version.isEmpty()) details << tr("版本 %1").arg(version);
        QStringList bases;
        for (const auto& id : profile.dependencyId.split(',', Qt::SkipEmptyParts))
        {
            const auto& games = directorySelection.availablePacks;
            const auto game = std::find_if(games.cbegin(), games.cend(), [&](const auto& pack)
                { return pack.profile.id.compare(id.trimmed(), Qt::CaseInsensitive) == 0; });
            bases << (game == games.cend() || game->profile.name.isEmpty() ? id.trimmed() : game->profile.name);
        }
        if (!bases.isEmpty()) details << tr("依赖游戏 %1").arg(bases.join(tr("、")));
    }
    summary->setText(details.join(QStringLiteral("    ")));
    summary->setVisible(!details.isEmpty());
    workspaceHome->findChild<QLabel*>("workspaceResourceContext")->setText(repair
        ? tr("无法识别 game_profile.ini，请检查 [Game] 下的 Id。\n%1").arg(QDir::toNativeSeparators(directory))
        : loose ? tr("可以浏览和编辑素材。新建或导入游戏后即可试玩。\n%1").arg(QDir::toNativeSeparators(directory))
        : editing
        ? QDir::toNativeSeparators(directory)
        : collection ? tr("资源目录  %1").arg(QDir::toNativeSeparators(root))
        : tr("选择资源根目录（例如 assets）来管理多个游戏，或直接选择含 game_profile.ini 的游戏文件夹。"));
    for (auto* button : workspaceHome->findChildren<QPushButton*>())
        if (button->property("contentEntry").toBool())
            button->setVisible(editing);
    const auto show = [this](QAction* action, bool visible)
    {
        workspaceHome->findChild<QPushButton*>("home_" + action->objectName())->setVisible(visible);
    };
    show(ui->setAssetsPathAction, !editing);
    show(ui->selectGameAction, !editing && !project && collection);
    show(ui->newGameAction, !editing && !project);
    show(ui->importGameAction, !editing && !project);
    show(ui->batchConvertAction, !editing);
    show(ui->editProfileTextAction, repair);
    auto* games = workspaceHome->findChild<QToolButton*>("workspaceRecentDirectories");
    games->setText(tr("最近打开的游戏"));
    const auto recentGames = createSettings().value("recentGameDirectories").toStringList();
    games->setVisible(!project && std::any_of(recentGames.cbegin(), recentGames.cend(),
        [&directory](const QString& path) { return path != directory; }));
    auto* documents = workspaceHome->findChild<QToolButton*>("workspaceRecentDocuments");
    documents->setText(tr("最近编辑的文件"));
    documents->setVisible(editing && !recentFiles.isEmpty());
}

void MainWindow::setupProjectExplorer()
{
    projectExplorerDock = new QDockWidget(this);
    projectExplorerDock->setObjectName(QStringLiteral("projectExplorerDock"));
    projectExplorerDock->setAllowedAreas(
        Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    projectExplorerWidget = new ProjectExplorerWidget(projectExplorerDock);
    projectExplorerDock->setWidget(projectExplorerWidget);
    addDockWidget(Qt::LeftDockWidgetArea, projectExplorerDock);

    QAction* toggleAction = projectExplorerDock->toggleViewAction();
    toggleAction->setObjectName(QStringLiteral("projectExplorerToggleAction"));
    ui->windowMenu->addAction(toggleAction);

    connect(projectExplorerWidget, &ProjectExplorerWidget::fileOpenRequested,
        this, [this](const QString& filePath)
        {
            openFileByType(filePath);
        });
    connect(projectExplorerWidget,
        &ProjectExplorerWidget::resourceActionRequested, this, &MainWindow::handleResourceAction);
    connect(projectExplorerWidget,
        &ProjectExplorerWidget::documentActivationRequested,
        this, [this](const QString& filePath)
        {
            activateRegisteredDocument(filePath);
        });
}

void MainWindow::populateSceneMenu(QMenu* menu)
{
    menu->clear();
    for (const auto& [id, name] : desktopRunPanel->sceneChoices())
    {
        const QString label = QString(name).replace('&', "&&");
        auto* play = menu->addAction(menu == ui->sceneMenu ? label : tr("试玩场景“%1”").arg(label));
        play->setData(id);
        connect(play, &QAction::triggered, this, [this, sceneId = id]() { runSavedScene(sceneId); });
    }
}

void MainWindow::setupDesktopRun()
{
    desktopRunCoordinator =
        new DesktopRunSessionCoordinator(this);
    desktopRunPanel = new DesktopRunPanel(this);

    desktopRunDock = new QDockWidget(this);
    desktopRunDock->setObjectName(
        QStringLiteral("desktopRunDock"));
    desktopRunDock->setAllowedAreas(
        Qt::BottomDockWidgetArea |
        Qt::RightDockWidgetArea);
    desktopRunDock->setWidget(desktopRunPanel);
    addDockWidget(
        Qt::BottomDockWidgetArea,
        desktopRunDock);
    connect(
        desktopRunPanel,
        &DesktopRunPanel::detailsExpandedChanged,
        this,
        [this](bool expanded)
        {
            if (!expanded)
            {
                QTimer::singleShot(
                    0,
                    this,
                    &MainWindow::
                        compactDesktopRunDock);
            }
        });

    QAction* toggleAction =
        desktopRunDock->toggleViewAction();
    toggleAction->setObjectName(
        QStringLiteral("desktopRunToggleAction"));
    ui->windowMenu->addAction(toggleAction);
    desktopRunPanel->setRunButtonsVisible(false);
    connect(desktopRunPanel, &DesktopRunPanel::selectedSceneChanged,
        this, &MainWindow::refreshPlaytestTargetPresentation);

    desktopRunAction = new QAction(this);
    desktopRunAction->setObjectName(
        QStringLiteral("desktopRunAction"));
    desktopRunAction->setShortcut(
        QKeySequence(QStringLiteral("Ctrl+F5")));
    desktopRunStopAction = new QAction(this);
    desktopRunStopAction->setObjectName(
        QStringLiteral("desktopRunStopAction"));
    desktopRunStopAction->setShortcut(
        QKeySequence(QStringLiteral("Shift+F5")));

    ui->mainToolBar->addSeparator();
    ui->mainToolBar->addAction(desktopRunAction);
    ui->mainToolBar->addAction(desktopRunStopAction);
    if (auto* button = qobject_cast<QToolButton*>(ui->mainToolBar->widgetForAction(desktopRunAction)))
    {
        button->setObjectName("playtestToolButton");
        auto* menu = new QMenu(button);
        button->setPopupMode(QToolButton::MenuButtonPopup);
        button->setMenu(menu);
        connect(menu, &QMenu::aboutToShow, this, [this, menu]()
        {
            populateSceneMenu(menu);
            if (!menu->isEmpty())
                menu->addSeparator();
            menu->addAction(ui->runtimeConfigurationAction);
            menu->addAction(ui->runHistoryAction);
        });
    }
    ui->playtestMenu->insertAction(ui->sceneMenu->menuAction(), desktopRunAction);
    ui->playtestMenu->insertAction(ui->runtimeConfigurationAction, desktopRunStopAction);

    connect(
        desktopRunAction,
        &QAction::triggered,
        this,
        &MainWindow::playtestActiveTarget);
    connect(
        desktopRunStopAction,
        &QAction::triggered,
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::requestStop);
    connect(
        desktopRunPanel,
        &DesktopRunPanel::playtestRequested,
        this,
        &MainWindow::playtestActiveTarget);
    connect(
        desktopRunPanel,
        &DesktopRunPanel::stopRequested,
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::requestStop);
    connect(
        desktopRunPanel,
        &DesktopRunPanel::
            desktopExecutableSelectionRequested,
        this,
        &MainWindow::chooseDesktopGameExecutable);
    connect(
        desktopRunPanel,
        &DesktopRunPanel::sourceLocationRequested,
        this,
        [this](
            const QString& sessionId,
            const QString& file,
            quint32 line,
            quint32 column)
        {
            openDesktopRunSourceLocation(
                sessionId, file, line, column);
        });

    connect(
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::stateChanged,
        this,
        [this](DesktopRunSessionCoordinatorState state)
        {
            if (state ==
                DesktopRunSessionCoordinatorState::
                    Preparing)
            {
                desktopRunSessionBindingPending =
                    true;
                clearDesktopRunSessionSelection();
            }
            desktopRunPanel->setCoordinatorState(state);
            updateDesktopRunActionStates();
        });
    connect(
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::sessionPrepared,
        this,
        [this](
            const DesktopRunSessionPresentation& session)
        {
            desktopRunSessionBindingPending = false;
            desktopRunPanel->setSession(
                session,
                true);
            currentDesktopRunSessionId =
                session.sessionId;
            currentDesktopRunReferences =
                std::move(
                    pendingDesktopRunReferences);
            pendingDesktopRunReferences.clear();
            currentDesktopRunReferenceSessionId =
                session.sessionId;
            synchronizeStoryGraphRuntimeTraceSession();
        });
    connect(
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::
            standardOutputReceived,
        desktopRunPanel,
        &DesktopRunPanel::appendStandardOutput);
    connect(
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::
            standardErrorReceived,
        desktopRunPanel,
        &DesktopRunPanel::appendStandardError);
    connect(
        desktopRunCoordinator,
        &DesktopRunSessionCoordinator::
            terminalResultChanged,
        this,
        [this](
            const DesktopRunSessionTerminalResult& result)
        {
            desktopRunSessionBindingPending = false;
            pendingDesktopRunReferences.clear();
            desktopRunPanel->setTerminalResult(result);
            if (storyGraphWindow)
            {
                storyGraphWindow->
                    finalizeRuntimeTraceSession(
                        result.sessionId,
                        result.forcedKill);
            }
            if (result.succeeded())
            {
                statusLabel->setText(
                    tr("试玩完成，可以继续编辑。"));
            }
            else if (result.outcome == DesktopRunSessionCoordinatorOutcome::StoppedByUser)
            {
                statusLabel->setText(tr("已停止试玩，可以继续编辑。"));
            }
            else if (!result.sessionPath.isEmpty())
            {
                statusLabel->setText(
                    tr("试玩结束；可在详细信息中查看问题。"));
            }
            else
            {
                statusLabel->setText(
                    tr("试玩未能启动：%1")
                        .arg(result.message));
            }
            restorePlaytestEditingPosition();
            updateDesktopRunActionStates();
        });
}

void MainWindow::compactDesktopRunDock()
{
    if (!desktopRunDock ||
        !desktopRunPanel ||
        desktopRunPanel->detailsExpanded() ||
        desktopRunDock->isFloating() ||
        dockWidgetArea(desktopRunDock) !=
            Qt::BottomDockWidgetArea)
    {
        return;
    }

    const int requestedHeight =
        desktopRunDock->minimumSizeHint().height();
    resizeDocks(
        {desktopRunDock},
        {requestedHeight},
        Qt::Vertical);
}

bool MainWindow::hasPlayableDirectory() const
{
    if (ProjectManager::instance().isProjectOpen())
        return !activeAssetsPath().isEmpty();
    return directorySelection.hasActivePack() && !directorySelection.activePack.profile.resourceOnly;
}

void MainWindow::refreshDesktopRunProjectContext()
{
    const ProjectManager& projectManager =
        ProjectManager::instance();
    desktopRunPanel->setProjectRuntimeConfiguration(
        playtestConfiguration(), hasPlayableDirectory(), activeAssetsPath());
    desktopRunPanel->setActiveResourcePackId(
        projectManager.isProjectOpen()
        ? projectManager.activeResourcePackId()
        : directorySelection.activeResourcePackId);

    QSettings settings = createSettings();
    const EditorSettings::DesktopExecutableValidation
        executable =
            EditorSettings::readDesktopGameExecutable(
                settings);
    desktopRunPanel->setDesktopExecutable(
        executable.executablePath,
        executable.succeeded());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

QString MainWindow::directorySettingsKey() const
{
    const auto path = EditorAssetPath::comparisonKey(activeAssetsPath());
    return QStringLiteral("gameDirectories/") + QString::fromLatin1(
        QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString MainWindow::recentFilesSettingsKey() const
{
    return !ProjectManager::instance().isProjectOpen() && directorySelection.hasActivePack()
        ? directorySettingsKey() + "/recentFiles" : QStringLiteral("recentFiles");
}

void MainWindow::rememberDirectoryDocuments()
{
    if (ProjectManager::instance().isProjectOpen() || directorySelection.activeRoot.isEmpty())
        return;
    QSettings settings = createSettings();
    auto session = captureProjectDocumentSession();
    if (deferredDependencyReload)
    {
        // Once the new manifest is on disk the old provider may no longer resolve.
        for (const auto& page : deferredDependencyReload->windows)
            if (std::none_of(session.windows.cbegin(), session.windows.cend(),
                    [&](const auto& open) { return open.primaryPath == page.primaryPath; }))
                session.windows.append(page);
    }
    const auto json = ProjectManager::documentSessionToJson(session);
    EditorSettings::setValueIfChanged(settings, directorySettingsKey() + "/documents",
        QJsonDocument(json).toJson(QJsonDocument::Compact));
    EditorSettings::synchronize(settings);
}

ProjectRuntimeConfiguration MainWindow::playtestConfiguration() const
{
    const auto& project = ProjectManager::instance();
    if (project.isProjectOpen())
        return project.runtimeConfiguration();
    ProjectRuntimeConfiguration configuration;
    if (!directorySelection.activeRoot.isEmpty())
    {
        const auto json = QJsonDocument::fromJson(
            createSettings().value(directorySettingsKey() + "/playtest").toByteArray());
        bool repaired = false;
        readProjectRuntimeConfiguration(json.object(), configuration, repaired);
    }
    return configuration;
}

SavedSceneLaunchPreparationResult MainWindow::preparePlaytestLaunch(
    const ProjectScene& scene, EditorRun::TargetKind targetKind,
    const QList<DesktopRunDocumentSnapshot>& snapshots) const
{
    const auto& project = ProjectManager::instance();
    if (project.isProjectOpen())
        return prepareTransientSceneLaunch(project, desktopRunDocumentRegistry(),
            scene, targetKind, snapshots);
    return prepareDirectorySceneLaunch(
        {directorySelection.collectionRoot, directorySelection.activeResourcePackId,
         directorySelection.activeResourcePackEntryKey},
        desktopRunDocumentRegistry(), scene, targetKind, snapshots);
}

MapEditorWindow* MainWindow::openSceneMap(const QString& mapPath) const
{
    const auto owner = documentWindows.value(ProjectDocumentRegistry::documentPathKey(
        QDir(activeAssetsPath()).filePath(mapPath)));
    return owner && !owner->property("jxqyDocumentClosed").toBool()
        ? qobject_cast<MapEditorWindow*>(owner->widget()) : nullptr;
}

bool MainWindow::useOpenSceneLists(ProjectScene& scene) const
{
    auto* window = openSceneMap(scene.mapPath);
    if (!window) return false;
    scene.npcPath = window->linkedSceneList(true);
    scene.objectPath = window->linkedSceneList(false);
    for (const auto& file : window->currentProjectDocuments())
    {
        QString relative;
        if (!EditorAssetPath::makeLogicalResourceRelativePath(activeAssetsPath(), file.filePath, relative)) continue;
        if (file.type == ProjectDocumentType::NpcList) scene.npcPath = relative;
        if (file.type == ProjectDocumentType::ObjectList) scene.objectPath = relative;
    }
    return true;
}

std::optional<ProjectScene> MainWindow::chooseDirectoryPlaytestScene(
    const QString& knownMap, const MapFileEditor* loadedMap, const QPoint& preferredStart,
    std::optional<ProjectDocumentType> currentList)
{
    const QString root = activeAssetsPath();
    QString map = knownMap;
    if (map.isEmpty() && FilePickerHelper::chooseResourceFile(this, root, {"map"},
            {"*.map", "*.tmx"}, {}, &map).isEmpty())
        return std::nullopt;

    const bool fromMapWindow = loadedMap != nullptr;
    if (!loadedMap)
        if (auto* open = openSceneMap(map)) loadedMap = &open->getMapEditor();
    MapFileEditor mapFromDisk;
    if (!loadedMap)
    {
        const QString path = ContentAuthoring::resolve(root, map);
        if (path.isEmpty() || !mapFromDisk.loadFromFile(path.toUtf8().toStdString()))
        {
            QMessageBox::warning(this, tr("无法试玩"), tr("无法读取地图 %1。").arg(map));
            return std::nullopt;
        }
        loadedMap = &mapFromDisk;
    }

    const QPoint center = preferredStart.x() < 0 || preferredStart.y() < 0
        ? QPoint(loadedMap->getWidth() / 2, loadedMap->getHeight() / 2)
        : preferredStart;
    std::optional<QPoint> start;
    int nearestDistance = std::numeric_limits<int>::max();
    for (int y = 0; y < loadedMap->getHeight(); ++y)
        for (int x = 0; x < loadedMap->getWidth(); ++x)
        {
            const QPoint tile(x, y);
            const int distance = (tile - center).manhattanLength();
            if (distance < nearestDistance &&
                isWalkableTile(*loadedMap, tile) &&
                loadedMap->getTileTrap(x, y) == 0)
            {
                start = tile;
                nearestDistance = distance;
            }
        }
    if (!start)
    {
        QMessageBox::information(this, tr("无法试玩"), tr("这张地图没有找到可作为起点的格子。"));
        return std::nullopt;
    }
    ProjectScene scene;
    scene.id = QStringLiteral("current-map");
    scene.name = QFileInfo(map).completeBaseName();
    scene.mapPath = map;
    scene.playerPosition = *start;
    if (fromMapWindow || useOpenSceneLists(scene)) return scene;
    const auto lists = MapSceneLists::resolve(root, map);
    for (bool npc : {true, false})
    {
        if (currentList && (*currentList == ProjectDocumentType::NpcList) == npc) continue;
        auto& selected = npc ? scene.npcPath : scene.objectPath;
        selected = npc ? lists.selectedNpc : lists.selectedObject;
        auto choices = npc ? lists.npcs : lists.objects;
        if (!selected.isNull() || choices.size() < 2) continue;
        choices.append(tr("不加载"));
        bool accepted = false;
        selected = QInputDialog::getItem(this, tr("选择试玩场景"),
            npc ? tr("%1 的 NPC 列表").arg(scene.name) : tr("%1 的物体列表").arg(scene.name),
            choices, 0, false, &accepted);
        if (!accepted) return std::nullopt;
        if (selected == choices.last()) selected.clear();
        MapSceneLists::remember(root, map, npc, selected);
    }
    return scene;
}

std::optional<ProjectScene> MainWindow::defaultContentPlaytestScene(const QString& title)
{
    const auto configuration = playtestConfiguration();
    const QString selected = desktopRunPanel->selectedSceneId();
    for (const QString& id : {selected, configuration.defaultSceneId})
        for (const ProjectScene& scene : configuration.scenes)
            if (scene.id == id)
                return scene;
    if (!ProjectManager::instance().isProjectOpen())
        return chooseDirectoryPlaytestScene();
    QMessageBox::information(this, title, tr("请先在试玩设置里选择一个场景。"));
    return std::nullopt;
}

MainWindow::PlaytestTarget MainWindow::currentPlaytestTarget()
{
    if (!hasPlayableDirectory())
        return {tr("试玩"), !directorySelection.hasActivePack()
            ? tr("请先选择游戏或 MOD") : tr("公共资源不能单独试玩，请切换到游戏或 MOD"), {}};

    auto* subWindow = ui->mdiArea->currentSubWindow();
    QWidget* document = subWindow ? subWindow->widget() : nullptr;

    if (auto* map = qobject_cast<MapEditorWindow*>(document); map && map->getMapEditor().isLoaded())
    {
        const QString fileName = QFileInfo(map->currentMapPath()).fileName();
        return {tr("试玩当前地图"), fileName.isEmpty() ? tr("当前地图：未保存地图") : tr("当前地图：%1").arg(fileName),
            [this, map]() { runCurrentMap(map); }};
    }
    if (auto* script = qobject_cast<ScriptEditorWindow*>(document);
        script && script->isRunnableScript() && !script->isEmptyEditor())
    {
        const QString fileName = QFileInfo(script->currentFilePath()).fileName();
        QString description = fileName.isEmpty() ? tr("当前脚本：未保存脚本") : tr("当前脚本：%1").arg(fileName);
        if (script->hasUnsavedChanges())
            description += tr("（包含尚未保存的修改）");
        return {tr("试玩当前脚本"), description, [this, script]() { runCurrentScript(script); }};
    }
    if (auto* magic = qobject_cast<MagicEditorWindow*>(document); magic && !magic->isEmptyEditor())
    {
        return {tr("试玩当前武功"), tr("当前武功：%1").arg(magic->displayName()),
            [magic]() { magic->requestPlaytest(); }};
    }
    if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(document); goods && !goods->isEmptyEditor())
    {
        const bool shop = goods->documentKind() == GoodsShopDocumentKind::Shop;
        return {shop ? tr("试玩当前商店") : tr("试玩当前物品"),
            (shop ? tr("当前商店：%1") : tr("当前物品：%1")).arg(goods->displayName()),
            [goods]() { goods->requestPlaytest(); }};
    }
    if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(document);
        dialogue && !dialogue->currentSectionName().isEmpty())
    {
        return {tr("试玩当前对话"), tr("当前对话：%1").arg(dialogue->currentSectionName()),
            [this, dialogue]() { runCurrentDialogue(dialogue); }};
    }
    if (auto* entity = qobject_cast<NpcDataEditorWindow*>(document))
    {
        if (const auto list = entity->currentPlaytestList())
        {
            const QString map = entity->currentPlaytestMap();
            return {tr("试玩当前列表"), tr("当前%1列表：%2（%3）")
                .arg(list->type == ProjectDocumentType::NpcList ? "NPC" : tr("物体"),
                    QFileInfo(list->filePath).fileName(), map.isEmpty() ? tr("选定场景") : map),
                [this, entity]() { runCurrentEntityList(entity); }};
        }
    }

    const QString sceneId = desktopRunPanel->selectedSceneId();
    auto launch = [this, sceneId]() { runSavedScene(sceneId); };
    if (sceneId.isEmpty())
    {
        if (!ProjectManager::instance().isProjectOpen())
            return {tr("选择地图试玩…"), tr("选择一张地图开始试玩"), launch};
        return {tr("试玩…"), tr("请先在试玩设置中指定默认场景"), launch};
    }
    const bool isDefault = desktopRunPanel->selectedSceneIsDefault();
    QString description = (isDefault ? tr("默认场景：%1") : tr("所选场景：%1"))
        .arg(desktopRunPanel->selectedSceneName());
    if (qobject_cast<ImageEditorWindow*>(document))
        description += tr("，请在引用图片的内容中查看效果");
    else if (qobject_cast<MenuEditorWindow*>(document))
        description += tr("，保存后在游戏中打开对应界面");
    else if (qobject_cast<NpcDataEditorWindow*>(document))
        description += tr("，请在试玩设置中选择要加载的列表");
    return {isDefault ? tr("试玩默认场景") : tr("试玩所选场景"), description, launch};
}

void MainWindow::refreshPlaytestTargetPresentation()
{
    if (!desktopRunPanel || !desktopRunAction)
        return;
    const auto target = currentPlaytestTarget();
    desktopRunAction->setText(target.actionText);
    desktopRunAction->setStatusTip(target.description);
    desktopRunAction->setToolTip(target.description);
    desktopRunPanel->setPlaytestTargetText(target.description);
    if (auto* play = workspaceHome->findChild<QPushButton*>("homePlay"))
    {
        play->setText(target.actionText);
        play->setToolTip(target.description);
    }
}

void MainWindow::updateDesktopRunActionStates()
{
    updateWorkspaceHome();
    if (!desktopRunCoordinator ||
        !desktopRunPanel)
    {
        return;
    }
    const DesktopRunSessionCoordinatorState state =
        desktopRunCoordinator->state();
    const bool active =
        desktopRunCoordinator->isActive();
    const ProjectManager& projectManager =
        ProjectManager::instance();
    const bool authoringEnabled =
        !projectAssetMigrationInProgress;
    const bool runRequestEnabled = !active;
    const bool hasContent = !activeAssetsPath().isEmpty();
    const bool hasGameDirectory = hasPlayableDirectory();
    const bool hasProfile = projectManager.isProjectOpen() || directorySelection.hasActivePack();
    ui->newGameAction->setEnabled(authoringEnabled && !projectManager.isProjectOpen());
    ui->importGameAction->setEnabled(ui->newGameAction->isEnabled());
    ui->openDocumentAction->setEnabled(authoringEnabled);
    updateSaveActionStates();
    ui->sceneMenu->setEnabled(authoringEnabled && hasGameDirectory && !active);
    ui->publishInfoAction->setEnabled(authoringEnabled && hasProfile);
    ui->publishPackageAction->setEnabled(authoringEnabled && hasProfile);
    ui->editProfileTextAction->setEnabled(authoringEnabled && (hasProfile ||
        (hasContent && ResourcePackScanner::hasManifest(activeAssetsPath()))));
    ui->openMagicEditorAction->setEnabled(authoringEnabled && hasContent);
    ui->openGoodsShopEditorAction->setEnabled(authoringEnabled && hasContent);
    ui->openDialogueEditorAction->setEnabled(authoringEnabled && hasContent);
    ui->assetReferenceCheckAction->setEnabled(authoringEnabled && hasContent);
    if (currentGameAction)
    {
        currentGameAction->setVisible(!projectManager.isProjectOpen());
        currentGameAction->setEnabled(authoringEnabled);
        const QString name = gameName();
        currentGameAction->setText(name.isEmpty()
            ? (directorySelection.collectionRoot.isEmpty() ? tr("选择资源目录…") : tr("选择游戏…"))
            : tr("当前游戏：%1").arg(name));
        currentGameAction->setToolTip(directorySelection.collectionRoot.isEmpty()
            ? ui->setAssetsPathAction->statusTip()
            : tr("管理或切换游戏\n%1").arg(QDir::toNativeSeparators(directorySelection.collectionRoot)));
    }
    desktopRunAction->setEnabled(runRequestEnabled && authoringEnabled && hasGameDirectory);
    if (auto* play = workspaceHome->findChild<QPushButton*>("homePlay"))
    {
        play->setVisible(hasGameDirectory);
        play->setEnabled(desktopRunAction->isEnabled());
    }
    desktopRunStopAction->setEnabled(
        state ==
            DesktopRunSessionCoordinatorState::Preparing ||
        state ==
            DesktopRunSessionCoordinatorState::Starting ||
        state ==
            DesktopRunSessionCoordinatorState::Running);

    ui->runtimeConfigurationAction->setEnabled(
        authoringEnabled &&
        hasGameDirectory);
    ui->batchConvertAction->setEnabled(
        authoringEnabled);
    ui->exportAndroidExternalResourceAction->setEnabled(authoringEnabled && hasProfile);
    ui->openResourceProfileEditorAction->setEnabled(authoringEnabled && hasProfile);
    ui->setAssetsPathAction->setEnabled(
        authoringEnabled);
    ui->setAssetsPathAction->setVisible(!projectManager.isProjectOpen());
    const bool directoryMode = !projectManager.isProjectOpen() && authoringEnabled;
    ui->selectGameAction->setEnabled(directoryMode && !directorySelection.collectionRoot.isEmpty());
    ui->selectGameAction->setToolTip(directorySelection.collectionRoot.isEmpty()
        ? ui->selectGameAction->statusTip()
        : tr("资源目录 %1").arg(QDir::toNativeSeparators(directorySelection.collectionRoot)));
    ui->openImageEditorAction->setEnabled(
        authoringEnabled);
    ui->openMapEditorAction->setEnabled(
        authoringEnabled);
    ui->openMenuEditorAction->setEnabled(authoringEnabled && hasGameDirectory);
    ui->openScriptEditorAction->setEnabled(
        authoringEnabled);
    ui->openNpcDataEditorAction->setEnabled(
        authoringEnabled);
    ui->scriptProjectSearchAction->setEnabled(authoringEnabled && hasContent);
    ui->closeCurrentAction->setEnabled(
        authoringEnabled &&
        ui->mdiArea->activeSubWindow());
    QMdiSubWindow* activeSubWindow =
        ui->mdiArea->activeSubWindow();
    const bool activeAuthoringSurface =
        activeSubWindow &&
        activeSubWindow->property(
            "editorAuthoringSurface").toBool();
    for (QMdiSubWindow* subWindow :
         ui->mdiArea->subWindowList())
    {
        const bool authoringSurface =
            subWindow->property(
                "editorAuthoringSurface").toBool();
        subWindow->setEnabled(
            authoringEnabled || !authoringSurface);
    }
    if (!authoringEnabled &&
        activeAuthoringSurface &&
        storyGraphSubWindow &&
        storyGraphSubWindow->isEnabled())
    {
        storyGraphSubWindow->show();
        ui->mdiArea->setActiveSubWindow(
            storyGraphSubWindow);
        storyGraphSubWindow->raise();
    }
    if (projectExplorerDock)
    {
        projectExplorerDock->setEnabled(
            authoringEnabled);
    }
    updateRecentFileActions();
}

ProjectDocumentRegistry
MainWindow::desktopRunDocumentRegistry() const
{
    ProjectDocumentRegistry runRegistry =
        documentRegistry;
    auto includeDocuments =
        [&runRegistry](
            const QList<ProjectDocumentState>& documents)
        {
            for (ProjectDocumentState document :
                 documents)
            {
                if (document.filePath.trimmed().isEmpty())
                    continue;

                document.filePath =
                    EditorAssetPath::
                        normalizedAbsolutePath(
                            document.filePath);
                const ProjectDocumentState* existing =
                    runRegistry.findDocument(
                        document.filePath);
                if (!existing)
                {
                    runRegistry.registerDocument(
                        document.filePath,
                        document.type,
                        document.dirty);
                    continue;
                }

                runRegistry.updateDocumentState(
                    document.filePath,
                    document.type,
                    existing->dirty || document.dirty);
            }
        };

    for (auto* subWindow : ui->mdiArea->subWindowList())
        if (!subWindow->property("jxqyDocumentClosed").toBool())
            includeDocuments(editorDocuments(subWindow->widget()));
    return runRegistry;
}

static QString unnamedSceneListPath(bool npc)
{
    return npc ? QStringLiteral("ini/npc/__jxqy_editor_current__/current.npc")
               : QStringLiteral("ini/obj/__jxqy_editor_current__/current.obj");
}

QList<DesktopRunDocumentSnapshot>
MainWindow::desktopRunDocumentSnapshots(ProjectScene* currentScene) const
{
    const auto* currentMap = currentScene ? openSceneMap(currentScene->mapPath) : nullptr;
    QList<DesktopRunDocumentSnapshot> snapshots;
    for (QMdiSubWindow* subWindow :
         ui->mdiArea->subWindowList())
    {
        if (subWindow->property("jxqyDocumentClosed").toBool()) continue;
        QWidget* widget = subWindow->widget();
        if (auto* scriptWindow =
                qobject_cast<ScriptEditorWindow*>(widget))
        {
            snapshots.append(
                scriptWindow->
                    desktopRunDocumentSnapshot());
        }
        else if (auto* mapWindow =
                     qobject_cast<MapEditorWindow*>(widget))
        {
            auto documents = mapWindow->desktopRunGenericDocumentSnapshots();
            if (currentMap == mapWindow)
            {
                // Placing the first entity can create an unsaved list with no
                // path. Only this scene's map may supply that temporary list.
                for (auto& item : documents)
                {
                    const bool npc = item.type == ProjectDocumentType::NpcList;
                    if ((!npc && item.type != ProjectDocumentType::ObjectList) || !item.filePath.isEmpty())
                        continue;
                    auto& path = npc ? currentScene->npcPath : currentScene->objectPath;
                    if (!path.isEmpty()) continue;
                    path = unnamedSceneListPath(npc);
                    item.overlayVirtualPath = path;
                    item.includeInOverlay = true;
                }
            }
            snapshots.append(std::move(documents));
        }
        else if (auto* npcDataWindow =
                     qobject_cast<NpcDataEditorWindow*>(
                         widget))
        {
            snapshots.append(
                npcDataWindow->
                    desktopRunDocumentSnapshots());
        }
        else if (auto* magicWindow =
                     qobject_cast<MagicEditorWindow*>(widget))
        {
            snapshots.append(
                magicWindow->desktopRunDocumentSnapshot());
        }
        else if (auto* goodsShopWindow =
                     qobject_cast<GoodsShopEditorWindow*>(widget))
        {
            snapshots.append(
                goodsShopWindow->desktopRunDocumentSnapshot());
        }
        else if (auto* dialogueWindow =
                     qobject_cast<DialogueEditorWindow*>(widget))
        {
            snapshots.append(
                dialogueWindow->desktopRunDocumentSnapshot());
        }
    }
    return snapshots;
}

void MainWindow::chooseDesktopGameExecutable()
{
    if (desktopRunCoordinator->isActive())
        return;

    QSettings settings = createSettings();
    const QString currentPath =
        settings.value(
            QString::fromLatin1(
                EditorSettings::DesktopGameExecutableKey))
            .toString();
    const QString selectedPath =
        QFileDialog::getOpenFileName(
            this,
            tr("选择桌面游戏可执行文件"),
            currentPath.isEmpty()
            ? QCoreApplication::applicationDirPath()
            : QFileInfo(currentPath).absolutePath(),
#ifdef Q_OS_WIN
            tr("可执行文件 (*.exe);;所有文件 (*.*)")
#else
            tr("所有文件 (*)")
#endif
        );
    if (selectedPath.isEmpty())
        return;

    const EditorSettings::DesktopExecutableValidation
        validation =
            EditorSettings::
                validateDesktopGameExecutable(
                    selectedPath);
    if (!validation.succeeded())
    {
        QMessageBox::warning(
            this,
            tr("游戏可执行文件无效"),
            desktopExecutableErrorText(
                static_cast<int>(
                    validation.error)));
        return;
    }

    QString errorMessage;
    if (!EditorSettings::writeDesktopGameExecutable(
            settings,
            selectedPath,
            &errorMessage))
    {
        QMessageBox::warning(
            this,
            tr("保存游戏可执行文件失败"),
            tr("无法把本机游戏路径写入编辑器设置：%1")
                .arg(errorMessage));
        return;
    }
    refreshDesktopRunProjectContext();
    statusLabel->setText(
        tr("桌面游戏可执行文件已更新。"));
}

QString MainWindow::desktopExecutableErrorText(
    int errorValue) const
{
    const auto error =
        static_cast<
            EditorSettings::DesktopExecutableError>(
                errorValue);
    switch (error)
    {
    case EditorSettings::DesktopExecutableError::None:
        return QString();
    case EditorSettings::DesktopExecutableError::NotSet:
        return tr("尚未选择桌面游戏可执行文件。");
    case EditorSettings::DesktopExecutableError::
        DoesNotExist:
        return tr("所选可执行文件不存在。");
    case EditorSettings::DesktopExecutableError::IsDirectory:
        return tr("所选路径是目录，不是可执行文件。");
    case EditorSettings::DesktopExecutableError::
        NotRegularFile:
        return tr("所选路径不是普通文件。");
    case EditorSettings::DesktopExecutableError::
        NotExecutable:
        return tr("所选文件没有当前平台要求的可执行权限。");
    case EditorSettings::DesktopExecutableError::
        BundleExecutableMissing:
        return tr("所选 macOS 应用包缺少有效的主可执行文件。");
    case EditorSettings::DesktopExecutableError::
        SettingsWriteFailed:
        return tr("无法保存桌面游戏可执行文件设置。");
    }
    return tr("桌面游戏可执行文件无效。");
}

bool MainWindow::desktopRunPrerequisitesReady(
    const QString& failureTitle)
{
    if (projectAssetMigrationInProgress ||
        desktopRunCoordinator->isActive())
    {
        return false;
    }
    if (!hasPlayableDirectory())
    {
        QMessageBox::information(
            this,
            failureTitle,
            tr("请先打开游戏或 MOD 目录。"));
        return false;
    }

    QSettings settings = createSettings();
    const EditorSettings::DesktopExecutableValidation
        executable =
            EditorSettings::readDesktopGameExecutable(
                settings);
    if (!executable.succeeded())
    {
        QMessageBox dialog(QMessageBox::Warning, failureTitle,
            desktopExecutableErrorText(static_cast<int>(executable.error)),
            QMessageBox::Cancel, this);
        auto* choose = dialog.addButton(tr("选择游戏程序…"), QMessageBox::ActionRole);
        dialog.exec();
        if (dialog.clickedButton() == choose)
            chooseDesktopGameExecutable();
        return false;
    }
    return confirmDependencyIssues(tr("试玩"));
}

void MainWindow::showPlaytestProblem(
    const QString& title,
    const QString& message,
    const QString& details)
{
    QMessageBox dialog(
        QMessageBox::Warning,
        title,
        message,
        QMessageBox::Ok,
        this);
    if (!details.trimmed().isEmpty())
        dialog.setDetailedText(details);
    dialog.exec();
}

bool MainWindow::currentTargetVirtualPath(
    const QString& absolutePath,
    const QString& activeContentRoot,
    QString& virtualPath,
    QString& diagnosticCode) const
{
    virtualPath.clear();
    diagnosticCode.clear();
    if (absolutePath.trimmed().isEmpty())
    {
        diagnosticCode =
            QStringLiteral(
                "editor_run.current_target.path_required");
        return false;
    }

    const QString normalizedPath =
        EditorAssetPath::normalizedAbsolutePath(
            absolutePath);
    if (activeContentRoot.trimmed().isEmpty() ||
        !EditorAssetPath::isLexicallyInside(
            activeContentRoot,
            normalizedPath))
    {
        diagnosticCode =
            QStringLiteral(
                "editor_run.current_target.outside_active_root");
        return false;
    }

    QString relativePath =
        QDir(activeContentRoot).relativeFilePath(
            normalizedPath);
    relativePath.replace(
        QLatin1Char('\\'), QLatin1Char('/'));
    if (!EditorAssetPath::normalizeResourcePath(
            relativePath,
            virtualPath))
    {
        diagnosticCode =
            QStringLiteral(
                "editor_run.current_target.outside_active_root");
        return false;
    }
    return true;
}

bool MainWindow::currentPlayableTargetVirtualPath(
    const QString& absolutePath,
    const QString& activeContentRoot,
    QString& virtualPath,
    QString& diagnosticCode) const
{
    virtualPath.clear();
    diagnosticCode.clear();
    if (absolutePath.trimmed().isEmpty())
    {
        diagnosticCode = QStringLiteral(
            "editor_run.current_target.path_required");
        return false;
    }

    const QString normalizedPath =
        EditorAssetPath::normalizedAbsolutePath(
            absolutePath);
    const QFileInfo information(normalizedPath);
    if (!information.exists() ||
        !information.isFile())
    {
        diagnosticCode = QStringLiteral(
            "editor_run.current_target.formal_reference_missing");
        return false;
    }

    const ResourceContentRootResolution resolution =
        ResourcePackScanner::resolveContentRoots(
            activeContentRoot);
    for (const ResourceContentRoot& root : resolution.roots)
    {
        if (!root.available ||
            !EditorAssetPath::isLexicallyInside(
                root.rootPath,
                normalizedPath))
        {
            continue;
        }

        QString relativePath =
            QDir(root.rootPath).relativeFilePath(
                normalizedPath);
        relativePath.replace(
            QLatin1Char('\\'), QLatin1Char('/'));
        if (EditorAssetPath::normalizeResourcePath(
                relativePath,
                virtualPath))
        {
            return true;
        }
    }

    diagnosticCode = QStringLiteral(
        "editor_run.current_target.outside_project_content");
    return false;
}

bool MainWindow::startPreparedDesktopRunTarget(
    SavedSceneLaunchPreparationResult preparation,
    const QString& failureTitle,
    const QString& preparingStatus)
{
    if (!preparation.dirtyDocuments.isEmpty())
    {
        QStringList files;
        for (const ProjectDocumentState& document :
             preparation.dirtyDocuments)
        {
            const QString fileName =
                QFileInfo(document.filePath).fileName();
            files.append(
                fileName.isEmpty()
                ? tr("未保存文档")
                : fileName);
        }
        showPlaytestProblem(
            failureTitle,
            tr("有相关内容尚未准备好。请先保存或关闭这些文档后再试玩：\n%1")
                .arg(files.join(QLatin1Char('\n'))));
        return false;
    }
    if (!preparation.issues.isEmpty() ||
        !preparation.prepared)
    {
        QStringList lines;
        for (const SavedSceneLaunchPreparationIssue& issue :
             preparation.issues)
        {
            QString line =
                issue.diagnosticCode.isEmpty()
                ? tr("准备错误 %1")
                      .arg(
                          static_cast<int>(
                              issue.error))
                : issue.diagnosticCode;
            if (!issue.fieldName.isEmpty())
                line += tr("；字段：%1").arg(issue.fieldName);
            if (!issue.virtualPath.isEmpty())
                line += tr("；资源：%1").arg(issue.virtualPath);
            if (!issue.absolutePath.isEmpty())
                line += tr("；路径：%1").arg(issue.absolutePath);
            lines.append(line);
        }
        showPlaytestProblem(
            failureTitle,
            tr("请检查试玩设置和相关资源。展开详情可查看原因。"),
            lines.join(QLatin1Char('\n')));
        return false;
    }

#ifdef JXQY_EDITOR_ENABLE_TEST_HOOKS
    if (inspectPlaytestLaunch)
    {
        inspectPlaytestLaunch(*preparation.prepared);
        return true;
    }
#endif
    QSettings settings = createSettings();
    const EditorSettings::DesktopExecutableValidation
        executable =
            EditorSettings::readDesktopGameExecutable(
                settings);
    if (!executable.succeeded())
    {
        QMessageBox::warning(
            this,
            failureTitle,
            desktopExecutableErrorText(
                static_cast<int>(
                    executable.error)));
        return false;
    }

    const DesktopRunSessionBaseResult sessionBase =
        ensureDefaultDesktopRunSessionBase();
    if (!sessionBase.succeeded())
    {
        showPlaytestProblem(
            tr("无法准备试玩"),
            tr("编辑器无法准备试玩所需的临时空间。"),
            tr("%1\n路径：%2")
                .arg(sessionBase.message,
                     sessionBase.problemPath));
        return false;
    }

    pendingDesktopRunReferences =
        preparation.prepared->references;
    desktopRunPanel->setActiveResourcePackId(
        preparation.prepared->
            canonicalActiveResourcePackId);

    DesktopRunSessionRequest request;
    request.executablePath =
        executable.executablePath;
    request.trustedSessionsBaseDirectory =
        sessionBase.path;
    request.preparedLaunch =
        std::move(*preparation.prepared);

    playtestReturnSubWindow =
        ui->mdiArea->activeSubWindow();
    if (!playtestReturnSubWindow)
    {
        playtestReturnSubWindow =
            ui->mdiArea->currentSubWindow();
    }
    playtestReturnFocusWidget.clear();
    if (playtestReturnSubWindow &&
        lastDocumentFocusWidget)
    {
        QWidget* document =
            playtestReturnSubWindow->widget();
        if (lastDocumentFocusWidget == document ||
            document->isAncestorOf(
                lastDocumentFocusWidget))
        {
            playtestReturnFocusWidget =
                lastDocumentFocusWidget;
        }
    }

    desktopRunDock->show();
    desktopRunDock->raise();
    const bool removingPreviousSession =
        desktopRunCoordinator->hasCurrentSession();
    if (removingPreviousSession)
    {
        desktopRunPanel->setSessionCleanupInProgress(true);
    }
    const bool runAccepted =
        desktopRunCoordinator->start(request);
    if (removingPreviousSession)
    {
        desktopRunPanel->setSessionCleanupInProgress(false);
    }
    if (!runAccepted)
    {
        playtestReturnSubWindow.clear();
        playtestReturnFocusWidget.clear();
        pendingDesktopRunReferences.clear();
        QMessageBox::warning(
            this,
            tr("无法启动试玩"),
            tr("试玩请求未被接受；请重新检查游戏程序和当前运行状态。"));
        return false;
    }
    currentDesktopRunReferences.clear();
    currentDesktopRunReferenceSessionId.clear();
    statusLabel->setText(preparingStatus);
    return true;
}

void MainWindow::playtestActiveTarget()
{
    if (!desktopRunAction->isEnabled())
        return;
    const auto target = currentPlaytestTarget();
    if (target.launch)
        target.launch();
}

void MainWindow::restorePlaytestEditingPosition()
{
    const QPointer<QMdiSubWindow> subWindow =
        playtestReturnSubWindow;
    const QPointer<QWidget> focusWidget =
        playtestReturnFocusWidget;
    playtestReturnSubWindow.clear();
    playtestReturnFocusWidget.clear();
    if (!subWindow)
        return;

    QTimer::singleShot(
        0,
        this,
        [this, subWindow, focusWidget]()
        {
            if (!subWindow)
                return;
            subWindow->show();
            ui->mdiArea->setActiveSubWindow(
                subWindow);
            subWindow->raise();
            if (focusWidget)
            {
                focusWidget->setFocus(
                    Qt::OtherFocusReason);
            }
            else if (subWindow->widget())
            {
                subWindow->widget()->setFocus(
                    Qt::OtherFocusReason);
            }
        });
}

bool MainWindow::runSavedScene(const QString& sceneId)
{
    const QString failureTitle =
        tr("无法试玩场景");
    if (!desktopRunPrerequisitesReady(
            failureTitle))
        return false;

    ProjectManager& projectManager =
        ProjectManager::instance();
    if (!projectManager.isProjectOpen())
    {
        const auto configuration = playtestConfiguration();
        for (const ProjectScene& scene : configuration.scenes)
            if (scene.id == sceneId)
                return startPreparedDesktopRunTarget(
                    preparePlaytestLaunch(scene, EditorRun::TargetKind::Scene, desktopRunDocumentSnapshots()),
                    failureTitle, tr("正在准备试玩场景…"));
        const auto scene = chooseDirectoryPlaytestScene();
        return scene && startPreparedDesktopRunTarget(
            preparePlaytestLaunch(*scene, EditorRun::TargetKind::Scene, desktopRunDocumentSnapshots()),
            failureTitle, tr("正在准备试玩地图…"));
    }
    if (sceneId.isEmpty())
    {
        QMessageBox::information(
            this,
            failureTitle,
            tr("请在试玩设置中指定默认场景，或打开要试玩的地图、脚本。"));
        return false;
    }

    SavedSceneLaunchPreparationResult preparation =
        prepareSavedSceneLaunch(
            projectManager,
            desktopRunDocumentRegistry(),
            sceneId,
            desktopRunDocumentSnapshots());
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        tr("场景试玩准备失败"),
        tr("正在准备试玩场景…"));
}

bool MainWindow::runCurrentMap(
    MapEditorWindow* window, const QPoint& startTile)
{
    const QString failureTitle =
        tr("无法试玩当前地图");
    if (!window ||
        !desktopRunPrerequisitesReady(
            failureTitle))
    {
        return false;
    }

    const MapEditorWindow::DesktopRunSnapshotBundle
        bundle =
            window->desktopRunSnapshotBundle();
    if (!bundle.mapLoaded)
    {
        QMessageBox::information(
            this,
            failureTitle,
            tr("地图窗口尚未加载 MAP。"));
        return false;
    }

    const QString activeContentRoot =
        activeAssetsPath();
    if (bundle.assetsBasePath.isEmpty() ||
        EditorAssetPath::logicalComparisonKey(
            bundle.assetsBasePath) !=
            EditorAssetPath::logicalComparisonKey(
                activeContentRoot))
    {
        QMessageBox::warning(
            this,
            failureTitle,
            tr("当前地图不在当前游戏目录中，无法直接试玩。"));
        return false;
    }

    QString mapVirtualPath;
    QString diagnosticCode;
    const QString unsavedMapVirtualPath =
        QStringLiteral(
            "map/__jxqy_editor_current__/current.map");
    if (bundle.currentMapFilePath.trimmed().isEmpty())
    {
        mapVirtualPath = unsavedMapVirtualPath;
    }
    else if (!currentTargetVirtualPath(
                 bundle.currentMapFilePath,
                 activeContentRoot,
                 mapVirtualPath,
                 diagnosticCode))
    {
        QMessageBox::warning(
            this,
            failureTitle,
            tr("请先把当前地图保存到当前游戏目录后再试玩。"));
        return false;
    }

    auto companionVirtualPath =
        [this, &failureTitle, &activeContentRoot](
            bool open,
            const QString& absolutePath,
            const QString& label,
            const QString& unsavedVirtualPath,
            QString& virtualPath)
        {
            virtualPath.clear();
            if (!open)
                return true;
            if (absolutePath.trimmed().isEmpty())
            {
                virtualPath = unsavedVirtualPath;
                return true;
            }
            QString code;
            if (!currentTargetVirtualPath(
                    absolutePath,
                    activeContentRoot,
                    virtualPath,
                    code))
            {
                showPlaytestProblem(
                    failureTitle,
                    tr("请先把已打开的 %1 列表保存到当前游戏目录后再试玩。")
                        .arg(label),
                    tr("%1\n路径：%2")
                        .arg(code, absolutePath));
                return false;
            }
            return true;
        };

    QString npcVirtualPath;
    QString objectVirtualPath;
    if (!companionVirtualPath(
            bundle.npcListOpen,
            bundle.currentNpcFilePath,
            tr("NPC"),
            unnamedSceneListPath(true),
            npcVirtualPath) ||
        !companionVirtualPath(
            bundle.objectListOpen,
            bundle.currentObjectFilePath,
            tr("OBJ"),
            unnamedSceneListPath(false),
            objectVirtualPath))
    {
        return false;
    }

    if (!bundle.npcListOpen) npcVirtualPath = window->linkedSceneList(true);
    if (!bundle.objectListOpen) objectVirtualPath = window->linkedSceneList(false);

    ProjectManager& projectManager =
        ProjectManager::instance();
    DesktopRunCurrentTargetResult target =
        selectCurrentMapTarget(
            playtestConfiguration(),
            mapVirtualPath,
            npcVirtualPath,
            objectVirtualPath,
            bundle.mapWidth,
            bundle.mapHeight,
            EditorAssetPath::caseSensitivity(
                activeContentRoot),
            desktopRunPanel->selectedSceneId());
    if (!projectManager.isProjectOpen() && target.matchingSceneIds.isEmpty())
    {
        auto scene = chooseDirectoryPlaytestScene(
            mapVirtualPath, &window->getMapEditor(), startTile);
        if (!scene)
            return false;
        scene->npcPath = npcVirtualPath;
        scene->objectPath = objectVirtualPath;
        target = {};
        target.target = std::move(scene);
    }
    if (!target.succeeded())
    {
        QString details = target.diagnosticCode;
        if (!target.matchingSceneIds.isEmpty())
        {
            details += tr("\n匹配场景：%1")
                .arg(
                    target.matchingSceneIds.join(
                        QStringLiteral(", ")));
        }
        showPlaytestProblem(
            failureTitle,
            tr("没有找到可用于当前地图的场景环境。请在试玩设置中补充或选择匹配场景。"),
            details);
        return false;
    }
    if (startTile.x() >= 0 && startTile.y() >= 0)
    {
        if (startTile.x() >= bundle.mapWidth || startTile.y() >= bundle.mapHeight ||
            !isWalkableTile(window->getMapEditor(), startTile))
        {
            QMessageBox::information(this, failureTitle, tr("请选一个可以行走的格子作为起点。"));
            return false;
        }
        target.target->playerPosition = startTile;
        target.warningCodes.clear();
    }

    QList<DesktopRunDocumentSnapshot> snapshots =
        bundle.documents;
    for (DesktopRunDocumentSnapshot& snapshot :
         snapshots)
    {
        // A current-map target is bound to the captured in-memory bytes even
        // when a direct document is currently clean.
        snapshot.includeInOverlay = true;
        if (!snapshot.filePath.trimmed().isEmpty())
            continue;
        switch (snapshot.type)
        {
        case ProjectDocumentType::Map:
            snapshot.overlayVirtualPath =
                mapVirtualPath;
            break;
        case ProjectDocumentType::NpcList:
            snapshot.overlayVirtualPath =
                npcVirtualPath;
            break;
        case ProjectDocumentType::ObjectList:
            snapshot.overlayVirtualPath =
                objectVirtualPath;
            break;
        default:
            break;
        }
    }
    for (auto* page : ui->mdiArea->subWindowList())
    {
        if (page->property("jxqyDocumentClosed").toBool()) continue;
        auto* script = qobject_cast<ScriptEditorWindow*>(page->widget());
        if (script && script->isRunnableScript() && script->hasUnsavedChanges())
            snapshots.append(script->desktopRunDocumentSnapshot());
    }
    for (bool npc : {true, false})
    {
        const auto linked = window->linkedSceneList(npc);
        if (linked.isEmpty()) continue;
        const auto key = ProjectDocumentRegistry::documentPathKey(QDir(activeContentRoot).filePath(linked));
        const auto page = documentWindows.value(key);
        auto* list = page ? qobject_cast<NpcDataEditorWindow*>(page->widget()) : nullptr;
        if (!list || page->property("jxqyDocumentClosed").toBool()) continue;
        for (auto snapshot : list->desktopRunDocumentSnapshots())
        {
            if (ProjectDocumentRegistry::documentPathKey(snapshot.filePath) != key) continue;
            snapshot.includeInOverlay = true;
            snapshots.append(std::move(snapshot));
        }
    }
    SavedSceneLaunchPreparationResult preparation =
        preparePlaytestLaunch(
            *target.target,
            EditorRun::TargetKind::Map,
            snapshots);
    QString preparingStatus =
        tr("正在准备当前地图...");
    if (target.warningCodes.contains(
            QStringLiteral(
                "editor_run.current_map.player_position_fallback")))
    {
        preparingStatus +=
            tr(" 玩家起点超出地图，试玩将从左上角开始。");
    }
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        failureTitle,
        preparingStatus);
}

bool MainWindow::runCurrentEntityList(NpcDataEditorWindow* window)
{
    const QString title = tr("无法试玩当前列表");
    if (!window || !desktopRunPrerequisitesReady(title)) return false;
    auto snapshot = window->currentPlaytestList();
    if (!snapshot) return false;
    const QString root = activeAssetsPath();
    QString relative;
    if (!EditorAssetPath::makeLogicalResourceRelativePath(root, snapshot->filePath, relative))
    {
        showPlaytestProblem(title, tr("请先把当前列表保存到当前游戏目录后再试玩。"), snapshot->filePath);
        return false;
    }
    const QString map = MapSceneLists::mapResource(window->currentPlaytestMap());
    if (map.isEmpty() && !window->currentPlaytestMap().isEmpty())
    {
        QMessageBox::warning(this, title, tr("列表中的地图路径无效，请检查 Head.Map。"));
        return false;
    }
    auto target = selectCurrentEntityListTarget(playtestConfiguration(), relative,
        snapshot->type == ProjectDocumentType::NpcList, map, EditorAssetPath::caseSensitivity(root), desktopRunPanel->selectedSceneId());
    if (!ProjectManager::instance().isProjectOpen() && !target.succeeded())
    {
        auto scene = chooseDirectoryPlaytestScene(map, nullptr, QPoint(-1, -1), snapshot->type);
        if (!scene)
            return false;
        target = {};
        target.target = std::move(scene);
    }
    if (!target.succeeded())
    {
        showPlaytestProblem(title, tr("请在试玩设置中为列表所属地图配置场景和玩家起点。"), target.diagnosticCode);
        return false;
    }
    useOpenSceneLists(*target.target);
    if (snapshot->type == ProjectDocumentType::NpcList)
        target.target->npcPath = relative;
    else
        target.target->objectPath = relative;
    auto snapshots = desktopRunDocumentSnapshots(&*target.target);
    const auto current = std::find_if(snapshots.begin(), snapshots.end(), [&](const auto& item)
    { return ProjectDocumentRegistry::documentPathKey(item.filePath) == ProjectDocumentRegistry::documentPathKey(snapshot->filePath); });
    if (current == snapshots.end() || !current->serializationSupported)
    {
        showPlaytestProblem(title, tr("当前列表包含不能用于试玩的内容，请检查字段后重试。"), current == snapshots.end() ? QString() : current->diagnosticCode);
        return false;
    }
    current->includeInOverlay = true;
    return startPreparedDesktopRunTarget(preparePlaytestLaunch(
        *target.target, EditorRun::TargetKind::Scene, snapshots), title, tr("正在准备当前列表，包括未保存的修改…"));
}

bool MainWindow::runCurrentScript(
    ScriptEditorWindow* window)
{
    const QString failureTitle =
        tr("无法试玩当前脚本");
    if (!window ||
        !window->isRunnableScript() ||
        !desktopRunPrerequisitesReady(
            failureTitle))
    {
        return false;
    }

    DesktopRunDocumentSnapshot currentSnapshot =
        window->desktopRunDocumentSnapshot();
    const QString activeContentRoot =
        activeAssetsPath();
    QString scriptVirtualPath;
    QString diagnosticCode;
    if (currentSnapshot.filePath.trimmed().isEmpty())
    {
        scriptVirtualPath =
            QStringLiteral(
                "script/__jxqy_editor_current__/current.lua");
        currentSnapshot.overlayVirtualPath =
            scriptVirtualPath;
    }
    else if (!currentPlayableTargetVirtualPath(
                 currentSnapshot.filePath,
                 activeContentRoot,
                 scriptVirtualPath,
                 diagnosticCode))
    {
        showPlaytestProblem(
            failureTitle,
            tr("请先把当前脚本保存到当前游戏目录后再试玩。"),
            tr("%1\n路径：%2")
                .arg(diagnosticCode,
                     currentSnapshot.filePath));
        return false;
    }

    DesktopRunCurrentTargetResult target =
        selectCurrentScriptTarget(
            playtestConfiguration(),
            scriptVirtualPath,
            EditorAssetPath::caseSensitivity(
                activeContentRoot),
            desktopRunPanel->selectedSceneId());
    if (!ProjectManager::instance().isProjectOpen())
    {
        const QString map = scriptVirtualPath.startsWith("script/map/", Qt::CaseInsensitive)
            && scriptVirtualPath.count('/') >= 3
            ? MapSceneLists::mapForScript(activeContentRoot, scriptVirtualPath.section('/', 2, 2)) : QString();
        if ((!target.succeeded() && target.error == DesktopRunCurrentTargetError::BaselineMissing) ||
            (target.succeeded() && !map.isEmpty() &&
             target.target->mapPath.compare(map, EditorAssetPath::caseSensitivity(activeContentRoot)) != 0))
        {
            auto scene = chooseDirectoryPlaytestScene(map);
            if (!scene)
                return false;
            scene->entryScriptPath = scriptVirtualPath;
            target = {};
            target.target = std::move(scene);
        }
    }
    if (!target.succeeded())
    {
        QString details = target.diagnosticCode;
        if (!target.matchingSceneIds.isEmpty())
        {
            details += tr("\n匹配场景：%1")
                .arg(
                    target.matchingSceneIds.join(
                        QStringLiteral(", ")));
        }
        const QString guidance = target.error == DesktopRunCurrentTargetError::BaselineMissing
            ? tr("脚本需要在游戏地图中执行。请先添加一个试玩场景，选择地图和玩家起点，并设为默认；之后可在这个场景中运行当前脚本。")
            : tr("当前脚本匹配多个场景，请在“试玩设置”中指定默认场景。");
        QMessageBox dialog(QMessageBox::Warning, failureTitle,
            guidance, QMessageBox::Cancel, this);
        dialog.setDetailedText(details);
        auto* configure = dialog.addButton(tr("配置试玩场景…"), QMessageBox::ActionRole);
        dialog.exec();
        if (dialog.clickedButton() == configure)
            onProjectRuntimeConfiguration();
        return false;
    }

    useOpenSceneLists(*target.target);
    QList<DesktopRunDocumentSnapshot> snapshots =
        desktopRunDocumentSnapshots(&*target.target);
    if (currentSnapshot.filePath.trimmed().isEmpty())
    {
        currentSnapshot.includeInOverlay = true;
        snapshots.append(currentSnapshot);
    }
    else
    {
        const QString currentKey =
            ProjectDocumentRegistry::documentPathKey(
                currentSnapshot.filePath);
        for (DesktopRunDocumentSnapshot& snapshot :
             snapshots)
        {
            if (snapshot.type ==
                    ProjectDocumentType::Script &&
                ProjectDocumentRegistry::documentPathKey(
                    snapshot.filePath) ==
                    currentKey)
            {
                // Bind diagnostics and runtime reads to this exact editor
                // buffer, including a clean buffer, without touching the
                // formal file.
                snapshot.includeInOverlay = true;
            }
        }
    }

    SavedSceneLaunchPreparationResult preparation =
        preparePlaytestLaunch(
            *target.target,
            EditorRun::TargetKind::Script,
            snapshots);
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        failureTitle,
        tr("正在准备当前脚本..."));
}

bool MainWindow::runCurrentMagic(
    MagicEditorWindow* window)
{
    const QString failureTitle = tr("无法试玩当前武功");
    if (!window)
        return false;
    if (window->currentFilePath().isEmpty())
    {
        QMessageBox::information(this, failureTitle, tr("请先新建或选择一个武功。"));
        return false;
    }
    if (!desktopRunPrerequisitesReady(failureTitle))
        return false;

    QString magicVirtualPath;
    QString diagnosticCode;
    if (!currentTargetVirtualPath(
            window->currentFilePath(), activeAssetsPath(),
            magicVirtualPath, diagnosticCode))
    {
        showPlaytestProblem(
            failureTitle,
            tr("当前武功不在当前游戏目录中，无法直接试玩。"),
            tr("%1\n路径：%2")
                .arg(diagnosticCode, window->currentFilePath()));
        return false;
    }

    const auto scene = defaultContentPlaytestScene(failureTitle);
    if (!scene)
        return false;
    FocusedContentPlaytestBootstrap bootstrap =
        buildFocusedContentPlaytestBootstrap(
            *scene,
            FocusedContentPlaytestKind::Magic,
            magicVirtualPath,
            window->selectedLevel());
    if (!bootstrap.succeeded())
    {
        const bool sceneNotConfigured =
            bootstrap.diagnosticCode == QStringLiteral(
                "editor_run.focused_content.scene_not_configured");
        showPlaytestProblem(
            failureTitle,
            sceneNotConfigured
                ? tr("请在试玩设置中填写玩家起点，并按需选择 NPC 和物体列表。")
                : tr("无法为当前武功准备可直接使用的试玩场景。"),
            bootstrap.diagnosticCode);
        return false;
    }

    QList<DesktopRunDocumentSnapshot> snapshots =
        desktopRunDocumentSnapshots();
    const QString currentKey =
        ProjectDocumentRegistry::documentPathKey(
            window->currentFilePath());
    for (DesktopRunDocumentSnapshot& snapshot : snapshots)
    {
        if (snapshot.type == ProjectDocumentType::Magic &&
            ProjectDocumentRegistry::documentPathKey(snapshot.filePath) ==
                currentKey)
        {
            snapshot.includeInOverlay = true;
        }
    }
    snapshots.append(bootstrap.entryScriptSnapshot);

    SavedSceneLaunchPreparationResult preparation =
        preparePlaytestLaunch(
            bootstrap.scene,
            EditorRun::TargetKind::Script,
            snapshots);
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        failureTitle,
        tr("正在准备当前武功“%1”的试玩…")
            .arg(window->displayName()));
}

bool MainWindow::runCurrentGoodsShop(
    GoodsShopEditorWindow* window)
{
    const bool editingGoods = window &&
        window->documentKind() == GoodsShopDocumentKind::Goods;
    const QString failureTitle = editingGoods
        ? tr("无法试玩当前物品") : tr("无法试玩当前商店");
    if (!window)
        return false;
    if (window->currentFilePath().isEmpty())
    {
        QMessageBox::information(this, failureTitle, tr("请先新建或选择一个物品或商店。"));
        return false;
    }
    if (!desktopRunPrerequisitesReady(failureTitle))
        return false;

    QString virtualPath;
    QString diagnosticCode;
    if (!currentTargetVirtualPath(
            window->currentFilePath(), activeAssetsPath(),
            virtualPath, diagnosticCode))
    {
        showPlaytestProblem(
            failureTitle,
            tr("当前物品或商店不在当前游戏目录中，无法直接试玩。"),
            tr("%1\n路径：%2")
                .arg(diagnosticCode, window->currentFilePath()));
        return false;
    }

    const auto scene = defaultContentPlaytestScene(failureTitle);
    if (!scene)
        return false;
    FocusedContentPlaytestBootstrap bootstrap =
        buildFocusedContentPlaytestBootstrap(
            *scene,
            editingGoods
                ? FocusedContentPlaytestKind::Goods
                : FocusedContentPlaytestKind::Shop,
            virtualPath);
    if (!bootstrap.succeeded())
    {
        const bool sceneNotConfigured =
            bootstrap.diagnosticCode == QStringLiteral(
                "editor_run.focused_content.scene_not_configured");
        showPlaytestProblem(
            failureTitle,
            sceneNotConfigured
                ? tr("请在试玩设置中填写玩家起点，并按需选择 NPC 和物体列表。")
                : editingGoods
                    ? tr("无法为当前物品准备加入背包的试玩场景。")
                    : tr("无法为当前商店准备直接打开的试玩场景。"),
            bootstrap.diagnosticCode);
        return false;
    }

    QList<DesktopRunDocumentSnapshot> snapshots =
        desktopRunDocumentSnapshots();
    const QString currentKey =
        ProjectDocumentRegistry::documentPathKey(
            window->currentFilePath());
    const ProjectDocumentType currentType = editingGoods
        ? ProjectDocumentType::Goods : ProjectDocumentType::Shop;
    for (DesktopRunDocumentSnapshot& snapshot : snapshots)
    {
        if (snapshot.type == currentType &&
            ProjectDocumentRegistry::documentPathKey(snapshot.filePath) ==
                currentKey)
        {
            snapshot.includeInOverlay = true;
        }
    }
    snapshots.append(bootstrap.entryScriptSnapshot);

    SavedSceneLaunchPreparationResult preparation =
        preparePlaytestLaunch(
            bootstrap.scene,
            EditorRun::TargetKind::Script,
            snapshots);
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        failureTitle,
        editingGoods
            ? tr("正在准备当前物品“%1”的试玩…")
                  .arg(window->displayName())
            : tr("正在准备当前商店“%1”的试玩…")
                  .arg(window->displayName()));
}

bool MainWindow::runCurrentDialogue(DialogueEditorWindow* window)
{
    const QString failureTitle = tr("无法试玩当前对话");
    if (!window || !desktopRunPrerequisitesReady(failureTitle))
        return false;

    const ProjectRuntimeConfiguration runtimeConfiguration = playtestConfiguration();

    QString virtualPath;
    QString diagnosticCode;
    if (!currentTargetVirtualPath(
            window->currentFilePath(), activeAssetsPath(),
            virtualPath, diagnosticCode))
    {
        showPlaytestProblem(
            failureTitle,
            tr("当前对话不在当前游戏目录中，无法直接试玩。"),
            tr("%1\n路径：%2")
                .arg(diagnosticCode, window->currentFilePath()));
        return false;
    }

    QList<FocusedContentPlaytestBootstrap> candidates;
    bool matchingSceneNotConfigured = false;
    for (const ProjectScene& scene : runtimeConfiguration.scenes)
    {
        FocusedContentPlaytestBootstrap candidate =
            buildFocusedContentPlaytestBootstrap(
                scene,
                FocusedContentPlaytestKind::Dialogue,
                virtualPath,
                1,
                window->currentSectionName());
        if (candidate.succeeded())
            candidates.append(std::move(candidate));
        else if (candidate.diagnosticCode == QStringLiteral(
                     "editor_run.focused_content.scene_not_configured"))
        {
            matchingSceneNotConfigured = true;
        }
    }
    if (candidates.isEmpty() && !ProjectManager::instance().isProjectOpen())
    {
        if (window->currentSectionName().isEmpty())
        {
            QMessageBox::information(this, failureTitle, tr("请先选一个对话段落。"));
            return false;
        }
        const QString map = MapSceneLists::mapForScript(activeAssetsPath(), virtualPath.section('/', 2, 2));
        const auto scene = chooseDirectoryPlaytestScene(map);
        if (!scene)
            return false;
        auto candidate = buildFocusedContentPlaytestBootstrap(
            *scene, FocusedContentPlaytestKind::Dialogue, virtualPath, 1, window->currentSectionName());
        if (candidate.succeeded())
            candidates.append(std::move(candidate));
    }
    if (candidates.isEmpty())
    {
        showPlaytestProblem(
            failureTitle,
            matchingSceneNotConfigured
                ? tr("请在试玩设置中为匹配的地图填写玩家起点，并按需选择 NPC 和物体列表。")
                : tr("当前对话没有匹配的地图场景。请在试玩设置中添加该地图后再试玩。"),
            matchingSceneNotConfigured
                ? QStringLiteral(
                      "editor_run.focused_content.scene_not_configured")
                : QStringLiteral(
                      "editor_run.focused_content.dialogue_scene_missing"));
        return false;
    }

    FocusedContentPlaytestBootstrap bootstrap =
        candidates.constFirst();
    const QString selectedSceneId =
        desktopRunPanel->selectedSceneId();
    const QString preferredSceneId =
        selectedSceneId.isEmpty()
        ? runtimeConfiguration.defaultSceneId
        : selectedSceneId;
    const auto preferredCandidate = std::find_if(
        candidates.cbegin(),
        candidates.cend(),
        [&preferredSceneId](
            const FocusedContentPlaytestBootstrap& candidate)
        {
            return candidate.scene.id == preferredSceneId;
        });
    if (preferredCandidate != candidates.cend())
        bootstrap = *preferredCandidate;

    QList<DesktopRunDocumentSnapshot> snapshots =
        desktopRunDocumentSnapshots();
    const QString currentKey =
        ProjectDocumentRegistry::documentPathKey(
            window->currentFilePath());
    for (DesktopRunDocumentSnapshot& snapshot : snapshots)
    {
        if (snapshot.type == ProjectDocumentType::Dialogue &&
            ProjectDocumentRegistry::documentPathKey(snapshot.filePath) ==
                currentKey)
        {
            snapshot.includeInOverlay = true;
        }
    }
    snapshots.append(bootstrap.entryScriptSnapshot);

    SavedSceneLaunchPreparationResult preparation =
        preparePlaytestLaunch(
            bootstrap.scene,
            EditorRun::TargetKind::Script,
            snapshots);
    return startPreparedDesktopRunTarget(
        std::move(preparation),
        failureTitle,
        tr("正在准备对话“%1”的试玩…")
            .arg(window->displayName()));
}

void MainWindow::showStoryGraph(
    ScriptEditorWindow* window)
{
    if (!window || !window->isRunnableScript())
        return;

    if (!storyGraphWindow)
    {
        auto* graphWindow =
            new StoryGraphWindow(this);
        graphWindow->setMinimumSize(1000, 700);
        QMdiSubWindow* graphSubWindow =
            createMdiSubWindow(
                graphWindow,
                tr("剧情图"),
                false);
        storyGraphWindow = graphWindow;
        storyGraphSubWindow = graphSubWindow;

        connect(
            graphWindow,
            &StoryGraphWindow::
                sourceNavigationRequested,
            this,
            [this](const StoryGraphNode& node)
            {
                openStoryGraphSourceLocation(node);
            });
        connect(
            graphWindow,
            &StoryGraphWindow::
                analysisRefreshRequested,
            this,
            [this]()
            {
                refreshStoryGraphAnalysis(false);
            },
            Qt::QueuedConnection);
        connect(
            graphWindow,
            &StoryGraphWindow::graphWindowClosed,
            this,
            [this]()
            {
                storyGraphWindow.clear();
                storyGraphSubWindow.clear();
                storyGraphSourceWindow.clear();
            });
        connect(
            graphSubWindow,
            &QObject::destroyed,
            this,
            [this]()
            {
                storyGraphWindow.clear();
                storyGraphSubWindow.clear();
                storyGraphSourceWindow.clear();
            });
        synchronizeStoryGraphRuntimeTraceSession();
    }

    storyGraphSourceWindow = window;
    refreshStoryGraphAnalysis(true);
    if (storyGraphSubWindow)
    {
        ui->mdiArea->setActiveSubWindow(
            storyGraphSubWindow);
        storyGraphSubWindow->show();
        storyGraphSubWindow->raise();
    }
}

bool MainWindow::refreshStoryGraphAnalysis(
    bool showErrors)
{
    if (!storyGraphWindow)
        return false;

    auto reportFailure =
        [this, showErrors](
            const QString& diagnosticCode,
            const QString& message)
        {
            if (storyGraphWindow)
            {
                storyGraphWindow->showAnalysisError(
                    diagnosticCode,
                    message);
            }
            if (showErrors)
            {
                QMessageBox::warning(
                    this,
                    tr("无法生成剧情图"),
                    diagnosticCode.isEmpty()
                        ? message
                        : tr("%1\n%2")
                              .arg(
                                  diagnosticCode,
                                  message));
            }
            return false;
        };

    const ProjectManager& projectManager =
        ProjectManager::instance();
    if (activeAssetsPath().isEmpty())
    {
        return reportFailure(
            QStringLiteral(
                "story_graph.project_required"),
            tr("请先打开游戏或 MOD 目录，再从其中的脚本生成剧情图。"));
    }
    if (!storyGraphSourceWindow)
    {
        return reportFailure(
            QStringLiteral(
                "story_graph.entry_source_closed"),
            tr("入口脚本窗口已关闭；请从另一个脚本窗口重新打开剧情图。"));
    }

    StoryGraphProjectRequest request;
    StoryGraphResourceContext resourceContext =
        storyGraphWindow->resourceContext();
    if (!resourceContext.isValid())
    {
        QString diagnosticCode;
        QString message;
        resourceContext =
            StoryGraphResourceContext::resolve(
                resourceCollectionRoot(),
                projectManager.isProjectOpen() ? projectManager.activeResourcePackId()
                                               : directorySelection.activeResourcePackId,
                request.budget.
                    maximumSingleFileBytes,
                &diagnosticCode,
                &message,
                projectManager.isProjectOpen() ? projectManager.activeResourcePackEntryKey()
                                               : directorySelection.activeResourcePackEntryKey);
        if (!resourceContext.isValid())
        {
            return reportFailure(
                diagnosticCode.isEmpty()
                    ? QStringLiteral(
                          "story_graph.resource.selection_failed")
                    : diagnosticCode,
                message.isEmpty()
                    ? tr("无法确定当前游戏及其依赖的资源目录。")
                    : message);
        }
        storyGraphWindow->setResourceContext(
            resourceContext);
    }

    const QList<StoryGraphContentRoot> roots =
        resourceContext.orderedContentRoots();
    const auto activeRoot = std::find_if(
        roots.cbegin(),
        roots.cend(),
        [](const StoryGraphContentRoot& root)
        {
            return root.kind ==
                StoryGraphContentRootKind::Active;
        });
    if (activeRoot == roots.cend())
    {
        return reportFailure(
            QStringLiteral(
                "story_graph.resource.active_root_missing"),
            tr("未找到当前游戏目录，请重新选择游戏。"));
    }

    QString entryVirtualPath;
    QString diagnosticCode;
    if (!currentTargetVirtualPath(
            storyGraphSourceWindow->
                currentFilePath(),
            resourceContext.activeContentRoot(),
            entryVirtualPath,
            diagnosticCode))
    {
        return reportFailure(
            diagnosticCode,
            tr("请先将入口脚本保存到当前游戏目录：%1")
                .arg(
                    storyGraphSourceWindow->
                        currentFilePath()));
    }
    const StoryGraphReadResult entryFormalRead =
        resourceContext.probeRegularFile(
            *activeRoot,
            entryVirtualPath);
    if (entryFormalRead.status !=
            StoryGraphReadStatus::Found ||
        ProjectDocumentRegistry::documentPathKey(
            entryFormalRead.
                canonicalAbsolutePath) !=
            ProjectDocumentRegistry::documentPathKey(
                storyGraphSourceWindow->
                    currentFilePath()))
    {
        return reportFailure(
            QStringLiteral(
                "story_graph.entry_source_root_read_failed"),
            entryFormalRead.message.isEmpty()
                ? tr("入口脚本无法通过当前活动资源根路径安全读取。")
                : tr("%1\n%2")
                      .arg(
                          tr("入口脚本无法通过当前活动资源根路径安全读取。"),
                          entryFormalRead.message));
    }

    request.entrySource =
        storyGraphSourceWindow->
            storyGraphSourceSnapshot(
                activeRoot->portableRootKey,
                entryVirtualPath);
    request.orderedContentRoots = roots;
    request.includeUnknownCalls = true;

    if (request.budget.maximumSingleFileBytes <
            0 ||
        request.budget.maximumTotalBytes < 0 ||
        request.budget.maximumFileCount < 1)
    {
        return reportFailure(
            QStringLiteral(
                "story_graph.project.invalid_budget"),
            QCoreApplication::translate(
                "StoryGraphProjectResolver",
                "剧情图分析上限无效"));
    }

    qsizetype admittedSnapshotBytes = 0;
    int admittedSnapshotCount = 0;
    auto admitSnapshot =
        [&request,
         &reportFailure,
         &admittedSnapshotBytes,
         &admittedSnapshotCount](
            const StoryGraphSourceSnapshot&
                snapshot)
        {
            const qsizetype byteCount =
                snapshot.utf8Bytes.size();
            if (byteCount >
                request.budget.
                    maximumSingleFileBytes)
            {
                return reportFailure(
                    QStringLiteral(
                        "story_graph.project.budget.single_file"),
                    QCoreApplication::translate(
                        "StoryGraphProjectResolver",
                        "剧情图脚本超过单文件字节上限"));
            }
            if (byteCount >
                    request.budget.
                        maximumTotalBytes ||
                admittedSnapshotBytes >
                    request.budget.
                        maximumTotalBytes -
                        byteCount)
            {
                return reportFailure(
                    QStringLiteral(
                        "story_graph.project.budget.total_bytes"),
                    QCoreApplication::translate(
                        "StoryGraphProjectResolver",
                        "剧情图脚本总字节数超过上限"));
            }
            if (admittedSnapshotCount >=
                request.budget.maximumFileCount)
            {
                return reportFailure(
                    QStringLiteral(
                        "story_graph.project.budget.file_count"),
                    QCoreApplication::translate(
                        "StoryGraphProjectResolver",
                        "剧情图分析文件数超过上限"));
            }

            admittedSnapshotBytes += byteCount;
            ++admittedSnapshotCount;
            return true;
        };
    if (!admitSnapshot(request.entrySource))
        return false;

    const QString mapPrefix =
        QStringLiteral("script/map/");
    const int finalSlash =
        entryVirtualPath.lastIndexOf(
            QLatin1Char('/'));
    if (entryVirtualPath.startsWith(mapPrefix) &&
        finalSlash > mapPrefix.size())
    {
        const QString assumedFolder =
            entryVirtualPath.mid(
                mapPrefix.size(),
                finalSlash -
                    mapPrefix.size());
        QString mapFolderRejection;
        if (StoryGraphProjectResolver::
                isStrictRelativeVirtualPath(
                    assumedFolder,
                    &mapFolderRejection))
        {
            request.entryMapContext.state =
                StoryGraphMapContextState::Assumed;
            request.entryMapContext.
                effectiveMapFolder =
                    assumedFolder;
        }
    }

    QSet<QString> snapshotKeys;
    snapshotKeys.insert(
        activeRoot->portableRootKey +
        QLatin1Char('\n') +
        entryVirtualPath);
    for (QMdiSubWindow* subWindow :
         ui->mdiArea->subWindowList())
    {
        auto* scriptWindow =
            qobject_cast<ScriptEditorWindow*>(
                subWindow->widget());
        if (!scriptWindow ||
            !scriptWindow->isRunnableScript())
            continue;

        QString virtualPath;
        QString ignoredCode;
        if (!currentTargetVirtualPath(
                scriptWindow->currentFilePath(),
                resourceContext.activeContentRoot(),
                virtualPath,
                ignoredCode))
        {
            continue;
        }
        const StoryGraphReadResult formalRead =
            resourceContext.probeRegularFile(
                *activeRoot,
                virtualPath);
        if (formalRead.status !=
                StoryGraphReadStatus::Found ||
            ProjectDocumentRegistry::documentPathKey(
                formalRead.
                    canonicalAbsolutePath) !=
                ProjectDocumentRegistry::documentPathKey(
                    scriptWindow->
                        currentFilePath()))
        {
            continue;
        }
        const QString key =
            activeRoot->portableRootKey +
            QLatin1Char('\n') +
            virtualPath;
        if (snapshotKeys.contains(key))
            continue;
        snapshotKeys.insert(key);
        const StoryGraphSourceSnapshot snapshot =
            scriptWindow->
                storyGraphSourceSnapshot(
                    activeRoot->portableRootKey,
                    virtualPath);
        if (!admitSnapshot(snapshot))
            return false;
        request.activeRootOpenSnapshots.append(
            snapshot);
    }

    ++nextStoryGraphGeneration;
    if (nextStoryGraphGeneration == 0)
        ++nextStoryGraphGeneration;
    request.analysisGeneration =
        nextStoryGraphGeneration;
    return storyGraphWindow->submitAnalysis(
        request);
}

bool MainWindow::openStoryGraphSourceLocation(
    const StoryGraphNode& node)
{
    if (!storyGraphWindow)
        return false;

    const StoryGraphSourceIdentity& source =
        node.source;
    if (source.portableRootKey.isEmpty() ||
        source.virtualPath.isEmpty())
    {
        QMessageBox::information(
            this,
            tr("无法定位剧情图节点"),
            tr("该节点没有可导航的源码位置。"));
        return false;
    }

    QString currentAbsolutePath;
    QByteArray currentDiskBytes;
    bool matchesAnalyzedContent = false;
    const bool currentDiskSourceAvailable =
        storyGraphWindow->readCurrentDiskSource(
            source,
            currentAbsolutePath,
            currentDiskBytes,
            matchesAnalyzedContent);
    bool refreshRequired =
        storyGraphWindow->isStale() ||
        !matchesAnalyzedContent;

    QPointer<QMdiSubWindow> subWindow;
    ScriptEditorWindow* scriptWindow = nullptr;
    const auto findRunnableScriptWindow =
        [this, &subWindow, &scriptWindow](
            const QString& absolutePath)
        {
            if (absolutePath.isEmpty())
                return;
            const QString key =
                ProjectDocumentRegistry::documentPathKey(
                    absolutePath);
            QPointer<QMdiSubWindow> registered =
                documentWindows.value(key);
            auto* registeredScript =
                registered
                ? qobject_cast<ScriptEditorWindow*>(
                      registered->widget())
                : nullptr;
            if (registeredScript &&
                registeredScript->isRunnableScript())
            {
                subWindow = registered;
                scriptWindow = registeredScript;
                return;
            }
            for (QMdiSubWindow* candidate :
                 ui->mdiArea->subWindowList())
            {
                auto* candidateScript =
                    qobject_cast<ScriptEditorWindow*>(
                        candidate->widget());
                if (candidateScript &&
                    candidateScript->
                        isRunnableScript() &&
                    ProjectDocumentRegistry::documentPathKey(
                        candidateScript->
                            currentFilePath()) == key)
                {
                    subWindow = candidate;
                    scriptWindow = candidateScript;
                    return;
                }
            }
            if (registered)
                subWindow = registered;
        };

    findRunnableScriptWindow(
        currentAbsolutePath);
    if (!scriptWindow &&
        ProjectDocumentRegistry::documentPathKey(
            source.canonicalAbsolutePath) !=
            ProjectDocumentRegistry::documentPathKey(
                currentAbsolutePath))
    {
        subWindow.clear();
        findRunnableScriptWindow(
            source.canonicalAbsolutePath);
    }
    if (subWindow && !scriptWindow)
    {
        const QString occupiedPath =
            currentAbsolutePath.isEmpty()
            ? source.canonicalAbsolutePath
            : currentAbsolutePath;
        QMessageBox::warning(
            this,
            tr("无法定位剧情图节点"),
            tr("目标源码已由不兼容的文档编辑器占用：%1")
                .arg(occupiedPath));
        return false;
    }

    if (scriptWindow)
    {
        const StoryGraphSourceSnapshot current =
            scriptWindow->storyGraphSourceSnapshot(
                source.portableRootKey,
                source.virtualPath);
        if ((source.fromEditorBuffer ||
             scriptWindow->hasUnsavedChanges()) &&
            (current.identity.documentRevision !=
                 source.documentRevision ||
             current.identity.contentSha256 !=
                 source.contentSha256))
        {
            refreshRequired = true;
        }

        if (!scriptWindow->hasUnsavedChanges() &&
            currentDiskSourceAvailable)
        {
            QByteArray normalizedDiskBytes;
            const DesktopRunDocumentSnapshot
                documentSnapshot =
                    scriptWindow->
                        desktopRunDocumentSnapshot();
            const bool alreadyCurrent =
                ScriptEditorWindow::
                    normalizeDesktopRunSourceBytes(
                        currentDiskBytes,
                        normalizedDiskBytes) &&
                documentSnapshot.bytes ==
                    normalizedDiskBytes &&
                ProjectDocumentRegistry::documentPathKey(
                    documentSnapshot.filePath) ==
                    ProjectDocumentRegistry::documentPathKey(
                        currentAbsolutePath);
            if (!alreadyCurrent &&
                !scriptWindow->openFile(
                    currentAbsolutePath))
            {
                return false;
            }
        }
        else if (!currentDiskSourceAvailable)
        {
            refreshRequired = true;
        }
    }
    else if (currentDiskSourceAvailable)
    {
        auto* createdWindow =
            new ScriptEditorWindow(this);
        if (!createdWindow->openFile(
                currentAbsolutePath))
        {
            delete createdWindow;
            return false;
        }
        QMdiSubWindow* createdSubWindow =
            createMdiSubWindow(
                createdWindow,
                QFileInfo(
                    currentAbsolutePath).
                    fileName());
        configureScriptDocumentWindow(
            createdWindow,
            createdSubWindow);
        createdSubWindow->show();
        subWindow = createdSubWindow;
        scriptWindow = createdWindow;
    }
    else
    {
        storyGraphWindow->
            markStaleAndScheduleRefresh();
        QMessageBox::information(
            this,
            tr("无法定位剧情图节点"),
            tr("当前逻辑资源路径中未找到目标源码：%1")
                .arg(source.virtualPath));
        return false;
    }

    if (!subWindow || !scriptWindow)
        return false;
    if (refreshRequired)
    {
        storyGraphWindow->
            markStaleAndScheduleRefresh();
    }
    ui->mdiArea->setActiveSubWindow(subWindow);
    subWindow->show();
    addRecentFile(
        scriptWindow->currentFilePath());
    if (node.sourceRange.isValid())
    {
        scriptWindow->goToSourceLocation(
            node.sourceRange.start.line,
            node.sourceRange.start.column);
    }
    return true;
}

void MainWindow::clearDesktopRunSessionSelection()
{
    currentDesktopRunSessionId.clear();
    if (desktopRunPanel)
    {
        desktopRunPanel->clearSessionPresentation();
    }
    if (storyGraphWindow)
        storyGraphWindow->clearRuntimeTraceSession();
}

void MainWindow::
synchronizeStoryGraphRuntimeTraceSession()
{
    if (!storyGraphWindow ||
        !desktopRunCoordinator ||
        currentDesktopRunSessionId.isEmpty() ||
        desktopRunSessionBindingPending)
    {
        if (storyGraphWindow)
            storyGraphWindow->
                clearRuntimeTraceSession();
        return;
    }

    const auto presentation =
        desktopRunCoordinator->
            currentSessionPresentation();
    if (!presentation.has_value() ||
        presentation->sessionId !=
            currentDesktopRunSessionId ||
        presentation->paths.runtimeTracePath.
            isEmpty())
    {
        storyGraphWindow->
            clearRuntimeTraceSession();
        return;
    }

    const bool producerActive =
        desktopRunCoordinator->isActive();
    const DesktopRunSessionTerminalResult
        terminalResult =
            desktopRunCoordinator->
                terminalResult();
    const bool forcedTermination =
        terminalResult.sessionId ==
                currentDesktopRunSessionId &&
            terminalResult.forcedKill;
    storyGraphWindow->bindRuntimeTraceSession(
        currentDesktopRunSessionId,
        presentation->paths.runtimeTracePath,
        producerActive,
        forcedTermination);
}

bool MainWindow::openDesktopRunSourceLocation(
    const QString& sessionId,
    const QString& virtualPath,
    quint32 line,
    quint32 column)
{
    if (sessionId.isEmpty() ||
        sessionId !=
            currentDesktopRunReferenceSessionId)
    {
        QMessageBox::warning(
            this,
            tr("无法打开诊断位置"),
            tr("诊断记录不属于当前显示的桌面运行会话。"));
        return false;
    }

    const SavedSceneResolvedReference* reference = nullptr;
    for (const SavedSceneResolvedReference& candidate :
         currentDesktopRunReferences)
    {
        if (candidate.virtualPath == virtualPath &&
            candidate.kind ==
                SavedSceneReferenceKind::EntryScript)
        {
            reference = &candidate;
            break;
        }
    }
    if (!reference)
    {
        QMessageBox::warning(
            this,
            tr("无法打开诊断位置"),
            tr("诊断文件不属于当前运行场景的已验证直接引用：%1")
                .arg(virtualPath));
        return false;
    }

    const bool hasSupportedSourceLocation =
        line > 0 &&
        line <=
            static_cast<quint32>(
                (std::numeric_limits<int>::max)()) &&
        column <=
            static_cast<quint32>(
                (std::numeric_limits<int>::max)());

    if (reference->launchSourceFromEditorBuffer)
    {
        const QString key =
            ProjectDocumentRegistry::documentPathKey(
                reference->absolutePath);
        QPointer<QMdiSubWindow> sourceSubWindow =
            documentWindows.value(key);
        auto* sourceWindow =
            sourceSubWindow
            ? qobject_cast<ScriptEditorWindow*>(
                  sourceSubWindow->widget())
            : nullptr;
        if (sourceWindow &&
            !sourceWindow->isRunnableScript())
        {
            sourceWindow = nullptr;
        }
        if (!sourceWindow)
        {
            for (QMdiSubWindow* candidate :
                 ui->mdiArea->subWindowList())
            {
                auto* candidateScript =
                    qobject_cast<ScriptEditorWindow*>(
                        candidate->widget());
                if (candidateScript &&
                    candidateScript->isRunnableScript() &&
                    ProjectDocumentRegistry::documentPathKey(
                        candidateScript->
                            currentFilePath()) == key)
                {
                    sourceSubWindow = candidate;
                    sourceWindow = candidateScript;
                    break;
                }
            }
        }
        if (!sourceWindow || !sourceSubWindow)
        {
            QMessageBox::warning(
                this,
                tr("无法打开诊断位置"),
                tr("editor_run.source.binding_missing"
                   "\n诊断绑定的是启动时的编辑缓冲区，但该缓冲区已关闭：%1")
                    .arg(reference->absolutePath));
            return false;
        }

        const DesktopRunDocumentSnapshot snapshot =
            sourceWindow->
                desktopRunDocumentSnapshot();
        if (!snapshot.serializationSupported ||
            ProjectDocumentRegistry::documentPathKey(
                snapshot.filePath) != key ||
            snapshot.bytes !=
                reference->launchVerifiedBytes)
        {
            QMessageBox::warning(
                this,
                tr("无法打开诊断位置"),
                tr("editor_run.source.buffer_changed"
                   "\n脚本缓冲区在本次运行启动后已变化；"
                   "为避免定位到错误内容，请重新运行后再打开：%1")
                    .arg(reference->absolutePath));
            return false;
        }

        ui->mdiArea->setActiveSubWindow(
            sourceSubWindow);
        sourceSubWindow->show();
        addRecentFile(reference->absolutePath);
        if (hasSupportedSourceLocation)
        {
            sourceWindow->goToSourceLocation(
                static_cast<int>(line),
                static_cast<int>(column));
        }
        return true;
    }

    const QString key =
        ProjectDocumentRegistry::documentPathKey(
            reference->absolutePath);
    QPointer<QMdiSubWindow> subWindow =
        documentWindows.value(key);
    auto* scriptWindow =
        subWindow
        ? qobject_cast<ScriptEditorWindow*>(
              subWindow->widget())
        : nullptr;
    if (scriptWindow &&
        !scriptWindow->isRunnableScript())
    {
        scriptWindow = nullptr;
    }

    // Common/dependency scripts may intentionally live outside the active
    // project-explorer root and therefore are not in documentWindows.
    if (!subWindow)
    {
        for (QMdiSubWindow* candidate :
             ui->mdiArea->subWindowList())
        {
            auto* candidateScript =
                qobject_cast<ScriptEditorWindow*>(
                    candidate->widget());
            if (candidateScript &&
                candidateScript->isRunnableScript() &&
                ProjectDocumentRegistry::documentPathKey(
                    candidateScript->currentFilePath()) ==
                    key)
            {
                subWindow = candidate;
                scriptWindow = candidateScript;
                break;
            }
        }
    }
    if (subWindow && !scriptWindow)
    {
        QMessageBox::warning(
            this,
            tr("无法打开诊断位置"),
            tr("诊断源文件已由不兼容的文档编辑器占用：%1")
                .arg(reference->absolutePath));
        return false;
    }
    if (scriptWindow)
    {
        ui->mdiArea->setActiveSubWindow(subWindow);
        subWindow->show();
    }
    else
    {
        auto* newWindow =
            new ScriptEditorWindow(this);
        if (!newWindow->openFile(
                reference->absolutePath))
        {
            delete newWindow;
            return false;
        }
        QMdiSubWindow* createdSubWindow =
            createMdiSubWindow(
                newWindow,
                QFileInfo(reference->absolutePath).
                    fileName());
        configureScriptDocumentWindow(
            newWindow, createdSubWindow);
        createdSubWindow->show();
        subWindow = createdSubWindow;
        scriptWindow = newWindow;
    }
    addRecentFile(reference->absolutePath);

    if (scriptWindow &&
        hasSupportedSourceLocation)
    {
        scriptWindow->goToSourceLocation(
            static_cast<int>(line),
            static_cast<int>(column));
    }
    return true;
}

void MainWindow::refreshProjectWorkspace()
{
    documentRegistry.clear();
    documentWindows.clear();
    documentKeysByWindow.clear();

    const QString root = activeAssetsPath();
    const bool wasEmpty = projectExplorerWidget->contentRoot().isEmpty();
    projectExplorerWidget->setContentRoot(root);
    if (root.isEmpty() && !ProjectManager::instance().isProjectOpen())
        projectExplorerDock->hide();
    else if (wasEmpty && !root.isEmpty())
        projectExplorerDock->show();
    projectExplorerWidget->showDocumentListTab(ProjectManager::instance().isProjectOpen());
    updateWorkspaceHome();

    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        if (subWindow->property("jxqyDocumentClosed").toBool()) continue;
        auto* scriptWindow =
            qobject_cast<ScriptEditorWindow*>(subWindow->widget());
        if (scriptWindow)
        {
            synchronizeScriptDocumentWindow(
                scriptWindow,
                subWindow,
                scriptWindow->currentFilePath(),
                scriptWindow->hasUnsavedChanges());
            continue;
        }

        auto* mapWindow =
            qobject_cast<MapEditorWindow*>(subWindow->widget());
        if (mapWindow)
        {
            synchronizeDocumentWindow(
                subWindow, mapWindow->currentProjectDocuments());
            continue;
        }

        auto* menuWindow =
            qobject_cast<MenuEditorWindow*>(subWindow->widget());
        if (menuWindow)
        {
            synchronizeDocumentWindow(
                subWindow, menuWindow->currentProjectDocuments());
            continue;
        }

        auto* imageWindow =
            qobject_cast<ImageEditorWindow*>(subWindow->widget());
        if (imageWindow)
        {
            synchronizeDocumentWindow(
                subWindow, imageWindow->currentProjectDocuments());
            continue;
        }

        auto* npcDataWindow =
            qobject_cast<NpcDataEditorWindow*>(subWindow->widget());
        if (npcDataWindow)
        {
            synchronizeDocumentWindow(
                subWindow, npcDataWindow->currentProjectDocuments());
            continue;
        }

        auto* magicWindow =
            qobject_cast<MagicEditorWindow*>(subWindow->widget());
        if (magicWindow)
        {
            synchronizeDocumentWindow(
                subWindow, magicWindow->currentProjectDocuments());
            continue;
        }

        auto* goodsShopWindow =
            qobject_cast<GoodsShopEditorWindow*>(subWindow->widget());
        if (goodsShopWindow)
        {
            synchronizeDocumentWindow(
                subWindow, goodsShopWindow->currentProjectDocuments());
            continue;
        }

        auto* dialogueWindow =
            qobject_cast<DialogueEditorWindow*>(subWindow->widget());
        if (dialogueWindow)
        {
            synchronizeDocumentWindow(
                subWindow, dialogueWindow->currentProjectDocuments());
        }
    }
    refreshProjectDocumentList();
    if (desktopRunPanel)
    {
        if (desktopRunCoordinator &&
            !desktopRunCoordinator->isActive())
        {
            currentDesktopRunReferences.clear();
            pendingDesktopRunReferences.clear();
            currentDesktopRunReferenceSessionId.clear();
            clearDesktopRunSessionSelection();
        }
        refreshDesktopRunProjectContext();
    }
}

void MainWindow::refreshProjectDocumentList()
{
    projectExplorerWidget->setDocuments(documentRegistry.documents());
}

void MainWindow::configureScriptDocumentWindow(
    ScriptEditorWindow* window, QMdiSubWindow* subWindow)
{
    window->setAssetsBasePath(activeAssetsPath());
    window->setupWorkspacePage();
    connect(window, &ScriptEditorWindow::filesChanged, this, [this, window](const QStringList& paths)
    {
        refreshContentFileDocuments(window, paths);
        if (paths.contains(ResourcePackScanner::manifestPath(activeAssetsPath()), Qt::CaseInsensitive))
            refreshGameIdentity();
    });
    if (window->isRunnableScript())
    {
        window->setDocumentSnapshotsProvider([this]() { return desktopRunDocumentSnapshots(); });
        window->setFileMutationPreflight([this, window](const QStringList& paths, QString& error)
        {
            return prepareContentFileMutation(window->currentFilePath(), paths, error);
        });
        connect(window, &ScriptEditorWindow::openScriptFileRequested, this, [this](const QString& path) { openFileByType(path); });
        connect(window, &ScriptEditorWindow::openReferenceRequested, this, &MainWindow::openContentReference);

        auto* advancedDebugButton =
            new QToolButton(window);
        advancedDebugButton->setObjectName(
            QStringLiteral(
                "scriptAdvancedDebugButton"));
        advancedDebugButton->setToolButtonStyle(
            Qt::ToolButtonTextOnly);
        auto* storyGraphAction =
            new QAction(tr("脚本分析与运行记录"), advancedDebugButton);
        storyGraphAction->setObjectName(
            QStringLiteral(
                "storyGraphCurrentScriptAction"));
        storyGraphAction->setToolTip(
            tr("查看剧情流程及本次试玩记录；不提供暂停、断点或运行中改写变量"));
        advancedDebugButton->setDefaultAction(storyGraphAction);
        connect(
            storyGraphAction,
            &QAction::triggered,
            this,
            [this, window]()
            {
                showStoryGraph(window);
            });

        auto* dialogueButton = new QPushButton(
            tr("编辑当前对话"), window);
        dialogueButton->setObjectName(
            QStringLiteral("editCurrentDialogueButton"));
        dialogueButton->setToolTip(
            tr("把光标放在 talk(\"段落\") 调用所在行后打开对话"));
        window->addWorkspaceScriptTool(dialogueButton);
        window->addWorkspaceScriptTool(advancedDebugButton);
        connect(dialogueButton, &QPushButton::clicked,
                this, [this, window]()
                {
                    openDialogueFromScript(window);
                });
    }
    window->setDocumentPathValidator(
        [this, window](const QString& filePath)
        {
            return canDocumentWindowAdoptPath(
                window, window->currentFilePath(), filePath);
        });
    connect(window, &ScriptEditorWindow::documentStateChanged,
        this, [this, window, subWindow](const QString& filePath, bool dirty)
        {
            synchronizeScriptDocumentWindow(
                window, subWindow, filePath, dirty);
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
            if (window->isRunnableScript() &&
                storyGraphWindow)
            {
                storyGraphWindow->
                    markStaleAndScheduleRefresh();
            }
        });
    connect(
        window,
        &ScriptEditorWindow::storyGraphSourceChanged,
        this,
        [this, window]()
        {
            if (window->isRunnableScript() &&
                storyGraphWindow)
            {
                storyGraphWindow->
                    markStaleAndScheduleRefresh();
            }
        });
    connect(window, &ScriptEditorWindow::documentClosed,
        this, [this, window, subWindow]()
        {
            if (window->isRunnableScript() &&
                storyGraphWindow)
            {
                if (storyGraphSourceWindow == window)
                {
                    storyGraphWindow->cancelAnalysis();
                    storyGraphSourceWindow.clear();
                    storyGraphWindow->showAnalysisError(
                        QStringLiteral(
                            "story_graph.entry_source_closed"),
                        tr("入口脚本窗口已关闭；请从另一个脚本窗口重新打开剧情图。"));
                }
                else
                {
                    storyGraphWindow->
                        markStaleAndScheduleRefresh();
                }
            }
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(0, this,
                [this]() { updateProjectDocumentSession(); });
        });
    synchronizeScriptDocumentWindow(
        window, subWindow,
        window->currentFilePath(), window->hasUnsavedChanges());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

void MainWindow::configureMapDocumentPaths(MapEditorWindow* window)
{
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    window->setStandaloneListLookup([this](const QString& target)
    {
        const auto page = documentWindows.value(ProjectDocumentRegistry::documentPathKey(target));
        return page && !page->property("jxqyDocumentClosed").toBool() &&
            qobject_cast<NpcDataEditorWindow*>(page->widget());
    });
}

void MainWindow::configureMapDocumentWindow(
    MapEditorWindow* window, QMdiSubWindow* subWindow)
{
    connect(window, &MapEditorWindow::playtestFromTileRequested, this,
        [this, window](const QPoint& tile) { runCurrentMap(window, tile); });
    window->setupWorkspacePage();
    connect(window, &MapEditorWindow::openScriptFileRequested, this, [this](const QString& path) { openFileByType(path); });
    connect(window, &MapEditorWindow::editBoundScriptRequested, this, &MainWindow::editBoundScript);
    window->setCopyPreflight([this, window](const QStringList& paths, QString& error)
    {
        const auto bundle = window->desktopRunSnapshotBundle();
        return prepareContentFileMutation(bundle.currentMapFilePath, paths, error);
    });
    configureMapDocumentPaths(window);
    connect(window, &MapEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
        });
    connect(window, &MapEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(0, this,
                [this]() { updateProjectDocumentSession(); });
        });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

void MainWindow::configureMagicDocumentWindow(
    MagicEditorWindow* window, QMdiSubWindow* subWindow)
{
    configureContentAuthoring(window);
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &MagicEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
        });
    connect(window, &MagicEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(
                0, this, [this]() { updateProjectDocumentSession(); });
        });
    connect(window, &MagicEditorWindow::openMagicFileRequested,
        this, [this](const QString& path) { openFileByType(path); });
    connect(window, &MagicEditorWindow::playtestRequested,
        this, [this, window]() { runCurrentMagic(window); });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

void MainWindow::configureGoodsShopDocumentWindow(
    GoodsShopEditorWindow* window, QMdiSubWindow* subWindow)
{
    configureContentAuthoring(window);
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &GoodsShopEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
        });
    connect(window, &GoodsShopEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(
                0, this, [this]() { updateProjectDocumentSession(); });
        });
    connect(window, &GoodsShopEditorWindow::openGoodsShopFileRequested,
        this, [this](const QString& path) { openFileByType(path); });
    connect(window, &GoodsShopEditorWindow::playtestRequested,
        this, [this, window]() { runCurrentGoodsShop(window); });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

void MainWindow::configureDialogueDocumentWindow(
    DialogueEditorWindow* window, QMdiSubWindow* subWindow)
{
    configureContentAuthoring(window);
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &DialogueEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
        });
    connect(window, &DialogueEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(
                0, this, [this]() { updateProjectDocumentSession(); });
        });
    if (auto* bar = window->findChild<QToolBar*>("dialogueToolBar"))
    {
        auto* choose = bar->addAction(tr("选择其他地图…"));
        choose->setObjectName("chooseDialogueMapAction");
        connect(choose, &QAction::triggered, this, [this]() { openMapDialogue(true); });
    }
    connect(window, &DialogueEditorWindow::currentSectionChanged,
        this, &MainWindow::refreshPlaytestTargetPresentation);
    connect(window, &DialogueEditorWindow::playtestRequested,
        this, [this, window]() { runCurrentDialogue(window); });
    connect(window, &DialogueEditorWindow::returnToCallerRequested,
        this, [this](const QString& path, int line, int column)
        {
            returnToDialogueCaller(path, line, column);
        });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
}

void MainWindow::configureNpcDataDocumentWindow(
    NpcDataEditorWindow* window, QMdiSubWindow* subWindow)
{
    connect(window, &NpcDataEditorWindow::openScriptFileRequested, this, [this](const QString& path) { openFileByType(path); });
    connect(window, &NpcDataEditorWindow::openContentFileRequested, this, [this](const QString& path) { openFileByType(path); });
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &NpcDataEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            if (ui->mdiArea->currentSubWindow() == subWindow)
                refreshPlaytestTargetPresentation();
            updateDesktopRunActionStates();
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
        });
    connect(window, &NpcDataEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            updateProjectDocumentSession();
        });
    connect(window, &NpcDataEditorWindow::editDialogueFromNpcRequested,
        this, [this](const QString& scriptPath, const QString& npcName)
        {
            openDialogueFromNpcScript(scriptPath, npcName);
        });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
}

void MainWindow::configureMenuDocumentWindow(
    MenuEditorWindow* window, QMdiSubWindow* subWindow)
{
    connect(window, &MenuEditorWindow::openScriptEditorRequested, this, &MainWindow::onOpenScriptEditor);
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &MenuEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
        });
    connect(window, &MenuEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(0, this,
                [this]() { updateProjectDocumentSession(); });
        });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
}

void MainWindow::configureImageDocumentWindow(
    ImageEditorWindow* window, QMdiSubWindow* subWindow)
{
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    connect(window, &ImageEditorWindow::documentStatesChanged,
        this, [this, window, subWindow]()
        {
            synchronizeDocumentWindow(
                subWindow, window->currentProjectDocuments());
        });
    connect(window, &ImageEditorWindow::documentClosed,
        this, [this, subWindow]()
        {
            unregisterDocumentWindow(subWindow);
            QTimer::singleShot(0, this,
                [this]() { updateProjectDocumentSession(); });
        });
    synchronizeDocumentWindow(
        subWindow, window->currentProjectDocuments());
}

bool MainWindow::canDocumentWindowAdoptPath(
    QWidget* owner,
    const QString& currentFilePath,
    const QString& targetFilePath)
{
    const QString contentRoot = projectExplorerWidget->contentRoot();
    if (contentRoot.isEmpty())
        return true;
    const QString target = ContentAuthoring::projectPath(contentRoot, targetFilePath);
    if (!EditorAssetPath::isLexicallyInside(contentRoot, target))
    {
        if (ContentAuthoring::owningGameRoot(target).isEmpty()) return true;
        QMessageBox::information(this, tr("文件属于其他游戏"),
            tr("请先切换到文件所属的游戏。\n%1").arg(QDir::toNativeSeparators(target)));
        return false;
    }

    const QString key = ProjectDocumentRegistry::documentPathKey(target);
    const QPointer<QMdiSubWindow> existingWindow = documentWindows.value(key);
    if (!existingWindow)
        return true;

    const bool sameOwner = existingWindow->widget() == owner;
    const bool sameDocument = !currentFilePath.isEmpty() &&
        ProjectDocumentRegistry::documentPathKey(ContentAuthoring::projectPath(contentRoot, currentFilePath)) == key;
    if (sameOwner && sameDocument)
        return true;

    ui->mdiArea->setActiveSubWindow(existingWindow);
    existingWindow->show();
    statusLabel->setText(tr("文档已打开: %1").arg(targetFilePath));
    return false;
}

void MainWindow::synchronizeScriptDocumentWindow(
    ScriptEditorWindow* window,
    QMdiSubWindow* subWindow,
    const QString& filePath,
    bool dirty)
{
    QList<ProjectDocumentState> documents;
    if (!filePath.isEmpty())
    {
        documents.append(
            {filePath,
             window->projectDocumentType(),
             dirty});
    }
    synchronizeDocumentWindow(subWindow, documents);
}

void MainWindow::synchronizeDocumentWindow(
    QMdiSubWindow* subWindow,
    const QList<ProjectDocumentState>& documents)
{
    const QString contentRoot = projectExplorerWidget->contentRoot();
    QList<ProjectDocumentState> acceptedDocuments;
    QSet<QString> acceptedKeys;

    if (!contentRoot.isEmpty())
    {
        for (ProjectDocumentState document : documents)
        {
            document.filePath = ContentAuthoring::projectPath(contentRoot, document.filePath);
            if (document.filePath.isEmpty() ||
                !EditorAssetPath::isLexicallyInside(
                    contentRoot, document.filePath))
            {
                continue;
            }

            document.filePath =
                EditorAssetPath::normalizedAbsolutePath(document.filePath);
            const QString key =
                ProjectDocumentRegistry::documentPathKey(
                    document.filePath);
            if (acceptedKeys.contains(key))
                continue;

            const QPointer<QMdiSubWindow> existingWindow =
                documentWindows.value(key);
            if (existingWindow && existingWindow != subWindow)
                continue;

            acceptedKeys.insert(key);
            acceptedDocuments.append(document);
        }
    }

    const QSet<QString> oldKeys = documentKeysByWindow.value(subWindow);
    for (const QString& oldKey : oldKeys)
    {
        if (acceptedKeys.contains(oldKey))
            continue;

        const ProjectDocumentState* oldDocument =
            documentRegistry.findDocument(oldKey);
        if (oldDocument)
        {
            const QString oldPath = oldDocument->filePath;
            documentRegistry.unregisterDocument(oldPath);
        }
        if (documentWindows.value(oldKey) == subWindow)
            documentWindows.remove(oldKey);
    }

    for (const ProjectDocumentState& document : acceptedDocuments)
    {
        const QString key =
            ProjectDocumentRegistry::documentPathKey(
                document.filePath);
        if (!documentRegistry.contains(document.filePath))
        {
            documentRegistry.registerDocument(
                document.filePath, document.type, document.dirty);
        }
        else
        {
            const auto* previous = documentRegistry.findDocument(document.filePath);
            if (previous && previous->dirty && !document.dirty && QFileInfo(document.filePath).isFile() &&
                ui->mdiArea->currentSubWindow() == subWindow && !restoringProjectDocumentSession)
                projectExplorerWidget->revealFile(document.filePath);
            documentRegistry.updateDocumentState(
                document.filePath, document.type, document.dirty);
        }
        documentWindows.insert(key, subWindow);
    }

    if (acceptedKeys.isEmpty())
        documentKeysByWindow.remove(subWindow);
    else
        documentKeysByWindow.insert(subWindow, acceptedKeys);
    refreshProjectDocumentList();
    updateProjectDocumentSession();
    if (oldKeys != acceptedKeys && ui->mdiArea->currentSubWindow() == subWindow && !restoringProjectDocumentSession)
        rememberCatalogSelection(subWindow->widget());
    updateSaveActionStates();
    if (!oldKeys.isEmpty() && acceptedKeys != oldKeys &&
        !restoringProjectDocumentSession && ui->mdiArea->currentSubWindow() == subWindow)
    {
        for (const auto& document : acceptedDocuments)
            if (!document.dirty && !oldKeys.contains(ProjectDocumentRegistry::documentPathKey(document.filePath)))
            {
                projectExplorerWidget->revealFile(document.filePath);
                break;
            }
    }
}

void MainWindow::unregisterDocumentWindow(QMdiSubWindow* subWindow)
{
    subWindow->setProperty("jxqyDocumentClosed", true);
    const QSet<QString> keys = documentKeysByWindow.take(subWindow);
    if (keys.isEmpty())
        return;

    for (const QString& key : keys)
    {
        const ProjectDocumentState* document =
            documentRegistry.findDocument(key);
        if (document)
        {
            const QString filePath = document->filePath;
            documentRegistry.unregisterDocument(filePath);
        }
        if (documentWindows.value(key) == subWindow)
            documentWindows.remove(key);
    }
    refreshProjectDocumentList();
}

bool MainWindow::activateRegisteredDocument(const QString& filePath)
{
    const QString key =
        ProjectDocumentRegistry::documentPathKey(filePath);
    const QPointer<QMdiSubWindow> subWindow = documentWindows.value(key);
    if (!subWindow)
    {
        const ProjectDocumentState* document =
            documentRegistry.findDocument(filePath);
        if (document)
            documentRegistry.unregisterDocument(document->filePath);
        documentWindows.remove(key);
        refreshProjectDocumentList();
        return false;
    }

    ui->mdiArea->setActiveSubWindow(subWindow);
    subWindow->show();
    return true;
}

ProjectDocumentSessionState MainWindow::captureProjectDocumentSession() const
{
    ProjectDocumentSessionState session;
    const QString contentRoot = projectExplorerWidget->contentRoot();
    if (contentRoot.isEmpty())
        return session;

    auto relativeProjectPath = [&contentRoot](const QString& source)
    {
        const QString filePath = ContentAuthoring::projectPath(contentRoot, source);
        QString relativePath;
        if (filePath.isEmpty() ||
            !EditorAssetPath::isLexicallyInside(
                contentRoot,
                filePath) ||
            !EditorAssetPath::normalizeResourcePath(
                QDir(contentRoot).relativeFilePath(filePath), relativePath))
        {
            return QString();
        }
        return relativePath;
    };

    QHash<QMdiSubWindow*, QString> primaryPaths;
    const QList<QMdiSubWindow*> subWindows =
        ui->mdiArea->subWindowList(QMdiArea::CreationOrder);
    for (QMdiSubWindow* subWindow : subWindows)
    {
        if (subWindow->property("jxqyDocumentClosed").toBool())
            continue;
        if (auto* scriptWindow =
                qobject_cast<ScriptEditorWindow*>(subWindow->widget()))
        {
            const QString primaryPath =
                relativeProjectPath(scriptWindow->currentFilePath());
            if (primaryPath.isEmpty())
                continue;

            ProjectSessionWindowState window;
            window.type = ProjectSessionWindowType::Script;
            window.primaryPath = primaryPath;
            const ScriptEditorWindow::EditingViewState viewState =
                scriptWindow->editingViewState();
            window.textView.isValid = true;
            window.textView.cursorPosition =
                viewState.cursorPosition;
            window.textView.verticalScrollValue =
                viewState.verticalScrollValue;
            window.textView.horizontalScrollValue =
                viewState.horizontalScrollValue;
            session.windows.append(window);
            primaryPaths.insert(subWindow, primaryPath);
            continue;
        }

        if (auto* npcDataWindow =
                qobject_cast<NpcDataEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                npcDataWindow->currentProjectDocuments();
            if (documents.isEmpty() || documents.size() > 3)
                continue;

            ProjectSessionWindowState window;
            QString npcListPath;
            QString objectListPath;
            QString npcResourcePath;
            bool validDocumentSet = true;
            for (const ProjectDocumentState& currentDocument : documents)
            {
                const QString relativePath =
                    relativeProjectPath(currentDocument.filePath);
                if (relativePath.isEmpty())
                {
                    validDocumentSet = false;
                    break;
                }
                switch (currentDocument.type)
                {
                case ProjectDocumentType::NpcList:
                    if (!npcListPath.isEmpty())
                        validDocumentSet = false;
                    npcListPath = relativePath;
                    break;
                case ProjectDocumentType::ObjectList:
                    if (!objectListPath.isEmpty())
                        validDocumentSet = false;
                    objectListPath = relativePath;
                    break;
                case ProjectDocumentType::NpcResource:
                    if (!npcResourcePath.isEmpty() ||
                        !NpcDataEditorWindow::isNpcResourceFilePath(
                            currentDocument.filePath))
                    {
                        validDocumentSet = false;
                    }
                    npcResourcePath = relativePath;
                    break;
                case ProjectDocumentType::Script:
                case ProjectDocumentType::Text:
                case ProjectDocumentType::Map:
                case ProjectDocumentType::Menu:
                case ProjectDocumentType::Image:
                case ProjectDocumentType::Magic:
                case ProjectDocumentType::Goods:
                case ProjectDocumentType::Shop:
                case ProjectDocumentType::Dialogue:
                    validDocumentSet = false;
                    break;
                }
                if (!validDocumentSet)
                    break;
            }
            if (!validDocumentSet)
                continue;

            if (!npcListPath.isEmpty())
            {
                window.type = ProjectSessionWindowType::NpcList;
                window.primaryPath = npcListPath;
                window.objectListPath = objectListPath;
                window.npcResourcePath = npcResourcePath;
            }
            else if (!objectListPath.isEmpty())
            {
                window.type = ProjectSessionWindowType::ObjectList;
                window.primaryPath = objectListPath;
                window.npcResourcePath = npcResourcePath;
            }
            else if (!npcResourcePath.isEmpty())
            {
                window.type = ProjectSessionWindowType::NpcResource;
                window.primaryPath = npcResourcePath;
            }
            else
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        if (auto* menuWindow =
                qobject_cast<MenuEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                menuWindow->currentProjectDocuments();
            if (documents.size() != 1 ||
                documents.front().type != ProjectDocumentType::Menu)
            {
                continue;
            }

            ProjectSessionWindowState window;
            window.type = ProjectSessionWindowType::Menu;
            window.primaryPath =
                relativeProjectPath(documents.front().filePath);
            if (window.primaryPath.isEmpty())
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        if (auto* imageWindow =
                qobject_cast<ImageEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                imageWindow->currentProjectDocuments();
            if (documents.size() != 1 ||
                documents.front().type != ProjectDocumentType::Image)
            {
                continue;
            }

            ProjectSessionWindowState window;
            window.type = ProjectSessionWindowType::Image;
            window.primaryPath =
                relativeProjectPath(documents.front().filePath);
            if (window.primaryPath.isEmpty())
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        if (auto* magicWindow =
                qobject_cast<MagicEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                magicWindow->currentProjectDocuments();
            if (documents.size() != 1 ||
                documents.front().type != ProjectDocumentType::Magic)
            {
                continue;
            }

            ProjectSessionWindowState window;
            window.type = ProjectSessionWindowType::Magic;
            window.primaryPath =
                relativeProjectPath(documents.front().filePath);
            if (window.primaryPath.isEmpty())
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        if (auto* goodsShopWindow =
                qobject_cast<GoodsShopEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                goodsShopWindow->currentProjectDocuments();
            if (documents.size() != 1 ||
                (documents.front().type != ProjectDocumentType::Goods &&
                 documents.front().type != ProjectDocumentType::Shop))
            {
                continue;
            }

            ProjectSessionWindowState window;
            window.type = documents.front().type == ProjectDocumentType::Goods
                ? ProjectSessionWindowType::Goods
                : ProjectSessionWindowType::Shop;
            window.primaryPath =
                relativeProjectPath(documents.front().filePath);
            if (window.primaryPath.isEmpty())
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        if (auto* dialogueWindow =
                qobject_cast<DialogueEditorWindow*>(subWindow->widget()))
        {
            const QList<ProjectDocumentState> documents =
                dialogueWindow->currentProjectDocuments();
            if (documents.size() != 1 ||
                documents.front().type != ProjectDocumentType::Dialogue)
            {
                continue;
            }

            ProjectSessionWindowState window;
            window.type = ProjectSessionWindowType::Dialogue;
            window.primaryPath =
                relativeProjectPath(documents.front().filePath);
            if (window.primaryPath.isEmpty())
                continue;

            session.windows.append(window);
            primaryPaths.insert(subWindow, window.primaryPath);
            continue;
        }

        auto* mapWindow =
            qobject_cast<MapEditorWindow*>(subWindow->widget());
        if (!mapWindow)
            continue;

        ProjectSessionWindowState window;
        window.type = ProjectSessionWindowType::Map;
        const QList<ProjectDocumentState> documents =
            mapWindow->currentProjectDocuments();
        for (const ProjectDocumentState& document : documents)
        {
            const QString relativePath =
                relativeProjectPath(document.filePath);
            if (relativePath.isEmpty())
                continue;
            switch (document.type)
            {
            case ProjectDocumentType::Map:
                window.primaryPath = relativePath;
                break;
            case ProjectDocumentType::NpcList:
                window.npcListPath = relativePath;
                break;
            case ProjectDocumentType::ObjectList:
                window.objectListPath = relativePath;
                break;
            case ProjectDocumentType::Script:
            case ProjectDocumentType::Text:
            case ProjectDocumentType::Menu:
            case ProjectDocumentType::Image:
            case ProjectDocumentType::Magic:
            case ProjectDocumentType::Goods:
            case ProjectDocumentType::Shop:
            case ProjectDocumentType::Dialogue:
            case ProjectDocumentType::NpcResource:
                break;
            }
        }
        if (window.primaryPath.isEmpty())
            continue;

        const MapEditorWindow::EditingViewState viewState =
            mapWindow->editingViewState();
        window.mapView.isValid = true;
        window.mapView.zoomLevel = viewState.zoomLevel;
        window.mapView.scrollX = viewState.scrollX;
        window.mapView.scrollY = viewState.scrollY;
        session.windows.append(window);
        primaryPaths.insert(subWindow, window.primaryPath);
    }

    session.activeWindowPath =
        primaryPaths.value(ui->mdiArea->activeSubWindow());
    return session;
}

void MainWindow::updateProjectDocumentSession()
{
    ProjectManager& projectManager = ProjectManager::instance();
    if (restoringProjectDocumentSession || closingApplication ||
        !projectManager.isProjectOpen())
        return;
    projectManager.setDocumentSession(captureProjectDocumentSession());
}

int MainWindow::restoreProjectDocumentSession(const ProjectDocumentSessionState* reload)
{
    ProjectManager& projectManager = ProjectManager::instance();
    const QString contentRoot = projectExplorerWidget->contentRoot();
    if (contentRoot.isEmpty())
        return 0;
    const ProjectDocumentSessionState storedSession = reload ? *reload : projectManager.isProjectOpen()
        ? projectManager.documentSession()
        : ProjectManager::documentSessionFromJson(QJsonDocument::fromJson(
              createSettings().value(directorySettingsKey() + "/documents").toByteArray()).object());
    int failureCount = projectManager.isProjectOpen() && projectManager.documentSessionNeedsRepair() ? 1 : 0;
    restoringProjectDocumentSession = true;
    const auto context = MenuPageContext::resolve(contentRoot);
    auto sourceFor = [&](const QString& path)
    {
        return context.readable(QDir(contentRoot).relativeFilePath(path));
    };

    auto npcDataDocumentsMatch = [](NpcDataEditorWindow* npcDataWindow,
                                    const QList<ProjectDocumentState>& expected)
    {
        if (!npcDataWindow)
            return false;
        const QList<ProjectDocumentState> actual =
            npcDataWindow->currentProjectDocuments();
        if (actual.size() != expected.size())
            return false;
        for (const ProjectDocumentState& expectedDocument : expected)
        {
            bool found = false;
            for (const ProjectDocumentState& actualDocument : actual)
            {
                if (actualDocument.type == expectedDocument.type &&
                    ProjectDocumentRegistry::documentPathKey(
                        actualDocument.filePath) ==
                        ProjectDocumentRegistry::documentPathKey(
                            expectedDocument.filePath))
                {
                    found = true;
                    break;
                }
            }
            if (!found)
                return false;
        }
        return true;
    };

    for (const ProjectSessionWindowState& window : storedSession.windows)
    {
        QString primaryPath;
        QPointer<QMdiSubWindow> previousSubWindow;
        if (!EditorAssetPath::resolveLogicalResourcePath(
                contentRoot, window.primaryPath, primaryPath))
        {
            ++failureCount;
            continue;
        }
        const QString resolvedPrimaryKey =
            ProjectDocumentRegistry::documentPathKey(primaryPath);

        const bool isNpcDataSession =
            window.type == ProjectSessionWindowType::NpcList ||
            window.type == ProjectSessionWindowType::ObjectList ||
            window.type == ProjectSessionWindowType::NpcResource;
        if (isNpcDataSession)
        {
            QList<ProjectDocumentState> expectedDocuments;
            const ProjectDocumentType primaryType =
                window.type == ProjectSessionWindowType::NpcList
                    ? ProjectDocumentType::NpcList
                    : window.type == ProjectSessionWindowType::ObjectList
                        ? ProjectDocumentType::ObjectList
                        : ProjectDocumentType::NpcResource;
            expectedDocuments.append({primaryPath, primaryType, false});

            auto appendCompanion =
                [&](const QString& relativePath,
                    ProjectDocumentType type)
            {
                if (relativePath.isEmpty())
                    return true;
                QString absolutePath;
                if (!EditorAssetPath::resolveLogicalResourcePath(
                        contentRoot, relativePath, absolutePath) ||
                    sourceFor(absolutePath).isEmpty() ||
                    (type == ProjectDocumentType::NpcResource &&
                     !NpcDataEditorWindow::isNpcResourceFilePath(
                         absolutePath)))
                {
                    return false;
                }
                expectedDocuments.append({absolutePath, type, false});
                return true;
            };

            const bool validPrimaryType =
                !sourceFor(primaryPath).isEmpty() &&
                (primaryType != ProjectDocumentType::NpcResource ||
                 NpcDataEditorWindow::isNpcResourceFilePath(primaryPath));
            bool validDocumentSet = validPrimaryType;
            if (window.type == ProjectSessionWindowType::NpcList)
            {
                validDocumentSet = validDocumentSet &&
                    appendCompanion(window.objectListPath,
                        ProjectDocumentType::ObjectList) &&
                    appendCompanion(window.npcResourcePath,
                        ProjectDocumentType::NpcResource);
            }
            else if (window.type == ProjectSessionWindowType::ObjectList)
            {
                validDocumentSet = validDocumentSet &&
                    appendCompanion(window.npcResourcePath,
                        ProjectDocumentType::NpcResource);
            }
            if (!validDocumentSet)
            {
                ++failureCount;
                continue;
            }

            const QPointer<QMdiSubWindow> existingPrimaryWindow =
                documentWindows.value(resolvedPrimaryKey);
            bool ownershipConflict = false;
            for (const ProjectDocumentState& document : expectedDocuments)
            {
                const QPointer<QMdiSubWindow> owner = documentWindows.value(
                    ProjectDocumentRegistry::documentPathKey(
                        document.filePath));
                if (owner && (!existingPrimaryWindow ||
                              owner != existingPrimaryWindow))
                {
                    ownershipConflict = true;
                    break;
                }
            }
            if (ownershipConflict)
            {
                ++failureCount;
                continue;
            }

            if (existingPrimaryWindow)
            {
                auto* existingNpcDataWindow =
                    qobject_cast<NpcDataEditorWindow*>(
                        existingPrimaryWindow->widget());
                if (!npcDataDocumentsMatch(
                        existingNpcDataWindow, expectedDocuments))
                {
                    ++failureCount;
                    continue;
                }
                ui->mdiArea->setActiveSubWindow(existingPrimaryWindow);
                existingPrimaryWindow->show();
                continue;
            }

            if (!openFileByType(primaryPath))
            {
                ++failureCount;
                continue;
            }
            const QPointer<QMdiSubWindow> subWindow =
                documentWindows.value(resolvedPrimaryKey);
            auto* npcDataWindow = subWindow
                ? qobject_cast<NpcDataEditorWindow*>(subWindow->widget())
                : nullptr;
            bool restored = npcDataWindow != nullptr;
            for (int index = 1;
                 restored && index < expectedDocuments.size(); ++index)
            {
                const ProjectDocumentState& document =
                    expectedDocuments[index];
                switch (document.type)
                {
                case ProjectDocumentType::NpcList:
                    restored = npcDataWindow->openNpcFile(
                        sourceFor(document.filePath), false);
                    break;
                case ProjectDocumentType::ObjectList:
                    restored = npcDataWindow->openObjectFile(
                        sourceFor(document.filePath), false);
                    break;
                case ProjectDocumentType::NpcResource:
                    restored = npcDataWindow->openNpcResourceFile(
                        sourceFor(document.filePath), false);
                    break;
                case ProjectDocumentType::Script:
                case ProjectDocumentType::Text:
                case ProjectDocumentType::Map:
                case ProjectDocumentType::Menu:
                case ProjectDocumentType::Image:
                case ProjectDocumentType::Magic:
                case ProjectDocumentType::Goods:
                case ProjectDocumentType::Shop:
                case ProjectDocumentType::Dialogue:
                    restored = false;
                    break;
                }
            }
            restored = restored &&
                npcDataDocumentsMatch(npcDataWindow, expectedDocuments);
            if (!restored)
            {
                if (subWindow && subWindow->close())
                    ui->mdiArea->removeSubWindow(subWindow);
                ++failureCount;
            }
            continue;
        }

        previousSubWindow = documentWindows.value(resolvedPrimaryKey);
        const QString sourcePath = sourceFor(primaryPath);
        if (sourcePath.isEmpty() || !QFileInfo::exists(sourcePath) || !openFileByType(sourcePath))
        {
            ++failureCount;
            continue;
        }

        const QPointer<QMdiSubWindow> subWindow =
            documentWindows.value(resolvedPrimaryKey);
        bool restoredTypeMatches = false;
        switch (window.type)
        {
        case ProjectSessionWindowType::Script:
            restoredTypeMatches = subWindow &&
                qobject_cast<ScriptEditorWindow*>(subWindow->widget());
            break;
        case ProjectSessionWindowType::Map:
            restoredTypeMatches = subWindow &&
                qobject_cast<MapEditorWindow*>(subWindow->widget());
            break;
        case ProjectSessionWindowType::NpcList:
        case ProjectSessionWindowType::ObjectList:
        case ProjectSessionWindowType::NpcResource:
        {
            auto* npcDataWindow = subWindow
                ? qobject_cast<NpcDataEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = npcDataWindow
                ? npcDataWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            const ProjectDocumentType expectedType =
                window.type == ProjectSessionWindowType::NpcList
                    ? ProjectDocumentType::NpcList
                    : window.type == ProjectSessionWindowType::ObjectList
                        ? ProjectDocumentType::ObjectList
                        : ProjectDocumentType::NpcResource;
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == expectedType &&
                ProjectDocumentRegistry::documentPathKey(
                    documents.front().filePath) ==
                    resolvedPrimaryKey;
            break;
        }
        case ProjectSessionWindowType::Menu:
        {
            auto* menuWindow = subWindow
                ? qobject_cast<MenuEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = menuWindow
                ? menuWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == ProjectDocumentType::Menu &&
                ProjectDocumentRegistry::documentPathKey(
                    documents.front().filePath) ==
                    resolvedPrimaryKey;
            break;
        }
        case ProjectSessionWindowType::Image:
        {
            auto* imageWindow = subWindow
                ? qobject_cast<ImageEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = imageWindow
                ? imageWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == ProjectDocumentType::Image &&
                ProjectDocumentRegistry::documentPathKey(
                    ContentAuthoring::projectPath(contentRoot, documents.front().filePath)) ==
                    resolvedPrimaryKey;
            break;
        }
        case ProjectSessionWindowType::Magic:
        {
            auto* magicWindow = subWindow
                ? qobject_cast<MagicEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = magicWindow
                ? magicWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == ProjectDocumentType::Magic &&
                ProjectDocumentRegistry::documentPathKey(
                    documents.front().filePath) ==
                    resolvedPrimaryKey;
            break;
        }
        case ProjectSessionWindowType::Goods:
        case ProjectSessionWindowType::Shop:
        {
            auto* goodsShopWindow = subWindow
                ? qobject_cast<GoodsShopEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = goodsShopWindow
                ? goodsShopWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            const ProjectDocumentType expectedType =
                window.type == ProjectSessionWindowType::Goods
                    ? ProjectDocumentType::Goods
                    : ProjectDocumentType::Shop;
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == expectedType &&
                ProjectDocumentRegistry::documentPathKey(
                    documents.front().filePath) ==
                    resolvedPrimaryKey;
            break;
        }
        case ProjectSessionWindowType::Dialogue:
        {
            auto* dialogueWindow = subWindow
                ? qobject_cast<DialogueEditorWindow*>(subWindow->widget())
                : nullptr;
            const QList<ProjectDocumentState> documents = dialogueWindow
                ? dialogueWindow->currentProjectDocuments()
                : QList<ProjectDocumentState>();
            restoredTypeMatches = documents.size() == 1 &&
                documents.front().type == ProjectDocumentType::Dialogue &&
                ProjectDocumentRegistry::documentPathKey(
                    documents.front().filePath) ==
                    resolvedPrimaryKey;
            break;
        }
        }
        if (!restoredTypeMatches)
        {
            if (!previousSubWindow && subWindow)
            {
                if (subWindow->close())
                    ui->mdiArea->removeSubWindow(subWindow);
            }
            ++failureCount;
            continue;
        }

        if (window.type == ProjectSessionWindowType::Script)
        {
            auto* scriptWindow = subWindow
                ? qobject_cast<ScriptEditorWindow*>(subWindow->widget())
                : nullptr;
            if (scriptWindow && window.textView.isValid)
            {
                ScriptEditorWindow::EditingViewState viewState;
                viewState.cursorPosition =
                    window.textView.cursorPosition;
                viewState.verticalScrollValue =
                    window.textView.verticalScrollValue;
                viewState.horizontalScrollValue =
                    window.textView.horizontalScrollValue;
                scriptWindow->restoreEditingViewState(viewState);
                const QPointer<ScriptEditorWindow> guardedScriptWindow =
                    scriptWindow;
                QTimer::singleShot(
                    0,
                    scriptWindow,
                    [this, guardedScriptWindow, viewState]()
                    {
                        if (!guardedScriptWindow)
                            return;
                        guardedScriptWindow->restoreEditingViewState(
                            viewState);
                        updateProjectDocumentSession();
                    });
            }
        }

        if (window.type != ProjectSessionWindowType::Map)
            continue;

        auto* mapWindow = subWindow
            ? qobject_cast<MapEditorWindow*>(subWindow->widget()) : nullptr;
        if (!mapWindow)
        {
            ++failureCount;
            continue;
        }

        auto resolveOptionalDocument =
            [&contentRoot, &failureCount](const QString& relativePath)
        {
            if (relativePath.isEmpty())
                return QString();
            QString absolutePath;
            if (!EditorAssetPath::resolveLogicalResourcePath(
                    contentRoot, relativePath, absolutePath))
            {
                ++failureCount;
                return QString();
            }
            const QString source = ContentAuthoring::resolve(contentRoot, relativePath);
            if (source.isEmpty()) ++failureCount;
            return source;
        };

        const QString npcListPath =
            resolveOptionalDocument(window.npcListPath);
        const QString objectListPath =
            resolveOptionalDocument(window.objectListPath);
        const MapEditorWindow::ProjectListRestoreResult result =
            mapWindow->restoreProjectListDocuments(
                npcListPath, objectListPath);
        if (!result.npcListRestored && !window.npcListPath.isEmpty())
            ++failureCount;
        if (!result.objectListRestored && !window.objectListPath.isEmpty())
            ++failureCount;
        if (window.mapView.isValid)
        {
            MapEditorWindow::EditingViewState viewState;
            viewState.zoomLevel = window.mapView.zoomLevel;
            viewState.scrollX = window.mapView.scrollX;
            viewState.scrollY = window.mapView.scrollY;
            mapWindow->restoreEditingViewState(viewState);
            const QPointer<MapEditorWindow> guardedMapWindow =
                mapWindow;
            QTimer::singleShot(
                0,
                mapWindow,
                [this, guardedMapWindow, viewState]()
                {
                    if (!guardedMapWindow)
                        return;
                    guardedMapWindow->restoreEditingViewState(
                        viewState);
                    updateProjectDocumentSession();
                });
        }
    }

    if (!storedSession.activeWindowPath.isEmpty())
    {
        QString activeWindowPath;
        if (EditorAssetPath::resolveLogicalResourcePath(
                contentRoot, storedSession.activeWindowPath,
                activeWindowPath))
        {
            activateRegisteredDocument(activeWindowPath);
        }
    }

    restoringProjectDocumentSession = false;
    if (projectManager.isProjectOpen())
        projectManager.setDocumentSession(captureProjectDocumentSession());
    if (failureCount > 0 && !reload)
    {
        const QString message =
            tr("有 %1 个上次打开的文件未能恢复").arg(failureCount);
        statusLabel->setText(message);
        ui->statusBar->showMessage(message, 8000);
    }
    return failureCount;
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
    {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl& url : urls)
    {
        QString fileName = url.toLocalFile();
        if (!fileName.isEmpty())
        {
            openFileByType(fileName);
        }
    }
}

bool MainWindow::openStartupFileArguments(
    const QStringList& fileArguments)
{
    if (fileArguments.isEmpty())
        return true;

    if (fileArguments.size() != 1)
    {
        ui->statusBar->showMessage(
            tr("启动时一次只能打开一个路径。"), 5000);
        return false;
    }

    const QString filePath = fileArguments.constFirst();
    if (filePath.isEmpty())
    {
        ui->statusBar->showMessage(
            tr("启动文件路径不能为空。"), 5000);
        return false;
    }

    return openFileByType(
        EditorAssetPath::normalizedAbsolutePath(filePath));
}

void MainWindow::openDialogueFromScript(ScriptEditorWindow* window)
{
    if (!window)
        return;
    const std::optional<DialogueReference> reference =
        window->dialogueReferenceAtCursor();
    if (!reference)
    {
        QMessageBox::information(
            this, tr("没有可编辑的对话"),
            tr("请把光标放在 talk(\"段落\") 调用所在行，再选择“编辑当前对话”。"));
        return;
    }
    openDialogueReference(
        window->currentFilePath(), reference->section,
        reference->line, reference->column);
}

void MainWindow::openDialogueFromNpcScript(
    const QString& scriptPath, const QString& npcName)
{
    QFile file(scriptPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::information(
            this, tr("无法编辑对话"),
            tr("无法读取“%1”的脚本：\n%2")
                .arg(npcName, scriptPath));
        return;
    }
    QByteArray normalizedBytes;
    if (!ScriptEditorWindow::normalizeDesktopRunSourceBytes(
            file.readAll(), normalizedBytes))
    {
        QMessageBox::information(
            this, tr("无法编辑对话"),
            tr("“%1”的脚本不是可识别的文本：\n%2")
                .arg(npcName, scriptPath));
        return;
    }
    const QVector<DialogueReference> references =
        DialogueDocument::findLiteralTalkReferences(
            QString::fromUtf8(normalizedBytes));
    if (references.isEmpty())
    {
        QMessageBox::information(
            this, tr("没有可编辑的对话"),
            tr("“%1”的脚本中没有直接引用 talk(\"段落\")。你仍可打开脚本继续查找。")
                .arg(npcName));
        return;
    }

    int selectedIndex = 0;
    if (references.size() > 1)
    {
        QStringList choices;
        for (const DialogueReference& reference : references)
        {
            choices.append(tr("%1（脚本第 %2 行）")
                .arg(reference.section)
                .arg(reference.line));
        }
        bool accepted = false;
        const QString selected = QInputDialog::getItem(
            this, tr("选择要编辑的对话"),
            tr("“%1”的脚本引用了多段对话：").arg(npcName),
            choices, 0, false, &accepted);
        if (!accepted)
            return;
        selectedIndex = choices.indexOf(selected);
        if (selectedIndex < 0)
            return;
    }

    const DialogueReference& reference = references[selectedIndex];
    openDialogueReference(
        scriptPath, reference.section,
        reference.line, reference.column);
}

bool MainWindow::openDialogueReference(
    const QString& scriptPath, const QString& section,
    int line, int column)
{
    if (scriptPath.trimmed().isEmpty())
    {
        QMessageBox::information(
            this, tr("无法编辑对话"),
            tr("请先保存脚本，再从 talk(\"段落\") 调用进入对话。"));
        return false;
    }
    const QString talkPath = DialogueDocument::talkFileForScript(scriptPath);
    if (!QFileInfo(talkPath).isFile())
    {
        QMessageBox::information(
            this, tr("无法编辑对话"),
            tr("当前地图没有找到对话文件：\n%1").arg(talkPath));
        return false;
    }
    return openDialogueFile(
        talkPath, section, scriptPath, line, column);
}

bool MainWindow::openDialogueFile(
    const QString& requestedPath, const QString& section,
    const QString& callerScriptPath,
    int callerLine, int callerColumn, bool allowNewDialogue)
{
    const QString resourceName = ContentAuthoring::referenceName(ContentKind::Dialogue, activeAssetsPath(), requestedPath);
    const QString normalized = resourceName.isEmpty() ? EditorAssetPath::normalizedAbsolutePath(requestedPath)
        : QDir(activeAssetsPath()).filePath("script/map/" + resourceName);
    const QString key =
        ProjectDocumentRegistry::documentPathKey(normalized);
    QPointer<QMdiSubWindow> existing = documentWindows.value(key);
    if (!existing)
    {
        for (QMdiSubWindow* candidate : ui->mdiArea->subWindowList())
        {
            auto* dialogueCandidate =
                qobject_cast<DialogueEditorWindow*>(candidate->widget());
            if (dialogueCandidate &&
                ProjectDocumentRegistry::documentPathKey(
                    dialogueCandidate->currentFilePath()) == key)
            {
                existing = candidate;
                break;
            }
        }
    }
    if (existing)
    {
        auto* dialogueWindow =
            qobject_cast<DialogueEditorWindow*>(existing->widget());
        if (!dialogueWindow)
        {
            QMessageBox::information(
                this, tr("无法打开对话"),
                tr("这个对话文件已经在其他编辑视图中打开。"));
            return false;
        }
        if (!callerScriptPath.isEmpty())
        {
            dialogueWindow->setCaller(
                callerScriptPath, callerLine, callerColumn);
        }
        if (!section.isEmpty())
            dialogueWindow->selectSection(section);
        ui->mdiArea->setActiveSubWindow(existing);
        existing->show();
        addRecentFile(normalized);
        refreshPlaytestTargetPresentation();
        return true;
    }

    auto* window = new DialogueEditorWindow(this);
    const QString assetsPath = activeAssetsPath();
    if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
        window->setAssetsBasePath(assetsPath);
    window->setDocumentPathValidator(
        [this, window](const QString& currentPath,
                       const QString& targetPath)
        {
            return canDocumentWindowAdoptPath(
                window, currentPath, targetPath);
        });
    if (!window->openFile(normalized, section, allowNewDialogue))
    {
        delete window;
        return false;
    }
    if (!callerScriptPath.isEmpty())
    {
        window->setCaller(
            callerScriptPath, callerLine, callerColumn);
    }
    QMdiSubWindow* subWindow = createMdiSubWindow(
        window, tr("对话 - %1").arg(window->displayName()));
    configureDialogueDocumentWindow(window, subWindow);
    window->show();
    addRecentFile(normalized);
    return true;
}

bool MainWindow::returnToDialogueCaller(
    const QString& scriptPath, int line, int column)
{
    if (!QFileInfo(scriptPath).isFile() || !openFileByType(scriptPath))
    {
        QMessageBox::information(
            this, tr("无法返回调用位置"),
            tr("调用脚本已经不存在或无法打开：\n%1")
                .arg(scriptPath));
        return false;
    }
    const QString key = ProjectDocumentRegistry::documentPathKey(
        EditorAssetPath::normalizedAbsolutePath(scriptPath));
    const QPointer<QMdiSubWindow> subWindow =
        documentWindows.value(key);
    auto* scriptWindow = subWindow
        ? qobject_cast<ScriptEditorWindow*>(subWindow->widget())
        : nullptr;
    if (!scriptWindow)
    {
        QMessageBox::information(
            this, tr("无法返回调用位置"),
            tr("调用文件当前不是脚本编辑视图。"));
        return false;
    }
    ui->mdiArea->setActiveSubWindow(subWindow);
    subWindow->show();
    return scriptWindow->goToSourceLocation(line, column);
}

template<typename Editor>
static QMdiSubWindow* emptyEditorWindow(QMdiArea* area)
{
    for (auto* sub : area->subWindowList())
    {
        auto* editor = qobject_cast<Editor*>(sub->widget());
        if (editor && editor->isEmptyEditor()) return sub;
    }
    return nullptr;
}

// No result means there was no blank page. A failed open must not be retried in another tab.
template<typename Editor>
std::optional<bool> MainWindow::openInEmptyEditor(const QString& path, bool (Editor::*open)(const QString&))
{
    auto* sub = emptyEditorWindow<Editor>(ui->mdiArea);
    if (!sub) return std::nullopt;
    auto* editor = qobject_cast<Editor*>(sub->widget());
    if (!(editor->*open)(path)) return false;
    ui->mdiArea->setActiveSubWindow(sub);
    addRecentFile(path);
    return true;
}

bool MainWindow::openFileByType(const QString& requestedPath)
{
    QString fileName = requestedPath;
    if (projectAssetMigrationInProgress)
    {
        ui->statusBar->showMessage(
            tr("资源导入和转换期间不能打开内容文件。"), 3000);
        return false;
    }

    const QString root = activeAssetsPath();
    if (!root.isEmpty() && !QFileInfo(fileName).isDir())
    {
        const QString logical = ContentAuthoring::projectPath(root, fileName);
        const QString owner = ContentAuthoring::owningGameRoot(fileName);
        if (!owner.isEmpty() && !EditorAssetPath::isLexicallyInside(owner, root) && logical == fileName)
        {
            if (ProjectManager::instance().isProjectOpen() || restoringProjectDocumentSession)
            {
                statusLabel->setText(tr("请先切换到文件所属的游戏：%1").arg(owner));
                return false;
            }
            QMessageBox prompt(QMessageBox::Question, tr("文件属于其他游戏"),
                tr("此文件属于「%1」。切换到该游戏后打开？\n%2")
                    .arg(QFileInfo(owner).fileName(), QDir::toNativeSeparators(fileName)),
                QMessageBox::Cancel, this);
            prompt.setObjectName("switchFileGameDialog");
            auto* change = prompt.addButton(tr("切换游戏"), QMessageBox::AcceptRole);
            prompt.setDefaultButton(QMessageBox::Cancel);
            prompt.exec();
            if (prompt.clickedButton() != change || !requestAssetsPathChange(owner) ||
                EditorAssetPath::logicalComparisonKey(activeAssetsPath()) != EditorAssetPath::logicalComparisonKey(owner))
                return false;
            return openFileByType(fileName);
        }
        QString relative;
        if (EditorAssetPath::makeLogicalResourceRelativePath(root, logical, relative))
        {
            if (activateRegisteredDocument(logical))
            {
                addRecentFile(logical);
                return true;
            }
            // An inherited document can acquire a local override between two opens.
            if (logical != fileName || !QFileInfo(logical).exists())
            {
                const QString effective = MenuPageContext::resolve(root).readable(relative);
                if (!effective.isEmpty()) fileName = effective;
            }
        }
    }
    QFileInfo fileInfo(fileName);
    if (!fileInfo.exists())
    {
        ui->statusBar->showMessage(tr("文件不存在: %1").arg(fileName), 3000);
        return false;
    }

    if (fileInfo.isDir())
    {
        if (!ProjectManager::instance().isProjectOpen() &&
            (ResourcePackScanner::hasManifest(fileName) || QDir(fileName).exists("resources.ini") ||
                !ResourcePackScanner::scanPacks(fileName).isEmpty()))
            return requestAssetsPathChange(fileName);
        auto window = new BatchConvertWindow(this);
        window->setMinimumSize(700, 500);
        window->setSourceDirectory(fileName);
        createMdiSubWindow(window, tr("资源格式转换 - %1").arg(fileInfo.fileName()));
        window->show();
        addRecentFile(fileName);
        return true;
    }

    const QString normalizedFileName =
        EditorAssetPath::normalizedAbsolutePath(fileName);
    if (activateRegisteredDocument(normalizedFileName))
    {
        addRecentFile(normalizedFileName);
        return true;
    }

    if (!root.isEmpty() && fileInfo.fileName().compare("game_profile.ini", Qt::CaseInsensitive) == 0 &&
        ResourcePackScanner::hasManifest(root) &&
        EditorAssetPath::logicalComparisonKey(normalizedFileName) ==
            EditorAssetPath::logicalComparisonKey(ResourcePackScanner::manifestPath(root)))
    {
        onOpenResourceProfileEditor();
        return true;
    }
    const QString suffix = fileInfo.suffix().toLower();
    const bool hasMapExtension =
        suffix == QStringLiteral("map") || suffix == QStringLiteral("tmx");
    const MapFileProbe mapProbe =
        hasMapExtension
        ? probeMapFile(normalizedFileName)
        : MapFileProbe();
    if (hasMapExtension && !mapProbe.readable)
    {
        const QString message =
            tr("无法读取地图文件: %1（%2）")
                .arg(
                    normalizedFileName,
                    mapProbe.errorString);
        statusLabel->setText(message);
        ui->statusBar->showMessage(
            message,
            8000);
        return false;
    }
    const bool supportedMap =
        mapProbe.supported;
    const bool textMapFallback =
        hasMapExtension && !supportedMap &&
        !mapProbe.binarySignature &&
        mapProbe.editableText;
    if (hasMapExtension && !supportedMap &&
        !textMapFallback)
    {
        const QString message = tr(
            "不支持的地图格式: %1（仅支持 MAP File Ver2.0/Ver3.0；"
            "文本 .map 文件可直接用文本编辑器打开）")
            .arg(normalizedFileName);
        statusLabel->setText(message);
        ui->statusBar->showMessage(message, 8000);
        return false;
    }

    std::string fileNameStr = fileName.toUtf8().toStdString();
    PicType picType = hasMapExtension
        ? PicType::None
        : Util::detectPicType(fileNameStr);

    if (picType != PicType::None)
    {
        if (auto opened = openInEmptyEditor(normalizedFileName, &ImageEditorWindow::openFile))
            return *opened;
        auto window = new ImageEditorWindow(this);

        QString assetsPath = activeAssetsPath();
        if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
        {
            window->setAssetsBasePath(assetsPath);
        }

        window->setDocumentPathValidator(
            [this, window](const QString& currentPath,
                           const QString& targetPath)
            {
                return canDocumentWindowAdoptPath(
                    window, currentPath, targetPath);
            });

        if (!window->openFile(fileName))
        {
            delete window;
            return false;
        }
        QMdiSubWindow* subWindow =
            createMdiSubWindow(window, fileInfo.fileName());
        configureImageDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(fileName);
        return true;
    }
    else if (supportedMap)
    {
        if (auto opened = openInEmptyEditor(normalizedFileName, &MapEditorWindow::openMapFile))
            return *opened;
        auto window = new MapEditorWindow(this);

        QString assetsPath = activeAssetsPath();
        if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
        {
            window->setAssetsBasePath(assetsPath);
        }

        configureMapDocumentPaths(window);

        if (!window->openMapFile(fileName))
        {
            delete window;
            return false;
        }
        QMdiSubWindow* subWindow =
            createMdiSubWindow(window, fileInfo.fileName());
        configureMapDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(fileName);
        return true;
    }
    else if (DialogueEditorWindow::isDialogueFilePath(normalizedFileName))
    {
        return openDialogueFile(normalizedFileName, QString());
    }
    else if (MagicEditorWindow::isMagicFilePath(normalizedFileName))
    {
        if (auto opened = openInEmptyEditor(normalizedFileName, &MagicEditorWindow::openFile))
            return *opened;
        auto window = new MagicEditorWindow(this);

        const QString assetsPath = activeAssetsPath();
        if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
            window->setAssetsBasePath(assetsPath);

        window->setDocumentPathValidator(
            [this, window](const QString& currentPath,
                           const QString& targetPath)
            {
                return canDocumentWindowAdoptPath(
                    window, currentPath, targetPath);
            });

        if (!window->openFile(normalizedFileName))
        {
            delete window;
            return false;
        }
        QMdiSubWindow* subWindow = createMdiSubWindow(
            window, tr("武功 - %1").arg(fileInfo.completeBaseName()));
        configureMagicDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(normalizedFileName);
        return true;
    }
    else if (GoodsShopEditorWindow::isSupportedFilePath(normalizedFileName))
    {
        if (auto opened = openInEmptyEditor(normalizedFileName, &GoodsShopEditorWindow::openFile))
            return *opened;
        auto window = new GoodsShopEditorWindow(this);

        const QString assetsPath = activeAssetsPath();
        if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
            window->setAssetsBasePath(assetsPath);

        window->setDocumentPathValidator(
            [this, window](const QString& currentPath,
                           const QString& targetPath)
            {
                return canDocumentWindowAdoptPath(
                    window, currentPath, targetPath);
            });

        if (!window->openFile(normalizedFileName))
        {
            delete window;
            return false;
        }
        const QString title = window->documentKind() ==
                GoodsShopDocumentKind::Goods
            ? tr("物品 - %1").arg(window->displayName())
            : tr("商店 - %1").arg(window->displayName());
        QMdiSubWindow* subWindow = createMdiSubWindow(window, title);
        configureGoodsShopDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(normalizedFileName);
        return true;
    }
    else if (NpcDataEditorWindow::isNpcResourceFilePath(fileName) || suffix == "npc" || suffix == "obj" ||
             fileName.endsWith("_npc.ini", Qt::CaseInsensitive) || fileName.endsWith("_obj.ini", Qt::CaseInsensitive))
    {
        if (auto opened = openInEmptyEditor(normalizedFileName, &NpcDataEditorWindow::openFile))
            return *opened;
        auto window = new NpcDataEditorWindow(this);

        QString assetsPath = activeAssetsPath();
        if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
            window->setAssetsBasePath(assetsPath);

        window->setDocumentPathValidator(
            [this, window](const QString& currentPath,
                           const QString& targetPath)
            {
                return canDocumentWindowAdoptPath(
                    window, currentPath, targetPath);
            });

        if (!window->openFile(fileName))
        {
            delete window;
            return false;
        }
        QMdiSubWindow* subWindow =
            createMdiSubWindow(window, fileInfo.fileName());
        configureNpcDataDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(fileName);
        return true;
    }
    else if (fileName.endsWith(".menu.ini", Qt::CaseInsensitive)
        || (suffix == "ini" && [this, &normalizedFileName]()
        {
            const auto context = MenuPageContext::resolve(activeAssetsPath());
            for (const QString& theme : {QString("original"), QString("qingyu")})
                for (const QString& page : MenuPageContext::pages())
                    if (!context.source(page, theme).isEmpty() && EditorAssetPath::logicalComparisonKey(context.source(page, theme))
                        == EditorAssetPath::logicalComparisonKey(normalizedFileName)) return true;
            return false;
        }()))
    {
        MenuEditorWindow* window = nullptr;
        QMdiSubWindow* existingSubWindow = nullptr;
        for (auto* sub : ui->mdiArea->subWindowList())
        {
            if (auto* candidate = qobject_cast<MenuEditorWindow*>(sub->widget()))
            {
                window = candidate;
                existingSubWindow = sub;
                break;
            }
        }
        const bool created = window == nullptr;
        if (created) window = new MenuEditorWindow(this);
        window->setMinimumSize(1000, 600);
        const QString assetsPath = activeAssetsPath();
        if (!window->setAssetsBasePath(assetsPath))
        {
            if (created) delete window;
            return false;
        }
        window->setDocumentPathValidator(
            [this, window](const QString& currentPath, const QString& targetPath)
            {
                return canDocumentWindowAdoptPath(window, currentPath, targetPath);
            });
        if (!window->openMenuDefinition(fileName))
        {
            if (created) delete window;
            return false;
        }
        if (created)
        {
            auto* subWindow = createMdiSubWindow(window, tr("菜单编辑器"));
            configureMenuDocumentWindow(window, subWindow);
        }
        else ui->mdiArea->setActiveSubWindow(existingSubWindow);
        window->show();
        addRecentFile(fileName);
        return true;
    }
    else if (textMapFallback ||
             suffix == QStringLiteral("lua") ||
             suffix == QStringLiteral("ini") ||
             ScriptConverter::isScriptFile(fileNameStr))
    {
        const bool genericTextDocument =
            textMapFallback ||
            suffix == QStringLiteral("ini");
        if (!genericTextDocument)
        {
            if (auto opened = openInEmptyEditor(normalizedFileName, &ScriptEditorWindow::openFile))
                return *opened;
        }
        auto window = new ScriptEditorWindow(
            this,
            genericTextDocument
                ? ScriptEditorWindow::EditingMode::
                      GenericText
                : ScriptEditorWindow::EditingMode::
                      Script);
        if (!window->openFile(normalizedFileName))
        {
            delete window;
            return false;
        }
        QMdiSubWindow* subWindow =
            createMdiSubWindow(window, fileInfo.fileName());
        configureScriptDocumentWindow(window, subWindow);
        window->show();
        addRecentFile(normalizedFileName);
        if (textMapFallback ||
            suffix == QStringLiteral("ini"))
        {
            ui->statusBar->showMessage(
                tr("已作为文本打开: %1")
                    .arg(normalizedFileName),
                5000);
        }
        return true;
    }
    else
    {
        ui->statusBar->showMessage(tr("不支持的文件格式: %1").arg(fileName), 3000);
        return false;
    }
}

void MainWindow::updateRecentFileActions()
{
    int numRecentFiles = qMin(recentFiles.size(), maxRecentFiles);
    const bool canOpenRecent =
        !projectAssetMigrationInProgress;

    for (int i = 0; i < numRecentFiles; ++i)
    {
        const QString path = recentFiles[i];
        const QString label = directorySelection.hasActivePack() && !ProjectManager::instance().isProjectOpen()
            ? QDir::toNativeSeparators(QDir(directorySelection.activeRoot).relativeFilePath(path))
            : QFileInfo(path).fileName();
        const QString text = QString("&%1 %2").arg(i + 1).arg(label);
        recentFileActions[i]->setText(text);
        recentFileActions[i]->setData(recentFiles[i]);
        recentFileActions[i]->setStatusTip(recentFiles[i]);
        recentFileActions[i]->setVisible(true);
        recentFileActions[i]->setEnabled(
            canOpenRecent);
    }

    for (int i = numRecentFiles; i < maxRecentFiles; ++i)
    {
        recentFileActions[i]->setData(QVariant());
        recentFileActions[i]->setVisible(false);
    }

    ui->clearRecentAction->setEnabled(
        numRecentFiles > 0 && canOpenRecent);
}

void MainWindow::addRecentFile(const QString& sourcePath)
{
    if (restoringProjectDocumentSession)
        return;

    const QString fileName = ContentAuthoring::projectPath(activeAssetsPath(), sourcePath);
    recentFiles.removeAll(sourcePath);
    recentFiles.removeAll(fileName);
    recentFiles.prepend(fileName);

    while (recentFiles.size() > maxRecentFiles)
    {
        recentFiles.removeLast();
    }

    QSettings settings = createSettings();
    EditorSettings::setValueIfChanged(settings, recentFilesSettingsKey(), recentFiles);
    EditorSettings::synchronize(settings);

    if (ProjectManager::instance().isProjectOpen())
    {
        ProjectManager::instance().addRecentFile(fileName);
    }

    updateRecentFileActions();
}

void MainWindow::onBatchConvert()
{
    BatchConvertWindow* window = nullptr;
    QMdiSubWindow* subWindow = nullptr;
    for (auto sub : ui->mdiArea->subWindowList())
    {
        auto batchWin = qobject_cast<BatchConvertWindow*>(sub->widget());
        if (batchWin)
        {
            window = batchWin;
            subWindow = sub;
            break;
        }
    }

    const bool createdWindow = window == nullptr;
    if (createdWindow)
    {
        window = new BatchConvertWindow(this);
        window->setMinimumSize(700, 500);
    }

    if (ProjectManager::instance().isProjectOpen() &&
        !configureProjectAssetMigration(window))
    {
        if (createdWindow)
            delete window;
        else
            ui->mdiArea->setActiveSubWindow(subWindow);
        return;
    }

    if (createdWindow)
        subWindow = createMdiSubWindow(window, tr("资源格式转换"));
    ui->mdiArea->setActiveSubWindow(subWindow);
    window->show();
    statusLabel->setText(window->isProjectMigrationMode()
        ? tr("导入并转换资源") : tr("资源格式转换"));
}

void MainWindow::onExportAndroidExternalResource()
{
    const QString collectionRoot = resourceCollectionRoot();
    if (collectionRoot.trimmed().isEmpty() ||
        !QFileInfo(collectionRoot).isDir())
    {
        QMessageBox::information(
            this,
            tr("导出 Android 外部资源"),
            tr("请先在“游戏”菜单中选择资源目录和要导出的游戏。"));
        return;
    }

    if (!confirmPendingEdits(activeAssetsPath()) || !confirmDependencyIssues(tr("导出")))
        return;
    const ProjectManager& projectManager = ProjectManager::instance();
    const auto selection = ResourcePackScanner::resolveActivePack(
        collectionRoot,
        projectManager.isProjectOpen() ? projectManager.activeResourcePackId() : directorySelection.activeResourcePackId,
        projectManager.isProjectOpen() ? projectManager.activeResourcePackEntryKey() : directorySelection.activeResourcePackEntryKey);
    if (!selection.recoveryErrors.isEmpty())
    {
        QMessageBox::critical(
            this,
            tr("文件事务恢复失败"),
            selection.recoveryErrors.join('\n'));
        return;
    }
    if (!selection.isReady() ||
        EditorAssetPath::comparisonKey(selection.activeRoot) != EditorAssetPath::comparisonKey(activeAssetsPath()) ||
        selection.activePack.rootPath.isEmpty() ||
        !selection.activePack.profile.isValid())
    {
        QMessageBox::information(
            this,
            tr("没有可导出的游戏"),
            tr("请选择含 game_profile.ini 的游戏文件夹，并确认已填写游戏 ID。"));
        return;
    }

    AndroidExternalResourcePackageDialog dialog(
        selection.collectionRoot,
        selection.activePack,
        this);
    dialog.exec();
    statusLabel->setText(tr("Android 外部资源导出"));
}

bool MainWindow::configureProjectAssetMigration(
    BatchConvertWindow* window)
{
    auto& projectManager = ProjectManager::instance();
    if (!window || !projectManager.isProjectOpen())
        return false;

    if (projectManager.sourceAssetsRoot().trimmed().isEmpty())
    {
        QMessageBox::warning(this, tr("未设置原始资源目录"),
            tr("找不到原始资源目录，无法开始转换。"));
        return false;
    }

    ResourcePackSelection selection;
    if (!resolveProjectResourceContext(
            projectManager.editableAssetsRoot(),
            projectManager.activeResourcePackId(),
            projectManager.activeResourcePackEntryKey(),
            false,
            selection))
    {
        return false;
    }

    ProjectAssetMigrationContext context;
    context.projectFilePath = projectManager.projectFilePath();
    context.sourceAssetsRoot = projectManager.sourceAssetsRoot();
    context.editableAssetsRoot = projectManager.editableAssetsRoot();
    context.activeContentRoot = selection.activeRoot;
    context.activeResourcePackId = selection.activeResourcePackId;
    context.activeResourcePackEntryKey =
        selection.activeResourcePackEntryKey;
    context.migrationOptions.legacyImages =
        projectManager.assetMigrationPolicy();

    if (!selection.activeResourcePackId.isEmpty())
    {
        const GameProfile& profile = selection.activePack.profile;
        context.migrationOptions.modId = selection.activeResourcePackId;
        context.migrationOptions.modName = profile.name;
        context.migrationOptions.modType =
            profile.typeDefined ? profile.type : -1;
        context.migrationOptions.dependencyId = profile.dependencyId;
        context.migrationOptions.saveNamespace = profile.saveNamespace;
        context.migrationOptions.minimumMagicDamage =
            profile.minimumMagicDamage;
        context.migrationOptions.magicTimingMode = profile.magicTimingMode;
        context.migrationOptions.magicTimingModeDefined = profile.magicTimingModeDefined;
        context.migrationOptions.moveScreenProfile = profile.moveScreenProfile;
        context.migrationOptions.moveScreenProfileDefined = profile.moveScreenProfileDefined;
        context.migrationOptions.minimumMagicDamageDefined =
            profile.minimumMagicDamageDefined;
        context.migrationOptions.attackReleaseFrameRatio =
            profile.attackReleaseFrameRatio;
        context.migrationOptions.attackReleaseFrameRatioDefined =
            profile.attackReleaseFrameRatioDefined;
        context.migrationOptions.specialAttackReleaseFrameRatio =
            profile.specialAttackReleaseFrameRatio;
        context.migrationOptions.specialAttackReleaseFrameRatioDefined =
            profile.specialAttackReleaseFrameRatioDefined;
        context.migrationOptions.magicReleaseFrameRatio =
            profile.magicReleaseFrameRatio;
        context.migrationOptions.magicReleaseFrameRatioDefined =
            profile.magicReleaseFrameRatioDefined;
        context.migrationOptions.defeatedNpcExperienceMode =
            profile.defeatedNpcExperienceMode;
        context.migrationOptions.defeatedNpcExperienceModeDefined =
            profile.defeatedNpcExperienceModeDefined;
        context.migrationOptions.levelUpThresholdMode =
            profile.levelUpThresholdMode;
        context.migrationOptions.levelUpThresholdModeDefined =
            profile.levelUpThresholdModeDefined;
        context.migrationOptions.partnerFollowRadius =
            profile.partnerFollowRadius;
        context.migrationOptions.partnerFollowRadiusDefined =
            profile.partnerFollowRadiusDefined;
        context.migrationOptions.partnerFollowRunRadius =
            profile.partnerFollowRunRadius;
        context.migrationOptions.partnerFollowRunRadiusDefined =
            profile.partnerFollowRunRadiusDefined;
        context.migrationOptions.npcActionProfile =
            profile.npcActionProfile;
        context.migrationOptions.npcActionProfileDefined =
            profile.npcActionProfileDefined;
        context.migrationOptions.npcRuntimeProfile =
            profile.npcRuntimeProfile;
        context.migrationOptions.npcRuntimeProfileDefined =
            profile.npcRuntimeProfileDefined;
        context.migrationOptions.specialActionMode =
            profile.specialActionMode;
        context.migrationOptions.specialActionModeDefined =
            profile.specialActionModeDefined;
        context.migrationOptions.addLifeMode = profile.addLifeMode;
        context.migrationOptions.addLifeModeDefined =
            profile.addLifeModeDefined;
        context.migrationOptions.titleMusic = profile.titleMusic;
        INIFileEditor activeManifest;
        context.migrationOptions.titleMusicDefined =
            !profile.manifestPath.isEmpty() &&
            activeManifest.loadFromFile(
                profile.manifestPath.toStdString()) &&
            activeManifest.hasKey("Title", "Music");
        context.migrationOptions.uiProfile = profile.uiProfile;
        context.migrationOptions.uiBaseId = profile.uiBaseId;
        context.migrationOptions.preferLocalUi = profile.preferLocalUi;
        context.migrationOptions.features = profile.features;
    }

    const bool configured = window->configureProjectMigration(
        context,
        [context](const LegacyImageMigrationPolicy& policy)
        {
            auto& currentProject = ProjectManager::instance();
            if (!currentProject.isProjectOpen() ||
                EditorAssetPath::comparisonKey(
                    currentProject.projectFilePath()) !=
                    EditorAssetPath::comparisonKey(context.projectFilePath) ||
                EditorAssetPath::comparisonKey(
                    currentProject.sourceAssetsRoot()) !=
                    EditorAssetPath::comparisonKey(context.sourceAssetsRoot) ||
                EditorAssetPath::comparisonKey(
                    currentProject.editableAssetsRoot()) !=
                    EditorAssetPath::comparisonKey(context.editableAssetsRoot))
            {
                return;
            }
            currentProject.setAssetMigrationPolicy(policy);
        },
        [this, context](QString& errorMessage)
        {
            return beginProjectAssetMigration(context, errorMessage);
        },
        [this, context](bool published, QString& errorMessage)
        {
            return finishProjectAssetMigration(
                context, published, errorMessage);
        });
    if (!configured)
    {
        QMessageBox::warning(this, tr("正在导入资源"),
            tr("正在转换资源，请等待完成后再更换目录。"));
    }
    return configured;
}

bool MainWindow::beginProjectAssetMigration(
    const ProjectAssetMigrationContext& context,
    QString& errorMessage)
{
    auto& projectManager = ProjectManager::instance();
    const auto samePath = [](const QString& first, const QString& second)
    {
        return EditorAssetPath::comparisonKey(first) ==
            EditorAssetPath::comparisonKey(second);
    };

    if (projectAssetMigrationInProgress)
    {
        errorMessage = tr("已有资源导入任务正在运行。");
        return false;
    }
    if (!projectManager.isProjectOpen() ||
        !samePath(projectManager.projectFilePath(), context.projectFilePath) ||
        !samePath(projectManager.sourceAssetsRoot(), context.sourceAssetsRoot) ||
        !samePath(projectManager.editableAssetsRoot(), context.editableAssetsRoot) ||
        !samePath(activeAssetsPath(), context.activeContentRoot) ||
        projectManager.activeResourcePackId().compare(
            context.activeResourcePackId, Qt::CaseInsensitive) != 0 ||
        projectManager.activeResourcePackEntryKey().compare(
            context.activeResourcePackEntryKey,
            Qt::CaseInsensitive) != 0)
    {
        errorMessage = tr("游戏或资源目录已变化，请重新打开资源格式转换窗口。");
        return false;
    }

    if (!documentRegistry.documents().isEmpty())
    {
        errorMessage = tr("请先关闭当前游戏的所有文档，再替换游戏资源。");
        return false;
    }
    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        if (dynamic_cast<AssetsPathSwitchParticipant*>(subWindow->widget()))
        {
            errorMessage = tr("请先关闭所有内容或资源编辑窗口，再开始导入资源。");
            return false;
        }
    }

    setProjectAssetMigrationInProgress(true);
    statusLabel->setText(tr("正在导入并转换资源，请勿切换游戏或打开文件"));
    return true;
}

bool MainWindow::finishProjectAssetMigration(
    const ProjectAssetMigrationContext& context,
    bool published,
    QString& errorMessage)
{
    setProjectAssetMigrationInProgress(false);
    if (!published)
    {
        statusLabel->setText(tr("资源尚未导入，原有文件保持不变"));
        return true;
    }

    auto& projectManager = ProjectManager::instance();
    const auto samePath = [](const QString& first, const QString& second)
    {
        return EditorAssetPath::comparisonKey(first) ==
            EditorAssetPath::comparisonKey(second);
    };
    if (!projectManager.isProjectOpen() ||
        !samePath(projectManager.projectFilePath(), context.projectFilePath) ||
        !samePath(projectManager.sourceAssetsRoot(), context.sourceAssetsRoot) ||
        !samePath(projectManager.editableAssetsRoot(), context.editableAssetsRoot))
    {
        errorMessage = tr("转换期间游戏或目录已变化。已保留转换结果，仍使用原目录。");
        return false;
    }

    ProjectResourceConfiguration configuration;
    configuration.sourceAssetsRoot = context.sourceAssetsRoot;
    configuration.editableAssetsRoot = context.editableAssetsRoot;
    configuration.activeResourcePackId = context.activeResourcePackId;
    configuration.activeResourcePackEntryKey =
        context.activeResourcePackEntryKey;
    if (!applyProjectResourceConfiguration(configuration))
    {
        errorMessage = tr("读取转换结果或保存资源目录失败。");
        return false;
    }

    statusLabel->setText(tr("游戏资源已导入并重新加载"));
    return true;
}

void MainWindow::setProjectAssetMigrationInProgress(bool inProgress)
{
    projectAssetMigrationInProgress = inProgress;
    const bool enabled = !inProgress;
    if (projectExplorerDock)
        projectExplorerDock->setEnabled(enabled);
    if (desktopRunPanel)
    {
        desktopRunPanel->
            setAuthoringOperationInProgress(
                inProgress);
    }
    updateRecentFileActions();
    updateDesktopRunActionStates();
}

void MainWindow::onOpenImageEditor()
{
    for (auto sub : ui->mdiArea->subWindowList())
    {
        auto imageWin = qobject_cast<ImageEditorWindow*>(sub->widget());
        if (imageWin)
        {
            ui->mdiArea->setActiveSubWindow(sub);
            return;
        }
    }

    auto window = new ImageEditorWindow(this);

    QString assetsPath = activeAssetsPath();
    if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
    {
        window->setAssetsBasePath(assetsPath);
    }

    QMdiSubWindow* subWindow =
        createMdiSubWindow(window, tr("图片编辑器"));
    configureImageDocumentWindow(window, subWindow);
    window->show();
    statusLabel->setText(tr("图片编辑器"));
}

void MainWindow::onOpenMapEditor()
{
    if (auto* empty = emptyEditorWindow<MapEditorWindow>(ui->mdiArea))
    {
        ui->mdiArea->setActiveSubWindow(empty);
        return;
    }
    auto window = new MapEditorWindow(this);

    QString assetsPath = activeAssetsPath();
    if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
    {
        window->setAssetsBasePath(assetsPath);
    }

    QMdiSubWindow* subWindow =
        createMdiSubWindow(window, tr("地图编辑器"));
    configureMapDocumentWindow(window, subWindow);
    window->show();
    statusLabel->setText(tr("地图编辑器"));
}

void MainWindow::onOpenMenuEditor()
{
    for (auto sub : ui->mdiArea->subWindowList())
    {
        auto menuWin = qobject_cast<MenuEditorWindow*>(sub->widget());
        if (menuWin)
        {
            if (!menuWin->setAssetsBasePath(activeAssetsPath())) return;
            ui->mdiArea->setActiveSubWindow(sub);
            return;
        }
    }

    auto window = new MenuEditorWindow(this);
    window->setMinimumSize(1000, 600);

    QString assetsPath = activeAssetsPath();
    if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
    {
        window->setAssetsBasePath(assetsPath);
        if (auto* pages = window->findChild<QComboBox*>("menuPageCombo"); pages && pages->count() > 0)
            window->selectPage(pages->itemData(0).toString());
    }

    QMdiSubWindow* subWindow =
        createMdiSubWindow(window, tr("菜单编辑器"));
    configureMenuDocumentWindow(window, subWindow);
    window->show();
    statusLabel->setText(tr("菜单编辑器"));
}

void MainWindow::onOpenScriptEditor()
{
    for (auto sub : ui->mdiArea->subWindowList())
    {
        auto scriptWin = qobject_cast<ScriptEditorWindow*>(sub->widget());
        if (scriptWin &&
            scriptWin->isRunnableScript())
        {
            ui->mdiArea->setActiveSubWindow(sub);
            return;
        }
    }

    auto window = new ScriptEditorWindow(this);

    QMdiSubWindow* subWindow =
        createMdiSubWindow(window, tr("脚本编辑器"));
    configureScriptDocumentWindow(window, subWindow);
    window->show();
    statusLabel->setText(tr("脚本编辑器"));
}

void MainWindow::onOpenNpcDataEditor()
{
    if (auto* empty = emptyEditorWindow<NpcDataEditorWindow>(ui->mdiArea))
    {
        ui->mdiArea->setActiveSubWindow(empty);
        return;
    }
    auto window = new NpcDataEditorWindow(this);

    QString assetsPath = activeAssetsPath();
    if (!assetsPath.isEmpty() && QDir(assetsPath).exists())
    {
        window->setAssetsBasePath(assetsPath);
    }

    QMdiSubWindow* subWindow =
        createMdiSubWindow(window, tr("NPC/OBJ/资源编辑器"));
    configureNpcDataDocumentWindow(window, subWindow);
    window->show();
    statusLabel->setText(tr("NPC/OBJ/资源编辑器"));
}

bool MainWindow::confirmDependencyIssues(const QString& operation)
{
    if (ProjectManager::instance().isProjectOpen() || !directorySelection.hasActivePack()) return true;
    const auto manifest = ResourcePackScanner::manifestPath(activeAssetsPath());
    QFile file(manifest);
    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::warning(this, tr("无法读取游戏设置"), QDir::toNativeSeparators(manifest));
        return false;
    }
    const auto check = ResourcePackScanner::checkDependencies(resourceCollectionRoot(), manifest, file.readAll());
    const auto issue = check.description();
    return issue.isEmpty() || QMessageBox::question(this, tr("请检查游戏依赖"),
        tr("%1\n\n部分资源可能无法加载。仍要%2吗？").arg(issue, operation),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes;
}

bool MainWindow::prepareDependencyChange(const QByteArray& manifestBytes)
{
    dependencyReload = {};
    if (ProjectManager::instance().isProjectOpen()) return true;
    const QString root = activeAssetsPath();
    const QString manifest = ResourcePackScanner::manifestPath(root);
    const auto check = ResourcePackScanner::checkDependencies(resourceCollectionRoot(), manifest, manifestBytes);
    if (!check.problems.isEmpty())
    {
        QMessageBox::warning(this, tr("请检查游戏依赖"), check.description());
        return false;
    }
    ResourceManifest proposed;
    if (!proposed.loadFromBuffer(manifestBytes.constData(), static_cast<int>(manifestBytes.size()))) return false;
    const auto& previous = directorySelection.activePack.profile;
    if (proposed.dependencyId == previous.dependencyId.toStdString() &&
        proposed.uiBaseId == previous.uiBaseId.toStdString() && proposed.preferLocalUi == previous.preferLocalUi &&
        proposed.uiProfile == previous.uiProfile.toStdString() && proposed.id == previous.id.toStdString())
        return true;
    if (!check.missing.isEmpty() && QMessageBox::question(this, tr("缺少游戏依赖"),
        tr("%1\n\n本机无法使用这些资源。仍要保存配置吗？").arg(check.description()),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return false;

    // Capture logical document paths while the original dependency chain still exists.
    const auto oldContext = MenuPageContext::resolve(root);
    if (!oldContext.recoveryErrors.isEmpty())
    {
        QMessageBox::warning(this, tr("无法检查当前依赖"), oldContext.recoveryErrors.join('\n'));
        return false;
    }
    MenuPageContext next;
    next.contentRoots = check.contentRoots;
    next.readRoots = check.uiRoots;
    auto session = captureProjectDocumentSession();
    const auto changed = [&](const QString& relative)
    {
        return !relative.isEmpty() && oldContext.readable(relative) != next.readable(relative);
    };
    QStringList pending;
    for (const auto& page : session.windows)
    {
        if (page.primaryPath.compare("game_profile.ini", Qt::CaseInsensitive) == 0) continue;
        const bool refreshMenu = page.type == ProjectSessionWindowType::Menu &&
            (oldContext.readRoots != next.readRoots || proposed.uiProfile != previous.uiProfile.toStdString());
        if (!refreshMenu && !changed(page.primaryPath) && !changed(page.npcListPath) &&
            !changed(page.objectListPath) && !changed(page.npcResourcePath))
            continue;
        const auto owner = documentWindows.value(ProjectDocumentRegistry::documentPathKey(
            QDir(root).filePath(page.primaryPath)));
        if (!owner) continue;
        const auto files = editorDocuments(owner->widget());
        const auto* map = qobject_cast<MapEditorWindow*>(owner->widget());
        if ((map && map->hasPendingChanges()) || std::any_of(files.cbegin(), files.cend(),
                [](const ProjectDocumentState& document) { return document.dirty; }))
            pending.append(page.primaryPath);
        else
            dependencyReload.windows.append(page);
    }
    if (!pending.isEmpty())
    {
        dependencyReload = {};
        QMessageBox::warning(this, tr("依赖变更尚未保存"),
            tr("以下编辑页的资源来源将改变，请先保存修改或关闭对应页面，再保存游戏设置。\n\n%1")
                .arg(pending.join('\n')));
        return false;
    }
    return true;
}

void MainWindow::finishDependencyReload()
{
    // A cancelled close leaves the original editors alive with a newly saved profile.
    auto deferred = std::exchange(deferredDependencyReload, std::nullopt);
    if (deferred) refreshDependencyDocuments(*deferred);
}

void MainWindow::refreshDependencyDocuments(const ProjectDocumentSessionState& session)
{
    if (session.windows.isEmpty()) return;
    const QPointer<QMdiSubWindow> current = ui->mdiArea->activeSubWindow();
    for (const auto& page : session.windows)
    {
        const auto owner = documentWindows.value(ProjectDocumentRegistry::documentPathKey(
            QDir(activeAssetsPath()).filePath(page.primaryPath)));
        if (owner && owner->close() && owner) ui->mdiArea->removeSubWindow(owner);
    }
    const int failed = restoreProjectDocumentSession(&session);
    if (current && ui->mdiArea->subWindowList().contains(current)) ui->mdiArea->setActiveSubWindow(current);
    if (failed)
        QMessageBox::information(this, tr("已更新游戏依赖"),
            tr("新依赖中有 %1 个文件无法重新打开，请在资源栏中检查。").arg(failed));
}

void MainWindow::refreshGameIdentity()
{
    if (ProjectManager::instance().isProjectOpen() || directorySelection.activeRoot.isEmpty())
        return;
    auto refreshed = ResourcePackScanner::resolveActivePack(resourceCollectionRoot(), {},
        directorySelection.activeResourcePackEntryKey);
    if (!refreshed.hasActivePack() || EditorAssetPath::comparisonKey(refreshed.activeRoot) !=
        EditorAssetPath::comparisonKey(directorySelection.activeRoot))
    {
        refreshed = ResourcePackScanner::resolveActivePack(directorySelection.activeRoot, {});
        if (!refreshed.isReady() || EditorAssetPath::comparisonKey(refreshed.activeRoot) !=
            EditorAssetPath::comparisonKey(directorySelection.activeRoot)) return;
    }
    resolveDirectoryForPack(refreshed);
    directorySelection = refreshed;
    persistGameDirectory(directorySelection);
    updateResourceProfileEditors();
    projectExplorerWidget->setContentRoot(directorySelection.activeRoot);
    const auto reload = std::exchange(dependencyReload, ProjectDocumentSessionState{});
    if (deferredDependencyReload)
        *deferredDependencyReload = reload;
    else
        refreshDependencyDocuments(reload);
    updateWindowTitle();
    refreshDesktopRunProjectContext();
}

void MainWindow::onOpenResourceProfileEditor()
{
    showProfilePage(false);
}

void MainWindow::openProfileText(const QString& path)
{
    if (activateRegisteredDocument(path))
        return;
    for (auto* sub : ui->mdiArea->subWindowList())
    {
        if (qobject_cast<ResourceProfileEditorWindow*>(sub->widget()) && !sub->close())
            return;
    }
    auto* editor = new ScriptEditorWindow(this, ScriptEditorWindow::EditingMode::GenericText);
    if (!editor->openFile(path))
    {
        delete editor;
        return;
    }
    editor->setSingleFileEditing();
    editor->setManifestPreflight([this](const QByteArray& bytes) { return prepareDependencyChange(bytes); });
    auto* sub = createMdiSubWindow(editor, "game_profile.ini");
    configureScriptDocumentWindow(editor, sub);
    editor->show();
    sub->showMaximized();
}

void MainWindow::showProfilePage(bool publishing, bool exportNow)
{
    const auto manifest = ResourcePackScanner::manifestPath(activeAssetsPath());
    for (auto* sub : ui->mdiArea->subWindowList())
    {
        if (auto* text = qobject_cast<ScriptEditorWindow*>(sub->widget()))
        {
            if (EditorAssetPath::comparisonKey(text->currentFilePath()) == EditorAssetPath::comparisonKey(manifest) &&
                !sub->close())
                return;
        }
        if (auto* existing = qobject_cast<ResourceProfileEditorWindow*>(sub->widget()))
        {
            ui->mdiArea->setActiveSubWindow(sub);
            existing->showSettings(publishing);
            if (exportNow) existing->exportPackage();
            return;
        }
    }
    auto window = new ResourceProfileEditorWindow(this);
    window->setManifestPreflight([this](const QByteArray& bytes) { return prepareDependencyChange(bytes); });
    window->setExportPreflight([this, window](const QString& root)
    {
        return confirmPendingEdits(root, window) && confirmDependencyIssues(tr("发布"));
    });
    window->setMinimumSize(520, 360);
    connect(window, &QWidget::windowTitleChanged, this, &MainWindow::updateSaveActionStates);
    connect(window, &ResourceProfileEditorWindow::profileSaved, this, [this](const QString& message)
    {
        refreshGameIdentity();
        ui->statusBar->showMessage(message, 5000);
    });
    connect(window, &ResourceProfileEditorWindow::activateResourcePackRequested,
        this, [this](
            const QString& resourcePackId,
            const QString& resourcePackEntryKey)
        {
            requestActiveResourcePackChange(
                resourcePackId,
                resourcePackEntryKey);
        });
    connect(window, &ResourceProfileEditorWindow::resourcePackIdentityChanged,
        this, [this](const QString& previousId, const QString& currentId,
                    const QString& resourcePackRoot)
        {
            const ProjectManager& projectManager = ProjectManager::instance();
            if (!projectManager.isProjectOpen())
            {
                if (EditorAssetPath::comparisonKey(activeAssetsPath()) ==
                    EditorAssetPath::comparisonKey(resourcePackRoot))
                {
                    requestActiveResourcePackChange(currentId);
                }
                return;
            }

            const ResourcePackSelection activeSelection =
                ResourcePackScanner::resolveActivePack(
                    projectManager.editableAssetsRoot(),
                    projectManager.activeResourcePackId(),
                    projectManager.activeResourcePackEntryKey());
            if (activeSelection.isReady() &&
                EditorAssetPath::comparisonKey(
                    activeSelection.activeRoot) ==
                    EditorAssetPath::comparisonKey(
                        resourcePackRoot))
            {
                requestActiveResourcePackChange(
                    currentId,
                    activeSelection.activeResourcePackEntryKey);
            }
            else if (projectManager.activeResourcePackEntryKey().isEmpty() &&
                     projectManager.activeResourcePackId().compare(
                         previousId, Qt::CaseInsensitive) == 0)
            {
                requestActiveResourcePackChange(currentId);
            }
        });

    const ProjectManager& projectManager = ProjectManager::instance();
    const QString collectionRoot = resourceCollectionRoot();
    if (!projectManager.isProjectOpen())
        window->showSettings(publishing);
    window->setProjectResourceContext(
        projectManager.isProjectOpen() ? projectManager.activeResourcePackId() : directorySelection.activeResourcePackId,
        !collectionRoot.isEmpty(),
        projectManager.isProjectOpen() ? projectManager.activeResourcePackEntryKey() : directorySelection.activeResourcePackEntryKey);
    if (!collectionRoot.isEmpty() && QDir(collectionRoot).exists())
    {
        window->setAssetsBasePath(collectionRoot);
    }

    auto* sub = createMdiSubWindow(window, window->windowTitle());
    window->show();
    sub->showMaximized();
    statusLabel->setText(window->windowTitle());
    if (exportNow) window->exportPackage();
}

void MainWindow::onCheckAssetReferences()
{
    const QString contentRoot = activeAssetsPath();
    if (contentRoot.isEmpty() || !QFileInfo(contentRoot).isDir())
    {
        QMessageBox::information(this, tr("错误资源引用检查"),
            tr("请先打开要检查的游戏或 MOD。"));
        return;
    }

    QProgressDialog progress(
        tr("正在检查资源引用…"), tr("取消"), 0, 0, this);
    progress.setObjectName(QStringLiteral("assetReferenceProgressDialog"));
    progress.setWindowTitle(tr("错误资源引用检查"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.show();
    QApplication::processEvents();

    const QString cancelledMessage = tr("资源引用检查已取消");
    if (progress.wasCanceled())
    {
        statusLabel->setText(cancelledMessage);
        return;
    }

    const ResourceContentRootResolution resolution =
        ResourcePackScanner::resolveContentRoots(contentRoot);
    if (!resolution.recoveryErrors.isEmpty())
    {
        progress.hide();
        QMessageBox::critical(this, tr("文件事务恢复失败"),
            tr("资源目录的保存事务恢复失败，无法检查资源引用。\n%1")
                .arg(resolution.recoveryErrors.join('\n')));
        return;
    }

    QElapsedTimer eventPumpTimer;
    eventPumpTimer.start();
    AssetReferenceScanReport report = AssetReferenceScanner::scan(
        contentRoot, resolution.roots,
        [&progress](int current, int total, const QString& currentFile)
        {
            progress.setRange(0, total);
            progress.setLabelText(tr("正在检查 %1\n%2 / %3")
                .arg(currentFile).arg(current).arg(total));
            progress.setValue(current);
        },
        [&progress, &eventPumpTimer]()
        {
            if (eventPumpTimer.elapsed() >= 16)
            {
                QApplication::processEvents();
                eventPumpTimer.restart();
            }
            return progress.wasCanceled();
        });
    progress.hide();

    if (report.cancelled || progress.wasCanceled())
    {
        statusLabel->setText(cancelledMessage);
        return;
    }

    for (const QString& id : resolution.missingDependencyIds)
        report.issues.append({{}, {}, 0, tr("内容依赖 ID 不可用：%1").arg(id)});
    for (const QString& path : resolution.missingPaths)
        report.issues.append({{}, {}, 0, tr("内容依赖路径不可用：%1").arg(path)});

    AssetReferenceDialog dialog(report, this);
    if (dialog.exec() == QDialog::Accepted && !dialog.selectedSourceFile().isEmpty())
    {
        if (!openFileByType(dialog.selectedSourceFile()))
        {
            QMessageBox::information(this, tr("错误资源引用检查"),
                tr("来源文件已定位，但当前编辑器没有可用的文件视图：\n%1")
                    .arg(dialog.selectedSourceFile()));
        }
        else if (dialog.selectedLineNumber() > 0)
        {
            const QString sourceKey =
                ProjectDocumentRegistry::documentPathKey(dialog.selectedSourceFile());
            for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
            {
                auto* scriptWindow =
                    qobject_cast<ScriptEditorWindow*>(subWindow->widget());
                if (scriptWindow &&
                    ProjectDocumentRegistry::documentPathKey(
                        scriptWindow->currentFilePath()) == sourceKey)
                {
                    scriptWindow->goToLine(dialog.selectedLineNumber());
                    break;
                }
            }
        }
    }
    statusLabel->setText(tr("资源引用检查完成"));
}

void MainWindow::onFindProjectScripts()
{
    const QString contentRoot = activeAssetsPath();
    if (contentRoot.isEmpty() || !QFileInfo(contentRoot).isDir())
    {
        QMessageBox::warning(this, tr("脚本搜索与替换"), tr("请先打开游戏或 MOD 目录。"));
        return;
    }

    QSet<QString> dirtyDocumentPaths;
    for (const ProjectDocumentState& document : documentRegistry.documents())
    {
        if (document.dirty)
            dirtyDocumentPaths.insert(document.filePath);
    }

    ScriptProjectSearchDialog dialog(
        contentRoot, dirtyDocumentPaths, this);
    dialog.exec();
    const ScriptProjectReplaceResult result = dialog.publishResult();
    if (result.success)
    {
        QSet<QString> replacedPathKeys;
        for (const QString& filePath : result.replacedFilePaths)
        {
            replacedPathKeys.insert(
                ProjectDocumentRegistry::documentPathKey(filePath));
        }
        QStringList reloadFailures;
        for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
        {
            auto* scriptWindow =
                qobject_cast<ScriptEditorWindow*>(subWindow->widget());
            if (!scriptWindow ||
                !replacedPathKeys.contains(
                    ProjectDocumentRegistry::documentPathKey(
                        scriptWindow->currentFilePath())))
            {
                continue;
            }
            if (!scriptWindow->reloadFromDiskIfClean())
                reloadFailures.append(scriptWindow->currentFilePath());
        }

        QString message = tr("已在 %1 个脚本中替换 %2 处。")
            .arg(result.replacedFiles).arg(result.replacements);
        if (!result.warningMessage.isEmpty())
            message += tr(" 警告：%1").arg(result.warningMessage);
        if (!reloadFailures.isEmpty())
        {
            message += tr(" %1 个已打开文档未能重新载入，请手动检查。")
                .arg(reloadFailures.size());
        }
        statusLabel->setText(message);
    }
}

void MainWindow::onSetAssetsPath()
{
    if (projectAssetMigrationInProgress)
        return;

    const QString currentPath = resourceCollectionRoot();

    QString path = QFileDialog::getExistingDirectory(
        this,
        tr("选择资源根目录（如 assets）或游戏文件夹（含 game_profile.ini）"),
        currentPath,
        QFileDialog::ShowDirsOnly |
            QFileDialog::DontResolveSymlinks);

    if (!path.isEmpty())
        requestAssetsPathChange(path);
}

void MainWindow::onSelectGame()
{
    if (!directorySelection.collectionRoot.isEmpty())
        manageGames(directorySelection.collectionRoot);
    else
        onSetAssetsPath();
}

bool MainWindow::deleteGame(const ResourcePackSelection& game)
{
    QString name = game.activePack.profile.name.trimmed();
    if (name.isEmpty())
        name = QFileInfo(game.activeRoot).fileName();

    QMessageBox confirmation(
        QMessageBox::Warning, tr("删除游戏或 MOD"),
        tr("将“%1”移入系统回收站？\n\n%2")
            .arg(name, QDir::toNativeSeparators(game.activeRoot)),
        QMessageBox::NoButton, this);
    confirmation.setTextFormat(Qt::PlainText);
    auto* remove = confirmation.addButton(tr("移入回收站"), QMessageBox::DestructiveRole);
    auto* cancel = confirmation.addButton(QMessageBox::Cancel);
    confirmation.setDefaultButton(cancel);
    confirmation.setEscapeButton(cancel);
    confirmation.exec();
    if (confirmation.clickedButton() != remove)
        return false;

    if (EditorAssetPath::comparisonKey(game.activeRoot) != EditorAssetPath::comparisonKey(activeAssetsPath()))
    {
        for (const auto& document : documentRegistry.documents())
        {
            if (EditorAssetPath::isInside(game.activeRoot, document.filePath))
            {
                QMessageBox::warning(this, tr("无法删除游戏或 MOD"),
                    tr("请先关闭该游戏的文件。\n%1").arg(QDir::toNativeSeparators(document.filePath)));
                return false;
            }
        }
        const QString error = trashGameDirectory(game);
        if (!error.isEmpty())
        {
            QMessageBox::warning(this, tr("无法删除游戏或 MOD"), error);
            return false;
        }
        auto settings = createSettings();
        auto directories = settings.value("recentGameDirectories").toStringList();
        directories.removeAll(game.activeRoot);
        EditorSettings::setValueIfChanged(settings, "recentGameDirectories", directories);
        EditorSettings::synchronize(settings);
        return true;
    }
    ResourcePackSelection remainingDirectory;
    remainingDirectory.collectionRoot = game.collectionRoot;
    return switchGameDirectory(remainingDirectory, &game);
}

void MainWindow::onFileAssociations()
{
    FileAssociationDialog dialog(
        this, &desktopFileAssociationManager,
        QCoreApplication::applicationFilePath());
    dialog.exec();
}

void MainWindow::repairDesktopFileAssociations()
{
#ifdef Q_OS_WIN
    const DesktopFileAssociationResult associationRepair =
        desktopFileAssociationManager.repairManagedAssociations(
            QCoreApplication::applicationFilePath());
    if (!associationRepair.success)
    {
        statusLabel->setText(tr("文件关联启动路径修复失败：%1")
                                 .arg(associationRepair.error));
    }
#endif
}

bool MainWindow::requestAssetsPathChange(const QString& path)
{
    if (projectAssetMigrationInProgress)
        return false;

    auto& projectManager = ProjectManager::instance();
    const bool projectOpen = projectManager.isProjectOpen();
    if (!projectOpen && !path.isEmpty())
    {
        auto directory = ResourcePackScanner::resolveActivePack(path, {});
        if (directory.status == ResourcePackSelectionStatus::SelectionRequired ||
            (directory.hasActivePack() && directory.activePack.profile.resourceOnly &&
                directory.collectionRoot != directory.activeRoot))
            return manageGames(directory.collectionRoot);
        if (directory.isReady())
        {
            resolveDirectoryForPack(directory);
            if (!directory.hasActivePack())
            {
                QDir folder(path);
                const auto entries = folder.entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
                if (std::all_of(entries.cbegin(), entries.cend(), [](const QString& entry)
                    { return entry.startsWith(".") || entry == "resources.ini" || entry == "common" || entry == "engine"; }))
                    directory.activeRoot.clear();
            }
            return recoverFileTransactions(directory.activeRoot) && switchGameDirectory(directory);
        }
    }
    ResourcePackSelection selection;
    if (!resolveProjectResourceContext(path,
            projectOpen ? projectManager.activeResourcePackId() : QString(),
            projectOpen ? projectManager.activeResourcePackEntryKey() : QString(),
            true, selection))
    {
        return false;
    }
    if (!projectOpen)
        resolveDirectoryForPack(selection);

    if (!recoverFileTransactions(selection.activeRoot))
        return false;
    if (!projectOpen)
        return switchGameDirectory(selection);

    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(
            selection.activeRoot,
            selection.collectionRoot,
            prepared))
    {
        return false;
    }
    if (!persistAssetsPathSetting(path))
    {
        // The graph is the last resolve participant and may have released
        // its derived root context. Restore analysis against the unchanged
        // project/resource selection when the settings commit fails.
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        return false;
    }
    commitAssetsPathChange(prepared);
    projectManager.setEditableAssetsRoot(path);
    projectManager.setActiveResourcePackId(selection.activeResourcePackId);
    projectManager.setActiveResourcePackEntryKey(selection.activeResourcePackEntryKey);
    updateResourceProfileEditors();
    refreshProjectWorkspace();
    statusLabel->setText(path.isEmpty()
        ? tr("资源目录已清除")
        : tr("已打开 %1").arg(selection.activeRoot));
    return true;
}

bool MainWindow::requestActiveResourcePackChange(
    const QString& resourcePackId,
    const QString& resourcePackEntryKey)
{
    if (projectAssetMigrationInProgress)
        return false;

    auto& projectManager = ProjectManager::instance();
    const bool projectOpen = projectManager.isProjectOpen();
    ResourcePackSelection selection;
    if (!resolveProjectResourceContext(resourceCollectionRoot(),
            resourcePackId,
            resourcePackEntryKey,
            false,
            selection) ||
        !selection.hasActivePack())
    {
        return false;
    }
    if (!recoverFileTransactions(selection.activeRoot))
        return false;
    if (!projectOpen)
        return switchGameDirectory(selection);

    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(selection.activeRoot,
            selection.collectionRoot, prepared))
    {
        return false;
    }

    commitAssetsPathChange(prepared);
    projectManager.setActiveResourcePackId(selection.activeResourcePackId);
    projectManager.setActiveResourcePackEntryKey(selection.activeResourcePackEntryKey);
    updateResourceProfileEditors();
    refreshProjectWorkspace();
    statusLabel->setText(tr("当前游戏或 MOD：%1")
        .arg(selection.activePack.profile.name));
    return true;
}

QString MainWindow::trashGameDirectory(const ResourcePackSelection& game) const
{
    const QFileInfo collection(game.collectionRoot);
    const QFileInfo target(game.activeRoot);
    const QString physicalTarget = target.canonicalFilePath();
    if (physicalTarget.isEmpty() || !target.isDir() || !collection.isDir() ||
        target.isSymLink() || target.isJunction() ||
        EditorAssetPath::logicalComparisonKey(target.absolutePath()) !=
            EditorAssetPath::logicalComparisonKey(collection.absoluteFilePath()) ||
        EditorAssetPath::comparisonKey(QFileInfo(physicalTarget).absolutePath()) !=
            EditorAssetPath::comparisonKey(collection.canonicalFilePath()))
    {
        return tr("只能删除资源目录下的实际游戏子目录。");
    }
    if (projectAssetMigrationInProgress || desktopRunCoordinator->isActive())
        return tr("试玩或资源转换仍在进行，请稍后再删除。");
    if (ProjectManager::instance().isProjectOpen() ||
        (directorySelection.activeRoot == game.activeRoot &&
         (directorySelection.collectionRoot != game.collectionRoot ||
          directorySelection.activeResourcePackEntryKey != game.activeResourcePackEntryKey)))
    {
        return tr("当前游戏已切换，请重新选择后再删除。");
    }
    for (const auto* batch : findChildren<BatchConvertWindow*>())
    {
        if (batch->isConversionInProgress())
            return tr("资源转换尚未结束，请稍后再删除。");
    }

    QStringList recoveryErrors;
    const auto lock = DurableFileTransaction::acquireRecoveredReadLock(game.collectionRoot, recoveryErrors);
    if (!lock)
        return tr("无法读取当前资源目录。\n%1").arg(recoveryErrors.join('\n'));

    const auto result = RuntimeResource::loadResourceCatalogSnapshot(
        std::filesystem::u8path(game.collectionRoot.toUtf8().constData()));
    if (!result.succeeded())
        return tr("无法读取当前资源目录。\n%1").arg(QString::fromStdString(result.message));

    const auto& catalog = result.snapshot;
    if (!catalog.commonResourceRoot.empty())
    {
        const QString commonRoot = QString::fromStdString(catalog.commonResourceRoot.u8string());
        if (EditorAssetPath::isLexicallyInside(game.activeRoot, commonRoot) ||
            EditorAssetPath::isLexicallyInside(physicalTarget, QFileInfo(commonRoot).canonicalFilePath()))
            return tr("该目录包含多个游戏共用的资源，无法删除。");
    }

    bool foundTarget = false;
    QStringList dependents;
    const QString gameId = game.activeResourcePackId;
    for (const auto& entry : catalog.entries)
    {
        const QString root = QString::fromStdString(entry.root.u8string());
        if (EditorAssetPath::logicalComparisonKey(root) ==
            EditorAssetPath::logicalComparisonKey(game.activeRoot))
        {
            foundTarget = !entry.manifest.resourceOnly &&
                QString::fromStdString(entry.manifest.id).compare(gameId, Qt::CaseInsensitive) == 0 &&
                QString::fromStdString(entry.stableKey) == game.activeResourcePackEntryKey;
            continue;
        }
        const auto dependencies = entry.manifest.getDependencyIds();
        const bool referencesGame = std::any_of(dependencies.cbegin(), dependencies.cend(),
            [&gameId](const std::string& id)
            {
                return QString::fromStdString(id).compare(gameId, Qt::CaseInsensitive) == 0;
            });
        if (referencesGame ||
            QString::fromStdString(entry.manifest.uiBaseId).compare(gameId, Qt::CaseInsensitive) == 0 ||
            EditorAssetPath::isLexicallyInside(physicalTarget, QFileInfo(root).canonicalFilePath()))
        {
            const QString dependent = QString::fromStdString(entry.manifest.name);
            dependents.append(dependent.isEmpty() ? QFileInfo(root).fileName() : dependent);
        }
    }
    if (!foundTarget)
        return tr("选中的游戏资源已改变，请重新选择后再试。");
    if (!dependents.isEmpty())
        return tr("以下游戏或 MOD 仍引用该资源，无法删除。\n%1").arg(dependents.join('\n'));

    if (!QFile::moveToTrash(game.activeRoot))
        return tr("无法将目录移入系统回收站。\n%1").arg(QDir::toNativeSeparators(game.activeRoot));
    return {};
}

bool MainWindow::switchGameDirectory(
    const ResourcePackSelection& selection,
    const ResourcePackSelection* gameToTrash)
{
    const bool changedDirectory =
        EditorAssetPath::comparisonKey(directorySelection.activeRoot) !=
        EditorAssetPath::comparisonKey(selection.activeRoot);
    // Keep participants alive until all close decisions have been committed or cancelled.
    if (changedDirectory) deferredDependencyReload.emplace();
    const auto finishReload = qScopeGuard([this]() { finishDependencyReload(); });
    QList<PreparedEditorClose> closingEditors;
    if (changedDirectory && !directorySelection.activeRoot.isEmpty() &&
        !prepareEditorCloseTransaction(closingEditors, selection.hasActivePack()))
        return false;

    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(selection.activeRoot, selection.collectionRoot, prepared, closingEditors))
        return false;
    if (!persistGameDirectory(selection))
    {
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        return false;
    }
    if (gameToTrash)
    {
        const QString error = trashGameDirectory(*gameToTrash);
        if (!error.isEmpty())
        {
            persistGameDirectory(directorySelection);
            if (storyGraphWindow)
            {
                refreshStoryGraphAnalysis(false);
                synchronizeStoryGraphRuntimeTraceSession();
            }
            QMessageBox::warning(this, tr("无法删除游戏或 MOD"), error);
            return false;
        }
    }
    if (changedDirectory)
        rememberDirectoryDocuments();
    commitAssetsPathChange(prepared);
    commitEditorCloseTransaction(closingEditors);
    for (const PreparedEditorClose& item : closingEditors)
        if (item.subWindow && item.subWindow->close() && item.subWindow)
            ui->mdiArea->removeSubWindow(item.subWindow);

    deferredDependencyReload.reset();
    directorySelection = selection;
    recentFiles = createSettings().value(recentFilesSettingsKey()).toStringList();
    updateWindowTitle();
    if (!selection.activeRoot.isEmpty())
        projectExplorerDock->show();
    if (selection.hasActivePack() || gameToTrash)
    {
        auto settings = createSettings();
        auto directories = settings.value("recentGameDirectories").toStringList();
        if (gameToTrash)
        {
            directories.removeAll(gameToTrash->activeRoot);
        }
        else
        {
            directories.removeAll(selection.activeRoot);
            directories.prepend(selection.activeRoot);
        }
        while (directories.size() > maxRecentFiles)
            directories.removeLast();
        EditorSettings::setValueIfChanged(settings, "recentGameDirectories", directories);
        EditorSettings::synchronize(settings);
    }
    updateResourceProfileEditors();
    refreshProjectWorkspace();
    if (changedDirectory)
        restoreProjectDocumentSession();
    if (gameToTrash)
        statusLabel->setText(tr("已移入系统回收站 %1").arg(gameToTrash->activeRoot));
    else
        statusLabel->setText(selection.collectionRoot.isEmpty()
            ? tr("已关闭资源目录") : tr("已打开 %1").arg(selection.activeRoot.isEmpty()
                ? selection.collectionRoot : selection.activeRoot));
    return true;
}

bool MainWindow::recoverFileTransactions(const QString& assetsPath)
{
    if (assetsPath.isEmpty() || !QFileInfo(assetsPath).isDir())
        return true;

    QStringList errors;
    if (DurableFileTransaction::recoverPending(assetsPath, errors))
        return true;

    QMessageBox::critical(this, tr("文件事务恢复失败"),
        tr("资源目录中存在未能安全恢复的保存事务。为避免覆盖可恢复数据，"
           "编辑器不会切换到该资源目录：\n%1")
            .arg(errors.join("\n")));
    return false;
}

bool MainWindow::resolveProjectResourceContext(
    const QString& collectionRoot,
    const QString& requestedResourcePackId,
    const QString& requestedResourcePackEntryKey,
    bool allowUserSelection,
    ResourcePackSelection& selection)
{
    selection = ResourcePackScanner::resolveActivePack(
        collectionRoot,
        requestedResourcePackId,
        requestedResourcePackEntryKey);
    if (selection.isReady())
        return true;

    if (selection.status == ResourcePackSelectionStatus::InvalidAssetsRoot)
    {
        QMessageBox::warning(this, tr("资源目录无效"),
            tr("找不到资源目录，或无法打开。\n%1").arg(collectionRoot));
        return false;
    }
    if (selection.status == ResourcePackSelectionStatus::RecoveryFailed)
    {
        QMessageBox::critical(
            this,
            tr("文件事务恢复失败"),
            tr("资源目录中存在未能安全恢复的保存事务。为避免覆盖可恢复数据，"
               "仍使用原资源目录：\n%1")
                .arg(selection.recoveryErrors.join('\n')));
        return false;
    }
    if (selection.status ==
        ResourcePackSelectionStatus::ResourceIdConflict)
    {
        QMessageBox::warning(
            this,
            tr("资源 ID 冲突"),
            tr("资源根目录下有重复的游戏 ID。请先修改其中一个游戏的 ID，"
               "再打开游戏。"));
        return false;
    }
    if (!allowUserSelection)
    {
        QMessageBox::warning(this, tr("找不到游戏"),
            tr("无法找到 ID 为“%1”的游戏。")
                .arg(requestedResourcePackId));
        return false;
    }

    if (selection.status == ResourcePackSelectionStatus::ActivePackNotFound)
    {
        QMessageBox::information(this, tr("重新选择游戏"),
            tr("当前资源目录中已找不到“%1”，请重新选择游戏。")
                .arg(requestedResourcePackId));
    }

    QStringList labels;
    int currentIndex = 0;
    for (const ResourcePackInfo& pack : selection.availablePacks)
    {
        if (EditorAssetPath::logicalComparisonKey(collectionRoot) ==
                EditorAssetPath::logicalComparisonKey(directorySelection.collectionRoot) &&
            pack.stableEntryKey == directorySelection.activeResourcePackEntryKey)
            currentIndex = labels.size();
        const QString name = pack.profile.name.trimmed().isEmpty()
            ? QFileInfo(pack.rootPath).fileName() : pack.profile.name.trimmed();
        labels.append(tr("%1 — %2 [%3]")
            .arg(name, pack.profile.id, QDir(collectionRoot)
                .relativeFilePath(pack.rootPath)));
    }
    if (labels.isEmpty())
        return false;

    bool accepted = false;
    const QString chosenLabel = QInputDialog::getItem(this,
        tr("选择游戏或 MOD"),
        tr("选择你要编辑的游戏或 MOD"),
        labels, currentIndex, false, &accepted);
    if (!accepted)
        return false;

    const int chosenIndex = labels.indexOf(chosenLabel);
    if (chosenIndex < 0 || chosenIndex >= selection.availablePacks.size())
        return false;
    const ResourcePackInfo& chosenPack =
        selection.availablePacks[chosenIndex];
    return resolveProjectResourceContext(
        collectionRoot,
        chosenPack.profile.id,
        chosenPack.stableEntryKey,
        false,
        selection);
}

bool MainWindow::validateProjectResourceConfiguration(
    const QString& projectFilePath,
    const ProjectResourceConfiguration& resourceConfiguration,
    ProjectResourceConfiguration& resolvedConfiguration,
    ResourcePackSelection& selection)
{
    const QDir projectDirectory(
        QFileInfo(projectFilePath).absolutePath());
    auto resolvePath = [&projectDirectory](const QString& path)
    {
        const QString trimmedPath = path.trimmed();
        if (trimmedPath.isEmpty())
            return QString();
        const QString portablePath =
            QDir::fromNativeSeparators(trimmedPath);
        return EditorAssetPath::normalizedAbsolutePath(
            QDir::isAbsolutePath(portablePath)
                ? portablePath
                : projectDirectory.filePath(portablePath));
    };

    resolvedConfiguration = resourceConfiguration;
    resolvedConfiguration.sourceAssetsRoot =
        resolvePath(resourceConfiguration.sourceAssetsRoot);
    resolvedConfiguration.editableAssetsRoot =
        resolvePath(resourceConfiguration.editableAssetsRoot);
    resolvedConfiguration.activeResourcePackId =
        resourceConfiguration.activeResourcePackId.trimmed();
    resolvedConfiguration.activeResourcePackEntryKey =
        resourceConfiguration.activeResourcePackEntryKey.trimmed();

    if (!resolvedConfiguration.sourceAssetsRoot.isEmpty())
    {
        const QFileInfo sourceInfo(
            resolvedConfiguration.sourceAssetsRoot);
        if (!sourceInfo.isDir() || !sourceInfo.isReadable())
        {
            QMessageBox::warning(this, tr("资源目录设置无效"),
                tr("原始资源目录不存在或不可读取：\n%1")
                    .arg(resolvedConfiguration.sourceAssetsRoot));
            return false;
        }
    }

    const QFileInfo editableInfo(
        resolvedConfiguration.editableAssetsRoot);
    if (resolvedConfiguration.editableAssetsRoot.isEmpty() ||
        !editableInfo.isDir() || !editableInfo.isReadable())
    {
        QMessageBox::warning(this, tr("资源目录设置无效"),
            tr("可编辑资源根不存在或不可读取：\n%1")
                .arg(resolvedConfiguration.editableAssetsRoot));
        return false;
    }

    if (!resolvedConfiguration.sourceAssetsRoot.isEmpty() &&
        EditorAssetPath::comparisonKey(
            resolvedConfiguration.sourceAssetsRoot) ==
        EditorAssetPath::comparisonKey(
            resolvedConfiguration.editableAssetsRoot))
    {
        QMessageBox::warning(this, tr("资源目录设置无效"),
            tr("原始资源根与可编辑资源根必须分离，不能选择同一目录。"));
        return false;
    }

    return resolveProjectResourceContext(
        resolvedConfiguration.editableAssetsRoot,
        resolvedConfiguration.activeResourcePackId,
        resolvedConfiguration.activeResourcePackEntryKey,
        false,
        selection);
}

void MainWindow::updateResourceProfileEditors()
{
    const ProjectManager& projectManager = ProjectManager::instance();
    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        auto* resourceProfileEditor =
            qobject_cast<ResourceProfileEditorWindow*>(subWindow->widget());
        if (resourceProfileEditor)
        {
            resourceProfileEditor->setProjectResourceContext(
                projectManager.isProjectOpen() ? projectManager.activeResourcePackId() : directorySelection.activeResourcePackId,
                !resourceCollectionRoot().isEmpty(),
                projectManager.isProjectOpen() ? projectManager.activeResourcePackEntryKey() : directorySelection.activeResourcePackEntryKey);
        }
    }
}

bool MainWindow::prepareAssetsPathChange(
    const QString& activeContentRoot,
    const QString& resourceCollectionRoot,
    QList<PreparedAssetsPathSwitch>& prepared,
    const QList<PreparedEditorClose>& closingEditors)
{
    prepared.clear();
    QList<AssetsPathSwitchParticipant*> participants;
    AssetsPathSwitchParticipant* deferredStoryGraph =
        nullptr;
    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        if (std::any_of(closingEditors.cbegin(), closingEditors.cend(),
                [subWindow](const PreparedEditorClose& item) { return item.subWindow == subWindow; }))
            continue;
        auto* participant =
            dynamic_cast<AssetsPathSwitchParticipant*>(
                subWindow->widget());
        if (!participant)
            continue;
        if (storyGraphWindow &&
            participant == storyGraphWindow.data())
        {
            deferredStoryGraph = participant;
            continue;
        }
        participants.append(participant);
    }
    // The graph owns only derived state and logical resource-root paths. Resolve it last so
    // a failure in an authoring participant cannot leave a cancelled graph
    // after the overall resource switch was abandoned.
    if (deferredStoryGraph)
        participants.append(deferredStoryGraph);

    for (AssetsPathSwitchParticipant* participant :
         participants)
    {
        const QString targetPath = participant->assetsPathScope() ==
                AssetsPathSwitchParticipant::PathScope::ResourceCollectionRoot
            ? resourceCollectionRoot : activeContentRoot;
        const QString originalPath = participant->currentAssetsPath();
        const auto decision = participant->prepareAssetsPathSwitch(targetPath);
        if (decision == AssetsPathSwitchParticipant::Decision::Cancelled ||
            participant->currentAssetsPath() != originalPath)
        {
            return false;
        }
        prepared.append({participant, decision, originalPath, targetPath});
    }

    for (const PreparedAssetsPathSwitch& item : prepared)
    {
        if (item.participant->currentAssetsPath() != item.originalPath)
            return false;
        if (!item.participant->resolveAssetsPathSwitch(item.decision))
            return false;
    }

    return true;
}

bool MainWindow::persistGameDirectory(const ResourcePackSelection& selection)
{
    return persistAssetsPathSetting(selection.collectionRoot, {
        {QStringLiteral("collectionRoot"), selection.collectionRoot},
        {QStringLiteral("activeRoot"), selection.activeRoot},
        {QStringLiteral("gameId"), selection.activeResourcePackId},
        {QStringLiteral("entryKey"), selection.activeResourcePackEntryKey}});
}

bool MainWindow::persistAssetsPathSetting(const QString& path, const QVariantMap& gameSelection)
{
    QSettings settings = createSettings();
    const bool hadPreviousPath = settings.contains("assetsPath");
    const QVariant previousPath = settings.value("assetsPath");
    const QVariant previousGame = settings.value("gameDirectorySelection");
    EditorSettings::setValueIfChanged(settings, "assetsPath", path);
    if (!gameSelection.isEmpty())
        EditorSettings::setValueIfChanged(settings, "gameDirectorySelection", gameSelection);
    if (!EditorSettings::synchronize(settings).succeeded())
    {
        if (hadPreviousPath)
            EditorSettings::setValueIfChanged(settings, "assetsPath", previousPath);
        else
            settings.remove("assetsPath");
        if (!gameSelection.isEmpty())
        {
            if (previousGame.isValid())
                EditorSettings::setValueIfChanged(settings, "gameDirectorySelection", previousGame);
            else
                settings.remove("gameDirectorySelection");
        }
        EditorSettings::synchronize(settings);
        QMessageBox::warning(this, tr("设置失败"),
            tr("无法保存资源目录设置，所有编辑器仍使用原目录。"));
        return false;
    }
    return true;
}

void MainWindow::commitAssetsPathChange(
    const QList<PreparedAssetsPathSwitch>& prepared)
{
    for (const PreparedAssetsPathSwitch& item : prepared)
    {
        Q_ASSERT(item.participant->currentAssetsPath() == item.originalPath);
        item.participant->commitAssetsPathSwitch(item.targetPath);
    }
}

void MainWindow::onOpenAboutDialog()
{
    AboutDialog dialog(this);
    dialog.exec();
}

QAction* MainWindow::activeDocumentEditAction(
    bool undo) const
{
    QMdiSubWindow* activeSubWindow =
        ui->mdiArea->activeSubWindow();
    QWidget* documentWidget =
        activeSubWindow
        ? activeSubWindow->widget()
        : nullptr;
    if (!documentWidget)
        return nullptr;

    const QString commandName =
        undo
        ? QStringLiteral("undo")
        : QStringLiteral("redo");
    const QKeySequence::StandardKey standardKey =
        undo
        ? QKeySequence::Undo
        : QKeySequence::Redo;
    const QList<QKeySequence> standardBindings =
        QKeySequence::keyBindings(standardKey);
    const QKeySequence legacyBinding(
        undo
        ? QStringLiteral("Ctrl+Z")
        : QStringLiteral("Ctrl+Y"));

    QAction* disabledCandidate = nullptr;
    const QList<QAction*> actions =
        documentWidget->findChildren<QAction*>();
    for (QAction* action : actions)
    {
        bool matches =
            action->objectName().contains(
                commandName,
                Qt::CaseInsensitive);
        if (!matches)
        {
            const QList<QKeySequence> shortcuts =
                action->shortcuts();
            for (const QKeySequence& shortcut : shortcuts)
            {
                if (shortcut == legacyBinding ||
                    standardBindings.contains(shortcut))
                {
                    matches = true;
                    break;
                }
            }
        }
        if (!matches)
            continue;
        if (action->isEnabled())
            return action;
        if (!disabledCandidate)
            disabledCandidate = action;
    }
    return disabledCandidate;
}

QUndoStack* MainWindow::activeDocumentUndoStack() const
{
    QMdiSubWindow* activeSubWindow =
        ui->mdiArea->activeSubWindow();
    QWidget* documentWidget =
        activeSubWindow
        ? activeSubWindow->widget()
        : nullptr;
    return documentWidget
        ? documentWidget->findChild<QUndoStack*>()
        : nullptr;
}

QWidget* MainWindow::activeDocumentFocusTarget() const
{
    QMdiSubWindow* activeSubWindow =
        ui->mdiArea->activeSubWindow();
    QWidget* documentWidget =
        activeSubWindow
        ? activeSubWindow->widget()
        : nullptr;
    if (!documentWidget)
        return nullptr;

    QWidget* currentFocusWidget =
        QApplication::focusWidget();
    if (currentFocusWidget &&
        (currentFocusWidget == documentWidget ||
         documentWidget->isAncestorOf(currentFocusWidget)))
    {
        return currentFocusWidget;
    }
    if (lastDocumentFocusWidget &&
        (lastDocumentFocusWidget == documentWidget ||
         documentWidget->isAncestorOf(
             lastDocumentFocusWidget)))
    {
        return lastDocumentFocusWidget;
    }
    return nullptr;
}

bool MainWindow::canExecuteActiveDocumentEditCommand(
    bool undo) const
{
    if (QUndoStack* undoStack = activeDocumentUndoStack())
    {
        return undo
            ? undoStack->canUndo()
            : undoStack->canRedo();
    }
    if (QAction* action = activeDocumentEditAction(undo))
    {
        if (action->isEnabled())
            return true;
    }

    QWidget* target = activeDocumentFocusTarget();
    if (auto* lineEdit = qobject_cast<QLineEdit*>(target))
    {
        return undo
            ? lineEdit->isUndoAvailable()
            : lineEdit->isRedoAvailable();
    }
    if (auto* plainTextEdit =
            qobject_cast<QPlainTextEdit*>(target))
    {
        return undo
            ? plainTextEdit->document()->isUndoAvailable()
            : plainTextEdit->document()->isRedoAvailable();
    }
    if (auto* textEdit = qobject_cast<QTextEdit*>(target))
    {
        return undo
            ? textEdit->document()->isUndoAvailable()
            : textEdit->document()->isRedoAvailable();
    }
    return false;
}

void MainWindow::executeActiveDocumentEditCommand(
    bool undo)
{
    if (QUndoStack* undoStack = activeDocumentUndoStack())
    {
        if (undo)
            undoStack->undo();
        else
            undoStack->redo();
        updateEditActionStates();
        return;
    }
    if (QAction* action = activeDocumentEditAction(undo))
    {
        if (action->isEnabled())
        {
            action->trigger();
            updateEditActionStates();
            return;
        }
    }

    QWidget* target = activeDocumentFocusTarget();
    if (auto* lineEdit = qobject_cast<QLineEdit*>(target))
    {
        if (undo)
            lineEdit->undo();
        else
            lineEdit->redo();
    }
    else if (auto* plainTextEdit =
                 qobject_cast<QPlainTextEdit*>(target))
    {
        if (undo)
            plainTextEdit->undo();
        else
            plainTextEdit->redo();
    }
    else if (auto* textEdit =
                 qobject_cast<QTextEdit*>(target))
    {
        if (undo)
            textEdit->undo();
        else
            textEdit->redo();
    }
    updateEditActionStates();
}

void MainWindow::updateSaveActionStates()
{
    bool canSave = false;
    bool canSaveAs = false;
    bool pending = false;
    const auto* active = ui->mdiArea->activeSubWindow();
    for (auto* sub : ui->mdiArea->subWindowList())
    {
        auto* editor = sub->widget();
        if (!editor) continue;
        const bool current = sub == active;
        if (auto* script = qobject_cast<ScriptEditorWindow*>(editor))
        {
            pending |= script->hasUnsavedChanges();
            if (current)
            {
                canSave = !script->isEmptyEditor();
                canSaveAs = canSave && !script->isSingleFileEditing();
            }
        }
        else if (auto* map = qobject_cast<MapEditorWindow*>(editor))
        {
            pending |= map->hasPendingChanges();
            if (current) canSave = canSaveAs = map->getMapEditor().isLoaded();
        }
        else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(editor))
        {
            pending |= npc->hasPendingChanges();
            if (current) canSave = canSaveAs = npc->hasCurrentDocument();
        }
        else if (auto* image = qobject_cast<ImageEditorWindow*>(editor))
        {
            pending |= image->hasPendingChanges();
            if (current) canSave = canSaveAs = !image->isEmptyEditor();
        }
        else if (auto* profile = qobject_cast<ResourceProfileEditorWindow*>(editor))
        {
            pending |= profile->hasPendingChanges();
            if (current) canSave = canSaveAs = !profile->currentPackRoot().isEmpty();
        }
        else if (auto* menu = qobject_cast<MenuEditorWindow*>(editor))
        {
            pending |= menu->hasPendingChanges();
            if (current) canSave = menu->canEditPage();
        }
        else
        {
            // These editors already include pending form input in their local Save action.
            QAction* save = nullptr;
            if (qobject_cast<MagicEditorWindow*>(editor)) save = editor->findChild<QAction*>("magicSaveAction");
            else if (qobject_cast<GoodsShopEditorWindow*>(editor)) save = editor->findChild<QAction*>("goodsShopSaveAction");
            else if (qobject_cast<DialogueEditorWindow*>(editor)) save = editor->findChild<QAction*>("dialogueSaveAction");
            if (save && save->isEnabled())
            {
                pending = true;
                if (current) canSave = true;
            }
        }
    }
    if (auto* save = findChild<QAction*>("saveCurrentContentAction"))
        save->setEnabled(!projectAssetMigrationInProgress && canSave);
    ui->saveAsAction->setEnabled(!projectAssetMigrationInProgress && canSaveAs);
    ui->saveAllAction->setEnabled(!projectAssetMigrationInProgress && pending);
}

void MainWindow::updateEditActionStates()
{
    ui->undoAction->setEnabled(
        canExecuteActiveDocumentEditCommand(true));
    ui->redoAction->setEnabled(
        canExecuteActiveDocumentEditCommand(false));
}

void MainWindow::connectDocumentEditCommandState(
    QWidget* widget)
{
    const QList<QAction*> actions =
        widget->findChildren<QAction*>();
    for (QAction* action : actions)
    {
        connect(action, &QAction::changed,
            this, &MainWindow::updateEditActionStates);
    }

    const QList<QUndoStack*> undoStacks =
        widget->findChildren<QUndoStack*>();
    for (QUndoStack* undoStack : undoStacks)
    {
        connect(undoStack, &QUndoStack::canUndoChanged,
            this, &MainWindow::updateEditActionStates);
        connect(undoStack, &QUndoStack::canRedoChanged,
            this, &MainWindow::updateEditActionStates);
    }

    const QList<QLineEdit*> lineEdits =
        widget->findChildren<QLineEdit*>();
    for (QLineEdit* lineEdit : lineEdits)
    {
        connect(lineEdit, &QLineEdit::textChanged,
            this, &MainWindow::updateEditActionStates);
    }

    const QList<QPlainTextEdit*> plainTextEdits =
        widget->findChildren<QPlainTextEdit*>();
    for (QPlainTextEdit* textEdit : plainTextEdits)
    {
        connect(textEdit->document(), &QTextDocument::undoAvailable,
            this, &MainWindow::updateEditActionStates);
        connect(textEdit->document(), &QTextDocument::redoAvailable,
            this, &MainWindow::updateEditActionStates);
    }

    const QList<QTextEdit*> textEdits =
        widget->findChildren<QTextEdit*>();
    for (QTextEdit* textEdit : textEdits)
    {
        connect(textEdit->document(), &QTextDocument::undoAvailable,
            this, &MainWindow::updateEditActionStates);
        connect(textEdit->document(), &QTextDocument::redoAvailable,
            this, &MainWindow::updateEditActionStates);
    }
}

void MainWindow::onUndoCurrentDocument()
{
    executeActiveDocumentEditCommand(true);
}

void MainWindow::onRedoCurrentDocument()
{
    executeActiveDocumentEditCommand(false);
}

void MainWindow::onSubWindowActivated(QMdiSubWindow* window)
{
    if (window)
    {
        statusLabel->setText(window->windowTitle());
        QWidget* documentWidget = window->widget();
        if (!restoringProjectDocumentSession) rememberCatalogSelection(documentWidget);
        if (!lastDocumentFocusWidget ||
            (lastDocumentFocusWidget != documentWidget &&
             !documentWidget->isAncestorOf(
                 lastDocumentFocusWidget)))
        {
            lastDocumentFocusWidget.clear();
        }
    }
    else
    {
        statusLabel->setText(tr("就绪 - 拖放文件到此处可直接打开"));
        lastDocumentFocusWidget.clear();
    }
    refreshPlaytestTargetPresentation();
    updateDesktopRunActionStates();
    updateEditActionStates();
    updateProjectDocumentSession();
}

void MainWindow::onCloseCurrentWindow()
{
    auto activeWindow = ui->mdiArea->activeSubWindow();
    if (activeWindow)
    {
        activeWindow->close();
    }
}

void MainWindow::onOpenRecentFile()
{
    auto action = qobject_cast<QAction*>(sender());
    if (action)
    {
        QString fileName = action->data().toString();
        if (fileName.isEmpty() || !recentFiles.contains(fileName))
            return;
        if (!ProjectManager::instance().isProjectOpen() && directorySelection.hasActivePack() &&
            ContentAuthoring::owningGameRoot(fileName).isEmpty() &&
            !EditorAssetPath::isLexicallyInside(directorySelection.activeRoot, fileName))
        {
            const auto context = MenuPageContext::resolve(directorySelection.activeRoot);
            const auto roots = context.allReadRoots();
            if (std::none_of(roots.cbegin(), roots.cend(), [&](const QString& root)
                { return EditorAssetPath::isLexicallyInside(root, fileName); }))
            {
                if (QMessageBox::question(this, tr("打开外部文件"),
                    tr("此文件不属于当前游戏。仍要打开吗？\n%1").arg(QDir::toNativeSeparators(fileName)),
                    QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
                    return;
            }
        }
        openFileByType(fileName);
    }
}

void MainWindow::onClearRecentFiles()
{
    recentFiles.clear();
    QSettings settings = createSettings();
    EditorSettings::setValueIfChanged(settings, recentFilesSettingsKey(), recentFiles);
    EditorSettings::synchronize(settings);
    updateRecentFileActions();
    updateWorkspaceHome();
    if (ProjectManager::instance().isProjectOpen())
    {
        ProjectManager::instance().clearRecentFiles();
    }
}

void MainWindow::onDarkTheme()
{
    ThemeManager::instance().setTheme(ThemeManager::Theme::Dark);
}

void MainWindow::onLightTheme()
{
    ThemeManager::instance().setTheme(ThemeManager::Theme::Light);
}

void MainWindow::onThemeChanged(ThemeManager::Theme theme)
{
    desktopRunAction->setIcon(playtestIcon(false, theme));
    desktopRunStopAction->setIcon(playtestIcon(true, theme));
    ui->darkThemeAction->setChecked(theme == ThemeManager::Theme::Dark);
    ui->lightThemeAction->setChecked(theme == ThemeManager::Theme::Light);

    if (ProjectManager::instance().isProjectOpen())
    {
        QString themeName = (theme == ThemeManager::Theme::Dark) ? "dark" : "light";
        ProjectManager::instance().setTheme(themeName);
    }

    // QMdiArea caches its background brush instead of following later
    // application-palette changes. Refresh it explicitly so the light theme
    // does not retain the dark workspace background.
    ui->mdiArea->setBackground(
        QBrush(QApplication::palette().color(QPalette::Dark)));
    ui->mdiArea->update();
    const auto subWindows = ui->mdiArea->subWindowList();
    for (auto* subWindow : subWindows)
    {
        subWindow->setPalette(QApplication::palette());
        subWindow->update();
        if (subWindow->widget())
        {
            subWindow->widget()->setPalette(QApplication::palette());
            subWindow->widget()->update();
        }
    }
}

bool MainWindow::createProject(const QString& filePath)
{
    if (projectAssetMigrationInProgress ||
        filePath.isEmpty())
        return false;

    return createProjectInternal(filePath,
        ProjectResourceConfiguration(), nullptr);
}

bool MainWindow::createProject(
    const QString& filePath,
    const ProjectResourceConfiguration& resourceConfiguration)
{
    if (projectAssetMigrationInProgress ||
        filePath.isEmpty())
        return false;

    ProjectResourceConfiguration resolvedConfiguration;
    ResourcePackSelection selection;
    if (!validateProjectResourceConfiguration(filePath,
            resourceConfiguration, resolvedConfiguration, selection))
    {
        return false;
    }

    resolvedConfiguration.activeResourcePackId =
        selection.activeResourcePackId;
    resolvedConfiguration.activeResourcePackEntryKey =
        selection.activeResourcePackEntryKey;
    return createProjectInternal(
        filePath, resolvedConfiguration, &selection);
}

bool MainWindow::createProjectInternal(
    const QString& filePath,
    const ProjectResourceConfiguration& resourceConfiguration,
    const ResourcePackSelection* selection)
{
    if (projectAssetMigrationInProgress)
        return false;

    const QString activeContentRoot = selection
        ? selection->activeRoot : QString();
    const QString collectionRoot = selection
        ? resourceConfiguration.editableAssetsRoot : QString();

    if (!recoverFileTransactions(activeContentRoot))
        return false;

    updateProjectDocumentSession();
    auto& projectManager = ProjectManager::instance();
    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(
            activeContentRoot, collectionRoot, prepared))
        return false;

    const QString previousSettingsPath = createSettings().value("assetsPath").toString();
    if (!persistAssetsPathSetting(collectionRoot))
    {
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        return false;
    }

    if (projectManager.newProject(filePath, resourceConfiguration))
    {
        commitAssetsPathChange(prepared);
        updateResourceProfileEditors();
        applyProjectSettings(false);
        QSettings settings = createSettings();
        EditorSettings::setValueIfChanged(settings, "lastProject", filePath);
        EditorSettings::synchronize(settings);
        statusLabel->setText(tr("已创建配置文件 %1").arg(filePath));
        return true;
    }
    else
    {
        persistAssetsPathSetting(previousSettingsPath);
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        QMessageBox::warning(this, tr("创建失败"),
            tr("无法创建配置文件 %1").arg(filePath));
        return false;
    }
}

void MainWindow::onProjectRuntimeConfiguration()
{
    if (projectAssetMigrationInProgress)
        return;

    ProjectManager& projectManager = ProjectManager::instance();
    const QString root = activeAssetsPath();
    if (root.isEmpty())
    {
        QMessageBox::information(this, tr("试玩设置"), tr("请先打开游戏或 MOD 目录。"));
        return;
    }

    ProjectRuntimeConfigurationDialog dialog(
        playtestConfiguration(), root, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    ProjectRuntimeConfigurationValidationResult validationResult;
    bool saved = false;
    if (projectManager.isProjectOpen())
        saved = projectManager.saveRuntimeConfiguration(dialog.configuration(), &validationResult);
    else
    {
        auto configuration = dialog.configuration();
        bool repaired = false;
        if (normalizeProjectRuntimeConfiguration(configuration, repaired, &validationResult))
        {
            const QJsonDocument json(QJsonObject{
                {QStringLiteral("runtimeConfiguration"), projectRuntimeConfigurationToJson(configuration)}});
            auto settings = createSettings();
            const QString key = directorySettingsKey() + "/playtest";
            const QVariant previous = settings.value(key);
            EditorSettings::setValueIfChanged(settings, key, json.toJson(QJsonDocument::Compact));
            saved = EditorSettings::synchronize(settings).succeeded();
            if (!saved)
            {
                if (previous.isValid())
                    settings.setValue(key, previous);
                else
                    settings.remove(key);
            }
        }
    }
    if (!saved)
    {
        if (validationResult.isValid())
        {
            QMessageBox::warning(
                this,
                tr("保存试玩设置失败"),
                tr("无法写入试玩设置，请检查保存位置是否可写。"));
        }
        else
        {
            const QString sceneDescription =
                validationResult.sceneIndex >= 0
                ? tr("场景 %1").arg(validationResult.sceneIndex + 1)
                : tr("试玩设置");
            QMessageBox::warning(
                this,
                tr("试玩设置无效"),
                tr("%1 的字段“%2”未通过校验。")
                    .arg(sceneDescription, validationResult.fieldName));
        }
        return;
    }

    refreshDesktopRunProjectContext();
    statusLabel->setText(tr("试玩设置已保存"));
}

bool MainWindow::applyProjectResourceConfiguration(
    const ProjectResourceConfiguration& resourceConfiguration)
{
    if (projectAssetMigrationInProgress)
        return false;

    auto& projectManager = ProjectManager::instance();
    if (!projectManager.isProjectOpen())
        return false;

    ProjectResourceConfiguration resolvedConfiguration;
    ResourcePackSelection selection;
    if (!validateProjectResourceConfiguration(
            projectManager.projectFilePath(), resourceConfiguration,
            resolvedConfiguration, selection) ||
        !recoverFileTransactions(selection.activeRoot))
    {
        return false;
    }
    resolvedConfiguration.activeResourcePackId =
        selection.activeResourcePackId;
    resolvedConfiguration.activeResourcePackEntryKey =
        selection.activeResourcePackEntryKey;

    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(selection.activeRoot,
            resolvedConfiguration.editableAssetsRoot, prepared))
    {
        return false;
    }

    const QString previousSettingsPath =
        createSettings().value("assetsPath").toString();
    if (!persistAssetsPathSetting(
            resolvedConfiguration.editableAssetsRoot))
    {
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        return false;
    }

    if (!projectManager.saveResourceConfiguration(resolvedConfiguration))
    {
        persistAssetsPathSetting(previousSettingsPath);
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        QMessageBox::warning(this, tr("保存失败"),
            tr("无法保存资源目录设置，所有编辑器仍使用原目录。"));
        return false;
    }

    commitAssetsPathChange(prepared);
    updateResourceProfileEditors();
    refreshProjectWorkspace();
    statusLabel->setText(tr("资源目录设置已保存"));
    return true;
}

bool MainWindow::openProject(const QString& filePath)
{
    if (projectAssetMigrationInProgress ||
        filePath.isEmpty())
        return false;

    updateProjectDocumentSession();
    auto& projectManager = ProjectManager::instance();
    QString candidateAssetsPath;
    QString candidateResourcePackId;
    QString candidateResourcePackEntryKey;
    const bool reopeningCurrentProject =
        projectManager.isProjectOpen() &&
        EditorAssetPath::comparisonKey(
            projectManager.projectFilePath()) ==
        EditorAssetPath::comparisonKey(filePath);
    if (reopeningCurrentProject)
    {
        candidateAssetsPath =
            projectManager.editableAssetsRoot();
        candidateResourcePackId =
            projectManager.activeResourcePackId();
        candidateResourcePackEntryKey =
            projectManager.activeResourcePackEntryKey();
    }
    else if (!projectManager.readProjectResourceConfiguration(
                 filePath,
                 candidateAssetsPath,
                 candidateResourcePackId,
                 &candidateResourcePackEntryKey))
    {
        QMessageBox::warning(this, tr("打开失败"),
            tr("无法打开配置文件 %1").arg(filePath));
        return false;
    }

    ResourcePackSelection selection;
    if (!resolveProjectResourceContext(candidateAssetsPath,
            candidateResourcePackId,
            candidateResourcePackEntryKey,
            true,
            selection) ||
        !recoverFileTransactions(selection.activeRoot))
    {
        return false;
    }

    QList<PreparedAssetsPathSwitch> prepared;
    if (!prepareAssetsPathChange(selection.activeRoot,
            candidateAssetsPath, prepared))
        return false;

    const QString previousSettingsPath = createSettings().value("assetsPath").toString();
    if (!persistAssetsPathSetting(candidateAssetsPath))
    {
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        return false;
    }

    if (projectManager.openProject(
            filePath,
            candidateAssetsPath,
            candidateResourcePackId,
            candidateResourcePackEntryKey))
    {
        commitAssetsPathChange(prepared);
        projectManager.setActiveResourcePackId(
            selection.activeResourcePackId);
        projectManager.setActiveResourcePackEntryKey(
            selection.activeResourcePackEntryKey);
        updateResourceProfileEditors();
        applyProjectSettings(false);
        QSettings settings = createSettings();
        EditorSettings::setValueIfChanged(settings, "lastProject", filePath);
        EditorSettings::synchronize(settings);
        if (lastProjectDocumentRestoreFailureCount == 0)
        {
            ui->statusBar->clearMessage();
            statusLabel->setText(tr("已打开配置文件 %1").arg(filePath));
        }
        return true;
    }
    else
    {
        persistAssetsPathSetting(previousSettingsPath);
        if (storyGraphWindow)
        {
            refreshStoryGraphAnalysis(false);
            synchronizeStoryGraphRuntimeTraceSession();
        }
        QMessageBox::warning(this, tr("打开失败"),
            tr("无法打开配置文件 %1").arg(filePath));
        return false;
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    bool stopDesktopRunOnAcceptedClose = false;
    if (desktopRunCoordinator &&
        desktopRunCoordinator->isActive())
    {
        const DesktopRunSessionCoordinatorState state =
            desktopRunCoordinator->state();
        const bool canRequestStop =
            state ==
                DesktopRunSessionCoordinatorState::Preparing ||
            state ==
                DesktopRunSessionCoordinatorState::Starting ||
            state ==
                DesktopRunSessionCoordinatorState::Running;
        const bool processIsStopping =
            state ==
                DesktopRunSessionCoordinatorState::Stopping;
        if ((canRequestStop || processIsStopping) &&
            QMessageBox::question(
                this,
                tr("试玩尚未结束"),
                canRequestStop
                ? tr("试玩仍在进行。是否停止试玩并关闭编辑器？")
                : tr("试玩正在停止。是否直接关闭编辑器？"),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No) != QMessageBox::Yes)
        {
            event->ignore();
            return;
        }

        if (canRequestStop)
            stopDesktopRunOnAcceptedClose = true;
    }

    deferredDependencyReload.emplace();
    const auto finishReload = qScopeGuard([this]() { finishDependencyReload(); });
    QList<PreparedEditorClose> preparedEditors;
    if (!prepareEditorCloseTransaction(preparedEditors))
    {
        event->ignore();
        return;
    }

    auto& pm = ProjectManager::instance();
    bool abandonProjectAfterSaveFailure = false;
    if (pm.isProjectOpen())
    {
        pm.setEditableAssetsRoot(resourceCollectionRoot());
        pm.setTheme(ThemeManager::instance().currentThemeName());
        captureProjectWindowPlacement();
        pm.setDocumentSession(captureProjectDocumentSession());
        if (!pm.saveProject())
        {
            if (QMessageBox::warning(this, tr("保存失败"),
                    tr("无法保存配置文件。仍要关闭并放弃未保存的设置吗？"),
                    QMessageBox::Yes | QMessageBox::No) == QMessageBox::No)
            {
                event->ignore();
                return;
            }
            abandonProjectAfterSaveFailure = true;
        }
    }
    else
        rememberDirectoryDocuments();

    closingApplication = true;
    commitEditorCloseTransaction(preparedEditors);

    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        if (subWindow->property("jxqyDocumentClosed").toBool()) continue;
        if (!subWindow->close())
        {
            closingApplication = false;
            event->ignore();
            return;
        }
    }

    deferredDependencyReload.reset();
    if (pm.isProjectOpen() && !abandonProjectAfterSaveFailure)
    {
        pm.closeProject();
    }
    closingApplication = false;

    QSettings settings = createSettings();
    EditorSettings::setValueIfChanged(settings, "windowGeometry", saveGeometry());
    EditorSettings::setValueIfChanged(settings, "windowState", saveState());
    EditorSettings::synchronize(settings);

    if (stopDesktopRunOnAcceptedClose)
        desktopRunCoordinator->requestStop();

    event->accept();
}

bool MainWindow::prepareEditorCloseTransaction(
    QList<PreparedEditorClose>& prepared, bool keepResourceProfileEditors)
{
    prepared.clear();
    for (QMdiSubWindow* subWindow : ui->mdiArea->subWindowList())
    {
        if (subWindow->property("jxqyDocumentClosed").toBool()) continue;
        if (keepResourceProfileEditors && qobject_cast<ResourceProfileEditorWindow*>(subWindow->widget()))
            continue;
        auto* participant =
            dynamic_cast<CloseTransactionParticipant*>(subWindow->widget());
        if (!participant)
            continue;

        ClosePlan plan = participant->prepareCloseTransaction();
        if (plan.isCancelled())
            return false;
        prepared.append({participant, plan, subWindow});
    }

    for (const PreparedEditorClose& item : prepared)
    {
        if (!item.participant->resolveCloseTransaction(item.plan))
            return false;
    }
    return true;
}

void MainWindow::commitEditorCloseTransaction(
    const QList<PreparedEditorClose>& prepared)
{
    for (const PreparedEditorClose& item : prepared)
        item.participant->commitCloseTransaction(item.plan);
}

bool MainWindow::applyProjectSettings(bool applyAssetsPath)
{
    auto& pm = ProjectManager::instance();
    if (!pm.isProjectOpen())
        return false;

    restoringProjectDocumentSession = true;
    if (applyAssetsPath)
    {
        const QString projectAssetsPath = pm.editableAssetsRoot();
        if (!requestAssetsPathChange(projectAssetsPath))
        {
            restoringProjectDocumentSession = false;
            return false;
        }
    }

    recentFiles = pm.recentFiles();
    updateRecentFileActions();

    if (!pm.theme().isEmpty())
    {
        ThemeManager::Theme theme = (pm.theme() == "light") ? ThemeManager::Theme::Light : ThemeManager::Theme::Dark;
        ThemeManager::instance().setTheme(theme);
    }

    if (!pm.windowState().isEmpty())
    {
        restoreState(pm.windowState());
    }
    QTimer::singleShot(
        0,
        this,
        &MainWindow::compactDesktopRunDock);

    applyProjectWindowPlacement();

    updateWindowTitle();
    refreshProjectWorkspace();
    restoringProjectDocumentSession = false;
    lastProjectDocumentRestoreFailureCount =
        restoreProjectDocumentSession();
    return true;
}

void MainWindow::captureProjectWindowPlacement()
{
    auto& projectManager = ProjectManager::instance();
    QRect normalWindowGeometry = geometry();
    WindowDisplayMode mode = WindowDisplayMode::Normal;
    if (isFullScreen())
    {
        mode = WindowDisplayMode::FullScreen;
        if (normalGeometry().isValid())
            normalWindowGeometry = normalGeometry();
    }
    else if (isMaximized())
    {
        mode = WindowDisplayMode::Maximized;
        if (normalGeometry().isValid())
            normalWindowGeometry = normalGeometry();
    }
    projectManager.setWindowPlacement(normalWindowGeometry, mode, saveState());
}

void MainWindow::applyProjectWindowPlacement()
{
    auto& projectManager = ProjectManager::instance();
    if (!projectManager.hasWindowPlacement())
        return;

    QList<QRect> availableScreenGeometries;
    QScreen* primaryScreen = QGuiApplication::primaryScreen();
    if (primaryScreen)
        availableScreenGeometries.append(primaryScreen->availableGeometry());
    for (QScreen* screen : QGuiApplication::screens())
    {
        if (screen && screen != primaryScreen)
            availableScreenGeometries.append(screen->availableGeometry());
    }

    const QRect fallbackGeometry = geometry();
    const QSize safeMinimumSize = minimumSize().expandedTo(QSize(640, 480));
    const QRect safeGeometry = WindowPlacementPolicy::sanitizeNormalGeometry(
        projectManager.windowGeometry(), availableScreenGeometries,
        safeMinimumSize, fallbackGeometry);

    setWindowState(Qt::WindowNoState);
    if (safeGeometry.isValid())
        setGeometry(safeGeometry);

    switch (projectManager.windowMode())
    {
    case WindowDisplayMode::Maximized:
        setWindowState(Qt::WindowMaximized);
        break;
    case WindowDisplayMode::FullScreen:
        setWindowState(Qt::WindowFullScreen);
        break;
    case WindowDisplayMode::Normal:
    default:
        break;
    }

    projectManager.setWindowPlacement(safeGeometry, projectManager.windowMode());
}

QString MainWindow::activeAssetsPath() const
{
    const ProjectManager& projectManager = ProjectManager::instance();
    if (projectManager.isProjectOpen())
    {
        const ResourcePackSelection selection =
            ResourcePackScanner::resolveActivePack(
                projectManager.editableAssetsRoot(),
                projectManager.activeResourcePackId(),
                projectManager.activeResourcePackEntryKey());
        return selection.isReady() ? selection.activeRoot : QString();
    }
    return directorySelection.activeRoot;
}

QString MainWindow::resourceCollectionRoot() const
{
    const ProjectManager& projectManager = ProjectManager::instance();
    if (projectManager.isProjectOpen())
        return projectManager.editableAssetsRoot();
    return directorySelection.collectionRoot;
}

void MainWindow::resolveDirectoryForPack(ResourcePackSelection& selection) const
{
    if (!selection.hasActivePack() || selection.collectionRoot != selection.activeRoot)
        return;

    const auto context = ResourcePackScanner::resolveContentRoots(selection.activeRoot);
    for (const auto& pack : context.availablePacks)
    {
        if (EditorAssetPath::comparisonKey(pack.rootPath) !=
            EditorAssetPath::comparisonKey(selection.activeRoot))
            continue;
        selection.collectionRoot = context.collectionRoot;
        selection.availablePacks = context.availablePacks;
        selection.activeResourcePackEntryKey = pack.stableEntryKey;
        break;
    }
}

void MainWindow::updateWindowTitle()
{
    auto& pm = ProjectManager::instance();
    if (pm.isProjectOpen())
    {
        QString projectName = QFileInfo(pm.projectFilePath()).fileName();
        setWindowTitle(tr("UPEdit-JXQY - %1").arg(projectName));
    }
    else
    {
        const QString name = gameName();
        setWindowTitle(name.isEmpty() ? tr("UPEdit-JXQY") : tr("UPEdit-JXQY - %1").arg(name));
    }
    updateDesktopRunActionStates();
}
