#include "TestSupport.h"
#include "../core/ContentAuthoring.h"
#include "../core/DurableFileTransaction.h"
#include "../core/EditorFileState.h"
#include "../ui/EntityPropertyDialog.h"
#include "../ui/AssetBrowser.h"
#include "../ui/DialogueEditorWindow.h"
#include "../ui/GoodsShopEditorWindow.h"
#include "../ui/ImageEditorWindow.h"
#include "../ui/MagicEditorWindow.h"
#include "../ui/MainWindow.h"
#include "../ui/MapEditorWindow.h"
#include "../ui/MapRenderCanvas.h"
#include "../ui/NpcDataEditorWindow.h"
#include "../ui/ScriptEditorWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QtCore/qtestsupport_core.h>
#include <QTreeView>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QMdiArea>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QSpinBox>
#include <QTimer>
#include <QUndoStack>
#include <cstdio>

using namespace TestSupport;
namespace
{
QString expectedWarning;
int warningCount = 0;
bool allowRelatedSave = false;
bool allowOverwrite = false;
bool unexpectedDialog = false;

bool fixture(const QString& root)
{
    for (const auto& path : {"map", "ini/save", "script/common", "script/map/first", "script/map/second"})
        if (!QDir().mkpath(QDir(root).filePath(path))) return false;
    const auto map = makeEmptyMapBuffer(8, 8);
    return writeUtf8TextFile(root + "/game_profile.ini", "[Game]\nId=CONSISTENCY_TEST\nName=Consistency\nType=1\nVersion=1.0.0\n") &&
        writeRawFile(root + "/map/first.map", QByteArray(reinterpret_cast<const char*>(map.data()), static_cast<qsizetype>(map.size()))) &&
        writeUtf8TextFile(root + "/ini/save/first.npc", "[Head]\nMap=first.map\nCount=1\n[NPC000]\nName=Merchant\nScriptFile=hello.lua\nMapX=2\nMapY=2\n") &&
        writeUtf8TextFile(root + "/ini/save/first.obj", "[Head]\nMap=first.map\nCount=0\n") &&
        writeUtf8TextFile(root + "/script/map/first/hello.lua", "say(\"hello\")\n");
}

bool openedBytesGuard()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString source = directory.filePath("source");
    const QString target = directory.filePath("target");
    const QString temp = directory.filePath("staged");
    writeRawFile(source, "original");
    writeRawFile(temp, "edit");
    const auto state = EditorFileState::read(source, target);
    auto rejected = [&](const char* label)
    {
        DurableFileTransaction transaction(directory.path());
        EditorFileState saved;
        QString error;
        return check(!state.prepareWrite(transaction, target, temp, saved, error) && !error.isEmpty(), label);
    };
    writeRawFile(source, "external");
    if (!rejected("source modified after open is protected")) return false;
    QFile::remove(source);
    if (!rejected("source deleted after open is protected")) return false;
    writeRawFile(source, "original");
    writeRawFile(target, "new local override");
    if (!rejected("new local override after open is protected")) return false;
    QFile::remove(target);
    EditorFileState saved;
    QString error;
    {
        DurableFileTransaction transaction(directory.path());
        if (!check(state.prepareWrite(transaction, target, temp, saved, error), "stage inherited edit")) return false;
        writeRawFile(target, "racing writer");
        if (!check(!transaction.commit(error) && readRawFile(target) == "racing writer", "publish rechecks target after staging")) return false;
    }
    writeRawFile(temp, "copy");
    const QString copy = directory.filePath("copy");
    DurableFileTransaction copyTransaction(directory.path());
    return check(state.forSave(copy).prepareWrite(copyTransaction, copy, temp, saved, error) && copyTransaction.commit(error) &&
        readRawFile(copy) == "copy", "save as preserves edits after conflict");
}

