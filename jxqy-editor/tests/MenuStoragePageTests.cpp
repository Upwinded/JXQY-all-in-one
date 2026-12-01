#include "../ui/DisplayPropertyEditor.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/DurableFileTransaction.h"
#include "../core/EditorAssetPath.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QPainter>
#include <QFontDatabase>
#include <QScopeGuard>
#include <iostream>

namespace
{
QByteArray read(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
bool write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).path()); QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
QMap<QString, QByteArray> files(const QString& root)
{
    QMap<QString, QByteArray> result; QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { const QString path = it.next(); result[QDir(root).relativeFilePath(path)] = read(path); }
    return result;
}
bool check(bool value, const QString& message)
{
    if (!value) std::cerr << "FAIL U3-A3: " << message.toStdString() << std::endl;
    return value;
}
QTreeWidgetItem* select(MenuEditorWindow& editor, const QString& name)
{
    auto* tree = editor.findChild<QTreeWidget*>("componentTree");
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->text(1) == name) { tree->setCurrentItem(tree->topLevelItem(i)); return tree->currentItem(); }
    return nullptr;
}
bool open(MenuEditorWindow& editor, const QString& pack, const QString& page, bool themed)
{
    if (!editor.setAssetsBasePath(pack)) return false;
    auto* themes = editor.findChild<QComboBox*>("menuThemeCombo"); themes->setCurrentIndex(themes->findData(themed ? "qingyu" : "original"));
    auto* pages = editor.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData(page));
    return check(editor.currentPage() == page && editor.readOnlyReason().isEmpty(), pack + " / " + page + " / " + editor.readOnlyReason());
}
bool dirty(MenuEditorWindow& editor) { return editor.currentProjectDocuments().first().dirty; }

int editLabel(MenuEditorWindow& editor, const QString& value)
{
    auto* property = editor.findChild<ComponentPropertyEditor*>();
    editor.findChild<QListWidget*>("listBoxItemsList")->setCurrentRow(0);
    int warnings = 0; QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [property, value, &warnings]()
    {
        auto* modal = QApplication::activeModalWidget();
        if (auto* input = qobject_cast<QInputDialog*>(modal); input && input->parentWidget() == property)
        { input->setTextValue(value); input->accept(); }
        else if (auto* warning = qobject_cast<QMessageBox*>(modal); warning && warning->parentWidget() == property)
        { ++warnings; warning->accept(); }
    });
    timer.start(5); QMetaObject::invokeMethod(property, "onListBoxEditItem", Qt::DirectConnection);
    return warnings;
}

bool labelSafety(const QString& pack)
{
    for (const QString invalid : {QString::fromUtf8("旅途 ; 支线"), QString::fromUtf8(" 旅途"), QString::fromUtf8("旅途 "), QString::fromUtf8("旅途\t;支线")})
    {
        MenuEditorWindow editor; if (!open(editor, pack, "saveload", false)) return false;
        select(editor, "listBox"); auto* property = editor.findChild<ComponentPropertyEditor*>();
        const auto original = property->getListBoxItems(); const auto disk = files(pack);
        auto* width = editor.findChild<QSpinBox*>("widthSpin"); const int before = width->value(); width->setValue(before + 1);
        if (!check(editLabel(editor, invalid) == 1 && property->getListBoxItems() == original && dirty(editor) && files(pack) == disk,
            "lossy UI label is rejected while prior legal edits and bytes remain")) return false;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger(); select(editor, "listBox");
        if (!check(!dirty(editor) && width->value() == before, "rejected label adds no Undo step")) return false;
    }
    const QStringList invalidValues = {QString::fromUtf8("旅途 ; 支线"), " leading", "trailing ", "line\nbreak", "line\rbreak", QString("null") + QChar(0) + "byte"};
    for (const QString& invalid : invalidValues)
    {
        MenuEditorWindow editor; if (!open(editor, pack, "saveload", false)) return false;
        select(editor, "listBox"); auto* property = editor.findChild<ComponentPropertyEditor*>();
        const auto old = property->getListBoxItems(); const auto disk = files(pack);
        auto* width = editor.findChild<QSpinBox*>("widthSpin"); width->setValue(width->value() + 1);
        auto bypass = old; bypass[0] = invalid; property->setListBoxItems(bypass);
        QMetaObject::invokeMethod(property, "propertiesChanged", Qt::DirectConnection);
        if (!check(!editor.saveCurrentPage() && dirty(editor) && files(pack) == disk && property->getListBoxItems() == bypass,
            "save boundary rejects bypassed lossy labels before preparing files")) return false;
        auto* undo = editor.findChild<QAction*>("menuEditorUndoAction"); auto* redo = editor.findChild<QAction*>("menuEditorRedoAction");
        undo->trigger(); select(editor, "listBox");
        if (!check(property->getListBoxItems() == old && dirty(editor), "failed label save preserves Undo and the prior layout edit")) return false;
        redo->trigger(); select(editor, "listBox"); if (!check(property->getListBoxItems() == bypass, "failed label save preserves Redo")) return false;
        undo->trigger(); if (!check(editor.saveCurrentPage() && !dirty(editor), "legal edit saves after undoing invalid label")) return false;
    }
    for (const QString value : {QString::fromUtf8("旅途;支线"), QString(), QString::fromUtf8("正常中文"), QString::fromUtf8("旅途一")})
    {
        { MenuEditorWindow editor; if (!open(editor, pack, "saveload", false)) return false;
          select(editor, "listBox"); if (!check(editLabel(editor, value) == 0 && editor.saveCurrentPage(), "representable or empty label saves")) return false; }
        MenuEditorWindow reopened; if (!open(reopened, pack, "saveload", false)) return false; select(reopened, "listBox");
        if (!check(reopened.findChild<ComponentPropertyEditor*>()->getListBoxItems().first() == value, "accepted label survives destruction and reopen exactly")) return false;
    }
    return true;
}

