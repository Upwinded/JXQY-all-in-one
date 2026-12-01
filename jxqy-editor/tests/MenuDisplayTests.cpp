#include "../ui/DisplayPropertyEditor.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/DurableFileTransaction.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <QAction>
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QRawFont>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QScopeGuard>
#include <iostream>

namespace
{
QByteArray bytes(const QString& path)
{
    QFile file(path);return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).path());QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}
QMap<QString, QByteArray> files(const QString& root)
{
    QMap<QString, QByteArray> result;QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { const QString path=it.next();result[QDir(root).relativeFilePath(path)]=bytes(path); }
    return result;
}
bool check(bool value, const QString& message)
{
    if (!value) std::cerr << "FAIL U3-A1: " << message.toStdString() << std::endl;
    return value;
}
bool select(QTreeWidget* tree, const QString& name)
{
    for (int i=0;i<tree->topLevelItemCount();++i)
        if (tree->topLevelItem(i)->text(1)==name) { tree->setCurrentItem(tree->topLevelItem(i));return true; }
    return false;
}
QString provider(const MenuPageContext& context, const QString& path)
{
    if (path.isEmpty()) return {};
    for (const auto& root:context.allReadRoots())
        if (EditorAssetPath::isLexicallyInside(root,path)) return context.providers.value(EditorAssetPath::logicalComparisonKey(root));
    return {};
}
bool testNineSliceCompatibility()
{
    QTemporaryDir temporary;
    if (!check(temporary.isValid(), "isolated nine-slice compatibility fixture")) return false;
    const QString base = temporary.path() + "/base", local = temporary.path() + "/local";
    bool ok = write(temporary.path() + "/resources.ini", "[Collection]\nCommonPath=common\n")
        && QDir().mkpath(temporary.path() + "/common")
        && write(base + "/game_profile.ini", "[Game]\nId=JXQY2\n[UI]\nProfile=JXQY2\n")
        && write(local + "/game_profile.ini", "[Game]\nId=NINE_SLICE_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
    const QString directory = "ini/ui/magic/";
    ok = write(base + "/" + directory + "magic.menu.ini",
        "[menu]\nname=MagicMenu\nwindow=ini/ui/magic/window.ini\n[component1]\nname=item1\ntype=Item\nfile=ini/ui/magic/item1.ini\n[component2]\nname=scrollbar\ntype=Scrollbar\nfile=ini/ui/magic/scrollbar.ini\n[component3]\nname=title\ntype=ImageContainer\nfile=ini/ui/magic/title.ini\n") && ok;
    const QByteArray fields = "[Init]\r\nLeft=8\r\nTop=12\r\nWidth=240\r\nHeight=320\r\n";
    const QByteArray metadata = QString::fromUtf8("; 九宫格作者备注保持原字节\r\nNineSliceAuthorNote=preserve-this-metadata\r\nNineSliceWidthNote=保留备注\r\n").toUtf8();
    for (const QString name : {QString("window"), QString("title"), QString("item1"), QString("scrollbar")})
        ok = write(base + "/" + directory + name + ".ini", fields) && ok;
    if (!check(ok, "write nine-slice fixture")) return false;
    QJsonArray cases;
    const QString artifacts = qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
    const auto archive = qScopeGuard([&]()
    {
        if (artifacts.isEmpty()) return;
        write(artifacts + "/nine-slice/cases.json", QJsonDocument(cases).toJson());
        const auto snapshot = files(temporary.path());
        for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it)
            write(artifacts + "/nine-slice/fixture/" + it.key(), it.value());
    });
    for (const QString name : {QString("window"), QString("title")})
    {
        for (const QByteArray key : {QByteArray("NineSlice"), QByteArray("NineSliceWidth")})
        {
            for (const QByteArray value : {QByteArray("0"), QByteArray("4"), QByteArray("-1"), QByteArray("not-a-number")})
            {
                if (!check(write(base + "/" + directory + name + ".ini", fields + key + "=" + value + "\n"), "write known nine-slice case")) return false;
                MenuEditorWindow editor;
                const bool opened = editor.setAssetsBasePath(local) && editor.selectPage("magic");
                const bool expected = value == "0" || value == "4";
                cases.append(QJsonObject{{"owner", name}, {"key", QString::fromLatin1(key)}, {"value", QString::fromLatin1(value)},
                    {"opened", opened}, {"restriction", editor.readOnlyReason()}});
                ok = check(opened && editor.readOnlyReason().isEmpty() == expected,
                    "known nine-slice numeric boundary: " + name + " / " + key + "=" + value) && ok;
            }
        }
        ok = write(base + "/" + directory + name + ".ini", fields) && ok;
    }
    for (const QString name : {QString("window"), QString("title")})
        ok = write(base + "/" + directory + name + ".ini", fields + metadata + "NineSlice=0\r\nNineSliceWidth=6\r\n") && ok;
    const auto original = files(base);
    {
        MenuEditorWindow editor;
        const bool opened = editor.setAssetsBasePath(local) && editor.selectPage("magic");
        cases.append(QJsonObject{{"unknownPrefixMetadata", true}, {"opened", opened}, {"restriction", editor.readOnlyReason()}});
        if (!check(opened && editor.readOnlyReason().isEmpty(), "unknown nine-slice prefix fields must not make the page read-only: " + editor.readOnlyReason())) return false;
        auto* tree = editor.findChild<QTreeWidget*>("componentTree");
        tree->setCurrentItem(tree->topLevelItem(0));
        auto* width = editor.findChild<QSpinBox*>("menuWindowWidthSpin");
        if (!check(width->isEnabled(), "window display geometry editable with unknown metadata")) return false;
        width->setValue(241);
        if (!check(select(tree, "title"), "select image with unknown metadata")) return false;
        auto* left = editor.findChild<QSpinBox*>("leftSpin");
        if (!check(left->isEnabled(), "image display geometry editable with unknown metadata")) return false;
        left->setValue(9);
        if (!check(editor.saveCurrentPage() && !editor.currentProjectDocuments().first().dirty, "save inherited window and image with unknown metadata")) return false;
    }
    MenuEditorWindow reopened;
    ok = check(reopened.setAssetsBasePath(local) && reopened.selectPage("magic") && reopened.readOnlyReason().isEmpty(), "reopen saved page with unknown prefix fields") && ok;
    auto* tree = reopened.findChild<QTreeWidget*>("componentTree");
    for (const QString name : {QString("MagicMenu"), QString("title")})
    {
        if (!check(select(tree, name), "reopen unknown-metadata owner " + name)) return false;
        const QString reference = QString(tree->currentItem()->text(2)).replace('\\', '/');
        const QByteArray saved = bytes(local + "/" + reference);
        ok = check(saved.contains(metadata), "unknown fields and comment bytes preserved in local override " + name) && ok;
        INIFileEditor ini;
        ini.loadFromString(saved.toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
        ok = check(ini.getInteger("Init", name == "MagicMenu" ? "Width" : "Left") == (name == "MagicMenu" ? 241 : 9), "saved display geometry is independent of metadata") && ok;
        ok = check(ini.getInteger("Init", "NineSlice", -1) == 0 && ini.getInteger("Init", "NineSliceWidth", -1) == 6, "real nine-slice keys survive save and reopen") && ok;
    }
    return check(files(base) == original, "nine-slice inherited files remain byte-identical") && ok;
}
bool edit(const QString& pack, const QString& page, bool themed, QJsonArray& records, QByteArray& runtimeRows)
{
    const auto context=MenuPageContext::resolve(pack);
    if (!check(context.valid && !context.source(page,themed?"qingyu":"original").isEmpty(),
        "resolvable input "+pack+" / "+page+" / "+context.problem+" / "+context.readRoots.join(';'))) return false;
    bool ok=true;int stableCount=-1;QMap<QString, QString> lastReferences;QMap<QString,int> lastLeft;
    for (int round=0;round<6;++round)
    {
        MenuEditorWindow editor;if (!editor.setAssetsBasePath(pack)) return false;
        auto* theme=editor.findChild<QComboBox*>("menuThemeCombo");theme->setCurrentIndex(theme->findData(themed?"qingyu":"original"));
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
        const QString actualPage=context.menuPageForRole(page,themed?"qingyu":"original");
        if (!check(editor.currentPage()==actualPage && editor.readOnlyReason().isEmpty(),pack+" "+page+" "+editor.readOnlyReason())) return false;
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");auto* preview=editor.findChild<QComboBox*>("toolTipPreviewState");
        auto* undo=editor.findChild<QAction*>("menuEditorUndoAction");auto* redo=editor.findChild<QAction*>("menuEditorRedoAction");
        const auto dirty=[&](){return editor.currentProjectDocuments().first().dirty;};
        const auto before=files(pack);
        for (int state=0;state<preview->count();++state)
        {
            preview->setCurrentIndex(state);
            const QString artifacts=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
            if (round==0 && !artifacts.isEmpty() && pack.contains("products"))
            {
                editor.resize(1280,900);editor.ensurePolished();QImage image(editor.size(),QImage::Format_ARGB32);image.fill(Qt::transparent);editor.render(&image);
                ok=check(write(artifacts+"/.keep",{}),"create artifact directory") && ok;
                ok=check(image.save(artifacts+"/display-"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(themed)+"-"+QString::number(state)+".png"),"offscreen preview render") && ok;
            }
        }
        preview->setCurrentIndex(0);
        ok=check(!dirty() && !undo->isEnabled() && files(pack)==before,"all preview states are ephemeral") && ok;
        const QStringList candidates={"item1","magic","intro","name","memoText","detailName","detailText","detailBack","listCaption",
            "equipmentTab","attributesTab","magic01","magicScrollbar","showname00","labLevel","heading","title","headingFrame","scrollbar"};
        QStringList targets;
        for (const auto& name:candidates)
        {
            if (!select(tree,name)) continue;
            auto* left=editor.findChild<QSpinBox*>("leftSpin");
            if (!left->isEnabled()) continue;
            // Reopen all references each round; one repeat edit is enough to exercise reuse.
            if (round>0 && !targets.isEmpty()) continue;
            targets.append(name);const int original=left->value();
            left->setValue(original+1);
            ok=check(dirty() && undo->isEnabled(),"allowed geometry creates history") && ok;
            if (targets.size()==1)
            {
                undo->trigger();select(tree,name);ok=check(!dirty() && left->value()==original,"Undo restores original") && ok;
                redo->trigger();select(tree,name);ok=check(left->value()==original+1,"Redo restores allowed geometry") && ok;
            }
            if (name=="intro" || name=="name" || name=="detailName" || name=="memoText")
                ok=check(!editor.findChild<QLineEdit*>("textEdit")->isEnabled(),"dynamic content stays read-only") && ok;
            if (name=="intro")
                ok=check(!editor.findChild<DisplayPropertyEditor*>("runtime_autonextline")->isEnabled(),"forced practice wrapping stays read-only") && ok;
            if (name=="memoText" || name=="detailText")
            {
                auto* lineSize=editor.findChild<DisplayPropertyEditor*>("runtime_linesize");
                ok=check(lineSize->isEnabled(),"MemoText line spacing editable") && ok;
                lineSize->setText(QString::number(lineSize->text().isEmpty()?31:lineSize->text().toInt()+1));
            }
            if (name=="equipmentTab" || name=="attributesTab")
            {
                auto* text=editor.findChild<QLineEdit*>("textEdit");auto* font=editor.findChild<QSpinBox*>("labelFontSpin");
                ok=check(text->isEnabled() && font->isEnabled(),"CheckBox static text and real font editable") && ok;
                if (round==0) { text->setText(text->text()+QString::fromUtf8("·"));font->setValue(font->value()+1); }
            }
            if (round==0 && (name=="title" || name=="headingFrame"))
            {
                auto* border=editor.findChild<DisplayPropertyEditor*>("runtime_nineslice");
                if (border->isEnabled())
                {
                    editor.findChild<QCheckBox*>("stretchCheck")->setChecked(true);
                    border->setText("4");editor.findChild<DisplayPropertyEditor*>("runtime_nineslicewidth")->setText("6");
                }
            }
            lastLeft[name]=original+1;
        }
        if (!check(!targets.isEmpty(),"page has actual supported display components")) return false;
        if (round==0)
        {
            const int count=tree->topLevelItemCount();
            for (const char* slot:{"onAddComponent","onRemoveComponent","onDefinitionPropertyChanged"}) QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
            ok=check(tree->topLevelItemCount()==count,"structure cannot be bypassed through slots") && ok;
            QTimer timer;bool handled=false;
            QObject::connect(&timer,&QTimer::timeout,[&](){for (auto* widget:QApplication::topLevelWidgets()) if (auto* box=qobject_cast<QMessageBox*>(widget)) if (box->windowTitle()==MenuEditorWindow::tr("保存失败")) { handled=true;box->accept(); }});
            timer.start(10);DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint,int){return DurableFileTransaction::FaultAction::Fail;});
            const bool saved=editor.saveCurrentPage();DurableFileTransaction::setFaultInjectorForTests({});timer.stop();
            ok=check(!saved && handled && dirty() && files(pack)==before,"controlled save failure preserves edits and all bytes") && ok;
        }
        ok=check(editor.saveCurrentPage() && !dirty(),"production fixed-page save") && ok;
        const auto saved=files(pack);int count=0;for (auto it=saved.cbegin();it!=saved.cend();++it) count+=it.key().endsWith(".ini");
        if (round==0) stableCount=count;else ok=check(count==stableCount,"six reopen edits retain file count: "+page+" round="+QString::number(round)+" count="+QString::number(count)+" initial="+QString::number(stableCount)) && ok;
        for (const auto& name:targets)
        {
            select(tree,name);lastReferences[name]=QString(tree->currentItem()->text(2)).replace('\\','/');
            INIFileEditor ini;ini.loadFromString(bytes(pack+"/"+lastReferences[name]).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
            ok=check(ini.getInteger("Init","Left")==lastLeft[name],"saved geometry: "+pack+" "+page+" "+name+" expected="+QString::number(lastLeft[name])+" actual="+QString::number(ini.getInteger("Init","Left"))+" reference="+lastReferences[name]) && ok;
        }
        if (round==5) for (auto it=lastReferences.cbegin();it!=lastReferences.cend();++it)
            runtimeRows+=(QFileInfo(pack).fileName()+"\t"+(themed?"1":"0")+"\t"+page+"\t"+it.key()+"\t"+it.value()+"\n").toUtf8();
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",themed},{"round",round},{"entry",editor.pageSourcePath()},
            {"target",editor.pageTargetPath()},{"components",QJsonArray::fromStringList(targets)},{"iniCount",count}});
        if (pack.endsWith("/local"))
        {
            auto row=records.last().toObject();row["beforeFiles"]=QJsonArray::fromStringList(before.keys());row["afterFiles"]=QJsonArray::fromStringList(saved.keys());records[records.size()-1]=row;
        }
        ok=check(editor.saveCurrentPage() && files(pack)==saved,"no-op save changes nothing") && ok;
        undo->trigger();ok=check(dirty(),"Undo across save point") && ok;redo->trigger();ok=check(!dirty(),"Redo returns to save point") && ok;
    }
    MenuEditorWindow reopened;reopened.setAssetsBasePath(pack);
    auto* themes=reopened.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(themed?"qingyu":"original"));
    auto* pages=reopened.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
    auto* tree=reopened.findChild<QTreeWidget*>("componentTree");
    for (auto it=lastLeft.cbegin();it!=lastLeft.cend();++it)
    {
        const bool selected=select(tree,it.key());const QString reference=selected?QString(tree->currentItem()->text(2)).replace('\\','/'):QString();
        const int actualLeft=reopened.findChild<QSpinBox*>("leftSpin")->value();
        ok=check(selected && actualLeft==it.value() && reference==lastReferences[it.key()],
            "reopen "+pack+" "+page+" "+it.key()+" left="+QString::number(actualLeft)+" expected="+QString::number(it.value())+" reference="+reference+" expected="+lastReferences[it.key()]) && ok;
    }
    return ok;
}
}

