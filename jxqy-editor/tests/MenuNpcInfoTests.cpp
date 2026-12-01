#include <QtWidgets>
#define private public
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <iostream>
#include <limits>

struct MenuNpcInfoTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
    static ComponentIniProperties properties(MenuEditorWindow& editor) {return editor.npcInfoProperties();}
};
namespace
{
QByteArray bytes(const QString& path) {QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();}
bool put(const QString& path,const QByteArray& value) {QDir().mkpath(QFileInfo(path).path());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(value)==value.size();}
QMap<QString,QByteArray> files(const QString& root) {QMap<QString,QByteArray> out;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){auto path=it.next();out[QDir(root).relativeFilePath(path)]=bytes(path);}return out;}
bool check(bool value,const QString& text) {if(!value)std::cerr<<"FAIL U3-B6: "<<text.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& editor) {auto docs=editor.currentProjectDocuments();return !docs.isEmpty()&&docs.first().dirty;}
QString target(const QString& root) {return EditorAssetPath::normalizedAbsolutePath(root+"/ini/ui/npcinfo/window.ini");}
void fixture(const QString& root,const QString& dependencies={},bool prefer=true)
{
    put(root+"/game_profile.ini",QString("[Game]\nId=NPC_%1\n[Resource]\nDependencyId=%2\n[UI]\nProfile=YYCS\nBaseId=%3\nPreferLocal=%4\n").arg(QFileInfo(root).fileName().toUpper().replace('-','_'),dependencies,dependencies.section(',',0,0)).arg(prefer?1:0).toUtf8());
}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& theme="original",int readonly=0)
{
    if(!editor.setAssetsBasePath(pack)) return false;auto* themes=editor.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("npcinfo");
    if(!check(index>=0,"production page list contains NPC information independently of partner features")) return false;pages->setCurrentIndex(index);
    return check(editor.currentPage()=="npcinfo"&&(readonly<0||(readonly?!editor.readOnlyReason().isEmpty():editor.readOnlyReason().isEmpty())),"fixed single-file page loads: "+editor.readOnlyReason());
}
QList<int> values(MenuEditorWindow& editor) {const auto p=MenuNpcInfoTestAccess::properties(editor);return {p.width,p.height,p.alignX,p.alignY};}
void set(MenuEditorWindow& editor,int field,int value)
{
    const QStringList names={"menuWindowWidthSpin","menuWindowHeightSpin","menuWindowAlignXSpin","menuWindowAlignYSpin"};editor.findChild<QSpinBox*>(names[field])->setValue(value);
}
bool sampleStates(MenuEditorWindow& editor,const QString& pack)
{
    bool ok=true;const auto before=files(pack);const auto history=MenuNpcInfoTestAccess::history(editor);const bool wasDirty=dirty(editor);
    auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
    auto* canvas=editor.findChild<MenuPreviewCanvas*>();viewport->addItem("641 x 481",QSize(641,481));
    for(int state=0;state<states->count();++state)for(const auto size:{QSize(640,480),QSize(1280,720),QSize(960,540),QSize(641,481)})
    {
        states->setCurrentIndex(state);viewport->setCurrentIndex(viewport->findData(size));
        ok=check(canvas->components.size()==1&&canvas->components.front().visible==(state!=2&&state!=7),
            "neutral and no-target samples hide the NPC overlay")&&ok;
        canvas->componentMoved("menu/window",999,999);canvas->componentResized("menu/window",1,2,3,4);
        ok=check(files(pack)==before&&dirty(editor)==wasDirty&&MenuNpcInfoTestAccess::history(editor)==history,"sample, viewport and derived canvas never write or enter history")&&ok;
    }
    states->setCurrentIndex(0);return ok;
}
bool saveBoundaries(const QString& temporary)
{
    bool ok=true;QString root=qEnvironmentVariable("JXQY_TEST_NPC_INFO_R1_OUTPUT");
    if(root.isEmpty()) root=temporary+"/save-boundaries";
    if(QFileInfo::exists(root)) return check(false,"R1 requires a new evidence directory");
    const QList<QList<int>> cases={{301,27,42,63},{12000,27,42,63},{301,12000,42,63},
        {301,27,12000,63},{301,27,-12000,63},{301,27,42,12000},{301,27,42,-12000}};
    const QStringList names={"menuWindowWidthSpin","menuWindowHeightSpin","menuWindowAlignXSpin","menuWindowAlignYSpin"};
    for(int index=0;index<cases.size();++index)
    {
        const auto pack=root+"/large-"+QString::number(index);fixture(pack);const auto initial=cases[index];
        const auto original=QString("[Init]\n; retain large values\nWidth=%1\nHeight=%2\nAlignX=%3\nAlignY=%4\n[Extension]\nKeep=unchanged\n")
            .arg(initial[0]).arg(initial[1]).arg(initial[2]).arg(initial[3]).toUtf8();put(target(pack),original);
        MenuEditorWindow editor;if(!open(editor,pack)) return false;
        ok=check(editor.saveCurrentPage()&&bytes(target(pack))==original,"R1 unchanged large values are byte-preserved")&&ok;
        const int edited=index==2?0:1;auto expected=initial;expected[edited]+=2;set(editor,edited,expected[edited]);
        ok=check(values(editor)==expected&&dirty(editor),"R1 changing one field never clips other large dimensions/offsets")&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(values(editor)==initial&&!dirty(editor),"R1 large-value Undo restores the clean original")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok=check(editor.saveCurrentPage()&&!dirty(editor),"R1 large-value Redo saves through the production page")&&ok;
        MenuEditorWindow reopened;if(!open(reopened,pack))return false;
        ok=check(values(reopened)==expected&&bytes(target(pack)).contains("Keep=unchanged"),"R1 saved large dimensions/offsets reopen intact")&&ok;
    }
    const auto pack=root+"/direct";fixture(pack);
    put(pack+"/game_profile.ini",bytes(pack+"/game_profile.ini")+"\n[Team]\nInfoFile=team.txt\n[Features]\nTopButtonsLayout=1\n");put(pack+"/team.txt","fixture team");
    put(pack+"/ini/ui/goods/goods.menu.ini","[menu]\nname=GoodsMenu\nwindow=ini/ui/goods/window.ini\n");put(pack+"/ini/ui/goods/window.ini","[Init]\nWidth=250\nHeight=300\n");
    put(pack+"/ini/ui/top/top.menu.ini","[menu]\nname=TopMenu\nwindow=ini/ui/top/window.ini\n");put(pack+"/ini/ui/top/window.ini","[Init]\nWidth=250\nHeight=50\n");
    MenuEditorWindow editor;if(!open(editor,pack)) return false;
    const QList<int> direct={12001,12003,-12005,12007};for(int i=0;i<4;++i)set(editor,i,direct[i]);
    const bool directSaved=editor.saveCurrentPage();
    ok=check(values(editor)==direct&&directSaved,"R1 direct legal large input reaches the four real controls and disk")&&ok;
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");
    const auto before=files(pack);
    for(const QString& page:QStringList{"systemnotice","titleteam","top","goods","npcinfo"})
    {
        const int choice=pages->findData(page);ok=check(choice>=0,"R1 expected page is present for range-switch control")&&ok;if(choice<0) continue;
        pages->setCurrentIndex(choice);
        ok=check(editor.currentPage()==page,"R1 page-switch control actually loaded the requested page")&&ok;if(editor.currentPage()!=page) continue;
        if(page=="npcinfo")
            ok=check(values(editor)==direct&&editor.findChild<QSpinBox*>(names[2])->minimum()==std::numeric_limits<int>::min(),"R1 returning to NPC restores signed int input")&&ok;
        else if(page=="systemnotice"||page=="titleteam"||page=="top")
            ok=check(editor.findChild<QSpinBox*>(names[0])->maximum()==100000&&editor.findChild<QSpinBox*>(names[2])->minimum()==-100000,"R1 display pages restore their existing larger limits")&&ok;
        else ok=check(editor.findChild<QSpinBox*>(names[0])->maximum()==9999&&editor.findChild<QSpinBox*>(names[2])->minimum()==-9999,"R1 ordinary pages restore existing limits")&&ok;
        ok=check(!dirty(editor),"R1 switching pages alone never stages a field")&&ok;
    }
    ok=check(files(pack)==before,"R1 changing page limits never writes the active pack")&&ok;
    // A complete collection makes the inherited source assertion meaningful.
    const auto collection=root+"/shared";put(collection+"/resources.ini","[Collection]\nCommonPath=common\n");QDir().mkpath(collection+"/common");
    const auto provider=collection+"/provider";fixture(provider);const QByteArray original="[Init]\nWidth=300\nHeight=25\nAlignX=0\nAlignY=50\n[Extension]\nKeep=provider\n";put(target(provider),original);
    const auto consumerMenu=QByteArray("[menu]\nname=OtherPanel\nwindow=ini/ui/npcinfo/window.ini\n");
    for(int index=0;index<3;++index)
    {
        const auto consumer=collection+"/consumer-"+QString::number(index);fixture(consumer,"NPC_PROVIDER");
        if(index>0)put(consumer+"/ini/ui/other.menu.ini",consumerMenu);if(index==2)put(target(consumer),original);
        const auto source=MenuPageContext::resolve(consumer).readable("ini/ui/npcinfo/window.ini");
        ok=check(EditorAssetPath::logicalComparisonKey(source)==EditorAssetPath::logicalComparisonKey(target(index==2?consumer:provider)),"R1 shared fixture confirms real inherited/local source")&&ok;
        MenuEditorWindow current;ok=open(current,consumer,"original",index>0)&&ok;
        const auto unchanged=files(consumer);const auto history=MenuNpcInfoTestAccess::history(current);set(current,0,305);
        if(index>0)
            ok=check(!current.saveCurrentPage()&&files(consumer)==unchanged&&MenuNpcInfoTestAccess::history(current)==history,"R1 shared local/inherited paths reject before creating or replacing any file")&&ok;
        else ok=check(current.saveCurrentPage()&&values(current)==QList<int>{305,25,0,50},"R1 exclusive inherited path still permits its first local override")&&ok;
        ok=check(bytes(target(provider))==original&&(index==0||bytes(consumer+"/ini/ui/other.menu.ini")==consumerMenu),"R1 refusal preserves provider and external consumer")&&ok;
    }
    const auto late=collection+"/late";fixture(late,"NPC_PROVIDER");MenuEditorWindow pending;if(!open(pending,late))return false;
    set(pending,2,17);const auto pendingHistory=MenuNpcInfoTestAccess::history(pending);
    put(late+"/ini/ui/other.menu.ini",consumerMenu);const auto unchanged=files(late);
    QTimer dialogCloser;QObject::connect(&dialogCloser,&QTimer::timeout,[&]()
    {for(auto* widget:QApplication::topLevelWidgets())if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&pending)box->accept();});dialogCloser.start(5);
    ok=check(!pending.saveCurrentPage()&&dirty(pending)&&files(late)==unchanged&&!QFileInfo::exists(target(late))
        &&MenuNpcInfoTestAccess::history(pending)==pendingHistory&&bytes(target(provider))==original,"R1 save rechecks a newly added reference and retains pending edits")&&ok;
    QFile::remove(late+"/ini/ui/other.menu.ini");ok=check(pending.saveCurrentPage()&&!dirty(pending),"R1 valid pending edit can save once the owned reference conflict is removed")&&ok;
    dialogCloser.stop();
    return ok;
}
bool authored(const QString& pack,const QString& theme,const QList<int>& intended,const QString& name,int rounds,QJsonArray& records)
{
    bool ok=true;QString geometry;
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow editor;if(!open(editor,pack,theme)) return false;const auto start=files(pack);const auto history=MenuNpcInfoTestAccess::history(editor);
        ok=check(!editor.findChild<QWidget*>("menuWindowAlignCombo")->isEnabled()&&!editor.findChild<QWidget*>("menuWindowImageEdit")->isEnabled()
            &&editor.findChild<QWidget*>("menuWindowWidthSpin")->isEnabled(),"only four real fields are editable")&&ok;
        for(const char* slot:{"onAddComponent","onAddSubMenu","onRemoveComponent","onComponentMovedUp","onComponentMovedDown"})QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
        ok=check(start==files(pack)&&history==MenuNpcInfoTestAccess::history(editor)&&!dirty(editor),"structure bypasses leave single-file definition intact")&&ok;
        ok=sampleStates(editor,pack)&&ok;
        const auto original=values(editor);auto expected=intended;if(round>0)expected[2]+=round;
        for(int i=0;i<4;++i)set(editor,i,expected[i]);
        ok=check(values(editor)==expected&&dirty(editor),"four spin controls update effective layout")&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok=check(values(editor)==expected&&dirty(editor),"layout Undo/Redo restores raw and effective fields")&&ok;
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&editor.pageSourcePath()==target(pack)&&editor.pageTargetPath()==target(pack),"single-file save is selected immediately with no aggregate")&&ok;
        const auto saved=files(pack);for(auto it=saved.cbegin();it!=saved.cend();++it)ok=check(!it.key().contains(".menu.ini")&&!it.key().contains("component-edit"),"no unused aggregate or cloned component files")&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(values(editor)!=expected&&dirty(editor)&&files(pack)==saved,"post-save Undo restores prior effective values without writing disk")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok=check(values(editor)==expected&&!dirty(editor)&&files(pack)==saved,"post-save Redo returns to the same clean save point")&&ok;
        ok=check(editor.pageSourcePath()==target(pack)&&values(editor)==expected,"saved NPC layout becomes effective without reselecting")&&ok;
        ok=check(editor.findChild<QLabel*>("menuEditStatusLabel")->isHidden()&&editor.findChild<QLabel*>("menuPageContextLabel")->toolTip().isEmpty(),"NPC editing does not display source metadata")&&ok;
        auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);auto* label=editor.findChild<QLabel*>("conversationLayoutResult");QStringList rectangles;
        for(const QSize size:{QSize(640,480),QSize(1280,720),QSize(960,540),QSize(641,481)})
        {
            viewport->setCurrentIndex(viewport->findData(size));const auto rect=label->property("npcInfoBar").toRect();
            ok=check(rect==QRect(size.width()/2-expected[0]/2+expected[2],expected[3],expected[0],expected[1]),"odd/even integer-centred preview uses signed offsets")&&ok;
            rectangles.append(QString("%1,%2,%3,%4").arg(rect.x()).arg(rect.y()).arg(rect.width()).arg(rect.height()));
            const QString out=qEnvironmentVariable("JXQY_TEST_NPC_INFO_PREVIEW_DIRECTORY");if(!out.isEmpty()&&round==0)
            {
                QDir().mkpath(out);auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto* canvas=editor.findChild<MenuPreviewCanvas*>();
                for(int state=0;state<states->count();++state){states->setCurrentIndex(state);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=image.save(out+"/"+name+"-"+QString::number(size.width())+"-"+QString::number(state)+".png")&&ok;}states->setCurrentIndex(0);
            }
        }
        geometry=rectangles.join(';');ok=check(files(pack)==saved&&!dirty(editor),"post-save preview is transient")&&ok;
        if(rounds>1)ok=check(saved.size()==2,"inherited four-field file remains one local INI over six reopen cycles")&&ok;
        records.append(QJsonObject{{"pack",pack},{"case",name},{"theme",theme},{"source",editor.pageSourcePath()},{"geometry",geometry},{"settings",QJsonArray::fromVariantList({expected[0],expected[1],expected[2],expected[3]})},{"fileCount",saved.size()}});
    }
    MenuEditorWindow reopened;if(!open(reopened,pack,theme))return false;return check(values(reopened)==QList<int>{intended[0],intended[1],intended[2]+rounds-1,intended[3]},"destroy/reopen reads exact saved values")&&ok;
}
}

