#include "TestSupport.h"
#include "../core/ContentAuthoring.h"
#include "../core/IMPImageFile.h"
#include "../core/INIFileEditor.h"
#include "../core/MpcImageCache.h"
#include "../ui/ScriptEditorWindow.h"
#include "../ui/NpcDataEditorWindow.h"
#include "../ui/MapEditorWindow.h"
#include "../ui/MapRenderCanvas.h"
#include "../ui/ImageEditorWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QMessageBox>
#include <QTimer>
#include <QDebug>
#include <cstdio>

using namespace TestSupport;

namespace
{
bool fixture(const QString& root)
{
    for (const auto& path : {"map", "ini/save", "script/common", "script/map/first"})
        if (!QDir().mkpath(QDir(root).filePath(path))) return false;
    const auto map = makeEmptyMapBuffer(8, 8);
    return writeUtf8TextFile(root + "/game_profile.ini", "[Game]\nId=AUTHORING_TEST\nName=Authoring\nType=1\nVersion=1.0.0\n") &&
        writeRawFile(root + "/map/first.map", QByteArray(reinterpret_cast<const char*>(map.data()), static_cast<qsizetype>(map.size())));
}

bool scriptsAndLists()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root), "create workflow fixture")) return false;
    QString error;
    NpcDataEditorWindow npc;
    npc.setAssetsBasePath(root);
    const QString list = npc.createContentFile(ProjectDocumentType::NpcList, "people", "first", &error);
    const QString objects = npc.createContentFile(ProjectDocumentType::ObjectList, "objects", "first", &error);
    if (!check(!list.isEmpty() && !objects.isEmpty() && npc.openNpcFile(list, false), "create empty entity documents")) return false;
    if (!check(QMetaObject::invokeMethod(&npc, "onAddEntry", Qt::DirectConnection), "add NPC to new file")) return false;
    npc.findChild<QLineEdit*>("nameEdit")->setText("Test merchant");
    const QString bound = ContentAuthoring::createBindingScript(root, "first", "merchant", error);
    if (!check(!bound.isEmpty() && ContentAuthoring::bindingScript(root, "first.map", "merchant.lua") == bound,
        "create and resolve map script binding")) return false;
    npc.findChild<QLineEdit*>("scriptEdit")->setText("merchant.lua");
    if (!check(npc.saveNpcFileAs(list), "save NPC script binding")) return false;
    const QString listBefore = readUtf8TextFile(list);
    if (!check(listBefore.contains("ScriptFile=merchant.lua") && listBefore.contains("Map=first.map"), "write real map and script fields")) return false;
    if (!check(writeUtf8TextFile(root + "/script/map/first/caller.lua",
        "-- runscript(\"merchant.lua\")\nlocal text=\"merchant.lua\"\nRunScript(\"merchant.lua\")\nRunScirpt(\"merchant.lua\")\nSetNpcScript(\"shop\", \"merchant.lua\")\n"), "write caller")) return false;
    ScriptEditorWindow script;
    script.setAssetsBasePath(root);
    if (!check(script.openFile(bound), "open bound script")) return false;
    script.findChild<ScriptEditor*>()->insertPlainText("say(\"Created and bound\")\n");
    if (!check(script.saveAsFile(bound), "save script edit")) return false;
    auto references = script.currentReferences();
    if (!check(references.occurrences.size() == 4, "typed references include NPC and script calls only")) return false;
    const QString copy = script.createContentFile("merchant-copy", true, &error);
    if (!check(!copy.isEmpty() && readRawFile(copy) == readRawFile(bound), "independent script copy")) return false;
    if (!check(script.renameContentFile("greeting.lua", &error), "rename bound script")) return false;
    if (!check(readUtf8TextFile(list).contains("ScriptFile=greeting.lua") &&
        readUtf8TextFile(root + "/script/map/first/caller.lua").contains("RunScript(\"greeting.lua\")") &&
        readUtf8TextFile(root + "/script/map/first/caller.lua").contains("local text=\"merchant.lua\""),
        "rename only real calls and bindings")) return false;
    if (!check(!script.deleteContentFile(&error) && QFileInfo(script.currentFilePath()).exists(), "referenced script cannot be removed")) return false;
    if (!check(writeUtf8TextFile(root + "/script/common/greeting.lua", "say(\"other\")"), "make duplicate scope")) return false;
    references = script.currentReferences();
    if (!check(references.occurrences.size() == 4, "known map keeps definite references despite common duplicate")) return false;
    if (!check(!ContentAuthoring::createBindingScript(root, "first", "../escape", error).size(), "invalid binding path rejected")) return false;
    if (!check(ContentAuthoring::createBindingScript(root, "first", "greeting", error).isEmpty(), "binding name collision rejected")) return false;
    if (!check(ContentAuthoring::bindingScript(root, "first", "greeting.lua") == script.currentFilePath(), "map script wins over common")) return false;
    if (!check(script.renameContentFile("scoped.lua", &error) && readUtf8TextFile(root + "/script/common/greeting.lua").contains("other"),
        "map-local rename leaves common duplicate unchanged")) return false;
    if (!check(writeUtf8TextFile(script.currentFilePath(), "say(\"outside\")"), "external edit")) return false;
    if (!check(!script.renameContentFile("lost.lua", &error) && readUtf8TextFile(script.currentFilePath()).contains("outside"), "external bytes protected")) return false;
    if (!check(!npc.createContentFile(ProjectDocumentType::NpcList, "people", "first", &error).size(), "entity filename collision protected")) return false;
    return true;
}

