#include "TestSupport.h"

#include "../core/MagicDocument.h"
#include "../core/ContentAuthoring.h"
#include "../core/DurableFileTransaction.h"
#include "../core/GameProfile.h"
#include "../core/TranslationManager.h"
#include "../ui/MagicEditorWindow.h"
#include "../ui/MagicRangePreview.h"
#include "../ui/MpcPreviewLabel.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDir>
#include <QEventLoop>
#include <QMessageBox>
#include <QTimer>
#include <QFileInfo>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QUndoStack>

namespace
{
using namespace TestSupport;

bool testPreviewPlaybackControls()
{
    MpcPreviewLabel preview;
    QVector<QImage> frames;
    for (int index = 0; index < 6; ++index)
    {
        QImage image(8, 8, QImage::Format_ARGB32);
        image.fill(QColor(index * 35, 60, 100));
        frames.append(image);
    }
    preview.setSourceAnimation(frames, 2, 20);
    bool ok = check(preview.animationDirectionCount() == 2 && preview.animationFramesPerDirection() == 3 &&
        preview.currentAnimationFrameIndex() == 0 && preview.isAnimationPlaying(), "playback metadata and initial frame");
    preview.seekAnimationFrame(2);
    QEventLoop loop;
    QTimer::singleShot(60, &loop, &QEventLoop::quit);
    loop.exec();
    ok = check(!preview.isAnimationPlaying() && preview.currentAnimationFrameIndex() == 2,
        "seeking pauses at the selected frame without timer drift") && ok;
    preview.setAnimationDirection(1);
    preview.seekAnimationFrame(2);
    ok = check(preview.currentAnimationDirection() == 1 && preview.currentAnimationFrameIndex() == 5,
        "frame selection stays inside chosen direction") && ok;
    preview.setAnimationPlaying(true);
    ok = check(preview.isAnimationPlaying() && preview.currentAnimationFrameIndex() == 5,
        "resume starts from the paused position") && ok;
    preview.setAnimationPlaying(false);
    preview.setAnimationDirection(50);
    preview.seekAnimationFrame(999);
    ok = check(preview.currentAnimationFrameIndex() == 5, "playback controls clamp invalid selection") && ok;
    preview.clearImage("none");
    return check(!preview.isAnimationPlaying() && preview.animationFramesPerDirection() == 0 &&
        preview.animationDirectionCount() == 0 && preview.currentAnimationFrameIndex() == -1, "missing source clears playback state") && ok;
}

bool testLinkedMagicEditing()
{
    const QByteArray source = "[Init]\nName=Linked\nFlyMagic=base.ini\nExplodeMagicFile=explode.ini\n"
        "ExplodeWhenLifeFrameEnd=1\nFlyInterval=0x100000000\nRandMagicProbability=20\nUnknownFuture=keep\n"
        "[Level1]\nFlyMagic=first.ini\n[Level2]\nEffect=7\n";
    MagicDocument document;
    bool ok = check(document.load(source) && document.linkedValue("FlyMagic", 1) == "first.ini" &&
        document.linkedValue("FlyMagic", 2) == "base.ini", "linked levels use Init fallback rather than the previous level");
    document.setLinkedValue("FlyMagic", "second.ini", 2);
    ok = check(document.hasLinkedOverride("FlyMagic", 2) && document.linkedValue("FlyMagic", 2) == "second.ini",
        "a linked override belongs only to its selected level") && ok;
    document.removeLinkedOverride("FlyMagic", 2);
    ok = check(!document.hasLinkedOverride("FlyMagic", 2) && document.linkedValue("FlyMagic", 2) == "base.ini",
        "removing a level override restores Init without deleting other fields") && ok;

    QTemporaryDir temporary;
    const QString root = temporary.path();
    QDir().mkpath(root + "/ini/magic");
    const QString path = root + "/ini/magic/test.ini";
    if (!writeRawFile(path, source)) return false;
    MagicEditorWindow window;
    window.setAssetsBasePath(root);
    if (!window.openFile(path)) return false;
    auto* level = window.findChild<QComboBox*>("magicLinkedLevelCombo");
    auto* fly = window.findChild<QLineEdit*>("magicLinked_FlyMagic");
    auto* probability = window.findChild<QLineEdit*>("magicLinked_RandMagicProbability");
    auto* explode = window.findChild<QCheckBox*>("magicLinked_ExplodeWhenLifeFrameEnd");
    if (!check(level && fly && probability && explode, "linked effects have editable resources, parameters and boolean controls")) return false;
    probability->setText("101");
    ok = check(window.hasUnsavedChanges() && !window.saveFile() && probability->text() == "101" && readRawFile(path) == source,
        "an invalid-only edit remains dirty and cannot disappear through the close or save path") && ok;
    QString copyError;
    ok = check(window.createMagicFile("blocked-copy", true, &copyError).isEmpty() && !copyError.isEmpty() &&
        QDir(root + "/ini/magic").entryList({"*.ini"}, QDir::Files).size() == 1 && probability->text() == "101",
        "copying invalid current content creates no file and preserves the input") && ok;
    probability->setText("20");
    ok = check(!window.hasUnsavedChanges(), "restoring the original valid text restores the clean state") && ok;
    probability->setText("101");
    auto* name = window.findChild<QLineEdit*>("magicNameEdit");
    name->setText("Pending name");
    QMetaObject::invokeMethod(name, "editingFinished", Qt::DirectConnection);
    auto* table = window.findChild<QTableWidget*>("magicLevelTable");
    auto* previewLevel = window.findChild<QSpinBox*>("magicPreviewLevelSpin");
    auto* speed = window.findChild<QSpinBox*>("magicSpeedSpin");
    if (!check(table && previewLevel && speed, "numeric editors are available")) return false;
    table->item(1, 1)->setText("41");
    speed->setValue(55);
    previewLevel->setValue(2);
    previewLevel->setValue(1);
    ok = check(probability->text() == "101" && name->text() == "Pending name" && window.hasUnsavedChanges(),
        "editing another field cannot refresh away an invalid linked input") && ok;
    ok = check(speed->value() == 55 && table->item(1, 1)->text() == "41",
        "changing levels keeps the pending effect and speed while other input is invalid") && ok;
    probability->setText("20");
    QMetaObject::invokeMethod(probability, "editingFinished", Qt::DirectConnection);
    MagicDocument corrected;
    ok = check(corrected.load(window.desktopRunDocumentSnapshot().bytes) &&
        corrected.effectiveInteger(MagicIntegerField::Effect, 2) == 41 &&
        corrected.effectiveInteger(MagicIntegerField::Speed, 1) == 55,
        "correcting the linked input includes both numeric edits in the document") && ok;
    window.findChild<QUndoStack*>()->undo();
    ok = check(name->text() == "Linked" && !window.hasUnsavedChanges(),
        "fixing validation commits pending fields together and one undo restores them") && ok;
    level->setCurrentIndex(2);
    fly->setText("nested\\child.ini");
    QMetaObject::invokeMethod(fly, "editingFinished", Qt::DirectConnection);
    MagicDocument snapshot;
    snapshot.load(window.desktopRunDocumentSnapshot().bytes);
    ok = check(snapshot.linkedValue("FlyMagic", 2) == "nested\\child.ini" &&
        snapshot.linkedValue("FlyMagic") == "base.ini" && snapshot.linkedValue("FlyInterval") == "0x100000000",
        "pending linked edits enter playtest bytes without coercing untouched large or hexadecimal values") && ok;
    window.findChild<QUndoStack*>()->undo();
    ok = check(fly->text() == "base.ini", "linked edit is a single undo step") && ok;
    window.findChild<QUndoStack*>()->redo();
    probability->setText("101");
    ok = check(!window.saveFile() && !window.desktopRunDocumentSnapshot().serializationSupported &&
        probability->text() == "101" && readRawFile(path) == source,
        "invalid probability preserves inputs and rejects save and playtest serialization") && ok;
    probability->setText("35");
    explode->setChecked(false);
    ok = check(window.saveFile(), "save linked effect inputs after fixing the invalid value") && ok;
    MagicDocument saved;
    saved.openFile(path);
    ok = check(saved.linkedValue("RandMagicProbability", 2) == "35" && saved.linkedValue("RandMagicProbability") == "20" &&
        saved.linkedValue("ExplodeWhenLifeFrameEnd") == "0" && !saved.hasLinkedOverride("ExplodeWhenLifeFrameEnd", 2) &&
        saved.serializedBytes().contains("UnknownFuture=keep") && saved.linkedValue("FlyInterval") == "0x100000000",
        "per-level values and Init-only explode flag follow the actual runtime contract") && ok;
    window.findChild<QPushButton*>("magicLinkedReset_FlyMagic")->click();
    ok = check(window.saveFile() && saved.openFile(path) && !saved.hasLinkedOverride("FlyMagic", 2) &&
        saved.linkedValue("FlyMagic", 2) == "base.ini", "restore common removes only the selected linked override") && ok;
    return ok;
}

QByteArray magicFixture(const QString& name)
{
    return QStringLiteral(
        "; 保留这条注释\r\n"
        "[Init]\r\n"
        "Name=%1\r\n"
        "Intro=用于编辑器闭环测试\r\n"
        "MoveKind=11\r\n"
        "Region=2\r\n"
        "Icon=icon.png\r\n"
        "FlyingImage=fly.mpc\r\n"
        "FlyingImageDirectionCompensation=0\r\n"
        "VanishImage=hit.mpc\r\n"
        "SuperModeImage=super.png\r\n"
        "SuperModeSound=super.wav\r\n"
        "ActionFile=action.png\r\n"
        "UseActionFile=use-action.png\r\n"
        "AttackFile=second.ini\r\n"
        "Speed=8\r\n"
        "WaitFrame=4\r\n"
        "LifeFrame=40\r\n"
        "SpecialKind=2\r\n"
        "AlphaBlend=1\r\n"
        "FlyingLum=15\r\n"
        "VanishLum=24\r\n"
        "UnknownFlag=keep-me\r\n"
        "\r\n"
        "[Level1]\r\n"
        "Effect=10\r\n"
        "ManaCost=3\r\n"
        "AttackRadius=2\r\n"
        "HiddenLevelValue=level-secret\r\n"
        "\r\n"
        "[Level2]\r\n"
        "ManaCost=4\r\n"
        "MoveKind=10\r\n"
        "Speed=12\r\n"
        "SpecialKind=3\r\n"
        "\r\n"
        "[Extra]\r\n"
        "Foo=Bar\r\n")
        .arg(name)
        .toUtf8();
}

bool testMagicDocumentRoundTrip()
{
    MagicDocument document;
    QString error;
    bool ok = check(document.load(magicFixture(QStringLiteral("测试武功")), &error),
                    "load magic INI fixture");
    ok = check(document.text(MagicTextField::Name) == QStringLiteral("测试武功"),
               "read author-facing magic name") && ok;
    ok = check(document.effectiveInteger(MagicIntegerField::Effect, 2) == 10 &&
                   document.effectiveInteger(MagicIntegerField::ManaCost, 2) == 4 &&
                   document.effectiveInteger(MagicIntegerField::Speed, 2) == 12 &&
                   document.effectiveInteger(MagicIntegerField::VanishLum, 2) == 24,
               "inherit missing level values and keep explicit overrides") && ok;
    ok = check(document.text(MagicTextField::SuperModeImage) ==
                       QStringLiteral("super.png") &&
                   document.text(MagicTextField::ActionFile) ==
                       QStringLiteral("action.png") &&
                   document.text(MagicTextField::AttackFile) ==
                       QStringLiteral("second.ini"),
               "expose full-screen, action and practice attack resources") && ok;
    ok = check(!document.hasIntegerOverride(MagicIntegerField::Effect, 2) &&
                   document.authoredLevels() == QVector<int>({1, 2}),
               "report authored magic levels") && ok;
    ok = check(document.hiddenFieldCount() == 4,
               "count advanced fields hidden from the focused editor") && ok;

    document.setText(MagicTextField::Name, QStringLiteral("修改后的武功"));
    document.setInteger(MagicIntegerField::Effect, 2, 77);
    const QByteArray serialized = document.serializedBytes();
    ok = check(serialized.contains("; 保留这条注释") &&
                   serialized.contains("UnknownFlag=keep-me") &&
                   serialized.contains("FlyingImageDirectionCompensation=0") &&
                   serialized.contains("HiddenLevelValue=level-secret") &&
                   serialized.contains("[Extra]\r\nFoo=Bar") &&
                   serialized.contains(QStringLiteral("Name=修改后的武功").toUtf8()) &&
                   serialized.contains("Effect=77"),
               "preserve comments and hidden fields while changing visible fields") && ok;

    MagicDocument enabledCompensation;
    QByteArray enabledFixture = magicFixture(QStringLiteral("显式补偿"));
    enabledFixture.replace("FlyingImageDirectionCompensation=0", "FlyingImageDirectionCompensation=1");
    ok = check(enabledCompensation.load(enabledFixture, &error), "load explicit flight compensation") && ok;
    enabledCompensation.setText(MagicTextField::Name, QStringLiteral("修改名称"));
    ok = check(enabledCompensation.serializedBytes().contains("FlyingImageDirectionCompensation=1"),
               "preserve explicitly enabled flight compensation when editing") && ok;
    MagicDocument simpleCompensation;
    QByteArray simpleFixture = magicFixture(QStringLiteral("简单补偿"));
    simpleFixture.replace("FlyingImageDirectionCompensation=0", "FlyingImageDirectionCompensation=2");
    ok = check(simpleCompensation.load(simpleFixture, &error), "load simple flight compensation") && ok;
    simpleCompensation.setText(MagicTextField::Name, QStringLiteral("修改名称"));
    ok = check(simpleCompensation.serializedBytes().contains("FlyingImageDirectionCompensation=2"),
               "preserve simple flight compensation when editing") && ok;
    MagicDocument defaultCompensation;
    QByteArray defaultFixture = magicFixture(QStringLiteral("默认补偿"));
    defaultFixture.replace("FlyingImageDirectionCompensation=0\r\n", "");
    ok = check(defaultCompensation.load(defaultFixture, &error), "load default flight compensation") && ok;
    defaultCompensation.setText(MagicTextField::Name, QStringLiteral("修改名称"));
    ok = check(!defaultCompensation.serializedBytes().contains("FlyingImageDirectionCompensation="),
               "leave absent flight compensation unset when editing") && ok;

    QTemporaryDir directory;
    const QString path = QDir(directory.path()).filePath("ini/magic/test.ini");
    ok = check(directory.isValid() && QDir().mkpath(QFileInfo(path).path()),
               "create magic document save directory") && ok;
    const QString simplePath = QDir(directory.path()).filePath("ini/magic/simple.ini");
    MagicDocument reopenedSimple;
    ok = check(simpleCompensation.saveFile(simplePath, &error) && reopenedSimple.openFile(simplePath, &error) &&
                   reopenedSimple.serializedBytes().contains("FlyingImageDirectionCompensation=2"),
               "preserve simple compensation through a saved document round trip") && ok;
    ok = check(document.saveFile(path, &error),
               "atomically save edited magic document") && ok;
    MagicDocument reopened;
    ok = check(reopened.openFile(path, &error) &&
                   reopened.text(MagicTextField::Name) ==
                       QStringLiteral("修改后的武功") &&
                   reopened.effectiveInteger(MagicIntegerField::Effect, 2) == 77 &&
                   reopened.serializedBytes().contains("UnknownFlag=keep-me"),
               "reopen saved magic document without losing advanced content") && ok;
    return ok;
}

bool testMagicRangePreviewRegionShapes()
{
    auto affected = [](int region, int level, int x, int y)
    {
        return MagicRangePreview::affectsPreviewCell(
            11, region, level, x, y);
    };

    bool ok = check(
        affected(3, 1, 3, 4) && !affected(3, 1, 4, 4) &&
            !affected(3, 1, 2, 1) &&
            affected(3, 4, 5, -4) && !affected(3, 4, 6, 0),
        "wave preview keeps five-tile rows and grows from three to five rows");
    ok = check(
        affected(4, 1, 1, 0) && !affected(4, 1, 1, 1) &&
            affected(4, 1, 3, 4) && !affected(4, 1, 4, 0) &&
            affected(4, 4, 5, 8),
        "triangle preview expands by the selected level range") && ok;
    ok = check(
        affected(5, 1, 1, 0) && affected(5, 1, 2, -2) &&
            !affected(5, 1, 2, -3) &&
            affected(5, 4, 3, 4) && !affected(5, 4, 3, 0),
        "V-type preview grows two arms with the selected level") && ok;
    ok = check(
        affected(1, 1, 3, 2) && affected(1, 1, 4, 0) &&
            affected(1, 1, 2, 0) && affected(1, 1, 3, -2) &&
            !affected(1, 1, 4, 1) &&
            affected(1, 4, 3, 4) && affected(1, 4, 5, 0) &&
            affected(1, 4, 1, 0) && affected(1, 4, 3, -4),
        "square preview grows from three by three to five by five") && ok;
    ok = check(
        affected(2, 1, -2, 3) && !affected(2, 1, -2, 4) &&
            affected(2, 4, 2, 5),
        "cross preview arm length follows the selected level") && ok;
    return ok;
}

bool testMagicRangePreviewMovementShapes()
{
    auto affected = [](int moveKind, int level, int x, int y)
    {
        return MagicRangePreview::affectsPreviewCell(
            moveKind, 0, level, x, y);
    };

    bool ok = check(
        affected(13, 1, 0, 0) && !affected(13, 1, 1, 0) &&
            !affected(13, 1, 0, 1),
        "self magic preview affects only the caster cell");
    ok = check(
        affected(1, 1, 4, 0) && !affected(1, 1, 1, 0) &&
            !affected(1, 1, 2, 0) && !affected(1, 1, 3, 0),
        "point magic previews only its target tile") && ok;
    ok = check(
        affected(2, 1, 1, 0) && affected(2, 1, 4, 0) &&
            !affected(2, 1, 2, 0) && !affected(2, 1, 3, 0),
        "flying magic previews start and target without filling its route") && ok;
    for (const int moveKind : {3, 16, 17})
    {
        ok = check(
            affected(moveKind, 1, 1, 0) &&
                affected(moveKind, 1, 4, 0) &&
                !affected(moveKind, 1, 2, 0),
            "travel variants preview endpoints without filling their routes") && ok;
    }
    ok = check(
        affected(4, 1, 3, 0) && affected(4, 1, -3, 0) &&
            affected(4, 1, 0, 6) && !affected(4, 1, 1, 0),
        "circle magic previews radial destinations without filled spokes") && ok;
    for (const int moveKind : {5, 6})
    {
        ok = check(
            affected(moveKind, 1, 3, 0) &&
                affected(moveKind, 1, -3, 0) &&
                !affected(moveKind, 1, 1, 0),
            "timed circle variants keep the same radial destinations") && ok;
    }
    ok = check(
        affected(7, 1, 4, -2) && affected(7, 1, 4, 0) &&
            affected(7, 1, 4, 2) && !affected(7, 1, 3, 0) &&
            affected(7, 4, 4, -4) && affected(7, 4, 4, 4),
        "sector preview shows level-based projectile destinations") && ok;
    ok = check(
        affected(8, 1, 4, -2) && affected(8, 1, 4, 0) &&
            affected(8, 1, 4, 2) && !affected(8, 1, 3, 0),
        "random sector keeps the same projectile destinations") && ok;
    ok = check(
        affected(10, 1, 0, 2) && affected(10, 1, 4, -2) &&
            !affected(10, 1, 2, 2) && !affected(10, 1, 2, 4),
        "level-one moving line previews its three-unit start and end walls") && ok;
    ok = check(
        affected(10, 3, 0, 6) && affected(10, 3, 4, -6) &&
            !affected(10, 3, 2, 6) && !affected(10, 3, 2, 8),
        "moving-line preview width follows the selected level") && ok;
    ok = check(
        affected(10, 10, 0, 20) && affected(10, 10, 4, -20) &&
            !affected(10, 10, 2, 20) && !affected(10, 10, 2, 22),
        "high-level moving line is not clipped to four cells") && ok;
    ok = check(
        affected(24, 2, 1, -2) && affected(24, 2, 1, 2) &&
            affected(24, 2, 5, -2) && affected(24, 2, 5, 2) &&
            !affected(24, 2, 3, -2),
        "V-move preview shows only the start and later formations") && ok;
    ok = check(
        affected(19, 1, 0, 0) && affected(19, 1, 3, 0) &&
            !affected(19, 1, 4, 0),
        "trail preview marks positions left behind by the moving caster") && ok;
    ok = check(
        affected(20, 1, 4, 0) && !affected(20, 1, 2, 0),
        "transport preview marks the actor destination without a fake path") && ok;
    ok = check(
        affected(21, 1, 4, 0) && !affected(21, 1, 2, 0),
        "control preview marks the selected target without a projectile path") && ok;
    ok = check(
        affected(22, 1, 4, 0) && !affected(22, 1, 1, 0),
        "summon preview marks only the summon position") && ok;
    ok = check(
        affected(23, 1, 0, 0) && !affected(23, 1, 1, 0),
        "time-stop preview starts from the caster rather than a surrounding area") && ok;
    ok = check(
        !affected(0, 1, 0, 0) && !affected(0, 1, 1, 0),
        "undefined move kind does not invent an affected range") && ok;
    return ok;
}

bool testMagicEditorMinimumLoop()
{
    QTemporaryDir directory;
    if (!check(directory.isValid(), "create magic editor temporary directory"))
        return false;

    const QString assetsRoot = QDir(directory.path()).filePath("assets");
    const QString magicDirectory = QDir(assetsRoot).filePath("ini/magic");
    const QString imageDirectory = QDir(assetsRoot).filePath("mpc/magic");
    const QString effectDirectory = QDir(assetsRoot).filePath("mpc/effect");
    const QString characterDirectory =
        QDir(assetsRoot).filePath("mpc/character");
    if (!check(QDir().mkpath(magicDirectory) &&
                   QDir().mkpath(imageDirectory) &&
                   QDir().mkpath(effectDirectory) &&
                   QDir().mkpath(characterDirectory),
               "create magic editor resource directories"))
    {
        return false;
    }

    const QString firstPath = QDir(magicDirectory).filePath("first.ini");
    const QString secondPath = QDir(magicDirectory).filePath("second.ini");
    QImage icon(32, 32, QImage::Format_ARGB32_Premultiplied);
    icon.fill(QColor(60, 150, 230));
    QImage effect(48, 24, QImage::Format_ARGB32_Premultiplied);
    effect.fill(QColor(230, 120, 60));
    QImage effectSecondFrame(48, 24, QImage::Format_ARGB32_Premultiplied);
    effectSecondFrame.fill(QColor(255, 210, 80));
    const std::vector<uint8_t> animatedEffectBytes =
        buildMpcFileFromImages({effect, effectSecondFrame}, 1, 20, 0);
    if (!check(writeRawFile(firstPath, magicFixture(QStringLiteral("第一式"))) &&
                   writeRawFile(secondPath, magicFixture(QStringLiteral("第二式"))) &&
                   icon.save(QDir(imageDirectory).filePath("icon.png")) &&
                   effect.save(QDir(effectDirectory).filePath("super.png")) &&
                   icon.save(QDir(characterDirectory).filePath("action.png")) &&
                   effect.save(QDir(characterDirectory).filePath("use-action.png")) &&
                   writeRawFile(
                       QDir(effectDirectory).filePath("fly.mpc"),
                       QByteArray(reinterpret_cast<const char*>(
                                      animatedEffectBytes.data()),
                                  static_cast<qsizetype>(
                                      animatedEffectBytes.size()))) &&
                   writeRawFile(
                       QDir(effectDirectory).filePath("hit.mpc"),
                       QByteArray(reinterpret_cast<const char*>(
                                      animatedEffectBytes.data()),
                                  static_cast<qsizetype>(
                                      animatedEffectBytes.size()))),
               "write magic editor fixtures"))
    {
        return false;
    }

    MagicEditorWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen, true);
    window.resize(1180, 820);
    window.setAssetsBasePath(assetsRoot);
    window.show();
    QApplication::processEvents();

