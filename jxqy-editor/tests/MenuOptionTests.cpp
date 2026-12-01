#include "../ui/DisplayPropertyEditor.h"
#include "../ui/MenuEditorWindow.h"
#include "../ui/MenuPreviewCanvas.h"
#include "../core/DurableFileTransaction.h"
#include "../core/INIFileEditor.h"
#include <QAction>
#include <QApplication>
#include <QImage>
#include <QFileInfo>
#include <QCheckBox>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <iostream>

namespace
{
QByteArray bytes(const QString& path)
{
    QFile file(path); if (!file.open(QIODevice::ReadOnly)) return {}; return file.readAll();
}

bool write(const QString& path, const QByteArray& content)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

QMap<QString, QByteArray> files(const QString& root)
{
    QMap<QString, QByteArray> result;
    QDirIterator iterator(root, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) { const QString path = iterator.next(); result[QDir(root).relativeFilePath(path)] = bytes(path); }
    return result;
}

bool check(bool condition, const QString& message)
{
    if (!condition) std::cerr << "FAIL U2-A: " << message.toStdString() << std::endl;
    return condition;
}

bool checkLegacyCheatLayout(const QString& pack, bool themed, bool fullColumn)
{
    const QString prefix = themed ? "ini/ui/qingyu/option/" : "ini/ui/option/";
    QByteArray definition = "[menu]\nname=option\nwindow=" + prefix.toUtf8() + "window.ini\n";
    bool ok = write(pack + "/" + prefix + "window.ini", "[Init]\nWidth=500\nHeight=400\nAlign=alCenter\n");
    const QStringList names = fullColumn
        ? QStringList{"cheatModeButton", "invincibilityButton", "restoreResourcesButton", "increaseMagicLevelButton",
            "increasePlayerLevelButton", "addMoneyButton", "cheatPanelBackButton"}
        : QStringList{"restoreResourcesButton"};
    for (int row = 0; row < names.size(); ++row)
    {
        const QString file = prefix + "legacy-" + names[row] + ".ini";
        definition += "[component" + QByteArray::number(row + 1) + "]\nname=" + names[row].toUtf8()
            + "\ntype=FlatTextButton\nfile=" + file.toUtf8() + "\nOptionLayout=explicit\n";
        ok = write(pack + "/" + file, "[Init]\nLeft=60\nTop=" + QByteArray::number(fullColumn ? 106 + row * 36 : 178)
            + "\nWidth=380\nHeight=32\nFont=16\nText=Legacy action\nBackgroundColor=0xFF102030\n") && ok;
    }
    ok = write(pack + "/" + prefix + "option.menu.ini", definition) && ok;
    const auto before = files(pack);
    MenuEditorWindow editor;
    if (!check(editor.setAssetsBasePath(pack), "open old custom cheat page")) return false;
    auto* themes = editor.findChild<QComboBox*>("menuThemeCombo");
    auto* pages = editor.findChild<QComboBox*>("menuPageCombo");
    themes->setCurrentIndex(themes->findData(themed ? "qingyu" : "original"));
    pages->setCurrentIndex(pages->findData("option"));
    editor.findChild<QComboBox*>("optionEditView")->setCurrentIndex(2);
    auto* tree = editor.findChild<QTreeWidget*>("componentTree");
    const auto rectangle = [&](const QString& name)
    {
        for (int row = 0; row < tree->topLevelItemCount(); ++row)
        {
            if (tree->topLevelItem(row)->text(1) != name) continue;
            tree->setCurrentItem(tree->topLevelItem(row));
            QApplication::processEvents();
            return QRect(editor.findChild<QSpinBox*>("leftSpin")->value(), editor.findChild<QSpinBox*>("topSpin")->value(),
                editor.findChild<QSpinBox*>("widthSpin")->value(), editor.findChild<QSpinBox*>("heightSpin")->value());
        }
        return QRect();
    };
    QList<QRect> rectangles;
    for (const QString& name : QStringList{"cheatModeButton", "invincibilityButton", "runWithoutThewCostButton", "restoreResourcesButton",
        "increaseMagicLevelButton", "increasePlayerLevelButton", "addMoneyButton", "cheatPanelBackButton"})
    {
        const QRect current = rectangle(name);
        ok = check(current.isValid() && current.height() >= 24, "legacy preview keeps readable button rows") && ok;
        for (const QRect& previous : rectangles)
            ok = check(!current.intersects(previous), "legacy preview does not overlap the inserted run switch") && ok;
        rectangles.append(current);
    }
    const QRect restore = rectangle("restoreResourcesButton");
    ok = check(restore.x() == 60 && restore.width() == 380, "compaction retains saved horizontal geometry") && ok;
    ok = check(fullColumn ? restore.height() == 27 : restore.y() == 178 && restore.height() == 32,
        "preview uses the same compact column or preserved anchor as runtime") && ok;
    ok = check(!editor.currentProjectDocuments().first().dirty && editor.saveCurrentPage() && files(pack) == before,
        "preview compaction and no-op Save do not rewrite existing resource coordinates") && ok;
    return ok;
}

bool editPage(const QString& pack, bool themed, bool fixture, QJsonArray& records)
{
    bool ok = true;
    QString entry;
    int stableCount = -1;
    for (int round = 0; round < 6; ++round)
    {
        MenuEditorWindow editor;
        if (!check(editor.setAssetsBasePath(pack), "select current package")) return false;
        auto* pages = editor.findChild<QComboBox*>("menuPageCombo");
        auto* themes = editor.findChild<QComboBox*>("menuThemeCombo");
        themes->setCurrentIndex(themes->findData(themed ? "qingyu" : "original"));
        pages->setCurrentIndex(pages->findData("option"));
        if (!check(editor.currentPage() == "option" && editor.readOnlyReason().isEmpty(), "fixed Option page resolves an editable actual entry: " + editor.readOnlyReason())) return false;
        auto* tree = editor.findChild<QTreeWidget*>("componentTree");
        auto select = [&](const QString& name)
        {
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->text(1) == name) { tree->setCurrentItem(tree->topLevelItem(i)); return true; }
            return false;
        };
        auto dirty = [&]() { return editor.currentProjectDocuments().first().dirty; };
        auto* views = editor.findChild<QComboBox*>("optionEditView");
        auto* controller = editor.findChild<QCheckBox*>("optionControllerPreview");
        auto* undo = editor.findChild<QAction*>("menuEditorUndoAction");
        auto* redo = editor.findChild<QAction*>("menuEditorRedoAction");
        auto* left = editor.findChild<QSpinBox*>("leftSpin");
        const auto before = files(pack);
        const QString readSource = editor.pageSourcePath();
        ok = check(!dirty() && views && controller && !undo->isEnabled(), "opening runtime defaults is clean") && ok;
        for (int i = 0; i < views->count(); ++i) views->setCurrentIndex(i);
        controller->setChecked(false); controller->setChecked(true);
        ok = check(!dirty() && !undo->isEnabled() && editor.saveCurrentPage() && files(pack) == before,
            "preview states and no-op Save create no resources or history") && ok;
        views->setCurrentIndex(1);
        ok = check(select("runWithoutThewCostButton"), "run stamina switch is presented in every cheat option page") && ok;
        ok = check(!editor.findChild<QLineEdit*>("textEdit")->isEnabled(), "run stamina label follows runtime state") && ok;
        views->setCurrentIndex(0);
        ok = check(select("experienceMultiplierButton"), "fixed multiplier is presented") && ok;
        ok = check(!editor.findChild<QLineEdit*>("textEdit")->isEnabled(), "dynamic multiplier text is read-only") && ok;

        const int rows = tree->topLevelItemCount();
        editor.findChild<QLineEdit*>("nameEdit")->setText("invalid-name");
        for (const char* slot : {"onAddComponent","onRemoveComponent","onDefinitionPropertyChanged"})
            QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
        ok = check(!dirty() && tree->topLevelItemCount()==rows && tree->currentItem()->text(1)=="experienceMultiplierButton",
            "fixed identity and structural slots are protected before mutation") && ok;
        select("experienceMultiplierButton");
        const int previous = left->value();
        left->setValue(previous + 1);
        ok = check(dirty() && undo->isEnabled(), "real geometry edit is one operation") && ok;
        undo->trigger(); select("experienceMultiplierButton");
        ok = check(!dirty() && left->value() == previous, "Undo restores virtual or prior configured state") && ok;
        redo->trigger(); select("experienceMultiplierButton");
        ok = check(dirty() && left->value() == previous + 1, "Redo restores geometry and ownership") && ok;
        if (round == 0)
        {
            select("cheatSettingsButton"); left->setValue(left->value() + 3);
            views->setCurrentIndex(2);
            select("cheatPanelTitle"); left->setValue(left->value() + 2);
            auto* font = editor.findChild<QSpinBox*>("labelFontSpin"); font->setValue(19);
            editor.findChild<QLineEdit*>("labelColorEdit")->setText("0xFF285447");
            select("restoreResourcesButton");
            auto* background = editor.findChild<DisplayPropertyEditor*>("runtime_backgroundcolor");
            ok = check(background && background->isEnabled(), "normal action style is editable") && ok;
            if (background) background->setText("0xFF102030");
            select("cheatPanelBackground");
            auto* image = editor.findChild<QLineEdit*>("imageEdit");
            ok = check(image && image->isEnabled(), "background uses the existing image field") && ok;
            if (image) image->setText("asf/ui/qingyu/panel.png");
            editor.findChild<QCheckBox*>("stretchCheck")->setChecked(true);
            editor.findChild<DisplayPropertyEditor*>("runtime_nineslice")->setText("128");
            editor.findChild<DisplayPropertyEditor*>("runtime_nineslicewidth")->setText("24");
            if (fixture)
            {
                QTimer closer;
                bool handled = false;
                QObject::connect(&closer, &QTimer::timeout, [&]()
                {
                    for (auto* widget : QApplication::topLevelWidgets())
                        if (auto* box = qobject_cast<QMessageBox*>(widget)) { handled = true; box->accept(); }
                });
                closer.start(10);
                DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint, int) { return DurableFileTransaction::FaultAction::Fail; });
                const bool saved = editor.saveCurrentPage();
                DurableFileTransaction::setFaultInjectorForTests({}); closer.stop();
                ok = check(!saved && handled && dirty() && files(pack) == before && editor.pageSourcePath() == readSource,
                    "failed transaction keeps edits and true source without partial files") && ok;
            }
        }
        select("experienceMultiplierButton");
        const QString reference = tree->currentItem()->text(2);
        auto* selected = tree->currentItem();
        entry = editor.pageTargetPath();
        ok = check(editor.saveCurrentPage() && !dirty() && tree->currentItem() == selected
            && editor.pageSourcePath() == entry && QFileInfo::exists(pack + "/" + reference),
            "save commits only local component files and refreshes sources without reloading") && ok;
        const auto after = files(pack);
        int count = 0;
        for (auto it = after.cbegin(); it != after.cend(); ++it) count += it.key().endsWith(".ini");
        if (round == 0) stableCount = count;
        else ok = check(count == stableCount, "six reopen/edit/save rounds reuse exclusive files") && ok;
        const QByteArray menu = bytes(entry);
        ok = check(menu.contains("optionlayout=explicit") && !menu.contains("runtime-default/touchControlsButton.ini")
            && !menu.contains("runtime-default/addMoneyButton.ini"), "only edited defaults become continuous real component references") && ok;
        records.append(QJsonObject{{"pack",pack},{"theme",themed},{"round",round},{"read",readSource},{"entry",entry},
            {"multiplier",reference},{"left",previous+1},{"iniFiles",count}});
        undo->trigger(); ok = check(dirty(), "post-save Undo retains writeback semantics") && ok;
        redo->trigger(); ok = check(!dirty(), "post-save Redo returns to clean save point") && ok;
    }
    MenuEditorWindow reopened; reopened.setAssetsBasePath(pack);
    auto* theme = reopened.findChild<QComboBox*>("menuThemeCombo"); theme->setCurrentIndex(theme->findData(themed ? "qingyu" : "original"));
    auto* pages = reopened.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData("option"));
    ok = check(reopened.pageSourcePath() == entry && reopened.readOnlyReason().isEmpty(), "fresh page selection selects the generated effective entry") && ok;
    return ok;
}

