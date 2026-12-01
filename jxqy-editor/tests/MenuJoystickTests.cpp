#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#define private public
#include "../ui/MenuEditorWindow.h"
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../core/EditorAssetPath.h"
#include "../core/INIFileEditor.h"
#include <iostream>
#include <limits>

namespace
{
QByteArray read(const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
bool put(const QString& path,const QByteArray& bytes){QDir().mkpath(QFileInfo(path).path());QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();}
QMap<QString,QByteArray> files(const QString& root){QMap<QString,QByteArray> out;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){const auto p=it.next();out[QDir(root).relativeFilePath(p)]=read(p);}return out;}
bool check(bool value,const QString& message){if(!value)std::cerr<<"FAIL U3-C1: "<<message.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& e){const auto docs=e.currentProjectDocuments();return !docs.isEmpty()&&docs.first().dirty;}
QString entry(bool q=false){return q?"ini/ui/qingyu/mobile/joystick/joystick.menu.ini":"ini/ui/mobile/joystick/joystick.menu.ini";}
void profile(const QString& root,const QString& family="JXQY2",const QString& deps={},bool prefer=true){put(root+"/game_profile.ini",QString("[Game]\nId=JOY_%1\n[UI]\nProfile=%2\nBaseId=%3\nPreferLocal=%4\n[Resource]\nDependencyId=%5\n").arg(QFileInfo(root).fileName().toUpper().replace('-','_'),family,deps.section(',',0,0)).arg(prefer?1:0).arg(deps).toUtf8());}
void definition(const QString& root,bool q=false,const QString& extra={})
{
    const QString dir=q?"ini/ui/qingyu/mobile/joystick":"ini/ui/mobile/joystick";
    put(root+"/"+entry(q),QString("[menu]\nname=JoystickPanel\nvisible=true\nwindow=%1/window.ini\n; fixed role preserved\n[component1]\nname=joystick\ntype=Joystick\nfile=%1/joystick.ini\n%2").arg(dir,extra).toUtf8());
    put(root+"/"+dir+"/window.ini","[Init]\nWidth=500\nHeight=400\nAlign=0x8\nAlignX=0\nAlignY=0\n[Extension]\nKeepWindow=yes\n");
    put(root+"/"+dir+"/joystick.ini","[Init]\n; preserve original fields\nLeft=10\nTop=130\nWidth=240\nHeight=240\nRange=240\nBaseImage=asf/ui/c1/base.png\nThumbImage=asf/ui/c1/thumb.png\nImage=mpc/ui/mobile/joystick.mpc\nBitmap=ignored.png\nStretch=false\nText=ignored text\n[Extension]\nKeepJoystick=yes\n");
}
bool open(MenuEditorWindow& e,const QString& root,const QString& theme="original",bool editable=true)
{
    if(!e.setAssetsBasePath(root))return false;auto* themes=e.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=e.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("joystick");if(!check(index>=0,"fixed list offers joystick even on desktop"))return false;pages->setCurrentIndex(index);
    return check(e.currentPage()=="joystick"&&(editable?e.readOnlyReason().isEmpty():!e.readOnlyReason().isEmpty()),"fixed page loads with its real boundary: "+e.readOnlyReason());
}
void select(MenuEditorWindow& e,int row){auto* tree=e.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(row));}
QList<int> numbers(MenuEditorWindow& e){QList<int> out;for(const QString& name:QStringList{"leftSpin","topSpin","widthSpin","heightSpin","rangeSpin"})out.append(e.findChild<QSpinBox*>(name)->value());return out;}
void set(MenuEditorWindow& e,const QString& name,int value){e.findChild<QSpinBox*>(name)->setValue(value);}
bool produce(const QString& pack,const QString& theme,const QString& kind,int rounds,QJsonArray& rows)
{
    bool ok=true;int count=-1;
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow e;if(!open(e,pack,theme))return false;const auto before=files(pack);const bool noop=e.saveCurrentPage();ok=check(noop&&files(pack)==before&&!dirty(e),"no-op save preserves all bytes")&&ok;
        select(e,0);set(e,"menuWindowWidthSpin",460);set(e,"menuWindowHeightSpin",360);set(e,"menuWindowAlignXSpin",7);set(e,"menuWindowAlignYSpin",-9);
        select(e,1);const QList<int> intended={18+round,94,200,160,150};int index=0;for(const QString& name:QStringList{"leftSpin","topSpin","widthSpin","heightSpin","rangeSpin"})set(e,name,intended[index++]);
        ok=check(numbers(e)==intended,"independent position/size/Range reach production controls")&&ok;
        ok=check(!e.findChild<QWidget*>("stretchCheck")->isEnabled()&&!e.findChild<QWidget*>("bitmapEdit")->isEnabled()&&e.findChild<QWidget*>("joystickBaseImageEdit")->isEnabled(),"only actual Joystick image fields are editable")&&ok;
        if(kind=="legacy") {e.findChild<QLineEdit*>("joystickBaseImageEdit")->clear();e.findChild<QLineEdit*>("joystickThumbImageEdit")->clear();e.findChild<QLineEdit*>("imageEdit")->setText("mpc/ui/mobile/joystick.mpc");}
        if(kind=="missing-thumb") {e.findChild<QLineEdit*>("imageEdit")->setText("mpc/ui/mobile/joystick.mpc");e.findChild<QLineEdit*>("joystickThumbImageEdit")->clear();}
        if(kind=="invalid-base") {e.findChild<QLineEdit*>("imageEdit")->setText("mpc/ui/mobile/joystick.mpc");e.findChild<QLineEdit*>("joystickBaseImageEdit")->setText("mpc/ui/mobile/no-base.mpc");}
        e.findChild<QAction*>("menuEditorUndoAction")->trigger();e.findChild<QAction*>("menuEditorRedoAction")->trigger();
        select(e,1);
        const bool saved=e.saveCurrentPage();QStringList actual;for(const auto number:numbers(e))actual.append(QString::number(number));
        ok=check(saved&&!dirty(e)&&numbers(e)==intended,QString("save point and Undo/Redo retain real component values; saved=%1 dirty=%2 type=%3 index=%4 controls=%5").arg(saved).arg(dirty(e)).arg(int(e.selectedItemType)).arg(e.selectedComponentIndex).arg(actual.join(',')))&&ok;
        const auto after=files(pack);if(count<0)count=after.size();ok=check(after.size()==count,"reopen editing does not accumulate private INIs")&&ok;
        e.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(dirty(e)&&files(pack)==after,"Undo across the save point keeps the saved files intact and marks pending edits")&&ok;
        e.findChild<QAction*>("menuEditorRedoAction")->trigger();select(e,1);
        ok=check(!dirty(e)&&numbers(e)==intended&&files(pack)==after,"Redo restores the saved state without another write")&&ok;
        const auto history=qMakePair(e.history.size(),e.historyIndex);auto* states=e.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(e);auto* canvas=e.findChild<MenuPreviewCanvas*>();
        auto* result=e.findChild<QLabel*>("conversationLayoutResult");QStringList rectangles;
        for(const QSize size:{QSize(640,480),QSize(1280,720),QSize(960,540),QSize(640,800)})
        {
            viewport->setCurrentIndex(viewport->findData(size));const auto panel=result->property("joystickPanel").toRect(),joy=result->property("joystickRect").toRect();
            rectangles.append(QString("%1,%2,%3,%4,%5,%6,%7,%8").arg(panel.x()).arg(panel.y()).arg(panel.width()).arg(panel.height()).arg(joy.x()).arg(joy.y()).arg(joy.width()).arg(joy.height()));
            QRect pressedThumb;
            for(int state=0;state<states->count();++state)
            {
                states->setCurrentIndex(state);canvas->componentMoved(e.currentDefinition.components[0].editorId,999,999);
                canvas->componentResized(e.currentDefinition.components[0].editorId,0,0,1,1);
                const auto output=qEnvironmentVariable("JXQY_TEST_JOYSTICK_PREVIEW_DIRECTORY");
                if((!output.isEmpty()&&round==0)||kind=="non-square")
                {
                    QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);
                    if(!output.isEmpty()&&round==0){QDir().mkpath(output);ok=image.save(output+"/"+kind+"-"+QString::number(size.width())+"-"+QString::number(state)+".png")&&ok;}
                    if(kind=="non-square"&&state<3)
                    {
                        QRect blue;int pixels=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)if(image.pixelColor(x,y)==QColor(20,80,230)){blue=blue.united(QRect(x,y,1,1));++pixels;}
                        ok=check(state==0?pixels==0:(pixels==180&&blue.size()==QSize(18,10)),"preview hides idle thumb and draws the non-square thumb at native size")&&ok;
                        if(state==1)pressedThumb=blue;if(state==2)ok=check(blue.x()>pressedThumb.x()&&blue.y()==pressedThumb.y(),"move preview shifts the real thumb to its contact point")&&ok;
                    }
                }
            }
        }
        ok=check(files(pack)==after&&!dirty(e)&&qMakePair(e.history.size(),e.historyIndex)==history,"samples/viewports/derived canvas never write or enter history")&&ok;
        const auto& component=e.currentDefinition.components[0];
        rows.append(QJsonObject{{"pack",pack},{"theme",theme},{"kind",kind},{"entry",e.pageEntryResource},{"source",e.pageSourcePath()},{"window",e.currentDefinition.windowFile},{"component",component.file},{"rectangles",rectangles.join(';')},{"values",QJsonArray::fromVariantList({intended[0],intended[1],intended[2],intended[3],intended[4]})},{"fileCount",count}});
        MenuEditorWindow reopened;if(!open(reopened,pack,theme))return false;select(reopened,1);ok=check(numbers(reopened)==intended,"reopen reads production-saved position/size/range")&&ok;
    }
    return ok;
}

