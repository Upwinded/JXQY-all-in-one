#include "TestSupport.h"
#include "../core/ContentAuthoring.h"
#include "../core/EditorAssetPath.h"
#include "../core/DesktopRunCurrentTarget.h"
#include "../core/EditorSettings.h"
#include "../core/ProjectManager.h"
#include "../ui/AssetBrowser.h"
#include "../ui/AssetDragDrop.h"
#include "../ui/ImageEditorWindow.h"
#include "../ui/DialogueEditorWindow.h"
#include "../ui/GoodsShopEditorWindow.h"
#include "../ui/MagicEditorWindow.h"
#include "../ui/MapEditorWindow.h"
#include "../ui/MapRenderCanvas.h"
#include "../ui/MenuEditorWindow.h"
#include "../ui/ResourceBrowserModel.h"
#include "../ui/AndroidExternalResourcePackageDialog.h"
#include "../ui/ResourceProfileEditorWindow.h"
#include "../ui/AssetReferenceDialog.h"
#include "../ui/FilePickerHelper.h"
#include "../ui/MainWindow.h"
#include "../ui/ProjectExplorerWidget.h"
#include "../ui/ProjectSceneDialog.h"
#include "../core/ScriptProjectSearch.h"
#include "../ui/ScriptApiList.h"
#include "../ui/ScriptCallDialog.h"
#include "../ui/ScriptEditorWindow.h"
#include "../ui/NpcDataEditorWindow.h"

#include <QtWidgets>
#include <QtCore/qtestsupport_core.h>
#include <cstdio>
#include <algorithm>

using namespace TestSupport;
namespace
{
bool put(const QString& path, const QByteArray& bytes)
{
    return QDir().mkpath(QFileInfo(path).absolutePath()) && writeRawFile(path, bytes);
}

bool resourceLookupAndPicker(const QString& collection)
{
    const QString project = collection + "/project", base = collection + "/base", theme = collection + "/theme";
    put(collection + "/resources.ini", "[Collection]\nCommonPath=common\n");
    QDir().mkpath(collection + "/common");
    put(base + "/game_profile.ini", "[Game]\nId=BASE\nName=Base\nType=1\n[UI]\nProfile=YYCS\n");
    put(theme + "/game_profile.ini", "[Game]\nId=THEME\nName=Theme\nType=1\n[UI]\nProfile=YYCS\n");
    put(project + "/game_profile.ini", "[Game]\nId=PROJECT\nName=Project\nType=1\n[Resource]\nDependencyId=BASE\n[UI]\nProfile=YYCS\nBaseId=THEME\nPreferLocal=0\n");
    put(base + "/ini/magic/shared.ini", "[Init]\nName=Base version\n");
    put(project + "/ini/magic/shared.ini", "[Init]\nName=Project version\n");
    put(base + "/ini/magic/inherited.ini", "[Init]\nName=Inherited\n");
    put(theme + "/image/ui/chosen.txt", "theme UI");
    put(project + "/image/ui/chosen.txt", "local UI");
    put(project + "/.jxqy_editor/internal.txt", "editor state");
    put(project + "/.jxqy-import-staging/game/partial.txt", "partial import");
    put(project + "/.git/config", "repository data");
    put(project + "/.jxqy_asset_migration_marker", "internal marker");
    put(project + "/script/map/sample/current.lua", "say(\"current\")\n");
    put(base + "/script/map/sample/inherited.lua", "say(\"inherited\")\n");
    QString error;
    const auto files = ContentAuthoring::files(project, {}, {}, &error);
    QMap<QString, QString> sources;
    for (const auto& file : files) sources[file.resourcePath] = file.sourcePath;
    if (!check(error.isEmpty() && sources.value("ini/magic/shared.ini") == project + "/ini/magic/shared.ini" &&
        sources.value("ini/magic/inherited.ini") == base + "/ini/magic/inherited.ini" &&
        sources.value("image/ui/chosen.txt") == theme + "/image/ui/chosen.txt" &&
        !sources.contains(".jxqy_editor/internal.txt") && !sources.contains(".jxqy_asset_migration_marker"), "search uses content and UI routing without editor metadata")) return false;
    const auto ini = ContentAuthoring::files(project, {"ini/magic"}, {"*.ini"});
    if (!check(ini.size() == 2, "same-path dependency version is deduplicated")) return false;

    QTimer choose;
    QObject::connect(&choose, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "resourceFileDialog" && widget->isVisible())
            {
                widget->findChild<QLineEdit*>("resourceFileSearch")->setText("inherited.ini");
                widget->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Open)->click();
            }
    });
    choose.start(10);
    const QString chosen = FilePickerHelper::chooseResourceFile(nullptr, project, {"ini/magic"}, {"*.ini"});
    choose.stop();
    if (!check(chosen == base + "/ini/magic/inherited.ini", "one searchable dialog selects inherited content without a source dialog")) return false;

    AssetBrowser browser;
    browser.setAssetsBasePath(project);
    browser.enableProjectResourceSearch();
    QString opened;
    QObject::connect(&browser, &AssetBrowser::resolvedFileOpenRequested, [&](const QString& path) { opened = path; });
    browser.resize(330, 640);
    browser.show();
    auto* search = browser.findChild<QLineEdit*>("searchEdit");
    auto* results = browser.findChild<QTreeView*>("inlineResourceSearchResults");
    auto* dependency = browser.findChild<QCheckBox*>("includeDependencies");
    auto* details = browser.findChild<QLabel*>("resourceDetails");
    auto* directory = browser.findChild<QToolButton*>("resourceDirectoryButton");
    auto* categories = browser.findChild<QToolButton*>("resourceCategoriesButton");
    auto* localTree = browser.findChild<QTreeView*>("treeView");
    auto* preview = browser.findChild<QGroupBox*>("assetPreviewGroupBox");
    if (!check(search && results && dependency && dependency->isChecked() && directory && categories &&
        details && localTree && preview && !browser.findChild<QPushButton*>("projectFindResourceButton"),
        "a single search box and a visible scope replace the duplicate picker")) return false;
    auto* model = static_cast<ResourceBrowserModel*>(results->model());
    if (!check(categories->isChecked() && model->rowCount() == 9 && !model->isLoaded(),
        "categories are present without listing files at startup")) return false;
    results->expand(model->index(ResourceBrowserModel::Magic, 0));
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }) &&
        model->rowCount(model->index(ResourceBrowserModel::Magic, 0)) == 2 &&
        model->findFile("ini/magic/shared.ini").data(Qt::UserRole).toString() == project + "/ini/magic/shared.ini" &&
        model->findFile("image/ui/chosen.txt").data(Qt::UserRole).toString() == theme + "/image/ui/chosen.txt" &&
        !model->findFile(".jxqy_editor/internal.txt").isValid(),
        "expansion resolves local overrides, UI priority and hidden metadata")) return false;
    search->setText("magic\\INHERITED.ini");
    auto first = model->index(0, 0);
    if (!check(model->rowCount() == 1 && first.data(Qt::UserRole).toString() == chosen &&
        first.siblingAtColumn(1).data().toString() == "依赖资源" && first.data(Qt::ToolTipRole).toString().contains("Base"),
        "case-insensitive path search shows the source state and game name")) return false;
    results->setCurrentIndex(first);
    if (!check(details->isVisible() && details->text().contains("来源：Base") &&
        details->text().contains("修改将保存到：Project") && !preview->isChecked(),
        "source and save target stay visible with the preview closed")) return false;
    std::unique_ptr<QMimeData> mime(model->mimeData({first, first.siblingAtColumn(1)}));
    AssetDragDrop::Payload payload;
    if (!check(mime && AssetDragDrop::decodeMimeData(mime.get(), payload) &&
        payload.sourceRoot == base && payload.relativePath == "ini/magic/inherited.ini",
        "dragging a result preserves the source and relative path")) return false;
    preview->setChecked(true);
    if (!check(browser.findChild<QPlainTextEdit*>()->toPlainText().contains("Inherited"),
        "preview loads the selected dependency on demand")) return false;
    QMetaObject::invokeMethod(results, "activated", Q_ARG(QModelIndex, first));
    if (!check(opened == chosen, "inline search opens the same inherited asset as the picker")) return false;
    auto* overrides = browser.findChild<QToolButton*>("localOverridesOnly");
    search->clear();
    overrides->click();
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }) &&
        model->findFile("ini/magic/shared.ini").siblingAtColumn(1).data().toString() == "本地覆盖" &&
        !model->findFile("ini/magic/inherited.ini").isValid() && !model->findFile("game_profile.ini").isValid(),
        "override filter excludes inherited and local-only files")) return false;
    overrides->click();
    search->setText("inherited.ini");
    dependency->setChecked(false);
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }) && model->rowCount() == 0 &&
        browser.findChild<QLabel*>("resourceSearchStatus")->isVisible() && !details->isVisible() &&
        browser.findChild<QPlainTextEdit*>()->toPlainText().isEmpty(),
        "excluding dependencies removes the old result, preview and source")) return false;
    search->setText("chosen.txt");
    if (!check(model->index(0, 0).data(Qt::UserRole).toString() == project + "/image/ui/chosen.txt",
        "local-only search includes a local UI file shadowed by its dependency")) return false;
    dependency->setChecked(true);
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }), "reload dependency search")) return false;
    results->setCurrentIndex(model->index(0, 0));
    if (!check(details->text().contains("Theme") && details->text().contains("界面依赖优先"),
        "a higher-priority UI dependency explains why an override would not take effect")) return false;
    search->clear();
    directory->click();
    auto* realTree = localTree->model();
    if (!check(directory->isChecked() && !dependency->isVisible() && localTree->isVisible() &&
        QTest::qWaitFor([&]() { return realTree->rowCount(localTree->rootIndex()) >= 3; }),
        "directory view is explicitly local and retains the physical tree")) return false;
    for (int i = 0; i < realTree->rowCount(localTree->rootIndex()); ++i)
    {
        const auto item = realTree->index(i, 0, localTree->rootIndex());
        if (!check(!item.data().toString().startsWith(".jxqy") && !item.data().toString().startsWith(".git"),
            "internal folders and files are hidden in the filesystem view")) return false;
    }
    search->setText("inherited");
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }) && model->rowCount() == 0,
        "directory search never silently imports a dependency")) return false;
    categories->click();
    if (!check(QTest::qWaitFor([&]() { return model->isLoaded(); }) && model->rowCount() == 2,
        "switching to categories retains the query and restores the dependency preference")) return false;
    browser.findChild<QToolButton*>("refreshResourcesButton")->click();
    browser.setAssetsBasePath(theme);
    search->setText("chosen.txt");
    return check(QTest::qWaitFor([&]() { return model->isLoaded(); }) && model->rowCount() == 1 &&
        model->index(0, 0).data(Qt::UserRole).toString() == theme + "/image/ui/chosen.txt",
        "a cancelled search cannot replace the new game's listing");
}

bool dependencyImageDestination(const QString& collection)
{
    const QString theme = collection + "/theme";
    const QString game = collection + "/game";
    const QString input = theme + "/mpc/ui/button.mpc";
    const QString output = game + "/mpc/ui/button.img";
    const auto pixel = makeSinglePixelMpc(QColor(20, 45, 80));
    const QByteArray bytes(reinterpret_cast<const char*>(pixel.data()), pixel.size());
    const QByteArray profile("[Game]\nId=GAME\nName=New Game\nType=1\n[UI]\nProfile=YYCS\nBaseId=THEME\nPreferLocal=");
    if (!put(theme + "/game_profile.ini", "[Game]\nId=THEME\nName=Theme\nType=1\n[UI]\nProfile=YYCS\n") ||
        !put(game + "/game_profile.ini", profile + "0\n") || !put(input, bytes)) return false;
    ImageEditorWindow image;
    if (!image.setAssetsBasePath(game) || !image.openFile(input)) return false;
    auto* interval = image.findChild<QSpinBox*>("intervalSpinBox");
    interval->setValue(interval->value() + 1);
    if (!check(image.hasPendingChanges(), "edit the inherited image before saving")) return false;
    bool blocked = false;
    QTimer::singleShot(0, &image, [&]()
    {
        if (auto* warning = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        {
            blocked = warning->text().contains("界面");
            warning->accept();
        }
    });
    QMetaObject::invokeMethod(&image, "onSaveFile", Qt::DirectConnection);
    if (!check(blocked && !QFileInfo::exists(theme + "/mpc/ui/button.img") && !QFileInfo::exists(output),
        "a UI-first dependency prevents a misleading image save")) return false;
    if (!put(game + "/game_profile.ini", "[Game]\nId=GAME\nName=New Game\nType=1\n")) return false;
    blocked = false;
    QTimer::singleShot(0, &image, [&]()
    {
        if (auto* warning = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        {
            blocked = warning->text().contains("其他游戏");
            warning->accept();
        }
    });
    QMetaObject::invokeMethod(&image, "onSaveFile", Qt::DirectConnection);
    if (!check(blocked && !QFileInfo::exists(theme + "/mpc/ui/button.img"),
        "removing the dependency while an image is open cannot redirect save into the old source")) return false;
    if (!put(game + "/game_profile.ini", profile + "1\n")) return false;
    QMetaObject::invokeMethod(&image, "onSaveFile", Qt::DirectConnection);
    auto* hint = image.findChild<QLabel*>("imageReferenceHint");
    return check(QFileInfo(output).size() > 0 && image.currentFilePath() == output &&
        hint && !hint->isHidden() && hint->text().contains("mpc/ui/button.img") &&
        !QFileInfo::exists(theme + "/mpc/ui/button.img") && readRawFile(input) == bytes,
        "normal save for a UI-only dependency writes IMG into the active game");
}

bool dialoguePortraitGallery(const QString& collection)
{
    const QString project = collection + "/portrait-test";
    const QString theme = collection + "/theme";
    QImage image(40, 32, QImage::Format_ARGB32);
    image.fill(Qt::red);
    if (!check(put(project + "/game_profile.ini",
            "[Game]\nId=PORTRAIT_TEST\nName=Portrait Test\nType=1\n[UI]\nProfile=YYCS\nBaseId=THEME\nPreferLocal=0\n") &&
        put(project + "/ini/ui/dialog/headfile.ini", "[PORTRAIT]\n44=face-a.png\n") &&
        put(theme + "/ini/ui/dialog/headfile.ini", "[portrait]\n26=face-a.png\n5=FACE-A.PNG\n7=face-b.png\n01=unmapped.png\n") &&
        QDir().mkpath(project + "/asf/portrait") && QDir().mkpath(theme + "/asf/ui") &&
        image.save(project + "/asf/portrait/face-a.png") &&
        image.save(project + "/asf/portrait/face-b.png") &&
        image.save(project + "/asf/portrait/unmapped.png") &&
        image.save(theme + "/asf/ui/face-a.png"), "create effective portrait and UI table fixtures"))
        return false;

    bool verified = false;
    QTimer::singleShot(0, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto* search = dialog->findChild<QLineEdit*>("resourceFileSearch");
        auto* list = dialog->findChild<QListWidget*>("resourceFileList");
        auto* portraits = dialog->findChild<QPushButton*>("resourceFilePortraitsOnly");
        if (!check(search && list && portraits, "portrait controls are present in the resource picker"))
        {
            dialog->reject();
            return;
        }

        const auto visible = [list]()
        {
            QList<QListWidgetItem*> items;
            for (int row = 0; row < list->count(); ++row)
                if (!list->item(row)->isHidden())
                    items.append(list->item(row));
            return items;
        };
        auto matches = visible();
        list->doItemsLayout();
        bool ok = check(list->viewMode() == QListView::IconMode && matches.size() == 2 &&
            !matches[0]->icon().isNull() && matches[0]->text() == QStringLiteral("编号 5, 26\nface-a.png") &&
            list->visualItemRect(matches[0]).height() > list->iconSize().height() &&
            !matches[1]->icon().isNull() && matches[1]->text() == QStringLiteral("编号 7\nface-b.png"),
            "portrait search shows actual thumbnails and effective UI IDs through the image filter");

        search->setText("face-a.png");
        matches = visible();
        ok = check(list->viewMode() == QListView::ListMode && matches.size() == 2 &&
            matches[0]->text() == "asf/portrait/face-a.png" && matches[0]->icon().isNull() &&
            matches[1]->text() == "asf/ui/face-a.png", "mixed resource search restores the original path list") && ok;

        search->clear();
        portraits->click();
        matches = visible();
        ok = check(list->viewMode() == QListView::IconMode && matches.size() == 3 &&
            matches[2]->text() == QStringLiteral("无编号\nunmapped.png"),
            "portrait filter includes unnumbered assets without inventing ID 1 from key 01") && ok;

        verified = ok;
        if (ok)
        {
            list->setCurrentItem(matches[1]);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Open)->click();
        }
        else
            dialog->reject();
    });
    QString relativePath;
    const QString file = FilePickerHelper::chooseResourceFile(nullptr, project, {}, {"*.png"},
        "asf/portrait/face-", &relativePath);
    return check(verified && file == project + "/asf/portrait/face-b.png" &&
        relativePath == "asf/portrait/face-b.png", "opening a gallery item preserves the exact resource path");
}

