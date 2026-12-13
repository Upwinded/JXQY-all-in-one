#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "GoodsShopEditorWindow.h"
#include "DialogueEditorWindow.h"
#include "MagicEditorWindow.h"
#include "MapEditorWindow.h"
#include "ImageEditorWindow.h"
#include "MenuEditorWindow.h"
#include "ResourceProfileEditorWindow.h"
#include "NpcDataEditorWindow.h"
#include "ScriptEditorWindow.h"
#include "ProjectExplorerWidget.h"
#include "FilePickerHelper.h"
#include "../core/AuthoringMutationGate.h"
#include "../core/MenuPageContext.h"
#include "../core/EditorAssetPath.h"
#include "../core/EditorSettings.h"
#include "../core/GameProfile.h"
#include "../core/DurableFileTransaction.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QSet>
#include <QRegularExpression>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>

QList<ProjectDocumentState> MainWindow::editorDocuments(QWidget* editor)
{
    if (auto* script = qobject_cast<ScriptEditorWindow*>(editor))
        return {{script->currentFilePath(), script->projectDocumentType(), script->hasUnsavedChanges()}};
    if (auto* map = qobject_cast<MapEditorWindow*>(editor)) return map->currentProjectDocuments();
    if (auto* npc = qobject_cast<NpcDataEditorWindow*>(editor)) return npc->currentProjectDocuments();
    if (auto* image = qobject_cast<ImageEditorWindow*>(editor)) return image->currentProjectDocuments();
    if (auto* menu = qobject_cast<MenuEditorWindow*>(editor)) return menu->currentProjectDocuments();
    if (auto* magic = qobject_cast<MagicEditorWindow*>(editor)) return magic->currentProjectDocuments();
    if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(editor)) return goods->currentProjectDocuments();
    if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(editor)) return dialogue->currentProjectDocuments();
    return {};
}