    bool ok = check(window.openFile(firstPath), "open magic through focused editor");
    QApplication::processEvents();
    auto* list = window.findChild<QListWidget*>("magicDocumentList");
    auto* search = window.findChild<QLineEdit*>("magicSearchEdit");
    auto* name = window.findChild<QLineEdit*>("magicNameEdit");
    auto* intro = window.findChild<QPlainTextEdit*>("magicIntroductionEdit");
    auto* moveKind = window.findChild<QComboBox*>("magicMoveKindCombo");
    auto* specialKind =
        window.findChild<QComboBox*>("magicSpecialKindCombo");
    auto* alphaBlend =
        window.findChild<QComboBox*>("magicAlphaBlendCombo");
    auto* previewLevel =
        window.findChild<QSpinBox*>("magicPreviewLevelSpin");
    auto* speed = window.findChild<QSpinBox*>("magicSpeedSpin");
    auto* waitFrame = window.findChild<QSpinBox*>("magicWaitFrameSpin");
    auto* lifeFrame = window.findChild<QSpinBox*>("magicLifeFrameSpin");
    auto* flyingLum = window.findChild<QSpinBox*>("magicFlyingLumSpin");
    auto* vanishLum = window.findChild<QSpinBox*>("magicVanishLumSpin");
    auto* levelEffect =
        window.findChild<QLabel*>("magicSelectedLevelEffectLabel");
    auto* table = window.findChild<QTableWidget*>("magicLevelTable");
    auto* undo = window.findChild<QUndoStack*>("magicUndoStack");
    auto* playtest = window.findChild<QAction*>("magicPlaytestAction");
    auto* iconPreview = window.findChild<MpcPreviewLabel*>("magicIconPreview");
    auto* flyingPreview =
        window.findChild<MpcPreviewLabel*>("magicFlyingImagePreview");
    auto* vanishPreview =
        window.findChild<MpcPreviewLabel*>("magicVanishImagePreview");
    auto* superModePreview =
        window.findChild<MpcPreviewLabel*>("magicSuperModeImagePreview");
    auto* attackFile =
        window.findChild<QComboBox*>("magicAttackFileCombo");
    ok = check(list && list->count() == 2 && search && name && intro &&
                   moveKind && specialKind && alphaBlend && previewLevel &&
                   speed && waitFrame && lifeFrame && flyingLum && vanishLum &&
                   levelEffect && table && undo && playtest && iconPreview &&
                   flyingPreview && vanishPreview && superModePreview && attackFile,
               "expose searchable list, authoring fields, levels, previews and actions") && ok;
    ok = check(name && name->text() == QStringLiteral("第一式") &&
                   table && table->item(1, 1)->text() == QStringLiteral("10") &&
                   table->item(1, 4)->text() == QStringLiteral("4"),
               "show identity and inherited level values") && ok;
    ok = check(moveKind &&
                   moveKind->itemText(moveKind->findData(10)) ==
                       QStringLiteral("直线移动") &&
                   moveKind->itemText(moveKind->findData(13)) ==
                       QStringLiteral("对自身"),
               "describe moving-line and self effects in author-facing terms") && ok;
    ok = check(previewLevel && previewLevel->value() == 1 &&
                   levelEffect && levelEffect->text() == QStringLiteral("10") &&
                   moveKind && moveKind->currentData().toInt() == 11 &&
                   specialKind && specialKind->currentData().toInt() == 2 &&
                   alphaBlend && alphaBlend->currentData().toInt() == 1 &&
                   speed && speed->value() == 8 && waitFrame->value() == 4 &&
                   lifeFrame->value() == 40 && flyingLum->value() == 15 &&
                   vanishLum->value() == 24,
                "show the selected level's effective action and visual behavior") && ok;
    ok = check(iconPreview && !iconPreview->currentPixmapSize().isEmpty() &&
                   superModePreview && !superModePreview->currentPixmapSize().isEmpty(),
                "preview referenced static magic images") && ok;
    ok = check(flyingPreview && !flyingPreview->currentPixmapSize().isEmpty() &&
                   flyingPreview->isAnimationPlaying(),
                "continuously play the flight effect preview") && ok;
    ok = check(vanishPreview && !vanishPreview->currentPixmapSize().isEmpty() &&
                   vanishPreview->isAnimationPlaying(),
                "continuously play the hit effect preview") && ok;
    auto* playbackButton = window.findChild<QPushButton*>("magicFlyingImagePreviewPlayButton");
    const QByteArray beforePlayback = window.desktopRunDocumentSnapshot().bytes;
    ok = check(playbackButton, "flight preview exposes playback controls") && ok;
    if (playbackButton)
    {
        playbackButton->click();
        flyingPreview->seekAnimationFrame(1);
        ok = check(!flyingPreview->isAnimationPlaying() && window.desktopRunDocumentSnapshot().bytes == beforePlayback,
            "preview pause and stepping do not change magic data") && ok;
    }
    ok = check(attackFile && attackFile->currentText() ==
                       QStringLiteral("second.ini") &&
                   attackFile->findText(QStringLiteral("first.ini")) >= 0,
               "offer existing magic files for the practice attack effect") && ok;