bool mapScenes(const QString& collection)
{
    const QString mod = collection + "/mod";
    const QString base = collection + "/base";
    const QString village = "/map/风雪山庄.map";
    const QString arena = "/map/比武台.tmx";
    const QString stage = "/ini/save/fxsz2.npc";
    const auto data = makeEmptyMapBuffer(8, 8);
    MapFileEditor fixture;
    if (!fixture.loadFromBuffer(data.data(), data.size())) return false;
    const auto saved = fixture.saveToBuffer();
    const QByteArray bytes(reinterpret_cast<const char*>(saved.data()), int(saved.size()));
    const QByteArray source = "[head]\nmap=风雪山庄.map\ncount=1\n[npc000]\nName=Guide\nMapX=1\nMapY=1\n";
    if (!check(put(base + "/game_profile.ini", "[Game]\nId=BASE\nType=1\n") &&
        put(mod + "/game_profile.ini", "[Game]\nId=MOD\n[Resource]\nDependencyId=BASE\n") &&
        put(base + village, bytes) && put(base + arena, bytes) &&
        put(base + "/map/xml.tmx", "<?xml version=\"1.0\"?>\n<map/>") &&
        put(base + stage, source) && put(base + "/ini/save/fxsz.npc", source) &&
        put(base + "/ini/save/third.npc", source) &&
        put(mod + "/ini/save/third.npc", "[Head]\nMap=other.map\nCount=0\n") &&
        put(mod + "/ini/save/风雪山庄.npc", "[Head]\nMap=elsewhere.map\nCount=0\n") &&
        put(base + "/ini/save/fxsz1.obj", "[Head]\nMap=map\\风雪山庄.map\nCount=0\n") &&
        put(base + "/ini/save/bwt.npc", "[Head]\nMap=比武台.tmx\nCount=0\n") &&
        put(mod + "/save/game/other.obj", "[Head]\nMap=风雪山庄.map\nCount=0\n"),
        "create inherited map and multiple story phases")) return false;
    auto choose = [](QComboBox* combo, const QString& value)
    {
        const int row = combo->findData(value);
        if (row < 0) return false;
        combo->setCurrentIndex(row);
        combo->activated(row);
        return true;
    };
    MapEditorWindow map;
    map.setAssetsBasePath(mod);
    if (!map.openMapFile(base + village)) return false;
    auto* npcs = map.findChild<QComboBox*>("mapSceneNpcCombo");
    auto* objects = map.findChild<QComboBox*>("mapSceneObjectCombo");
    if (!check(npcs && objects && !map.desktopRunSnapshotBundle().npcListOpen &&
        npcs->findData("ini/save/third.npc") < 0 && npcs->findData("ini/save/风雪山庄.npc") < 0 &&
        objects->currentData() == "ini/save/fxsz1.obj" && choose(npcs, stage.mid(1)) &&
        map.desktopRunSnapshotBundle().currentNpcFilePath == mod + stage,
        "choose the NPC phase and auto-load the unique object from effective headers only")) return false;
    QMetaObject::invokeMethod(&map, "onEntityMoveStarted", Qt::DirectConnection,
        Q_ARG(int, 0), Q_ARG(bool, true), Q_ARG(int, 1), Q_ARG(int, 1));
    map.findChild<MapRenderCanvas*>()->getNpcListRef().at(0).mapX = 4;
    QMetaObject::invokeMethod(&map, "onEntityMoved", Qt::DirectConnection,
        Q_ARG(int, 0), Q_ARG(bool, true), Q_ARG(int, 4), Q_ARG(int, 1));
    QTimer::singleShot(0, []()
    {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Cancel)->click();
    });
    if (!check(choose(npcs, "ini/save/fxsz.npc") && npcs->currentData() == stage.mid(1) &&
        map.hasPendingChanges() && !QFileInfo::exists(mod + stage) && map.saveAllModified() &&
        readRawFile(mod + stage).toLower().contains("mapx=4") && readRawFile(base + stage) == source &&
        !QFileInfo::exists(mod + village) && !QFileInfo::exists(mod + "/ini/save/fxsz1.obj"),
        "cancel replacing a dirty list, then save only the modified NPC override")) return false;
    if (!check(map.openMapFile(base + village) && npcs->currentData() == stage.mid(1) &&
        MapSceneLists::resolve(base, village.mid(1)).selectedNpc.isEmpty(),
        "remember the chosen list only for the edited game and map")) return false;

    if (!check(choose(npcs, "") && map.openMapFile(base + village) &&
        !map.desktopRunSnapshotBundle().npcListOpen && npcs->currentText() == "不加载" &&
        !MapSceneLists::resolve(mod, village.mid(1)).selectedNpc.isNull(),
        "remember an explicit opt-out even for a map with multiple choices")) return false;

    MainWindow main;
    main.show();
    auto* mdi = main.findChild<QMdiArea*>();
    if (!check(main.requestAssetsPathChange(mod) && main.openStartupFileArguments({base + arena}),
        "open an inherited binary TMX via the regular file entry point")) return false;
    auto* editor = qobject_cast<MapEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(editor && editor->currentMapPath() == mod + arena &&
        editor->desktopRunSnapshotBundle().currentNpcFilePath == mod + "/ini/save/bwt.npc" &&
        MapSceneLists::mapForScript(mod, "比武台") == arena.mid(1),
        "preserve TMX identity and its NPC list")) return false;
    QTimer::singleShot(0, []()
    {
        if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget()))
        {
            dialog->setTextValue("bwt");
            dialog->accept();
        }
    });
    if (!check(choose(editor->findChild<QComboBox*>("mapSceneObjectCombo"), "new") &&
        readRawFile(mod + "/ini/save/bwt.obj").contains("Map=比武台.tmx") &&
        editor->desktopRunSnapshotBundle().objectListOpen && !QFileInfo::exists(mod + arena),
        "create a named list for the binary TMX without copying the map")) return false;
    if (!check(main.openStartupFileArguments({base + "/map/xml.tmx"}) &&
        qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget()) &&
        !ContentAuthoring::mapNames(mod).contains("xml"), "XML TMX stays text and is not a playable binary map"))
        return false;
    return main.close();
}

bool playtestEditedScene(const QString& collection)
{
    const QString mod = collection + "/mod";
    const QString base = collection + "/base";
    const QString level = "map/arena.tmx";
    const QString npc = "ini/save/phase.npc";
    const QString obj = "ini/save/chests.obj";
    const QString script = "script/map/arena/start.lua";
    const QString common = "script/common/event.lua";
    const QString other = "script/map/elsewhere/start.lua";
    const auto data = makeEmptyMapBuffer(8, 8);
    MapFileEditor fixture;
    if (!fixture.loadFromBuffer(data.data(), data.size())) return false;
    const auto saved = fixture.saveToBuffer();
    const QByteArray bytes(reinterpret_cast<const char*>(saved.data()), int(saved.size()));
    const QByteArray people("[Head]\nMap=arena.tmx\nCount=1\n[NPC000]\nName=Guide\nMapX=1\nMapY=1\nScriptFile=start.lua\n");
    const QByteArray chests("[Head]\nMap=arena.tmx\nCount=1\n[OBJ000]\nObjName=Chest\nMapX=1\nMapY=1\n");
    const QMap<QString, QByteArray> originals{{level, bytes}, {npc, people}, {obj, chests},
        {script, "-- entry\n"}, {common, "-- shared\n"}, {other, "-- other\n"}};
    if (!put(base + "/game_profile.ini", "[Game]\nId=BASE\nType=1\n") ||
        !put(mod + "/game_profile.ini", "[Game]\nId=STORY\nType=1\n[Resource]\nDependencyId=BASE\n")) return false;
    for (auto i = originals.cbegin(); i != originals.cend(); ++i)
        if (!put(base + '/' + i.key(), i.value())) return false;

    MainWindow window;
    window.show();
    auto* mdi = window.findChild<QMdiArea*>();
    auto* play = window.findChild<QAction*>("desktopRunAction");
    auto config = EditorSettings::create();
    if (!EditorSettings::writeDesktopGameExecutable(config, QCoreApplication::applicationFilePath()) ||
        !window.requestAssetsPathChange(mod)) return false;
    std::optional<PreparedSavedSceneLaunch> launch;
    window.inspectPlaytestLaunch = [&](const auto& prepared) { launch = prepared; };
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, [&]()
    {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        {
            if (box->button(QMessageBox::Discard)) box->button(QMessageBox::Discard)->click();
            else if (box->button(QMessageBox::No)) box->button(QMessageBox::No)->click();
            else
            {
                std::fprintf(stderr, "launch: %s\n", qPrintable(box->text() + box->detailedText()));
                box->reject();
            }
        }
    });
    guard.start(10);
    const auto open = [&](const QString& path) -> QMdiSubWindow*
    {
        return window.openStartupFileArguments({base + '/' + path}) ? mdi->activeSubWindow() : nullptr;
    };
    const auto run = [&](QMdiSubWindow* page)
    {
        launch.reset();
        mdi->setActiveSubWindow(page);
        play->trigger();
        return launch && launch->scene.mapPath == level && launch->scene.npcPath == npc &&
            launch->scene.objectPath == obj;
    };
    const auto overlay = [&](const QString& path)
    {
        if (launch)
            for (const auto& file : launch->overlayFiles)
                if (file.virtualPath == path) return file.bytes;
        return QByteArray();
    };
    auto* listPage = open(npc);
    if (!check(listPage && run(listPage) && launch->scene.entryScriptPath.isEmpty() &&
        !overlay(npc).isEmpty() && overlay(level).isEmpty(),
        "a standalone NPC list plays its binary TMX and object list without a map editor")) return false;
    if (!QMetaObject::invokeMethod(listPage->widget(), "onAddEntry", Qt::DirectConnection)) return false;
    auto* linkedPage = open(level);
    auto* linkedMap = linkedPage ? qobject_cast<MapEditorWindow*>(linkedPage->widget()) : nullptr;
    if (!check(linkedMap && linkedMap->linkedSceneList(true) == npc &&
        linkedMap->currentProjectDocuments().size() == 2 && run(linkedPage) &&
        overlay(npc).toLower().contains("count=2"),
        "opening a map after its NPC list uses the separate editor buffer exactly once")) return false;
    if (!linkedPage->close() || !listPage->close()) return false;
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* mapPage = open(level);
    auto* map = mapPage ? qobject_cast<MapEditorWindow*>(mapPage->widget()) : nullptr;
    if (!check(map && map->currentProjectDocuments().size() == 3, "map and inherited companions open together"))
        return false;
    map->getMapEditorRef().setTileTrap(2, 2, 9);
    QMetaObject::invokeMethod(map, "onTileEdited", Qt::DirectConnection, Q_ARG(int, 2), Q_ARG(int, 2));
    auto* canvas = map->findChild<MapRenderCanvas*>();
    for (bool isNpc : {true, false})
    {
        auto& items = isNpc ? canvas->getNpcListRef() : canvas->getObjectListRef();
        if (items.empty()) return false;
        QMetaObject::invokeMethod(map, "onEntityMoveStarted", Qt::DirectConnection,
            Q_ARG(int, 0), Q_ARG(bool, isNpc), Q_ARG(int, 1), Q_ARG(int, 1));
        const int x = isNpc ? 5 : 6;
        items.at(0).mapX = x;
        QMetaObject::invokeMethod(map, "onEntityMoved", Qt::DirectConnection,
            Q_ARG(int, 0), Q_ARG(bool, isNpc), Q_ARG(int, x), Q_ARG(int, 1));
    }
    QMdiSubWindow* scriptPage = nullptr;
    for (const auto& path : {common, other, script})
    {
        auto* page = open(path);
        auto* text = page ? page->findChild<ScriptEditor*>() : nullptr;
        if (!text) return false;
        text->appendPlainText("-- unsaved " + path);
        if (path == script) scriptPage = page;
    }
    for (auto* page : {mapPage, scriptPage})
    {
        MapFileEditor captured;
        if (!check(run(page) && launch->scene.entryScriptPath == (page == scriptPage ? script : QString()) &&
            launch->overlayFiles.size() == 5 && overlay(npc).contains("MapX=5") && overlay(obj).contains("MapX=6") &&
            overlay(script).contains("unsaved") && overlay(common).contains("unsaved") && overlay(other).isEmpty(),
            "map and script playtests share edited NPC, object and in-scope scripts without another map's script")) return false;
        const auto mapBytes = overlay(level);
        if (!check(captured.loadFromBuffer(reinterpret_cast<const uint8_t*>(mapBytes.constData()), mapBytes.size()) &&
            captured.getTileTrap(2, 2) == 9 && map->hasPendingChanges(),
            "playtest uses the edited map bytes and leaves the draft open")) return false;
    }
    if (!QMetaObject::invokeMethod(map, "onCloseObjectList", Qt::DirectConnection)) return false;
    auto& placed = canvas->getObjectListRef().emplace_back();
    placed.mapX = 3;
    placed.mapY = 4;
    if (!QMetaObject::invokeMethod(map, "onEntityPlaced", Qt::DirectConnection, Q_ARG(int, 0), Q_ARG(bool, false)))
        return false;
    for (auto* page : {mapPage, scriptPage})
    {
        mdi->setActiveSubWindow(page);
        launch.reset();
        play->trigger();
        if (!check(launch && launch->scene.objectPath == "ini/obj/__jxqy_editor_current__/current.obj" &&
            overlay(launch->scene.objectPath).contains("MapX=3") && overlay(obj).isEmpty(),
            "map and script use the newly placed object before its list has a file name")) return false;
    }
    for (auto i = originals.cbegin(); i != originals.cend(); ++i)
        if (!check(readRawFile(base + '/' + i.key()) == i.value() && !QFileInfo::exists(mod + '/' + i.key()),
            "playtest never writes a formal file or creates a local override")) return false;
    config.remove(QString::fromLatin1(EditorSettings::DesktopGameExecutableKey));
    EditorSettings::synchronize(config);
    return window.close();
}