bool testMenuDisplayEditing()
{
    const QFont previousFont=QApplication::font();
    const QString renderFont=qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");
    const int fontId=renderFont.isEmpty()?-1:QFontDatabase::addApplicationFont(renderFont);
    const auto restoreFont=qScopeGuard([&](){if (!renderFont.isEmpty()) QApplication::setFont(previousFont);if (fontId>=0) QFontDatabase::removeApplicationFont(fontId);});
    if (!renderFont.isEmpty())
    {
        const auto families=QFontDatabase::applicationFontFamilies(fontId);
        if (!check(fontId>=0 && !families.isEmpty(),"load explicit offscreen render font")) return false;
        QFont font=previousFont;font.setFamily(families.first());QApplication::setFont(font);
        if (!check(QRawFont::fromFont(font).supportsCharacter(0x4fee),"offscreen render font contains the Chinese sample glyph")) return false;
        std::cout<<"U3-A1 offscreen font: "<<families.first().toStdString()<<std::endl;
    }
    QTemporaryDir temporary;bool ok=check(temporary.isValid(),"isolated fixed-page fixture");QJsonArray records,sources;QByteArray runtimeRows;
    ok=testNineSliceCompatibility() && ok;
    const QString base=temporary.path()+"/base",local=temporary.path()+"/local";
    write(temporary.path()+"/resources.ini","[Collection]\nCommonPath=common\n");QDir().mkpath(temporary.path()+"/common");
    write(base+"/game_profile.ini","[Game]\nId=JXQY2\n[UI]\nProfile=JXQY2\n");
    write(local+"/game_profile.ini","[Game]\nId=DISPLAY_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
    const QMap<QString,QList<QPair<QString,QString>>> fixture={
        {"magic",{{"item1","Item"},{"scrollbar","Scrollbar"},{"title","ImageContainer"}}},
        {"xiulian",{{"magic","Item"},{"intro","Label"},{"name","Label"},{"title","ImageContainer"}}},
        {"memo",{{"memoText","MemoText"},{"scrollbar","Scrollbar"},{"heading","Label"}}}};
    for (auto page=fixture.cbegin();page!=fixture.cend();++page)
    {
        const QString directory="ini/ui/"+page.key();QByteArray menu=("; entry comment\n[menu]\nname="+page.key()+"\nwindow="+directory+"/window.ini\n").toUtf8();int index=0;
        write(base+"/"+directory+"/window.ini","[Init]\nWidth=240\nHeight=320\nAlign=alRightCenter\n");
        write(base+"/"+directory+"/knob.ini","[Init]\nWidth=12\nHeight=20\n");
        for (const auto& component:page.value())
        {
            menu+=("[component"+QString::number(++index)+"]\nname="+component.first+"\ntype="+component.second+"\nfile="+directory+"/"+component.first+".ini\n").toUtf8();
            write(base+"/"+directory+"/"+component.first+".ini","; component comment\n[Init]\nLeft=8\nTop=12\nWidth=80\nHeight=120\nFont=16\nText=static\nLineSize=30\nPageSize=4\nFitLines=true\nSlideBtn=knob.ini\nOpaque=preserved\n");
        }
        write(base+"/"+directory+"/"+page.key()+".menu.ini",menu);
    }
    write(base+"/ini/ui/equip/equip.menu.ini","[menu]\nname=EquipMenu\n[component1]\nname=labLife\ntype=Label\nfile=ini/ui/equip/life.ini\n");
    write(base+"/ini/ui/equip/life.ini","[Init]\nLeft=4\nTop=5\nWidth=100\nHeight=20\nFont=16\n");
    for (const QString controls:{QString("top"),QString("bottom")})
        write(base+"/ini/ui/"+controls+"/"+controls+".menu.ini","[menu]\n[component1]\nname=stateBtn\ntype=CheckBox\n");
    write(temporary.path()+"/common/ini/ui/qingyu/theme.ini","[Theme]\nName=Qingyu\n");
    write(temporary.path()+"/common/asf/ui/qingyu/panel.png","context marker; not artwork");
    QString jxView,xjView;
    for (const QString family:{QString("JXQY2"),QString("YYCS"),QString("XJXQY")})
    {
        const QString pack=temporary.path()+"/view-"+family;
        write(pack+"/game_profile.ini",("[Game]\nId=VIEW_"+family+"\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile="+family+"\nBaseId=JXQY2\nPreferLocal=1\n").toUtf8());
        if (family=="JXQY2") jxView=pack;if (family=="XJXQY") xjView=pack;
        MenuEditorWindow editor;editor.setAssetsBasePath(pack);auto* menus=editor.findChild<QComboBox*>("menuPageCombo");
        const bool integrated=family=="XJXQY";
        ok=check((menus->findData("state")<0)==integrated && (menus->findData("magic")<0)==integrated
            && (menus->findData("xiulian")<0)==integrated,"normal menu collection follows original family defaults") && ok;
        if (integrated) ok=check(menus->itemText(menus->findData("equip")).contains(MenuEditorWindow::tr("武功")),"integrated menu names every included role") && ok;
        auto* theme=editor.findChild<QComboBox*>("menuThemeCombo");theme->setCurrentIndex(theme->findData("qingyu"));
        ok=check(menus->findData("state")<0 && menus->findData("magic")>=0
            && (menus->findData("xiulian")<0)==integrated,"Qingyu separates magic without inventing a practice feature") && ok;
        ok=check(menus->findData("goods")>=0 && menus->itemText(menus->findData("goods")).contains(MenuEditorWindow::tr("配置缺失")),"expected missing page remains explicitly listed") && ok;
    }
    {
        MenuEditorWindow editor;editor.setAssetsBasePath(jxView);auto* menus=editor.findChild<QComboBox*>("menuPageCombo");menus->setCurrentIndex(menus->findData("magic"));
        select(editor.findChild<QTreeWidget*>("componentTree"),"item1");auto* left=editor.findChild<QSpinBox*>("leftSpin");left->setValue(left->value()+1);
        QTimer timer;bool handled=false;QObject::connect(&timer,&QTimer::timeout,[&](){for (auto* widget:QApplication::topLevelWidgets())
            if (auto* box=qobject_cast<QMessageBox*>(widget);box && box->windowTitle()==MenuEditorWindow::tr("保存更改")) {handled=true;box->button(QMessageBox::Cancel)->click();}});timer.start(10);
        const QString source=editor.pageSourcePath();const bool switched=editor.setAssetsBasePath(xjView);timer.stop();
        ok=check(!switched && handled && editor.currentPage()=="magic" && editor.pageSourcePath()==source
            && editor.currentProjectDocuments().first().dirty,"cancel package/layout switch retains selection and dirty document: switched="+QString::number(switched)+" handled="+QString::number(handled)+" page="+editor.currentPage()+" source="+editor.pageSourcePath()+" old="+source+" dirty="+QString::number(editor.currentProjectDocuments().first().dirty)) && ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(editor.setAssetsBasePath(xjView) && menus->findData("magic")<0 && editor.currentPage()=="equip", "clean switch selects the new layout's actual integrated owner") && ok;
    }
    write(xjView+"/game_profile.ini",bytes(xjView+"/game_profile.ini")+"\n[Features]\nStateEquipIntegratedLayout=0\nMagicButtonOpensIntegratedEquip=1\nPracticeMenuDisabled=0\n");
    {
        MenuEditorWindow editor;editor.setAssetsBasePath(xjView);auto* menus=editor.findChild<QComboBox*>("menuPageCombo");
        ok=check(menus->findData("state")>=0 && menus->findData("magic")>=0 && menus->findData("xiulian")>=0,
            "explicit features and dependency closure override family defaults without changing the manifest") && ok;
    }
    write(xjView+"/game_profile.ini",bytes(xjView+"/game_profile.ini")+"\n[Title]\nMenu=ini/ui/equip/equip.menu.ini\n");
    ok=check(MenuPageContext::resolve(xjView).menuPages("original").contains("title"),"unrelated configured title is not deduplicated by coinciding paths") && ok;
    const auto original=files(base);
    for (const QString page:{QString("magic"),QString("xiulian"),QString("memo")}) ok=edit(local,page,false,records,runtimeRows) && ok;
    ok=check(!QFileInfo::exists(local+"/ini/ui/magic/title.ini") && !QFileInfo::exists(local+"/ini/ui/magic/scrollbar.ini"),
        "read-only inherited snapshots after Undo cannot claim a nonexistent local shared path") && ok;
    {
        MenuEditorWindow editor;editor.setAssetsBasePath(local);auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("magic"));
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");select(tree,"title");
        const QString first=QString(tree->currentItem()->text(2)).replace('\\','/');const auto sharedBytes=bytes(local+"/"+first);
        auto* left=editor.findChild<QSpinBox*>("leftSpin");left->setValue(left->value()+1);
        const QString other=local+"/ini/ui/other/other.menu.ini";
        write(other,("[menu]\nname=Other\n[component1]\nname=shared\ntype=ImageContainer\nfile="+first+"\n").toUtf8());const auto otherBytes=bytes(other);
        select(tree,"item1");const auto* selected=tree->currentItem();
        const bool saved=editor.saveCurrentPage();const bool selectionKept=tree->currentItem()==selected;select(tree,"title");
        ok=check(saved && selectionKept && QString(tree->currentItem()->text(2)).replace('\\','/')!=first
            && bytes(local+"/"+first)==sharedBytes && bytes(other)==otherBytes,"save independently rechecks an external reference added after display editing") && ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(editor.saveCurrentPage() && bytes(local+"/"+first)==sharedBytes,"cross-save Undo preserves the newly shared source") && ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok=check(editor.saveCurrentPage() && bytes(local+"/"+first)==sharedBytes,"cross-save Redo writes the correct independent display target") && ok;
    }
    const QString artifacts=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
    if (!artifacts.isEmpty())
    {
        write(artifacts+"/fixture-display-records.json",QJsonDocument(records).toJson());
        const auto snapshot=files(temporary.path());for (auto it=snapshot.cbegin();it!=snapshot.cend();++it) write(artifacts+"/fixture/"+it.key(),it.value());
    }
    ok=check(files(base)==original,"inherited sources and comments remain byte-identical") && ok;
    {
        const QString broken=temporary.path()+"/broken";
        write(broken+"/game_profile.ini","[Game]\nId=BROKEN_DISPLAY_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
        write(broken+"/ini/ui/magic/magic.menu.ini",bytes(base+"/ini/ui/magic/magic.menu.ini")+"\n[component4]\nname=item3\ntype=Item\nfile=ini/ui/magic/item1.ini\n");
        MenuEditorWindow editor;editor.setAssetsBasePath(broken);auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("magic"));
        ok=check(!editor.readOnlyReason().isEmpty() && !editor.saveCurrentPage(),"a gap in the runtime's continuous spell slots is diagnosed without repair") && ok;
    }
    write(local+"/game_profile.ini",bytes(local+"/game_profile.ini")+"\n[Features]\nPracticeMenuDisabled=1\n");
    MenuEditorWindow disabled;disabled.setAssetsBasePath(local);auto* list=disabled.findChild<QComboBox*>("menuPageCombo");
    ok=check(list->findData("xiulian")<0 && !disabled.selectPage("xiulian") && !disabled.saveCurrentPage(),"disabled practice is absent from normal menus and cannot be selected") && ok;
    const QString input=qEnvironmentVariable("JXQY_TEST_DISPLAY_COLLECTION"),output=qEnvironmentVariable("JXQY_TEST_DISPLAY_OUTPUT");
    if (!input.isEmpty() && !output.isEmpty())
    {
        if (!check(!QFileInfo::exists(output),"new physical production output")) return false;
        runtimeRows.clear();
        const auto originalInput=files(input);
        for (auto it=originalInput.cbegin();it!=originalInput.cend();++it) ok=write(output+"/"+it.key(),it.value()) && ok;
        for (const QString& folder:QDir(input).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(input+"/"+folder);const QString id=QString::fromStdString(context.manifest.id);
            if (!context.valid || id.contains("MG") || id.contains("TEST")) continue;
            for (const QString theme:{QString("original"),QString("qingyu")}) for (const QString page:{QString("magic"),QString("xiulian"),QString("memo"),QString("equip"),QString("state")})
            {
                const QString entry=context.resource(page,theme),source=context.source(page,theme);INIFileEditor menu;
                menu.loadFromString(bytes(source).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);QJsonArray components;
                for (int i=1;!menu.get("component"+std::to_string(i),"type").empty();++i)
                {
                    const auto section="component"+std::to_string(i);const QString reference=QString::fromStdString(menu.get(section,"file"));const QString path=context.readable(reference);
                    components.append(QJsonObject{{"name",QString::fromStdString(menu.get(section,"name"))},{"type",QString::fromStdString(menu.get(section,"type"))},
                        {"reference",reference},{"source",path},{"provider",provider(context,path)}});
                }
                const QString window=context.readable(QString::fromStdString(menu.get("menu","window")));
                sources.append(QJsonObject{{"id",id},{"page",page},{"theme",theme},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                    {"actualMenu",context.menuPageForRole(page,theme)},{"menuList",QJsonArray::fromStringList(context.menuPages(theme))},
                    {"entry",entry},{"source",source},{"provider",provider(context,source)},{"window",window},{"windowProvider",provider(context,window)},
                    {"components",components},{"disabled",page=="xiulian" && !context.practiceAvailable()},{"missing",source.isEmpty()},
                    {"uiRoots",QJsonArray::fromStringList(context.readRoots)},{"contentRoots",QJsonArray::fromStringList(context.contentRoots)}});
            }
        }
        ok=check(sources.size()==150,"15 published/base packages, 2 themes, 5 real page routes") && ok;
        for (const QString family:{QString("jxqy2"),QString("yycs"),QString("xjxqy"),QString::fromUtf8("潇湘行"),QString::fromUtf8("月眉儿外传")})
            for (bool themed:{false,true}) for (const QString page:{QString("magic"),QString("xiulian"),QString("memo"),QString("equip"),QString("state")})
            {
                const QString pack=output+"/"+family;const auto context=MenuPageContext::resolve(pack);
                if (!context.menuPages(themed?"qingyu":"original").contains(page) || !context.canLoad(page,themed?"qingyu":"original")) continue;
                ok=edit(pack,page,themed,records,runtimeRows) && ok;
            }
        ok=write(output+"/display-source-inventory.json",QJsonDocument(sources).toJson()) && ok;
        ok=write(output+"/display-edit-records.json",QJsonDocument(records).toJson()) && ok;
        ok=write(output+"/display-runtime.tsv",runtimeRows) && ok;
        ok=check(files(input)==originalInput,"frozen original collection unchanged") && ok;
    }
    return ok;
}
