#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#define private public
#include "../ui/MenuEditorWindow.h"
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../core/INIFileEditor.h"
#include <iostream>

namespace
{
const QString originalEntry="ini/ui/mobile/skills/skills.menu.ini",mini="ini/ui/mobile/skills/minimap.ini";
QByteArray read(const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
bool put(const QString& path,const QByteArray& bytes){QDir().mkpath(QFileInfo(path).path());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();}
bool stateImages(const QString& path)
{
    QByteArray bytes("IMG File Ver1.0",16);QDataStream stream(&bytes,QIODevice::Append);stream.setByteOrder(QDataStream::LittleEndian);
    stream<<qint32(3)<<qint32(1)<<qint32(1000);for(int i=0;i<5;++i)stream<<qint32(0);
    for(const auto& color:{QColor(150,50,20),QColor(20,90,220),QColor(240,190,10)})
    {
        QImage image(90,30,QImage::Format_ARGB32);image.fill(color);QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);if(!image.save(&buffer,"PNG"))return false;
        stream<<qint32(png.size())<<qint32(0)<<qint32(0)<<qint32(0);stream.writeRawData(png.constData(),png.size());
    }
    return put(path,bytes);
}
QMap<QString,QByteArray> files(const QString& root){QMap<QString,QByteArray> out;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){auto p=it.next();out[QDir(root).relativeFilePath(p)]=read(p);}return out;}
bool check(bool value,const QString& message){if(!value)std::cerr<<"FAIL U3-C2: "<<message.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& e){const auto docs=e.currentProjectDocuments();return !docs.isEmpty()&&docs.first().dirty;}
QString fileReference(const QString& path,const QString& role)
{
    INIFileEditor ini;ini.loadFromFile(path.toStdString());if(role=="window")return QString::fromStdString(ini.get("menu","window"));
    for(int i=1;i<=32;++i)if(ini.get("component"+std::to_string(i),"name")==role.toStdString())return QString::fromStdString(ini.get("component"+std::to_string(i),"file"));return {};
}
void profile(const QString& root,const QString& family="JXQY2",const QString& dependency={},bool local=true)
{
    put(root+"/game_profile.ini",QString("[Game]\nId=SKILLS_%1\n[UI]\nProfile=%2\nBaseId=%3\nPreferLocal=%4\n[Resource]\nDependencyId=%3\n").arg(QFileInfo(root).fileName().toUpper().replace('-','_'),family,dependency).arg(local?1:0).toUtf8());
}
void definition(const QString& root,bool themed=false)
{
    const auto prefix=themed?QString("ini/ui/qingyu/mobile/skills/"):QString("ini/ui/mobile/skills/");
    QString menu="[menu]\nname=SkillsPanel\nvisible=true\nwindow="+prefix+"window.ini\n";
    put(root+"/"+prefix+"window.ini","[Init]\nWidth=380\nHeight=360\nAlign=alRBCorner\nIndicate=mpc/ui/mobile/indicate.mpc\n; keep window\n[Extension]\nWindowKeep=yes\n");
    const QStringList names={"attackBtn","sitBtn","skillBtn1","skillBtn2","skillBtn3","skillBtn4","skillBtn5","fastBtn1","fastBtn2","fastBtn3","fastBtn4","rightJumpBtn"};
    for(int i=0;i<names.size();++i)
    {
        const bool fast=names[i].startsWith("fast");const auto type=fast?"TextButton":i<2?"RoundButton":"DragRoundButton";
        menu+=QString("[component%1]\nname=%2\ntype=%3\nfile=%4%2.ini\n").arg(i+1).arg(names[i],type,prefix);
        put(root+"/"+prefix+names[i]+".ini",QString("[Init]\n; keep component\nLeft=%1\nTop=%2\nWidth=75\nHeight=60\nRange=58\nImage=mpc/ui/mobile/skill.mpc\nBitmap=ignored.png\nFont=25\nColor=1,2,3\nIcon=attack\nIconImage=image/ui/mobile/icon_attack.png\nText=STATIC_KEEP\nIndicateImage=ignored.mpc\n[Extension]\nKeep=yes\n").arg((i%4)*85).arg((i/4)*85).toUtf8());
    }
    put(root+"/"+(themed?"ini/ui/qingyu/mobile/skills/skills.menu.ini":originalEntry),menu.toUtf8());
    put(root+"/"+mini,"[Init]\nLeft=210\nTop=20\nWidth=75\nHeight=60\nRange=58\nImage=mpc/ui/mobile/skill.mpc\nIcon=minimap\nText=MAP_KEEP\n");
}
bool open(MenuEditorWindow& e,const QString& pack,const QString& theme="original",bool writable=true)
{
    if(!e.setAssetsBasePath(pack))return false;auto* themes=e.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=e.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("skills");if(!check(index>=0,"fixed page offers mobile skills on desktop"))return false;pages->setCurrentIndex(index);
    return check(e.currentPage()=="skills"&&(writable?e.readOnlyReason().isEmpty():!e.readOnlyReason().isEmpty()),"skills fixed page and boundary: "+e.readOnlyReason());
}
bool select(MenuEditorWindow& e,const QString& role)
{
    auto* tree=e.findChild<QTreeWidget*>("componentTree");for(int i=0;i<tree->topLevelItemCount();++i)if(tree->topLevelItem(i)->text(1)==role){tree->setCurrentItem(tree->topLevelItem(i));return true;}return false;
}
void spin(MenuEditorWindow& e,const QString& name,int value){e.findChild<QSpinBox*>(name)->setValue(value);}
void input(MenuEditorWindow& e,const QString& name,const QString& text){if (auto* edit=e.findChild<DisplayPropertyEditor*>(name)) { edit->setText(text); QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection); } else if (auto* edit=e.findChild<QLineEdit*>(name)) { edit->setText(text); QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection); } else { std::cerr << "Missing input: " << name.toStdString(); }}
QJsonObject exported(MenuEditorWindow& e,const QString& pack,const QString& kind,const QString& theme)
{
    QJsonArray components;for(const auto& c:e.currentDefinition.components)components.append(QJsonObject{{"name",c.name},{"type",c.type},{"file",c.file},{"source",e.pageResources.readable(c.file)},{"runtimeDefault",c.runtimeDefault}});
    QJsonArray layouts;auto viewport=std::make_unique<MenuPreviewWindowCases>(e);auto* info=e.findChild<QLabel*>("conversationLayoutResult");
    for(const auto& size:{QSize(640,480),QSize(1280,720),QSize(960,540),QSize(640,800)})
    {
        viewport->setCurrentIndex(viewport->findData(size));const auto panel=info->property("skillsPanel").toRect();QJsonObject bounds;
        const auto controls=info->property("skillsControls").toMap();for(auto it=controls.cbegin();it!=controls.cend();++it){const auto r=it.value().toRect();bounds[it.key()]=QJsonArray{r.x(),r.y(),r.width(),r.height()};}
        layouts.append(QJsonObject{{"viewport",QJsonArray{size.width(),size.height()}},{"panel",QJsonArray{panel.x(),panel.y(),panel.width(),panel.height()}},{"controls",bounds}});
    }
    return {{"pack",pack},{"kind",kind},{"theme",theme},{"entry",e.pageEntryResource},{"source",e.pageSourcePath()},{"window",e.currentDefinition.windowFile},{"windowSource",e.pageResources.readable(e.currentDefinition.windowFile)},{"components",components},{"layouts",layouts}};
}
bool produce(const QString& pack,const QString& kind,const QString& theme,QJsonArray& rows,int rounds=2)
{
    bool ok=true;int count=-1;
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow e;if(!open(e,pack,theme))return false;auto before=files(pack);ok=check(e.saveCurrentPage()&&files(pack)==before&&!dirty(e),"no-op save does not generate aggregate or fixed-file overrides")&&ok;
        ok=check(e.currentDefinition.components.size()==13&&e.currentDefinition.components.last().runtimeDefault,"twelve aggregate components plus one transient fixed-file object")&&ok;
        auto* tree=e.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));spin(e,"menuWindowWidthSpin",380);spin(e,"menuWindowHeightSpin",360);spin(e,"menuWindowAlignXSpin",-5);spin(e,"menuWindowAlignYSpin",-7);
        input(e,"runtime_indicate",kind=="non-square"?"asf/ui/c2/arrow.png":"mpc/ui/mobile/indicate.mpc");
        const auto components=e.currentDefinition.components;
        for(int i=0;i<components.size();++i)
        {
            const auto name=components[i].name;if(!select(e,name))return check(false,"select real control "+name);
            spin(e,"leftSpin",e.findChild<QSpinBox*>("leftSpin")->value()+1);spin(e,"topSpin",e.findChild<QSpinBox*>("topSpin")->value()+1);
            if(components[i].type=="TextButton")
            {
                ok=check(!e.findChild<QWidget*>("textEdit")->isEnabled()&&!e.findChild<QWidget*>("labelColorEdit")->isEnabled()&&e.findChild<QWidget*>("labelFontSpin")->isEnabled(),"fast dynamic text/color locked and font editable")&&ok;
                spin(e,"labelFontSpin",26);
            }
            else
            {
                spin(e,"widthSpin",84);spin(e,"heightSpin",60);spin(e,"rangeSpin",68);
                ok=check(!e.findChild<QWidget*>("labelFontSpin")->isEnabled()&&!e.findChild<QWidget*>("indicateImageEdit")->isEnabled(),"round font/color and unused drag indication remain locked")&&ok;
                if(kind=="non-square")
                {
                    input(e,"bitmapEdit","asf/ui/c2/icon.png");input(e,"imageEdit",name=="sitBtn"?"":name=="attackBtn"?"asf/ui/c2/states.mpc":"asf/ui/c2/background.png");
                    input(e,"iconImageEdit",name=="sitBtn"?"asf/ui/c2/missing.png":"asf/ui/c2/icon.png");input(e,"textEdit","技");
                    if(name=="sitBtn"){spin(e,"upSpin",3);spin(e,"downSpin",4);e.findChild<QCheckBox*>("animateCheck")->setChecked(true);}
                }
            }
        }
        select(e,"attackBtn");
        if(kind=="non-square")
        {
            auto* kindCombo=e.findChild<QComboBox*>("buttonKindCombo");kindCombo->setCurrentIndex(kindCombo->findText("trackbtn"));
            spin(e,"upSpin",0);spin(e,"downSpin",2);spin(e,"trackSpin",1);e.findChild<QCheckBox*>("stretchCheck")->setChecked(false);
        }
        if(round==0)
        {
            input(e,"iconImageEdit","image/ui/mobile/icon_attack.png");ok=check(e.saveCurrentPage(),"save explicit IconImage before clear")&&ok;
        }
        input(e,"iconEdit","");input(e,"iconImageEdit","");input(e,"textEdit","");
        e.findChild<QAction*>("menuEditorUndoAction")->trigger();e.findChild<QAction*>("menuEditorRedoAction")->trigger();select(e,"attackBtn");
        ok=check(e.saveCurrentPage()&&!dirty(e),"production controls save all edited roles and clear fields")&&ok;
        INIFileEditor aggregate;aggregate.loadFromFile(e.pageSourcePath().toStdString());
        ok=check(aggregate.get("component13","name").empty()&&e.currentDefinition.components.last().file==mini,"fixed minimap is never appended or remapped in the aggregate")&&ok;
        const auto attack=fileReference(e.pageSourcePath(),"attackBtn");INIFileEditor saved;saved.loadFromFile((pack+"/"+attack).toStdString());
        ok=check(saved.get("Init","Icon").empty()&&saved.get("Init","IconImage").empty()&&saved.get("Init","Text").empty(),"empty Icon, IconImage and Text survive real saving")&&ok;
        before=files(pack);if(count<0)count=before.size();ok=check(before.size()==count,"reopening generated local files has a stable file collection")&&ok;
        const auto history=qMakePair(e.history.size(),e.historyIndex);auto* states=e.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(e);
        for(const auto& size:{QSize(640,480),QSize(1280,720),QSize(640,800)})
        {
            viewport->setCurrentIndex(viewport->findData(size));for(int state=0;state<states->count();++state)
            {
                states->setCurrentIndex(state);auto* canvas=e.findChild<MenuPreviewCanvas*>();canvas->componentMoved(e.currentDefinition.components[0].editorId,999,999);
                const auto output=qEnvironmentVariable("JXQY_TEST_SKILLS_PREVIEW_DIRECTORY");if(!output.isEmpty()&&round==rounds-1){QDir().mkpath(output);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=image.save(output+"/"+kind+"-"+QString::number(size.width())+"-"+QString::number(state)+".png")&&ok;}
            }
        }
        ok=check(files(pack)==before&&!dirty(e)&&history==qMakePair(e.history.size(),e.historyIndex),"samples/viewports/canvas do not enter files or history")&&ok;
        MenuEditorWindow reopened;if(!open(reopened,pack,theme))return false;select(reopened,"minimapButton");ok=check(reopened.findChild<QSpinBox*>("widthSpin")->value()==84&&reopened.currentDefinition.components.last().file==mini,"reopen finds the real fixed original minimap file")&&ok;
        if(round==rounds-1)rows.append(exported(e,pack,kind,theme));
    }
    return ok;
}
}