bool crossGameDocuments(const QString& collection)
{
    const QString mod = collection + "/mod";
    const QString base = collection + "/base";
    const QString other = collection + "/other";
    const QString map = "/map/village.map";
    const QString npc = "/ini/save/village.npc";
    const auto data = makeEmptyMapBuffer(8, 8);
    const QByteArray bytes(reinterpret_cast<const char*>(data.data()), int(data.size()));
    if (!check(put(mod + "/game_profile.ini", "[Game]\nId=MY_MOD\nType=1\n[Resource]\nDependencyId=BASE\n") &&
        put(base + "/game_profile.ini", "[Game]\nId=BASE\nType=1\n") &&
        put(other + "/game_profile.ini", "[Game]\nId=OTHER\nType=1\n") &&
        put(base + map, bytes) && put(other + map, bytes) &&
        put(mod + npc, "[Head]\nCount=0\nMap=village.map\n") &&
        put(other + npc, "[Head]\nCount=0\nMap=village.map\n"), "create games with matching map names"))
        return false;

    MainWindow window;
    window.show();
    bool acceptSwitch = false;
    int switchCount = 0;
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, [&]()
    {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        if (box->objectName() == "switchFileGameDialog")
        {
            ++switchCount;
            if (acceptSwitch)
            {
                for (auto* button : box->buttons())
                    if (box->buttonRole(button) == QMessageBox::AcceptRole)
                    {
                        button->click();
                        return;
                    }
            }
        }
        box->reject();
    });
    guard.start(5);
    if (!check(window.requestAssetsPathChange(mod) && !window.openStartupFileArguments({other + map}) &&
        switchCount == 1 && !window.findChild<MapEditorWindow*>(), "cancel before mixing a foreign map and local NPCs"))
        return false;
    if (!check(window.openStartupFileArguments({base + map}), "allow inherited map")) return false;
    auto* editor = window.findChild<MapEditorWindow*>();
    if (!check(editor && editor->currentMapPath() == mod + map, "inherited map is owned by the MOD")) return false;
    editor->getMapEditorRef().setTileObstacle(2, 2, 99);
    QMetaObject::invokeMethod(editor, "onTileEdited", Qt::DirectConnection, Q_ARG(int, 2), Q_ARG(int, 2));
    if (!check(!editor->saveMapFile(other + map) && !editor->saveMapFile(base + map) &&
        editor->hasPendingChanges(), "Save As refuses both foreign games and dependency originals")) return false;
    window.findChild<QAction*>("saveAllAction")->trigger();
    if (!check(!editor->hasPendingChanges() && QFileInfo(mod + map).isFile() &&
        readRawFile(mod + map) != bytes && readRawFile(other + map) == bytes && readRawFile(base + map) == bytes,
        "Save All writes only the current game")) return false;
    acceptSwitch = true;
    if (!check(window.openStartupFileArguments({other + map}) && switchCount == 2,
        "accepting switch opens the file in its game")) return false;
    auto* active = window.findChild<QMdiArea*>()->activeSubWindow();
    auto* switched = active ? qobject_cast<MapEditorWindow*>(active->widget()) : nullptr;
    if (!check(switched && switched->currentAssetsPath() == other &&
        switched->currentMapPath() == other + map && switched->currentProjectDocuments().size() == 2 &&
        switched->currentProjectDocuments().last().filePath == other + npc,
        "map and linked NPC belong to the newly selected game")) return false;
    return window.close();
}

bool inheritedDocumentIdentity(const QString& collection)
{
    const QString mod = collection + "/mod";
    const QString base = collection + "/base";
    const QString other = collection + "/other";
    if (!put(mod + "/game_profile.ini", "[Game]\nId=LOCAL\nType=1\n[Resource]\nDependencyId=BASE\n") ||
        !put(other + "/game_profile.ini", "[Game]\nId=SECOND_MOD\nType=1\n[Resource]\nDependencyId=BASE\n") ||
        !put(base + "/game_profile.ini", "[Game]\nId=BASE\nType=1\n")) return false;
    MainWindow window;
    window.show();
    if (!window.requestAssetsPathChange(mod)) return false;
    auto* mdi = window.findChild<QMdiArea*>();
    auto* recent = window.findChild<QMenu*>("recentFilesMenu");
    for (const QString& path : {QString("/script/common/quest.lua"), QString("/ini/rules.ini")})
    {
        const QByteArray bytes = path.endsWith(".ini") ? "[Init]\nValue=1\n" : "-- original\n";
        const QString source = base + path;
        const QString target = mod + path;
        if (!put(source, bytes) || !window.openStartupFileArguments({source})) return false;
        auto* page = mdi->activeSubWindow();
        auto* editor = page->findChild<ScriptEditor*>();
        if (!editor) return false;
        editor->appendPlainText("-- draft");
        const auto count = mdi->subWindowList().size();
        if (!check(editor->document()->isModified(), "draft is dirty") ||
            !check(window.openStartupFileArguments({source}), "reopen inherited source") ||
            !check(mdi->subWindowList().size() == count && page == mdi->activeSubWindow() &&
                editor->document()->isModified(), "reopening keeps the same dirty tab")) return false;
        QTimer choices;
        bool saveDraft = false;
        bool warning = false;
        QObject::connect(&choices, &QTimer::timeout, [&]()
        {
            auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!dialog) return;
            if (dialog->windowTitle() == "保存更改")
                dialog->button(saveDraft ? QMessageBox::Yes : QMessageBox::Cancel)->click();
            else
            {
                warning = dialog->windowTitle() == "依赖资源已改变";
                dialog->reject();
            }
        });
        choices.start(5);
        if (!check(!window.requestActiveResourcePackChange("SECOND_MOD") && mdi->activeSubWindow() == page &&
            editor->document()->isModified() && !QFileInfo::exists(target), "cancel switching keeps a dirty draft")) return false;
        saveDraft = true;
        if (!put(mod + "/game_profile.ini", "[Game]\nId=LOCAL\nType=1\n") ||
            !check(!window.requestActiveResourcePackChange("SECOND_MOD") && warning && mdi->activeSubWindow() == page &&
                editor->document()->isModified() && !QFileInfo::exists(target) && readRawFile(source) == bytes,
                "changed dependency prevents saving and switching without losing the draft") ||
            !put(mod + "/game_profile.ini", "[Game]\nId=LOCAL\nType=1\n[Resource]\nDependencyId=BASE\n")) return false;
        choices.stop();
        editor->undo();
        window.findChild<QAction*>("saveCurrentContentAction")->trigger();
        if (!check(!QFileInfo::exists(target), "undo to clean and save creates no override")) return false;
        if (!check(window.requestActiveResourcePackChange("SECOND_MOD") &&
            window.requestActiveResourcePackChange("LOCAL") && mdi->activeSubWindow(),
            "restore an inherited document before its first save")) return false;
        page = mdi->activeSubWindow();
        editor = page->findChild<ScriptEditor*>();
        if (!check(editor && !page->property("jxqyDocumentClosed").toBool() && mdi->subWindowList().size() == 1,
            "an immediate round trip restores a live page instead of reusing one pending deletion")) return false;
        editor->appendPlainText("-- local");
        window.findChild<QAction*>("saveAllAction")->trigger();
        if (!check(readRawFile(target).contains("-- local") && readRawFile(source) == bytes &&
            !QFileInfo::exists(other + path) && page->close(), "create only the active MOD override")) return false;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QAction* action = recent->actions().first();
        if (!check(action->data().toString() == target, "recent file tracks the MOD path")) return false;
        action->trigger();
        page = mdi->activeSubWindow();
        if (!check(page && page->findChild<ScriptEditor*>() &&
            page->findChild<ScriptEditor*>()->toPlainText().contains("-- local") && page->close(),
            "recent files reopen the saved version")) return false;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    return window.close();
}

bool manageOverrides(const QString& collection)
{
    const QString game = collection + "/game";
    const QString base = collection + "/base";
    const QString parent = collection + "/parent";
    const QString relative = "ini/quest.ini";
    const QString local = game + "/" + relative;
    const QString source = parent + "/" + relative;
    const QByteArray data("[Init]\nName=Parent\n");
    if (!put(game + "/game_profile.ini", "[Game]\nId=GAME\nType=1\n[Resource]\nDependencyId=PARENT\n") ||
        !put(parent + "/game_profile.ini", "[Game]\nId=PARENT\nType=1\n[Resource]\nDependencyId=BASE\n") ||
        !put(base + "/game_profile.ini", "[Game]\nId=BASE\nType=1\n") ||
        !put(source, data) || !put(base + "/" + relative, "[Init]\nName=Base\n")) return false;
    MainWindow window;
    window.show();
    if (!window.requestAssetsPathChange(game)) return false;
    auto* browser = window.findChild<AssetBrowser*>("projectFileBrowser");
    auto* view = browser->findChild<QTreeView*>("inlineResourceSearchResults");
    auto* model = static_cast<ResourceBrowserModel*>(view->model());
    browser->findChild<QLineEdit*>("searchEdit")->setText(relative);
    bool replaceProvider = false;
    bool prevented = false;
    int discardPrompts = 0;
    auto choose = [&](const QString& operation, bool confirm)
    {
        if (!QTest::qWaitFor([&]()
        {
            return model->isLoaded() && model->findFile(relative).data(Qt::UserRole).toString() ==
                (operation == "copy" ? source : local);
        }))
        {
            std::fprintf(stderr, "Expected %s, model rows %d, loaded %d, current %s\n",
                qPrintable(operation), model->rowCount(), model->isLoaded(),
                qPrintable(model->findFile(relative).data(Qt::UserRole).toString()));
            return false;
        }
        const auto item = model->findFile(relative);
        view->setCurrentIndex(item);
        view->scrollTo(item);
        bool chosen = false;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]()
        {
            if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()))
            {
                for (auto* action : menu->actions())
                {
                    if (action->data().toString() != operation) continue;
                    chosen = true;
                    menu->setActiveAction(action);
                    QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(menu, &key);
                    return;
                }
                menu->close();
            }
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            {
                if (box->windowTitle() == "恢复使用依赖资源" && box->text().contains("parent") &&
                    box->defaultButton() == box->button(QMessageBox::Cancel))
                {
                    if (replaceProvider) QFile::remove(source);
                    if (box->objectName() == "discardResourceChangesDialog")
                    {
                        ++discardPrompts;
                        for (auto* button : box->buttons())
                            if (confirm && button->text() == "放弃修改并恢复依赖")
                            {
                                button->click();
                                return;
                            }
                        box->reject();
                        return;
                    }
                    box->button(confirm ? QMessageBox::Yes : QMessageBox::Cancel)->click();
                }
                else if (box->windowTitle() == "资源操作失败")
                {
                    prevented = true;
                    box->reject();
                }
                else box->reject();
            }
        });
        timer.start(5);
        view->customContextMenuRequested(view->visualRect(item).center());
        return chosen;
    };
    if (!check(choose("copy", false) && readRawFile(local) == data, "manual copy uses nearest provider")) return false;
    if (!check(put(local, "[Init]\nName=Local\n"), "edit local override") ||
        !check(window.openStartupFileArguments({local}), "open local override") ||
        !check(choose("restore", false), "choose restore from the local override menu") ||
        !check(readRawFile(local).contains("Local"), "cancel retains local override")) return false;
    QPointer<ScriptEditor> draft = window.findChild<QMdiArea*>()->activeSubWindow()->findChild<ScriptEditor*>();
    if (!draft) return false;
    draft->appendPlainText("Draft=1");
    if (!check(choose("restore", false) && discardPrompts == 1 && draft &&
        draft->document()->isModified() && !readRawFile(local).contains("Draft"),
        "cancelling a dirty restore keeps the unsaved edit and the original disk file")) return false;
    replaceProvider = true;
    if (!check(choose("restore", true) && prevented && draft && draft->document()->isModified() &&
        draft->toPlainText().contains("Draft") && !readRawFile(local).contains("Draft") && put(source, data),
        "a different next provider cancels restoration without discarding or saving the edit")) return false;
    replaceProvider = false;
    if (!check(choose("restore", true) && discardPrompts == 3 && !QFileInfo::exists(local) && readRawFile(source) == data,
        "confirmed restore moves only the local copy to trash")) return false;
    auto* page = window.findChild<QMdiArea*>()->activeSubWindow();
    return check(page && page->findChild<ScriptEditor*>() &&
        page->findChild<ScriptEditor*>()->toPlainText().contains("Parent") && window.close(),
        "restore reloads the nearest dependency in the open document");
}