void MainWindow::handleResourceAction(const QString& action, const QString& source, const QString& relative)
{
    if (projectAssetMigrationInProgress) return;
    if (action == "settings")
    {
        onOpenResourceProfileEditor();
        auto* page = ui->mdiArea->activeSubWindow();
        if (auto* settings = page ? qobject_cast<ResourceProfileEditorWindow*>(page->widget()) : nullptr)
            settings->showInterfaceSettings();
        return;
    }
    const QString root = activeAssetsPath();
    QString target;
    const auto first = relative.section('/', 0, 0).toLower();
    if (root.isEmpty() || first == "game_profile.ini" || first == "save" || first.startsWith('.') ||
        !EditorAssetPath::resolveInside(root, relative, target) || !QFileInfo(source).isFile())
        return;
    const auto owningRoot = ContentAuthoring::owningGameRoot(target);
    if (!owningRoot.isEmpty() && EditorAssetPath::logicalComparisonKey(owningRoot) !=
        EditorAssetPath::logicalComparisonKey(root)) return;
    const auto context = MenuPageContext::resolve(root);
    const QString inherited = context.inheritedSource(relative);
    const bool copy = action == "copy";
    const bool restore = action == "restore";
    const bool rename = action == "rename";
    const bool remove = action == "delete";
    const auto fail = [this](const QString& message)
    {
        QMessageBox::warning(this, tr("资源操作失败"), message);
    };
    const bool localOnly = rename || remove;
    if (!context.recoveryErrors.isEmpty() || (!restore && context.readable(relative) != source) ||
        (copy && (source != inherited || QFileInfo::exists(target))) ||
        (!copy && source != target) || (restore && inherited.isEmpty()) ||
        (localOnly && !inherited.isEmpty()) || (!restore && !copy && !localOnly))
    {
        fail(tr("资源来源已变化，请刷新列表后重试。"));
        return;
    }
    if ((rename || remove) && (MagicEditorWindow::isMagicFilePath(target) ||
        GoodsShopEditorWindow::isSupportedFilePath(target) ||
        (relative.startsWith("script/", Qt::CaseInsensitive) && !DialogueEditorWindow::isDialogueFilePath(target) &&
            (target.endsWith(".lua", Qt::CaseInsensitive) || target.endsWith(".txt", Qt::CaseInsensitive)))))
    {
        // Use the editor's reference checks and rewrites for typed content.
        if (!openFileByType(target)) return;
        auto* page = ui->mdiArea->activeSubWindow();
        const QString prefix = MagicEditorWindow::isMagicFilePath(target) ? "magic" : "content";
        auto* command = page ? page->findChild<QAction*>(prefix + (rename ? "RenameAction" : "DeleteAction")) : nullptr;
        if (command && command->isEnabled()) command->trigger();
        return;
    }
    QString destination;
    if (rename)
    {
        const auto name = QInputDialog::getText(this, tr("重命名文件"), tr("新文件名（请同步检查引用）"),
            QLineEdit::Normal, QFileInfo(target).fileName()).trimmed();
        if (name.isEmpty() || name == QFileInfo(target).fileName()) return;
        destination = QFileInfo(target).dir().filePath(name);
        const QString next = QDir(root).relativeFilePath(destination);
        if (name.contains(QRegularExpression(R"([/\\:])")) || name.startsWith('.') ||
            name.compare("game_profile.ini", Qt::CaseInsensitive) == 0 ||
            !EditorAssetPath::isInside(root, destination) || !context.readable(next).isEmpty() ||
            documentRegistry.contains(destination))
        {
            fail(tr("文件名无效或资源已存在。"));
            return;
        }
    }
    const QString targetKey = ProjectDocumentRegistry::documentPathKey(target);
    const auto owner = documentWindows.value(targetKey);
    const bool wasOpen = owner != nullptr;
    const bool trash = restore || remove;
    bool discardChanges = false;
    if (trash)
    {
        const QString message = restore
            ? tr("将本地副本移入回收站，之后使用以下依赖文件。\n\n本地文件：%1\n依赖文件：%2")
                .arg(QDir::toNativeSeparators(target), QDir::toNativeSeparators(inherited))
            : tr("将本地文件移入回收站？引用此文件的内容可能无法加载。\n%1").arg(QDir::toNativeSeparators(target));
        bool dirty = false;
        if (owner)
        {
            const auto documents = editorDocuments(owner->widget());
            for (const auto& document : documents)
            {
                if (!document.dirty) continue;
                if (ProjectDocumentRegistry::documentPathKey(
                        ContentAuthoring::projectPath(root, document.filePath)) != targetKey)
                {
                    fail(tr("同一编辑页还有其他文件未保存，请先处理这些修改。"));
                    return;
                }
                dirty = true;
            }
            if (auto* map = qobject_cast<MapEditorWindow*>(owner->widget());
                map && map->hasPendingChanges() && !dirty)
            {
                fail(tr("请先处理当前地图的未保存修改。"));
                return;
            }
        }
        const auto title = restore ? tr("恢复使用依赖资源") : tr("删除本地文件");
        if (dirty)
        {
            QMessageBox prompt(QMessageBox::Warning, title,
                tr("此文件有未保存的修改。继续将放弃这些修改。\n\n%1").arg(message),
                QMessageBox::Cancel, this);
            prompt.setTextFormat(Qt::PlainText);
            prompt.setObjectName("discardResourceChangesDialog");
            auto* discard = prompt.addButton(restore ? tr("放弃修改并恢复依赖") : tr("放弃修改并删除"),
                QMessageBox::DestructiveRole);
            prompt.setDefaultButton(QMessageBox::Cancel);
            prompt.exec();
            if (prompt.clickedButton() != discard) return;
            discardChanges = true;
        }
        else if (QMessageBox::question(this, title, message,
                     QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
    }
    if (!trash && owner && !owner->close()) return;
    auto* participant = owner ? dynamic_cast<CloseTransactionParticipant*>(owner->widget()) : nullptr;
    const auto fresh = MenuPageContext::resolve(root);
    QString error;
    if (activeAssetsPath() != root || (trash && (documentWindows.value(targetKey) != owner ||
        (wasOpen && !participant))) ||
        (!restore && fresh.readable(relative) != source) ||
        !QFileInfo(source).isFile() || (rename && !fresh.readable(QDir(root).relativeFilePath(destination)).isEmpty()) ||
        !fresh.recoveryErrors.isEmpty() || fresh.inheritedSource(relative) != inherited ||
        !EditorAssetPath::isInside(root, target))
        error = tr("资源已变化，请刷新后重试。");
    else if (copy)
    {
        FilePickerHelper::EntityResourceSelection selection;
        selection.sourceFilePath = source;
        selection.localRootPath = root;
        selection.localOverridePath = target;
        for (const auto& provider : fresh.rootsFor(relative))
            if (QDir(provider).filePath(relative) == source) selection.sourceRootPath = provider;
        FilePickerHelper::copyEntityResourceToLocalOverride(selection, false, error);
    }
    else
    {
        auto lease = AuthoringMutationGate::instance().acquireMutationLeaseForPath(target);
        if (!lease || (rename ? !QFile::rename(target, destination) : !QFile::moveToTrash(target)))
            error = tr("无法操作文件，请检查保存位置。\n%1").arg(QDir::toNativeSeparators(target));
    }
    if (trash && !error.isEmpty())
    {
        fail(error);
        projectExplorerWidget->revealFile(target);
        return;
    }
    if (trash && owner)
    {
        // Keep the page and its undo history until moving the file succeeds.
        if (discardChanges)
            participant->commitDiscardedClose();
        // A closed MDI page stays in subWindowList until deferred deletion.
        // Never include the discarded buffer in an immediate Save All or exit.
        if (owner->close() && owner)
            ui->mdiArea->removeSubWindow(owner);
    }
    if (!error.isEmpty()) fail(error);
    const QString result = error.isEmpty() && rename ? destination : target;
    if (error.isEmpty() && (remove || rename))
    {
        recentFiles.removeAll(target);
        if (rename) addRecentFile(destination);
        else
        {
            auto settings = EditorSettings::create();
            EditorSettings::setValueIfChanged(settings, recentFilesSettingsKey(), recentFiles);
            EditorSettings::synchronize(settings);
            updateRecentFileActions();
        }
    }
    projectExplorerWidget->revealFile(result);
    if (wasOpen && (!remove || !error.isEmpty())) openFileByType(result);
}

void MainWindow::rememberCatalogSelection(QWidget* editor)
{
    auto* magic = qobject_cast<MagicEditorWindow*>(editor);
    auto* goods = qobject_cast<GoodsShopEditorWindow*>(editor);
    if (!magic && !goods) return;
    const QString path = magic ? magic->currentFilePath() : goods->currentFilePath();
    const QString root = activeAssetsPath();
    if (path.isEmpty() || root.isEmpty() || !EditorAssetPath::isLexicallyInside(root, path)) return;
    auto settings = EditorSettings::create();
    EditorSettings::setValueIfChanged(settings, directorySettingsKey() + (magic ? "/lastMagic" : "/lastGoodsShop"),
        QDir(root).relativeFilePath(path));
}

QString MainWindow::lastCatalogPath(bool magic) const
{
    const QString root = activeAssetsPath();
    const QString relative = EditorSettings::create().value(
        directorySettingsKey() + (magic ? "/lastMagic" : "/lastGoodsShop")).toString();
    QString target;
    if (relative.isEmpty() || !EditorAssetPath::resolveLogicalResourcePath(root, relative, target) ||
        !(magic ? MagicEditorWindow::isMagicFilePath(target) : GoodsShopEditorWindow::isSupportedFilePath(target)) ||
        ContentAuthoring::resolve(root, relative).isEmpty())
        return {};
    return target;
}

void MainWindow::onOpenMagicEditor()
{
    const QString root = activeAssetsPath();
    if (root.isEmpty() || !QFileInfo(root).isDir())
    {
        QMessageBox::information(this, tr("武功编辑器"), tr("请先选择游戏或 MOD。"));
        return;
    }
    const auto windows = ui->mdiArea->subWindowList(QMdiArea::ActivationHistoryOrder);
    for (auto it = windows.crbegin(); it != windows.crend(); ++it)
    {
        if (qobject_cast<MagicEditorWindow*>((*it)->widget()))
        {
            ui->mdiArea->setActiveSubWindow(*it);
            return;
        }
    }
    auto* window = new MagicEditorWindow(this);
    window->setAssetsBasePath(root);
    auto* subWindow = createMdiSubWindow(window, tr("武功编辑器"));
    configureMagicDocumentWindow(window, subWindow);
    const auto previous = lastCatalogPath(true);
    if (!previous.isEmpty()) window->openFile(previous);
    window->show();
}

void MainWindow::onOpenGoodsShopEditor()
{
    const QString root = activeAssetsPath();
    if (root.isEmpty() || !QFileInfo(root).isDir())
    {
        QMessageBox::information(this, tr("物品与商店"), tr("请先选择游戏或 MOD。"));
        return;
    }
    const auto windows = ui->mdiArea->subWindowList(QMdiArea::ActivationHistoryOrder);
    for (auto it = windows.crbegin(); it != windows.crend(); ++it)
    {
        if (qobject_cast<GoodsShopEditorWindow*>((*it)->widget()))
        {
            ui->mdiArea->setActiveSubWindow(*it);
            return;
        }
    }
    auto* window = new GoodsShopEditorWindow(this);
    window->setAssetsBasePath(root);
    auto* subWindow = createMdiSubWindow(window, tr("物品与商店"));
    configureGoodsShopDocumentWindow(window, subWindow);
    const auto previous = lastCatalogPath(false);
    if (!previous.isEmpty()) window->openFile(previous);
    window->show();
}

void MainWindow::configureContentAuthoring(GoodsShopEditorWindow* owner)
{
    owner->setDocumentSnapshotsProvider([this]() { return desktopRunDocumentSnapshots(); });
    owner->setFileMutationPreflight([this, owner](const QStringList& paths, QString& error)
    {
        return prepareContentFileMutation(owner->currentFilePath(), paths, error);
    });
    connect(owner, &GoodsShopEditorWindow::filesChanged, this, [this, owner](const QStringList& paths)
    {
        refreshContentFileDocuments(owner, paths);
    });
    connect(owner, &GoodsShopEditorWindow::openReferenceRequested, this, &MainWindow::openContentReference);
    connect(owner, &GoodsShopEditorWindow::usageScriptRequested, this, [this, owner](const QString& source)
    {
        auto* window = new ScriptEditorWindow(this);
        auto* subWindow = createMdiSubWindow(window, tr("物品与商店脚本"));
        configureScriptDocumentWindow(window, subWindow);
        window->setSuggestedSavePath(QDir(activeAssetsPath()).filePath(
            "script/use-" + QFileInfo(owner->currentFilePath()).completeBaseName() + ".lua"));
        window->insertScriptCall(source);
        window->show();
    });
}

void MainWindow::onOpenDialogueEditor()
{
    openMapDialogue(false);
}

void MainWindow::openMapDialogue(bool chooseMap)
{
    const QString root = activeAssetsPath();
    if (root.isEmpty() || !QFileInfo(root).isDir())
    {
        QMessageBox::information(this, tr("地图对话"), tr("请先选择游戏或 MOD。"));
        return;
    }
    QString preferred;
    if (auto* active = ui->mdiArea->activeSubWindow())
    {
        if (auto* map = qobject_cast<MapEditorWindow*>(active->widget()))
        {
            const QString path = map->currentMapPath();
            if (EditorAssetPath::isLexicallyInside(root, path))
                preferred = QFileInfo(path).completeBaseName();
        }
        else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(active->widget()))
            preferred = QFileInfo(npc->currentPlaytestMap()).completeBaseName();
        else if (auto* script = qobject_cast<ScriptEditorWindow*>(active->widget()))
        {
            const auto name = ContentAuthoring::referenceName(ContentKind::Script, root, script->currentFilePath());
            if (name.startsWith("map/", Qt::CaseInsensitive)) preferred = name.section('/', 1, 1);
        }
        else if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(active->widget()))
        {
            if (!chooseMap) return;
            preferred = QFileInfo(dialogue->currentFilePath()).dir().dirName();
        }
    }
    const auto maps = ContentAuthoring::mapNames(root);
    if (maps.isEmpty())
    {
        QMessageBox::information(this, tr("地图对话"), tr("当前游戏还没有地图，请先创建或导入地图。"));
        return;
    }
    if (!maps.contains(preferred, Qt::CaseInsensitive))
    {
        const auto configuration = playtestConfiguration();
        for (const auto& scene : configuration.scenes)
            if (scene.id == configuration.defaultSceneId)
                preferred = QFileInfo(QDir::fromNativeSeparators(scene.mapPath)).completeBaseName();
    }
    QString map;
    for (const auto& name : maps)
        if (name.compare(preferred, Qt::CaseInsensitive) == 0) map = name;
    if (chooseMap || map.isEmpty())
    {
        bool accepted = false;
        map = QInputDialog::getItem(this, tr("地图对话"), tr("选择对话所属地图"), maps,
            qMax(0, maps.indexOf(map)), false, &accepted);
        if (!accepted) return;
    }
    const QString relative = "script/map/" + map + "/talk.txt";
    const QString target = QDir(root).filePath(relative);
    openDialogueFile(target, {}, {}, 0, 0, true);
}

