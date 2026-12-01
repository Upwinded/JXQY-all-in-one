#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#define private public
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <iostream>

struct MenuNoticeTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
};

namespace
{
QByteArray read(const QString& path) {QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
bool write(const QString& path,const QByteArray& data) {QDir().mkpath(QFileInfo(path).path());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}
QMap<QString,QByteArray> files(const QString& root) {QMap<QString,QByteArray> data;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){const auto p=it.next();data[QDir(root).relativeFilePath(p)]=read(p);}return data;}
bool check(bool value,const QString& text) {if(!value) std::cerr<<"FAIL U3-B3: "<<text.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& e) {return e.currentProjectDocuments().first().dirty;}
bool open(MenuEditorWindow& e,const QString& pack,const QString& page)
{
    if(!e.setAssetsBasePath(pack)) return false;
    auto* pages=e.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
    return check(e.currentPage()==page&&e.readOnlyReason().isEmpty(),"production notice page "+page+": "+e.readOnlyReason());
}
bool select(MenuEditorWindow& e,const QString& role)
{
    auto* tree=e.findChild<QTreeWidget*>("componentTree");for(int i=0;i<tree->topLevelItemCount();++i) if(tree->topLevelItem(i)->text(1)==role){tree->setCurrentItem(tree->topLevelItem(i));return true;}return false;
}
QString reference(const QString& entry,const QString& role)
{
    INIFileEditor ini;ini.loadFromFile(entry.toStdString());if(role=="window") return QString::fromStdString(ini.get("menu","window"));
    for(int i=1;i<20;++i) if(ini.get("component"+std::to_string(i),"name")==role.toStdString()) return QString::fromStdString(ini.get("component"+std::to_string(i),"file"));return {};
}
void input(MenuEditorWindow& e,const QString& key,const QString& value) {auto* edit=e.findChild<DisplayPropertyEditor*>("runtime_"+key);edit->setText(value);QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection);}
bool exercise(const QString& pack,const QString& page,int rounds,bool custom,QJsonArray& records)
{
    bool ok=true;QString previous;int count=-1;
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow editor;if(!open(editor,pack,page)||!select(editor,"text")) return false;
        auto* font=editor.findChild<QSpinBox*>("labelFontSpin");auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
        ok=check(font->isEnabled()&&!editor.findChild<QWidget*>("textEdit")->isEnabled()&&!editor.findChild<QWidget*>("leftSpin")->isEnabled(),"only actual notice text style is editable")&&ok;
        const auto before=files(pack);const auto history=MenuNoticeTestAccess::history(editor);
        if(round==0) for(int state=0;state<states->count();++state) for(int size=0;size<viewport->count();++size)
        {
            states->setCurrentIndex(state);viewport->setCurrentIndex(size);auto* canvas=editor.findChild<MenuPreviewCanvas*>();
            bool seen=false;for(const auto& component:canvas->components) if(component.name=="text") seen=component.type=="NoticeText"&&!component.movable&&!component.resizable&&!component.listBoxItems.isEmpty();
            ok=check(seen&&!dirty(editor)&&history==MenuNoticeTestAccess::history(editor)&&before==files(pack),"actual notice state/viewport preview preserves disk, dirty and history")&&ok;
            const QString output=qEnvironmentVariable("JXQY_TEST_NOTICE_PREVIEW_DIRECTORY");
            if(size==3&&!output.isEmpty()) {QDir().mkpath(output);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=check(image.save(output+"/"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(state)+".png"),"save notice Qt frame")&&ok;}
        }
        states->setCurrentIndex(0);select(editor,"text");
        input(editor,"horizontalpadding","-1");ok=check(!dirty(editor)&&before==files(pack),"invalid padding rejected before mutation")&&ok;input(editor,"horizontalpadding","");
        font->setValue(custom?23:21+round);editor.findChild<QAction*>("menuEditorUndoAction")->trigger();ok=check(!dirty(editor),"notice style undo restores savepoint")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        if(custom)
        {
            select(editor,"text");input(editor,"horizontalpadding","23");if(page=="scriptmessages") input(editor,"linegap","6");
            auto* color=editor.findChild<QLineEdit*>("labelColorEdit");color->setText("0xFF339966");QMetaObject::invokeMethod(color,"editingFinished",Qt::DirectConnection);
            auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
            editor.findChild<QSpinBox*>("menuWindowWidthSpin")->setValue(380);editor.findChild<QSpinBox*>("menuWindowHeightSpin")->setValue(90);
            auto* align=editor.findChild<QComboBox*>("menuWindowAlignCombo");align->setCurrentIndex(align->findData("alCenter"));editor.findChild<QSpinBox*>("menuWindowAlignXSpin")->setValue(-7);editor.findChild<QSpinBox*>("menuWindowAlignYSpin")->setValue(11);
            if(page=="scriptmessages")
            {
                const bool client=QFileInfo(pack).fileName()=="notice-inherited";
                align->setCurrentIndex(align->findData(client?"alClient":"alNone"));
                editor.findChild<QSpinBox*>("menuWindowAlignXSpin")->setValue(0);editor.findChild<QSpinBox*>("menuWindowAlignYSpin")->setValue(0);
                if(!client) {input(editor,"left","31");input(editor,"top","47");}
            }
            if(page=="systemnotice") {input(editor,"backgroundcolor","20,60,100,128");input(editor,"topbordercolor","255,0,0,64");input(editor,"bottombordercolor","0,0,255,200");}
        }
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&editor.pageSourcePath()==editor.pageTargetPath(),"production notice save creates local entry/source")&&ok;
        if(round==0)
        {
            const auto savedHistory=MenuNoticeTestAccess::history(editor);const auto savedFiles=files(pack);
            states->setCurrentIndex(3);
            for(int size=0;size<viewport->count();++size)
            {
                viewport->setCurrentIndex(size);auto* canvas=editor.findChild<MenuPreviewCanvas*>();
                auto* information=editor.findChild<QLabel*>("conversationLayoutResult");const auto panel=information->property("noticePanel").toRect();
                const auto dimensions=viewport->currentData().toSize();
                if(custom&&page=="scriptmessages")
                    ok=check(QFileInfo(pack).fileName()=="notice-inherited"?panel==QRect(QPoint(),dimensions):panel==QRect(31,47,380,90),"Qt derives final alClient dimensions or explicit position from saved production fields")&&ok;
                const QString output=qEnvironmentVariable("JXQY_TEST_NOTICE_PREVIEW_DIRECTORY");
                if(!output.isEmpty()) {QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=check(image.save(output+"/"+QFileInfo(pack).fileName()+"-"+page+"-authored-"+QString::number(size)+".png"),"save final authored Qt notice frame")&&ok;}
            }
            ok=check(!dirty(editor)&&savedHistory==MenuNoticeTestAccess::history(editor)&&savedFiles==files(pack),"saved authored preview states leave savepoint/history/disk unchanged")&&ok;
        }
        const QString entry=editor.pageTargetPath(),text=reference(entry,"text");const auto current=files(pack).size();
        if(round>0) ok=check(previous==text&&count==current,"six reopen saves reuse notice ownership")&&ok;previous=text;count=current;
        INIFileEditor ini;ini.loadFromFile((pack+"/"+text).toStdString());ok=check(ini.getInteger("Init","Font")== (custom?23:21+round),"saved notice font reads back")&&ok;
        if(!custom) ok=check(reference(entry,"window").isEmpty()&&ini.getKeyNames("Init").size()==1,"single font edit writes no default geometry/padding/colors")&&ok;
        records.append(QJsonObject{{"pack",pack},{"page",page},{"round",round},{"entry",entry},{"text",text},{"window",reference(entry,"window")},{"files",count},{"font",custom?23:21+round},{"custom",custom}});
    }
    MenuEditorWindow reopened;ok=open(reopened,pack,page)&&ok;return ok;
}
}