bool windowBoundaries()
{
    QTemporaryDir temporary;
    const auto output=qEnvironmentVariable("JXQY_TEST_JOYSTICK_R1_OUTPUT");
    const auto root=output.isEmpty()?temporary.path():output+"/fixtures";
    if(!output.isEmpty()&&QFileInfo::exists(root))return check(false,"R1 needs a fresh fixture output");
    put(root+"/resources.ini","[Collection]\nCommonPath=common\n");
    bool ok=true;QJsonArray results;
    const auto input=[](MenuEditorWindow& editor,const QString& name,const QString& value)
    {
        auto* edit=editor.findChild<DisplayPropertyEditor*>(name);edit->setText(value);
        QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection);
    };
    const auto positions=root+"/positions";profile(positions);definition(positions);
    const QString windowReference="ini/ui/mobile/joystick/window.ini";
    put(positions+"/"+windowReference,"[Init]\nLeft=13\nTop=19\nWidth=500\nHeight=400\nAlign=alNone\n; retain position comment\n[Extension]\nKeep=yes\n");
    {
        MenuEditorWindow editor;if(!open(editor,positions))return false;select(editor,0);
        auto* left=editor.findChild<DisplayPropertyEditor*>("runtime_left");auto* top=editor.findChild<DisplayPropertyEditor*>("runtime_top");
        auto* form=qobject_cast<QFormLayout*>(left->parentWidget()->layout());
        const bool visible=form&&form->isRowVisible(left)&&form->isRowVisible(top)&&left->isEnabled()&&top->isEnabled();
        ok=check(visible,"unanchored window exposes both real position rows")&&ok;
        input(editor,"runtime_left","27");input(editor,"runtime_top","35");
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();editor.findChild<QAction*>("menuEditorUndoAction")->trigger();select(editor,0);
        ok=check(left->text().toInt()==13&&top->text().toInt()==19&&!dirty(editor),"Undo restores original window positions")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();editor.findChild<QAction*>("menuEditorRedoAction")->trigger();select(editor,0);
        const bool saved=editor.saveCurrentPage();
        INIFileEditor disk;disk.loadFromFile((positions+"/"+editor.currentDefinition.windowFile).toStdString());
        ok=check(saved&&!dirty(editor)&&disk.get("Init","Left")=="27"&&disk.get("Init","Top")=="35"&&
            read(positions+"/"+editor.currentDefinition.windowFile).contains("; retain position comment"),"position edits save through the production page with comments")&&ok;
        MenuEditorWindow reopened;if(!open(reopened,positions))return false;select(reopened,0);
        ok=check(reopened.findChild<DisplayPropertyEditor*>("runtime_left")->text()=="27"&&reopened.findChild<DisplayPropertyEditor*>("runtime_top")->text()=="35","reopen restores edited window positions")&&ok;
        const auto savedFiles=files(positions);editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(dirty(editor)&&files(positions)==savedFiles,"Undo across position save leaves disk intact")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();select(editor,0);
        ok=check(!dirty(editor)&&files(positions)==savedFiles,"Redo returns to the position save point")&&ok;
        struct Anchor {const char* name;bool left;bool top;};
        for(const auto& anchor:std::initializer_list<Anchor>{{"alTop",true,false},{"alBottom",true,false},{"alLeft",false,true},{"alRight",false,true},{"alCenter",false,false},{"alNone",true,true}})
        {
            auto* alignment=editor.findChild<QComboBox*>("menuWindowAlignCombo");alignment->setCurrentIndex(alignment->findData(anchor.name));
            const bool allowed=left->isEnabled()==anchor.left&&top->isEnabled()==anchor.top;
            ok=check(allowed,QString("anchor retains actual coordinate ownership: ")+anchor.name)&&ok;
            results.append(QJsonObject{{"case",anchor.name},{"leftEnabled",left->isEnabled()},{"topEnabled",top->isEnabled()},{"passed",allowed}});
        }
        ok=check(editor.saveCurrentPage(),"save explicit anchor selection")&&ok;
        select(editor,1);ok=check(editor.findChild<QWidget*>("leftSpin")->isEnabled()&&editor.findChild<QWidget*>("topSpin")->isEnabled(),"joystick component positions keep their existing controls")&&ok;
        results.append(QJsonObject{{"case","window-position-save"},{"rowsVisible",visible},{"saved",saved}});
    }
    struct Margin {const char* name;const char* horizontal;const char* vertical;QSize expected;};
    const std::initializer_list<Margin> margins={
        {"normal","24","128",{987,592}}, {"large","120000","128",{2000,1200}},
        {"hex","0x1d4c0","128",{2000,1200}}, {"maximum","2147483647","128",{2000,1200}},
        {"negative","-120000","-120000",{1200,720}}, {"minimum","-2147483648","-2147483648",{1200,720}},
        {"empty","","",{987,592}}, {"invalid","invalid","invalid",{987,592}},
        {"overflow","99999999999999999999999999","128",{987,592}}};
    for(const auto& margin:margins)
    {
        const auto pack=root+"/"+margin.name;profile(pack);definition(pack);
        const auto text=QString("[Init]\nLeft=13\nTop=19\nWidth=2000\nHeight=1200\nAlign=alNone\nFitToWindow=true\nWindowMargin=%1\nWindowVerticalMargin=%2\n").arg(margin.horizontal,margin.vertical).toUtf8();
        put(pack+"/"+windowReference,text);MenuEditorWindow editor;if(!open(editor,pack))return false;select(editor,0);
        const auto before=files(pack);const auto history=qMakePair(editor.history.size(),editor.historyIndex);
        editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        const auto panel=editor.findChild<QLabel*>("conversationLayoutResult")->property("joystickPanel").toRect();
        const bool correct=panel==QRect(QPoint(13,19),margin.expected);
        ok=check(correct,QString("runtime margin semantics in the production viewport: ")+margin.name)&&ok;
        ok=check(editor.saveCurrentPage()&&files(pack)==before&&!dirty(editor)&&qMakePair(editor.history.size(),editor.historyIndex)==history,"reading legacy margins and no-op save preserve bytes and history")&&ok;
        set(editor,"menuWindowAlignXSpin",3);const bool saved=editor.saveCurrentPage();
        const auto bytes=read(pack+"/"+editor.currentDefinition.windowFile);
        ok=check(saved&&bytes.contains(QByteArray("WindowMargin=")+margin.horizontal)&&bytes.contains(QByteArray("WindowVerticalMargin=")+margin.vertical),"editing another field preserves raw margins")&&ok;
        MenuEditorWindow reopened;if(!open(reopened,pack))return false;
        reopened.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        ok=check(reopened.findChild<QLabel*>("conversationLayoutResult")->property("joystickPanel").toRect()==QRect(QPoint(16,19),margin.expected),"saved legacy margins retain their runtime geometry after reopen")&&ok;
        results.append(QJsonObject{{"case",margin.name},{"passed",correct},{"width",panel.width()},{"height",panel.height()},{"saved",saved}});
    }
    const auto map=root+"/map-control";profile(map);definition(map);
    put(map+"/ini/ui/mapthumbnail/mapthumbnail.menu.ini","[menu]\nname=MapThumbnailMenu\nwindow=ini/ui/mapthumbnail/window.ini\n[component1]\nname=thumbnailContainer\ntype=ImageContainer\nfile=ini/ui/mapthumbnail/thumb.ini\n");
    put(map+"/ini/ui/mapthumbnail/window.ini","[Init]\nWidth=2000\nHeight=1200\nAlign=alNone\nLeft=13\nTop=19\nFitToWindow=true\nWindowMargin=24\nWindowVerticalMargin=128\n");
    put(map+"/ini/ui/mapthumbnail/thumb.ini","[Init]\nWidth=200\nHeight=160\nLeft=10\nTop=20\n");
    {
        MenuEditorWindow editor;editor.setAssetsBasePath(map);auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("mapthumbnail"));select(editor,0);
        editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        const auto before=files(map);const bool control=editor.currentPage()=="mapthumbnail"&&editor.readOnlyReason().isEmpty()&&editor.findChild<QLabel*>("conversationLayoutResult")->property("mapThumbnailPanel").toRect().size()==QSize(987,592);
        ok=check(control,"shared Panel fitting retains the other production page's normal geometry")&&ok;
        auto* left=editor.findChild<DisplayPropertyEditor*>("runtime_left");auto* form=qobject_cast<QFormLayout*>(left->parentWidget()->layout());
        ok=check(form->isRowVisible(left)&&left->isEnabled(),"the existing map window position row remains available")&&ok;
        pages->setCurrentIndex(pages->findData("joystick"));select(editor,0);
        ok=check(editor.currentPage()=="joystick"&&!form->isRowVisible(left)&&!left->isEnabled(),"the anchored joystick hides coordinates owned by its anchor")&&ok;
        pages->setCurrentIndex(pages->findData("npcinfo"));select(editor,0);
        ok=check(editor.currentPage()=="npcinfo"&&!form->isRowVisible(left)&&!left->isEnabled(),"switching away restores another page's existing position-row boundary")&&ok;
        pages->setCurrentIndex(pages->findData("mapthumbnail"));select(editor,0);
        ok=check(editor.currentPage()=="mapthumbnail"&&form->isRowVisible(left)&&left->isEnabled()&&!dirty(editor)&&files(map)==before,"page switches preserve geometry, available map controls and files")&&ok;
        results.append(QJsonObject{{"case","map-control"},{"passed",control}});
    }
    const auto centered = root + "/centered";
    profile(centered); definition(centered);
    put(centered + "/" + windowReference, "[Init]\nWidth=1280\nHeight=720\nAlign=alClient\nKeepAspect=true\n");
    {
        MenuEditorWindow editor;
        if (!open(editor, centered)) return false;
        const auto before = files(centered);
        MenuPreviewWindowCases viewport(editor, {{696,481}});
        viewport.setCurrentIndex(0);
        ok = check(editor.findChild<MenuPreviewCanvas*>()->components.first().rect == QRect(5,115,130,130),
            "custom-window joystick uses Panel's separately rounded centered offset") && ok;
        ok = check(!dirty(editor) && files(centered) == before, "joystick centering preview leaves the design unchanged") && ok;
    }
    if(!output.isEmpty())put(output+"/window-boundaries.json",QJsonDocument(QJsonObject{{"passed",ok},{"cases",results}}).toJson());
    return ok;
}
}