bool testMenuNpcInfoPage()
{
    bool ok=true;QTemporaryDir temporary;const QString root=temporary.path();ok=saveBoundaries(root)&&ok;fixture(root+"/default");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/default"))return false;const auto before=files(root+"/default");
        ok=check(values(editor)==QList<int>{140,18,0,50}&&editor.saveCurrentPage()&&before==files(root+"/default"),"missing optional layout defaults and no-op save creates nothing")&&ok;
        ok=sampleStates(editor,root+"/default")&&ok;
    }
    for(const auto& pair:QList<QPair<QString,QByteArray>>{{"sparse","[Init]\nWidth=0x12c\nHeight=\nAlignX=-0xc\nAlignY=abc\n"},{"invalid","[Init]\nWidth=0\nHeight=25\nAlignX=99\nAlignY=88\n"},{"syntax","[Init\nWidth=300\nHeight=25\nAlignX=99\n"}})
    {
        const auto pack=root+"/"+pair.first;fixture(pack);put(target(pack),pair.second);MenuEditorWindow editor;if(!open(editor,pack,"original",pair.first=="syntax"))return false;
        ok=check(values(editor)==(pair.first=="sparse"?QList<int>{300,18,-12,50}:QList<int>{140,18,0,50}),"hex/empty/invalid syntax and invalid size use exact runtime fallback")&&ok;
        ok=check(bytes(target(pack))==pair.second&&!dirty(editor),"fallback preview preserves source bytes")&&ok;
        if(pair.first=="syntax")ok=check(!editor.saveCurrentPage()&&bytes(target(pack))==pair.second,"parse error is explicit readonly")&&ok;
    }
    fixture(root+"/shared");put(target(root+"/shared"),"[Init]\nWidth=300\nHeight=25\n");put(root+"/shared/ini/ui/consumer.menu.ini","[menu]\nwindow=ini/ui/npcinfo/window.ini\n");
    {MenuEditorWindow editor;ok=open(editor,root+"/shared","original",true)&&ok;}
    fixture(root+"/failure");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/failure"))return false;set(editor,2,-19);QDir().mkpath(target(root+"/failure"));const auto before=files(root+"/failure");const auto history=MenuNpcInfoTestAccess::history(editor);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets())if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)box->accept();});timer.start(5);
        ok=check(!editor.saveCurrentPage()&&dirty(editor)&&before==files(root+"/failure")&&history==MenuNpcInfoTestAccess::history(editor),"controlled blocked-target save preserves history/dirty and no partial files")&&ok;timer.stop();QDir().rmdir(target(root+"/failure"));ok=check(editor.saveCurrentPage()&&!dirty(editor),"retry succeeds after only restoring owned target")&&ok;
    }
    const auto input=qEnvironmentVariable("JXQY_TEST_NPC_INFO_INPUT"),output=qEnvironmentVariable("JXQY_TEST_NPC_INFO_OUTPUT");if(input.isEmpty()||output.isEmpty())return ok;
    if(QFileInfo::exists(output))return check(false,"choose fresh output; never overwrite prior evidence");const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it)if(!put(output+"/"+it.key(),it.value()))return false;
    const auto ids=QJsonDocument::fromJson(bytes(input+"/published-scope.json")).array();QJsonArray inventory,records;
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const QString pack=output+"/"+folder;const auto context=MenuPageContext::resolve(pack);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id)))continue;
        for(const auto& theme:QStringList{"original","qingyu"})
        {
            MenuEditorWindow editor;if(!open(editor,pack,theme,-1))return false;
            auto p=MenuNpcInfoTestAccess::properties(editor);const auto source=context.source("npcinfo",theme);QString provider="NpcInfoPanel defaults";for(const auto& path:context.readRoots)if(source.startsWith(path+"/"))provider=context.providers.value(EditorAssetPath::logicalComparisonKey(path));
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"theme",theme},{"entry",context.resource("npcinfo",theme)},{"source",source},{"provider",provider},{"readonly",editor.readOnlyReason()},{"effective",QJsonArray{p.width,p.height,p.alignX,p.alignY}}});
        }
    }
    ok=check(inventory.size()==30,"three bases and twelve released MODs both themes have actual single-file/default/masking source records")&&ok;
    const auto make=[&](const QString& name,const QString& deps="YYCS",bool prefer=true){const auto pack=output+"/npc-"+name;fixture(pack,deps,prefer);return pack;};
    const auto standard=QByteArray("[Init]\n; preserve NPC layout source\nWidth=300\nHeight=25\nAlign=alTopCenter\nAlignX=0\nAlignY=50\n[Extension]\nUnknownNpc=keep\n");
    const auto provider=make("provider");put(target(provider),standard);
    const auto other=make("other");put(target(other),"[Init]\nWidth=400\nHeight=29\nAlignX=-44\nAlignY=79\n");
    const auto inherited=make("inherited","NPC_NPC_PROVIDER");ok=authored(inherited,"original",{301,27,37,63},"inherited",6,records)&&ok;
    const auto qingyu=make("qingyu","NPC_NPC_PROVIDER");ok=authored(qingyu,"qingyu",{303,29,-21,57},"qingyu",1,records)&&ok;
    const auto missing=make("missing");ok=authored(missing,"original",{140,18,-17,61},"default-override",1,records)&&ok;
    const auto sparse=make("sparse");put(target(sparse),"[Init]\n; preserve sparse\nWidth=0x12c\nHeight=\nAlignX=-0xc\nAlignY=73\n[Extension]\nKeep=yes\n");ok=authored(sparse,"original",{300,18,-12,75},"sparse",1,records)&&ok;
    const auto sparseText=bytes(target(sparse)).replace("\r\n","\n");
    ok=check(sparseText.contains("Width=0x12c\n")&&sparseText.contains("Height=\n")&&sparseText.contains("AlignX=-0xc\n"),"unmodified hex and explicit empty values survive")&&ok;
    const auto invalid=make("repaired");put(target(invalid),"[Init]\nWidth=0\nHeight=25\nAlignX=-15\nAlignY=88\n");ok=authored(invalid,"original",{143,25,-15,88},"repaired-size",1,records)&&ok;
    const auto multi=make("multi","NPC_NPC_PROVIDER,NPC_NPC_OTHER");ok=authored(multi,"original",{305,31,25,69},"multi-dependency",1,records)&&ok;
    const auto shadow=make("shadow","NPC_NPC_PROVIDER",false);put(target(shadow),"[Init]\nWidth=999\nHeight=99\n");
    {MenuEditorWindow editor;if(!open(editor,shadow,"original",true))return false;const auto before=files(shadow);ok=check(values(editor)==QList<int>{300,25,0,50}&&!editor.saveCurrentPage()&&before==files(shadow),"dependency priority refuses ineffective local writes")&&ok;}
    ok=check(bytes(target(provider))==standard,"all consumer edits leave shared provider unchanged")&&ok;
    for(auto it=frozen.cbegin();it!=frozen.cend();++it)ok=check(bytes(input+"/"+it.key())==it.value()&&bytes(output+"/"+it.key())==it.value(),"input and official provider copies are unchanged")&&ok;
    put(output+"/npc-info-inventory.json",QJsonDocument(inventory).toJson());put(output+"/npc-info-edits.json",QJsonDocument(records).toJson());
    QMap<QString,QString> matrix;for(const auto& row:records){auto object=row.toObject();QStringList cfg;for(const auto& n:object["settings"].toArray())cfg.append(QString::number(n.toInt()));const auto pack=object["pack"].toString();matrix[pack]=QStringList{pack,output,object["case"].toString(),object["theme"].toString(),cfg.join(','),object["source"].toString(),object["geometry"].toString()}.join('\t');}
    put(output+"/npc-info-matrix.tsv",matrix.values().join('\n').toUtf8()+"\n");return ok;
}
