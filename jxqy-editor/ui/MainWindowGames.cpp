#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "../core/DurableFileTransaction.h"
#include "../core/EditorAssetPath.h"
#include "../../src/File/ResourcePathSafety.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace
{
QString displayName(const ResourcePackInfo& game)
{
    return game.profile.name.trimmed().isEmpty() ? QFileInfo(game.rootPath).fileName() : game.profile.name;
}

bool canAddGame(const QString& root)
{
    return !root.isEmpty() && QFileInfo(root).isDir() && !ResourcePackScanner::hasManifest(root);
}

bool containsId(const QList<ResourcePackInfo>& games, const QString& id)
{
    return std::any_of(games.cbegin(), games.cend(), [&](const ResourcePackInfo& game)
    {
        return game.profile.id.compare(id, Qt::CaseInsensitive) == 0;
    });
}
}

QString MainWindow::gameName() const
{
    if (directorySelection.hasActivePack())
        return displayName(directorySelection.activePack);
    return {};
}

bool MainWindow::manageGames(const QString& root)
{
    QStringList errors;
    const auto games = ResourcePackScanner::scanPacks(root, errors);
    if (!errors.isEmpty())
    {
        QMessageBox::warning(this, tr("无法读取资源目录"), errors.join('\n'));
        return false;
    }
    QDialog dialog(this);
    dialog.setObjectName("gameManagerDialog");
    dialog.setWindowTitle(tr("游戏管理"));
    dialog.resize(810, 495);
    auto* layout = new QVBoxLayout(&dialog);
    auto* location = new QHBoxLayout;
    auto* path = new QLabel(QDir::toNativeSeparators(root));
    path->setTextFormat(Qt::PlainText);
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    path->setWordWrap(true);
    location->addWidget(path, 1);
    auto* change = new QPushButton(tr("更换目录…"));
    location->addWidget(change);
    layout->addLayout(location);

    auto* header = new QHBoxLayout;
    auto* query = new QLineEdit;
    query->setObjectName("gameSearch");
    query->setPlaceholderText(tr("搜索游戏名称、ID 或文件夹"));
    query->setClearButtonEnabled(true);
    header->addWidget(query, 1);
    auto* add = new QPushButton(tr("新建游戏或 MOD…"));
    add->setObjectName("createGameButton");
    auto* importButton = new QPushButton(tr("导入已有游戏…"));
    add->setEnabled(canAddGame(root));
    importButton->setObjectName("importGameButton");
    importButton->setEnabled(canAddGame(root));
    header->addWidget(add);
    header->addWidget(importButton);
    layout->addLayout(header);

    auto* list = new QTreeWidget;
    list->setObjectName("gameList");
    list->setRootIsDecorated(false);
    list->setAlternatingRowColors(true);
    list->setHeaderLabels({tr("游戏名称"), tr("类型"), tr("版本"), tr("内容依赖"), tr("文件夹")});
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->header()->setStretchLastSection(false);
    list->setColumnWidth(1, 100);
    list->setColumnWidth(2, 90);
    list->setColumnWidth(3, 165);
    list->setColumnWidth(4, 180);
    layout->addWidget(list, 1);
    auto* relationships = new QLabel;
    relationships->setObjectName("gameDependencies");
    relationships->setTextFormat(Qt::PlainText);
    relationships->setWordWrap(true);
    layout->addWidget(relationships);
    auto* shared = new QCheckBox(tr("显示公共资源包"));
    shared->setObjectName("showResourceOnly");
    auto* empty = new QLabel(tr("没有匹配的游戏。可更换目录或新建游戏。"));
    layout->addWidget(empty);
    layout->addWidget(shared);

    auto* buttons = new QHBoxLayout;
    auto* folder = new QPushButton(tr("打开所在目录"));
    auto* settings = new QPushButton(tr("游戏设置"));
    auto* remove = new QPushButton(tr("删除…"));
    remove->setObjectName("removeSelectedGame");
    auto* open = new QPushButton(tr("进入编辑"));
    open->setObjectName("editSelectedGame");
    open->setDefault(true);
    buttons->addWidget(folder);
    buttons->addWidget(settings);
    buttons->addWidget(remove);
    buttons->addStretch();
    buttons->addWidget(open);
    layout->addLayout(buttons);

    const QString currentPath = EditorAssetPath::comparisonKey(activeAssetsPath());
    QHash<QString, QStringList> names;
    QHash<QString, QStringList> dependents;
    for (const auto& game : games)
    {
        names[game.profile.id.toCaseFolded()].append(displayName(game));
        auto ids = game.profile.dependencyId.split(',', Qt::SkipEmptyParts);
        ids.append(game.profile.uiBaseId);
        QSet<QString> seen;
        for (const auto& id : ids)
        {
            const auto key = id.trimmed().toCaseFolded();
            if (key.isEmpty() || seen.contains(key)) continue;
            seen.insert(key);
            dependents[key].append(displayName(game));
        }
    }
    const auto dependencyName = [&](const QString& id)
    {
        const auto matches = names.value(id.trimmed().toCaseFolded());
        if (matches.isEmpty()) return tr("%1（未找到）").arg(id.trimmed());
        if (matches.size() > 1) return tr("%1（ID 重复）").arg(id.trimmed());
        return matches.first();
    };
    bool hasShared = false;
    for (const auto& game : games)
    {
        const auto& profile = game.profile;
        hasShared |= profile.resourceOnly;
        const QString kind = profile.resourceOnly ? tr("公共资源") :
            (!profile.dependencyId.isEmpty() || !profile.uiBaseId.isEmpty() ? tr("MOD") : tr("游戏"));
        QStringList bases;
        for (const auto& id : profile.dependencyId.split(',', Qt::SkipEmptyParts))
            bases.append(dependencyName(id));
        auto* item = new QTreeWidgetItem(list, {displayName(game), kind,
            QString::fromStdString(profile.releaseMetadata.displayVersion), bases.join(tr("、")),
            QFileInfo(game.rootPath).fileName()});
        item->setData(0, Qt::UserRole, profile.id);
        item->setToolTip(3, bases.join(tr("、")));
        item->setToolTip(0, profile.id + "\n" + QDir::toNativeSeparators(game.rootPath));
        if (EditorAssetPath::comparisonKey(game.rootPath) == currentPath)
        {
            list->setCurrentItem(item);
            auto font = item->font(0);
            font.setBold(true);
            item->setFont(0, font);
            shared->setChecked(profile.resourceOnly);
        }
    }
    shared->setVisible(hasShared);
    const auto index = [list]() { return list->indexOfTopLevelItem(list->currentItem()); };
    const auto updateActions = [&]()
    {
        const int row = index();
        const bool available = row >= 0 && !list->currentItem()->isHidden();
        for (auto* button : {folder, settings, open})
            button->setEnabled(available);
        relationships->setVisible(available);
        if (!available)
        {
            remove->setEnabled(false);
            return;
        }
        const auto& profile = games[row].profile;
        const auto users = dependents.value(profile.id.toCaseFolded());
        QString details = tr("界面依赖：%1").arg(profile.uiBaseId.isEmpty() ?
            (profile.dependencyId.isEmpty() ? tr("无") : tr("沿用内容依赖")) : dependencyName(profile.uiBaseId));
        if (!users.isEmpty())
            details += tr("\n以下游戏或资源包正在使用它，无法删除：%1").arg(users.join(tr("、")));
        relationships->setText(details);
        remove->setEnabled(users.isEmpty() && games[row].rootPath != root && !profile.resourceOnly);
    };
    const auto filter = [&]()
    {
        int first = -1;
        const auto text = query->text().trimmed();
        for (int i = 0; i < games.size(); ++i)
        {
            auto* item = list->topLevelItem(i);
            const auto& game = games[i];
            const bool matches = (shared->isChecked() || !game.profile.resourceOnly) &&
                (displayName(game).contains(text, Qt::CaseInsensitive) || game.profile.id.contains(text, Qt::CaseInsensitive)
                    || item->text(4).contains(text, Qt::CaseInsensitive));
            item->setHidden(!matches);
            if (matches && first < 0) first = i;
        }
        if (!list->currentItem() || list->currentItem()->isHidden())
            list->setCurrentItem(first < 0 ? nullptr : list->topLevelItem(first));
        empty->setVisible(first < 0);
        updateActions();
    };
    connect(query, &QLineEdit::textChanged, &dialog, filter);
    connect(shared, &QCheckBox::toggled, &dialog, filter);
    connect(list, &QTreeWidget::currentItemChanged, &dialog, updateActions);
    filter();
    connect(folder, &QPushButton::clicked, &dialog, [&]()
    {
        if (index() >= 0)
            QDesktopServices::openUrl(QUrl::fromLocalFile(games[index()].rootPath));
    });
    enum Operation { Edit = QDialog::Accepted, Settings, Delete, Change, Create, Import };
    connect(open, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(list, &QTreeWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    connect(settings, &QPushButton::clicked, &dialog, [&]() { dialog.done(Settings); });
    connect(remove, &QPushButton::clicked, &dialog, [&]() { dialog.done(Delete); });
    connect(change, &QPushButton::clicked, &dialog, [&]() { dialog.done(Change); });
    connect(add, &QPushButton::clicked, &dialog, [&]() { dialog.done(Create); });
    connect(importButton, &QPushButton::clicked, &dialog, [&]() { dialog.done(Import); });
    query->setFocus();
    for (;;)
    {
        const int operation = dialog.exec();
        if (!operation) return false;
        if (operation == Change)
        {
            const QString path = QFileDialog::getExistingDirectory(this, tr("选择资源目录"), root);
            if (path.isEmpty()) continue;
            return requestAssetsPathChange(path);
        }
        if (operation == Create) return createGame(root);
        if (operation == Import) return importGame(root);
        if (index() < 0 || list->currentItem()->isHidden()) continue;
        const auto& game = games[index()];
        ResourcePackSelection selection;
        if (!resolveProjectResourceContext(root, game.profile.id, game.stableEntryKey, false, selection))
            continue;
        if (EditorAssetPath::logicalComparisonKey(selection.activeRoot) !=
            EditorAssetPath::logicalComparisonKey(game.rootPath))
            return false;
        if (operation == Delete)
        {
            if (!deleteGame(selection)) continue;
            return true;
        }
        const bool current = selection.activeRoot == directorySelection.activeRoot &&
            selection.collectionRoot == directorySelection.collectionRoot;
        if (!current && (!recoverFileTransactions(selection.activeRoot) || !switchGameDirectory(selection)))
            return false;
        if (operation == Settings) onOpenResourceProfileEditor();
        return true;
    }
}

void MainWindow::onNewGame()
{
    QString root = resourceCollectionRoot();
    if (!canAddGame(root))
        root = QFileDialog::getExistingDirectory(this, tr("选择新游戏的资源根目录"));
    if (!root.isEmpty()) createGame(root);
}

bool MainWindow::createGame(const QString& root)
{
    if (!canAddGame(root))
    {
        QMessageBox::information(this, tr("选择资源目录"), tr("请选择存放各个游戏的上级目录。"));
        return false;
    }
    QStringList errors;
    const auto games = ResourcePackScanner::scanPacks(root, errors);
    if (!errors.isEmpty())
    {
        QMessageBox::warning(this, tr("无法读取资源目录"), errors.join('\n'));
        return false;
    }
    QDialog dialog(this);
    dialog.setObjectName("newGameDialog");
    dialog.setWindowTitle(tr("新建游戏或 MOD"));
    dialog.setMinimumWidth(480);
    auto* form = new QFormLayout(&dialog);
    auto* name = new QLineEdit;
    auto* id = new QLineEdit;
    auto* base = new QComboBox;
    name->setObjectName("newGameName");
    id->setObjectName("newGameId");
    id->setPlaceholderText(tr("例如 MY_MOD，仅使用英文字母、数字和下划线"));
    base->setObjectName("newGameBase");
    base->addItem(tr("无，创建独立游戏"), -1);
    for (int i = 0; i < games.size(); ++i)
    {
        if (!games[i].profile.resourceOnly)
            base->addItem(displayName(games[i]) + "  (" + games[i].profile.id + ")", i);
    }
    form->addRow(tr("名称"), name);
    form->addRow(tr("游戏 ID"), id);
    form->addRow(tr("基础游戏"), base);
    auto* path = new QLabel;
    path->setTextFormat(Qt::PlainText);
    path->setWordWrap(true);
    form->addRow(tr("创建位置"), path);
    auto* hint = new QLabel(tr("创建游戏配置。选择基础游戏可复用它的资源，独立游戏需要自行添加地图、脚本和素材。"));
    hint->setWordWrap(true);
    form->addRow(hint);
    auto* error = new QLabel;
    error->setWordWrap(true);
    form->addRow(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* create = buttons->button(QDialogButtonBox::Ok);
    create->setText(tr("创建并编辑"));
    form->addRow(buttons);
    const auto validate = [&]()
    {
        const QString key = id->text().trimmed();
        path->setText(QDir::toNativeSeparators(QDir(root).filePath(key.toLower())));
        QString reason;
        if (!key.isEmpty())
        {
            if (!QRegularExpression("^[A-Za-z0-9_]+$").match(key).hasMatch() ||
                !ResourcePathSafety::isSafeInstallDirectoryName(key.toLower().toStdString()))
                reason = tr("请填写可用的游戏 ID。");
            else if (containsId(games, key) || QDir(root).exists(key.toLower()))
                reason = tr("该 ID 或目录已存在，请换一个 ID。");
        }
        error->setText(reason);
        create->setEnabled(reason.isEmpty() && !key.isEmpty() && !name->text().trimmed().isEmpty());
    };
    connect(name, &QLineEdit::textChanged, &dialog, validate);
    connect(id, &QLineEdit::textChanged, &dialog, validate);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted || !create->isEnabled()) return false;
    GameProfile profile;
    profile.id = id->text().trimmed();
    profile.name = name->text().trimmed();
    profile.installDirectory = profile.id.toLower();
    profile.releaseMetadata.displayVersion = "1.0.0";
    profile.textEncodingConverted = true;
    profile.saveNamespace = profile.id;
    const int selected = base->currentData().toInt();
    if (selected >= 0)
    {
        const auto& parent = games[selected].profile;
        profile.dependencyId = parent.id;
        profile.uiBaseId = parent.id;
        profile.newGameScript = parent.newGameScript;
        profile.titleMenu = parent.titleMenu;
    }
    else
    {
        profile.type = 3;
        profile.typeDefined = true;
    }

    const auto current = ResourcePackScanner::scanPacks(root, errors);
    const QString target = QDir(root).filePath(profile.installDirectory);
    if (!errors.isEmpty() || !canAddGame(root) || containsId(current, profile.id) ||
        (selected >= 0 && std::count_if(current.cbegin(), current.cend(), [&](const ResourcePackInfo& candidate)
            { return candidate.profile.id.compare(profile.dependencyId, Qt::CaseInsensitive) == 0; }) != 1) ||
        !QDir(root).mkdir(profile.installDirectory))
    {
        QMessageBox::warning(this, tr("新建失败"), tr("请检查目录权限、游戏 ID 和基础游戏是否仍然可用。"));
        return false;
    }
    const QString file = ResourcePackScanner::manifestPath(target);
    QByteArray bytes;
    QString failure;
    if (!profile.prepareSaveBytes(file, bytes))
    {
        QDir(root).rmdir(profile.installDirectory);
        QMessageBox::warning(this, tr("新建失败"), tr("无法生成游戏配置。"));
        return false;
    }
    if (selected >= 0)
    {
        const auto check = ResourcePackScanner::checkDependencies(root, file, bytes);
        if (!check.problems.isEmpty() || (!check.missing.isEmpty() &&
            QMessageBox::question(this, tr("缺少游戏依赖"),
                tr("%1\n\n本机无法使用这些资源。仍要新建游戏吗？").arg(check.description()),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes))
        {
            QDir(root).rmdir(profile.installDirectory);
            if (!check.problems.isEmpty()) QMessageBox::warning(this, tr("请检查游戏依赖"), check.description());
            return false;
        }
    }
    bool saved = false;
    {
        DurableFileTransaction transaction(root);
        saved = transaction.addBytesWriteChecked(file, bytes, false, {}, failure) && transaction.commit(failure);
    }
    if (!saved)
    {
        QDir(root).rmdir(profile.installDirectory);
        QMessageBox::warning(this, tr("新建失败"), tr("无法写入游戏配置。%1").arg(failure));
        return false;
    }
    return enterAddedGame(root, profile.id, target);
}

bool MainWindow::enterAddedGame(const QString& root, const QString& id, const QString& target)
{
    ResourcePackSelection game;
    if (resolveProjectResourceContext(root, id, {}, false, game) &&
        EditorAssetPath::logicalComparisonKey(game.activeRoot) == EditorAssetPath::logicalComparisonKey(target) &&
        switchGameDirectory(game))
        return true;
    QMessageBox::information(this, tr("游戏已添加"), tr("尚未切换游戏。可以稍后打开目录 %1。")
        .arg(QDir::toNativeSeparators(target)));
    return false;
}

void MainWindow::onImportGame()
{
    QString root = resourceCollectionRoot();
    if (!canAddGame(root))
        root = QFileDialog::getExistingDirectory(this, tr("选择导入到的资源根目录"));
    if (!root.isEmpty()) importGame(root);
}

bool MainWindow::importGame(const QString& root)
{
    const QString source = QFileDialog::getExistingDirectory(this, tr("选择含 game_profile.ini 的游戏文件夹"));
    if (source.isEmpty()) return false;
    const auto fail = [&](const QString& reason)
    {
        QMessageBox::warning(this, tr("无法导入游戏"), reason);
        return false;
    };
    const QFileInfo info(source);
    if (!canAddGame(root) || !ResourcePackScanner::hasManifest(source) ||
        EditorAssetPath::isLexicallyInside(info.canonicalFilePath(), QFileInfo(root).canonicalFilePath()) ||
        !ResourcePathSafety::isSafeInstallDirectoryName(info.fileName().toStdString()) ||
        info.isSymLink() || info.isJunction())
        return fail(tr("请选择独立的游戏目录和有效的资源根目录。"));

    const auto game = ResourcePackScanner::resolveActivePack(source, {});
    if (!game.isReady() || !game.hasActivePack())
        return fail(tr("游戏配置无效，请检查 game_profile.ini。"));
    const QString target = QDir(root).filePath(info.fileName());
    if (EditorAssetPath::comparisonKey(source) == EditorAssetPath::comparisonKey(target))
        return enterAddedGame(root, game.activeResourcePackId, target);

    QStringList errors;
    const auto installed = ResourcePackScanner::scanPacks(root, errors);
    if (!errors.isEmpty() || containsId(installed, game.activeResourcePackId) || QFileInfo::exists(target))
        return fail(tr("该 ID 或目录已存在，或无法读取资源目录。"));
    if (QMessageBox::question(this, tr("导入已有游戏"),
        tr("将“%1”复制到以下目录？保留原文件，不复制玩家存档和编辑器数据。\n%2")
            .arg(displayName(game.activePack), QDir::toNativeSeparators(target)),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return false;

    QTemporaryDir temporary(QDir(root).filePath(".jxqy-import-XXXXXX"));
    if (!temporary.isValid()) return fail(temporary.errorString());
    const auto staged = temporary.filePath("game");
    QProgressDialog progress(tr("正在复制游戏资源…"), tr("取消"), 0, 0, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.show();
    QStringList folders{QString()};
    int files = 0;
    while (!folders.isEmpty())
    {
        const QString relative = folders.takeLast();
        const QDir from(QDir(source).filePath(relative));
        QDir to(QDir(staged).filePath(relative));
        if (!from.isReadable() || !QDir().mkpath(to.absolutePath()))
            return fail(tr("无法复制目录 %1").arg(relative));
        for (const auto& entry : from.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
        {
            const auto name = entry.fileName();
            if (name.compare(".git", Qt::CaseInsensitive) == 0 || name.startsWith(".jxqy_", Qt::CaseInsensitive) ||
                (relative.isEmpty() && name.compare("save", Qt::CaseInsensitive) == 0)) continue;
            if (entry.isSymLink() || entry.isJunction())
                return fail(tr("请先移除链接或目录联接。%1").arg(entry.absoluteFilePath()));
            if (entry.isDir())
                folders.append(QDir(source).relativeFilePath(entry.absoluteFilePath()));
            else if (!entry.isFile() || !QFile::copy(entry.absoluteFilePath(), to.filePath(name)))
                return fail(tr("无法复制文件 %1").arg(entry.absoluteFilePath()));
            if (++files % 32 == 0)
                QApplication::processEvents();
            if (progress.wasCanceled()) return false;
        }
    }
    progress.close();
    const auto check = ResourcePackScanner::resolveActivePack(staged, game.activeResourcePackId);
    const auto current = ResourcePackScanner::scanPacks(root, errors);
    if (!check.hasActivePack() || !canAddGame(root) || !errors.isEmpty() || containsId(current, game.activeResourcePackId) ||
        !QDir().rename(staged, target))
        return fail(tr("无法完成导入，请检查游戏配置和目标目录。"));
    return enterAddedGame(root, game.activeResourcePackId, target);
}