bool listPreview()
{
    MenuPreviewCanvas canvas; canvas.setMenuRect(QRect(0, 0, 400, 300));
    PreviewComponent list; list.type = "ListBox"; list.rect = QRect(30, 30, 250, 140);
    list.listBoxItems = {"selected", "ordinary"}; list.fontSize = 20; list.fitItems = true;
    list.selectedIndex = 0; list.selColor = 0xFFE02030; list.color = 0xFF2050D0;
    canvas.setComponents({list}); canvas.resize(canvas.sizeHint().expandedTo(QSize(400, 300))); canvas.ensurePolished();
    QImage image(canvas.size(), QImage::Format_ARGB32); image.fill(Qt::black); canvas.render(&image);
    QRect selectedBounds; int selectedPixels = 0, ordinaryPixels = 0;
    for (int y = 0; y < image.height(); ++y) for (int x = 0; x < image.width(); ++x)
    {
        const auto color = image.pixelColor(x, y);
        if (color.red() > 160 && color.green() < 80 && color.blue() < 100)
        { ++selectedPixels; selectedBounds = selectedBounds.united(QRect(x, y, 1, 1)); }
        if (color.blue() > 150 && color.red() < 90 && color.green() < 130) ++ordinaryPixels;
    }
    return check(selectedPixels > 20 && ordinaryPixels > 20 && selectedBounds.width() < list.rect.width() - 40
        && selectedBounds.height() <= list.fontSize + 8, "ListBox preview draws selected glyph color, not a row fill, with explicit font");
}

QJsonObject origin(const MenuPageContext& context, const QString& reference)
{
    const QString path = context.readable(reference); QString provider;
    for (const auto& root : context.allReadRoots())
        if (!path.isEmpty() && EditorAssetPath::isLexicallyInside(root, path))
        { provider = context.providers.value(EditorAssetPath::logicalComparisonKey(root)); break; }
    return {{"reference", reference}, {"path", path}, {"provider", provider}};
}