bool imageAndEntitySaving()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root), "create save fixture")) return false;
    ImageEditorWindow image;
    image.setAssetsBasePath(root);
    QImage red(4, 4, QImage::Format_ARGB32); red.fill(Qt::red);
    const QString imagePath = directory.filePath("test.img");
    if (!check(image.createImageDocument({red, red}) && image.saveFileAs(imagePath), "save initial image")) return false;
    QMetaObject::invokeMethod(&image, "onDuplicateFrames", Qt::DirectConnection);
    auto* undo = image.findChild<QUndoStack*>("imageEditUndoStack");
    if (!check(undo && undo->canUndo() && !undo->isClean(), "image has pending undoable edit")) return false;
    auto* interval = image.findChild<QSpinBox*>("intervalSpinBox");
    auto* directions = image.findChild<QSpinBox*>("directionSpinBox");
    if (!check(interval && directions && interval->value() == 80 && directions->value() == 1,
        "new image shows its actual timing and directions")) return false;
    interval->setValue(120);
    directions->setValue(3);
    undo->undo();
    undo->undo();
    if (!check(interval->value() == 80 && directions->value() == 1 && undo->canUndo(),
        "timing edits undo without clearing earlier frame history")) return false;
    undo->redo();
    undo->redo();
    if (!check(interval->value() == 120 && directions->value() == 3,
        "redo restores edited timing and directions")) return false;
    const int undoIndex = undo->index();
    writeRawFile(imagePath, "outside image bytes");
    expectedWarning = "其它程序";
    const int before = warningCount;
    QMetaObject::invokeMethod(&image, "onSaveFile", Qt::DirectConnection);
    expectedWarning.clear();
    if (!check(warningCount == before + 1 && readRawFile(imagePath) == "outside image bytes" &&
        undo->index() == undoIndex && !undo->isClean(), "image conflict keeps external bytes and undo state")) return false;
    if (!check(image.saveFileAs(directory.filePath("recovered.img")) && undo->isClean(), "image save as recovers pending frames")) return false;
    QMetaObject::invokeMethod(&image, "onDuplicateFrames", Qt::DirectConnection);
    writeRawFile(directory.filePath("recovered.img"), "outside recovered image");
    allowOverwrite = true;
    QMetaObject::invokeMethod(&image, "onSaveFile", Qt::DirectConnection);
    allowOverwrite = false;
    if (!check(undo->isClean() && readRawFile(directory.filePath("recovered.img")).startsWith("IMG File Ver1.0") &&
        readRawFile(imagePath) == "outside image bytes", "explicit image overwrite saves current edits and keeps the other external file")) return false;

    NpcDataEditorWindow npc;
    npc.setAssetsBasePath(root);
    const QString npcPath = root + "/ini/save/first.npc";
    if (!check(npc.openNpcFile(npcPath, false), "open standalone NPC")) return false;
    npc.findChild<QLineEdit*>("nameEdit")->setText("Pending merchant");
    const QByteArray outside("[Head]\nMap=first.map\nCount=0\n; external\n");
    writeRawFile(npcPath, outside);
    expectedWarning = "其它程序";
    const bool saved = npc.saveNpcFileAs(npcPath);
    expectedWarning.clear();
    if (!check(!saved && readRawFile(npcPath) == outside && npc.currentProjectDocuments().first().dirty &&
        npc.findChild<QLineEdit*>("nameEdit")->text() == "Pending merchant", "NPC conflict retains input and dirty flag")) return false;
    if (!check(npc.saveNpcFileAs(root + "/ini/save/recovered.npc") &&
        readRawFile(root + "/ini/save/recovered.npc").contains("Name=Pending merchant"), "NPC save as preserves pending entity")) return false;
    npc.findChild<QLineEdit*>("nameEdit")->setText("Overwrite merchant");
    writeRawFile(root + "/ini/save/recovered.npc", outside);
    allowOverwrite = true;
    const bool overwritten = npc.saveNpcFileAs(root + "/ini/save/recovered.npc");
    allowOverwrite = false;
    return check(overwritten && readRawFile(root + "/ini/save/recovered.npc").contains("Name=Overwrite merchant") &&
        !npc.currentProjectDocuments().first().dirty, "explicit NPC overwrite saves current input and establishes a clean point");
}