    auto* resourcesGroup =
        window.findChild<QGroupBox*>("magicResourcesGroup");
    ok = check(TranslationManager::instance().setLanguage("en_US"),
               "switch magic editor to English") && ok;
    QApplication::processEvents();
    ok = check(playtest->text() == QStringLiteral("Playtest Current Skill") &&
                   resourcesGroup &&
                   resourcesGroup->title() == QStringLiteral("Images and Sounds") &&
                   moveKind->itemText(moveKind->findData(10)) ==
                       QStringLiteral("Moving Line") &&
                   moveKind->itemText(moveKind->findData(13)) ==
                       QStringLiteral("Self") &&
                   table->horizontalHeaderItem(6)->text() ==
                       QStringLiteral("Attack Distance"),
               "retranslate the open magic editor without losing state") && ok;
    ok = check(TranslationManager::instance().setLanguage("zh_TW"),
               "switch magic editor to Traditional Chinese") && ok;
    QApplication::processEvents();
    ok = check(playtest->text() == QString::fromUtf8("試玩目前武功") &&
                   resourcesGroup->title() == QString::fromUtf8("圖片與聲音") &&
                   moveKind->itemText(moveKind->findData(10)) ==
                       QString::fromUtf8("直線移動") &&
                   moveKind->itemText(moveKind->findData(13)) ==
                       QString::fromUtf8("對自身") &&
                   table->horizontalHeaderItem(6)->text() ==
                       QString::fromUtf8("攻擊距離"),
               "translate the open magic editor to Traditional Chinese") && ok;
    ok = check(TranslationManager::instance().setLanguage("zh_CN"),
               "restore source language after translation checks") && ok;
    QApplication::processEvents();