bool inventory(const QString& collection, const QStringList& folders, QJsonArray& records)
{
    for (const QString& folder : folders)
    {
        const auto context = MenuPageContext::resolve(collection + "/" + folder);
        if (!context.valid) continue;
        for (const QString page : {QString("saveload"), QString("buysell")}) for (bool themed : {false, true})
            for (bool atTitle : {false, true})
            {
                if (atTitle && page != "saveload") continue;
                const QString theme = themed ? "qingyu" : "original", entry = context.resource(page, theme, atTitle);
                INIFileEditor menu;
                if (!check(menu.loadFromString(read(context.source(page, theme, atTitle)).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve), "published storage page resolves: " + folder + " / " + page)) return false;
                QJsonArray components;
                for (int index = 1;; ++index)
                {
                    const std::string section = "component" + std::to_string(index);
                    if (menu.get(section, "type").empty()) break;
                    const QString name = QString::fromStdString(menu.get(section, "name"));
                    const QString reference = QString::fromStdString(menu.get(section, "file"));
                    QJsonObject component = origin(context, reference); component["name"] = name;
                    if (menu.get(section, "type") == "Scrollbar")
                    {
                        INIFileEditor ini; ini.loadFromString(read(context.readable(reference)).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
                        const QString child = QString::fromStdString(ini.get("Init", "SlideBtn"));
                        if (!child.isEmpty()) component["slideBtn"] = origin(context, QDir::cleanPath(QFileInfo(QString(reference).replace('\\', '/')).path() + "/" + QString(child).replace('\\', '/')));
                    }
                    components.append(component);
                }
                records.append(QJsonObject{{"id", QString::fromStdString(context.manifest.id)}, {"profile", QString::fromStdString(context.manifest.uiProfile)},
                    {"theme", theme}, {"atTitle", atTitle}, {"page", page}, {"entry", origin(context, entry)},
                    {"window", origin(context, QString::fromStdString(menu.get("menu", "window")))}, {"components", components},
                    {"preferLocal", context.manifest.preferLocalUi}, {"writeTarget", context.activeRoot + "/" + entry},
                    {"uiRoots", QJsonArray::fromStringList(context.readRoots)}, {"contentRoots", QJsonArray::fromStringList(context.contentRoots)}});
            }
    }
    return true;
}

bool edit(const QString& pack, const QString& page, bool themed, QJsonArray& records, QByteArray& runtime, int rounds = 6)
{
    int count = -1, expected = 0;
    QString lastReference;
    const QString targetName = page == "saveload" ? "listBox" : "item1";
    for (int round = 0; round < rounds; ++round)
    {
        MenuEditorWindow editor;
        if (!open(editor, pack, page, themed)) return false;
        auto* preview = editor.findChild<QComboBox*>("toolTipPreviewState");
        const auto beforePreview = files(pack);
        auto* undo = editor.findChild<QAction*>("menuEditorUndoAction");
        auto* redo = editor.findChild<QAction*>("menuEditorRedoAction");
        const bool hadUndo = undo->isEnabled();
        for (int index = 0; index < preview->count(); ++index) preview->setCurrentIndex(index);
        if (!check(!dirty(editor) && files(pack) == beforePreview && undo->isEnabled() == hadUndo, "storage preview is transient")) return false;
        preview->setCurrentIndex(0);
        auto* component = select(editor, targetName);
        if (!check(component, "bound editable storage component")) return false;
        auto* left = editor.findChild<QSpinBox*>("leftSpin"); const int original = left->value();
        if (!check(left->isEnabled(), "storage geometry enabled")) return false;
        left->setValue(original + 1); undo->trigger(); select(editor, targetName);
        if (!check(!dirty(editor) && left->value() == original, "storage Undo restores geometry and save point")) return false;
        redo->trigger(); select(editor, targetName); expected = original + 1;
        if (!check(dirty(editor) && left->value() == expected, "storage Redo restores edit")) return false;
        if (round == 0 && page == "saveload")
        {
            auto* property = editor.findChild<ComponentPropertyEditor*>();
            if (!check(!editor.findChild<QSpinBox*>("itemCountSpin")->isEnabled()
                && !editor.findChild<QPushButton*>("listBoxAddItemButton")->isEnabled()
                && editor.findChild<QPushButton*>("listBoxEditItemButton")->isEnabled(), "slot structure protected, label editing allowed")) return false;
            const auto old = property->getProperties();
            QMetaObject::invokeMethod(property, "onListBoxRemoveItem", Qt::DirectConnection);
            QMetaObject::invokeMethod(property, "onListBoxAddItem", Qt::DirectConnection);
            QMetaObject::invokeMethod(property, "onItemCountChanged", Qt::DirectConnection, Q_ARG(int, 2));
            if (!check(property->getProperties().items == old.items, "slot count cannot be changed through slots")) return false;
            editor.findChild<QSpinBox*>("listBoxFontSpin")->setValue(17);
            editor.findChild<QLineEdit*>("listBoxColorEdit")->setText("0xFF1E5082");
            editor.findChild<QLineEdit*>("listBoxSelColorEdit")->setText("0xFFC8283C");
            auto* fit = editor.findChild<DisplayPropertyEditor*>("runtime_fititems"); fit->setText("true");
            if (!check(!editor.findChild<QSpinBox*>("itemHeightSpin")->isEnabled(), "FitItems derives row height")) return false;
            fit->setText("false");
            if (!check(editor.findChild<QSpinBox*>("itemHeightSpin")->isEnabled(), "explicit row height enabled without FitItems")) return false;
            editor.findChild<QSpinBox*>("itemHeightSpin")->setValue(25);
            fit->setText("true");
            editor.findChild<QListWidget*>("listBoxItemsList")->setCurrentRow(0);
            QTimer::singleShot(0, []()
            {
                if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget()))
                { dialog->setTextValue(QString::fromUtf8("旅途一")); dialog->accept(); }
            });
            QMetaObject::invokeMethod(property, "onListBoxEditItem", Qt::DirectConnection);
            preview->setCurrentIndex(1);
            auto* canvas = editor.findChild<MenuPreviewCanvas*>(); canvas->ensurePolished();
            QImage previewImage(canvas->size(), QImage::Format_ARGB32); previewImage.fill(Qt::black); canvas->render(&previewImage);
            int redPixels = 0;
            for (int y = 0; y < previewImage.height(); ++y) for (int x = 0; x < previewImage.width(); ++x)
                redPixels += previewImage.pixelColor(x, y) == QColor(200, 40, 60);
            if (!check(redPixels > 20 && dirty(editor), "edited selection color is visible before saving and preview does not clear dirty")) return false;
            preview->setCurrentIndex(0);
            select(editor, "snap");
            if (!check(!editor.findChild<QLineEdit*>("imageEdit")->isEnabled(), "dynamic save screenshot image protected")) return false;
            editor.findChild<QSpinBox*>("widthSpin")->setValue(editor.findChild<QSpinBox*>("widthSpin")->value() + 2);
            select(editor, targetName);
        }
        if (round == 0 && page == "buysell")
        {
            if (!check(!editor.findChild<QLineEdit*>("imageEdit")->isEnabled(), "runtime merchandise image protected")) return false;
            editor.findChild<QSpinBox*>("itemFontSpin")->setValue(19);
            editor.findChild<QLineEdit*>("itemColorEdit")->setText("0xFF123456");
            if (themed)
                for (const QString name : {QString("money"), QString("hint")})
                {
                    if (!check(select(editor, name), "real Qingyu shop label exists: " + name)) return false;
                    auto* position = editor.findChild<QSpinBox*>("leftSpin"); auto* font = editor.findChild<QSpinBox*>("labelFontSpin");
                    if (!check(position->isEnabled() && font->isEnabled()
                        && !editor.findChild<QLineEdit*>("bindEdit")->isEnabled() && !editor.findChild<QLineEdit*>("formatEdit")->isEnabled()
                        && editor.findChild<QLineEdit*>("textEdit")->isEnabled() == (name == "hint"), "shop display editable; money text, binding and format protected")) return false;
                    const int old = position->value(); position->setValue(old + 2); undo->trigger(); select(editor, name);
                    if (!check(position->value() == old, "shop label Undo")) return false;
                    redo->trigger(); select(editor, name); if (!check(position->value() == old + 2, "shop label Redo")) return false;
                    font->setValue(name == "money" ? 17 : 13);
                    editor.findChild<QLineEdit*>("labelColorEdit")->setText(name == "money" ? "0xFF1D9B6F" : "0xFF785A28");
                    if (name == "hint") editor.findChild<QLineEdit*>("textEdit")->setText(QString::fromUtf8("选择货品后交易（调整）"));
                }
            select(editor, targetName);
            if (themed)
            {
                const auto disk = files(pack);
                auto* canvas = editor.findChild<MenuPreviewCanvas*>(); canvas->ensurePolished();
                const auto moneyPixels = [&]()
                {
                    QImage image(canvas->size(), QImage::Format_ARGB32); image.fill(Qt::black); canvas->render(&image);
                    int count = 0;
                    for (int y = 0; y < image.height(); ++y) for (int x = 0; x < image.width(); ++x)
                        count += image.pixelColor(x, y) == QColor(29, 155, 111);
                    return count;
                };
                const int layoutPixels = moneyPixels(); preview->setCurrentIndex(1);
                if (!check(moneyPixels() > layoutPixels + 20 && files(pack) == disk && dirty(editor), "real money binding has a transient formatted preview")) return false;
                preview->setCurrentIndex(0); undo->trigger(); select(editor, "hint");
                if (!check(editor.findChild<QLineEdit*>("textEdit")->text() == QString::fromUtf8("选择货品后交易"), "preview adds no history after static hint edit")) return false;
                redo->trigger(); select(editor, targetName);
            }
            auto* scrollbar = select(editor, "scrollbar");
            if (!check(scrollbar && scrollbar->childCount() == 1 && !editor.findChild<QSpinBox*>("lineSizeSpin")->isEnabled(), "shop scroll mapping protected and relative thumb present")) return false;
            editor.findChild<QSpinBox*>("leftSpin")->setValue(editor.findChild<QSpinBox*>("leftSpin")->value() + 1);
            editor.findChild<QTreeWidget*>("componentTree")->setCurrentItem(scrollbar->child(0));
            auto* size = editor.findChild<QSpinBox*>("widthSpin");
            if (!size->isEnabled()) size = editor.findChild<QSpinBox*>("heightSpin");
            if (!check(size->isEnabled(), "effective shop thumb size editable")) return false;
            size->setValue(size->value() + 1);
            select(editor, targetName);
        }
        if (round == 0)
        {
            if (!check(select(editor, page == "saveload" ? "saveBtn" : "closeBtn"), "storage action control remains editable")) return false;
            auto* top = editor.findChild<QSpinBox*>("topSpin");
            if (!check(top->isEnabled(), "storage action geometry is enabled")) return false;
            top->setValue(top->value() + 1);
            select(editor, targetName);
        }
        const int components = editor.findChild<QTreeWidget*>("componentTree")->topLevelItemCount();
        QMetaObject::invokeMethod(&editor, "onRemoveComponent", Qt::DirectConnection);
        if (!check(editor.findChild<QTreeWidget*>("componentTree")->topLevelItemCount() == components, "fixed storage controls cannot be removed")) return false;
        if (round == 0)
        {
            const auto beforeFailure = files(pack);
            QTimer timer; QObject::connect(&timer, &QTimer::timeout, [&editor]()
            { if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->parentWidget() == &editor) box->accept(); }); timer.start(10);
            DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint, int) { return DurableFileTransaction::FaultAction::Fail; });
            const bool saved = editor.saveCurrentPage(); DurableFileTransaction::setFaultInjectorForTests({}); timer.stop();
            if (!check(!saved && dirty(editor) && files(pack) == beforeFailure, "failed storage transaction preserves edits and all bytes")) return false;
        }
        const auto* selection = editor.findChild<QTreeWidget*>("componentTree")->currentItem();
        if (!check(editor.saveCurrentPage() && !dirty(editor)
            && editor.findChild<QTreeWidget*>("componentTree")->currentItem() == selection, "storage save updates sources without reload or selection loss")) return false;
        undo->trigger(); if (!check(dirty(editor), "storage Undo across saved state")) return false;
        redo->trigger(); if (!check(!dirty(editor), "storage Redo restores saved state")) return false;
        component = select(editor, targetName); lastReference = QString(component->text(2)).replace('\\', '/');
        const auto context = MenuPageContext::resolve(pack);
        INIFileEditor ini; ini.loadFromString(read(context.readable(lastReference)).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
        if (!check(ini.getInteger("Init", "Left") == expected, "saved storage geometry matches the edited rectangle")) return false;
        if (page == "saveload" && !check(ini.getInteger("Init", "Font") == 17 && ini.get("Items", "1") == u8"旅途一"
            && ini.getColor("Init", "Color") == 0xFF1E5082 && ini.getColor("Init", "SelColor") == 0xFFC8283C, "font, colors and original-key slot label survive save")) return false;
        if (page == "buysell" && !check(ini.getInteger("Init", "Font") == 19
            && ini.getColor("Init", "Color") == 0xFF123456, "shop quantity style survives save")) return false;
        if (page == "buysell" && themed)
        {
            for (const QString name : {QString("money"), QString("hint")})
            {
                auto* label = select(editor, name); INIFileEditor saved;
                saved.loadFromString(read(context.readable(label->text(2))).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
                if (!check(saved.getInteger("Init", "Font") == (name == "money" ? 17 : 13)
                    && saved.get("Init", "Text") == (name == "money" ? "" : u8"选择货品后交易（调整）"), "real label style persists without writing sample money")) return false;
            }
            select(editor, targetName);
        }
        const auto currentFiles = files(pack); int currentCount = 0;
        for (const auto& path : currentFiles.keys()) currentCount += path.endsWith(".ini", Qt::CaseInsensitive);
        if (!check(count < 0 || currentCount == count, "reopen-edit-save file set remains stable")) return false;
        count = currentCount;
        records.append(QJsonObject{{"pack", pack}, {"page", page}, {"qingyu", themed}, {"round", round + 1}, {"iniCount", count}, {"reference", lastReference}, {"left", expected}});
        if (round + 1 == rounds)
        {
            const auto* tree = editor.findChild<QTreeWidget*>("componentTree");
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
            {
                const auto* row = tree->topLevelItem(i); const QString name = i == 0 ? "window" : row->text(1);
                const QString reference = QString(row->text(2)).replace('\\', '/');
                runtime += (pack + "\t" + page + "\t" + QString::number(themed) + "\t" + name + "\t" + reference + "\t" + context.readable(reference) + "\n").toUtf8();
                if (name == "scrollbar")
                {
                    INIFileEditor scroll; scroll.loadFromString(read(context.readable(reference)).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
                    const QString child = QDir::cleanPath(QFileInfo(reference).path() + "/" + QString::fromStdString(scroll.get("Init", "SlideBtn")));
                    runtime += (pack + "\t" + page + "\t" + QString::number(themed) + "\tscrollbar/slideBtn\t" + child + "\t" + context.readable(child) + "\n").toUtf8();
                }
            }
            const QString artifacts = qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
            if (!artifacts.isEmpty())
            {
                editor.resize(1280, 900); editor.ensurePolished(); QImage image(editor.size(), QImage::Format_ARGB32); image.fill(Qt::transparent); editor.render(&image);
                write(artifacts + "/.keep", {});
                if (!check(image.save(artifacts + "/storage-" + QFileInfo(pack).fileName() + "-" + page + "-" + QString::number(themed) + ".png"), "storage offscreen render")) return false;
            }
        }
    }
    MenuEditorWindow reopened;
    if (!open(reopened, pack, page, themed)) return false;
    auto* row = select(reopened, targetName);
    return check(row && QString(row->text(2)).replace('\\', '/') == lastReference && reopened.findChild<QSpinBox*>("leftSpin")->value() == expected, "storage destruction/reopen matches saved layout");
}
}