bool overwriteConfirmationStillChecksPublication()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString path = directory.filePath("target");
    const QString staged = directory.filePath("staged");
    writeRawFile(path, "opened");
    const auto opened = EditorFileState::read(path, path);
    writeRawFile(path, "outside");
    writeRawFile(staged, "current edit");
    EditorFileState saved;
    QString error;
    {
        DurableFileTransaction transaction(directory.path());
        if (!check(!opened.prepareWrite(transaction, path, staged, saved, error,
            [](const QStringList&) { return false; }) && error.isEmpty() && readRawFile(path) == "outside",
            "cancelled overwrite keeps external bytes without another error dialog")) return false;
    }
    {
        DurableFileTransaction transaction(directory.path());
        if (!check(opened.prepareWrite(transaction, path, staged, saved, error, [&](const QStringList& paths)
            {
                writeRawFile(path, "later outside write");
                return paths.contains(path);
            }) && !transaction.commit(error) && readRawFile(path) == "later outside write",
            "overwrite approval never bypasses a later publication race")) return false;
    }
    writeRawFile(staged, "current edit");
    {
        DurableFileTransaction transaction(directory.path());
        if (!check(opened.prepareWrite(transaction, path, staged, saved, error,
            [](const QStringList&) { return true; }) && transaction.commit(error) && readRawFile(path) == "current edit",
            "explicit overwrite rebases only this save to the approved version")) return false;
    }
    QFile::remove(path);
    writeRawFile(staged, "recreated edit");
    DurableFileTransaction transaction(directory.path());
    return check(saved.prepareWrite(transaction, path, staged, saved, error,
        [](const QStringList&) { return true; }) && transaction.commit(error) && readRawFile(path) == "recreated edit",
        "confirmed save can recreate an externally deleted target");
}

bool typedContentOverwrite()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root), "create typed overwrite fixture")) return false;
    auto verify = [&](const QString& path, const QByteArray& expected, const std::function<bool()>& save)
    {
        std::fprintf(stderr, "Overwrite content: %s\n", qPrintable(path));
        std::fflush(stderr);
        const QByteArray outside = expected + "\n-- outside change\n";
        writeRawFile(path, outside);
        expectedWarning = "其它程序";
        const bool cancelled = !save();
        expectedWarning.clear();
        if (!check(cancelled && readRawFile(path) == outside, "cancel typed overwrite retains outside bytes")) return false;
        allowOverwrite = true;
        const bool overwritten = save();
        allowOverwrite = false;
        return check(overwritten && readRawFile(path) == expected, "confirmed typed overwrite saves the current document");
    };
    ScriptEditorWindow script;
    script.setAssetsBasePath(root);
    const QString scriptPath = root + "/script/map/first/hello.lua";
    if (!script.openFile(scriptPath)) return false;
    script.findChild<ScriptEditor*>()->insertPlainText("-- current edit\n");
    if (!verify(scriptPath, script.desktopRunDocumentSnapshot().bytes, [&]() { return script.saveFile(); })) return false;

    MagicEditorWindow magic;
    magic.setAssetsBasePath(root);
    QString error;
    const QString magicPath = magic.createMagicFile("Overwrite magic", false, &error);
    if (magicPath.isEmpty() || !magic.openFile(magicPath)) return false;
    magic.findChild<QLineEdit*>("magicNameEdit")->setText("Edited magic");
    if (!verify(magicPath, magic.desktopRunDocumentSnapshot().bytes, [&]() { return magic.saveFile(); })) return false;

    GoodsShopEditorWindow goods;
    goods.setAssetsBasePath(root);
    for (const auto kind : {ContentKind::Goods, ContentKind::Shop})
    {
        const QString path = goods.createContentFile(kind, "Overwrite content", false, &error);
        if (path.isEmpty() || !goods.openFile(path)) return false;
        if (!verify(path, goods.desktopRunDocumentSnapshot().bytes, [&]() { return goods.saveFile(); })) return false;
    }

    const QString talkPath = root + "/script/map/first/talk.txt";
    writeRawFile(talkPath, "[Name]\n1=Merchant\n");
    DialogueEditorWindow dialogue;
    dialogue.setAssetsBasePath(root);
    if (!dialogue.openFile(talkPath) || !dialogue.createSection("greeting", false, &error)) return false;
    return verify(talkPath, dialogue.desktopRunDocumentSnapshot().bytes, [&]() { return dialogue.saveFile(); });
}