bool changeDependencies(const QString& collection)
{
    const QString mod = collection + "/mod";
    const QString a = collection + "/a";
    const QString b = collection + "/b";
    const QString manifest = mod + "/game_profile.ini";
    const QString path = "/script/common/quest.lua";
    const QString ini = "/ini/ui/test.ini";
    const QByteArray initial = "[Game]\nId=MOD\nName=Current\nType=1\n[Resource]\nDependencyId=A\n";
    if (!put(manifest, initial) || !put(a + "/game_profile.ini", "[Game]\nId=A\nName=First\nType=1\n") ||
        !put(b + "/game_profile.ini", "[Game]\nId=B\nName=Second\nType=1\n") ||
        !put(collection + "/cycle/game_profile.ini", "[Game]\nId=CYCLE\n[Resource]\nDependencyId=MOD\n") ||
        !put(collection + "/interface/game_profile.ini", "[Game]\nId=INTERFACE\n[UI]\nBaseId=MOD\n") ||
        !put(collection + "/shared/game_profile.ini", "[Game]\nId=SHARED\n[Resource]\nResourceOnly=1\n") ||
        !put(collection + "/repeat1/game_profile.ini", "[Game]\nId=REPEAT\nType=1\n") ||
        !put(collection + "/repeat2/game_profile.ini", "[Game]\nId=repeat\nType=1\n") ||
        !put(a + path, "-- A\n") || !put(b + path, "-- B\n") ||
        !put(a + ini, "[Init]\nValue=A\n") || !put(b + ini, "[Init]\nValue=B\n")) return false;

    MainWindow window;
    window.show();
    if (!check(window.requestAssetsPathChange(mod) && window.openStartupFileArguments({a + path}) &&
        window.openStartupFileArguments({a + ini}), "open both inherited files in the MOD")) return false;
    auto* mdi = window.findChild<QMdiArea*>();
    auto* browser = window.findChild<AssetBrowser*>("projectFileBrowser");
    auto* scope = browser->findChild<QToolButton*>("localOverridesOnly");
    auto* deps = browser->findChild<QCheckBox*>("includeDependencies");
    auto action = [&](const char* key) { window.findChild<QAction*>(key)->trigger(); };
    auto textPage = [&](const QString& file) -> ScriptEditor*
    {
        for (auto* page : mdi->subWindowList())
        {
            auto* text = qobject_cast<ScriptEditorWindow*>(page->widget());
            if (text && text->currentFilePath() == file) return text->findChild<ScriptEditor*>();
        }
        return nullptr;
    };
    QString warning;
    QStringList selection;
    bool sawShared = false;
    bool acceptSave = false;
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        if (auto* box = qobject_cast<QMessageBox*>(dialog))
        {
            warning = box->windowTitle() + box->text();
            if (acceptSave && (box->windowTitle() == "保存更改" || box->windowTitle() == "缺少游戏依赖"))
            {
                box->button(QMessageBox::Yes)->click();
                return;
            }
        }
        if (auto* list = dialog->findChild<QListWidget*>("dependencyChoices"))
        {
            for (int row = 0; row < list->count(); ++row)
            {
                auto* item = list->item(row);
                const auto id = item->data(Qt::UserRole).toString();
                sawShared |= id == "SHARED";
                if (item->flags().testFlag(Qt::ItemIsUserCheckable) && item->data(Qt::CheckStateRole).isValid())
                    item->setCheckState(selection.contains(id) ? Qt::Checked : Qt::Unchecked);
                else if (selection.contains(id)) list->setCurrentRow(row);
            }
            if (auto* up = dialog->findChild<QPushButton*>("moveDependencyUp"))
            {
                for (int row = 0; row < list->count(); ++row)
                    if (list->item(row)->data(Qt::UserRole) == "SHARED") list->setCurrentRow(row);
                for (int i = list->currentRow(); i > 0; --i) up->click();
            }
            dialog->accept();
            return;
        }
        dialog->reject();
    });
    guard.start(10);
    action("openResourceProfileEditorAction");
    auto* settings = qobject_cast<ResourceProfileEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!settings) return false;
    auto* content = settings->findChild<QLineEdit*>("dependencyIdEdit");
    auto* ui = settings->findChild<QLineEdit*>("uiBaseIdEdit");
    auto* status = settings->findChild<QLabel*>("dependencyStatus");
    if (!check(content && ui && status && textPage(a + path) && textPage(a + ini),
        "both inherited documents and dependency settings are available")) return false;
    for (const auto& invalid : {QString("missing"), QString("mod"), QString("A,a"), QString("CYCLE"), QString("REPEAT")})
    {
        warning.clear();
        content->setText(invalid);
        if (!check((invalid == "CYCLE" ? status->text().contains("循环") : status->text().contains(invalid.section(',', -1), Qt::CaseInsensitive)) &&
            !settings->saveChanges() && !warning.isEmpty() && readRawFile(manifest) == initial,
            "reject or cancel missing, self, duplicate and cyclic dependencies")) return false;
    }
    content->setText("A");
    ui->setText("INTERFACE");
    if (!check(status->text().contains("循环") && !settings->saveChanges() && readRawFile(manifest) == initial,
        "UI cycles use the separate UI dependency chain")) return false;
    selection = {"A"};
    settings->findChild<QPushButton*>("chooseInterfaceDependency")->click();
    selection = {"B", "SHARED"};
    settings->findChild<QPushButton*>("chooseContentDependencies")->click();
    if (!check(sawShared && content->text() == "SHARED,B" && ui->text() == "A",
        "reorder content sources including a shared pack and choose an independent UI provider")) return false;
    QPointer<ScriptEditor> draft = textPage(a + path);
    draft->appendPlainText("-- draft");
    warning.clear();
    if (!check(!settings->saveChanges() && warning.contains("quest.lua") && readRawFile(manifest) == initial &&
        draft && draft->document()->isModified() && !QFileInfo::exists(mod + path),
        "changing providers with unsaved edits keeps both the old profile and the draft")) return false;
    draft->undo();
    if (!check(settings->saveChanges() && textPage(b + path) && !textPage(a + path) &&
        textPage(b + path)->toPlainText().contains("-- B") && textPage(a + ini) &&
        !QFileInfo::exists(mod + path) && window.openStartupFileArguments({b + path}) &&
        mdi->subWindowList().size() == 3, "clean pages follow the new sources without duplicate tabs or overrides"))
        return false;
    action("editProfileTextAction");
    auto* raw = textPage(manifest);
    if (!check(raw, "open the raw profile")) return false;
    raw->selectAll();
    raw->insertPlainText(QString::fromUtf8(initial) + "[UI]\nBaseId=B\n");
    action("saveCurrentContentAction");
    if (!check(textPage(a + path) && textPage(b + ini) && !textPage(b + path) &&
        textPage(b + ini)->toPlainText().contains("Value=B") && !QFileInfo::exists(mod + ini),
        "raw configuration changes also rebind content and UI resources")) return false;
    raw->selectAll();
    raw->insertPlainText("[Game]\nId=MOD\nType=1\n[Resource]\nDependencyId=B,OFFLINE\n");
    warning.clear();
    action("saveCurrentContentAction");
    if (!check(warning.contains("OFFLINE") && !readRawFile(manifest).contains("OFFLINE") &&
        raw->document()->isModified(), "cancel a missing dependency in the raw profile")) return false;
    acceptSave = true;
    deps->setChecked(false);
    scope->setChecked(true);
    if (!check(window.requestActiveResourcePackChange("A") && !scope->isChecked() &&
        deps->isChecked() && deps->isEnabled() && readRawFile(manifest).contains("B,OFFLINE"),
        "confirm an offline dependency while switching games and reset the search scope")) return false;
    if (!check(window.requestActiveResourcePackChange("MOD") && textPage(b + path) && !textPage(a + path) &&
        textPage(b + ini), "a profile saved during switching restores tabs from the new dependency")) return false;
    acceptSave = false;
    auto config = EditorSettings::create();
    if (!EditorSettings::writeDesktopGameExecutable(config, QCoreApplication::applicationFilePath()))
        return false;
    for (const auto* key : {"desktopRunAction", "exportAndroidExternalResourceAction", "publishPackageAction"})
    {
        warning.clear();
        action(key);
        if (!check(warning.contains("请检查游戏依赖") && warning.contains("OFFLINE"),
            "missing provider is shown before playtesting or exporting and cancel stops the operation")) return false;
    }
    config.remove(QString::fromLatin1(EditorSettings::DesktopGameExecutableKey));
    EditorSettings::synchronize(config);
    return window.close();
}

bool preserveProfileDefaults(const QString& game)
{
    const QString manifest = game + "/game_profile.ini";
    if (!put(manifest, "[Game]\nId=NEW_SWORD\nName=Test\nType=2\n; keep\n[Custom]\nKey=unrelated\n"
        "[Features]\nIgnoreRunDisabled=0\n[Release]\nInstalledArtifactCrc32=deadbeef\n")) return false;
    ResourceProfileEditorWindow settings;
    settings.setAssetsBasePath(game);
    auto* name = settings.findChild<QLineEdit*>("profileNameEdit");
    auto* damage = settings.findChild<QSpinBox*>("minimumMagicDamageSpin");
    auto* mode = settings.findChild<QComboBox*>("magicEffectCalculationModeCombo");
    if (!check(name && damage && mode && damage->value() == -1 && mode->currentIndex() == 2,
        "missing combat settings are shown as game defaults")) return false;
    name->setText("Renamed");
    if (!settings.saveChanges()) return false;
    const auto saved = readRawFile(manifest);
    if (!check(saved.contains("Name=Renamed") && saved.contains("; keep") && saved.contains("Key=unrelated") &&
        saved.contains("IgnoreRunDisabled=0") && saved.contains("InstalledArtifactCrc32=deadbeef") &&
        !saved.contains("[Combat]") && !saved.contains("[Save]") && !saved.contains("[LevelUp]") &&
        !saved.contains("UseWav=") && !saved.contains("[Startup]") && !saved.contains("[Title]"),
        "renaming a game leaves defaults, explicit false, receipt and unrelated fields alone")) return false;
    damage->setValue(10);
    mode->setCurrentIndex(0);
    if (!check(settings.saveChanges() && readRawFile(manifest).contains("MagicEffectCalculationMode=ReplaceAttack") &&
        readRawFile(manifest).contains("MinimumMagicDamage=10"), "explicit combat overrides are persisted")) return false;
    damage->setValue(-1);
    mode->setCurrentIndex(2);
    return check(settings.saveChanges() && !readRawFile(manifest).contains("MagicEffectCalculationMode=") &&
        !readRawFile(manifest).contains("MinimumMagicDamage="), "returning to game defaults removes both overrides");
}