namespace
{
bool checkSkillsBackgroundFrames()
{
    struct Sample
    {
        QString name,image,bitmap;
        int up,down,track;
        bool animated,visible;
    };
    const QList<Sample> samples={
        {"png-zero","test.png","",0,0,0,false,true},
        {"png-outside","test.png","",7,8,9,false,false},
        {"png-negative","test.png","",-1,-2,-3,false,false},
        {"png-up-fallback","test.png","",0,8,9,false,true},
        {"png-animate","test.png","",7,8,9,true,true},
        {"mpc-frames","states.mpc","",1,2,0,false,true},
        {"mpc-outside","states.mpc","",7,8,9,false,false},
        {"missing-image","missing.png","test.png",0,0,0,false,false},
        {"bitmap-only","","test.png",0,0,0,false,true}
    };
    QTemporaryDir temporary;
    const auto pack=temporary.path()+"/pack";
    put(temporary.path()+"/resources.ini","[Collection]\nCommonPath=common\n");profile(pack);definition(pack);
    QImage image(20,20,QImage::Format_ARGB32);const QColor cyan(13,177,221);image.fill(cyan);
    QDir().mkpath(pack+"/asf/ui");if(!image.save(pack+"/asf/ui/test.png")||!stateImages(pack+"/asf/ui/states.mpc"))return false;
    bool ok=true;
    for(const auto& sample:samples)
    {
        const QString config=QString("[Init]\nLeft=10\nTop=10\nWidth=40\nHeight=40\nRange=38\nImage=%1\nBitmap=%2\nKind=trackbtn\nUp=%3\nDown=%4\nTrack=%5\nAnimate=%6\nIcon=\nIconImage=\nText=\n")
            .arg(sample.image.isEmpty()?"":"asf/ui/"+sample.image,sample.bitmap.isEmpty()?"":"asf/ui/"+sample.bitmap)
            .arg(sample.up).arg(sample.down).arg(sample.track).arg(sample.animated?"true":"false");
        put(pack+"/ini/ui/mobile/skills/attackBtn.ini",config.toUtf8());const auto before=files(pack);
        MenuEditorWindow editor;if(!open(editor,pack))return false;
        auto* canvas=editor.findChild<MenuPreviewCanvas*>();auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");
        for(int state:{0,2})
        {
            states->setCurrentIndex(state);QImage pixels(canvas->size(),QImage::Format_ARGB32);pixels.fill(Qt::white);canvas->render(&pixels);
            const QColor color=sample.name=="mpc-frames"?(state==0?QColor(20,90,220):QColor(240,190,10)):cyan;
            int colored=0;for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)if(pixels.pixelColor(x,y)==color)++colored;
            ok=check((colored>0)==sample.visible,"actual preview frame fallback "+sample.name+" state="+QString::number(state))&&ok;
        }
        ok=check(!dirty(editor)&&editor.history.size()==1&&editor.saveCurrentPage()&&files(pack)==before,"frame previews preserve raw inputs, history and files: "+sample.name)&&ok;
    }
    return ok;
}
}

