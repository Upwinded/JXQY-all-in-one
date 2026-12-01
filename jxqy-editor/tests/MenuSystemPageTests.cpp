#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/DurableFileTransaction.h"
#include "../core/EditorAssetPath.h"
#include "../core/MenuPageContext.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QScopeGuard>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QTimer>
#include <iostream>

namespace
{
QByteArray read(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }
bool write(const QString& path, const QByteArray& value)
{
    QDir().mkpath(QFileInfo(path).path()); QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(value) == value.size();
}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result; QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);
    while (it.hasNext()) { const auto path=it.next(); result[QDir(root).relativeFilePath(path)]=read(path); }
    return result;
}
bool check(bool value, const QString& message)
{
    if (!value) std::cerr << "FAIL U3-A2: " << message.toStdString() << std::endl;
    return value;
}
QTreeWidgetItem* select(MenuEditorWindow& editor,const QString& name)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for (int i=0;i<tree->topLevelItemCount();++i)
        if (tree->topLevelItem(i)->text(1)==name) { tree->setCurrentItem(tree->topLevelItem(i)); return tree->currentItem(); }
    return nullptr;
}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& page,bool themed)
{
    if (!editor.setAssetsBasePath(pack)) return false;
    auto* theme=editor.findChild<QComboBox*>("menuThemeCombo"); theme->setCurrentIndex(theme->findData(themed?"qingyu":"original"));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData(page));
    return check(editor.currentPage()==page && editor.readOnlyReason().isEmpty(),"production fixed page "+pack+" / "+page+" / "+editor.readOnlyReason());
}
bool edit(const QString& pack,const QString& page,bool themed,QJsonArray& records,QByteArray& runtime)
{
    int count=-1; QString reference; int left=0, thumbWidth=0;
    for (int round=0;round<6;++round)
    {
        MenuEditorWindow editor;
        if (!open(editor,pack,page,themed)) return false;
        const auto dirty=[&](){return editor.currentProjectDocuments().first().dirty;};
        auto* preview=editor.findChild<QComboBox*>("toolTipPreviewState");
        const auto before=files(pack);
        for (int i=0;i<preview->count();++i) preview->setCurrentIndex(i);
        if (!check(!dirty() && files(pack)==before,"preview switches do not edit or write")) return false;
        preview->setCurrentIndex(0);
        const QString name=page=="title"?"initBtn":page=="system"?"returnBtn":page=="yesno"?"yes":"music";
        auto* item=select(editor,name);
        if (!check(item!=nullptr,"fixed function exists: "+page+" / "+name)) return false;
        auto* position=editor.findChild<QSpinBox*>("leftSpin");
        auto* undo=editor.findChild<QAction*>("menuEditorUndoAction");
        auto* redo=editor.findChild<QAction*>("menuEditorRedoAction");
        const int original=position->value();
        if (!check(position->isEnabled(),"actual display position editable")) return false;
        position->setValue(original+1); undo->trigger(); select(editor,name);
        if (!check(!dirty() && position->value()==original,"display Undo restores save point")) return false;
        redo->trigger(); item=select(editor,name);
        if (!check(dirty() && position->value()==original+1,"display Redo restores geometry")) return false;
        left=original+1;
        if (round==0)
        {
            if (page=="option")
            {
                auto* width=editor.findChild<QSpinBox*>("widthSpin"); width->setValue(width->value()+3);
                if (!check(item->childCount()==1,"fixed scrollbar child visible")) return false;
                editor.findChild<QTreeWidget*>("componentTree")->setCurrentItem(item->child(0));
                auto* childWidth=editor.findChild<QSpinBox*>("widthSpin");
                auto* image=editor.findChild<QLineEdit*>("imageEdit");
                if (!check(childWidth->isEnabled(),"protected slider child exposes its effective size")) return false;
                childWidth->setValue(childWidth->value()+2);
                thumbWidth=childWidth->value();
                if (image->isEnabled())
                {
                    image->setText("image/ui/a2-marker.png");
                    editor.findChild<QCheckBox*>("stretchCheck")->setChecked(true);
                }
                select(editor,"music");
                if (!check(!editor.findChild<QSpinBox*>("minSpin")->isEnabled() && !editor.findChild<QSpinBox*>("maxSpin")->isEnabled(),"volume mapping remains read-only")) return false;
            }
            else
            {
                auto* image=editor.findChild<QLineEdit*>("imageEdit");
                if (!check(image->isEnabled(),"bound button image editable")) return false;
                image->setText("image/ui/a2-marker.png");
                auto* stretch=editor.findChild<QCheckBox*>("stretchCheck");
                if (stretch->isEnabled()) stretch->setChecked(true);
            }
            auto* tree=editor.findChild<QTreeWidget*>("componentTree"); const int components=tree->topLevelItemCount();
            QMetaObject::invokeMethod(&editor,"onRemoveComponent",Qt::DirectConnection);
            QMetaObject::invokeMethod(&editor,"onDefinitionPropertyChanged",Qt::DirectConnection);
            if (!check(tree->topLevelItemCount()==components,"fixed structure cannot be changed through slots")) return false;
            tree->setCurrentItem(tree->topLevelItem(0));
            if (page=="title")
            {
                auto* width=editor.findChild<QSpinBox*>("menuWindowWidthSpin");
                if (!check(width->isEnabled() && !editor.findChild<QComboBox*>("menuWindowAlignCombo")->isEnabled(),"title design size allowed, runtime alignment protected")) return false;
                width->setValue(width->value()+2);
            }
            if (page=="option" && !check(!editor.findChild<QSpinBox*>("menuWindowHeightSpin")->isEnabled(),"derived Option height read-only")) return false;
            if (page=="yesno")
            {
                select(editor,"label");
                if (!check(!editor.findChild<QLineEdit*>("textEdit")->isEnabled(),"confirmation prompt is runtime-owned")) return false;
                auto* font=editor.findChild<QSpinBox*>("labelFontSpin"); font->setValue(font->value()+1);
            }
        }
        auto* componentTree=editor.findChild<QTreeWidget*>("componentTree");
        const auto* selectedBeforeSave=componentTree->currentItem();
        if (!check(editor.saveCurrentPage() && !dirty() && componentTree->currentItem()==selectedBeforeSave
            && EditorAssetPath::isLexicallyInside(pack,editor.pageSourcePath()),"fixed-page save immediately refreshes local entry without changing selection")) return false;
        undo->trigger(); if (!check(dirty(),"Undo across the new system-page save point")) return false;
        redo->trigger(); if (!check(!dirty(),"Redo returns to the system-page save point")) return false;
        const QString artifacts=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
        if (round==0 && !artifacts.isEmpty())
        {
            editor.resize(1280,900); editor.ensurePolished(); QImage image(editor.size(),QImage::Format_ARGB32); image.fill(Qt::transparent); editor.render(&image);
            write(artifacts+"/.keep",{});
            if (!check(image.save(artifacts+"/system-"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(themed)+".png"),"representative offscreen editor render")) return false;
        }
        item=select(editor,name); reference=QString(item->text(2)).replace('\\','/');
        INIFileEditor ini; ini.loadFromString(read(pack+"/"+reference).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
        if (!check(ini.getInteger("Init","Left")==left,"saved geometry matches preview")) return false;
        if (page=="option")
        {
            const QString child=QDir::cleanPath(QFileInfo(reference).path()+"/"+QString::fromStdString(ini.get("Init","SlideBtn")));
            INIFileEditor knob; knob.loadFromString(read(pack+"/"+child).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
            if (!check(QFileInfo::exists(pack+"/"+child) && knob.getInteger("Init","Width")==thumbWidth,
                "relative child reference reaches the saved thumb on every reopen: "+child)) return false;
        }
        int current=0; for (const auto& path:files(pack).keys()) current+=path.endsWith(".ini");
        if (round==0) count=current;
        if (!check(current==count,"six reopens retain INI count: "+pack+" / "+page+" / "+QString::number(round))) return false;
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",themed},{"round",round},{"entry",editor.pageSourcePath()},
            {"reference",reference},{"left",left},{"iniCount",count}});
        const auto saved=files(pack);
        if (!check(editor.saveCurrentPage() && files(pack)==saved,"no-op save stable")) return false;
        if (round==5)
        {
            auto* tree=editor.findChild<QTreeWidget*>("componentTree");
            for (int i=0;i<tree->topLevelItemCount();++i)
            {
                const auto* row=tree->topLevelItem(i);
                if (i>0 && row->text(1)!=name && !(page=="yesno" && row->text(1)=="label")) continue;
                if (page=="option" && i==0) continue;
                const QString component=i==0?"window":row->text(1);
                const QString resource=QString(row->text(2)).replace('\\','/');
                const auto context=MenuPageContext::resolve(pack);
                runtime+=(pack+"\t"+page+"\t"+QString::number(themed)+"\t"+component+"\t"+resource+"\t"+context.readable(resource)+"\n").toUtf8();
                if (page=="option" && component=="music")
                {
                    INIFileEditor scrollbar; scrollbar.loadFromString(read(context.readable(resource)).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
                    const QString child=QFileInfo(resource).path()+"/"+QString::fromStdString(scrollbar.get("Init","SlideBtn"));
                    runtime+=(pack+"\t"+page+"\t"+QString::number(themed)+"\tmusic/slideBtn\t"+child+"\t"+context.readable(child)+"\n").toUtf8();
                }
            }
        }
    }
    MenuEditorWindow reopened;
    if (!open(reopened,pack,page,themed)) return false;
    const QString name=page=="title"?"initBtn":page=="system"?"returnBtn":page=="yesno"?"yes":"music";
    auto* item=select(reopened,name);
    return check(item && QString(item->text(2)).replace('\\','/')==reference && reopened.findChild<QSpinBox*>("leftSpin")->value()==left,"destroyed/reopened authored geometry and reference");
}

bool yesNoFileCases(const QString& root,const QString& base,QByteArray& runtime,QJsonArray& results)
{
    struct Case { QString name, role, fault; bool fallback; };
    QList<Case> cases={{"valid",{},"valid",false},{"unrelated",{},"unrelated",false},
        {"duplicate-failed",{},"duplicate-failed",false},{"duplicate-success",{},"duplicate-success",false},
        {"duplicate-unknown",{},"duplicate-unknown",false},{"duplicate-wrong",{},"duplicate-wrong",true},
        {"gap",{},"gap",true},{"choose",{},"ChooseTextButton",false},{"joystick",{},"Joystick",false},
        {"fixed-empty",{},"fixed-empty",true},{"fixed-missing",{},"fixed-missing",true}};
    for (const QString role:{QString("yes"),QString("no"),QString("label")})
        for (const QString fault:{QString("missing"),QString("empty-reference"),QString("zero")})
            cases.append({role+"-"+fault,role,fault,true});
    bool ok=true;
    for (const auto& test:cases) for (bool themed:{false,true})
    {
        const QString collection=root+"/r1/"+test.name+QString::number(themed),pack=collection+"/pack";
        write(collection+"/resources.ini","[Collection]\nCommonPath=common\n");
        const auto dependency=files(base);
        for (auto it=dependency.cbegin();it!=dependency.cend();++it) write(collection+"/base/"+it.key(),it.value());
        write(pack+"/game_profile.ini","[Game]\nId=YESNO_R1_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
        write(collection+"/common/ini/ui/qingyu/theme.ini","[Theme]\nName=Qingyu\n");
        write(collection+"/common/asf/ui/qingyu/panel.png",read(base+"/image/ui/a2-marker.png"));
        const QString entry="ini/ui/"+QString(themed?"qingyu/":"")+"yesno/yesno.menu.ini";
        QString menu="; retained original source\n[menu]\nname=YesNoSource\nwindow=ini/ui/yesno/window.ini\n";
        int index=0;
        const auto append=[&](const QString& name,const QString& type,const QString& reference)
        { menu+="[component"+QString::number(++index)+"]\nname="+name+"\ntype="+type+"\nfile="+reference+"\n"; };
        QString yesReference="ini/ui/yesno/boundyes.ini";
        write(pack+"/"+yesReference,"[Init]\nLeft=47\nTop=90\nWidth=64\nHeight=24\nImage=image/ui/a2-marker.png\n");
        for (const QString role:{QString("yes"),QString("no"),QString("label")})
        {
            QString reference=role=="yes"?yesReference:"ini/ui/yesno/"+QString(role=="no"?"btnno":"label")+".ini";
            if (role==test.role)
            {
                reference=test.fault=="empty-reference"?QString():"ini/ui/yesno/broken.ini";
                if (test.fault=="zero") write(pack+"/"+reference,{});
                // A selected empty local file must mask a nonempty dependency of the same name.
                if (test.fault=="zero") write(collection+"/base/"+reference,"[Init]\nLeft=99\n");
            }
            if (test.fault=="gap" && role=="label") ++index;
            append(role,role=="label"?"Label":role=="yes" && (test.fault=="ChooseTextButton" || test.fault=="Joystick")?test.fault:"Button",reference);
        }
        if (test.fault=="unrelated") append("decoration","ImageContainer","ini/ui/yesno/missing.ini");
        if (test.fault.startsWith("duplicate"))
        {
            const bool success=test.fault=="duplicate-success",wrong=test.fault=="duplicate-wrong";
            append("yes",test.fault=="duplicate-unknown"?"UnknownType":wrong?"ImageContainer":"Button",
                success || wrong || test.fault=="duplicate-unknown"?"ini/ui/yesno/btnyes.ini":"ini/ui/yesno/missing.ini");
            if (success) yesReference="ini/ui/yesno/btnyes.ini";
        }
        if (test.fault.startsWith("fixed-"))
        {
            menu="[menu]\nname=Incomplete\n";
            if (test.fault=="fixed-empty") write(pack+"/ini/ui/yesno/btnyes.ini",{});
            else QFile::remove(collection+"/base/ini/ui/yesno/btnyes.ini");
        }
        // Use an inherited aggregate in one complete case, not a second lookup algorithm.
        const QString provider=test.name=="yes-missing"?collection+"/base":pack;
        write(provider+"/"+entry,menu.toUtf8());
        const auto context=MenuPageContext::resolve(pack); const QString theme=themed?"qingyu":"original";
        const bool usable=!test.fault.startsWith("fixed-");
        const bool matched=context.yesNoFallback(theme)==test.fallback && context.canLoad("yesno",theme)==usable;
        ok=check(matched,"actual component availability: "+test.name+" / "+theme) && ok;
        results.append(QJsonObject{{"case",test.name},{"theme",theme},{"fallback",context.yesNoFallback(theme)},{"canLoad",context.canLoad("yesno",theme)}});
        if (!matched) continue;
        MenuEditorWindow editor; editor.setAssetsBasePath(pack);
        auto* themes=editor.findChild<QComboBox*>("menuThemeCombo"); themes->setCurrentIndex(themes->findData(theme));
        const QString previous=editor.pageSourcePath();
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData("yesno"));
        if (!usable)
        {
            ok=check(editor.currentPage()!="yesno" && editor.pageSourcePath()==previous
                && editor.findChild<QLabel*>("menuPageContextLabel")->text().contains("ini/ui/yesno/btnyes.ini"),"unusable fixed fallback diagnoses the exact file and preserves document") && ok;
            continue;
        }
        QTreeWidgetItem* yes=nullptr;
        const QString effectiveReference=test.fallback?"ini/ui/yesno/btnyes.ini":yesReference;
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");
        for (int i=0;i<tree->topLevelItemCount();++i)
            if (tree->topLevelItem(i)->text(1)=="yes" && QString(tree->topLevelItem(i)->text(2)).replace('\\','/')==effectiveReference)
            { yes=tree->topLevelItem(i); tree->setCurrentItem(yes); }
        const int expected=test.fallback || test.fault=="duplicate-success"?40:47;
        ok=check(yes && editor.findChild<QSpinBox*>("leftSpin")->value()==expected,"production page chooses runtime component: "+test.name) && ok;
        const auto unchanged=files(collection);
        if (editor.readOnlyReason().isEmpty()) ok=check(editor.saveCurrentPage() && files(collection)==unchanged,"unmodified fallback/aggregate does not write") && ok;
        if (test.fault.startsWith("duplicate") || test.fault=="Joystick") continue;
        const auto rows=[&](const QString& active,bool fallback)
        {
            const auto current=MenuPageContext::resolve(active);
            for (const auto& row:QList<QPair<QString,QString>>{{"window","ini/ui/yesno/window.ini"},{"yes",fallback?"ini/ui/yesno/btnyes.ini":yesReference},{"label","ini/ui/yesno/label.ini"}})
                runtime+=(active+"\tyesno\t"+QString::number(themed)+"\t"+row.first+"\t"+row.second+"\t"+current.readable(row.second)+"\n").toUtf8();
        };
        const QString before=collection+"-before";
        for (auto it=unchanged.cbegin();it!=unchanged.cend();++it) write(before+"/"+it.key(),it.value());
        rows(before+"/pack",test.fallback);
        if ((test.name=="yes-missing" && !themed) || (test.name=="no-zero" && themed))
        {
            QJsonArray rounds; QByteArray authored;
            ok=edit(pack,"yesno",themed,rounds,authored) && ok;
            results.append(QJsonObject{{"sixRoundCase",test.name},{"theme",theme},{"rounds",rounds}});
            runtime+=authored;
            ok=check(read(pack+"/"+entry).contains("; retained original source"),"discarded aggregate remains inactive source text") && ok;
            ok=check(files(collection+"/base")==files(before+"/base"),"all dependency bytes survive authoring") && ok;
        }
    }
    return ok;
}
}