void MainWindow::configureContentAuthoring(DialogueEditorWindow* owner)
{
    owner->setDocumentSnapshotsProvider([this]() { return desktopRunDocumentSnapshots(); });
    owner->setFileMutationPreflight([this, owner](const QStringList& paths, QString& error)
    {
        return prepareContentFileMutation(owner->currentFilePath(), paths, error);
    });
    connect(owner, &DialogueEditorWindow::filesChanged, this, [this, owner](const QStringList& paths)
    {
        refreshContentFileDocuments(owner, paths);
    });
    connect(owner, &DialogueEditorWindow::openReferenceRequested, this, &MainWindow::openContentReference);
    connect(owner, &DialogueEditorWindow::usageScriptRequested, this, [this, owner](const QString& source)
    {
        auto* window = new ScriptEditorWindow(this);
        auto* subWindow = createMdiSubWindow(window, tr("对话调用脚本"));
        configureScriptDocumentWindow(window, subWindow);
        QString stem = owner->currentSectionName().normalized(QString::NormalizationForm_C);
        stem.replace(QRegularExpression("[^\\p{L}\\p{N}_-]+"), "_");
        if (stem.isEmpty()) stem = "dialogue";
        window->setSuggestedSavePath(QFileInfo(owner->currentFilePath()).dir().filePath("use-" + stem.left(60) + ".lua"));
        window->insertScriptCall(source);
        window->show();
    });
}