bool testMenuSkillsFixedPage()
{
    bool ok=checkSkillsBackgroundFrames();QTemporaryDir temporary;const auto root=temporary.path();put(root+"/resources.ini","[Collection]\nCommonPath=common\n");definition(root+"/common");const auto original=files(root+"/common");
    {
        const auto centered = root + "/centered";
        profile(centered); definition(centered);
        put(centered + "/ini/ui/mobile/skills/window.ini", "[Init]\nWidth=1280\nHeight=720\nAlign=alClient\nKeepAspect=true\n");
        MenuEditorWindow editor;
        if (!open(editor, centered)) return false;
        const auto before = files(centered);
        MenuPreviewWindowCases viewport(editor, {{696,481}});
        viewport.setCurrentIndex(0);
        ok = check(editor.findChild<MenuPreviewCanvas*>()->components.first().rect == QRect(0,45,40,32),
            "custom-window skills use Panel's separately rounded centered offset") && ok;
        ok = check(!dirty(editor) && files(centered) == before, "skills centering preview leaves the design unchanged") && ok;
    }
    const auto pack=root+"/basic";profile(pack);QJsonArray rows;ok=produce(pack,"basic","original",rows)&&ok;
    {
        const auto switching=root+"/switching";profile(switching);put(switching+"/game_profile.ini",read(switching+"/game_profile.ini")+"[Team]\nInfoFile=team.txt\n");put(switching+"/team.txt","team\n");
        MenuEditorWindow e;if(!open(e,switching))return false;const int skillMaximum=e.findChild<QSpinBox*>("labelFontSpin")->maximum();auto* pages=e.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("titleteam"));
        ok=check(e.currentPage()=="titleteam"&&e.findChild<QSpinBox*>("labelFontSpin")->maximum()==256,"leaving skills retains the TitleTeam runtime font bound")&&ok;
        pages->setCurrentIndex(pages->findData("npcinfo"));ok=check(e.currentPage()=="npcinfo"&&e.findChild<QSpinBox*>("labelFontSpin")->maximum()==99,"other page font limits are restored by their own policy")&&ok;
        pages->setCurrentIndex(pages->findData("skills"));ok=check(e.currentPage()=="skills"&&e.findChild<QSpinBox*>("labelFontSpin")->maximum()==skillMaximum,"returning to skills restores its untruncated runtime field range")&&ok;
    }
    {
        MenuEditorWindow e;if(!open(e,pack))return false;auto* tree=e.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));auto* edit=e.findChild<DisplayPropertyEditor*>("runtime_indicate");
        input(e,"runtime_indicate","asf/ui/c2/probe.png");const bool staged=edit->isEnabled()&&edit->text()=="asf/ui/c2/probe.png";const bool saved=e.saveCurrentPage();INIFileEditor disk;disk.loadFromFile((pack+"/"+fileReference(e.pageSourcePath(),"window")).toStdString());
        if(!staged||disk.get("Init","Indicate")!="asf/ui/c2/probe.png")std::cerr<<"C2_INDICATE enabled="<<edit->isEnabled()<<" text="<<edit->text().toStdString()<<" disk="<<disk.get("Init","Indicate")<<std::endl;
        ok=check(staged&&saved&&disk.get("Init","Indicate")=="asf/ui/c2/probe.png","the real window Indicate property reaches its saved INI")&&ok;
    }
    {
        MenuEditorWindow e;if(!open(e,pack))return false;select(e,"minimapButton");const int initial=e.findChild<QSpinBox*>("leftSpin")->value();
        spin(e,"leftSpin",initial+3);ok=check(e.saveCurrentPage(),"first fixed-file history save point")&&ok;
        spin(e,"leftSpin",initial+7);ok=check(e.saveCurrentPage(),"second fixed-file history save point")&&ok;
        e.findChild<QAction*>("menuEditorUndoAction")->trigger();e.findChild<QAction*>("menuEditorUndoAction")->trigger();
        select(e,"minimapButton");const bool undone=dirty(e)&&e.findChild<QSpinBox*>("leftSpin")->value()==initial;const bool undoSaved=e.saveCurrentPage();
        ok=check(undone&&undoSaved,"consecutive Undo crosses saved fixed-file states and writes the restored value")&&ok;
        MenuEditorWindow undo;if(!open(undo,pack))return false;select(undo,"minimapButton");ok=check(undo.findChild<QSpinBox*>("leftSpin")->value()==initial,"reopening after history save matches the fixed-file preview")&&ok;
        e.findChild<QAction*>("menuEditorRedoAction")->trigger();e.findChild<QAction*>("menuEditorRedoAction")->trigger();
        select(e,"minimapButton");const bool redone=dirty(e)&&e.findChild<QSpinBox*>("leftSpin")->value()==initial+7;const bool redoSaved=e.saveCurrentPage();
        ok=check(redone&&redoSaved,"Redo restores the edited fixed-file state across the new save point")&&ok;
    }
    {MenuEditorWindow e;if(!open(e,pack))return false;select(e,"attackBtn");spin(e,"widthSpin",12001);spin(e,"rangeSpin",12000);input(e,"iconEdit","");ok=check(e.saveCurrentPage()&&e.findChild<QSpinBox*>("widthSpin")->value()==12001&&e.findChild<QSpinBox*>("rangeSpin")->value()==12000,"large independent dimensions/range survive other property edits")&&ok;}
    {
        MenuEditorWindow e;if(!open(e,pack))return false;select(e,"sitBtn");auto* kind=e.findChild<QComboBox*>("buttonKindCombo");kind->setCurrentIndex(kind->findText("trackbtn"));
        ok=check(e.findChild<QWidget*>("trackSpin")->isEnabled(),"track state is editable only in its actual Kind branch")&&ok;
        spin(e,"upSpin",3);spin(e,"downSpin",4);spin(e,"trackSpin",5);e.findChild<QCheckBox*>("animateCheck")->setChecked(true);
        ok=check(!e.findChild<QWidget*>("upSpin")->isEnabled()&&!e.findChild<QWidget*>("trackSpin")->isEnabled()&&e.saveCurrentPage(),"Animate locks ignored state frames but preserves their inputs")&&ok;
        e.findChild<QCheckBox*>("animateCheck")->setChecked(false);input(e,"runtime_flat","true");
        ok=check(!e.findChild<QWidget*>("imageEdit")->isEnabled(),"Flat bypasses the configured button background")&&ok;
        input(e,"runtime_flat","false");ok=check(e.findChild<QWidget*>("imageEdit")->isEnabled()&&e.saveCurrentPage(),"display branch switches restore their real controls")&&ok;
        MenuEditorWindow reopen;if(!open(reopen,pack))return false;select(reopen,"sitBtn");ok=check(reopen.findChild<QSpinBox*>("upSpin")->value()==3&&reopen.findChild<QSpinBox*>("downSpin")->value()==4&&reopen.findChild<QSpinBox*>("trackSpin")->value()==5,"state frame fields survive save and reopen")&&ok;
    }
    const auto componentShared=root+"/component-shared";profile(componentShared);definition(componentShared);
    const auto sharedAttack="ini/ui/mobile/skills/attackBtn.ini";
    put(componentShared+"/ini/ui/other.menu.ini",("[menu]\n[component1]\ntype=RoundButton\nname=other\nfile="+QString(sharedAttack)+"\n").toUtf8());
    {
        const auto source=read(componentShared+"/"+sharedAttack);MenuEditorWindow e;if(!open(e,componentShared))return false;select(e,"attackBtn");spin(e,"leftSpin",11);
        ok=check(e.saveCurrentPage()&&fileReference(e.pageSourcePath(),"attackBtn")!=sharedAttack&&read(componentShared+"/"+sharedAttack)==source,"shared ordinary components split without changing the other consumer")&&ok;
    }
    {
        QTemporaryDir missing;const auto missingPack=missing.path()+"/pack";put(missing.path()+"/resources.ini","[Collection]\nCommonPath=common\n");profile(missingPack);definition(missingPack);QFile::remove(missingPack+"/"+mini);
        MenuEditorWindow e;if(!open(e,missingPack))return false;select(e,"minimapButton");const auto before=files(missingPack);
        ok=check(!e.findChild<QWidget*>("leftSpin")->isEnabled()&&e.findChild<QSpinBox*>("widthSpin")->value()==0&&e.saveCurrentPage()&&files(missingPack)==before,"missing fixed minimap stays at constructor defaults and is not silently materialized")&&ok;
    }
    const auto provider=root+"/miniprovider";profile(provider);put(provider+"/"+mini,"[Init]\nWidth=50\nHeight=50\nRange=50\n");
    const auto shadow=root+"/shadow";profile(shadow,"JXQY2","SKILLS_MINIPROVIDER",false);definition(shadow);
    {MenuEditorWindow e;ok=open(e,shadow,"original",false)&&ok;const auto before=files(shadow);ok=check(!e.saveCurrentPage()&&files(shadow)==before,"fixed minimap masking is checked even when the aggregate itself is local")&&ok;}
    const auto custom=root+"/custom";profile(custom);definition(custom);
    const QByteArray extension("[Init]\nWidth=80\nHeight=20\nText=KEEP_CUSTOM\n; retain custom comment\n");
    put(custom+"/ini/ui/mobile/skills/custom.ini",extension);put(custom+"/"+originalEntry,read(custom+"/"+originalEntry)+"[component13]\nname=custom\ntype=Label\nfile=ini/ui/mobile/skills/custom.ini\n");
    {MenuEditorWindow e;if(!open(e,custom))return false;select(e,"custom");ok=check(!e.findChild<QWidget*>("leftSpin")->isEnabled(),"unverified custom role is preserved read-only")&&ok;select(e,"attackBtn");spin(e,"leftSpin",17);const bool saved=e.saveCurrentPage();INIFileEditor disk;disk.loadFromFile(e.pageSourcePath().toStdString());ok=check(saved&&read(custom+"/ini/ui/mobile/skills/custom.ini")==extension&&disk.get("component13","name")=="custom"&&disk.get("component14","name").empty(),"custom component and comments survive without serializing the synthetic minimap")&&ok;}
    const auto raw=root+"/raw";profile(raw);definition(raw);
    auto rawBytes=read(raw+"/"+sharedAttack);rawBytes.replace("Width=75","Width=0x2ee1");rawBytes.replace("Range=58","Range=0x2ee0");rawBytes.replace("Top=0","Top=0x10");put(raw+"/"+sharedAttack,rawBytes);
    {MenuEditorWindow e;if(!open(e,raw))return false;select(e,"attackBtn");spin(e,"leftSpin",19);ok=check(e.saveCurrentPage(),"edit one field beside large hexadecimal inputs")&&ok;INIFileEditor disk;disk.loadFromFile((raw+"/"+fileReference(e.pageSourcePath(),"attackBtn")).toStdString());ok=check(disk.get("Init","Width")=="0x2ee1"&&disk.get("Init","Range")=="0x2ee0"&&disk.get("Init","Top")=="0x10"&&disk.get("Extension","Keep")=="yes"&&read(raw+"/"+fileReference(e.pageSourcePath(),"attackBtn")).contains("; keep component"),"unmodified base-zero numbers, extension and comments keep their original text")&&ok;}
    const auto shared=root+"/shared";profile(shared);put(shared+"/ini/ui/other.menu.ini",("[menu]\n[component1]\nname=other\ntype=RoundButton\nfile="+mini+"\n").toUtf8());
    {MenuEditorWindow e;ok=open(e,shared,"original",false)&&ok;const auto before=files(shared);ok=check(!e.saveCurrentPage()&&files(shared)==before,"first fixed minimap override respects other consumers")&&ok;}
    const auto late=root+"/late";profile(late);
    {MenuEditorWindow e;if(!open(e,late))return false;select(e,"minimapButton");spin(e,"leftSpin",212);put(late+"/ini/ui/late.menu.ini",("[menu]\n[component1]\ntype=RoundButton\nname=other\nfile="+mini+"\n").toUtf8());const auto before=files(late);ok=check(!e.saveCurrentPage()&&dirty(e)&&files(late)==before,"save rechecks newly shared fixed minimap without losing valid pending edits")&&ok;}
    ok=check(files(root+"/common")==original,"all inherited source bytes remain unchanged")&&ok;
    const auto input=qEnvironmentVariable("JXQY_TEST_SKILLS_INPUT"),output=qEnvironmentVariable("JXQY_TEST_SKILLS_OUTPUT");if(input.isEmpty()||output.isEmpty())return ok;
    if(QFileInfo::exists(output))return check(false,"new authored collection required");const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it)if(!put(output+"/"+it.key(),it.value()))return false;
    const auto scope=QJsonDocument::fromJson(read(input+"/published-scope.json")).array();QJsonArray inventory;rows=QJsonArray();
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto active=output+"/"+folder;const auto context=MenuPageContext::resolve(active);if(!context.valid||!scope.contains(QString::fromStdString(context.manifest.id)))continue;
        for(const auto& theme:QStringList{"original","qingyu"}){MenuEditorWindow e;if(!open(e,active,theme))return false;auto row=exported(e,active,"published",theme);row["id"]=QString::fromStdString(context.manifest.id);row["profile"]=QString::fromStdString(context.manifest.uiProfile);inventory.append(row);}
    }
    ok=check(inventory.size()==30,"three families and twelve released mods have two-theme source records")&&ok;
    const auto common=output+"/skills-common";profile(common);ok=produce(common,"common","original",rows,3)&&ok;
    const auto qingyu=output+"/skills-qingyu";profile(qingyu,"XJXQY");definition(qingyu,true);QDir().mkpath(qingyu+"/asf/ui/c2");
    QImage background(90,30,QImage::Format_ARGB32),icon(22,12,QImage::Format_ARGB32),arrow(14,40,QImage::Format_ARGB32);background.fill(QColor(150,50,20));icon.fill(QColor(20,90,220));arrow.fill(QColor(30,230,80));background.save(qingyu+"/asf/ui/c2/background.png");icon.save(qingyu+"/asf/ui/c2/icon.png");arrow.save(qingyu+"/asf/ui/c2/arrow.png");
    ok=check(stateImages(qingyu+"/asf/ui/c2/states.mpc"),"write three distinguishable embedded PNG state frames")&&ok;
    ok=produce(qingyu,"non-square","qingyu",rows)&&ok;
    for(auto it=frozen.cbegin();it!=frozen.cend();++it)ok=check(read(input+"/"+it.key())==it.value()&&read(output+"/"+it.key())==it.value(),"frozen sources and providers remain untouched")&&ok;
    put(output+"/skills-inventory.json",QJsonDocument(inventory).toJson());put(output+"/skills-products.json",QJsonDocument(rows).toJson());
    QStringList matrix;
    for(const auto& row:rows)
    {
        const auto o=row.toObject();QStringList references,rectangles;
        for(const auto& c:o["components"].toArray()){const auto component=c.toObject();references.append(QStringList{component["name"].toString(),component["type"].toString(),component["file"].toString()}.join('~'));}
        for(const auto& layout:o["layouts"].toArray())
        {
            const auto l=layout.toObject();QStringList numbers;for(const auto& n:l["panel"].toArray())numbers.append(QString::number(n.toInt()));
            for(const auto& c:o["components"].toArray())for(const auto& n:l["controls"].toObject()[c.toObject()["name"].toString()].toArray())numbers.append(QString::number(n.toInt()));
            rectangles.append(numbers.join(','));
        }
        matrix.append(QStringList{o["pack"].toString(),output,o["kind"].toString(),o["theme"].toString(),o["entry"].toString(),o["source"].toString(),o["window"].toString(),references.join('|'),rectangles.join(';')}.join('\t'));
    }
    put(output+"/skills-matrix.tsv",matrix.join('\n').toUtf8()+"\n");
    return ok;
}