bool testMenuSystemPages()
{
    const QFont oldFont=QApplication::font();
    const int fontId=qEnvironmentVariableIsEmpty("JXQY_TEST_EDITOR_FONT")?-1:QFontDatabase::addApplicationFont(qEnvironmentVariable("JXQY_TEST_EDITOR_FONT"));
    const auto restoreFont=qScopeGuard([&](){QApplication::setFont(oldFont); if (fontId>=0) QFontDatabase::removeApplicationFont(fontId);});
    if (fontId>=0) { QFont font=oldFont; font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first()); QApplication::setFont(font); }
    QTemporaryDir temporary; if (!check(temporary.isValid(),"system pages temporary collection")) return false;
    const QString base=temporary.path()+"/base",local=temporary.path()+"/local";
    bool ok=write(temporary.path()+"/resources.ini","[Collection]\nCommonPath=common\n"); QDir().mkpath(temporary.path()+"/common");
    write(base+"/game_profile.ini","[Game]\nId=JXQY2\n[UI]\nProfile=JXQY2\n[Title]\nMenu=layout/front.ini\n");
    write(local+"/game_profile.ini","[Game]\nId=SYSTEM_PAGES_TEST\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n[Title]\nMenu=layout/front.ini\n");
    QImage marker(64,64,QImage::Format_ARGB32); marker.fill(QColor(30,170,220));
    QDir().mkpath(base+"/image/ui"); ok=marker.save(base+"/image/ui/a2-marker.png") && ok;
    const QMap<QString,QList<QPair<QString,QString>>> pages={
        {"title",{{"initBtn","Button"},{"loadBtn","Button"},{"teamBtn","Button"},{"exitBtn","Button"}}},
        {"system",{{"returnBtn","Button"},{"saveloadBtn","Button"},{"optionBtn","Button"},{"quitBtn","Button"}}},
        {"option",{{"rtnBtn","Button"},{"music","Scrollbar"},{"musicCB","CheckBox"}}}};
    const QByteArray metadata=QString::fromUtf8("; 保留作者注释\r\nNineSliceAuthorNote=keep\r\n").toUtf8();
    for (auto page=pages.cbegin();page!=pages.cend();++page)
    {
        const QString directory="ini/ui/"+page.key()+"/";
        QByteArray menu=("; menu note\n[menu]\nname="+page.key()+"\nwindow="+directory+"window.ini\n").toUtf8(); int index=0;
        write(base+"/"+directory+"window.ini","[Init]\r\nWidth=250\r\nHeight=300\r\n"+metadata);
        write(base+"/"+directory+"knobs/slider.ini","[Init]\nLeft=0\nTop=0\nWidth=12\nHeight=20\nKind=trackbtn\nUp=0\nDown=0\nTrack=0\n");
        for (const auto& component:page.value())
        {
            menu+=("[component"+QString::number(++index)+"]\nname="+component.first+"\ntype="+component.second+"\nfile="+directory+component.first+".ini\n").toUtf8();
            write(base+"/"+directory+component.first+".ini","[Init]\r\nLeft=30\r\nTop="+QByteArray::number(20+index*40)+"\r\nWidth=120\r\nHeight=24\r\nFont=16\r\nKind=trackbtn\r\nImage=image/ui/a2-marker.png\r\nUp=0\r\nDown=0\r\nTrack=0\r\nMin=0\r\nMax=100\r\nStyle=0\r\nSlideBegin=0\r\nSlideEnd=100\r\nSlideBtn=knobs/slider.ini\r\n"+metadata);
        }
        write(base+"/"+(page.key()=="title"?"layout/front.ini":directory+page.key()+".menu.ini"),menu);
    }
    write(base+"/ini/ui/yesno/window.ini","[Init]\r\nWidth=250\r\nHeight=150\r\n"+metadata);
    write(base+"/ini/ui/yesno/btnyes.ini","[Init]\r\nLeft=40\r\nTop=90\r\nWidth=64\r\nHeight=24\r\nImage=image/ui/a2-marker.png\r\n"+metadata);
    write(base+"/ini/ui/yesno/btnno.ini","[Init]\r\nLeft=150\r\nTop=90\r\nWidth=64\r\nHeight=24\r\nImage=image/ui/a2-marker.png\r\nStretch=true\r\n"+metadata);
    write(base+"/ini/ui/yesno/label.ini","[Init]\r\nLeft=10\r\nTop=10\r\nWidth=230\r\nHeight=50\r\nFont=16\r\n"+metadata);
    write(base+"/ini/ui/title/title.menu.ini",read(base+"/layout/front.ini"));
    const auto original=files(base); QJsonArray records,sources; QByteArray runtime;
    {
        MenuEditorWindow editor;
        ok=open(editor,local,"yesno",false) && ok;
        const auto before=files(local);
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo");
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");
        tree->setCurrentItem(tree->topLevelItem(0));
        auto* width=editor.findChild<QSpinBox*>("widthSpin");
        auto* height=editor.findChild<QSpinBox*>("heightSpin");
        ok=check(pages->itemText(pages->currentIndex()).contains(MenuEditorWindow::tr("确认"))
            && MenuPageContext::resolve(local).readable("ini/ui/yesno/window.ini")==base+"/ini/ui/yesno/window.ini",
            "fallback resolves the actual fixed window input") && ok;
        ok=check(width && height && width->value()==250 && height->value()==150,
            "fallback editor displays the dimensions from the resolved window input") && ok;
        ok=check(editor.saveCurrentPage() && files(local)==before,
            "saving an unmodified fallback creates no files") && ok;
    }
    for (const QString page:{QString("title"),QString("system"),QString("option"),QString("yesno")}) ok=edit(local,page,false,records,runtime) && ok;
    {
        MenuEditorWindow editor;
        if (!open(editor,local,"option",false)) return false;
        auto* parent=select(editor,"music"); const QString parentReference=QString(parent->text(2)).replace('\\','/');
        INIFileEditor ini; ini.loadFromString(read(local+"/"+parentReference).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
        const QString childReference=QFileInfo(parentReference).path()+"/"+QString::fromStdString(ini.get("Init","SlideBtn"));
        const auto oldParent=read(local+"/"+parentReference), oldChild=read(local+"/"+childReference);
        editor.findChild<QTreeWidget*>("componentTree")->setCurrentItem(parent->child(0));
        auto* width=editor.findChild<QSpinBox*>("widthSpin"); const int expected=width->value()+1; width->setValue(expected);
        const QString external=local+"/ini/ui/shared/shared.menu.ini";
        write(external,("[menu]\nname=Shared\n[component1]\nname=shared\ntype=Scrollbar\nfile="+parentReference+"\n").toUtf8());
        const auto beforeFailure=files(local); bool handled=false; QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,[&](){for (auto* widget:QApplication::topLevelWidgets())
            if (auto* box=qobject_cast<QMessageBox*>(widget);box && box->parentWidget()==&editor && box->windowTitle()==MenuEditorWindow::tr("保存失败")) {handled=true;box->accept();}});
        timer.start(10); DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint,int){return DurableFileTransaction::FaultAction::Fail;});
        const bool failedSave=editor.saveCurrentPage(); DurableFileTransaction::setFaultInjectorForTests({}); timer.stop();
        ok=check(!failedSave && handled && editor.currentProjectDocuments().first().dirty && files(local)==beforeFailure,
            "failed shared-child transaction preserves bytes and pending edits") && ok;
        ok=check(editor.saveCurrentPage() && read(local+"/"+parentReference)==oldParent && read(local+"/"+childReference)==oldChild,
            "save rechecks newly shared scrollbar and protects its child") && ok;
        parent=select(editor,"music");
        const QString localized=QString(parent->text(2)).replace('\\','/');
        ini.loadFromString(read(local+"/"+localized).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
        const QString child=QFileInfo(localized).path()+"/"+QString::fromStdString(ini.get("Init","SlideBtn"));
        INIFileEditor knob; knob.loadFromString(read(local+"/"+child).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
        ok=check(localized!=parentReference && child!=childReference && knob.getInteger("Init","Width")==expected,
            "controlled parent and child references select the saved independent thumb") && ok;
    }
    {
        const QString view=temporary.path()+"/title-view";
        write(view+"/game_profile.ini","[Game]\nId=TITLE_VIEW\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
        write(base+"/ini/ui/title/title.menu.ini",read(base+"/layout/front.ini"));
        write(temporary.path()+"/common/ini/ui/qingyu/theme.ini","[Theme]\nName=Qingyu\n");
        QDir().mkpath(temporary.path()+"/common/asf/ui/qingyu"); marker.save(temporary.path()+"/common/asf/ui/qingyu/panel.png");
        write(temporary.path()+"/common/ini/ui/qingyu/title/title.menu.ini","[menu]\nname=WrongThemeTitle\n");
        MenuEditorWindow editor;
        ok=open(editor,view,"title",true) && ok;
        ok=check(EditorAssetPath::logicalComparisonKey(editor.pageSourcePath())==EditorAssetPath::logicalComparisonKey(base+"/ini/ui/title/title.menu.ini"),"ordinary title ignores an existing Qingyu candidate without GameManager") && ok;
        write(view+"/game_profile.ini",QByteArray(read(view+"/game_profile.ini")).replace("PreferLocal=1","PreferLocal=0"));
        write(view+"/ini/ui/title/title.menu.ini",read(base+"/layout/front.ini"));
        MenuEditorWindow shadowed; shadowed.setAssetsBasePath(view); shadowed.selectPage("title");
        const auto before=files(view);
        ok=check(!shadowed.readOnlyReason().isEmpty() && !shadowed.saveCurrentPage() && files(view)==before,"dependency-priority UI title cannot save an ineffective overlay") && ok;
        write(view+"/game_profile.ini",read(view+"/game_profile.ini")+"\n[Title]\nMenu=layout/front.ini\n");
        write(view+"/layout/front.ini",read(base+"/layout/front.ini"));
        MenuEditorWindow contentTitle;
        ok=open(contentTitle,view,"title",true) && ok;
        ok=check(EditorAssetPath::logicalComparisonKey(contentTitle.pageSourcePath())==EditorAssetPath::logicalComparisonKey(view+"/layout/front.ini")
            && contentTitle.readOnlyReason().isEmpty(),"PreferLocal=false does not change non-UI Title.Menu content-root priority") && ok;
    }
    const QString partial=temporary.path()+"/partial";
    write(partial+"/game_profile.ini",QByteArray(read(local+"/game_profile.ini")).replace("SYSTEM_PAGES_TEST","SYSTEM_PARTIAL_TEST"));
    const QByteArray inactive="; incomplete source\n[menu]\nUnknown=preserve\n[component1]\nname=unused\ntype=ImageContainer\nfile=ini/ui/yesno/window.ini\nAuthor=unchanged\n";
    write(partial+"/ini/ui/yesno/yesno.menu.ini",inactive);
    ok=edit(partial,"yesno",false,records,runtime) && ok;
    ok=check(read(partial+"/ini/ui/yesno/yesno.menu.ini").contains("; Author=unchanged"),"inactive partial aggregate source retained as explicit comments") && ok;
    ok=check(files(base)==original,"all inherited sources byte-identical") && ok;
    QJsonArray availability;
    ok=yesNoFileCases(temporary.path(),base,runtime,availability) && ok;
    const QString artifacts=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
    if (!artifacts.isEmpty())
    {
        const auto snapshot=files(temporary.path());
        for (auto it=snapshot.cbegin();it!=snapshot.cend();++it) write(artifacts+"/system-fixture/"+it.key(),it.value());
        write(artifacts+"/system-fixture/records.json",QJsonDocument(records).toJson());
        write(artifacts+"/system-fixture/yesno-availability.json",QJsonDocument(availability).toJson());
        QByteArray partialRows;
        for (const auto& line:runtime.split('\n')) if (line.startsWith((partial+"\t").toUtf8()) || line.startsWith((temporary.path()+"/r1/").toUtf8())) partialRows+=line+'\n';
        partialRows.replace(temporary.path().toUtf8(),(artifacts+"/system-fixture").toUtf8());
        write(artifacts+"/system-fixture/system-runtime.tsv",partialRows);
    }
    const QString input=qEnvironmentVariable("JXQY_TEST_SYSTEM_COLLECTION"),output=qEnvironmentVariable("JXQY_TEST_SYSTEM_OUTPUT");
    if (!input.isEmpty() && !output.isEmpty())
    {
        if (!check(!QFileInfo::exists(output),"fresh physical system output")) return false;
        const auto originalInput=files(input);
        for (auto it=originalInput.cbegin();it!=originalInput.cend();++it) ok=write(output+"/"+it.key(),it.value()) && ok;
        QDir().mkpath(output+"/common/image/ui"); ok=marker.save(output+"/common/image/ui/a2-marker.png") && ok;
        runtime.clear(); records=QJsonArray();
        for (const QString& folder:QDir(input).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(input+"/"+folder);
            if (!context.valid || QString::fromStdString(context.manifest.id).contains("TEST")) continue;
            for (bool themed:{false,true}) for (const QString page:{QString("title"),QString("system"),QString("option"),QString("yesno")})
            {
                const QString theme=themed?"qingyu":"original",entry=context.resource(page,theme),source=context.source(page,theme);
                const bool fallback=page=="yesno" && context.yesNoFallback(theme);
                INIFileEditor menu; menu.loadFromString(read(source).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
                QJsonArray components;
                const auto origin=[&](const QString& reference)
                {
                    const QString path=context.readable(reference); QString provider;
                    for (const auto& root:context.allReadRoots())
                        if (!path.isEmpty() && EditorAssetPath::isLexicallyInside(root,path)) { provider=context.providers.value(EditorAssetPath::logicalComparisonKey(root)); break; }
                    return QJsonObject{{"reference",reference},{"path",path},{"provider",provider}};
                };
                for (int i=1;;++i)
                {
                    const auto section="component"+std::to_string(i);
                    if ((!fallback && menu.get(section,"type").empty()) || (fallback && i>3)) break;
                    const QString reference=fallback?QStringList{"ini/ui/yesno/btnyes.ini","ini/ui/yesno/btnno.ini","ini/ui/yesno/label.ini"}[i-1]:QString::fromStdString(menu.get(section,"file"));
                    const QString type=fallback?(i<3?"Button":"Label"):QString::fromStdString(menu.get(section,"type"));
                    auto row=origin(reference); row["name"]=fallback?QStringList{"yes","no","label"}[i-1]:QString::fromStdString(menu.get(section,"name")); row["type"]=type;
                    if (type=="Scrollbar")
                    {
                        INIFileEditor scrollbar; scrollbar.loadFromString(read(context.readable(reference)).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
                        row["slideBtn"]=origin(QDir::cleanPath(QFileInfo(QString(reference).replace('\\','/')).path()+"/"+QString::fromStdString(scrollbar.get("Init","SlideBtn"))));
                    }
                    components.append(row);
                }
                QJsonObject features;
                for (const auto& feature:context.manifest.features) features[QString::fromStdString(feature.first)]=feature.second;
                sources.append(QJsonObject{{"pack",folder},{"id",QString::fromStdString(context.manifest.id)},
                    {"page",page},{"theme",theme},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                    {"uiBaseId",QString::fromStdString(context.manifest.uiBaseId)},{"resolvedFeatureOverrides",features},
                    {"entry",entry},{"source",source},{"fallback",fallback},{"available",context.canLoad(page,theme)},
                    {"window",origin(fallback?"ini/ui/yesno/window.ini":QString::fromStdString(menu.get("menu","window")))},{"components",components},
                    {"writeTarget",context.activeRoot+"/"+entry},{"uiRoots",QJsonArray::fromStringList(context.readRoots)},
                    {"contentRoots",QJsonArray::fromStringList(context.contentRoots)},{"preferLocal",context.manifest.preferLocalUi},
                    {"titleWithoutGameManager",page=="title"},{"globalConfirmationSource",page=="yesno"?context.source(page,"original"):QString()}});
            }
        }
        for (const QString family:{QString("jxqy2"),QString("yycs"),QString("xjxqy")})
            for (bool themed:{false,true}) for (const QString page:{QString("title"),QString("system"),QString("option"),QString("yesno")})
                ok=edit(output+"/"+family,page,themed,records,runtime) && ok;
        write(output+"/system-source-inventory.json",QJsonDocument(sources).toJson());
        write(output+"/system-edit-records.json",QJsonDocument(records).toJson()); write(output+"/system-runtime.tsv",runtime);
        ok=check(files(input)==originalInput,"frozen original production inputs unchanged") && ok;
    }
    return ok;
}