    previewLevel->setValue(2);
    QApplication::processEvents();
    ok = check(table->currentRow() == 1 && window.selectedLevel() == 2 &&
                   moveKind->currentData().toInt() == 10 &&
                   speed->value() == 12 &&
                   specialKind->currentData().toInt() == 3,
                "switch level beside the preview and show its effective behavior") && ok;
    const int immobilizeIndex = specialKind->findData(10);
    ok = check(immobilizeIndex >= 0 && specialKind->itemText(immobilizeIndex) == QStringLiteral("定身"),
               "offer immobilize for an attack magic level") && ok;
    if (immobilizeIndex >= 0)
        specialKind->setCurrentIndex(immobilizeIndex);
    table->setCurrentCell(0, 1);
    QApplication::processEvents();
    ok = check(previewLevel->value() == 1 && window.selectedLevel() == 1 &&
                   moveKind->currentData().toInt() == 11,
                "keep the level table and nearby preview selector synchronized") && ok;

    speed->setValue(33);
    QApplication::processEvents();
    ok = check(window.desktopRunDocumentSnapshot().bytes.contains("Speed=33"),
               "edit the selected level's movement and presentation values") && ok;

    search->setText(QStringLiteral("第二式"));
    QApplication::processEvents();
    int visibleItems = 0;
    for (int index = 0; index < list->count(); ++index)
        visibleItems += list->item(index)->isHidden() ? 0 : 1;
    ok = check(visibleItems == 1,
               "filter magic list by author-facing name") && ok;
    search->clear();

