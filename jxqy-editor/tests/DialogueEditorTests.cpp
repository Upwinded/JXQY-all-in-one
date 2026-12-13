#include "TestSupport.h"

#include "../core/DialogueDocument.h"
#include "../core/TranslationManager.h"
#include "../ui/DialogueEditorWindow.h"
#include "../ui/GoodsShopEditorWindow.h"
#include "../ui/MainWindow.h"
#include "../ui/MpcPreviewLabel.h"
#include "../ui/NpcDataEditorWindow.h"
#include "../ui/ScriptEditorWindow.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTableWidget>
#include <QUndoStack>


namespace
{
using namespace TestSupport;

QByteArray dialogueFixture()
{
    return QByteArray::fromHex("efbbbf") +
        QStringLiteral(
            "; 地图对话说明\r\n"
            "[name]\r\n"
            "1=测试地图\r\n"
            "\r\n"
            "[greeting]\r\n"
            "head1=hero.mpc\r\n"
            "1=飞云：你好<enter>少侠\r\n"
            "head2=\r\n"
            "2=旁白文字\r\n"
            "3=无头像变更\r\n"
            "（作者场景说明）\r\n"
            "FutureKey=keep-me\r\n"
            "\r\n"
            "[farewell]\r\n"
            "1=掌柜:一路顺风\r\n")
            .toUtf8();
}

bool testDialogueDocument()
{
    DialogueDocument document;
    QString error;
    bool ok = check(document.load(dialogueFixture(), &error),
                    "load UTF-8 BOM dialogue fixture");
    ok = check(document.sectionNames() ==
                   QStringList({QStringLiteral("greeting"),
                                QStringLiteral("farewell")}),
               "keep real dialogue order and hide the map-name section") && ok;
    const DialogueLine first = document.line(QStringLiteral("greeting"), 0);
    const DialogueLine second = document.line(QStringLiteral("greeting"), 1);
    const DialogueLine third = document.line(QStringLiteral("greeting"), 2);
    ok = check(first.speaker == QStringLiteral("飞云") &&
                   first.text == QStringLiteral("你好\n少侠") &&
                   first.portraitMode == DialoguePortraitMode::Reference &&
                   first.portraitReference == QStringLiteral("hero.mpc") &&
                   second.speaker.isEmpty() &&
                   second.portraitMode == DialoguePortraitMode::NoPortrait &&
                   third.portraitMode ==
                       DialoguePortraitMode::KeepPrevious,
               "present speaker, line breaks and all three portrait states") && ok;
    const DialogueResolvedPortrait inherited = document.resolvedPortrait(
        QStringLiteral("greeting"), 2);
    ok = check(inherited.reference == QStringLiteral("hero.mpc") &&
                   inherited.sourceRow == 0 && !inherited.explicitlyHidden,
               "resolve a missing head entry from the previous same-side line") && ok;
    ok = check(document.hiddenFieldCount() == 2,
               "count map metadata and unknown dialogue fields as hidden") && ok;

    ok = check(document.setLine(
                   QStringLiteral("greeting"), 0,
                   QStringLiteral("少侠"),
                   QStringLiteral("第一行\n第二行")) &&
                   document.setPortrait(
                       QStringLiteral("greeting"), 0,
                       DialoguePortraitMode::KeepPrevious),
               "edit one visible dialogue line") && ok;
    const QByteArray bytes = document.serializedBytes();
    ok = check(bytes.startsWith(QByteArray::fromHex("efbbbf")) &&
                   bytes.contains(
                       QStringLiteral("1=少侠：第一行<enter>第二行").toUtf8()) &&
                    !bytes.contains("head1=") &&
                    bytes.contains("head2=") &&
                    bytes.contains("FutureKey=keep-me") &&
                    bytes.contains(
                        QStringLiteral("（作者场景说明）").toUtf8()) &&
                    bytes.contains("; 地图对话说明"),
               "serialize visible edits while preserving hidden content") && ok;

    QTemporaryDir directory;
    const QString path = QDir(directory.path()).filePath(
        QStringLiteral("script/map/test/talk.txt"));
    ok = check(directory.isValid() &&
                   QDir().mkpath(QFileInfo(path).path()) &&
                   document.saveFile(path, &error),
               "atomically save dialogue fixture") && ok;
    DialogueDocument reopened;
    ok = check(reopened.openFile(path, &error) &&
                   reopened.line(QStringLiteral("greeting"), 0).speaker ==
                       QStringLiteral("少侠") &&
                   reopened.serializedBytes().contains("FutureKey=keep-me"),
               "reopen edited dialogue without losing hidden content") && ok;
    return ok;
}

bool testDialogueReferences()
{
    const QString script = QStringLiteral(
        "function main()\n"
        "    talk(\"greeting\")\n"
        "    mytalk(\"ignored\")\n"
        "    Talk('fare\\'well')\n"
        "end\n");
    const QVector<DialogueReference> references =
        DialogueDocument::findLiteralTalkReferences(script);
    bool ok = check(references.size() == 2 &&
                        references[0].section ==
                            QStringLiteral("greeting") &&
                        references[0].line == 2 &&
                        references[1].section ==
                            QStringLiteral("fare'well") &&
                        references[1].line == 4,
                    "find only direct literal talk calls with source locations");
    const int cursor = script.indexOf(QStringLiteral("greeting"));
    const std::optional<DialogueReference> atCursor =
        DialogueDocument::literalTalkReferenceAt(script, cursor);
    ok = check(atCursor &&
                   atCursor->section == QStringLiteral("greeting") &&
                   DialogueDocument::talkFileForScript(
                       QStringLiteral("C:/assets/script/map/test/npc.txt"))
                       .endsWith(QStringLiteral("/talk.txt")),
               "resolve the talk call under the cursor and sibling talk file") && ok;
    return ok;
}

bool testDialogueStructure()
{
    DialogueDocument document;
    bool ok = document.load(dialogueFixture());
    const QByteArray original = document.serializedBytes();
    ok = check(document.moveLine("greeting", 2, 1) &&
        document.line("greeting", 1).text == QString::fromUtf8("无头像变更") &&
        document.resolvedPortrait("greeting", 1).reference == "hero.mpc" &&
        document.resolvedPortrait("greeting", 2).reference.isEmpty(),
        "moving a line across portrait sides preserves the portrait attached to its text") && ok;
    ok = check(document.insertLine("greeting", 1, "inserted") && document.removeLine("greeting", 0) &&
        document.line("greeting", 1).text == QString::fromUtf8("无头像变更") &&
        document.resolvedPortrait("greeting", 1).reference == "hero.mpc",
        "inserting and removing a portrait source does not change later inherited portraits") && ok;
    ok = check(document.copySection("greeting", "copied") && document.renameSection("copied", "renamed") &&
        document.serializedBytes().count("FutureKey=keep-me") == 2 &&
        document.serializedBytes().count(QString::fromUtf8("（作者场景说明）").toUtf8()) == 2 &&
        document.serializedBytes().count(QByteArray::fromHex("efbbbf")) == 1 &&
        document.removeSection("renamed") && !document.hasSection("renamed"),
        "copy and rename sections preserve unknown keys, legacy lines, comments and one leading BOM") && ok;
    DialogueDocument sparse;
    sparse.load("[gap]\r\n1=one\r\n3=three\r\nhead3=portrait.mpc\r\n");
    const QByteArray sparseBytes = sparse.serializedBytes();
    ok = check(!sparse.canReorderLines("gap") && !sparse.insertLine("gap", 1, "new") &&
        sparse.serializedBytes() == sparseBytes,
        "sparse legacy numbering is retained instead of being overwritten by insertion") && ok;
    DialogueDocument inherited;
    inherited.load("[part]\r\n1=first\r\nhead1=hero.mpc\r\n2=second\r\n3=third\r\nhead3=NoHeadChange\r\n");
    ok = check(inherited.line("part", 2).portraitMode == DialoguePortraitMode::KeepPrevious &&
        inherited.resolvedPortrait("part", 2).reference == "hero.mpc" &&
        inherited.setPortrait("part", 2, DialoguePortraitMode::KeepPrevious) &&
        inherited.serializedBytes().contains("head3=NoHeadChange"),
        "runtime NoHeadChange means inheritance and is retained on an unchanged save") && ok;
    const QString calls = "-- talk('comment')\nlocal text = \"talk('text')\"\nobj.talk('member')\nfunction talk(x) end\ntalk([=[real]=])\n";
    const auto references = DialogueDocument::findLiteralTalkReferences(calls);
    ok = check(references.size() == 1 && references.front().section == "real" && references.front().line == 5,
        "dialogue entry discovery parses real Lua calls, including long strings, rather than comments or ordinary text") && ok;
    return ok;
}

QByteArray dialogueBytes(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool testDialogueAuthoringLifecycle()
{
    QTemporaryDir newDialogue;
    const QString newTalk = newDialogue.filePath("script/map/empty/talk.txt");
    DialogueEditorWindow blank;
    blank.setAssetsBasePath(newDialogue.path());
    if (!check(blank.openFile(newTalk, {}, true) && !blank.hasUnsavedChanges() &&
        blank.saveFile() && !QFileInfo::exists(QFileInfo(newTalk).path()),
        "opening a missing dialogue keeps the directory untouched")) return false;
    if (!check(blank.createSection("welcome", false) && blank.saveFile() &&
        QFileInfo::exists(newTalk), "saving a new section creates the dialogue")) return false;

    QTemporaryDir directory;
    const QString root = directory.filePath("assets");
    const QString talk = QDir(root).filePath("script/map/test/talk.txt");
    QDir().mkpath(QFileInfo(talk).path());
    if (!writeRawFile(talk, "[Name]\r\n1=test\r\n")) return false;
    DialogueEditorWindow window;
    window.setAssetsBasePath(root);
    QString error;
    if (!window.openFile(talk) || !window.createSection("hello", false, &error)) return false;
    auto* text = window.findChild<QPlainTextEdit*>("dialogueTextEdit");
    auto* speaker = window.findChild<QLineEdit*>("dialogueSpeakerEdit");
    text->setPlainText(QString::fromUtf8("第一句"));
    speaker->setText(QString::fromUtf8("少侠"));
    bool ok = check(window.desktopRunDocumentSnapshot().bytes.contains(QString::fromUtf8("少侠：第一句").toUtf8()) &&
        window.saveFile(), "new section and focused text enter the saved dialogue and playtest snapshot");
    ok = check(window.insertLine(1, &error), "insert a dialogue line: " + error) && ok;
    text->setPlainText(QString::fromUtf8("第二句"));
    ok = check(window.saveFile() && window.createSection("copy", true, &error) && window.currentSectionName() == "copy",
        "copy a whole section and select the copy for editing") && ok;
    ok = check(window.deleteSection(&error), "delete an unused section") && ok;
    auto* undo = window.findChild<QUndoStack*>("dialogueUndoStack");
    undo->undo();
    DialogueDocument snapshot;
    snapshot.load(window.desktopRunDocumentSnapshot().bytes);
    ok = check(snapshot.hasSection("copy"), "undo restores deleted section and its complete lines") && ok;
    undo->redo();
    if (!window.saveFile() || !window.selectSection("hello")) return false;
    const QString call = QDir(root).filePath("script/map/test/use.lua");
    const QString other = QDir(root).filePath("script/map/other/use.lua");
    const QString common = QDir(root).filePath("script/common/use.lua");
    QDir().mkpath(QFileInfo(other).path());
    QDir().mkpath(QFileInfo(common).path());
    writeRawFile(call, "-- talk('hello')\ntalk('hello')\ntalk(part)\n");
    writeRawFile(other, "talk('hello')\n");
    writeRawFile(common, "talk('hello')\n");
    const auto report = window.currentReferences();
    ok = check(report.occurrences.size() == 1 && report.dynamicReferences.size() == 2 && report.errors.isEmpty(),
        "dialogue references distinguish matching-map calls, other maps and unresolved caller context") && ok;
    ok = check(!window.deleteSection(&error) && window.renameSection("renamed", &error) &&
        dialogueBytes(call).contains("talk(\"renamed\")") && dialogueBytes(call).contains("-- talk('hello')") &&
        dialogueBytes(other) == "talk('hello')\n" && dialogueBytes(common) == "talk('hello')\n",
        "referenced section cannot be deleted; rename updates only established matching-map calls: " + error) && ok;
    DialogueDocument saved;
    ok = check(saved.openFile(talk) && saved.hasSection("renamed") && saved.lineCount("renamed") == 2 &&
        !saved.hasSection("copy"), "reopen the renamed dialogue with its final line order") && ok;
    const QByteArray external = dialogueBytes(talk) + "; external\r\n";
    writeRawFile(talk, external);
    ok = check(!window.renameSection("race", &error) && dialogueBytes(talk) == external &&
        dialogueBytes(call).contains("talk(\"renamed\")"),
        "external dialogue changes reject the multi-file rename without touching scripts") && ok;
    return ok;
}

bool testInheritedContentAuthoring()
{
    QTemporaryDir directory;
    const QString base = directory.filePath("base");
    const QString local = directory.filePath("local");
    for (const QString& folder : {"base/ini/goods", "base/ini/buy", "base/script/map/test", "base/asf/goods",
                                  "base/asf/portrait", "local", "common"})
        if (!QDir().mkpath(directory.filePath(folder))) return false;
    writeRawFile(directory.filePath("resources.ini"), "[Collection]\nCommonPath=common\n");
    writeRawFile(QDir(base).filePath("game_profile.ini"), "[Game]\nId=BASE\nType=1\nVersion=1.0.0\n");
    writeRawFile(QDir(local).filePath("game_profile.ini"),
        "[Game]\nId=LOCAL\nType=1\nVersion=1.0.0\n[Resource]\nDependencyId=BASE\n");
    const QByteArray goodsBytes = "[Init]\r\nName=Inherited\r\nKind=0\r\nImage=drug.png\r\nLife=40\r\nUnknown=keep\r\n";
    const QByteArray shopBytes = "[Head]\r\nCount=1\r\n[1]\r\nIniFile=inherited.ini\r\nNumber=1\r\n";
    const QByteArray talkBytes = "[part]\r\n1=Hello\r\nhead1=hero.png\r\nFuture=keep\r\n";
    writeRawFile(QDir(base).filePath("ini/goods/inherited.ini"), goodsBytes);
    writeRawFile(QDir(base).filePath("ini/buy/inherited.ini"), shopBytes);
    writeRawFile(QDir(base).filePath("script/map/test/talk.txt"), talkBytes);
    QImage image(16, 16, QImage::Format_ARGB32);
    image.fill(Qt::green);
    image.save(QDir(base).filePath("asf/goods/drug.png"), "PNG");
    image.save(QDir(base).filePath("asf/portrait/hero.png"), "PNG");
    GoodsShopEditorWindow goods;
    goods.setAssetsBasePath(local);
    const QString localGoods = QDir(local).filePath("ini/goods/inherited.ini");
    if (!goods.openFile(localGoods)) return false;
    bool ok = check(ContentAuthoring::resources(ContentKind::Goods, local).size() == 1 &&
        !goods.findChild<MpcPreviewLabel*>("goodsImagePreview")->currentPixmapSize().isEmpty(),
        "inherited goods appear in the catalog and resolve their image") ;
    goods.findChild<QLineEdit*>("goodsNameEdit")->setText("Project override");
    ok = check(goods.saveFile() && dialogueBytes(QDir(base).filePath("ini/goods/inherited.ini")) == goodsBytes &&
        dialogueBytes(localGoods).contains("Unknown=keep"), "saving inherited goods only writes the project override") && ok;
    QString error;
    ok = check(goods.deleteContentFile(&error) && !QFileInfo::exists(localGoods) && goods.displayName() == "Inherited",
        "deleting an inherited-goods override restores the base while preserving its shop reference: " + error) && ok;
    GoodsShopEditorWindow shop;
    shop.setAssetsBasePath(local);
    if (!shop.openFile(QDir(local).filePath("ini/buy/inherited.ini"))) return false;
    const auto* items = shop.findChild<QTableWidget*>("shopItemsTable");
    ok = check(items->rowCount() == 1 && items->item(0, 1)->text() == "Inherited",
        "inherited shop rows resolve the effective inherited goods name") && ok;
    DialogueEditorWindow dialogue;
    dialogue.setAssetsBasePath(local);
    const QString localTalk = QDir(local).filePath("script/map/test/talk.txt");
    if (!dialogue.openFile(localTalk, "part")) return false;
    ok = check(!dialogue.findChild<MpcPreviewLabel*>("dialoguePortraitPreview")->currentPixmapSize().isEmpty(),
        "inherited dialogue resolves its real portrait") && ok;
    dialogue.findChild<QPlainTextEdit*>("dialogueTextEdit")->setPlainText("Project dialogue");
    ok = check(dialogue.saveFile() && dialogueBytes(QDir(base).filePath("script/map/test/talk.txt")) == talkBytes &&
        dialogueBytes(localTalk).contains("Future=keep"), "saving inherited dialogue preserves the base and unknown fields") && ok;
    return ok;
}

bool testDialogueEditorMinimumLoop()
{
    QTemporaryDir directory;
    if (!check(directory.isValid(),
               "create dialogue editor temporary directory"))
    {
        return false;
    }
    const QString assetsRoot = QDir(directory.path()).filePath("assets");
    const QString talkPath = QDir(assetsRoot).filePath(
        "script/map/test/talk.txt");
    const QString scriptPath = QDir(assetsRoot).filePath(
        "script/map/test/npc.txt");
    const QString portraitDirectory = QDir(assetsRoot).filePath(
        "mpc/portrait");
    if (!check(QDir().mkpath(QFileInfo(talkPath).path()) &&
                   QDir().mkpath(portraitDirectory),
               "create dialogue editor resource directories"))
    {
        return false;
    }
    QImage portrait(64, 80, QImage::Format_ARGB32_Premultiplied);
    portrait.fill(QColor(80, 140, 210));
    if (!check(writeRawFile(talkPath, dialogueFixture()) &&
                   writeRawFile(scriptPath,
                                QByteArray("talk(\"greeting\")\n")) &&
                   portrait.save(
                       QDir(portraitDirectory).filePath("hero.mpc"), "PNG"),
               "write dialogue editor fixtures"))
    {
        return false;
    }

    DialogueEditorWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen, true);
    window.resize(1180, 760);
    window.setAssetsBasePath(assetsRoot);
    window.show();
    QApplication::processEvents();

    bool ok = check(window.openFile(talkPath, QStringLiteral("greeting")),
                    "open requested dialogue section");
    QApplication::processEvents();
    auto* sections = window.findChild<QListWidget*>("dialogueSectionList");
    auto* lines = window.findChild<QListWidget*>("dialogueLineList");
    auto* search = window.findChild<QLineEdit*>("dialogueSearchEdit");
    auto* speaker = window.findChild<QLineEdit*>("dialogueSpeakerEdit");
    auto* text = window.findChild<QPlainTextEdit*>("dialogueTextEdit");
    auto* portraitMode =
        window.findChild<QComboBox*>("dialoguePortraitModeCombo");
    auto* portraitReference =
        window.findChild<QComboBox*>("dialoguePortraitReferenceCombo");
    auto* preview =
        window.findChild<MpcPreviewLabel*>("dialoguePortraitPreview");
    auto* undo = window.findChild<QUndoStack*>("dialogueUndoStack");
    auto* playtest = window.findChild<QAction*>("dialoguePlaytestAction");
    auto* returnAction = window.findChild<QAction*>("dialogueReturnAction");
    ok = check(sections && sections->count() == 2 && lines &&
                   lines->count() == 3 && search && speaker && text &&
                   portraitMode && portraitReference && preview && undo &&
                   playtest && returnAction &&
                   speaker->text() == QStringLiteral("飞云") &&
                   text->toPlainText() == QStringLiteral("你好\n少侠") &&
                   !preview->currentPixmapSize().isEmpty(),
               "show dialogue sections, author fields and real portrait preview") && ok;
    lines->setCurrentRow(2);
    QApplication::processEvents();
    ok = check(portraitMode->currentText().contains(
                       QStringLiteral("上上句")) &&
                   !preview->currentPixmapSize().isEmpty() &&
                   preview->toolTip().contains(QStringLiteral("第 1 句")),
               "preview the portrait inherited from the previous same-side line") && ok;
    lines->setCurrentRow(0);
    QApplication::processEvents();

    search->setText(QStringLiteral("一路顺风"));
    QApplication::processEvents();
    ok = check(sections->count() == 1 &&
                   sections->item(0)->data(Qt::UserRole).toString() ==
                       QStringLiteral("farewell"),
               "search dialogue by visible text") && ok;
    search->clear();
    window.selectSection(QStringLiteral("greeting"));
    QApplication::processEvents();

    speaker->setText(QStringLiteral("少侠"));
    text->setPlainText(QStringLiteral("改后第一行\n改后第二行"));
    const int referenceIndex = portraitMode->findData(
        static_cast<int>(DialoguePortraitMode::Reference));
    portraitMode->setCurrentIndex(referenceIndex);
    portraitReference->setCurrentText(QStringLiteral("hero.mpc"));
    bool playtestRequested = false;
    QObject::connect(&window, &DialogueEditorWindow::playtestRequested,
                     [&playtestRequested]() { playtestRequested = true; });
    playtest->trigger();
    DesktopRunDocumentSnapshot snapshot =
        window.desktopRunDocumentSnapshot();
    ok = check(playtestRequested && window.hasUnsavedChanges() &&
                   snapshot.type == ProjectDocumentType::Dialogue &&
                   snapshot.dirty && snapshot.serializationSupported &&
                   snapshot.bytes.contains(
                       QStringLiteral(
                           "1=少侠：改后第一行<enter>改后第二行")
                           .toUtf8()) &&
                   snapshot.bytes.contains("head1=hero.mpc") &&
                   snapshot.bytes.contains("FutureKey=keep-me"),
               "include pending dialogue fields in the playtest snapshot") && ok;

    window.setCaller(scriptPath, 1, 1);
    QString returnedPath;
    int returnedLine = 0;
    QObject::connect(&window,
                     &DialogueEditorWindow::returnToCallerRequested,
                     [&](const QString& path, int line, int)
                     {
                         returnedPath = path;
                         returnedLine = line;
                     });
    returnAction->trigger();
    ok = check(returnedPath == QFileInfo(scriptPath).absoluteFilePath() &&
                   returnedLine == 1,
               "return to the exact script call location") && ok;

    auto* pendingUndo = window.findChild<QAction*>("dialogueUndoAction");
    ok = check(pendingUndo && pendingUndo->isEnabled(), "focused dialogue fields enable the author undo action") && ok;
    pendingUndo->trigger();
    QApplication::processEvents();
    ok = check(speaker->text() == QStringLiteral("飞云") &&
                   text->toPlainText() == QStringLiteral("你好\n少侠") &&
                   !window.hasUnsavedChanges(),
               "undo dialogue fields as one author action") && ok;
    ok = check(TranslationManager::instance().setLanguage("en_US"),
               "switch dialogue editor to English") && ok;
    QApplication::processEvents();
    ok = check(playtest->text() ==
                   QStringLiteral("Playtest Current Dialogue") &&
                   returnAction->text() ==
                       QStringLiteral("Return to Call Site"),
               "retranslate the open dialogue workspace to English") && ok;
    ok = check(TranslationManager::instance().setLanguage("zh_TW"),
               "switch dialogue editor to Traditional Chinese") && ok;
    QApplication::processEvents();
    ok = check(playtest->text() == QString::fromUtf8("試玩目前對話") &&
                   returnAction->text() ==
                       QString::fromUtf8("返回呼叫位置"),
               "retranslate the open dialogue workspace to Traditional Chinese") && ok;
    ok = check(TranslationManager::instance().setLanguage("zh_CN"),
               "restore source language after dialogue checks") && ok;
    QApplication::processEvents();
    speaker->setText(QStringLiteral("少侠"));
    snapshot = window.desktopRunDocumentSnapshot();
    ok = check(window.saveFile() && !window.hasUnsavedChanges(),
               "save the edited dialogue") && ok;
    DialogueDocument reopened;
    ok = check(reopened.openFile(talkPath) &&
                   reopened.line(QStringLiteral("greeting"), 0).speaker ==
                       QStringLiteral("少侠") &&
                   reopened.serializedBytes().contains("FutureKey=keep-me"),
               "reopen saved dialogue with hidden content") && ok;
    ok = check(DialogueEditorWindow::isDialogueFilePath(talkPath) &&
                   !DialogueEditorWindow::isDialogueFilePath(scriptPath),
               "route only map talk files to the dialogue editor") && ok;
    const QList<ProjectDocumentState> states =
        window.currentProjectDocuments();
    ok = check(states.size() == 1 &&
                   states.front().type == ProjectDocumentType::Dialogue &&
                   !states.front().dirty,
               "publish one clean dialogue document to shared registry") && ok;
    window.hide();
    return ok;
}

bool testMainWindowDialogueEntryPoints()
{
    QTemporaryDir directory;
    if (!check(directory.isValid(),
               "create main-window dialogue temporary directory"))
    {
        return false;
    }
    const QString assetsRoot = QDir(directory.path()).filePath("assets");
    const QString talkPath = QDir(assetsRoot).filePath(
        "script/map/test/talk.txt");
    const QString scriptPath = QDir(assetsRoot).filePath(
        "script/map/test/npc.txt");
    const QString npcPath = QDir(assetsRoot).filePath(
        "ini/save/test.npc");
    if (!check(QDir().mkpath(QFileInfo(talkPath).path()) &&
                   QDir().mkpath(QFileInfo(npcPath).path()) &&
                   writeRawFile(talkPath, dialogueFixture()) &&
                   writeRawFile(scriptPath,
                                QByteArray("talk(\"greeting\")\n")) &&
                   writeRawFile(
                       npcPath,
                       QStringLiteral(
                           "[Head]\r\n"
                           "Count=1\r\n"
                           "Map=test.map\r\n"
                           "[NPC000]\r\n"
                           "Name=测试 NPC\r\n"
                           "ScriptFile=npc.txt\r\n")
                           .toUtf8()),
               "write main-window dialogue entry fixtures"))
    {
        return false;
    }

    MainWindow window(nullptr);
    window.setAttribute(Qt::WA_DontShowOnScreen, true);
    window.resize(1280, 820);
    window.show();
    QApplication::processEvents();
    bool ok = check(window.requestAssetsPathChange(assetsRoot),
                    "set the active assets root for dialogue entry tests");
    ok = check(window.openStartupFileArguments({scriptPath}),
               "open the NPC script through main-window routing") && ok;
    QApplication::processEvents();
    ScriptEditorWindow* scriptWindow =
        window.findChild<ScriptEditorWindow*>();
    QPushButton* dialogueButton = scriptWindow
        ? scriptWindow->findChild<QPushButton*>(
              "editCurrentDialogueButton")
        : nullptr;
    ok = check(scriptWindow && dialogueButton,
               "expose the dialogue entry in a runnable script editor") && ok;
    if (dialogueButton)
        dialogueButton->click();
    QApplication::processEvents();
    DialogueEditorWindow* dialogueWindow =
        window.findChild<DialogueEditorWindow*>();
    ok = check(dialogueWindow &&
                   dialogueWindow->currentFilePath() ==
                       QFileInfo(talkPath).absoluteFilePath() &&
                   dialogueWindow->currentSectionName() ==
                       QStringLiteral("greeting") &&
                   dialogueWindow->hasCaller(),
               "open the exact talk section from the script cursor") && ok;

    ok = check(window.openStartupFileArguments({npcPath}),
               "open an NPC list through main-window routing") && ok;
    QApplication::processEvents();
    NpcDataEditorWindow* npcWindow = nullptr;
    const QList<NpcDataEditorWindow*> npcWindows =
        window.findChildren<NpcDataEditorWindow*>();
    if (!npcWindows.isEmpty())
        npcWindow = npcWindows.constLast();
    QAction* npcDialogueAction = npcWindow
        ? npcWindow->findChild<QAction*>("editDialogueFromNpcAction")
        : nullptr;
    ok = check(npcWindow && npcDialogueAction &&
                   npcDialogueAction->isEnabled(),
               "enable dialogue editing for the selected scripted NPC") && ok;
    if (npcDialogueAction)
        npcDialogueAction->trigger();
    QApplication::processEvents();
    const QList<DialogueEditorWindow*> dialogueWindows =
        window.findChildren<DialogueEditorWindow*>();
    ok = check(dialogueWindows.size() == 1 &&
                   dialogueWindows.front()->currentSectionName() ==
                       QStringLiteral("greeting") &&
                   dialogueWindows.front()->hasCaller(),
               "reuse the same dialogue workspace from the NPC entry") && ok;
    window.hide();
    return ok;
}
}

int main(int argc, char* argv[])
{
#if !defined(Q_OS_WIN)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") &&
        qEnvironmentVariableIsEmpty("DISPLAY"))
    {
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    }
#endif
    QApplication application(argc, argv);
    QTemporaryDir isolatedWorkingDirectory;
    QTemporaryDir isolatedSettingsDirectory;
    if (!isolatedWorkingDirectory.isValid() ||
        !isolatedSettingsDirectory.isValid() ||
        !QDir::setCurrent(isolatedWorkingDirectory.path()))
    {
        return 1;
    }
    application.setProperty(
        "configFilePath",
        isolatedSettingsDirectory.filePath("editor_config.ini"));
    TranslationManager::instance().initialize(application);

    bool ok = true;
    ok = testDialogueDocument() && ok;
    ok = testDialogueReferences() && ok;
    ok = testDialogueStructure() && ok;
    ok = testDialogueAuthoringLifecycle() && ok;
    ok = testInheritedContentAuthoring() && ok;
    ok = testDialogueEditorMinimumLoop() && ok;
    ok = testMainWindowDialogueEntryPoints() && ok;
    return ok ? 0 : 1;
}