bool testMenuNoticePages()
{
    const auto oldFont=QApplication::font();const auto fontPath=qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");const int fontId=fontPath.isEmpty()?-1:QFontDatabase::addApplicationFont(fontPath);
    const auto restore=qScopeGuard([&](){QApplication::setFont(oldFont);if(fontId>=0) QFontDatabase::removeApplicationFont(fontId);});if(fontId>=0){auto font=oldFont;font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first());QApplication::setFont(font);}
    QTemporaryDir directory;if(!directory.isValid()) return false;const QString root=directory.path(),pack=root+"/pack";
    if(!write(root+"/resources.ini","[Collection]\nCommonPath=common\n")||!write(pack+"/game_profile.ini","[Game]\nId=NOTICE_GAP\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")) return false;
    bool ok=true;QJsonArray records;
    for(const auto& page:QStringList{"systemnotice","scriptmessages"}) ok=exercise(pack,page,1,false,records)&&ok;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"systemnotice")||!select(editor,"text")) return false;
        const auto before=files(pack);const auto history=MenuNoticeTestAccess::history(editor);
        QMetaObject::invokeMethod(&editor,"onRemoveComponent",Qt::DirectConnection);
        QMetaObject::invokeMethod(&editor,"onAddComponent",Qt::DirectConnection);
        editor.findChild<QLineEdit*>("nameEdit")->setText("changed-function-name");
        ok=check(!dirty(editor)&&history==MenuNoticeTestAccess::history(editor)&&editor.saveCurrentPage()&&before==files(pack),"public slots/signals cannot remove, add or rename a fixed notice role")&&ok;
    }
    for(const QString& defect:QStringList{"missing","duplicate","type","value"})
    {
        const QString bad=root+"/bad-"+defect;
        write(bad+"/game_profile.ini",("[Game]\nId=NOTICE_BAD_"+defect+"\n[UI]\nProfile=JXQY2\nPreferLocal=1\n").toUtf8());
        QByteArray definition="[menu]\n[component1]\nname=text\ntype="+(defect=="type"?QByteArray("Button"):QByteArray("Label"))+"\nfile=ini/ui/systemnotice/text.ini\n";
        if(defect=="duplicate") definition+="[component2]\nname=text\ntype=Label\nfile=ini/ui/systemnotice/text.ini\n";
        write(bad+"/ini/ui/systemnotice/systemnotice.menu.ini",definition);
        if(defect!="missing") write(bad+"/ini/ui/systemnotice/text.ini",defect=="value"?QByteArray("[Init]\nFont=bad\n"):QByteArray("[Init]\nFont=18\n"));
        const auto before=files(bad);MenuEditorWindow editor;editor.setAssetsBasePath(bad);editor.selectPage("systemnotice");
        ok=check(!editor.readOnlyReason().isEmpty()&&!dirty(editor)&&!editor.saveCurrentPage()&&before==files(bad),"explicit invalid notice input is diagnosed without blank repair: "+defect)&&ok;
    }
    {
        const QString blank=root+"/blank";write(blank+"/game_profile.ini","[Game]\nId=NOTICE_BLANK\n[UI]\nProfile=JXQY2\nPreferLocal=1\n");
        const QByteArray body="[Init]\n; blank author comment\nUnknownBlank=keep\nFont=18\nHorizontalPadding=\nLineGap=\n";
        write(blank+"/ini/ui/shared/text.ini",body);
        for(const QString& page:QStringList{"scriptmessages","witness"}) write(blank+"/ini/ui/"+page+"/"+page+".menu.ini","[menu]\n[component1]\nname=text\ntype=Label\nfile=ini/ui/shared/text.ini\n");
        MenuEditorWindow editor;if(!open(editor,blank,"scriptmessages")||!select(editor,"text")) return false;
        editor.findChild<QSpinBox*>("labelFontSpin")->setValue(20);ok=check(editor.saveCurrentPage(),"save another field with inherited defaults empty")&&ok;
        const QString entry=editor.pageTargetPath(),file=blank+"/"+reference(entry,"text");INIFileEditor saved;saved.loadFromFile(file.toStdString());
        ok=check(saved.hasKey("Init","HorizontalPadding")&&saved.get("Init","HorizontalPadding").empty()&&saved.hasKey("Init","LineGap")&&saved.get("Init","LineGap").empty()&&read(file).contains("; blank author comment")&&read(file).contains("UnknownBlank=keep")&&read(blank+"/ini/ui/shared/text.ini")==body,"blank fields/comment/unknown/shared source survive style save")&&ok;
        input(editor,"horizontalpadding","20");input(editor,"linegap","5");ok=check(editor.saveCurrentPage(),"save explicit notice spacing")&&ok;
        input(editor,"horizontalpadding","");input(editor,"linegap","");ok=check(editor.saveCurrentPage(),"clear notice spacing to responsive defaults")&&ok;
        INIFileEditor cleared;cleared.loadFromFile(file.toStdString());ok=check(!cleared.hasKey("Init","HorizontalPadding")&&!cleared.hasKey("Init","LineGap"),"active clear removes optional local keys")&&ok;
    }
    {
        MenuEditorWindow e;if(!open(e,pack,"systemnotice")||!select(e,"text")) return false;e.findChild<QSpinBox*>("labelFontSpin")->setValue(24);
        const QString entry=e.pageTargetPath();const auto bytes=read(entry);QFile::remove(entry);QDir().mkdir(entry);QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&e) box->accept();});timer.start(5);
        ok=check(!e.saveCurrentPage()&&dirty(e),"notice save failure retains pending edit")&&ok;QDir().rmdir(entry);write(entry,bytes);timer.stop();ok=check(e.saveCurrentPage(),"notice save recovers after controlled target restoration")&&ok;
    }
    const QString inputRoot=qEnvironmentVariable("JXQY_TEST_NOTICE_INPUT"),output=qEnvironmentVariable("JXQY_TEST_NOTICE_OUTPUT");if(inputRoot.isEmpty()||output.isEmpty()) return ok;
    if(QFileInfo::exists(output)) return false;const auto frozen=files(inputRoot);for(auto it=frozen.cbegin();it!=frozen.cend();++it) if(!write(output+"/"+it.key(),it.value())) return false;
    QSet<QString> ids;for(const auto& id:QJsonDocument::fromJson(read(inputRoot+"/published-scope.json")).array()) ids.insert(id.toString());QJsonArray inventory,authored;
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto context=MenuPageContext::resolve(output+"/"+folder);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id))) continue;
        for(const auto& page:QStringList{"systemnotice","scriptmessages"}) for(const auto& theme:QStringList{"original","qingyu"})
        {
            MenuEditorWindow e;e.setAssetsBasePath(output+"/"+folder);auto* themes=e.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));e.selectPage(page);
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                {"uiBaseId",QString::fromStdString(context.manifest.uiBaseId)},{"preferLocal",context.manifest.preferLocalUi},
                {"activeRoot",context.activeRoot},{"uiRoots",QJsonArray::fromStringList(context.readRoots)},{"contentRoots",QJsonArray::fromStringList(context.contentRoots)},
                {"page",page},{"theme",theme},{"effectiveEntry",context.resource(page,theme)},{"source",context.source(page,theme)},
                {"target",e.pageTargetPath()},{"readOnly",e.readOnlyReason()},{"defaults",context.source(page,theme).isEmpty()}});
            ok=check(e.currentPage()==page&&e.readOnlyReason().isEmpty(),"published default notice page")&&ok;
        }
    }
    ok=check(inventory.size()==60,"notice source inventory covers fifteen identities and shared-theme entries")&&ok;
    const QString base=output+"/notice-default";write(base+"/game_profile.ini","[Game]\nId=NOTICE_DEFAULT\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n");
    for(const auto& page:QStringList{"systemnotice","scriptmessages"}) ok=exercise(base,page,page=="systemnotice"?6:1,false,authored)&&ok;
    const auto baseBefore=files(base);const QString inherited=output+"/notice-inherited";write(inherited+"/game_profile.ini","[Game]\nId=NOTICE_INHERITED\n[Resource]\nDependencyId=NOTICE_DEFAULT\n[UI]\nProfile=JXQY2\nBaseId=NOTICE_DEFAULT\nPreferLocal=1\n");
    for(const auto& page:QStringList{"systemnotice","scriptmessages"}) ok=exercise(inherited,page,1,true,authored)&&ok;ok=check(files(base)==baseBefore,"inherited notice edits leave provider unchanged")&&ok;
    const QString local=output+"/notice-local";write(local+"/game_profile.ini","[Game]\nId=NOTICE_LOCAL\n[UI]\nProfile=YYCS\nPreferLocal=1\n");
    const QByteArray sharedText="[Init]\n; shared notice author comment\nUnknownNotice=keep\nFont=18\nHorizontalPadding=\nLineGap=\n";
    write(local+"/ini/ui/notice-shared/text.ini",sharedText);write(local+"/ini/ui/notice-shared/window.ini","[Init]\n; original window\nLeft=20\nTop=40\nWidth=420\nHeight=100\n");
    for(const auto& page:QStringList{"systemnotice","scriptmessages","noticewitness"}) write(local+"/ini/ui/"+page+"/"+page+".menu.ini","[menu]\nwindow=ini/ui/notice-shared/window.ini\n[component1]\nname=text\ntype=Label\nfile=ini/ui/notice-shared/text.ini\n");
    const auto witness=read(local+"/ini/ui/noticewitness/noticewitness.menu.ini");
    for(const auto& page:QStringList{"systemnotice","scriptmessages"}) ok=exercise(local,page,1,true,authored)&&ok;
    ok=check(read(local+"/ini/ui/notice-shared/text.ini")==sharedText&&read(local+"/ini/ui/noticewitness/noticewitness.menu.ini")==witness,"shared local source and unrelated menu remain unchanged")&&ok;
    for(const auto& row:authored)
    {const auto value=row.toObject();const auto bytes=read(value["pack"].toString()+"/"+value["text"].toString());if(value["pack"].toString()==local) ok=check(bytes.contains("; shared notice author comment")&&bytes.contains("UnknownNotice=keep"),"local COW preserves unknown/comment")&&ok;}
    for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=check(read(output+"/"+it.key())==it.value(),"source collection unchanged")&&ok;ok=check(files(inputRoot)==frozen,"frozen notice input unchanged")&&ok;
    write(output+"/notice-inventory.json",QJsonDocument(inventory).toJson());write(output+"/notice-edits.json",QJsonDocument(authored).toJson());
    QMap<QString,QString> finalRows;
    for(const auto& value:authored)
    {
        const auto row=value.toObject();const QString key=row["pack"].toString()+"\t"+row["page"].toString();
        finalRows[key]=key+"\t"+row["text"].toString()+"\t"+QString::number(row["font"].toInt())+"\t"+(row["custom"].toBool()?"1":"0");
    }
    ok=check(finalRows.size()==6,"runtime matrix binds six final physical products; edit history stays in notice-edits.json")&&ok;
    write(output+"/notice-matrix.tsv",finalRows.values().join('\n').toUtf8()+"\n");
    return ok;
}