void MainWindow::configureContentAuthoring(MagicEditorWindow* owner)
{
    owner->setDocumentSnapshotsProvider([this]() { return desktopRunDocumentSnapshots(); });
    owner->setFileMutationPreflight([this, owner](const QStringList& paths, QString& error)
    {
        return prepareContentFileMutation(owner->currentFilePath(), paths, error);
    });
    connect(owner, &MagicEditorWindow::filesChanged, this, [this, owner](const QStringList& paths)
    {
        refreshContentFileDocuments(owner, paths);
    });
    connect(owner, &MagicEditorWindow::openReferenceRequested, this, [this](const QString& path, int line)
    {
        openContentReference(path, line);
    });
    connect(owner, &MagicEditorWindow::learningScriptRequested, this, [this, owner](const QString& source)
    {
        auto* window = new ScriptEditorWindow(this);
        auto* subWindow = createMdiSubWindow(window, tr("武功学习脚本"));
        configureScriptDocumentWindow(window, subWindow);
        window->setSuggestedSavePath(QDir(activeAssetsPath()).filePath(
            "script/learn-" + QFileInfo(owner->currentFilePath()).completeBaseName() + ".lua"));
        window->insertScriptCall(source);
        window->show();
    });
}

bool MainWindow::confirmPendingEdits(const QString& exportRoot, QWidget* excluded)
{
    const bool exporting = !exportRoot.isEmpty();
    if (exporting && EditorAssetPath::comparisonKey(exportRoot) != EditorAssetPath::comparisonKey(activeAssetsPath()))
    {
        QMessageBox::information(this, tr("发布资源"), tr("请先切换到要发布的游戏或 MOD。"));
        return false;
    }

    QStringList names;
    QList<std::function<bool()>> saves;
    for (auto* subWindow : ui->mdiArea->subWindowList())
    {
        QWidget* document = subWindow->widget();
        if (document == excluded || subWindow->property("jxqyDocumentClosed").toBool())
            continue;
        auto include = [&](bool dirty, const QList<ProjectDocumentState>& files, std::function<bool()> save)
        {
            if (!dirty)
                return;
            if (!exporting)
            {
                saves.append(std::move(save));
                return;
            }
            QStringList selectedPaths;
            bool skipped = false;
            for (const auto& file : files)
            {
                if (!file.dirty) continue;
                const QString target = ContentAuthoring::projectPath(exportRoot, file.filePath);
                const QString owner = ContentAuthoring::owningGameRoot(target);
                const QString relative = QDir(exportRoot).relativeFilePath(target);
                const QString first = relative.section('/', 0, 0).toLower();
                if (!EditorAssetPath::isInside(exportRoot, target) || first.startsWith('.') || first == "save" ||
                    (!owner.isEmpty() && EditorAssetPath::logicalComparisonKey(owner) !=
                        EditorAssetPath::logicalComparisonKey(exportRoot)))
                {
                    skipped = true;
                    continue;
                }
                selectedPaths.append(file.filePath);
                names.append(relative);
            }
            if (selectedPaths.isEmpty()) return;
            if (!skipped)
                saves.append(std::move(save));
            else
            {
                // A map and its lists can be open together but belong to different roots.
                for (const auto& path : selectedPaths)
                {
                    if (auto* map = qobject_cast<MapEditorWindow*>(document))
                        saves.append([map, path]() { return map->saveContentDocument(path); });
                    else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(document))
                        saves.append([npc, path]() { return npc->saveContentDocument(path); });
                }
            }
        };
        if (auto* script = qobject_cast<ScriptEditorWindow*>(document))
            include(script->hasUnsavedChanges(), {{script->currentFilePath(), script->projectDocumentType(), true}},
                [script]() { return script->saveFile(); });
        else if (auto* map = qobject_cast<MapEditorWindow*>(document))
            include(map->hasPendingChanges(), map->currentProjectDocuments(), [map]() { return map->saveAllModified(); });
        else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(document))
            include(npc->hasPendingChanges(), npc->currentProjectDocuments(), [npc]() { return npc->saveAllModified(); });
        else if (auto* image = qobject_cast<ImageEditorWindow*>(document))
            include(image->hasPendingChanges(), image->currentProjectDocuments(), [image]() { return image->saveChanges(); });
        else if (auto* menu = qobject_cast<MenuEditorWindow*>(document))
            include(menu->hasPendingChanges(), menu->currentProjectDocuments(), [menu]() { return menu->saveCurrentPage(); });
        else if (auto* magic = qobject_cast<MagicEditorWindow*>(document))
            include(magic->hasUnsavedChanges(), magic->currentProjectDocuments(), [magic]() { return magic->saveFile(); });
        else if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(document))
            include(goods->hasUnsavedChanges(), goods->currentProjectDocuments(), [goods]() { return goods->saveFile(); });
        else if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(document))
            include(dialogue->hasUnsavedChanges(), dialogue->currentProjectDocuments(), [dialogue]() { return dialogue->saveFile(); });
        else if (auto* profile = qobject_cast<ResourceProfileEditorWindow*>(document))
            include(profile->hasPendingChanges(),
                {{ResourcePackScanner::manifestPath(profile->currentPackRoot()), ProjectDocumentType::Text, true}},
                [profile]() { return profile->saveChanges(); });
    }
    if (saves.isEmpty())
        return true;

    if (exporting)
    {
        QMessageBox prompt(QMessageBox::Question, tr("发布前确认"),
            tr("以下内容尚未保存，直接发布只会包含磁盘上的版本。\n\n%1").arg(names.join('\n')),
            QMessageBox::NoButton, this);
        prompt.setObjectName("exportPendingChangesDialog");
        prompt.setTextFormat(Qt::PlainText);
        auto* save = prompt.addButton(tr("保存并继续"), QMessageBox::AcceptRole);
        auto* disk = prompt.addButton(tr("使用已保存版本"), QMessageBox::ActionRole);
        prompt.setDefaultButton(prompt.addButton(QMessageBox::Cancel));
        prompt.exec();
        if (prompt.clickedButton() == disk)
            return true;
        if (prompt.clickedButton() != save)
            return false;
    }
    for (const auto& save : saves)
        if (!save())
            return false;
    return true;
}