    bool playtestRequested = false;
    QObject::connect(&window, &MagicEditorWindow::playtestRequested,
                     [&playtestRequested]() { playtestRequested = true; });
    name->setText(QStringLiteral("第一式·改"));
    intro->setPlainText(QStringLiteral("尚未离开输入框的修改"));
    auto* pendingUndo = window.findChild<QAction*>("magicUndoAction");
    ok = check(pendingUndo && pendingUndo->isEnabled(), "focused magic input enables the author undo action") && ok;
    pendingUndo->trigger();
    ok = check(name->text() == QStringLiteral("第一式"), "undo focused magic text before leaving its input") && ok;
    window.findChild<QAction*>("magicRedoAction")->trigger();
    playtest->trigger();
    QApplication::processEvents();
    const DesktopRunDocumentSnapshot dirtySnapshot =
        window.desktopRunDocumentSnapshot();
    ok = check(playtestRequested && window.hasUnsavedChanges() &&
                   dirtySnapshot.type == ProjectDocumentType::Magic &&
                   dirtySnapshot.dirty && dirtySnapshot.serializationSupported &&
                   dirtySnapshot.bytes.contains(
                       QStringLiteral("Name=第一式·改").toUtf8()) &&
                   dirtySnapshot.bytes.contains(
                       QStringLiteral("Intro=尚未离开输入框的修改").toUtf8()) &&
                   dirtySnapshot.bytes.contains("UnknownFlag=keep-me"),
               "flush focused text fields into the exact playtest overlay snapshot") && ok;