bool checkMoreSettingsPreview()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) return false;
    const QString pack = temporary.path() + "/MORE";
    write(temporary.path() + "/resources.ini", "[Collection]\nCommonPath=common\n");
    QDir().mkpath(temporary.path() + "/common");
    const QString source = QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).absoluteFilePath("../../assets/common");
    bool ok = write(pack + "/game_profile.ini", "[Game]\nId=JXQY2\nName=More settings\nVersion=1.0.0\nType=0\n[UI]\nProfile=JXQY2\nPreferLocal=1\n");
    for (const QString& folder : {QString("ini/ui/moresettings"), QString("ini/ui/qingyu/moresettings")})
    {
        QDirIterator iterator(source + "/" + folder, QDir::Files);
        int copied = 0;
        while (iterator.hasNext())
        {
            const QString file = iterator.next();
            ok = write(pack + "/" + folder + "/" + QFileInfo(file).fileName(), bytes(file)) && ok;
            ++copied;
        }
        ok = check(copied >= 7, "more settings fixtures use actual shared menu declarations") && ok;
    }
    for (const QString& image : {QString("panel.png"), QString("button-trim.png"), QString("heading.png")})
        ok = write(pack + "/asf/ui/qingyu/" + image, bytes(source + "/asf/ui/qingyu/" + image)) && ok;
    write(pack + "/ini/ui/qingyu/theme.ini", "[Theme]\nName=Qingyu\nVersion=1\n");
    write(pack + "/ini/ui/option/window.ini", "[Init]\nWidth=500\nHeight=320\nAlign=alCenter\n");
    write(pack + "/ini/ui/option/option.menu.ini", "[menu]\nname=Option\nwindow=ini/ui/option/window.ini\n"
        "[component1]\ntype=FlatTextButton\nname=moreSettingsButton\nfile=ini/ui/moresettings/button.ini\n"
        "[component2]\ntype=FlatTextButton\nname=rtnBtn\nfile=ini/ui/moresettings/button.ini\n");
    const auto before = files(pack);
    MenuEditorWindow editor;
    if (!check(editor.setAssetsBasePath(pack), "open additional settings fixture")) return false;
    auto* pages = editor.findChild<QComboBox*>("menuPageCombo");
    auto* themes = editor.findChild<QComboBox*>("menuThemeCombo");
    auto* views = editor.findChild<QComboBox*>("optionEditView");
    themes->setCurrentIndex(themes->findData("original"));
    pages->setCurrentIndex(pages->findData("option"));
    auto* entryTree = editor.findChild<QTreeWidget*>("componentTree");
    bool entryFound = false, legacyFound = false;
    for (int index = 0; index < entryTree->topLevelItemCount(); ++index)
    {
        entryFound |= entryTree->topLevelItem(index)->text(1) == "moreSettingsButton";
        legacyFound |= entryTree->topLevelItem(index)->text(1) == "cheatSettingsButton";
    }
    ok = check(editor.readOnlyReason().isEmpty() && entryFound && !legacyFound,
        "original entry stays editable without adding legacy footer controls: " + editor.readOnlyReason()) && ok;
    pages->setCurrentIndex(pages->findData("moresettings"));
    ok = check(editor.currentPage() == "moresettings" && editor.readOnlyReason().isEmpty()
        && views->count() >= 3, "editor opens grouped full settings: page=" + editor.currentPage()
            + "; reason=" + editor.readOnlyReason() + "; source=" + editor.pageSourcePath()
            + "; views=" + QString::number(views->count())) && ok;
    for (int page = 0; page < 3; ++page)
    {
        const int index = views->findData(QPoint(page, 0));
        ok = check(index >= 0, "editor exposes each full settings category") && ok;
        views->setCurrentIndex(index);
        QApplication::processEvents();
    }
    auto* tree = editor.findChild<QTreeWidget*>("componentTree");
    bool found = false;
    for (int index = 0; index < tree->topLevelItemCount(); ++index)
        if (tree->topLevelItem(index)->text(1) == "pointMoveCaption")
        {
            tree->setCurrentItem(tree->topLevelItem(index));
            found = true;
        }
    ok = check(found && !editor.findChild<QSpinBox*>("leftSpin")->isEnabled()
        && !editor.findChild<QSpinBox*>("widthSpin")->isEnabled(), "automatic row geometry is read-only in the editor") && ok;
    themes->setCurrentIndex(themes->findData("qingyu"));
    pages->setCurrentIndex(pages->findData("option"));
    ok = check(editor.pageSourcePath().contains("/qingyu/moresettings/")
        && editor.readOnlyReason().isEmpty(), "Qingyu option role resolves directly to full settings: "
            + editor.pageSourcePath() + "; " + editor.readOnlyReason()) && ok;
    ok = check(!editor.currentProjectDocuments().first().dirty && files(pack) == before,
        "preview categories and theme routing do not write resources") && ok;
    return ok;
}

}