bool MainWindow::prepareContentFileMutation(const QString& ownerPath, const QStringList& paths, QString& error)
{
    QSet<QString> affected;
    for (const auto& path : paths) affected.insert(ProjectDocumentRegistry::documentPathKey(path));
    const QString root = activeAssetsPath();
    const QString ownerKey = ProjectDocumentRegistry::documentPathKey(ownerPath);
    auto needsSave = [&](const QString& path, bool dirty)
    {
        const QString key = ProjectDocumentRegistry::documentPathKey(ContentAuthoring::projectPath(root, path));
        return dirty && key != ownerKey && affected.contains(key);
    };
    QList<std::function<bool()>> saves;
    QStringList names;
    for (auto* subWindow : ui->mdiArea->subWindowList())
    {
        QWidget* widget = subWindow->widget();
        if (auto* script = qobject_cast<ScriptEditorWindow*>(widget))
        {
            if (needsSave(script->currentFilePath(), script->hasUnsavedChanges()) ||
                (script->isRunnableScript() && script->currentFilePath().isEmpty() && script->hasUnsavedChanges()))
            {
                names.append(script->currentFilePath().isEmpty() ? tr("未命名脚本") : QFileInfo(script->currentFilePath()).fileName());
                saves.append([script]() { return script->saveFile(); });
            }
        }
        else if (auto* map = qobject_cast<MapEditorWindow*>(widget))
        {
            for (const auto& state : map->currentProjectDocuments())
                if (needsSave(state.filePath, state.dirty))
                {
                    names.append(QFileInfo(state.filePath).fileName());
                    saves.append([map, path = state.filePath]() { return map->saveContentDocument(path); });
                }
        }
        else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(widget))
        {
            for (const auto& state : npc->currentProjectDocuments())
                if (needsSave(state.filePath, state.dirty))
                {
                    names.append(QFileInfo(state.filePath).fileName());
                    saves.append([npc, path = state.filePath]() { return npc->saveContentDocument(path); });
                }
        }
        else if (auto* magic = qobject_cast<MagicEditorWindow*>(widget))
        {
            if (needsSave(magic->currentFilePath(), magic->hasUnsavedChanges()))
            { names.append(QFileInfo(magic->currentFilePath()).fileName()); saves.append([magic]() { return magic->saveFile(); }); }
        }
        else if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(widget))
        {
            if (needsSave(goods->currentFilePath(), goods->hasUnsavedChanges()))
            { names.append(QFileInfo(goods->currentFilePath()).fileName()); saves.append([goods]() { return goods->saveFile(); }); }
        }
        else if (auto* dialogue = qobject_cast<DialogueEditorWindow*>(widget))
        {
            if (needsSave(dialogue->currentFilePath(), dialogue->hasUnsavedChanges()))
            { names.append(QFileInfo(dialogue->currentFilePath()).fileName()); saves.append([dialogue]() { return dialogue->saveFile(); }); }
        }
    }
    if (!saves.isEmpty())
    {
        QMessageBox prompt(QMessageBox::Question, tr("保存相关修改"),
            tr("下面的内容需要先保存，再更新引用：\n%1").arg(names.join('\n')), QMessageBox::NoButton, this);
        auto* save = prompt.addButton(tr("保存并继续"), QMessageBox::AcceptRole);
        prompt.addButton(QMessageBox::Cancel);
        prompt.exec();
        if (prompt.clickedButton() != save) return false;
        for (const auto& saveDocument : saves)
            if (!saveDocument())
            {
                error = tr("相关内容尚未保存，未更改文件名和引用。请先处理保存问题。");
                return false;
            }
    }
    return true;
}