bool testMenuStoragePages()
{
    const QFont oldFont = QApplication::font();
    const QString fontPath = qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");
    const int fontId = fontPath.isEmpty() ? -1 : QFontDatabase::addApplicationFont(fontPath);
    const auto restoreFont = qScopeGuard([&]() { QApplication::setFont(oldFont); if (fontId >= 0) QFontDatabase::removeApplicationFont(fontId); });
    if (!fontPath.isEmpty() && !check(fontId >= 0, "load the explicit offscreen CJK font")) return false;
    if (fontId >= 0) { QFont font = oldFont; font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first()); QApplication::setFont(font); }
    if (!listPreview()) return false;
    QTemporaryDir temporary;
    if (!check(temporary.isValid(), "isolated storage collection")) return false;
    const QString root = temporary.path(), base = root + "/base", local = root + "/local";
    bool ok = write(root + "/resources.ini", "[Collection]\nCommonPath=common\n"); QDir().mkpath(root + "/common");
    ok = write(base + "/game_profile.ini", "[Game]\nId=JXQY2\n[UI]\nProfile=JXQY2\n") && ok;
    ok = write(local + "/game_profile.ini", "[Game]\nId=STORAGE_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n") && ok;
    for (const QString page : {QString("saveload"), QString("buysell")})
    {
        const QString directory = "ini/ui/" + page + "/";
        const QList<QPair<QString, QString>> controls = page == "saveload"
            ? QList<QPair<QString, QString>>{{"saveBtn", "FlatTextButton"}, {"loadBtn", "FlatTextButton"}, {"exitBtn", "FlatTextButton"}, {"snap", "ImageContainer"}, {"listBox", "ListBox"}}
            : QList<QPair<QString, QString>>{{"closeBtn", "FlatTextButton"}, {"scrollbar", "Scrollbar"}, {"item1", "Item"}, {"item2", "Item"}, {"item3", "Item"}, {"item4", "Item"}};
        QByteArray menu = ("; author menu note\n[menu]\nname=" + page + "\nwindow=" + directory + "window.ini\n").toUtf8();
        ok = write(base + "/" + directory + "window.ini", "[Init]\nWidth=380\nHeight=330\nAlign=alCenter\n") && ok;
        int index = 0;
        for (const auto& control : controls)
        {
            menu += ("[component" + QString::number(++index) + "]\nname=" + control.first + "\ntype=" + control.second + "\nfile=" + directory + control.first + ".ini\n").toUtf8();
            QByteArray ini = "[Init]\nLeft=30\nTop=30\nWidth=100\nHeight=40\n";
            if (control.second == "ListBox") ini += "Height=210\nItemCount=7\nItemHeight=30\nColor=255,255,255\n[Items] ; slot section\n; keep slot comments\n1=旧标签\n01=keep leading zero\n+1=keep signed key\n2=\n4=旧值\n4=第四格\n99=unused legacy label\nAuthor=keep\n";
            if (control.second == "Scrollbar") ini += "Width=12\nHeight=100\nStyle=1\nLineSize=2\nPageSize=4\nSlideBegin=0\nSlideEnd=90\nSlideBtn=knobs/slider.ini\n";
            ini += QString::fromUtf8("\n; 原作者说明\n[Author]\n未知=保留\n").toUtf8();
            ok = write(base + "/" + directory + control.first + ".ini", ini) && ok;
        }
        ok = write(base + "/" + directory + page + ".menu.ini", menu) && ok;
        if (page == "buysell") ok = write(base + "/" + directory + "knobs/slider.ini", "[Init]\nLeft=0\nTop=0\nWidth=12\nHeight=20\nFlat=1\n") && ok;
    }
    const auto unchanged = files(base); QJsonArray records; QByteArray runtime;
    ok = edit(local, "saveload", false, records, runtime) && ok;
    ok = edit(local, "buysell", false, records, runtime) && ok;
    ok = check(files(base) == unchanged, "all shared dependency files unchanged") && ok;
    const QString labels = root + "/labels";
    ok = write(labels + "/game_profile.ini", "[Game]\nId=STORAGE_LABELS\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n") && ok;
    ok = labelSafety(labels) && ok;
    {
        MenuEditorWindow editor;
        if (!open(editor, local, "saveload", false)) return false;
        const auto* row = select(editor, "listBox"); const auto context = MenuPageContext::resolve(local);
        const auto bytes = read(context.readable(row->text(2))).replace("\r\n", "\n");
        ok = check(bytes.contains("; keep slot comments") && bytes.contains("[Items] ; slot section") && bytes.contains(QString::fromUtf8("4=旧值").toUtf8())
            && bytes.contains("01=keep leading zero") && bytes.contains("+1=keep signed key")
            && bytes.contains("2=\n") && bytes.contains("99=unused legacy label")
            && bytes.contains("Author=keep") && bytes.contains(QString::fromUtf8("未知=保留").toUtf8()), "empty labels, unused fields, Chinese and comments remain attached to their keys") && ok;
    }
    {
        const QString themedEntry = root + "/common/ini/ui/qingyu/saveload/saveload.menu.ini";
        ok = write(themedEntry, read(base + "/ini/ui/saveload/saveload.menu.ini")) && ok;
        const auto context = MenuPageContext::resolve(local);
        ok = check(context.source("saveload", "qingyu", true) == themedEntry
            && context.source("saveload", "qingyu", false) != themedEntry, "title candidate works without the in-game Qingyu theme prerequisites") && ok;
        MenuEditorWindow editor; if (!open(editor, local, "saveload", true)) return false;
        auto* scene = editor.findChild<QComboBox*>("saveLoadContextCombo"); scene->setCurrentIndex(1);
        ok = check(editor.pageSourcePath() == themedEntry && !dirty(editor), "production scene selector loads title source without writing a setting") && ok;
        if (!check(editor.readOnlyReason().isEmpty(), "title candidate edit permission: " + editor.readOnlyReason())) return false;
        select(editor, "listBox"); editor.findChild<QSpinBox*>("leftSpin")->setValue(70);
        if (!check(dirty(editor), "title candidate edit is dirty before switching")) return false;
        QTimer::singleShot(0, []() { if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) dialog->button(QMessageBox::Cancel)->click(); });
        scene->setCurrentIndex(0);
        ok = check(scene->currentIndex() == 1 && editor.pageSourcePath() == themedEntry && dirty(editor), "cancel context switch preserves selection and edits: scene=" + QString::number(scene->currentIndex())
            + " dirty=" + QString::number(dirty(editor)) + " source=" + editor.pageSourcePath()) && ok;
    }
    {
        MenuEditorWindow editor; if (!open(editor, local, "buysell", false)) return false;
        auto* scroll = select(editor, "scrollbar"); const QString parent = QString(scroll->text(2)).replace('\\', '/');
        INIFileEditor ini; ini.loadFromString(read(local + "/" + parent).toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
        const QString child = QDir::cleanPath(QFileInfo(parent).path() + "/" + QString::fromStdString(ini.get("Init", "SlideBtn")));
        const auto sharedBytes = read(local + "/" + child);
        write(local + "/ini/ui/other/shared.menu.ini", ("[menu]\nname=other\n[component1]\nname=shared\ntype=DragButton\nfile=" + child + "\n").toUtf8());
        editor.findChild<QTreeWidget*>("componentTree")->setCurrentItem(scroll->child(0));
        auto* height = editor.findChild<QSpinBox*>("heightSpin"); height->setValue(height->value() + 1);
        ok = check(editor.saveCurrentPage() && read(local + "/" + child) == sharedBytes, "new external reference protects the shared local thumb") && ok;
    }
    {
        const QString masked = root + "/masked";
        write(masked + "/game_profile.ini", "[Game]\nId=STORAGE_MASKED\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=0\n");
        MenuEditorWindow editor; editor.setAssetsBasePath(masked);
        auto* pages = editor.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData("saveload"));
        ok = check(editor.currentPage() == "saveload" && !editor.readOnlyReason().isEmpty()
            && !editor.findChild<QAction*>("menuEditorSaveAction")->isEnabled(), "dependency-priority storage target cannot claim a shadowed local save will take effect") && ok;
    }
    {
        const QString optional = root + "/optional";
        write(optional + "/game_profile.ini", "[Game]\nId=STORAGE_OPTIONAL\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
        write(optional + "/ini/ui/saveload/saveload.menu.ini", "[menu]\nname=loadOnly\nwindow=ini/ui/saveload/window.ini\n[component1]\nname=listBox\ntype=ListBox\nfile=ini/ui/saveload/listBox.ini\n[component2]\nname=loadBtn\ntype=FlatTextButton\nfile=ini/ui/saveload/loadBtn.ini\n");
        MenuEditorWindow editor;
        ok = open(editor, optional, "saveload", false) && ok;
        ok = check(editor.findChild<QTreeWidget*>("componentTree")->topLevelItemCount() == 3, "runtime-optional actions and screenshot are not synthesized or required") && ok;
    }
    const QString input = qEnvironmentVariable("JXQY_TEST_STORAGE_COLLECTION"), output = qEnvironmentVariable("JXQY_TEST_STORAGE_OUTPUT");
    if (!input.isEmpty() && !output.isEmpty())
    {
        if (!check(!QFileInfo::exists(output), "new physical storage output")) return false;
        const auto frozen = files(input);
        for (auto it = frozen.cbegin(); it != frozen.cend(); ++it) ok = write(output + "/" + it.key(), it.value()) && ok;
        records = {}; runtime.clear();
        QJsonArray sources;
        const QString sourceCollection = qEnvironmentVariable("JXQY_TEST_STORAGE_SOURCE_COLLECTION", input);
        ok = inventory(sourceCollection, QDir(input).entryList(QDir::Dirs | QDir::NoDotAndDotDot), sources) && ok;
        ok = check(sources.size() == 90, "fifteen published games have both storage pages and both save-load contexts recorded") && ok;
        write(output + "/storage-source-inventory.json", QJsonDocument(sources).toJson());
        for (const QString family : {QString("jxqy2"), QString("yycs"), QString("xjxqy")})
            for (bool themed : {false, true}) for (const QString page : {QString("saveload"), QString("buysell")})
                ok = edit(output + "/" + family, page, themed, records, runtime) && ok;
        ok = check(files(input) == frozen, "frozen source collection unchanged") && ok;
        write(output + "/storage-runtime.tsv", runtime);
        write(output + "/storage-edit-records.json", QJsonDocument(records).toJson());
    }
    return ok;
}