bool mapGroupSaving()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root), "create map save fixture")) return false;
    MapEditorWindow map;
    map.setAssetsBasePath(root);
    const QString mapPath = root + "/map/first.map";
    const QString npcPath = root + "/ini/save/first.npc";
    const QString objectPath = root + "/ini/save/first.obj";
    const QString runtimePath = root + "/save/game/first.npc";
    const QByteArray runtimeNpc = QByteArray(readRawFile(npcPath)).replace("Merchant", "Runtime NPC");
    if (!check(QDir().mkpath(QFileInfo(runtimePath).path()) && writeRawFile(runtimePath, runtimeNpc) &&
        map.openMapFile(mapPath), "open map when a runtime list also exists")) return false;
    const auto documents = map.currentProjectDocuments();
    if (!check(std::any_of(documents.cbegin(), documents.cend(), [&](const auto& document)
        { return document.type == ProjectDocumentType::NpcList && document.filePath == npcPath; }),
        "the map editor loads the new-game NPC list before runtime data")) return false;
    map.findChild<QCheckBox*>("mapSaveNpcWithMapCheck")->setChecked(true);
    map.findChild<QCheckBox*>("mapSaveObjectWithMapCheck")->setChecked(true);
    map.getMapEditorRef().setTileTrap(0, 0, 11);
    const QByteArray originalMap = readRawFile(mapPath);
    const QByteArray originalObjects = readRawFile(objectPath);
    writeRawFile(npcPath, "external NPC");
    expectedWarning = "其它程序";
    const bool saved = map.saveMapFile();
    expectedWarning.clear();
    if (!check(!saved && readRawFile(mapPath) == originalMap && readRawFile(objectPath) == originalObjects &&
        readRawFile(npcPath) == "external NPC" && map.getMapEditor().getTileTrap(0, 0) == 11,
        "one stale list prevents publishing entire map group without clearing memory")) return false;
    allowOverwrite = true;
    const bool overwritten = map.saveMapFile();
    allowOverwrite = false;
    if (!check(overwritten && readRawFile(mapPath) != originalMap && readRawFile(npcPath).contains("Merchant"),
        "confirmed stale list permits the complete map group to save")) return false;
    const QByteArray savedMap = readRawFile(mapPath);
    if (!writeRawFile(objectPath, "external unchanged list"))
        return false;
    QMetaObject::invokeMethod(&map, "onTileAboutToBeEdited", Q_ARG(int, 0), Q_ARG(int, 0));
    map.getMapEditorRef().setTileTrap(0, 0, 12);
    QMetaObject::invokeMethod(&map, "onTileEdited", Q_ARG(int, 0), Q_ARG(int, 0));
    return check(map.saveAllModified() && readRawFile(mapPath) != savedMap &&
        readRawFile(objectPath) == "external unchanged list" && readRawFile(runtimePath) == runtimeNpc,
        "save all writes the edited map and leaves clean companion files and runtime data alone");
}