bool gameSaveAndExport(const QString& collection)
{
    ProjectManager::instance().closeProject();
    const QString base = collection + "/base";
    const QString first = collection + "/first";
    const QString mod = collection + "/second";
    const QString profile = mod + "/game_profile.ini";
    const QString script = "/script/start.lua";
    const QString ini = "/ini/start.ini";
    if (!check(put(base + "/game_profile.ini", "[Game]\nId=ORIGINAL\nType=1\n") &&
        put(first + "/game_profile.ini", "[Game]\nId=FIRST\nName=First\nType=1\n") &&
        put(profile, "[Game]\nId=SECOND\nName=Second\nVersion=1.0.0\nType=1\n[Resource]\nDependencyId=ORIGINAL\n[Release]\nMinimumEngineVersion=1.0.0\n") &&
        put(first + script, "-- first\n") && put(mod + script, "-- second\n") &&
        put(base + ini, "[Init]\nName=Base\n"), "two games with matching filenames and an inherited INI"))
        return false;

    MainWindow window;
    window.show();
    auto* mdi = window.findChild<QMdiArea*>();
    auto* browser = window.findChild<AssetBrowser*>("projectFileBrowser");
    auto* search = browser->findChild<QLineEdit*>("searchEdit");
    auto* list = browser->findChild<QTreeView*>("inlineResourceSearchResults");
    auto* results = list->model();
    auto* type = browser->findChild<QComboBox*>("filterCombo");
    auto* recent = window.findChild<QMenu*>("recentFilesMenu");
    const auto hasRecent = [&](const QString& file)
    {
        for (auto* action : recent->actions())
            if (action->isVisible() && action->data().toString() == file)
                return true;
        return false;
    };
    if (!check(window.requestAssetsPathChange(first) && window.openStartupFileArguments({first + script}) &&
        hasRecent(first + script), "open the first game and populate its recent files")) return false;
    search->setText("start");
    if (!check(window.requestActiveResourcePackChange("SECOND") && search->text().isEmpty() &&
        !hasRecent(first + script) && window.windowTitle().contains("Second"), "switch resets search, title and recent files"))
        return false;
    search->setText("start");
    if (!check(QTest::qWaitFor([&]() { return results->rowCount() == 2; }),
        "search finds both script and inherited INI")) return false;
    type->setCurrentIndex(3);
    if (!check(results->rowCount() == 1 && results->index(0, 0).data().toString().contains("start.lua"),
        "changing type filters existing search results")) return false;
    type->setCurrentIndex(2);
    if (!check(results->rowCount() == 1 && results->index(0, 0).data().toString().contains("start.ini"),
        "changing type rebuilds the resource index")) return false;
    list->setCurrentIndex(results->index(0, 0));
    QMetaObject::invokeMethod(list, "activated", Q_ARG(QModelIndex, list->currentIndex()));
    auto* text = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(text && !text->isRunnableScript(), "open ordinary dependency INI as text")) return false;
    text->findChild<ScriptEditor*>()->appendPlainText("Changed=1");
    if (!check(text->saveFile() && readRawFile(base + ini) == "[Init]\nName=Base\n" &&
        readRawFile(mod + ini).contains("Changed=1") && text->currentFilePath() == mod + ini,
        "ordinary INI save creates the MOD override and never edits its base")) return false;
    if (!check(QTest::qWaitFor([&]()
        {
            return list->currentIndex().data(Qt::UserRole).toString() == mod + ini;
        }) && search->text() == "start" && type->currentIndex() == 2 &&
        browser->findChild<QLabel*>("resourceDetails")->text().contains("来源：Second"),
        "saving a dependency refreshes the selected source without losing the filter")) return false;

    const QString external = collection + "/notes.txt";
    if (!put(external, "notes\n") || !window.openStartupFileArguments({external})) return false;
    auto* notes = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!notes) return false;
    notes->findChild<ScriptEditor*>()->appendPlainText("unrelated");
    const QString inherited = "/script/inherited.lua";
    if (!put(base + inherited, "-- from base\n") || !window.openStartupFileArguments({base + inherited})) return false;
    auto* inheritedEditor = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!inheritedEditor) return false;
    inheritedEditor->findChild<ScriptEditor*>()->appendPlainText("-- changed");
    if (!check(window.openStartupFileArguments({mod + script}), "open the MOD script")) return false;
    auto* editor = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    editor->findChild<ScriptEditor*>()->appendPlainText("-- pending");
    if (!check(window.openStartupFileArguments({profile}), "open current manifest from file list")) return false;
    auto* settings = qobject_cast<ResourceProfileEditorWindow*>(mdi->activeSubWindow()->widget());
    window.findChild<QAction*>("openResourceProfileEditorAction")->trigger();
    if (!check(settings && window.findChildren<ResourceProfileEditorWindow*>().size() == 1,
        "the manifest and menu share one settings editor")) return false;
    auto* sections = settings->findChild<QTabBar*>("profileSections");
    auto* name = settings->findChild<QLineEdit*>("profileNameEdit");
    auto* version = settings->findChild<QLineEdit*>("profileVersionEdit");
    if (!check(sections && sections->count() == 6 && name->isVisibleTo(settings) &&
        !version->isVisibleTo(settings) && !settings->findChild<QComboBox*>("resourcePackCombo")->isVisibleTo(settings),
        "game settings are grouped and bound to the current game")) return false;
    name->setText("Changed title");
    window.findChild<QAction*>("publishInfoAction")->trigger();
    if (!check(sections->count() == 2 && version->isVisibleTo(settings) && !name->isVisibleTo(settings) &&
        name->text() == "Changed title" && settings->hasPendingChanges() &&
        mdi->activeSubWindow()->widget() == settings, "publish settings share all pending edits")) return false;
    if (!check(settings->saveChanges() && window.windowTitle().contains("Changed title") &&
        browser->findChild<QLabel*>("pathLabel")->text() == "Changed title",
        "saving a display name immediately updates both labels")) return false;

    QString choice;
    bool asked = false, android = false, zip = false, unexpected = false;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        if (dialog->objectName() == "exportPendingChangesDialog")
        {
            auto* message = qobject_cast<QMessageBox*>(dialog);
            asked = message->text().contains("start.lua") && message->text().contains("inherited.lua") &&
                !message->text().contains("notes.txt") && message->defaultButton() == message->button(QMessageBox::Cancel);
            for (auto* button : message->buttons())
                if (button->text() == choice) { button->click(); return; }
        }
        else if (qobject_cast<AndroidExternalResourcePackageDialog*>(dialog))
        {
            for (auto* label : dialog->findChildren<QLabel*>())
                if (QDir::fromNativeSeparators(label->text()).contains(mod)) android = true;
        }
        else if (qobject_cast<QFileDialog*>(dialog))
            zip = true;
        else
            unexpected = true;
        dialog->reject();
    });
    answer.start(10);
    auto* publish = settings->findChild<QPushButton*>("exportOnlinePackageButton");
    publish->click();
    if (!check(asked && !zip && !unexpected && editor->hasUnsavedChanges(),
        "cancel prevents packaging without changing the script")) return false;
    choice = "使用已保存版本";
    asked = false;
    window.findChild<QAction*>("publishPackageAction")->trigger();
    if (!check(asked && zip && !unexpected && editor->hasUnsavedChanges() && readRawFile(mod + script) == "-- second\n",
        "exporting saved bytes leaves pending edits untouched")) return false;
    choice = "保存并继续";
    asked = false;
    window.findChild<QAction*>("exportAndroidExternalResourceAction")->trigger();
    if (!check(asked && android && !unexpected && !editor->hasUnsavedChanges() &&
        readRawFile(mod + script).contains("pending") && readRawFile(first + script) == "-- first\n" &&
        readRawFile(mod + inherited).contains("changed") && readRawFile(base + inherited) == "-- from base\n" &&
        notes->hasUnsavedChanges() && readRawFile(external) == "notes\n",
        "save and continue exports the selected MOD in a multi-game collection")) return false;
    asked = false;
    zip = false;
    window.findChild<QAction*>("publishPackageAction")->trigger();
    if (!check(!asked && zip && notes->hasUnsavedChanges() && readRawFile(external) == "notes\n",
        "external-only edits do not prompt or save when publishing")) return false;
    window.findChild<QAction*>("saveAllAction")->trigger();
    if (!check(!notes->hasUnsavedChanges() && readRawFile(external).contains("unrelated"),
        "the explicit Save All command still saves standalone files")) return false;
    answer.stop();

    ScriptEditorWindow stale(nullptr, ScriptEditorWindow::EditingMode::GenericText);
    stale.setAssetsBasePath(mod);
    if (!stale.openFile(profile)) return false;
    settings->findChild<QLineEdit*>("profileVersionEdit")->setText("1.1.0");
    if (!settings->saveChanges()) return false;
    stale.findChild<ScriptEditor*>()->appendPlainText("; old buffer");
    QTimer::singleShot(0, []()
    {
        if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    return check(!stale.saveFile() && stale.hasUnsavedChanges() && readRawFile(profile).contains("Version=1.1.0") &&
        !readRawFile(profile).contains("old buffer"), "a stale text view cannot silently overwrite newer game settings");
}

bool chooseGame(const QString& gameId)
{
    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    if (!dialog || dialog->objectName() != "gameManagerDialog") return false;
    auto* list = dialog->findChild<QTreeWidget*>("gameList");
    for (int index = 0; index < list->topLevelItemCount(); ++index)
    {
        auto* item = list->topLevelItem(index);
        if (!item->isHidden() && item->data(0, Qt::UserRole).toString() == gameId)
        {
            list->setCurrentItem(item);
            dialog->findChild<QPushButton*>("editSelectedGame")->click();
            return true;
        }
    }
    dialog->reject();
    return false;
}

bool openResourcesWithoutProject(const QString& collection)
{
    const QString game = collection + "/base";
    const QString mod = collection + "/mod";
    QImage portrait(40, 32, QImage::Format_ARGB32);
    portrait.fill(Qt::red);
    if (!check(put(game + "/game_profile.ini", "[Game]\nId=BASE_GAME\nName=Base Game\nType=1\n") &&
        put(mod + "/game_profile.ini", "[Game]\nId=MY_MOD\nName=My Mod\nType=1\n[Resource]\nDependencyId=BASE_GAME\n") &&
         put(game + "/ini/ui/dialog/headfile.ini", "[PORTRAIT]\n26=face.png\n") &&
        put(mod + "/script/check.lua", "-- search needle\n") &&
        put(game + "/script/common/base.lua", "-- search needle in base\n") &&
        put(game + "/script/common/shadow.lua", "-- search needle is shadowed\n") &&
        put(mod + "/script/common/shadow.lua", "-- local version\n") &&
        put(game + "/ini/save/scene.npc", "[Head]\nMap=world.map\nCount=0\n") &&
        QDir().mkpath(game + "/asf/portrait") && portrait.save(game + "/asf/portrait/face.png"),
        "create a directory containing a game and a dependent MOD"))
        return false;

    ProjectManager::instance().closeProject();
    MainWindow window;
    window.show();
    QTimer::singleShot(0, []() { chooseGame("MY_MOD"); });
    auto* explorer = window.findChild<ProjectExplorerWidget*>();
    auto* explorerTabs = window.findChild<QTabWidget*>("projectExplorerTabs");
    if (explorerTabs)
        explorerTabs->setCurrentIndex(1);
    if (!check(window.requestAssetsPathChange(collection) && explorer &&
        explorer->contentRoot() == mod && !ProjectManager::instance().isProjectOpen(),
        "opening a directory lets the user pick a MOD without a project"))
        return false;
    if (!check(explorerTabs && explorerTabs->currentIndex() == 0 &&
        explorerTabs->isTabVisible(0) && !explorerTabs->isTabVisible(1),
        "directory mode opens the selected game's files without displaying the document-list tab"))
        return false;

    const auto* summary = window.findChild<QLabel*>("workspaceGameSummary");
    if (!check(summary && summary->isVisible() && summary->text().contains("Base Game"),
        "the MOD home names the game that provides inherited resources")) return false;
    ProjectSceneDialog sceneDialog({}, mod, {}, &window);
    bool picked = false;
    QTimer::singleShot(0, [&]()
    {
        auto* picker = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!picker) return;
        const auto* files = picker->findChild<QListWidget*>("resourceFileList");
        picked = files && files->count() == 1 && files->item(0)->text() == "ini/save/scene.npc";
        if (picked) picker->accept();
        else picker->reject();
    });
    sceneDialog.findChild<QPushButton*>("projectSceneNpcBrowseButton")->click();
    if (!check(picked && sceneDialog.findChild<QLineEdit*>("projectSceneNpcEdit")->text() == "ini/save/scene.npc" &&
        !QFileInfo::exists(mod + "/ini/save/scene.npc"),
        "playtest scene picker uses a dependency's logical path without copying the file")) return false;

    auto* portraitsButton = explorer->findChild<QPushButton*>("projectDialoguePortraitButton");
    if (!check(portraitsButton && !portraitsButton->isVisible(), "portraits do not occupy a permanent toolbar slot"))
        return false;
    explorer->findChild<QComboBox*>("filterCombo")->setCurrentIndex(1);
    if (!check(portraitsButton->isVisible(), "the image filter offers the portrait gallery")) return false;
    bool portraitsOpened = false;
    QTimer::singleShot(0, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto* list = dialog->findChild<QListWidget*>("resourceFileList");
        portraitsOpened = list && list->viewMode() == QListView::IconMode && list->count() == 1 &&
            list->item(0)->text() == QStringLiteral("编号 26\nface.png") && !list->item(0)->icon().isNull();
        dialog->reject();
    });
    portraitsButton->click();
    bool ok = check(portraitsOpened, "the image filter opens the gallery and reads the dependency's portrait and ID");

    auto* searchScripts = window.findChild<QAction*>("scriptProjectSearchAction");
    auto* playtestSettings = window.findChild<QAction*>("runtimeConfigurationAction");
    auto* playtest = window.findChild<QAction*>("desktopRunAction");
    if (!check(searchScripts && searchScripts->isEnabled() && playtestSettings &&
        playtestSettings->isEnabled() && playtest && playtest->isEnabled(),
        "search and playtest actions are enabled in directory mode")) return false;
    bool foundScript = false;
    QTimer::singleShot(0, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        if (dialog->objectName() == "scriptProjectSearchDialog")
        {
            auto* query = dialog->findChild<QLineEdit*>("scriptProjectSearchQueryEdit");
            auto* replacement = dialog->findChild<QLineEdit*>("scriptProjectSearchReplacementEdit");
            auto* dependencies = dialog->findChild<QCheckBox*>("scriptSearchIncludeDependencies");
            auto* search = dialog->findChild<QPushButton*>("scriptProjectSearchButton");
            auto* replace = dialog->findChild<QPushButton*>("scriptProjectSearchPublishButton");
            auto* results = dialog->findChild<QTableWidget*>("scriptProjectSearchResultTable");
            query->setText("search needle");
            replacement->setText("replacement");
            search->click();
            foundScript = !dependencies->isChecked() && results->rowCount() == 1 && replace->isEnabled();
            dependencies->click();
            foundScript &= results->rowCount() == 0 && !replace->isEnabled();
            search->click();
            foundScript &= results->rowCount() == 2 && results->item(1, 1)->text() == "script/common/base.lua" &&
                results->item(1, 3)->text().contains("只读") &&
                !(results->item(1, 0)->flags() & Qt::ItemIsUserCheckable) &&
                (results->item(0, 0)->flags() & Qt::ItemIsUserCheckable);
            replace->click();
            replacement->setText("changed");
            foundScript &= results->rowCount() == 0 && !replace->isEnabled() &&
                dialog->findChild<QPlainTextEdit*>("scriptProjectSearchAfterPreview")->toPlainText().isEmpty();
            search->click();
            query->setText("new query");
            foundScript &= results->rowCount() == 0 && !replace->isEnabled();
        }
        dialog->reject();
    });
    searchScripts->trigger();
    if (!check(foundScript, "search scope, editable local scripts and stale preview invalidation"))
        return false;
    ScriptProjectSearchOptions searchOptions;
    searchOptions.query = "search needle";
    searchOptions.replacement = "replacement";
    searchOptions.includeDependencies = true;
    const auto report = ScriptProjectSearch::scan(mod, searchOptions);
    const auto inheritedScript = game + "/script/common/base.lua";
    if (!check(report.files.size() == 2 && report.files.last().inherited &&
        !ScriptProjectSearch::publish(mod, report, {mod + "/script/check.lua", inheritedScript}).success &&
        readRawFile(inheritedScript) == "-- search needle in base\n" &&
        readRawFile(mod + "/script/check.lua") == "-- search needle\n" &&
        !QFileInfo::exists(mod + "/script/common/base.lua"),
        "mixed replacement rejects the whole selection and leaves dependency files untouched")) return false;

    window.findChild<QAction*>("openResourceProfileEditorAction")->trigger();
    auto* publishSelection = window.findChild<QComboBox*>("resourcePackCombo");
    ok = check(publishSelection && publishSelection->currentText() == QStringLiteral("My Mod"),
        "publishing starts with the game or MOD selected for editing") && ok;
    MainWindow reopened;
    reopened.show();
    auto* reopenedExplorer = reopened.findChild<ProjectExplorerWidget*>();
    ok = check(reopenedExplorer && reopenedExplorer->contentRoot() == mod &&
        !ProjectManager::instance().isProjectOpen(), "the editor remembers the selected MOD in its own settings") && ok;
    const QString scriptPath = mod + "/script/check.lua";
    if (!check(reopened.openStartupFileArguments({scriptPath}), "open a script in directory mode")) return false;
    auto* script = reopened.findChild<ScriptEditorWindow*>();
    script->insertScriptCall(QStringLiteral("-- saved from directory mode"));
    auto* save = reopened.findChild<QAction*>("saveCurrentContentAction");
    if (!check(save && save->shortcut() == QKeySequence(QKeySequence::Save),
        "the main save action owns the Save shortcut")) return false;
    save->trigger();
    if (!check(readRawFile(scriptPath).contains("saved from directory mode") && reopened.close(),
        "saving the active script writes the intended file and records the open tab")) return false;
    MainWindow resumed;
    resumed.show();
    bool restoredScript = false;
    for (auto* item : resumed.findChildren<ScriptEditorWindow*>())
        restoredScript = restoredScript || item->currentFilePath() == scriptPath;
    ok = check(restoredScript && QDir(collection).entryList({"*.jxqyproj"}, QDir::Files).isEmpty(),
        "directory mode restores the script tab without creating a project file") && ok;
    auto* tabs = resumed.findChild<QMdiArea*>();
    if (!check(tabs && resumed.requestActiveResourcePackChange("BASE_GAME"),
        "a restored MOD directory can switch to its base game")) return false;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (!check(tabs->subWindowList().isEmpty(),
        "switching from a MOD closes the previous directory's document tabs")) return false;
    if (!check(resumed.requestActiveResourcePackChange("MY_MOD") && tabs->activeSubWindow() &&
        qobject_cast<ScriptEditorWindow*>(tabs->activeSubWindow()->widget()) &&
        qobject_cast<ScriptEditorWindow*>(tabs->activeSubWindow()->widget())->currentFilePath() == scriptPath,
        "switching back restores only that directory's documents")) return false;
    return check(window.requestActiveResourcePackChange(QStringLiteral("BASE_GAME")) &&
        explorer->contentRoot() == game && publishSelection &&
        publishSelection->currentText() == QStringLiteral("Base Game"), "switching games updates the file list and the open publishing window") && ok;
}

bool commandForms(const QString& collection)
{
    const QString project = collection + "/project";
    QString error;
    auto& manager = ProjectManager::instance();
    manager.closeProject();
    if (!manager.newProject(collection + "/project.jxqyproj")) return false;
    const QString configuration = collection + "/.jxqy_editor/script_api.json";
    const QByteArray custom = R"JSON({"version":1,"commands":[{"name":"futurepulse","signature":"FuturePulse(text, count)","parameters":[{"id":"text","type":"string","label":"Text"},{"id":"count","type":"integer","default":"7"}]},{"name":"futureimage","parameters":[{"id":"file","type":"string","resourceDirectory":"image/ui","resourceFilters":["*.txt"]}]}]})JSON";
    put(configuration, custom);
    const auto apis = buildScriptApiList(&error);
    const auto found = std::find_if(apis.cbegin(), apis.cend(), [](const ApiInfo& api) { return api.parameterForm.runtimeName == "futurepulse"; });
    if (!check(error.isEmpty() && found != apis.cend() && found->hasParameterForm &&
        ScriptCallTemplate::build(found->parameterForm, {{"text", "a\"b"}, {"count", "7"}}).call == "futurepulse(\"a\\\"b\", 7);",
        "a new configured command builds a typed and escaped call without compiled command registration")) return false;
    ScriptCallDialog dialog(nullptr, project, project + "/script/map/sample/current.lua");
    auto* apisCombo = dialog.findChild<QComboBox*>("scriptCallApiComboBox");
    apisCombo->setCurrentIndex(apisCombo->findData("addmagic"));
    auto* picker = dialog.findChild<QPushButton*>("scriptCallResource_fileName");
    if (!check(picker && picker->isEnabled(), "configured magic argument has a resource picker")) return false;
    QTimer choose;
    QString query = "inherited.ini";
    QObject::connect(&choose, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "resourceFileDialog" && widget->isVisible())
            {
                widget->findChild<QLineEdit*>("resourceFileSearch")->setText(query);
                widget->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Open)->click();
            }
    });
    choose.start(10);
    picker->click();
    choose.stop();
    if (!check(dialog.findChild<QLineEdit*>("scriptCallArgument_fileName")->text() == "inherited.ini", "picker inserts a runtime reference rather than an absolute path")) return false;
    dialog.findChild<QDialogButtonBox*>("scriptCallButtonBox")->button(QDialogButtonBox::Ok)->click();
    if (!check(dialog.generatedCall() == "addmagic(\"inherited.ini\");", "typed dialog produces the real AddMagic argument")) return false;
    apisCombo->setCurrentIndex(apisCombo->findData("futureimage"));
    query = "chosen.txt";
    choose.start(10);
    dialog.findChild<QPushButton*>("scriptCallResource_file")->click();
    choose.stop();
    if (!check(dialog.findChild<QLineEdit*>("scriptCallArgument_file")->text() == "chosen.txt",
        "theme resource arguments retain logical paths rather than escaping to a provider folder")) return false;
    put(configuration, R"({"version":1,"commands":[{"name":"badform","parameters":[{"id":"file","type":"string","resourceDirectory":"../outside"}]}]})");
    loadScriptApiList(defaultScriptApiConfigurationPath(), configuration, &error);
    return check(error.contains("parameters"), "invalid resource paths in command metadata are rejected");
}