bool testMenuOptionEditing()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) return false;
    const QString root = temporary.path();
    bool ok = checkMoreSettingsPreview();
    QJsonArray records;
    write(root + "/resources.ini", "[Collection]\nCommonPath=common\n");
    QDir().mkpath(root + "/common");
    const QByteArray window = "[Init]\nWidth=500\nHeight=520\nAlign=alCenter\nFitToWindow=true\nWindowMargin=64\nWindowVerticalMargin=64\n";
    for (const QString& family : {QString("JXQY2"),QString("YYCS"),QString("XJXQY")})
    {
        const QString base = root + "/" + family;
        const QString local = root + "/MOD-" + family;
        write(base + "/game_profile.ini", ("[Game]\nId="+family+"\nName=Base\n[UI]\nProfile="+family+"\nPreferLocal=true\n").toUtf8());
        write(local + "/game_profile.ini", ("[Game]\nId=MOD_"+family+"\nName=Local\n[Resource]\nDependencyId="+family+"\n[UI]\nBaseId="+family+"\nProfile="+family+"\nPreferLocal=true\n").toUtf8());
        for (const QString& prefix : {QString("ini/ui/option/"),QString("ini/ui/qingyu/option/")})
        {
            QByteArray menu = "; preserved header\n[menu]\nname=option\nvisible=true\nwindow="+prefix.toUtf8()+"window.ini\nOpaque=preserved\n";
            if (prefix.contains("qingyu") || family == "YYCS")
                menu += "[component1]\ntype=FlatTextButton\nname=cheatSettingsButton\nfile="+prefix.toUtf8()+"shared.ini\n; shared legacy rectangle\nUnknown=keep\n";
            write(base + "/" + prefix + "option.menu.ini", menu);
            write(base + "/" + prefix + "window.ini", window);
            write(base + "/" + prefix + "shared.ini", "; keep component comment\n[Init]\nLeft=253\nTop=338\nWidth=213\nHeight=36\nFont=18\nText=Legacy\nUnknown=untouched\n");
            write(base + "/" + prefix + "another.menu.ini", "[menu]\nname=other\n[component1]\ntype=FlatTextButton\nname=shared\nfile="+prefix.toUtf8()+"shared.ini\n");
        }
        write(base + "/ini/ui/qingyu/theme.ini", "[Theme]\nName=Qingyu\n");
        QImage image(12,12,QImage::Format_ARGB32); image.fill(QColor(11,88,33));
        QDir().mkpath(base + "/asf/ui/qingyu"); image.save(base + "/asf/ui/qingyu/panel.png");
        const auto original = files(base);
        if (family == "YYCS")
        {
            const QString cheatFirst = root + "/CHEAT-FIRST";
            write(cheatFirst+"/game_profile.ini", "[Game]\nId=CHEAT_FIRST\n[Resource]\nDependencyId=YYCS\n[UI]\nBaseId=YYCS\nProfile=YYCS\nPreferLocal=1\n");
            MenuEditorWindow editor; editor.setAssetsBasePath(cheatFirst);
            auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("option"));
            auto* tree=editor.findChild<QTreeWidget*>("componentTree");
            for (int i=0;i<tree->topLevelItemCount();++i)
                if (tree->topLevelItem(i)->text(1)=="cheatSettingsButton") tree->setCurrentItem(tree->topLevelItem(i));
            auto* width=editor.findChild<QSpinBox*>("widthSpin");const int expected=width->value()+7;width->setValue(expected);
            ok = check(editor.saveCurrentPage(),"editing only the legacy cheat entry saves its independent multiplier counterpart") && ok;
            INIFileEditor menu; menu.loadFromString(bytes(editor.pageTargetPath()).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
            QString cheat,experience;QString marker;
            for (int i=1;!menu.get("component"+std::to_string(i),"type").empty();++i)
            {
                const auto section="component"+std::to_string(i);const auto name=menu.get(section,"name");
                if (name=="cheatSettingsButton") {cheat=QString::fromStdString(menu.get(section,"file"));marker=QString::fromStdString(menu.get(section,"optionlayout"));}
                if (name=="experienceMultiplierButton") experience=QString::fromStdString(menu.get(section,"file"));
            }
            INIFileEditor cheatIni,experienceIni;
            cheatIni.loadFromString(bytes(cheatFirst+"/"+cheat).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
            experienceIni.loadFromString(bytes(cheatFirst+"/"+experience).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
            ok = check(!cheat.isEmpty() && !experience.isEmpty() && cheat!=experience && marker=="resource-footer"
                && QString::fromStdString(cheatIni.get("Init","Width")).toInt()==expected
                && QString::fromStdString(experienceIni.get("Init","Width")).toInt()==103,
                "legacy final halves keep independent references, exact widths and interpretation markers") && ok;
        }

        ok = editPage(local, false, true, records) && ok;
        ok = editPage(local, true, true, records) && ok;
        for (const bool fullColumn : { false, true })
        for (const bool themed : { false, true })
        {
            const QString legacy = root + "/LEGACY-" + family + (fullColumn ? "-column" : "-anchor") + (themed ? "-qingyu" : "-original");
            ok = write(legacy + "/game_profile.ini", ("[Game]\nId=LEGACY_" + family
                + (fullColumn ? "_COLUMN" : "_ANCHOR") + (themed ? "_QINGYU" : "_ORIGINAL")
                + "\n[Resource]\nDependencyId=" + family + "\n[UI]\nBaseId=" + family + "\nProfile=" + family + "\nPreferLocal=1\n").toUtf8()) && ok;
            ok = checkLegacyCheatLayout(legacy, themed, fullColumn) && ok;
        }
        ok = check(files(base) == original, "shared and inherited resources retain exact bytes") && ok;
    }
    const QString input = qEnvironmentVariable("JXQY_TEST_OPTION_COLLECTION");
    const QString output = qEnvironmentVariable("JXQY_TEST_OPTION_OUTPUT");
    if (!input.isEmpty() && !output.isEmpty())
    {
        if (!check(!QFileInfo::exists(output), "production export uses a new isolated directory")) return false;
        const auto source = files(input);
        QJsonArray sources;
        for (const QString& folder : QDir(input).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            const auto context = MenuPageContext::resolve(input+"/"+folder);
            const QString id = QString::fromStdString(context.manifest.id);
            if (!context.valid || id.contains("TEST") || id.contains("MG")) continue;
            for (const QString& theme : {QString("original"),QString("qingyu")})
            {
                const QString entry = context.resource("option",theme);
                const QString path = context.readable(entry);
                INIFileEditor definition; definition.loadFromString(bytes(path).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
                QJsonArray components;
                for (int i=1;;++i)
                {
                    const std::string section="component"+std::to_string(i);
                    if (definition.get(section,"type").empty()) break;
                    const QString file=QString::fromStdString(definition.get(section,"file"));
                    components.append(QJsonObject{{"name",QString::fromStdString(definition.get(section,"name"))},
                        {"reference",file},{"source",context.readable(file)}});
                }
                const QString window=QString::fromStdString(definition.get("menu","window"));
                sources.append(QJsonObject{{"id",id},{"pack",context.activeRoot},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                    {"uiBase",QString::fromStdString(context.manifest.uiBaseId)},{"preferLocal",context.manifest.preferLocalUi},
                    {"theme",theme},{"effectiveQingyu",context.qingyu(theme)},{"entry",entry},{"source",path},
                    {"target",context.activeRoot+"/"+entry},{"window",window},{"windowSource",context.readable(window)},
                    {"uiRoots",QJsonArray::fromStringList(context.readRoots)},{"components",components}});
            }
        }
        ok = check(sources.size()==30,"three bases and twelve published MODs have per-file Option sources") && ok;
        for (auto it = source.cbegin(); it != source.cend(); ++it) ok = write(output+"/"+it.key(),it.value()) && ok;
        write(output+"/option-source-inventory.json",QJsonDocument(sources).toJson());
        for (const QString& family : {QString("jxqy2"),QString("yycs"),QString("xjxqy")})
            for (bool theme : {false,true}) ok = editPage(output+"/"+family,theme,false,records) && ok;
        ok = check(files(input) == source, "production input and earlier evidence remain untouched") && ok;
        write(output+"/option-edit-records.json", QJsonDocument(records).toJson());
    }
    return ok;
}