bool inheritedDocumentsAndGroupSave()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString base = directory.filePath("base");
    const QString project = directory.filePath("project");
    if (!check(fixture(base) && QDir().mkpath(project) && QDir().mkpath(directory.filePath("common")) &&
        writeUtf8TextFile(directory.filePath("resources.ini"), "[Collection]\nCommonPath=common\n") &&
        writeUtf8TextFile(project + "/game_profile.ini", "[Game]\nId=LOCAL_TEST\nName=Local\nType=1\nVersion=1.0.0\n[Resource]\nDependencyId=CONSISTENCY_TEST\n") &&
        QDir().mkpath(base + "/ini/npcres") && writeUtf8TextFile(base + "/ini/npcres/person.ini", "[Stand]\nImage=person.mpc\n"),
        "create inherited standalone documents")) return false;
    const QString npcPath = base + "/ini/save/first.npc";
    const QString objectPath = base + "/ini/save/first.obj";
    const QByteArray originalNpc = readRawFile(npcPath);
    const QByteArray originalObject = readRawFile(objectPath);
    NpcDataEditorWindow npc;
    npc.setAssetsBasePath(project);
    if (!check(npc.openNpcFile(npcPath, false) && npc.openObjectFile(objectPath, false) &&
        npc.openNpcResourceFile(base + "/ini/npcres/person.ini", false), "open inherited standalone lists and resource")) return false;
    npc.findChild<QLineEdit*>("npcResourceImageEdit")->setText("changed.mpc");
    if (!check(npc.saveContentDocument(project + "/ini/npcres/person.ini") &&
        readRawFile(base + "/ini/npcres/person.ini").contains("person.mpc") &&
        readRawFile(project + "/ini/npcres/person.ini").contains("changed.mpc"), "resource ordinary save creates only project version")) return false;
    if (!check(npc.saveContentDocument(project + "/ini/save/first.npc") && npc.saveContentDocument(project + "/ini/save/first.obj") &&
        !QFileInfo::exists(project + "/ini/save/first.npc") && !QFileInfo::exists(project + "/ini/save/first.obj") &&
        readRawFile(npcPath) == originalNpc && readRawFile(objectPath) == originalObject, "unchanged lists stay inherited")) return false;
    // Reloading the changed NPC list must not discard pending input in another document.
    npc.findChild<QLineEdit*>("npcResourceImageEdit")->setText("pending.mpc");
    if (!check(QDir().mkpath(project + "/ini/save") &&
        writeRawFile(project + "/ini/save/first.npc", originalNpc + "; refreshed\n"), "external NPC override")) return false;
    if (!check(npc.reloadContentDocument(project + "/ini/save/first.npc") &&
        npc.findChild<QLineEdit*>("npcResourceImageEdit")->text() == "pending.mpc", "refresh preserves unrelated resource draft")) return false;
    // Multi-document close-save rejects the whole group when one file became stale.
    npc.findChild<QTabWidget*>("entityTabWidget")->setCurrentIndex(0);
    npc.findChild<QLineEdit*>("nameEdit")->setText("group pending");
    const QByteArray localNpc = readRawFile(project + "/ini/save/first.npc");
    const QByteArray resourceOutside("[Stand]\nImage=outside.mpc\n");
    writeRawFile(project + "/ini/npcres/person.ini", resourceOutside);
    expectedWarning = "其它程序";
    const bool saved = npc.resolveCloseTransaction({{CloseDecision::Save}});
    expectedWarning.clear();
    if (!check(!saved && readRawFile(project + "/ini/save/first.npc") == localNpc &&
        readRawFile(project + "/ini/npcres/person.ini") == resourceOutside &&
        npc.findChild<QLineEdit*>("npcResourceImageEdit")->text() == "pending.mpc", "standalone group conflict keeps all files and drafts")) return false;
    allowOverwrite = true;
    const bool overwritten = npc.resolveCloseTransaction({{CloseDecision::Save}});
    allowOverwrite = false;
    return check(overwritten && readRawFile(project + "/ini/save/first.npc").contains("Name=group pending") &&
        readRawFile(project + "/ini/npcres/person.ini").contains("pending.mpc") && readRawFile(npcPath) == originalNpc,
        "confirmed standalone group saves all current edits only into the project");
}