void MainWindow::refreshContentFileDocuments(QWidget* owner, const QStringList& paths)
{
        QSet<QString> affected;
        for (const auto& path : paths) affected.insert(ProjectDocumentRegistry::documentPathKey(path));
        const QString root = activeAssetsPath();
        for (auto* subWindow : ui->mdiArea->subWindowList())
        {
            QWidget* widget = subWindow->widget();
            if (widget == owner) continue;
            auto changedPath = [&](const QString& path)
            {
                const QString mapped = ContentAuthoring::projectPath(root, path);
                return affected.contains(ProjectDocumentRegistry::documentPathKey(mapped)) && QFileInfo(mapped).isFile()
                    ? mapped : QString();
            };
            if (auto* script = qobject_cast<ScriptEditorWindow*>(widget))
            {
                const QString path = changedPath(script->currentFilePath());
                if (!path.isEmpty() && !script->hasUnsavedChanges())
                {
                    const auto view = script->editingViewState();
                    script->openFile(path);
                    script->restoreEditingViewState(view);
                }
            }
            else if (auto* magic = qobject_cast<MagicEditorWindow*>(widget))
            {
                const QString path = changedPath(magic->currentFilePath());
                if (!path.isEmpty()) magic->openFile(path);
                magic->setAssetsBasePath(root);
            }
            else if (auto* goods = qobject_cast<GoodsShopEditorWindow*>(widget))
            {
                const QString path = changedPath(goods->currentFilePath());
                if (!path.isEmpty()) goods->openFile(path);
                goods->setAssetsBasePath(root);
            }
            else if (auto* map = qobject_cast<MapEditorWindow*>(widget))
            {
                for (const auto& state : map->currentProjectDocuments())
                {
                    const QString path = changedPath(state.filePath);
                    if (!path.isEmpty()) map->reloadContentDocument(path);
                }
            }
            else if (auto* npc = qobject_cast<NpcDataEditorWindow*>(widget))
            {
                for (const auto& state : npc->currentProjectDocuments())
                {
                    const QString path = changedPath(state.filePath);
                    if (path.isEmpty()) continue;
                    npc->reloadContentDocument(path);
                }
            }
        }
        updateProjectDocumentSession();
        if (projectExplorerWidget && !paths.isEmpty())
            projectExplorerWidget->revealFile(paths.last());
}