    undo->undo();
    ok = check(name->text() == QStringLiteral("第一式"),
               "undo grouped pending text changes") && ok;
    undo->redo();
    ok = check(name->text() == QStringLiteral("第一式·改"),
               "redo grouped pending text changes") && ok;

    table->item(1, 1)->setText(QStringLiteral("77"));
    QApplication::processEvents();
    ok = check(window.desktopRunDocumentSnapshot().bytes.contains("Effect=77"),
               "edit a level-specific magic parameter") && ok;
    ok = check(window.saveFile() && !window.hasUnsavedChanges(),
               "save the current magic without a separate technical workflow") && ok;

    MagicDocument reopened;
    QString error;
    ok = check(reopened.openFile(firstPath, &error) &&
                   reopened.text(MagicTextField::Name) ==
                       QStringLiteral("第一式·改") &&
                   reopened.effectiveInteger(MagicIntegerField::Effect, 2) == 77 &&
                   reopened.effectiveInteger(MagicIntegerField::SpecialKind, 2) == 10 &&
                   reopened.serializedBytes().contains("UnknownFlag=keep-me"),
               "reopen the editor save and retain hidden fields") && ok;
    const QList<ProjectDocumentState> states = window.currentProjectDocuments();
    ok = check(states.size() == 1 &&
                   states.front().type == ProjectDocumentType::Magic &&
                   !states.front().dirty,
               "publish one clean magic document to the shared workspace registry") && ok;
    ok = check(MagicEditorWindow::isMagicFilePath(firstPath) &&
                   !MagicEditorWindow::isMagicFilePath(
                       QDir(assetsRoot).filePath("ini/npc/first.ini")),
               "route only ini/magic files to the magic editor") && ok;

    window.hide();
    return ok;
}
}