bool scriptOpenDirectory(const QString& collection)
{
    ScriptEditorWindow script;
    const QString root = collection + "/project";
    script.setAssetsBasePath(root);
    const QString path = root + "/script/map/sample/current.lua";
    if (!script.openFile(path)) return false;
    QString openedAt;
    QTimer observe;
    QObject::connect(&observe, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* dialog = qobject_cast<QFileDialog*>(widget); dialog && dialog->isVisible())
            { openedAt = dialog->directory().absolutePath(); dialog->reject(); }
    });
    observe.start(10);
    QMetaObject::invokeMethod(&script, "onOpenFile", Qt::DirectConnection);
    observe.stop();
    return check(QDir::cleanPath(openedAt) == QFileInfo(path).absolutePath() && script.currentFilePath() == path,
        "Open Script starts beside the current script and cancelling keeps the document");
}

bool entityListPlaytestTarget(const QString& collection)
{
    ProjectRuntimeConfiguration configuration;
    ProjectScene first;
    first.id = "default";
    first.mapPath = "map/other.map";
    first.npcPath = "ini/save/old.npc";
    first.entryScriptPath = "script/common/unrelated.lua";
    ProjectScene matching = first;
    matching.id = "matching";
    matching.mapPath = "map/sample.map";
    matching.npcPath = "ini/save/old-sample.npc";
    matching.objectPath = "ini/save/sample.obj";
    configuration.defaultSceneId = first.id;
    configuration.scenes = {first, matching};
    const auto target = selectCurrentEntityListTarget(configuration, "ini/save/current.npc", true,
        "map/sample.map", Qt::CaseInsensitive, first.id);
    bool ok = check(target.succeeded() && target.target->mapPath == matching.mapPath &&
        target.target->npcPath == "ini/save/current.npc" && target.target->objectPath == matching.objectPath &&
        target.target->entryScriptPath.isEmpty() && configuration.scenes.first().entryScriptPath == first.entryScriptPath,
        "current NPC list selects its own map environment, replaces the list and skips the saved entry script");
    const auto missing = selectCurrentEntityListTarget(configuration, "ini/save/current.npc", true,
        "map/missing.map", Qt::CaseInsensitive);
    ok = check(!missing.succeeded() && missing.diagnosticCode == "editor_run.current_list.map_scene_missing",
        "an unrelated default map cannot silently stand in for the current list map") && ok;
    const auto object = selectCurrentEntityListTarget(configuration, "ini/save/current.obj", false,
        "map/sample.map", Qt::CaseInsensitive);
    ok = check(object.succeeded() && object.target->objectPath == "ini/save/current.obj" &&
        object.target->npcPath == matching.npcPath, "current object list retains the matching scene NPC list") && ok;

    const QString root = collection + "/project";
    put(root + "/ini/save/current.npc", "[Head]\nMap=sample.map\nCount=0\n");
    put(root + "/ini/save/current.obj", "[Head]\nMap=sample.map\nCount=0\n");
    NpcDataEditorWindow window;
    window.setAssetsBasePath(root);
    if (!window.openNpcFile(root + "/ini/save/current.npc") || !window.openObjectFile(root + "/ini/save/current.obj")) return false;
    auto* tabs = window.findChild<QTabWidget*>("entityTabWidget");
    tabs->setCurrentIndex(0);
    const auto npc = window.currentPlaytestList();
    tabs->setCurrentIndex(1);
    const auto obj = window.currentPlaytestList();
    return check(npc && obj && npc->type == ProjectDocumentType::NpcList && obj->type == ProjectDocumentType::ObjectList &&
        window.currentPlaytestMap() == "sample.map", "the visible entity tab determines the current playtest list") && ok;
}
}

bool manageGamesInDirectory(const QString& collection)
{
    const QString base = collection + "/base";
    const QString mod = collection + "/mod";
    const QString extra = collection + "/extra";
    const QString alternateCollection = collection + "-other";
    const QString alternateGame = alternateCollection + "/game";
    const QString otherMod = alternateCollection + "/mod";
    const QString previousProject = collection + "/old.jxqyproj";
    if (!check(put(base + "/game_profile.ini", "[Game]\nId=MANAGED_BASE\nName=Managed Base\nType=1\n") &&
        put(mod + "/game_profile.ini", "[Game]\nId=MANAGED_MOD\nName=Managed Mod\nType=1\n[UI]\nBaseId=MANAGED_BASE\n") &&
        put(extra + "/game_profile.ini", "[Game]\nId=EXTRA_GAME\nName=Extra Game\nType=1\n") &&
        put(alternateGame + "/game_profile.ini", "[Game]\nId=OTHER_GAME\nType=1\n") &&
        put(otherMod + "/game_profile.ini", "[Game]\nId=OTHER_MOD\nType=1\n") &&
        put(previousProject, "{\"schemaVersion\":1,\"editableAssetsRoot\":\"base\"}"),
        "create games in two resource directories and an old editor project"))
        return false;

    ProjectManager::instance().closeProject();
    auto settings = EditorSettings::create();
    settings.setValue("lastProject", previousProject);
    EditorSettings::synchronize(settings);

    {
        MainWindow window;
        window.show();
        if (!check(!ProjectManager::instance().isProjectOpen() &&
            !window.findChild<QMenu*>("projectFileMenu"),
            "normal startup uses the resource directory workflow"))
            return false;
        QTimer::singleShot(0, [&]() { chooseGame("MANAGED_MOD"); });
        if (!check(window.requestAssetsPathChange(collection) && window.close(),
            "choose and remember a game within an unindexed collection"))
            return false;
    }

    MainWindow window;
    window.show();
    auto* explorer = window.findChild<ProjectExplorerWidget*>();
    auto* select = window.findChild<QAction*>("selectGameAction");
    auto* browse = window.findChild<QAction*>("setAssetsPathAction");
    if (!check(explorer && explorer->contentRoot() == mod && select &&
        select->isEnabled() && browse,
        "reopening remembers the collection and its selected game"))
        return false;

    QTimer::singleShot(0, [&]() { chooseGame("MANAGED_BASE"); });
    select->trigger();
    if (!check(explorer->contentRoot() == base, "switch games in the current collection"))
        return false;

    QString warning;
    bool hasSafeConfirmation = false;
    bool dependencyExplained = false;
    bool addDependencyDuringConfirmation = false;
    const auto modManifest = mod + "/game_profile.ini";
    const auto original = readRawFile(modManifest);
    const auto requestDeletion = [&](bool approve, const QString& path)
    {
        bool requested = false;
        hasSafeConfirmation = false;
        QTimer answer;
        QObject::connect(&answer, &QTimer::timeout, [&]()
        {
            auto* modal = QApplication::activeModalWidget();
            if (modal && modal->objectName() == "gameManagerDialog")
            {
                auto* manager = qobject_cast<QDialog*>(modal);
                auto* remove = manager->findChild<QPushButton*>("removeSelectedGame");
                auto* relationships = manager->findChild<QLabel*>("gameDependencies");
                if (!remove->isEnabled() && relationships && relationships->text().contains("Managed Mod"))
                    dependencyExplained = true;
                if (requested || !remove->isEnabled())
                    manager->reject();
                else
                {
                    requested = true;
                    remove->click();
                }
                return;
            }
            auto* dialog = qobject_cast<QMessageBox*>(modal);
            if (!dialog)
                return;
            for (auto* button : dialog->buttons())
            {
                if (dialog->buttonRole(button) != QMessageBox::DestructiveRole)
                    continue;
                hasSafeConfirmation = dialog->defaultButton() == dialog->button(QMessageBox::Cancel) &&
                    dialog->text().contains(QDir::toNativeSeparators(path));
                if (addDependencyDuringConfirmation)
                    put(modManifest, original + "[Resource]\nDependencyId=EXTRA_GAME\n");
                (approve ? button : dialog->button(QMessageBox::Cancel))->click();
                return;
            }
            warning = dialog->text();
            dialog->accept();
        });
        warning.clear();
        answer.start(10);
        select->trigger();
    };

    requestDeletion(false, base);
    if (!check(dependencyExplained && !hasSafeConfirmation && QFileInfo::exists(base) && explorer->contentRoot() == base,
        "a UI dependency is explained and prevents even offering to delete the base game"))
        return false;

    QTimer::singleShot(0, [&]() { chooseGame("EXTRA_GAME"); });
    select->trigger();
    if (!check(explorer->contentRoot() == extra, "select an unreferenced game to delete"))
        return false;
    requestDeletion(false, extra);
    if (!check(hasSafeConfirmation && QFileInfo::exists(extra) && explorer->contentRoot() == extra,
        "deletion presents the exact folder with Cancel as default")) return false;
    addDependencyDuringConfirmation = true;
    requestDeletion(true, extra);
    if (!check(warning.contains("Managed Mod") && QFileInfo::exists(extra) && explorer->contentRoot() == extra,
        "a new dependency is checked again after deletion is confirmed")) return false;
    addDependencyDuringConfirmation = false;
    dependencyExplained = false;
    requestDeletion(false, extra);
    if (!check(dependencyExplained && !hasSafeConfirmation && put(modManifest, original),
        "the manager also explains and protects content dependencies")) return false;
    requestDeletion(true, extra);
    if (!check(warning.isEmpty() && !QFileInfo::exists(extra) && QFileInfo::exists(base) &&
        QFileInfo::exists(mod) && explorer->contentRoot().isEmpty() && select->isEnabled(),
        "delete only the selected game and keep the collection available"))
        return false;
    {
        MainWindow reopened;
        const auto* restored = reopened.findChild<ProjectExplorerWidget*>();
        const auto* reselect = reopened.findChild<QAction*>("selectGameAction");
        if (!check(restored && restored->contentRoot().isEmpty() && reselect &&
            reselect->isEnabled(), "restart restores the collection after deleting a game"))
            return false;
    }

    QTimer browseDialogs;
    bool openedGamePicker = false;
    QObject::connect(&browseDialogs, &QTimer::timeout, [&]()
    {
        if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
        {
            dialog->setDirectory(alternateCollection);
            static_cast<QDialog*>(dialog)->accept();
        }
        else if (chooseGame("OTHER_MOD"))
        {
            openedGamePicker = true;
        }
    });
    browseDialogs.start(10);
    browse->trigger();
    browseDialogs.stop();
    return check(openedGamePicker && explorer->contentRoot() == otherMod && window.close(),
        "opening a different resource directory asks which game to open again");
}

bool saveInheritedMenuFromWorkspace(const QString& collection)
{
    const QString game = collection + "/game";
    const QString base = collection + "/base";
    const QString entry = "/ini/ui/tooltip/tooltip.menu.ini";
    const QByteArray label("[Init]\nLeft=4\nTop=5\nWidth=100\nHeight=24\nFont=16\n");
    QByteArray menu("[menu]\nname=ToolTip\nwindow=ini/ui/tooltip/window.ini\n");
    int index = 0;
    for (const QString& name : {"name", "cost", "intro1"})
    {
        menu += QString("[component%1]\ntype=Label\nname=%2\nfile=ini/ui/tooltip/%2.ini\n")
            .arg(++index).arg(name).toUtf8();
        if (!put(base + "/ini/ui/tooltip/" + name + ".ini", label)) return false;
    }
    if (!put(game + "/game_profile.ini", "[Game]\nId=CHILD\n[Resource]\nDependencyId=JXQY2\n[UI]\nBaseId=JXQY2\nPreferLocal=1\n") ||
        !put(base + "/game_profile.ini", "[Game]\nId=JXQY2\n[UI]\nProfile=JXQY2\n") ||
        !put(base + "/ini/ui/tooltip/window.ini", "[Init]\nWidth=140\nHeight=100\n") ||
        !put(base + entry, menu)) return false;
    MainWindow window;
    window.show();
    if (!window.requestAssetsPathChange(game)) return false;
    window.findChild<QAction*>("openMenuEditorAction")->trigger();
    auto* page = window.findChild<MenuEditorWindow*>();
    if (!page) return false;
    auto* pages = page->findChild<QComboBox*>("menuPageCombo");
    pages->setCurrentIndex(pages->findData("tooltip"));
    auto* tree = page->findChild<QTreeWidget*>("componentTree");
    tree->setCurrentItem(tree->topLevelItem(1));
    page->findChild<QSpinBox*>("labelFontSpin")->setValue(15);
    window.findChild<QAction*>("saveCurrentContentAction")->trigger();
    return check(page->pageSourcePath() == game + entry && !page->currentProjectDocuments().first().dirty &&
        readRawFile(base + entry) == menu && readRawFile(base + "/ini/ui/tooltip/name.ini") == label &&
        window.close(), "main window resolves inherited menu ownership before acquiring its write lease");
}

bool materialAndInvalidGame(const QString& collection)
{
    auto settings = EditorSettings::create();
    settings.clear();
    EditorSettings::synchronize(settings);
    const QString material = collection + "/material";
    const QString broken = collection + "/broken";
    if (!put(material + "/script/item.lua", "-- material") ||
        !put(broken + "/game_profile.ini", "[Game]\nName=Broken\n")) return false;
    MainWindow window;
    window.show();
    auto action = [&](const char* id) { return window.findChild<QAction*>(id); };
    auto* heading = window.findChild<QLabel*>("workspaceHeading");
    auto* repair = window.findChild<QPushButton*>("home_editProfileTextAction");
    auto* explorer = window.findChild<ProjectExplorerWidget*>();
    auto playable = [&]()
    {
        return action("desktopRunAction")->isEnabled() || action("runtimeConfigurationAction")->isEnabled() ||
            action("publishPackageAction")->isEnabled() || action("openResourceProfileEditorAction")->isEnabled();
    };
    if (!check(window.requestAssetsPathChange(material), "open loose folder") ||
        !check(QTest::qWaitFor([&]() { return heading->text() == "素材目录"; }), "heading shows material folder") ||
        !check(explorer->contentRoot() == material, "explorer shows loose files") ||
        !check(!playable() && !repair->isVisible(), "material folder hides game actions") ||
        !check(action("currentGameAction")->text() == "选择游戏…" && action("openScriptEditorAction")->isEnabled(),
        "loose files remain editable without enabling game operations")) return false;
    if (!check(window.requestAssetsPathChange(broken) && heading->text() == "游戏配置无效" &&
        !playable() && repair->isVisible() && repair->isEnabled(), "invalid profile offers raw repair")) return false;
    repair->click();
    auto* editor = window.findChild<ScriptEditor*>();
    if (!check(editor && editor->toPlainText().contains("Broken"), "repair opens this folder's profile")) return false;
    editor->selectAll();
    editor->insertPlainText("[Game]\nId=FIXED\nName=Repaired\nType=1\n");
    action("saveCurrentContentAction")->trigger();
    return check(!editor->document()->isModified() && action("desktopRunAction")->isEnabled() &&
        action("publishPackageAction")->isEnabled() && action("currentGameAction")->text().contains("Repaired") &&
        window.close(), "repaired profile becomes active immediately");
}