bool testMenuJoystickFixedPage()
{
    bool ok=windowBoundaries();QTemporaryDir temporary;const auto root=temporary.path();put(root+"/resources.ini","[Collection]\nCommonPath=common\n");definition(root+"/common");
    const auto pack=root+"/basic";profile(pack);QJsonArray rows;
    ok=produce(pack,"original","basic",2,rows)&&ok;
    {MenuEditorWindow e;if(!open(e,pack))return false;select(e,1);set(e,"rangeSpin",12000);set(e,"widthSpin",12001);const bool saved=e.saveCurrentPage();ok=check(saved&&numbers(e)[4]==12000&&numbers(e)[2]==12001,"large independent dimensions/range are not clipped")&&ok;}
    const auto broken=root+"/broken";profile(broken);definition(broken);
    put(broken+"/"+entry(),read(broken+"/"+entry()).replace("file=ini/ui/mobile/joystick/joystick.ini","file=ini/ui/mobile/joystick/missing.ini"));
    {MenuEditorWindow e;ok=open(e,broken,"original",false)&&ok;const auto unchanged=files(broken);ok=check(!e.saveCurrentPage()&&files(broken)==unchanged,"missing required joystick is diagnosed without generating a page")&&ok;}
    const auto shared=root+"/shared";profile(shared);put(shared+"/ini/ui/other.menu.ini","[menu]\nname=Other\n[submenu1]\nfile=ini/ui/mobile/joystick/joystick.menu.ini\n");
    {MenuEditorWindow e;ok=open(e,shared,"original",false)&&ok;const auto unchanged=files(shared);ok=check(!e.saveCurrentPage()&&files(shared)==unchanged,"first override of shared fixed aggregate is refused")&&ok;}
    const auto sharedComponent=root+"/shared-component";profile(sharedComponent);
    put(sharedComponent+"/ini/ui/other.menu.ini","[menu]\nname=Other\n[component1]\ntype=Joystick\nname=other\nfile=ini/ui/mobile/joystick/joystick.ini\n");
    {
        MenuEditorWindow e;if(!open(e,sharedComponent))return false;select(e,1);set(e,"leftSpin",44);
        const bool saved=e.saveCurrentPage();const auto privateReference=e.currentDefinition.components[0].file;
        ok=check(saved&&privateReference!="ini/ui/mobile/joystick/joystick.ini"&&read(root+"/common/ini/ui/mobile/joystick/joystick.ini").contains("Left=10"),"shared inherited component is split without changing its consumer")&&ok;
        const auto owned=read(sharedComponent+"/"+privateReference);set(e,"leftSpin",45);
        put(sharedComponent+"/ini/ui/late.menu.ini",QString("[menu]\n[component1]\ntype=Joystick\nname=other\nfile=%1\n").arg(privateReference).toUtf8());
        const bool savedAgain=e.saveCurrentPage();
        ok=check(savedAgain&&e.currentDefinition.components[0].file!=privateReference&&read(sharedComponent+"/"+privateReference)==owned,"save rechecks a newly shared local component and preserves its bytes")&&ok;
    }
    const auto originalCommon=files(root+"/common");ok=check(!originalCommon.isEmpty(),"common input retained")&&ok;
    const auto custom=root+"/custom";profile(custom);definition(custom,false,"[component2]\nname=customDecoration\ntype=Label\nfile=ini/ui/mobile/joystick/decoration.ini\n");
    const QByteArray decoration("[Init]\nLeft=11\nTop=12\nWidth=90\nHeight=20\nText=custom\n; retain custom content\n[Extension]\nUnknown=kept\n");
    put(custom+"/ini/ui/mobile/joystick/decoration.ini",decoration);
    {
        MenuEditorWindow e;if(!open(e,custom))return false;select(e,2);
        ok=check(!e.findChild<QWidget*>("leftSpin")->isEnabled(),"unverified custom roles stay read-only")&&ok;
        select(e,1);set(e,"leftSpin",41);const bool saved=e.saveCurrentPage();
        const auto bytes=read(custom+"/"+e.currentDefinition.components[0].file);
        ok=check(saved&&e.currentDefinition.components.size()==2&&read(custom+"/ini/ui/mobile/joystick/decoration.ini")==decoration&&
            bytes.contains("Bitmap=ignored.png")&&bytes.contains("Stretch=false")&&bytes.contains("Text=ignored text")&&bytes.contains("; preserve original fields")&&bytes.contains("KeepJoystick=yes"),
            "saving real joystick fields preserves ignored fields, comments, extensions and custom components")&&ok;
    }
    {
        QTemporaryDir missing;const auto empty=missing.path();put(empty+"/resources.ini","[Collection]\nCommonPath=common\n");profile(empty+"/pack");
        MenuEditorWindow e;e.setAssetsBasePath(empty+"/pack");auto* pages=e.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("joystick");
        const auto unchanged=files(empty);pages->setCurrentIndex(index);
        ok=check(index>=0&&!e.saveCurrentPage()&&files(empty)==unchanged,"a missing aggregate is diagnosed and cannot create an empty page")&&ok;
    }
    const auto input=qEnvironmentVariable("JXQY_TEST_JOYSTICK_INPUT"),output=qEnvironmentVariable("JXQY_TEST_JOYSTICK_OUTPUT");if(input.isEmpty()||output.isEmpty())return ok;
    if(QFileInfo::exists(output))return check(false,"fresh output is required");const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it)if(!put(output+"/"+it.key(),it.value()))return false;
    const auto ids=QJsonDocument::fromJson(read(input+"/published-scope.json")).array();QJsonArray inventory;rows=QJsonArray();
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto active=output+"/"+folder;const auto context=MenuPageContext::resolve(active);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id)))continue;
        for(const auto& theme:QStringList{"original","qingyu"})
        {
            MenuEditorWindow e;if(!open(e,active,theme))return false;
            const auto source=e.pageSourcePath();QString provider;for(const auto& origin:context.allReadRoots())if(source.startsWith(origin+"/"))provider=context.providers.value(EditorAssetPath::logicalComparisonKey(origin));
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"theme",theme},{"entry",e.pageEntryResource},{"source",source},{"provider",provider},{"window",e.currentDefinition.windowFile},{"component",e.currentDefinition.components[0].file},{"readonly",e.readOnlyReason()}});
        }
    }
    ok=check(inventory.size()==30,"three families/twelve released MODs in both themes have actual source records")&&ok;
    const auto common=output+"/joy-common";profile(common);ok=produce(common,"original","common",6,rows)&&ok;
    const auto legacy=output+"/joy-legacy";profile(legacy,"YYCS");ok=produce(legacy,"original","legacy",1,rows)&&ok;
    const auto qingyu=output+"/joy-qingyu";profile(qingyu,"XJXQY");definition(qingyu,true);QDir().mkpath(qingyu+"/asf/ui/c1");
    QImage base(64,32,QImage::Format_ARGB32),thumb(18,10,QImage::Format_ARGB32);base.fill(QColor(180,40,20));thumb.fill(QColor(20,80,230));base.save(qingyu+"/asf/ui/c1/base.png");thumb.save(qingyu+"/asf/ui/c1/thumb.png");
    ok=produce(qingyu,"qingyu","non-square",2,rows)&&ok;
    const auto half=output+"/joy-half";profile(half);ok=produce(half,"original","missing-thumb",1,rows)&&ok;
    const auto badBase=output+"/joy-invalid-base";profile(badBase);ok=produce(badBase,"original","invalid-base",1,rows)&&ok;
    const auto sharedProduct=output+"/joy-shared";profile(sharedProduct);put(sharedProduct+"/ini/ui/other.menu.ini","[menu]\n[component1]\ntype=Joystick\nname=other\nfile=ini/ui/mobile/joystick/joystick.ini\n");
    ok=produce(sharedProduct,"original","shared-component",1,rows)&&ok;
    const auto provider=output+"/joy-provider";profile(provider,"YYCS");definition(provider);
    const auto shadow=output+"/joy-shadow";profile(shadow,"YYCS","JOY_JOY_PROVIDER",false);definition(shadow);
    {MenuEditorWindow e;ok=open(e,shadow,"original",false)&&ok;const auto unchanged=files(shadow);ok=check(!e.saveCurrentPage()&&files(shadow)==unchanged,"dependency-priority masking refuses ineffective writes")&&ok;}
    for(auto it=frozen.cbegin();it!=frozen.cend();++it)ok=check(read(input+"/"+it.key())==it.value()&&read(output+"/"+it.key())==it.value(),"frozen providers/media and original source remain unchanged")&&ok;
    put(output+"/joystick-inventory.json",QJsonDocument(inventory).toJson());put(output+"/joystick-edits.json",QJsonDocument(rows).toJson());
    QMap<QString,QString> matrix;for(const auto& row:rows){const auto o=row.toObject();matrix[o["pack"].toString()]=QStringList{o["pack"].toString(),output,o["kind"].toString(),o["theme"].toString(),o["entry"].toString(),o["source"].toString(),o["window"].toString(),o["component"].toString(),o["rectangles"].toString()}.join('\t');}
    put(output+"/joystick-matrix.tsv",matrix.values().join('\n').toUtf8()+"\n");return ok;
}