bool waitForProjectSelection(AssetBrowser* browser, const QString& path)
{
    auto* results = browser->findChild<QTreeView*>("inlineResourceSearchResults");
    return results && QTest::qWaitFor([&]()
    {
        return results->currentIndex().data(Qt::UserRole).toString() == path;
    }, 5000);
}

bool renameWithOpenMap()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root) && writeUtf8TextFile(root + "/script/map/second/hello.lua", "say(\"second\")") &&
        writeUtf8TextFile(root + "/script/map/second/caller.lua", "runscript(\"hello.lua\")") &&
        writeUtf8TextFile(root + "/script/common/caller.lua", "runscript(\"hello.lua\")") &&
        writeUtf8TextFile(root + "/script/common/trap.lua", "settrap(\"first.map\",1,\"hello.lua\")"), "create scoped callers")) return false;
    const auto report = ContentAuthoring::references(ContentKind::Script, root, "map/first/hello.lua");
    if (!check(report.occurrences.size() == 2 && report.dynamicReferences.size() == 1,
        "map binding and explicit trap are definite, other map is separate and common caller ambiguous")) return false;
    MainWindow main;
    main.setAttribute(Qt::WA_DontShowOnScreen);
    ProjectResourceConfiguration resources;
    resources.editableAssetsRoot = root;
    if (!check(main.createProject(directory.filePath("test.jxqyproj"), resources) && main.openStartupFileArguments({root + "/map/first.map"}) &&
        main.openStartupFileArguments({root + "/script/map/first/hello.lua"}),
        "open map and script through product routing")) return false;
    auto* map = main.findChild<MapEditorWindow*>();
    auto* script = main.findChild<ScriptEditorWindow*>();
    if (!check(map && script && map->loadNpcListFromFile(root + "/ini/save/first.npc", false), "load current map list")) return false;
    bool scriptSaved = false;
    bool propertyDraftKept = false;
    QTimer::singleShot(0, [&]()
    {
        auto* property = main.findChild<EntityPropertyDialog*>();
        if (!property) return;
        property->findChild<QLineEdit*>("entityNameEdit")->setText("Cancelled draft");
        QTimer::singleShot(0, [&, property]()
        {
            if (auto* child = property->findChild<ScriptEditorWindow*>())
            {
                child->findChild<ScriptEditor*>()->insertPlainText("-- saved from properties\n");
                scriptSaved = child->saveFile();
                property->findChild<QPushButton*>("returnToEntityButton")->click();
            }
        });
        property->findChild<QPushButton*>("entityScriptFileEditOpenScriptButton")->click();
        propertyDraftKept = property->isVisible() && property->result() != QDialog::Accepted &&
            property->findChild<QLineEdit*>("entityNameEdit")->text() == "Cancelled draft";
        property->reject();
    });
    QMetaObject::invokeMethod(map, "onEditEntityProperties", Qt::DirectConnection, Q_ARG(int, 0), Q_ARG(bool, true));
    if (!check(scriptSaved && propertyDraftKept && map->findChild<MapRenderCanvas*>()->getNpcListRef()[0].name == "Merchant" &&
        readRawFile(root + "/script/map/first/hello.lua").contains("saved from properties") &&
        script->findChild<ScriptEditor*>()->toPlainText().contains("saved from properties"),
        "MDI script child saves and returns without accepting entity, then refreshes existing script tab")) return false;
    // Use the real property acceptance path to create a dirty NPC list.
    QTimer::singleShot(0, [&]()
    {
        if (auto* dialog = main.findChild<EntityPropertyDialog*>())
        {
            dialog->findChild<QLineEdit*>("entityNameEdit")->setText("Edited merchant");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        }
    });
    QMetaObject::invokeMethod(map, "onEditEntityProperties", Qt::DirectConnection, Q_ARG(int, 0), Q_ARG(bool, true));
    map->getMapEditorRef().setTileTrap(0, 0, 23);
    QString error;
    auto* browser = main.findChild<AssetBrowser*>("projectFileBrowser");
    auto* group = browser ? browser->findChild<QGroupBox*>("assetPreviewGroupBox") : nullptr;
    auto* search = browser ? browser->findChild<QLineEdit*>("searchEdit") : nullptr;
    auto* type = browser ? browser->findChild<QComboBox*>("filterCombo") : nullptr;
    if (!check(group && search && type, "find project preview before rename")) return false;
    group->setChecked(true);
    type->setCurrentIndex(3);
    search->setText("hello.lua");
    allowRelatedSave = true;
    const bool renamed = script->renameContentFile("greeting.lua", &error);
    allowRelatedSave = false;
    if (!check(renamed, qPrintable("rename through MDI preflight: " + error))) return false;
    const auto* preview = browser->findChild<QLabel*>("assetPreviewSummaryLabel");
    if (!check(waitForProjectSelection(browser, root + "/script/map/first/greeting.lua") &&
        search->text().isEmpty() && type->currentIndex() == 3 && preview && preview->text().contains("greeting.lua"),
        "rename reveals the new script and keeps the matching type filter")) return false;
    auto* canvas = map->findChild<MapRenderCanvas*>();
    return check(canvas && canvas->getNpcListRef()[0].scriptFile == "greeting.lua" &&
        canvas->getNpcListRef()[0].name == "Edited merchant" && map->getMapEditor().getTileTrap(0, 0) == 23 &&
        readRawFile(root + "/ini/save/first.npc").contains("Name=Edited merchant") &&
        readRawFile(root + "/script/map/second/caller.lua").contains("hello.lua") &&
        readRawFile(root + "/script/common/caller.lua").contains("hello.lua") &&
        readRawFile(root + "/script/common/trap.lua").contains("greeting.lua"),
        "rename saves pending caller, refreshes open NPC list and keeps other map content");
}