bool createAndImportGames(const QString& collection, const QString& source)
{
    ProjectManager::instance().closeProject();
    auto settings = EditorSettings::create();
    settings.clear();
    EditorSettings::synchronize(settings);
    MainWindow window;
    window.show();
    const auto action = [&](const char* id) { return window.findChild<QAction*>(id); };
    auto* explorer = window.findChild<ProjectExplorerWidget*>();
    auto* play = action("desktopRunAction");
    auto* home = window.findChild<QPushButton*>("home_newGameAction");
    if (!check(!play->isEnabled() && !action("openResourceProfileEditorAction")->isEnabled() &&
        QDir().mkpath(collection) && window.requestAssetsPathChange(collection) &&
        explorer->contentRoot().isEmpty() && home->isVisible() && !play->isEnabled(),
        "an empty collection offers creation without pretending to be a playable game")) return false;

    const auto create = [&](const QString& key, bool basedOnFirst)
    {
        bool validated = false;
        QTimer::singleShot(0, &window, [&]()
        {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "newGameDialog") return;
            auto* id = dialog->findChild<QLineEdit*>("newGameId");
            auto* bases = dialog->findChild<QComboBox*>("newGameBase");
            auto* confirm = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            dialog->findChild<QLineEdit*>("newGameName")->setText("Game " + key);
            id->setText(basedOnFirst ? "first" : "../first");
            validated = !confirm->isEnabled();
            id->setText(key);
            if (basedOnFirst)
            {
                const int index = bases->findText("FIRST", Qt::MatchContains);
                validated &= index > 0 && bases->count() == 2;
                bases->setCurrentIndex(index);
            }
            if (confirm->isEnabled()) confirm->click();
            else dialog->reject();
        });
        if (basedOnFirst) action("newGameAction")->trigger();
        else home->click();
        return validated && explorer->contentRoot() == collection + "/" + key.toLower();
    };
    const auto first = collection + "/first";
    const auto mod = collection + "/derived";
    GameProfile created;
    if (!check(create("FIRST", false) && created.loadFromFile(first + "/game_profile.ini") &&
        created.id == "FIRST" && created.typeDefined && created.type == 3 && created.dependencyId.isEmpty() &&
        created.releaseMetadata.displayVersion == "1.0.0" && created.saveNamespace == "FIRST" &&
        !QFileInfo::exists(collection + "/game_profile.ini") && play->isEnabled(),
        "create a standalone game in a new child directory")) return false;
    const auto original = readRawFile(first + "/game_profile.ini");
    if (!check(put(collection + "/shared/game_profile.ini", "[Game]\nId=SHARED\nType=1\n[Resource]\nResourceOnly=1\n") &&
        create("DERIVED", true) && created.loadFromFile(mod + "/game_profile.ini") &&
        created.dependencyId == "FIRST" && created.uiBaseId == "FIRST" && !created.typeDefined &&
        readRawFile(first + "/game_profile.ini") == original &&
        action("currentGameAction")->text().contains("Game DERIVED"),
        "derived game inherits its base and does not overwrite it")) return false;

    bool filtered = false;
    QTimer::singleShot(0, &window, [&]()
    {
        auto* dialog = QApplication::activeModalWidget();
        auto* list = dialog->findChild<QTreeWidget*>("gameList");
        auto* edit = dialog->findChild<QPushButton*>("editSelectedGame");
        dialog->findChild<QLineEdit*>("gameSearch")->setText("shared");
        filtered = !edit->isEnabled();
        dialog->findChild<QCheckBox*>("showResourceOnly")->setChecked(true);
        filtered &= edit->isEnabled() && !dialog->findChild<QPushButton*>("removeSelectedGame")->isEnabled() &&
            list->currentItem()->data(0, Qt::UserRole).toString() == "SHARED";
        chooseGame("SHARED");
    });
    action("currentGameAction")->trigger();
    if (!check(filtered && explorer->contentRoot() == collection + "/shared" && !play->isEnabled() &&
        !action("runtimeConfigurationAction")->isEnabled() && window.openStartupFileArguments({mod}) &&
        explorer->contentRoot() == mod && play->isEnabled(),
        "search and switch to shared resources without playtesting, then open a game folder")) return false;

    if (!put(source + "/game_profile.ini", "[Game]\nId=INCOMING\nName=Imported\nType=1\n") ||
        !put(source + "/script/start.lua", "-- imported\n") ||
        !put(source + "/save/slot", "private") || !put(source + "/.jxqy_editor/private", "private")) return false;
    bool confirmed = false;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&]()
    {
        auto* modal = QApplication::activeModalWidget();
        if (auto* picker = qobject_cast<QFileDialog*>(modal))
        {
            picker->setDirectory(source);
            static_cast<QDialog*>(picker)->accept();
        }
        else if (auto* message = qobject_cast<QMessageBox*>(modal))
        {
            if (auto* yes = message->button(QMessageBox::Yes))
            {
                confirmed = true;
                yes->click();
            }
            else
            {
                qWarning() << message->text();
                message->reject();
            }
        }
    });
    answer.start(10);
    action("importGameAction")->trigger();
    answer.stop();
    const auto imported = collection + "/" + QFileInfo(source).fileName();
    if (!check(confirmed && explorer->contentRoot() == imported &&
        readRawFile(imported + "/script/start.lua") == "-- imported\n" &&
        !QFileInfo::exists(imported + "/save") && !QFileInfo::exists(imported + "/.jxqy_editor") &&
        readRawFile(source + "/save/slot") == "private",
        "confirmed import copies resources and preserves the source and player data")) return false;

    action("openResourceProfileEditorAction")->trigger();
    action("editProfileTextAction")->trigger();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* mdi = window.findChild<QMdiArea*>();
    auto* text = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(text && text->currentFilePath() == imported + "/game_profile.ini" &&
        mdi->subWindowList().size() == 1, "edit the raw profile without a second settings buffer")) return false;
    auto* raw = text->findChild<ScriptEditor*>();
    raw->selectAll();
    raw->insertPlainText("[Game]\nId=INCOMING\nName=Renamed\nType=1\n");
    action("saveAllAction")->trigger();
    if (!check(!text->hasUnsavedChanges() && action("currentGameAction")->text().contains("Renamed"),
        "save all refreshes the active game identity after raw editing")) return false;
    action("publishInfoAction")->trigger();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return check(mdi->subWindowList().size() == 1 && window.findChild<QLineEdit*>("profileNameEdit") &&
        window.findChild<QLineEdit*>("profileNameEdit")->text() == "Renamed" && window.close(),
        "returning to settings reads the current file");
}

bool checkResourceReferencesFromToolsMenu(const QString& collection)
{
    const QString game = collection + "/game";
    const QString dependency = collection + "/base";
    const QString referencedIni = dependency + "/ini/npcres/shared.ini";
    const QByteArray npcList = "[NPC000]\nNPCIni=shared.ini\n";
    if (!check(put(game + "/game_profile.ini",
            "[Game]\nId=REF_GAME\nType=1\n[Resource]\nDependencyId=REF_BASE,REF_MISSING\n") &&
        put(dependency + "/game_profile.ini", "[Game]\nId=REF_BASE\nType=1\n") &&
        put(referencedIni, "[Init]\nName=Shared NPC\n") &&
        put(game + "/ini/save/example.npc", npcList),
        "create a game, a referenced resource and a missing dependency"))
        return false;

    MainWindow window;
    window.show();
    auto* action = window.findChild<QAction*>("assetReferenceCheckAction");
    const auto* tools = window.findChild<QMenu*>("toolMenu");
    if (!check(action && tools && tools->actions().contains(action) &&
        action->text() == QStringLiteral("错误资源引用检查…") &&
        window.requestAssetsPathChange(game),
        "open the game and find the manual check directly in Tools"))
        return false;

    bool cancel = true;
    bool showedProgress = false;
    bool showedResults = false;
    bool correctResults = false;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, &window, [&]()
    {
        auto* modal = QApplication::activeModalWidget();
        if (auto* progress = qobject_cast<QProgressDialog*>(modal))
        {
            showedProgress = progress->objectName() == QStringLiteral("assetReferenceProgressDialog") &&
                progress->windowModality() == Qt::WindowModal;
            if (cancel)
                progress->close();
        }
        else if (auto* result = qobject_cast<AssetReferenceDialog*>(modal))
        {
            showedResults = true;
            auto* table = result->findChild<QTableWidget*>("assetReferenceTable");
            auto* issuesOnly = result->findChild<QCheckBox*>("assetReferenceIssuesOnlyCheckBox");
            if (table && issuesOnly && issuesOnly->isChecked())
            {
                bool visibleIssue = false;
                int resolvedRow = -1;
                for (int row = 0; row < table->rowCount(); ++row)
                {
                    if (table->item(row, 5)->text() == referencedIni)
                        resolvedRow = row;
                    if (table->item(row, 4)->text().contains("REF_MISSING"))
                        visibleIssue = !table->isRowHidden(row);
                }
                if (resolvedRow >= 0 && table->isRowHidden(resolvedRow))
                {
                    issuesOnly->setChecked(false);
                    correctResults = visibleIssue && !table->isRowHidden(resolvedRow);
                }
            }
            result->reject();
        }
        else if (auto* message = qobject_cast<QMessageBox*>(modal))
            message->reject();
    });
    answer.start(0);
    action->trigger();
    if (!check(showedProgress && !showedResults,
        "the check uses window-modal progress and cancels without showing results"))
        return false;

    cancel = false;
    action->trigger();
    answer.stop();
    return check(showedResults && correctResults &&
        readRawFile(game + "/ini/save/example.npc") == npcList && window.close(),
        "reports dependency issues by default, with resolved references available on demand");
}