bool copyMap()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root) && writeUtf8TextFile(root + "/ini/save/people.npc", "[Head]\nMap=first.map\nCount=0\n") &&
        writeUtf8TextFile(root + "/script/map/first/talk.txt", "[Name]\n[hello]\n1=hello\n"), "create map copy fixture")) return false;
    MapEditorWindow map;
    map.setAssetsBasePath(root);
    if (!check(map.openMapFile(root + "/map/first.map") && map.loadNpcListFromFile(root + "/ini/save/people.npc", false), "open map and loaded NPC file")) return false;
    const QByteArray originalMap = readRawFile(root + "/map/first.map");
    const QByteArray originalList = readRawFile(root + "/ini/save/people.npc");
    QString error;
    map.setCopyPreflight([](const QStringList&, QString& error) { error = "unsaved script"; return false; });
    if (!check(!map.copyMapFile(root + "/map/second.map", &error) && !QFileInfo(root + "/map/second.map").exists(), "map copy preflight leaves originals")) return false;
    map.setCopyPreflight({});
    if (!check(map.copyMapFile(root + "/map/second.map", &error), "copy map with separate loaded list and map scripts")) return false;
    if (!check(readRawFile(root + "/map/first.map") == originalMap && readRawFile(root + "/ini/save/people.npc") == originalList &&
        readUtf8TextFile(root + "/ini/save/second.npc").contains("Map=second.map") &&
        readRawFile(root + "/script/map/second/talk.txt") == readRawFile(root + "/script/map/first/talk.txt"), "copy preserves originals and maps associations")) return false;
    return check(!map.copyMapFile(root + "/map/second.map", &error), "map copy never overwrites existing map");
}

bool imageFrames()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    QImage red(12, 12, QImage::Format_ARGB32); red.fill(Qt::red);
    QImage green(12, 12, QImage::Format_ARGB32); green.fill(Qt::green);
    QImage blue(12, 12, QImage::Format_ARGB32); blue.fill(Qt::blue);
    ImageEditorWindow image;
    image.setAssetsBasePath(directory.path());
    QString error;
    if (!check(image.createImageDocument({red, green, blue}, &error), "create three frame image")) return false;
    if (!check(!image.createImageDocument({QImage()}, &error), "bad image keeps existing document")) return false;
    auto* canvas = image.findChild<ImageListCanvas*>();
    canvas->setSelectedIndices({1}, 1);
    if (!check(QMetaObject::invokeMethod(&image, "onDeleteFrame", Qt::DirectConnection), "remove selected image frame")) return false;
    auto* undo = image.findChild<QUndoStack*>("imageEditUndoStack");
    if (!check(undo && undo->canUndo(), "frame deletion is undoable")) return false;
    undo->undo();
    if (!check(image.saveFileAs(directory.filePath("restored.img")), "save image after undo")) return false;
    IMPImageFile loaded;
    if (!check(loaded.load(directory.filePath("restored.img").toStdString()) && loaded.getImageCount() == 3 &&
        loaded.getFrameImage(1).pixelColor(0, 0) == QColor(Qt::green), "undo restores deleted frame and pixels")) return false;
    undo->redo();
    if (!check(image.saveFileAs(directory.filePath("removed.img")) && loaded.load(directory.filePath("removed.img").toStdString()) &&
        loaded.getImageCount() == 2 && loaded.getFrameImage(1).pixelColor(0, 0) == QColor(Qt::blue), "redo preserves surviving frame order")) return false;
    return check(!image.findChild<QLabel*>("imageFrameNumberHint")->text().isEmpty(), "frame number impact is visible");
}