bool imageSaveAsFromModalFollowsFile()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    const QString root = directory.path();
    if (!check(fixture(root), "create modal Save As fixture")) return false;
    const QString original = root + "/original.img";
    {
        ImageEditorWindow source;
        QImage frame(4, 4, QImage::Format_ARGB32);
        frame.fill(Qt::blue);
        if (!check(source.createImageDocument({frame}) && source.saveFileAs(original), "prepare original image")) return false;
    }
    MainWindow main;
    main.setAttribute(Qt::WA_DontShowOnScreen);
    ProjectResourceConfiguration resources;
    resources.editableAssetsRoot = root;
    if (!check(main.createProject(directory.filePath("image.jxqyproj"), resources) &&
        main.openStartupFileArguments({original}), "open image in MDI")) return false;
    main.show();
    QApplication::processEvents();
    auto* image = main.findChild<ImageEditorWindow*>();
    auto* mdi = main.findChild<QMdiArea*>();
    if (!check(image && mdi, "image document exists")) return false;
    QDialog dialog(&main);
    bool saved = false;
    QTimer::singleShot(0, &dialog, [&]()
    {
        QApplication::setActiveWindow(&dialog);
        saved = image->saveFileAs(root + "/renamed.img");
        dialog.accept();
    });
    dialog.exec();
    QApplication::processEvents();
    auto* browser = main.findChild<AssetBrowser*>("projectFileBrowser");
    if (!check(saved && browser && waitForProjectSelection(browser, root + "/renamed.img"),
        "Save As selects the new image in the resource list")) return false;
    auto* group = browser->findChild<QGroupBox*>("assetPreviewGroupBox");
    const auto* details = browser->findChild<QLabel*>("resourceDetails");
    const auto* preview = browser->findChild<QLabel*>("assetPreviewSummaryLabel");
    if (!check(group && !group->isChecked() && details && !details->isHidden() &&
        details->text().contains("renamed.img") && preview && preview->text().isEmpty(),
        "collapsed preview identifies the saved image without decoding it")) return false;
    group->setChecked(true);
    return check(preview->text().contains("renamed.img") && image->currentFilePath().endsWith("renamed.img"),
        "Save As from a modal follows the current MDI image in the project preview");
}