bool editorEntryPoints(const QString& root)
{
    const auto data = makeEmptyMapBuffer(8, 8);
    const QByteArray mapBytes(reinterpret_cast<const char*>(data.data()), qsizetype(data.size()));
    const QString first = root + "/map/village.map";
    const QString second = root + "/map/town.map";
    const QString magic = root + "/ini/magic/selected.ini";
    const QString shop = root + "/ini/buy/store.ini";
    const QString script = root + "/script/common/entry.lua";
    if (!check(put(root + "/game_profile.ini", "[Game]\nId=ENTRY_GAME\nName=Entry\nType=1\nVersion=1.0.0\n") &&
        put(first, mapBytes) && put(second, mapBytes) &&
        put(root + "/ini/save/town.npc", "[Head]\nCount=0\n") &&
        put(root + "/ini/magic/another.ini", "[Init]\nName=Other\n") &&
        put(magic, "[Init]\nName=Selected\n") && put(shop, "[Head]\nCount=0\n") &&
        put(root + "/ini/goods/first.ini", "[Init]\nName=First\nKind=0\n") &&
        put(script, "-- entry\n"), "prepare a game with multiple editor targets")) return false;

    ProjectRuntimeConfiguration configuration;
    ProjectScene scene;
    scene.id = "scene";
    scene.name = "Town";
    scene.mapPath = "map/town.map";
    configuration.defaultSceneId = scene.id;
    ProjectScene village = scene;
    village.id = "village";
    village.name = "Village";
    village.mapPath = "map/village.map";
    configuration.scenes = {scene, village};
    const auto gameKey = QCryptographicHash::hash(EditorAssetPath::comparisonKey(root).toUtf8(), QCryptographicHash::Sha256).toHex();
    EditorSettings::create().setValue("gameDirectories/" + gameKey + "/playtest",
        QJsonDocument(QJsonObject{{"runtimeConfiguration", projectRuntimeConfigurationToJson(configuration)}}).toJson());

    MainWindow main;
    main.show();
    if (!check(main.requestAssetsPathChange(root), "enter the editor test game")) return false;
    auto* mdi = main.findChild<QMdiArea*>();
    auto action = [&](const char* name) { return main.findChild<QAction*>(name); };
    auto* save = action("saveCurrentContentAction");
    auto* saveAs = action("saveAsAction");
    auto* saveAll = action("saveAllAction");
    if (!check(mdi && save && saveAs && saveAll, "workspace save actions exist")) return false;
    for (const auto* command : {"newProjectAction", "openProjectAction", "saveProjectAction", "projectSettingsAction"})
        if (!check(!action(command), "removed project commands cannot intercept keyboard shortcuts")) return false;
    const auto* summary = main.findChild<QLabel*>("workspaceGameSummary");
    auto* home = main.findChild<QWidget*>("workspaceHome");
    int shortcuts = 0;
    for (auto* entry : home->findChildren<QPushButton*>())
        if (entry->property("contentEntry").toBool() && entry->isVisible() && entry->isEnabled()) ++shortcuts;
    if (!check(shortcuts == 8 && summary && summary->text().contains("1.0.0") &&
        !home->findChild<QPushButton*>("home_selectGameAction")->isVisible() &&
        !home->findChild<QPushButton*>("home_openResourceProfileEditorAction"),
        "home keeps eight shortcuts and shows the version without duplicate game settings")) return false;
    auto* play = action("desktopRunAction");
    auto* button = main.findChild<QToolButton*>("playtestToolButton");
    auto* target = main.findChild<QLabel*>("desktopRunTargetValueLabel");
    auto* scenes = main.findChild<QComboBox*>("desktopRunSceneComboBox");
    auto* details = main.findChild<QToolButton*>("desktopRunDetailsToggleButton");
    if (!check(play && play->isEnabled() && play->text() == "试玩默认场景" &&
        button && button->defaultAction() == play && button->popupMode() == QToolButton::MenuButtonPopup &&
        button->menu() && scenes && scenes->count() == 2 && target && target->text() == "默认场景：Town" &&
        details && !details->isChecked() && !main.findChild<QToolButton*>("playtestDetailsButton"),
        "the primary playtest action names the default target with details collapsed")) return false;
    auto* choices = button->menu();
    choices->aboutToShow();
    if (!check(choices->actions().size() == 5 && choices->actions().at(1)->data() == village.id &&
        choices->actions().at(1)->text().contains("Village") &&
        choices->actions().contains(action("runtimeConfigurationAction")) &&
        choices->actions().contains(action("runHistoryAction")),
        "the arrow offers named scenes, settings and run history")) return false;
    main.showNormal();
    main.resize(1060, 720);
    QCoreApplication::processEvents();
    const int homeHeight = main.height();
    action("runHistoryAction")->trigger();
    QCoreApplication::processEvents();
    if (!check(main.height() == homeHeight && details->isChecked() && main.findChild<QPushButton*>("desktopRunStartButton")->isHidden() &&
        main.findChild<QPushButton*>("desktopRunStopButton")->isHidden(),
        "history expands on request without duplicate playtest buttons")) return false;
    scenes->setCurrentIndex(1);
    if (!check(play->text() == "试玩所选场景" && target->text() == "所选场景：Village" &&
        main.findChild<QPushButton*>("homePlay")->text() == play->text(),
        "a manual scene selection updates the toolbar, home and summary together")) return false;
    details->setChecked(false);
    action("desktopRunToggleAction")->trigger();
    auto open = [&](const char* command)
    {
        action(command)->trigger();
        QCoreApplication::processEvents();
        return mdi->activeSubWindow() ? mdi->activeSubWindow()->widget() : nullptr;
    };
    auto closePage = [&]()
    {
        const bool closed = mdi->activeSubWindow() && mdi->activeSubWindow()->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return closed;
    };
    auto empty = [&]() { return !save->isEnabled() && !saveAs->isEnabled() && !saveAll->isEnabled(); };
    QString unexpected;
    QString scriptToOpen;
    bool creatingObjectList = false;
    bool creatingMap = false;
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, &main, [&]()
    {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
        {
            if (auto* picker = qobject_cast<QFileDialog*>(dialog); picker && !scriptToOpen.isEmpty())
            {
                picker->selectFile(scriptToOpen);
                scriptToOpen.clear();
                dialog->accept();
                return;
            }
            if (creatingMap && dialog->findChildren<QSpinBox*>().size() == 2)
            {
                dialog->accept();
                return;
            }
            auto* prompt = qobject_cast<QInputDialog*>(dialog);
            if (creatingObjectList && prompt)
            {
                prompt->setTextValue(prompt->comboBoxItems().isEmpty() ? "example" : "town");
                prompt->accept();
                return;
            }
            unexpected = dialog->windowTitle();
            std::fprintf(stderr, "Unexpected editor dialog: %s\n", qPrintable(unexpected));
            dialog->reject();
        }
    });
    guard.start(10);
    auto* map = qobject_cast<MapEditorWindow*>(open("openMapEditorAction"));
    if (!check(map && play->text() == "试玩所选场景" && open("openMapEditorAction") == map && mdi->subWindowList().size() == 1 && empty() &&
        map->findChild<QPushButton*>("openMapButton")->isVisible() &&
        map->findChild<QPushButton*>("newMapButton")->isVisible() &&
        !map->findChild<QMenuBar*>("mapMenuBar")->isVisible(), "one empty map tab with open and new actions")) return false;
    if (!check(main.openStartupFileArguments({first}) && mdi->activeSubWindow()->widget() == map &&
        map->currentMapPath() == first && play->text() == "试玩当前地图" && target->text().contains("village.map") &&
        save->isEnabled() && saveAs->isEnabled() && !saveAll->isEnabled() &&
        !map->findChild<QWidget*>("mapStartPage")->isVisible() && map->findChild<QMenuBar*>("mapMenuBar")->isVisible() &&
        !map->findChild<QMenu*>("mapFileMenu")->actions().contains(map->findChild<QAction*>("actionSaveMap")),
        "opening a map fills the blank page and hands Save to the main toolbar")) return false;

    scenes->setCurrentIndex(0);
    if (!check(play->text() == "试玩当前地图", "changing scene keeps the current map target")) return false;
    auto* dialogue = qobject_cast<DialogueEditorWindow*>(open("openDialogueEditorAction"));
    if (!check(dialogue && dialogue->currentFilePath() == root + "/script/map/village/talk.txt" &&
        !QFileInfo::exists(dialogue->currentFilePath()) && dialogue->findChild<QAction*>("chooseDialogueMapAction") &&
        closePage() && closePage(), "the active map wins over the saved scene without creating a file")) return false;
    dialogue = qobject_cast<DialogueEditorWindow*>(open("openDialogueEditorAction"));
    if (!check(dialogue && dialogue->currentFilePath() == root + "/script/map/town/talk.txt" && empty() &&
        play->text() == "试玩默认场景" && !action("dialoguePlaytestAction")->isVisible() &&
        dialogue->createSection("welcome") && play->text() == "试玩当前对话" &&
        target->text().contains("welcome") && save->isEnabled() && saveAll->isEnabled(),
        "the default scene supplies the map and the first section enables saving")) return false;
    if (!check(dialogue->createSection("next") && target->text().contains("next") &&
        dialogue->selectSection("welcome") && target->text().contains("welcome"),
        "selecting a dialogue section updates the target even without typing")) return false;
    save->trigger();
    if (!check(!saveAll->isEnabled() && readRawFile(dialogue->currentFilePath()).contains("welcome") && closePage(),
        "saving the new section creates the selected map's dialogue")) return false;

    map = qobject_cast<MapEditorWindow*>(open("openMapEditorAction"));
    creatingMap = true;
    map->findChild<QPushButton*>("newMapButton")->click();
    creatingMap = false;
    if (!check(map->getMapEditor().isLoaded() && play->text() == "试玩当前地图" && map->hasPendingChanges() && save->isEnabled() &&
        saveAs->isEnabled() && saveAll->isEnabled() && open("openMapEditorAction") != map &&
        mdi->subWindowList().size() == 2 && !save->isEnabled() && saveAll->isEnabled() && closePage() &&
        map->saveMapFile(root + "/map/new.map") && closePage(),
        "an untitled map stays separate and can be saved while an empty page cannot")) return false;

    auto* npc = qobject_cast<NpcDataEditorWindow*>(open("openNpcDataEditorAction"));
    if (!check(npc && open("openNpcDataEditorAction") == npc && empty() &&
        npc->findChild<QPushButton*>("newEntityListButton")->isVisible() &&
        main.openStartupFileArguments({root + "/ini/save/town.npc"}) && mdi->activeSubWindow()->widget() == npc &&
        play->text() == "试玩当前列表" && target->text().contains("town.npc") &&
        !action("npcPlaytestCurrentListAction") &&
        save->isEnabled() && saveAs->isEnabled(), "the NPC editor reuses only the unused page")) return false;
    npc->findChild<QTabWidget*>("entityTabWidget")->setCurrentIndex(1);
    if (!check(empty() && play->text() == "试玩默认场景" && npc->findChild<QPushButton*>("newEntityListButton")->isVisible(),
        "a blank object list cannot save over the loaded NPC list")) return false;
    const QString newList = root + "/ini/save/example.obj";
    creatingObjectList = true;
    npc->findChild<QPushButton*>("newEntityListButton")->click();
    creatingObjectList = false;
    auto* objects = qobject_cast<NpcDataEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(readRawFile(newList).contains("Count=0") && readRawFile(newList).contains("Map=town.map"),
        "new object list preserves the map binding")) return false;
    if (!check(objects && objects != npc && play->text() == "试玩当前列表" && target->text().contains("example.obj") &&
        save->isEnabled() && objects->findChild<QAction*>("actionAddEntry")->isEnabled(),
        "new object list permits editing without replacing the existing NPC tab")) return false;
    if (!check(closePage() && closePage(), "close the object and NPC tabs")) return false;

    auto activateCatalogEntry = [](QListWidget* list, const QString& target)
    {
        for (int i = 0; list && i < list->count(); ++i)
        {
            auto* item = list->item(i);
            if (item->data(Qt::UserRole).toString() != target) continue;
            list->setCurrentItem(item);
            list->itemActivated(item);
            return true;
        }
        return false;
    };
    auto* spells = qobject_cast<MagicEditorWindow*>(open("openMagicEditorAction"));
    if (!check(spells && empty() && spells->currentFilePath().isEmpty() &&
        play->text() == "试玩默认场景" && !action("magicPlaytestAction")->isVisible() &&
        spells->findChild<QListWidget*>("magicDocumentList")->count() == 2 &&
        activateCatalogEntry(spells->findChild<QListWidget*>("magicDocumentList"), magic) &&
        mdi->activeSubWindow()->widget() == spells && play->text() == "试玩当前武功" && closePage(),
        "first magic visit lists files without picking the first one")) return false;
    spells = qobject_cast<MagicEditorWindow*>(open("openMagicEditorAction"));
    if (!check(spells && spells->currentFilePath() == magic, "reopen the last selected magic")) return false;
    spells->findChild<QLineEdit*>("magicNameEdit")->setText("Updated");
    if (!check(save->isEnabled() && saveAll->isEnabled(), "pending spell fields enable saving")) return false;
    save->trigger();
    if (!check(!saveAll->isEnabled() && readRawFile(magic).contains("Updated") && closePage(),
        "the global action commits pending spell fields")) return false;
    if (!check(QFile::remove(magic), "remove the temporary selected skill")) return false;
    spells = qobject_cast<MagicEditorWindow*>(open("openMagicEditorAction"));
    if (!check(spells && spells->isEmptyEditor() && empty() && closePage(),
        "a vanished selection returns to the list without picking a replacement")) return false;
    auto* goods = qobject_cast<GoodsShopEditorWindow*>(open("openGoodsShopEditorAction"));
    if (!check(goods && empty() && goods->currentFilePath().isEmpty() &&
        activateCatalogEntry(goods->findChild<QListWidget*>("shopDocumentList"), shop) &&
        mdi->activeSubWindow()->widget() == goods && play->text() == "试玩当前商店" &&
        !action("goodsShopPlaytestAction")->isVisible() && closePage(),
        "the empty goods list accepts a shop without a duplicate tab")) return false;
    goods = qobject_cast<GoodsShopEditorWindow*>(open("openGoodsShopEditorAction"));
    if (!check(goods && goods->currentFilePath() == shop &&
        goods->findChild<QTabWidget*>("goodsShopCatalogTabs")->currentIndex() == 1 && closePage(),
        "reopening a shop restores the matching catalog tab")) return false;
    if (!check(main.openStartupFileArguments({root + "/ini/goods/first.ini"}) &&
        play->text() == "试玩当前物品" && closePage(), "goods and shops have distinct playtest targets")) return false;
    auto* image = qobject_cast<ImageEditorWindow*>(open("openImageEditorAction"));
    if (!check(image && play->text() == "试玩默认场景" && open("openImageEditorAction") == image && empty() &&
        !image->findChild<QPushButton*>("saveButton")->isEnabled() &&
        !image->findChild<QPushButton*>("saveAsButton")->isEnabled() && closePage(),
        "the image editor reuses its empty tab with Save disabled")) return false;
    home->findChild<QPushButton*>("home_openScriptEditorAction")->click();
    auto* text = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(text && empty() && play->text() == "试玩默认场景" && text->findChild<QPushButton*>("newScriptButton")->text().contains("新建脚本") &&
        text->findChild<QPushButton*>("openButton")->text().contains("打开脚本") &&
        text->findChild<QToolButton*>("scriptAdvancedDebugButton")->isHidden() &&
        text->findChild<QPushButton*>("editCurrentDialogueButton")->isHidden() &&
        main.openStartupFileArguments({script}) && mdi->activeSubWindow()->widget() == text &&
        play->text() == "试玩当前脚本" && button->menu() == choices,
        "new and open script actions are distinct and an unused page accepts a script")) return false;
    auto* tools = text->findChild<QHBoxLayout*>("toolbarLayout");
    auto* outline = text->findChild<QToolButton*>("outlineToggleButton");
    if (!check(tools && outline && !outline->isChecked() &&
        !text->findChild<QToolButton*>("scriptAdvancedDebugButton")->isHidden() &&
        !text->findChild<QPushButton*>("editCurrentDialogueButton")->isHidden() &&
        tools->indexOf(text->findChild<QToolButton*>("scriptAdvancedDebugButton")) >= 0 &&
        tools->indexOf(text->findChild<QPushButton*>("editCurrentDialogueButton")) >= 0 &&
        text->findChild<QPushButton*>("saveButton")->isHidden() &&
        text->findChild<QPushButton*>("saveAsButton")->isHidden() &&
        text->findChild<QPushButton*>("newScriptButton")->isHidden() &&
        text->findChild<QAction*>("copyScriptAction")->text().contains("复制脚本"),
        "workspace scripts keep one toolbar and use the main Save action")) return false;
    text->insertScriptCall("-- modified");
    if (!check(save->isEnabled() && saveAll->isEnabled(), "script editing enables Save All")) return false;
    const QString otherScript = root + "/script/common/other.lua";
    if (!put(otherScript, "-- other\n")) return false;
    scriptToOpen = otherScript;
    QMetaObject::invokeMethod(text, "onOpenFile", Qt::DirectConnection);
    QCoreApplication::processEvents();
    auto* otherPage = qobject_cast<ScriptEditorWindow*>(mdi->activeSubWindow()->widget());
    if (!check(otherPage && otherPage != text && otherPage->currentFilePath() == otherScript &&
        text->currentFilePath() == script && text->hasUnsavedChanges() && !readRawFile(script).contains("modified") &&
        unexpected.isEmpty() && closePage(), "opening from a script preserves unsaved changes in the original tab")) return false;
    saveAll->trigger();
    if (!check(!saveAll->isEnabled() && readRawFile(script).contains("modified") && unexpected.isEmpty() &&
        closePage(), "Save All updates immediately and valid contexts need no map picker")) return false;
    text = qobject_cast<ScriptEditorWindow*>(open("openScriptEditorAction"));
    if (!check(text && play->text() == "试玩默认场景" && text->insertScriptCall("-- unsaved") &&
        play->text() == "试玩当前脚本" && target->text().contains("未保存脚本") &&
        text->saveAsFile(root + "/script/common/new.lua") && target->text().contains("new.lua") && closePage(),
        "an untitled script becomes playable on its first edit and keeps the target after Save As")) return false;
    const QString other = root + "-other";
    if (!check(put(other + "/game_profile.ini", "[Game]\nId=SECOND_ENTRY_GAME\nType=1\n") &&
        put(other + "/ini/buy/store.ini", "[Head]\nCount=0\n") && main.requestAssetsPathChange(other),
        "switch to a game with an identically named shop")) return false;
    goods = qobject_cast<GoodsShopEditorWindow*>(open("openGoodsShopEditorAction"));
    return check(goods && goods->isEmptyEditor() && empty() && play->text() == "选择地图试玩…" && main.close(),
        "catalog selection belongs only to the game where it was made");
}

int main(int argc, char** argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication application(argc, argv);
    application.setOrganizationName("JXQY-Resource-Workflow-Tests");
    application.setApplicationName("Editor");
    QTemporaryDir work;
    application.setProperty("configFilePath", work.filePath("editor_config.ini"));
    QDir::setCurrent(work.path());
    bool ok = resourceLookupAndPicker(work.path());
    ok = dependencyImageDestination(work.filePath("image-destination")) && ok;
    ok = dialoguePortraitGallery(work.path()) && ok;
    ok = openResourcesWithoutProject(work.filePath("games")) && ok;
    ok = manageGamesInDirectory(work.filePath("managed-games")) && ok;
    ok = createAndImportGames(work.filePath("creation"), work.filePath("import-source")) && ok;
    ok = checkResourceReferencesFromToolsMenu(work.filePath("reference-check")) && ok;
    ok = editorEntryPoints(work.filePath("editor-entries")) && ok;
    ok = commandForms(work.path()) && ok;
    ok = scriptOpenDirectory(work.path()) && ok;
    ok = gameSaveAndExport(work.filePath("export-games")) && ok;
    ok = preserveProfileDefaults(work.filePath("profile-defaults")) && ok;
    ok = check(changeDependencies(work.filePath("dependency-change")), "dependency settings workflow") && ok;
    ok = check(mapScenes(work.filePath("map-scenes")), "map scene workflow") && ok;
    ok = check(playtestEditedScene(work.filePath("playtest-edits")), "scene playtest workflow") && ok;
    ok = crossGameDocuments(work.filePath("cross-game")) && ok;
    ok = inheritedDocumentIdentity(work.filePath("inherited-documents")) && ok;
    ok = manageOverrides(work.filePath("manage-overrides")) && ok;
    ok = materialAndInvalidGame(work.filePath("material-and-invalid")) && ok;
    ok = saveInheritedMenuFromWorkspace(work.filePath("inherited-menu")) && ok;
    ok = entityListPlaytestTarget(work.path()) && ok;
    ProjectManager::instance().closeProject();
    return ok ? 0 : 1;
}
