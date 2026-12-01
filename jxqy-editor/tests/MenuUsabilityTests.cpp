#include <QtWidgets>
#define private public
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "../ui/MenuEditorWindow.h"
#include "../ui/DisplayPropertyEditor.h"
#include "../core/INIFileEditor.h"
#include <iostream>

namespace
{
bool check(bool value, const char* message)
{
    if (!value) std::cerr << "FAILED menu usability: " << message << '\n';
    return value;
}

bool put(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

void settle()
{
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
}

bool select(MenuEditorWindow& editor, const QString& name)
{
    auto* tree = editor.findChild<QTreeWidget*>("componentTree");
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->text(1) == name)
        {
            tree->setCurrentItem(tree->topLevelItem(i));
            settle();
            return true;
        }
    return false;
}

void key(QWidget* target, int code, const QString& text = {})
{
    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, text);
    QApplication::sendEvent(target, &press);
    QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier, text);
    QApplication::sendEvent(target, &release);
    settle();
}

void drag(QWidget* target, const QPoint& start, const QPoint& end)
{
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(start), QPointF(target->mapToGlobal(start)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &press);
    QMouseEvent move(QEvent::MouseMove, QPointF(end), QPointF(target->mapToGlobal(end)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(end), QPointF(target->mapToGlobal(end)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(target, &release);
    settle();
}

bool titleWindowPreview()
{
    QTemporaryDir temporary;
    const QString root = temporary.path(), pack = root + "/pack";
    bool ok = put(root + "/resources.ini", "[Collection]\nCommonPath=common\n")
        && put(pack + "/game_profile.ini", "[Game]\nId=TITLE_PREVIEW\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")
        && put(pack + "/ini/ui/title/window.ini", "[Init]\nWidth=640\nHeight=480\nAlign=alCenter\nAlignX=17\nAlignY=-11\nScale=0.75\nKeepAspect=false\nStretch=false\nImage=bmp/ui/title/background.png\n");
    QByteArray menu("[menu]\nwindow=ini/ui/title/window.ini\n");
    const QStringList names = {"initBtn", "loadBtn", "teamBtn", "exitBtn"};
    for (int index = 0; index < names.size(); ++index)
    {
        const QByteArray name = names[index].toUtf8();
        menu += "[component" + QByteArray::number(index + 1) + "]\nname=" + name
            + "\ntype=Button\nfile=ini/ui/title/" + name + ".ini\n";
        ok = put(pack + "/ini/ui/title/" + names[index] + ".ini", "[Init]\nLeft=35\nTop="
            + QByteArray::number(25 + index * 70) + "\nWidth=60\nHeight=20\nStretch=false\nUp=0\nDown=0\nImage=bmp/ui/title/button.png\n") && ok;
    }
    ok = put(pack + "/ini/ui/title/title.menu.ini", menu) && ok;
    QByteArray systemMenu("[menu]\nwindow=ini/ui/system/window.ini\n");
    const QStringList systemNames = {"returnBtn", "saveloadBtn", "optionBtn", "quitBtn"};
    for (int index = 0; index < systemNames.size(); ++index)
        systemMenu += "[component" + QByteArray::number(index + 1) + "]\nname=" + systemNames[index].toUtf8()
            + "\ntype=Button\nfile=ini/ui/title/" + names[index].toUtf8() + ".ini\n";
    ok = put(pack + "/ini/ui/system/system.menu.ini", systemMenu)
        && put(pack + "/ini/ui/system/window.ini", "[Init]\nWidth=640\nHeight=480\nAlign=0x1\nKeepAspect=true\nStretch=false\nImage=bmp/ui/title/background.png\n") && ok;
    QDir().mkpath(root + "/common");
    QDir().mkpath(pack + "/bmp/ui/title");
    QImage background(640, 480, QImage::Format_ARGB32), button(60, 20, QImage::Format_ARGB32);
    background.fill(QColor(32, 64, 96)); button.fill(QColor(220, 40, 20));
    ok = background.save(pack + "/bmp/ui/title/background.png") && button.save(pack + "/bmp/ui/title/button.png") && ok;
    if (!ok) return false;
    MenuEditorWindow editor;
    editor.resize(1200, 800);
    if (!editor.setAssetsBasePath(pack) || !editor.selectPage("title")) return false;
    editor.show(); settle();
    auto* canvas = editor.findChild<MenuPreviewCanvas*>();
    const auto sourceFiles = [&]()
    {
        QMap<QString, QByteArray> result;
        QDirIterator files(pack, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) { QFile file(files.next()); if (file.open(QIODevice::ReadOnly)) result[file.fileName()] = file.readAll(); }
        return result;
    };
    const auto before = sourceFiles();
    auto* pages = editor.findChild<QComboBox*>("menuPageCombo");
    pages->lineEdit()->setText(QString::fromUtf8("不存在的页面"));
    QMetaObject::invokeMethod(pages->lineEdit(), "editingFinished", Qt::DirectConnection);
    ok = check(editor.currentPage() == "title" && pages->currentText() == pages->itemText(pages->findData("title")),
        "unmatched search text restores the actual page name instead of mislabeling the canvas") && ok;
    struct Viewport { QSize size; QRect firstButton; };
    // Expected bounds use Title's forced full-window uniform transform, including Element's truncation.
    const QList<Viewport> cases = {{{640,480},{35,25,60,20}}, {{1280,720},{212,37,90,30}},
        {{640,1000},{35,285,60,20}}, {{1537,913},{226,47,114,38}}};
    editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
    for (const auto& value : cases)
    {
        editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(value.size.width());
        editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(value.size.height());
        settle(); editor.findChild<QPushButton*>("menuPreviewActualSize")->click(); settle();
        for (int state = 0; state < 3; ++state)
        {
            editor.findChild<QComboBox*>("menuPreviewButtonState")->setCurrentIndex(state); settle();
            const auto& first = canvas->components.first();
            ok = check(first.rect == value.firstButton && first.stretch,
                "title button geometry uses the runtime aspect fit instead of raw window flags") && ok;
            QImage image(canvas->size(), QImage::Format_ARGB32); image.fill(Qt::transparent); canvas->render(&image);
            const auto sample = [&](const QPoint& point) { return image.pixelColor(point + QPoint(20,20)); };
            ok = check(sample(value.firstButton.topLeft() + QPoint(3,3)) == QColor(220,40,20)
                && sample(value.firstButton.bottomRight() - QPoint(3,3)) == QColor(220,40,20)
                && sample(QPoint(value.firstButton.right()+4, value.firstButton.center().y())) == QColor(32,64,96),
                "title button pixels scale with their geometry on wide, tall and custom windows in all states") && ok;
        }
    }
    editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(0); settle();
    ok = check(canvas->menuRect.size() == QSize(640,480) && canvas->components.first().rect == QRect(35,25,60,20),
        "returning from title window preview restores native design coordinates") && ok;
    if (!editor.selectPage("system")) return false;
    editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(1280);
    editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(720);
    editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1); settle();
    editor.findChild<QPushButton*>("menuPreviewActualSize")->click(); settle();
    QImage systemImage(canvas->size(), QImage::Format_ARGB32); systemImage.fill(Qt::transparent); canvas->render(&systemImage);
    ok = check(canvas->components.first().rect == QRect(212,37,90,30)
        && systemImage.pixelColor(QPoint(25,520)) == QColor(20,23,27)
        && systemImage.pixelColor(QPoint(420,520)) == QColor(32,64,96),
        "ordinary aspect-fit panels also center their background and child geometry with numeric alClient") && ok;
    ok = check(!editor.currentProjectDocuments().first().dirty && sourceFiles() == before,
        "title window size and button state previews never rewrite authoring data") && ok;
    editor.close();
    return ok;
}

bool staticTextControls()
{
    ComponentPropertyEditor properties;
    properties.resize(500,700); properties.show();
    bool ok = true;
    for (int round = 0; round < 2; ++round)
        for (const auto& type : QStringList{"Label", "TextButton", "FlatTextButton", "CheckBox", "RoundButton", "DragRoundButton", "TalkLabel"})
        {
            properties.setComponentType(type);
            properties.setMenuEditableFields({"text", "font", "color", "range"}, {});
            settle();
            auto* text = properties.findChild<QLineEdit*>("textEdit");
            ok = check(text->isVisible() && text->isEnabled(), "every supported static text type exposes its content input after repeated type changes") && ok;
            text->setText(QString::fromUtf8("新标题"));
            ok = check(properties.getProperties().text == QString::fromUtf8("新标题"), "visible static text edits reach the common property model") && ok;
            properties.setMenuEditableFields({"font", "color"}, {});
            ok = check(!text->isVisible() && !text->isEnabled(), "runtime-owned text remains unavailable rather than exposing an ineffective editor") && ok;
        }
    properties.close();

    properties.show();
    properties.setComponentType("ImageContainer");
    properties.setMenuEditableFields({"stretch", "nineslice", "nineslicewidth"}, {});
    ok = check(properties.findChild<QLabel*>("imageBorderScalingHelp")->isVisible(), "supported images explain border scaling inline") && ok;
    properties.setComponentType("Button");
    properties.setMenuEditableFields({"stretch", "nineslice", "nineslicewidth"}, {});
    ok = check(!properties.findChild<QLabel*>("imageBorderScalingHelp")->isVisible()
        && !properties.findChild<DisplayPropertyEditor*>("runtime_nineslice")->isVisible(), "ordinary buttons never expose unsupported border scaling") && ok;
    properties.close();

    QTemporaryDir temporary;
    const QString root = temporary.path(), pack = root + "/pack", directory = pack + "/ini/ui/mapthumbnail/";
    ok = put(root + "/resources.ini", "[Collection]\nCommonPath=common\n") && ok;
    QDir().mkpath(root + "/common");
    ok = put(pack + "/game_profile.ini", "[Game]\nId=STATIC_MAP_TEXT\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")
        && put(directory + "mapthumbnail.menu.ini", "[menu]\nwindow=ini/ui/mapthumbnail/window.ini\n[component1]\nname=thumbnailContainer\ntype=ImageContainer\nfile=ini/ui/mapthumbnail/thumb.ini\n[component2]\nname=heading\ntype=Label\nfile=ini/ui/mapthumbnail/heading.ini\n[component3]\nname=closeButton\ntype=TextButton\nfile=ini/ui/mapthumbnail/close.ini\n[component4]\nname=hint\ntype=Label\nfile=ini/ui/mapthumbnail/hint.ini\n[component5]\nname=mapNameLabel\ntype=Label\nfile=ini/ui/mapthumbnail/name.ini\n")
        && put(directory + "window.ini", "[Init]\nWidth=640\nHeight=480\nAlign=alCenter\n")
        && put(directory + "thumb.ini", "[Init]\nLeft=20\nTop=70\nWidth=500\nHeight=300\n")
        && put(directory + "heading.ini", QString::fromUtf8("[Init]\nLeft=20\nTop=12\nWidth=500\nHeight=30\nText=舆图\nFont=18\n").toUtf8())
        && put(directory + "close.ini", "[Init]\nLeft=500\nTop=400\nWidth=90\nHeight=28\nText=Back\n")
        && put(directory + "hint.ini", "[Init]\nLeft=20\nTop=440\nWidth=500\nHeight=28\nText=Map hint\n")
        && put(directory + "name.ini", "[Init]\nLeft=20\nTop=40\nWidth=500\nHeight=28\nText=Hidden name\n") && ok;
    if (!ok) return false;
    MenuEditorWindow editor;
    editor.resize(1200,800); editor.show();
    if (!editor.setAssetsBasePath(pack) || !editor.selectPage("mapthumbnail") || !select(editor,"heading")) return false;
    settle(); auto* text = editor.findChild<QLineEdit*>("textEdit");
    ok = check(text->isVisible() && text->isEnabled() && text->text() == QString::fromUtf8("舆图"), "the actual map heading has an editable content field") && ok;
    text->setText(QString::fromUtf8("江湖地图"));
    editor.findChild<QPushButton*>("menuPreviewActualSize")->click(); settle();
    auto* canvas = editor.findChild<MenuPreviewCanvas*>();
    drag(canvas, QPoint(290,47), QPoint(315,64));
    auto* left = editor.findChild<QSpinBox*>("leftSpin");
    auto* top = editor.findChild<QSpinBox*>("topSpin");
    ok = check(left->value() == 45 && top->value() == 29, "canvas dragging updates the real heading position") && ok;
    editor.findChild<QSpinBox*>("labelFontSpin")->setValue(24);
    ok = check(left->value() == 45 && top->value() == 29, "changing font size keeps the position produced by dragging") && ok;
    drag(canvas, QPoint(65,49), QPoint(59,45));
    editor.findChild<QSpinBox*>("labelFontSpin")->setValue(26);
    editor.findChild<QLineEdit*>("labelColorEdit")->setText("0xFF234F43");
    ok = check(left->value() == 39 && top->value() == 25
        && editor.findChild<QSpinBox*>("widthSpin")->value() == 506
        && editor.findChild<QSpinBox*>("heightSpin")->value() == 34,
        "font and color edits retain the position and size from a corner resize") && ok;
    if (!select(editor,"closeButton")) return false;
    ok = check(text->isVisible() && text->isEnabled(), "the actual map TextButton also exposes its caption") && ok;
    text->setText(QString::fromUtf8("关闭地图"));
    if (!select(editor,"hint")) return false;
    ok = check(editor.findChild<QTreeWidget*>("componentTree")->currentItem()->text(0) == QString::fromUtf8("提示文字")
        && text->isVisible() && text->isEnabled(), "map hint is clearly named and exposes its real text control") && ok;
    text->setText(QString::fromUtf8("选择地图位置"));
    if (!select(editor,"mapNameLabel")) return false;
    ok = check(editor.findChild<QTreeWidget*>("componentTree")->currentItem()->text(0).contains(QString::fromUtf8("游戏中隐藏"))
        && !text->isVisible() && !text->isEnabled(), "runtime-hidden map name is explicitly identified instead of implying a visible editable object") && ok;
    ok = check(editor.saveCurrentPage(), "map heading and close caption save through the real page route") && ok;
    editor.close();
    MenuEditorWindow reopened; reopened.resize(1200,800); reopened.show();
    if (!reopened.setAssetsBasePath(pack) || !reopened.selectPage("mapthumbnail") || !select(reopened,"heading")) return false;
    ok = check(reopened.findChild<QLineEdit*>("textEdit")->text() == QString::fromUtf8("江湖地图"), "saved map heading survives destruction and reopening") && ok;
    ok = check(reopened.findChild<QSpinBox*>("leftSpin")->value() == 39 && reopened.findChild<QSpinBox*>("topSpin")->value() == 25
        && reopened.findChild<QSpinBox*>("widthSpin")->value() == 506 && reopened.findChild<QSpinBox*>("heightSpin")->value() == 34
        && reopened.findChild<QSpinBox*>("labelFontSpin")->value() == 26,
        "saved heading retains dragged position, resized dimensions and later font size after reopening") && ok;
    if (!select(reopened,"closeButton")) return false;
    ok = check(reopened.findChild<QLineEdit*>("textEdit")->text() == QString::fromUtf8("关闭地图"), "saved TextButton caption survives destruction and reopening") && ok;
    reopened.findChild<QLineEdit*>("textEdit")->clear();
    if (!select(reopened,"hint")) return false;
    ok = check(reopened.findChild<QLineEdit*>("textEdit")->text() == QString::fromUtf8("选择地图位置"), "saved map hint survives destruction and reopening") && ok;
    if (!select(reopened,"heading")) return false;
    reopened.findChild<QLineEdit*>("textEdit")->clear();
    ok = check(reopened.saveCurrentPage(), "static heading and caption can both be cleared") && ok;
    reopened.close();
    MenuEditorWindow cleared;
    if (!cleared.setAssetsBasePath(pack) || !cleared.selectPage("mapthumbnail") || !select(cleared,"heading")) return false;
    ok = check(cleared.findChild<QLineEdit*>("textEdit")->text().isEmpty(), "cleared heading does not reappear from stale serialized text") && ok;
    if (!select(cleared,"closeButton")) return false;
    ok = check(cleared.findChild<QLineEdit*>("textEdit")->text().isEmpty(), "cleared TextButton caption does not reappear from stale serialized text") && ok;
    cleared.close(); return ok;
}
}

bool testMenuUsability()
{
    QTemporaryDir temporary;
    const QString root = temporary.path(), pack = root + "/pack";
    bool ok = put(root + "/resources.ini", "[Collection]\nCommonPath=common\n")
        && put(pack + "/game_profile.ini", "[Game]\nId=MENU_USABILITY\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")
        && put(pack + "/ini/ui/dialog/dialog.menu.ini", "[menu]\nwindow=ini/ui/dialog/window.ini\n[component1]\nname=label\ntype=TalkLabel\nfile=ini/ui/dialog/label.ini\n")
        && put(pack + "/ini/ui/dialog/window.ini", "[Init]\nWidth=800\nHeight=200\nAlign=alBottomCenter\nFitToWindow=1\nWindowMargin=64\nWindowVerticalMargin=188\nAlignY=-82\n")
        && put(pack + "/ini/ui/dialog/label.ini", "[Init]\nLeft=20\nTop=16\nWidth=740\nHeight=160\nFont=18\nLineCount=3\nCharactersPerLine=19\nLineHeight=24\n")
        && put(pack + "/ini/ui/choose/choose.menu.ini", "[menu]\nwindow=ini/ui/choose/window.ini\n[component1]\nname=messageLabel\ntype=Label\nfile=ini/ui/choose/message.ini\n[component2]\nname=selectA\ntype=ChooseTextButton\nfile=ini/ui/choose/a.ini\n[component3]\nname=selectB\ntype=ChooseTextButton\nfile=ini/ui/choose/b.ini\n")
        && put(pack + "/ini/ui/choose/window.ini", "[Init]\nWidth=600\nHeight=320\nAlign=alCenter\n")
        && put(pack + "/ini/ui/choose/message.ini", "[Init]\nLeft=20\nTop=12\nWidth=560\nHeight=36\nFont=18\n")
        && put(pack + "/ini/ui/choose/a.ini", "[Init]\nLeft=20\nTop=60\nWidth=560\nHeight=32\nFont=18\n")
        && put(pack + "/ini/ui/choose/b.ini", "[Init]\nLeft=20\nTop=100\nWidth=560\nHeight=32\nFont=18\n");
    if (!ok) return false;
    if (!put(pack + "/ini/ui/dialog/dialog.menu.ini", "[menu]\nwindow=ini/ui/dialog/window.ini\n[component1]\nname=label\ntype=TalkLabel\nfile=ini/ui/dialog/label.ini\n[component2]\nname=head1\ntype=ImageContainer\nfile=ini/ui/dialog/head1.ini\n[component3]\nname=head2\ntype=ImageContainer\nfile=ini/ui/dialog/head2.ini\n")
        || !put(pack + "/ini/ui/dialog/head1.ini", "[Init]\nLeft=16\nTop=20\nWidth=64\nHeight=96\n")
        || !put(pack + "/ini/ui/dialog/head2.ini", "[Init]\nLeft=720\nTop=20\nWidth=64\nHeight=96\n")) return false;
    QDir().mkpath(root + "/common");
    MenuEditorWindow editor;
    editor.resize(1200, 800);
    if (!editor.setAssetsBasePath(pack) || !editor.selectPage("dialog")) return false;
    if (!editor.readOnlyReason().isEmpty()) std::cerr << editor.readOnlyReason().toStdString() << '\n';
    ok = check(editor.readOnlyReason().isEmpty(), "the keyboard fixture uses a valid editable runtime page") && ok;
    editor.show();
    settle();
    auto* canvas = editor.findChild<MenuPreviewCanvas*>();
    ok = check(canvas->menuRect.size() == QSize(800, 200) && canvas->getScaleFactor() >= 0.5,
        "first show fits the unscaled design at a readable scale") && ok;
    if (!select(editor, "label")) return false;
    auto* font = editor.findChild<QSpinBox*>("labelFontSpin");
    font->setFocus();
    font->selectAll();
    auto* input = font->findChild<QLineEdit*>();
    key(input, Qt::Key_2, "2");
    ok = check(font->hasFocus() || input->hasFocus(), "typing the first digit preserves keyboard focus") && ok;
    key(input, Qt::Key_4, "4");
    ok = check(input->text().contains("24"), "the second digit is accepted without a mouse click") && ok;
    key(input, Qt::Key_Return);
    ok = check(font->value() == 24, "font size commits the whole number") && ok;
    auto* tree = editor.findChild<QTreeWidget*>("componentTree");
    tree->setCurrentItem(tree->topLevelItem(0));
    settle();
    auto* fit = editor.findChild<DisplayPropertyEditor*>("runtime_fittowindow");
    ok = check(fit && fit->isVisible() && fit->isEnabled(), "FitToWindow has an editable labeled boolean control") && ok;
    auto* mode = editor.findChild<QComboBox*>("menuPreviewMode");
    editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(640);
    editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(480);
    mode->setCurrentIndex(1);
    settle();
    ok = check(canvas->worldBounds == QRect(0, 0, 640, 480) && canvas->menuRect.size() == QSize(576, 144)
        && canvas->gameInterfaceOrigin == QPoint(32, 254), "window preview shows the complete viewport and the runtime-shrunk anchored dialog") && ok;
    fit->findChild<QComboBox*>("booleanValue")->setCurrentIndex(2);
    settle();
    ok = check(canvas->menuRect.size() == QSize(800, 200) && canvas->gameInterfaceOrigin == QPoint(-80, 198),
        "turning off small-window fitting keeps design dimensions and anchors") && ok;
    editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(1537);
    editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(913);
    settle();
    ok = check(canvas->worldBounds.size() == QSize(1537, 913), "custom window dimensions are accepted without resolution-specific files") && ok;
    if (!editor.saveCurrentPage()) return false;
    mode->setCurrentIndex(0);
    if (!editor.selectPage("choose") || !select(editor, "selectA")) return false;
    auto* gap = editor.findChild<QSpinBox*>("choiceListSpacing");
    ok = check(gap->isVisible() && gap->value() == 8, "choice list exposes one gap instead of an independent second button position") && ok;
    gap->setValue(16);
    if (!editor.saveCurrentPage()) return false;
    mode->setCurrentIndex(1);
    auto* samples = editor.findChild<QPlainTextEdit*>("choicePreviewText");
    samples->setPlainText(QString::fromUtf8("继续旅行\n询问去向\n购买物品\n暂时离开\n返回"));
    settle();
    int choices = 0;
    for (const auto& component : canvas->components) if (component.name.startsWith("choice-")) ++choices;
    ok = check(choices == 5, "five sample options use the single common list layout") && ok;
    ok = check(!editor.currentProjectDocuments().first().dirty, "preview text, dimensions and state never dirty the saved document") && ok;
    mode->setCurrentIndex(0);
    if (!select(editor, "selectA")) return false;
    auto* color = editor.findChild<QLineEdit*>("normalColorEdit");
    auto* picker = color->parentWidget()->findChild<QPushButton*>();
    bool dialogOpened = false;
    QTimer::singleShot(0, [&]()
    {
        if (auto* dialog = qobject_cast<QColorDialog*>(QApplication::activeModalWidget()))
        {
            dialogOpened = true;
            dialog->reject();
        }
    });
    if (picker) picker->click();
    ok = check(picker && picker->isEnabled() && dialogOpened, "the actual color picker opens from an enabled property control") && ok;
    editor.close();
    return titleWindowPreview() && staticTextControls() && ok;
}