namespace
{
bool testContentAuthoringLifecycle()
{
    using namespace TestSupport;
    QTemporaryDir temporary;
    const QString root = temporary.path();
    MagicEditorWindow window;
    window.setAssetsBasePath(root);
    QString error;
    const QString first = window.createMagicFile(QStringLiteral("测试飞剑"), false, &error);
    bool ok = check(!first.isEmpty() && QFileInfo(first).isFile() && window.openFile(first),
        "create and open a magic in an empty project without preparing INI files: " + error);
    if (!ok) return false;
    window.resize(940, 620);
    window.show();
    QApplication::processEvents();
    const auto scrollAreas = window.findChildren<QScrollArea*>();
    ok = check(!scrollAreas.isEmpty() && scrollAreas.first()->horizontalScrollBar()->maximum() == 0,
        "the normal-width magic editor keeps the range preview inside its viewport without horizontal scrolling") && ok;
    window.hide();
    const QString firstName = QFileInfo(first).fileName();
    ok = check(window.findChild<QAction*>("magicNewAction")->isEnabled() &&
        window.findChild<QAction*>("magicDuplicateAction")->isEnabled(),
        "expose simple create and duplicate actions") && ok;
    const QByteArray original = readRawFile(first);
    const QString copied = window.createMagicFile(QStringLiteral("测试飞剑"), true, &error);
    ok = check(!copied.isEmpty() && copied != first && readRawFile(first) == original &&
        !window.hasUnsavedChanges(),
        "duplicate an untouched magic without changing its file or marking its source dirty") && ok;
    const QString fresh = window.createMagicFile(QStringLiteral("独立新武功"), false, &error);
    ok = check(!fresh.isEmpty() && readRawFile(first) == original && !window.hasUnsavedChanges(),
        "creating a new magic leaves the selected source unchanged") && ok;
    auto* pendingName = window.findChild<QLineEdit*>("magicNameEdit");
    pendingName->setText(QStringLiteral("正在输入的名称"));
    ok = check(window.hasUnsavedChanges() && window.findChild<QAction*>("magicSaveAction")->isEnabled() &&
        window.desktopRunDocumentSnapshot().bytes.contains(QStringLiteral("正在输入的名称").toUtf8()),
        "a focused text edit enables Save and is included in playtest and close checks before losing focus") && ok;
    pendingName->setText(QStringLiteral("测试飞剑"));
    ok = check(!window.hasUnsavedChanges(), "reverting pending text leaves a clean source") && ok;
    MagicDocument copy;
    ok = check(copy.openFile(copied) && copy.text(MagicTextField::Name) == QStringLiteral("测试飞剑"),
        "open a copied magic as a normal resource") && ok;
    const QString script = QDir(root).filePath("script/map/test/use.lua");
    const QString textScript = QDir(root).filePath("script/map/test/use.txt");
    const QString other = QDir(root).filePath("ini/magic/other.ini");
    const QString actor = QDir(root).filePath("ini/npc/actor.ini");
    const QString goods = QDir(root).filePath("ini/goods/item.ini");
    const QString profile = QDir(root).filePath("game_profile.ini");
    ok = check(QDir().mkpath(QFileInfo(script).path()) && QDir().mkpath(QFileInfo(actor).path()) &&
        QDir().mkpath(QFileInfo(goods).path()), "prepare reference fixture directories") && ok;
    const QByteArray scriptBytes = QByteArray("\xEF\xBB\xBF") + QStringLiteral(
        "-- addmagic(\"%1\") is a comment\r\n"
        "say(\"%1\")\r\naddmagic(\"%1\")\r\n"
        "npcusemagic(\"target\", [=[%1]=], 4, 5)\r\n"
        "addmagic(prefix .. \".ini\")\r\nobject.addmagic(\"%1\")\r\n").arg(firstName).toUtf8();
    ok = check(writeRawFile(script, scriptBytes) &&
        writeRawFile(textScript, QStringLiteral("addmagic(\"%1\")\r\n").arg(firstName).toUtf8()) &&
        writeRawFile(other, QByteArray("\xEF\xBB\xBF") + QStringLiteral("; keep\r\n[Init]\r\nName=other\r\nAttackFile=%1 ; keep this comment\r\nUnknown=preserved\r\n").arg(firstName).toUtf8()) &&
        writeRawFile(actor, QStringLiteral("[Init]\r\nFlyInis=%1:3;missing.ini:5\r\n").arg(firstName).toUtf8()) &&
        writeRawFile(goods, QStringLiteral("[Init]\r\nFlyIni=missing.ini[2],%1[3]\r\n").arg(firstName).toUtf8()) &&
        writeRawFile(profile, QStringLiteral("[Game]\nId=AUTHORING_TEST\nType=1\nVersion=1.0.0\n[LevelUp]\nRandomEffects=%1,missing.ini\n").arg(firstName).toUtf8()),
        "prepare real script and INI references") && ok;
    const auto report = window.currentReferences();
    ok = check(report.errors.isEmpty() && report.occurrences.size() == 7 && report.dynamicReferences.size() == 1,
        "find typed literal calls and linked magic fields while distinguishing dynamic calls and ordinary text") && ok;
    ok = check(!window.deleteMagicFile(&error) && QFileInfo(first).isFile(),
        "reject deletion of a referenced magic without losing its file") && ok;
    window.setFileMutationPreflight([](const QStringList&, QString& reason)
    {
        reason = QStringLiteral("unsaved reference");
        return false;
    });
    ok = check(!window.renameMagicFile("renamed.ini", &error) && readRawFile(first) == original &&
        readRawFile(script) == scriptBytes && !QFileInfo(QDir(root).filePath("ini/magic/renamed.ini")).exists(),
        "cancel a mutation involving an unsaved reference before any file is written") && ok;
    window.setFileMutationPreflight({});
    ok = check(window.renameMagicFile("renamed.ini", &error), "rename a magic and its exact references together: " + error) && ok;
    const QByteArray renamedScript = readRawFile(script);
    ok = check(!QFileInfo(first).exists() && QFileInfo(window.currentFilePath()).fileName() == "renamed.ini" &&
        renamedScript.startsWith("\xEF\xBB\xBF") && readRawFile(other).startsWith("\xEF\xBB\xBF") &&
        renamedScript.contains("addmagic(\"renamed.ini\")") &&
        readRawFile(textScript).contains("addmagic(\"renamed.ini\")") &&
        renamedScript.contains("npcusemagic(\"target\", \"renamed.ini\"") &&
        renamedScript.contains(QStringLiteral("say(\"%1\")").arg(firstName).toUtf8()) &&
        renamedScript.contains(QStringLiteral("-- addmagic(\"%1\")").arg(firstName).toUtf8()) &&
        renamedScript.contains(QStringLiteral("object.addmagic(\"%1\")").arg(firstName).toUtf8()) &&
        readRawFile(other).contains("AttackFile=renamed.ini ; keep this comment") &&
        readRawFile(actor).contains("FlyInis=renamed.ini:3;missing.ini:5") &&
        readRawFile(goods).contains("FlyIni=missing.ini[2],renamed.ini[3]") &&
        readRawFile(profile).contains("RandomEffects=renamed.ini,missing.ini") &&
        readRawFile(other).contains("Unknown=preserved"),
        "rewrite only actual reference arguments and fields, preserving comments, ordinary text and unrelated fields") && ok;
    DesktopRunDocumentSnapshot snapshot;
    snapshot.filePath = script;
    snapshot.type = ProjectDocumentType::Script;
    snapshot.serializationSupported = true;
    snapshot.dirty = true;
    snapshot.bytes = "addmagic(\"unsaved.ini\")\n";
    const auto overlay = ContentAuthoring::references(ContentKind::Magic, root, "unsaved.ini", {snapshot});
    ok = check(overlay.occurrences.size() == 1 && overlay.fileBytes.value(script) == snapshot.bytes,
        "reference checks include unsaved editor content") && ok;
    const QString disposable = window.createMagicFile("disposable", false, &error);
    ok = check(!disposable.isEmpty() && window.openFile(disposable) && window.deleteMagicFile(&error) &&
        !QFileInfo(disposable).exists() && window.currentFilePath().isEmpty(),
        "move an unused generated magic to the system trash and clear its document") && ok;
    const QString protectedPath = QDir(root).filePath("protected.ini");
    const QString newPath = QDir(root).filePath("unexpected.ini");
    ok = check(writeRawFile(protectedPath, "expected"), "prepare checked removal") && ok;
    {
        DurableFileTransaction transaction(root);
        ok = check(transaction.addBytesWrite(newPath, "new", error) &&
            transaction.addRemovalChecked(protectedPath, "expected", error) &&
            writeRawFile(protectedPath, "external") && !transaction.commit(error) &&
            readRawFile(protectedPath) == "external" && !QFileInfo(newPath).exists(),
            "an external change prevents both removal and the rest of a rename transaction") && ok;
    }
    return ok;
}

bool testMagicDependencyEditing()
{
    using namespace TestSupport;
    QTemporaryDir temporary;
    const QString base = temporary.filePath("base");
    const QString local = temporary.filePath("local");
    bool ok = check(QDir().mkpath(QDir(base).filePath("ini/magic")) && QDir().mkpath(local) &&
        QDir().mkpath(temporary.filePath("common")) &&
        writeRawFile(temporary.filePath("resources.ini"), "[Collection]\nCommonPath=common\n") &&
        writeRawFile(QDir(base).filePath("game_profile.ini"),
        "[Game]\nId=BASE\nType=1\nVersion=1.0.0\n") &&
        writeRawFile(QDir(local).filePath("game_profile.ini"),
        "[Game]\nId=LOCAL\nType=1\nVersion=1.0.0\n[Resource]\nDependencyId=BASE\n"),
        "create a project with a declared base resource") ;
    const QString baseFile = QDir(base).filePath("ini/magic/inherited.ini");
    const QString localFile = QDir(local).filePath("ini/magic/inherited.ini");
    const QByteArray bytes = magicFixture(QStringLiteral("基础武功"));
    ok = check(writeRawFile(baseFile, bytes), "write a magic only in the base resource") && ok;
    ok = check(writeRawFile(QDir(base).filePath("ini/magic/relation.ini"), "[Conquer]\nLeague00=-1\n"),
        "prepare a non-magic configuration in the magic directory") && ok;
    ok = check(ContentAuthoring::unusedFileName(ContentKind::Magic, local, "relation") != "relation.ini",
        "new magic names also avoid existing non-magic files") && ok;
    MagicEditorWindow window;
    window.setAssetsBasePath(local);
    const auto entries = ContentAuthoring::resources(ContentKind::Magic, local);
    if (entries.size() != 1)
    {
        const auto resolution = ResourcePackScanner::resolveContentRoots(local);
        QString details = QStringLiteral("Dependency fixture entries=%1; diagnostics=%2; missing=%3; recovery=%4")
            .arg(entries.size()).arg(resolution.catalogDiagnostics.join(" | "),
                resolution.missingDependencyIds.join(","), resolution.recoveryErrors.join(" | "));
        for (const auto& item : resolution.roots)
            details += QStringLiteral("; root=%1 id=%2 available=%3").arg(item.rootPath,item.id).arg(item.available);
        return check(false, details);
    }
    QString dialogError;
    QTimer dialogCloser;
    QObject::connect(&dialogCloser, &QTimer::timeout, [&dialogError]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* message = qobject_cast<QMessageBox*>(widget))
            {
                dialogError = message->text();
                message->reject();
            }
    });
    dialogCloser.start(20);
    const bool opened = window.openFile(localFile);
    dialogCloser.stop();
    ok = check(entries.size() == 1 && opened &&
        window.currentFilePath() == localFile && !QFileInfo(localFile).exists(),
        QStringLiteral("list inherited magics and open them using the project logical path: entries=%1 opened=%2 actual=%3 expected=%4 localExists=%5 error=%6")
            .arg(entries.size()).arg(opened).arg(window.currentFilePath(), localFile).arg(QFileInfo(localFile).exists()).arg(dialogError)) && ok;
    if (entries.size() != 1 || window.currentFilePath().isEmpty()) return false;
    QString openedAttack;
    QObject::connect(&window, &MagicEditorWindow::openMagicFileRequested, &window,
        [&](const QString& path) { openedAttack = path; });
    window.findChild<QComboBox*>("magicAttackFileCombo")->setCurrentText(QFileInfo(baseFile).fileName());
    dialogCloser.start(10);
    window.findChild<QPushButton*>("magicOpenAttackFileButton")->click();
    dialogCloser.stop();
    ok = check(openedAttack == baseFile, "opening an inherited linked magic resolves its actual base file") && ok;
    window.findChild<QUndoStack*>()->undo();
    auto* name = window.findChild<QLineEdit*>("magicNameEdit");
    name->setText(QStringLiteral("本项目武功"));
    ok = check(window.saveFile() && readRawFile(baseFile) == bytes && QFileInfo(localFile).isFile(),
        "save inherited changes only into the current project") && ok;
    MagicDocument localDocument;
    ok = check(localDocument.openFile(localFile) && localDocument.text(MagicTextField::Name) == QStringLiteral("本项目武功"),
        "reopen the local version without changing the base") && ok;
    ok = check(window.deleteMagicFile() && !QFileInfo(localFile).exists() && readRawFile(baseFile) == bytes &&
        window.currentFilePath() == localFile && !window.findChild<QAction*>("magicDeleteAction")->isEnabled(),
        "deleting the local override restores the base magic and never deletes the base") && ok;
    return ok;
}
}

int main(int argc, char* argv[])
{
    if (argc == 2 && QString::fromLatin1(argv[1]) == QStringLiteral("--document"))
    {
        QCoreApplication application(argc, argv);
        return testMagicDocumentRoundTrip() ? 0 : 1;
    }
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
    ok = testPreviewPlaybackControls() && ok;
    ok = testLinkedMagicEditing() && ok;
    ok = testMagicDocumentRoundTrip() && ok;
    ok = testMagicRangePreviewRegionShapes() && ok;
    ok = testMagicRangePreviewMovementShapes() && ok;
    ok = testMagicEditorMinimumLoop() && ok;
    ok = testContentAuthoringLifecycle() && ok;
    ok = testMagicDependencyEditing() && ok;
    return ok ? 0 : 1;
}