bool editingScriptDoesNotAcceptEntity()
{
    QTemporaryDir directory(QDir::current().filePath("case-XXXXXX"));
    if (!check(fixture(directory.path()), "create entity script fixture")) return false;
    EntityPropertyDialog dialog;
    MapEntityData entity;
    entity.isNpc = true;
    entity.name = "Original";
    entity.scriptFile = "hello.lua";
    dialog.setAssetsBasePath(directory.path());
    dialog.setMapName("first.map");
    dialog.setEntity(entity);
    dialog.findChild<QLineEdit*>("entityNameEdit")->setText("Draft name");
    int requested = 0;
    QObject::connect(&dialog, &EntityPropertyDialog::editScriptRequested, &dialog, [&](const QString& path)
    {
        if (path.endsWith("first/hello.lua")) ++requested;
    });
    auto* button = dialog.findChild<QPushButton*>("entityScriptFileEditOpenScriptButton");
    if (!check(button, "script edit entry exists")) return false;
    button->click();
    return check(requested == 1 && dialog.result() != QDialog::Accepted &&
        dialog.findChild<QLineEdit*>("entityNameEdit")->text() == "Draft name" && entity.name == "Original",
        "editing script leaves property draft open and entity untouched");
}
}

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    application.setOrganizationName("JXQY-Consistency-Tests");
    application.setApplicationName("Editor");
    QTemporaryDir work;
    // Game discovery scans sibling directories. Keep fixtures out of the shared system temp root.
    if (!work.isValid() || !QDir::setCurrent(work.path())) return 1;
    application.setProperty("configFilePath", work.filePath("editor_config.ini"));
    QTimer guard;
    QObject::connect(&guard, &QTimer::timeout, &application, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* message = qobject_cast<QMessageBox*>(widget); message && message->isVisible())
            {
                if (allowOverwrite && message->windowTitle() == QString::fromUtf8("文件已有外部改动"))
                {
                    for (auto* button : message->buttons())
                        if (message->buttonRole(button) == QMessageBox::AcceptRole) button->click();
                }
                else if (!expectedWarning.isEmpty() && message->text().contains(expectedWarning))
                { ++warningCount; message->accept(); }
                else if (allowRelatedSave && message->windowTitle() == QString::fromUtf8("保存相关修改"))
                {
                    for (auto* button : message->buttons())
                        if (message->buttonRole(button) == QMessageBox::AcceptRole) button->click();
                }
                else
                {
                    unexpectedDialog = true;
                    std::fprintf(stderr, "Unexpected dialog: %s\n", qPrintable(message->text()));
                    message->reject();
                }
            }
    });
    guard.start(15);
    auto run = [](const char* name, bool (*test)())
    {
        std::fprintf(stderr, "BEGIN %s\n", name);
        std::fflush(stderr);
        const bool passed = test();
        std::fprintf(stderr, "END %s %s\n", name, passed ? "PASS" : "FAIL");
        std::fflush(stderr);
        return passed;
    };
    bool ok = run("openedBytesGuard", openedBytesGuard);
    ok = run("imageAndEntitySaving", imageAndEntitySaving) && ok;
    ok = run("overwriteConfirmationStillChecksPublication", overwriteConfirmationStillChecksPublication) && ok;
    ok = run("typedContentOverwrite", typedContentOverwrite) && ok;
    ok = run("mapGroupSaving", mapGroupSaving) && ok;
    ok = run("inheritedDocumentsAndGroupSave", inheritedDocumentsAndGroupSave) && ok;
    ok = run("renameWithOpenMap", renameWithOpenMap) && ok;
    ok = run("imageSaveAsFromModalFollowsFile", imageSaveAsFromModalFollowsFile) && ok;
    ok = run("editingScriptDoesNotAcceptEntity", editingScriptDoesNotAcceptEntity) && ok;
    return ok && !unexpectedDialog ? 0 : 1;
}