bool inheritedMapContent()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString base = directory.filePath("base");
    const QString project = directory.filePath("project");
    if (!check(QDir().mkpath(base + "/mpc/map") && fixture(base) && QDir().mkpath(project) &&
        QDir().mkpath(directory.filePath("common")) &&
        writeUtf8TextFile(directory.filePath("resources.ini"), "[Collection]\nCommonPath=common\n") &&
        writeUtf8TextFile(base + "/game_profile.ini", "[Game]\nId=WORKFLOW_BASE\nName=Base\nType=1\nVersion=1.0.0\n") &&
        writeUtf8TextFile(project + "/game_profile.ini", "[Game]\nId=WORKFLOW_PROJECT\nName=Project\nType=1\nVersion=1.0.0\n[Resource]\nDependencyId=WORKFLOW_BASE\n") &&
        writeUtf8TextFile(base + "/ini/save/first.npc", "[Head]\nMap=first.map\nCount=1\n[NPC000]\nName=Merchant\nMapX=1\nMapY=1\n") &&
        writeUtf8TextFile(base + "/ini/save/first.obj", "[Head]\nMap=first.map\nCount=0\n"), "create dependency map fixture")) return false;
    const auto red = makeSinglePixelMpc(QColor(Qt::red));
    const auto blue = makeSinglePixelMpc(QColor(Qt::blue));
    const auto bytes = [](const auto& data) { return QByteArray(reinterpret_cast<const char*>(data.data()), static_cast<qsizetype>(data.size())); };
    if (!check(writeRawFile(base + "/mpc/map/tile.mpc", bytes(red)), "write base texture")) return false;
    MpcImageCache cache;
    cache.setAssetsBasePath(project.toStdString());
    if (!check(cache.getFrameImage("mpc/map/tile.mpc", 0).pixelColor(0, 0) == QColor(Qt::red), "map texture reads dependency")) return false;
    if (!check(QDir().mkpath(project + "/mpc/map") && writeRawFile(project + "/mpc/map/tile.mpc", bytes(blue)) &&
        cache.getFrameImage("mpc/map/tile.mpc", 0).pixelColor(0, 0) == QColor(Qt::blue), "new local texture takes priority without stale cache")) return false;
    QFile::remove(project + "/mpc/map/tile.mpc");
    if (!check(cache.getFrameImage("mpc/map/tile.mpc", 0).pixelColor(0, 0) == QColor(Qt::red) &&
        cache.resolveFilePath("../base/mpc/map/tile.mpc").empty(), "texture fallback and traversal boundary")) return false;
    const QByteArray original = readRawFile(base + "/map/first.map");
    MapEditorWindow map;
    map.setAssetsBasePath(project);
    if (!check(map.openMapFile(base + "/map/first.map") && map.desktopRunSnapshotBundle().currentMapFilePath == project + "/map/first.map",
        "dependency map adopts project save target")) return false;
    map.findChild<QCheckBox*>("mapSaveNpcWithMapCheck")->setChecked(true);
    map.findChild<QCheckBox*>("mapSaveObjectWithMapCheck")->setChecked(true);
    if (!check(map.saveMapFile() && !QFileInfo::exists(project + "/map/first.map") &&
        !QFileInfo::exists(project + "/ini/save/first.npc") && !QFileInfo::exists(project + "/ini/save/first.obj"),
        "viewing an inherited map and saving it unchanged creates no files")) return false;
    const QString npc = "/ini/save/first.npc";
    const QByteArray originalNpc = readRawFile(base + npc);
    QMetaObject::invokeMethod(&map, "onEntityMoveStarted", Qt::DirectConnection,
        Q_ARG(int, 0), Q_ARG(bool, true), Q_ARG(int, 1), Q_ARG(int, 1));
    auto& merchant = map.findChild<MapRenderCanvas*>()->getNpcListRef().at(0);
    merchant.mapX = 3;
    merchant.mapY = 2;
    QMetaObject::invokeMethod(&map, "onEntityMoved", Qt::DirectConnection,
        Q_ARG(int, 0), Q_ARG(bool, true), Q_ARG(int, 3), Q_ARG(int, 2));
    if (!check(map.saveMapFile() && !QFileInfo::exists(project + "/map/first.map") &&
        readRawFile(project + npc).contains("MapX=3") && readRawFile(base + npc) == originalNpc &&
        !QFileInfo::exists(project + "/ini/save/first.obj"), "moving an NPC only writes the NPC list")) return false;
    const auto savedNpc = readRawFile(project + npc);
    map.getMapEditorRef().setTileObstacle(2, 2, 99);
    QMetaObject::invokeMethod(&map, "onTileEdited", Qt::DirectConnection, Q_ARG(int, 2), Q_ARG(int, 2));
    if (!check(map.saveMapFile() && QFileInfo(project + "/map/first.map").isFile() &&
        readRawFile(project + npc) == savedNpc && !QFileInfo::exists(project + "/ini/save/first.obj") &&
        readRawFile(base + "/map/first.map") == original, "only the modified map is overridden")) return false;
    const QString scriptSource = base + "/script/common/inherited.lua";
    const QString scriptTarget = project + "/script/common/inherited.lua";
    const QByteArray originalScript("say(\"base\")\n");
    if (!check(writeRawFile(scriptSource, originalScript), "create inherited script")) return false;
    ScriptEditorWindow script;
    script.setAssetsBasePath(project);
    QString error;
    if (!check(script.openFile(scriptSource) && script.currentFilePath() == scriptSource &&
        !script.renameContentFile("base-renamed.lua", &error), "inherited script keeps actual source identity and protects base rename")) return false;
    if (!check(script.saveFile() && !QFileInfo::exists(scriptTarget), "clean inherited script stays inherited")) return false;
    script.findChild<ScriptEditor*>()->insertPlainText("-- local edit\n");
    if (!check(QMetaObject::invokeMethod(&script, "onSaveFile", Qt::DirectConnection) &&
        script.currentFilePath() == scriptTarget && readRawFile(scriptTarget).contains("-- local edit") &&
        readRawFile(scriptSource) == originalScript, "saving inherited script creates only the project version")) return false;
    return true;
}
}

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    QTemporaryDir work;
    // Game discovery scans sibling directories. Keep fixtures out of the shared system temp root.
    if (!work.isValid() || !QDir::setCurrent(work.path())) return 1;
    application.setProperty("configFilePath", work.filePath("editor_config.ini"));
    bool unexpectedDialog = false;
    QTimer modalGuard;
    QObject::connect(&modalGuard, &QTimer::timeout, &application, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* dialog = qobject_cast<QMessageBox*>(widget); dialog && dialog->isVisible())
            {
                unexpectedDialog = true;
                std::fprintf(stderr, "Unexpected authoring dialog: %s: %s\n", qPrintable(dialog->windowTitle()), qPrintable(dialog->text()));
                dialog->reject();
            }
    });
    modalGuard.start(50);
    std::fprintf(stderr, "workflow: scripts and lists\n");
    bool ok = scriptsAndLists();
    std::fprintf(stderr, "workflow: map copy\n");
    ok = copyMap() && ok;
    std::fprintf(stderr, "workflow: image frames\n");
    ok = imageFrames() && ok;
    std::fprintf(stderr, "workflow: inherited map content\n");
    ok = inheritedMapContent() && ok;
    return ok && !unexpectedDialog ? 0 : 1;
}