void MainWindow::openContentReference(const QString& path, int line)
{
        if (openFileByType(path))
        {
            if (auto* subWindow = ui->mdiArea->activeSubWindow())
                if (auto* script = qobject_cast<ScriptEditorWindow*>(subWindow->widget())) script->goToLine(line);
        }
}

void MainWindow::editBoundScript(const QString& path, QWidget* propertyDialog)
{
    const QString target = ContentAuthoring::projectPath(activeAssetsPath(), path);
    for (auto* window : ui->mdiArea->subWindowList())
    {
        auto* script = qobject_cast<ScriptEditorWindow*>(window->widget());
        if (!script || ProjectDocumentRegistry::documentPathKey(ContentAuthoring::projectPath(activeAssetsPath(), script->currentFilePath())) !=
                ProjectDocumentRegistry::documentPathKey(target) || !script->hasUnsavedChanges())
            continue;
        if (QMessageBox::question(propertyDialog, tr("保存脚本修改"),
                tr("这个脚本已在其它编辑页修改。先保存，再从属性窗口继续编辑？"),
                QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Save) != QMessageBox::Save || !script->saveFile())
            return;
    }
    class BoundScriptDialog : public QDialog
    {
    public:
        explicit BoundScriptDialog(QWidget* parent) : QDialog(parent) {}
        ScriptEditorWindow* editor = nullptr;
    protected:
        void done(int result) override
        {
            if (editor && editor->confirmSaveIfModified() == ScriptEditorWindow::SaveConfirmResult::Cancelled)
                return;
            QDialog::done(result);
        }
    };
    BoundScriptDialog dialog(propertyDialog);
    dialog.setWindowTitle(tr("编辑脚本 — %1").arg(QFileInfo(path).fileName()));
    dialog.resize(960, 680);
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("脚本单独保存；返回后可继续编辑实体属性。"), &dialog));
    auto* script = new ScriptEditorWindow(&dialog);
    dialog.editor = script;
    script->setAssetsBasePath(activeAssetsPath());
    script->setSingleFileEditing();
    if (!script->openFile(path))
        return;
    layout->addWidget(script, 1);
    auto* buttons = new QDialogButtonBox(&dialog);
    auto* back = buttons->addButton(tr("返回属性"), QDialogButtonBox::AcceptRole);
    back->setObjectName("returnToEntityButton");
    back->setAutoDefault(false);
    connect(back, &QPushButton::clicked, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
    refreshContentFileDocuments(nullptr, {target});
}
