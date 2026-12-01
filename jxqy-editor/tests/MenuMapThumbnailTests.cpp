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

struct MenuMapThumbnailTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
};

namespace
{
QByteArray bytes(const QString& path) {QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();}
bool put(const QString& path,const QByteArray& data) {QDir().mkpath(QFileInfo(path).path());QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(data)==data.size();}
QMap<QString,QByteArray> files(const QString& root) {QMap<QString,QByteArray> result;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){const auto path=it.next();result[QDir(root).relativeFilePath(path)]=bytes(path);}return result;}
bool check(bool value,const QString& message) {if(!value) std::cerr<<"FAIL U3-B5: "<<message.toStdString()<<std::endl;return value;}
bool dirty(const MenuEditorWindow& editor) {const auto docs=editor.currentProjectDocuments();return !docs.isEmpty()&&docs.first().dirty;}
void input(MenuEditorWindow& editor,const QString& name,const QString& value) {if (auto* edit=editor.findChild<DisplayPropertyEditor*>(name)) { edit->setText(value); QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection); } else if (auto* edit=editor.findChild<QLineEdit*>(name)) { edit->setText(value); QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection); } else { std::cerr << "Missing input: " << name.toStdString(); }}
bool select(MenuEditorWindow& editor,const QString& name)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(int i=0;i<tree->topLevelItemCount();++i) if(tree->topLevelItem(i)->text(1)==name) {tree->setCurrentItem(tree->topLevelItem(i));return true;}
    return false;
}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& theme)
{
    if(!editor.setAssetsBasePath(pack)) return false;
    auto* themes=editor.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("mapthumbnail");
    if(!check(index>=0,"production selector contains fixed map page")) return false;
    pages->setCurrentIndex(index);
    return check(editor.currentPage()=="mapthumbnail"&&editor.readOnlyReason().isEmpty(),"map page opens: "+editor.readOnlyReason());
}
QString reference(const QString& entry,const QString& name)
{
    INIFileEditor ini;ini.loadFromFile(entry.toStdString());if(name=="window") return QString::fromStdString(ini.get("menu","window"));
    for(int i=1;i<100;++i) {const auto section="component"+std::to_string(i);if(ini.get(section,"name")==name.toStdString()) return QString::fromStdString(ini.get(section,"file"));}
    return {};
}
void fixture(const QString& root)
{
    put(root+"/game_profile.ini",QString("[Game]\nId=MAP_TEST_%1\n[UI]\nProfile=JXQY2\nPreferLocal=1\n").arg(QFileInfo(root).fileName()).toUtf8());
    put(root+"/ini/ui/mapthumbnail/mapthumbnail.menu.ini","[menu]\nname=MapThumbnailMenu\nwindow=ini/ui/mapthumbnail/window.ini\n[component1]\nname=thumbnailContainer\ntype=ImageContainer\nfile=ini/ui/mapthumbnail/thumb.ini\n[component2]\nname=mapNameLabel\ntype=Label\nfile=ini/ui/mapthumbnail/name.ini\n[component3]\nname=closeButton\ntype=Button\nfile=ini/ui/mapthumbnail/close.ini\n[component4]\nname=authorNote\ntype=Label\nfile=ini/ui/mapthumbnail/custom.ini\n");
    put(root+"/ini/ui/mapthumbnail/window.ini","[Init]\n; keep window defaults\nWidth=640\nHeight=480\nAlign=alCenter\nFitToWindow=\nWindowMargin=\nWindowVerticalMargin=\nUnknownMapWindow=keep\n");
    put(root+"/ini/ui/mapthumbnail/thumb.ini","[Init]\nLeft=30\nTop=40\nWidth=400\nHeight=280\nStretch=false\nImage=ignored-map.png\n");
    put(root+"/ini/ui/mapthumbnail/name.ini","[Init]\nLeft=20\nTop=10\nWidth=200\nHeight=24\nText=HIDDEN_MAP_NAME\nFont=18\n");
    put(root+"/ini/ui/mapthumbnail/close.ini","[Init]\n; keep shared close comment\nLeft=520\nTop=400\nWidth=40\nHeight=30\nStretch=\nUnknownMapClose=keep\n");
    put(root+"/ini/ui/mapthumbnail/custom.ini","[Init]\nLeft=2\nTop=2\nWidth=80\nHeight=20\nText=KEEP_CUSTOM\nUnknownExtension=keep\n");
}
QString rectangle(const QRect& r) {return QString("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());}

bool edit(const QString& pack,const QString& theme,int rounds,const QString& caseName,QJsonArray& authored)
{
    bool ok=true;QString previous;int count=-1;
    const auto layout=MenuPageContext::resolve(pack).mapThumbnailLayout(theme);
    const QString role=layout=="yycs-derived"?"closeButton":"thumbnailContainer";
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow editor;if(!open(editor,pack,theme)) return false;
        const auto before=files(pack);const auto history=MenuMapThumbnailTestAccess::history(editor);
        select(editor,"mapNameLabel");
        ok=check(!editor.findChild<QWidget*>("textEdit")->isEnabled()&&!editor.findChild<QWidget*>("leftSpin")->isEnabled(),"map name is hidden and has no author-editable properties")&&ok;
        select(editor,"thumbnailContainer");
        ok=check(!editor.findChild<QWidget*>("imageEdit")->isEnabled()&&!editor.findChild<QWidget*>("stretchCheck")->isEnabled()
            &&editor.findChild<QWidget*>("widthSpin")->isEnabled()==(layout!="yycs-derived"),"dynamic image/stretch are readonly; only YY derived geometry is locked")&&ok;
        input(editor,"imageEdit","must-not-save.png");
        for(const char* slot:{"onAddComponent","onAddSubMenu","onRemoveComponent","onComponentMovedUp","onComponentMovedDown"}) QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
        MenuEditorWindow::BagGridSettings grid;
        ok=check(!editor.applyBagGrid(grid)&&!dirty(editor)&&history==MenuMapThumbnailTestAccess::history(editor)&&before==files(pack),"map fixed structure/image and bag-grid bypasses leave document and files unchanged")&&ok;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto viewports=std::make_unique<MenuPreviewWindowCases>(editor);
        auto* canvas=editor.findChild<MenuPreviewCanvas*>();auto* result=editor.findChild<QLabel*>("conversationLayoutResult");
        for(int state=0;state<states->count();++state) for(const QSize size:{QSize(640,480),QSize(1280,720),QSize(960,540)})
        {
            states->setCurrentIndex(state);viewports->setCurrentIndex(viewports->findData(size));
            for(const auto& component:canvas->components)
            {
                if(component.name=="mapNameLabel") ok=check(!component.visible,"map name never appears in any preview state")&&ok;
                if(component.name=="closeButton") ok=check(component.visible,"map states never hide the configured close role")&&ok;
            }
            if(state>0)
            {
                const auto id=canvas->getSelectedComponent();canvas->componentMoved(id,999,998);canvas->componentResized(id,999,998,99,98);
            }
            ok=check(!dirty(editor)&&history==MenuMapThumbnailTestAccess::history(editor)&&before==files(pack),"map state/viewport/read-only canvas changes do not save or enter history")&&ok;
        }
        states->setCurrentIndex(0);select(editor,role);
        auto* left=editor.findChild<QSpinBox*>("leftSpin");const int newLeft=left->value()+2;left->setValue(newLeft);
        auto* undo=editor.findChild<QAction*>("menuEditorUndoAction");auto* redo=editor.findChild<QAction*>("menuEditorRedoAction");
        undo->trigger();ok=check(!dirty(editor),"map Undo returns to the savepoint")&&ok;redo->trigger();select(editor,role);
        auto* width=editor.findChild<QSpinBox*>("widthSpin");const int newWidth=width->value()+(round==0?4:0);if(round==0) width->setValue(newWidth);
        if(round==0)
        {
            if(role!="closeButton") {select(editor,"closeButton");auto* top=editor.findChild<QSpinBox*>("topSpin");top->setValue(top->value()+1);}
            if(editor.findChild<QWidget*>("runtime_backgroundcolor")->isEnabled())
            {input(editor,"runtime_backgroundcolor","20,60,100,180");editor.findChild<QSpinBox*>("labelFontSpin")->setValue(20);}
            auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
            if(caseName=="yycs")
            {input(editor,"runtime_scale","1.25");input(editor,"runtime_fittowindow","true");input(editor,"runtime_windowmargin","24");input(editor,"runtime_windowverticalmargin","96");input(editor,"runtime_keepaspect","true");}
            if(caseName=="qingyu")
            {auto* align=editor.findChild<QComboBox*>("menuWindowAlignCombo");align->setCurrentIndex(align->findData("alClient"));input(editor,"runtime_keepaspect","true");}
            const QString margin=editor.findChild<DisplayPropertyEditor*>("runtime_windowmargin")->text();const auto pending=MenuMapThumbnailTestAccess::history(editor);
            input(editor,"runtime_windowmargin","-1");ok=check(pending==MenuMapThumbnailTestAccess::history(editor),"invalid map margin rejected before document/history change")&&ok;input(editor,"runtime_windowmargin",margin);
        }
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&editor.pageSourcePath()==editor.pageTargetPath(),"map production save creates effective local entry and refreshes source")&&ok;
        const QString entry=editor.pageTargetPath(),ref=reference(entry,role);INIFileEditor saved;saved.loadFromFile((pack+"/"+ref).toStdString());
        if(caseName=="yycs")
        {
            INIFileEditor savedWindow;savedWindow.loadFromFile(MenuPageContext::resolve(pack).readable(reference(entry,"window")).toStdString());
            ok=check(savedWindow.get("Init","FitToWindow")=="true"&&savedWindow.get("Init","WindowMargin")=="24"
                &&savedWindow.get("Init","WindowVerticalMargin")=="96","window fitting inputs survive production serialization")&&ok;
        }
        ok=check(saved.getInteger("Init","Left")==newLeft&&saved.getInteger("Init","Width")==newWidth,"saved map inputs read back without writing expanded geometry")&&ok;
        const int fileCount=files(pack).size();if(round>0) ok=check(previous==ref&&count==fileCount,"six map reopen saves retain independent reference and file count")&&ok;previous=ref;count=fileCount;
        QStringList geometry;
        const auto savedHistory=MenuMapThumbnailTestAccess::history(editor);const auto savedFiles=files(pack);
        for(const QSize size:{QSize(640,480),QSize(1280,720),QSize(960,540)})
        {
            viewports->setCurrentIndex(viewports->findData(size));
            geometry.append(rectangle(result->property("mapThumbnailPanel").toRect())+","+rectangle(result->property("mapThumbnailEffective").toRect())+","+rectangle(result->property("mapThumbnailClose").toRect()));
            const QString shots=qEnvironmentVariable("JXQY_TEST_MAP_THUMBNAIL_PREVIEW_DIRECTORY");
            if(round==0&&!shots.isEmpty())
            {
                QDir().mkpath(shots);
                for(int state=1;state<states->count();++state)
                {states->setCurrentIndex(state);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=check(image.save(shots+"/"+caseName+"-"+QString::number(size.width())+"-"+QString::number(state)+".png"),"save authored map Qt evidence")&&ok;}
            }
        }
        ok=check(!dirty(editor)&&savedHistory==MenuMapThumbnailTestAccess::history(editor)&&savedFiles==files(pack),"authored map preview preserves saved history and disk")&&ok;
        authored.append(QJsonObject{{"pack",pack},{"collection",QFileInfo(pack).path()},{"case",caseName},{"theme",theme},{"layout",layout},{"entry",MenuPageContext::resolve(pack).resource("mapthumbnail",theme)},
            {"role",role},{"reference",ref},{"window",reference(entry,"window")},{"left",newLeft},{"width",newWidth},{"files",fileCount},{"geometry",geometry.join(';')}});
    }
    MenuEditorWindow reopened;return open(reopened,pack,theme)&&ok;
}


bool alignmentBackgrounds(const QString& root)
{
    struct Case {const char* align;bool stretch;bool fill;};
    const QList<Case> cases={{"alClient",false,true},{"1",false,true},{"0x1",false,true},{"alNone",false,false},{"alNone",true,true}};
    QJsonArray results;bool ok=true;int index=0;
    const auto sample=[](MenuPreviewCanvas* canvas,QImage& image)
    {
        image=QImage(canvas->size(),QImage::Format_ARGB32);image.fill(Qt::transparent);canvas->render(&image);
        QTransform composition;
        if(canvas->aspectFitViewport.isValid())
        {
            const double ratio=qMin(double(canvas->aspectFitViewport.width())/canvas->menuRect.width(),double(canvas->aspectFitViewport.height())/canvas->menuRect.height());
            composition.translate((canvas->aspectFitViewport.width()-qRound(canvas->menuRect.width()*ratio))/2,
                (canvas->aspectFitViewport.height()-qRound(canvas->menuRect.height()*ratio))/2);composition.scale(ratio,ratio);
        }
        const QPoint position=composition.map(QPoint(203,103));
        const QPoint point(20+qRound((position.x()-canvas->worldBounds.left())*canvas->getScaleFactor()),
            20+qRound((position.y()-canvas->worldBounds.top())*canvas->getScaleFactor()));
        return image.pixelColor(point);
    };
    for(const auto& value:cases)
    {
        const QString pack=root+"/case-"+QString::number(index++);fixture(pack);
        put(pack+"/ini/ui/mapthumbnail/window.ini",QByteArray("[Init]\n; preserve alignment spelling\nWidth=640\nHeight=480\nAlign=")+value.align+"\nStretch="+(value.stretch?"true":"false")+"\nImage=bmp/ui/alignment.png\n");
        QDir().mkpath(pack+"/bmp/ui");QImage pattern(64,48,QImage::Format_ARGB32);pattern.fill(QColor(180,40,20));pattern.save(pack+"/bmp/ui/alignment.png");
        MenuEditorWindow editor;if(!open(editor,pack,"original")) return false;
        auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");
        auto* canvas=editor.findChild<MenuPreviewCanvas*>();const auto before=files(pack);const auto history=MenuMapThumbnailTestAccess::history(editor);
        viewport->setCurrentIndex(viewport->findData(QSize(640,480)));states->setCurrentIndex(2);states->setCurrentIndex(0);
        viewport->setCurrentIndex(viewport->findData(QSize(1280,720)));QImage image;const auto color=sample(canvas,image);
        // Outside an unstretched image the game-window preview shows its new neutral backdrop.
        const auto expected=value.fill?QColor(180,40,20):QColor(20,23,27);
        ok=check(color==expected,QString("Align=%1 Stretch=%2 actual background pixels %3 expected %4").arg(value.align).arg(value.stretch).arg(color.name(),expected.name()))&&ok;
        ok=check(!dirty(editor)&&before==files(pack)&&history==MenuMapThumbnailTestAccess::history(editor),"alignment viewport/state output preserves disk, dirty and history")&&ok;
        select(editor,"closeButton");auto* left=editor.findChild<QSpinBox*>("leftSpin");left->setValue(left->value()+1);
        ok=check(editor.saveCurrentPage()&&!dirty(editor),"alignment background case saves an unrelated allowed field")&&ok;
        const QString target=editor.pageTargetPath();INIFileEditor ini;ini.loadFromFile(MenuPageContext::resolve(pack).readable(reference(target,"window")).toStdString());
        ok=check(ini.get("Init","Align")==value.align&&ini.get("Init","Stretch")==std::string(value.stretch?"true":"false"),"ordinary save preserves original Align spelling and explicit Stretch")&&ok;
        MenuEditorWindow reopened;if(!open(reopened,pack,"original")) return false;auto reViewport=std::make_unique<MenuPreviewWindowCases>(reopened);
        reViewport->setCurrentIndex(reViewport->findData(QSize(1280,720)));QImage reopenedImage;
        ok=check(sample(reopened.findChild<MenuPreviewCanvas*>(),reopenedImage)==expected&&!dirty(reopened),"alignment background pixels survive production save and reopening")&&ok;
        const QString output=qEnvironmentVariable("JXQY_TEST_MAP_THUMBNAIL_ALIGNMENT_DIRECTORY");
        if(!output.isEmpty())
        {
            QDir().mkpath(output);const auto prefix=output+"/case-"+QString::number(index);
            ok=check(image.save(prefix+"-before-save.png")&&reopenedImage.save(prefix+"-reopened.png"),"save actual background regression frames")&&ok;
            const auto saved=files(pack);for(auto it=saved.cbegin();it!=saved.cend();++it) ok=put(output+"/saved-case-"+QString::number(index)+"/"+it.key(),it.value())&&ok;
        }
        results.append(QJsonObject{{"align",value.align},{"stretch",value.stretch},{"actual",color.name()},{"expected",expected.name()},{"originalAlignPreserved",ini.get("Init","Align")==value.align}});
    }
    const QString output=qEnvironmentVariable("JXQY_TEST_MAP_THUMBNAIL_ALIGNMENT_DIRECTORY");if(!output.isEmpty()) put(output+"/alignment-results.json",QJsonDocument(results).toJson());
    return ok;
}

bool localSafety(const QString& root)
{
    fixture(root);const auto window=bytes(root+"/ini/ui/mapthumbnail/window.ini"),source=bytes(root+"/ini/ui/mapthumbnail/close.ini"),custom=bytes(root+"/ini/ui/mapthumbnail/custom.ini");
    const QByteArray witness="[menu]\n[component1]\nname=otherClose\ntype=Button\nfile=ini/ui/mapthumbnail/close.ini\n";put(root+"/ini/ui/witness/witness.menu.ini",witness);
    bool ok=true;QJsonArray records;ok=edit(root,"original",1,"local",records)&&ok;
    const QString entry=root+"/ini/ui/mapthumbnail/mapthumbnail.menu.ini",ref=reference(entry,"closeButton");
    const auto copy=bytes(root+"/"+ref);INIFileEditor saved;saved.loadFromFile((root+"/"+ref).toStdString());
    ok=check(bytes(root+"/ini/ui/mapthumbnail/window.ini")==window&&bytes(root+"/ini/ui/mapthumbnail/close.ini")==source&&bytes(root+"/ini/ui/mapthumbnail/custom.ini")==custom
        &&bytes(root+"/ini/ui/witness/witness.menu.ini")==witness&&copy.contains("; keep shared close comment")&&copy.contains("UnknownMapClose=keep")&&saved.hasKey("Init","Stretch")&&saved.get("Init","Stretch").empty(),"map COW preserves shared consumer, blank defaults, comments, custom and untouched window")&&ok;
    MenuEditorWindow editor;if(!open(editor,root,"original")||!select(editor,"closeButton")) return false;editor.findChild<QSpinBox*>("leftSpin")->setValue(530);
    const auto original=bytes(entry);QFile::remove(entry);QDir().mkdir(entry);const auto blocked=files(root);const auto history=MenuMapThumbnailTestAccess::history(editor);QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor) box->accept();});timer.start(5);
    ok=check(!editor.saveCurrentPage()&&dirty(editor)&&history==MenuMapThumbnailTestAccess::history(editor)&&blocked==files(root),"map save failure retains edits/history and no partial output")&&ok;
    timer.stop();QDir().rmdir(entry);put(entry,original);return check(editor.saveCurrentPage()&&!dirty(editor),"map save recovers after restoring only its blocked target")&&ok;
}
}

bool testMenuMapThumbnailPage()
{
    bool ok=true;QTemporaryDir temporary;const QString root=temporary.path();
    ok=localSafety(root+"/local")&&ok;
    ok=alignmentBackgrounds(root+"/alignment")&&ok;
    fixture(root+"/missing");QFile::remove(root+"/missing/ini/ui/mapthumbnail/thumb.ini");
    {MenuEditorWindow editor;editor.setAssetsBasePath(root+"/missing");editor.selectPage("mapthumbnail");ok=check(!editor.readOnlyReason().isEmpty()&&!dirty(editor),"missing expected thumbnail is diagnosed without repairing structure")&&ok;}
    const QString inputRoot=qEnvironmentVariable("JXQY_TEST_MAP_THUMBNAIL_INPUT"),output=qEnvironmentVariable("JXQY_TEST_MAP_THUMBNAIL_OUTPUT");if(inputRoot.isEmpty()||output.isEmpty()) return ok;
    if(QFileInfo::exists(output)) return check(false,"preserve existing output and choose a fresh directory");
    const auto frozen=files(inputRoot);for(auto it=frozen.cbegin();it!=frozen.cend();++it) if(!put(output+"/"+it.key(),it.value())) return false;
    QJsonArray inventory,authored;const auto ids=QJsonDocument::fromJson(bytes(inputRoot+"/published-scope.json")).array();
    for(const QString& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const QString pack=output+"/"+folder;const auto context=MenuPageContext::resolve(pack);
        if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id))) continue;
        for(const QString& theme:QStringList{"original","qingyu"})
        {
            QJsonArray sources;const QString resource=context.resource("mapthumbnail",theme),entry=context.source("mapthumbnail",theme);INIFileEditor menu;menu.loadFromFile(entry.toStdString());
            const auto source=[&](const QString& role,const QString& type,const QString& file)
            {const QString path=context.readable(file);QString provider;for(const auto& r:context.readRoots) if(QDir::cleanPath(path).startsWith(QDir::cleanPath(r)+"/")) provider=context.providers.value(EditorAssetPath::logicalComparisonKey(r));sources.append(QJsonObject{{"role",role},{"type",type},{"file",file},{"source",path},{"provider",provider}});};
            source("window","Panel",QString::fromStdString(menu.get("menu","window")));
            for(int i=1;;++i) {const auto section="component"+std::to_string(i);const auto type=menu.get(section,"type");if(type.empty()) break;source(QString::fromStdString(menu.get(section,"name")),QString::fromStdString(type),QString::fromStdString(menu.get(section,"file")));}
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"uiBase",QString::fromStdString(context.manifest.uiBaseId)},
                {"theme",theme},{"qingyu",context.qingyu(theme)},{"layout",context.mapThumbnailLayout(theme)},{"baseEntry",context.mapThumbnailBaseResource()},{"entry",resource},{"source",entry},{"roots",QJsonArray::fromStringList(context.readRoots)},{"fields",sources}});
        }
    }
    ok=check(inventory.size()==30,"map inventory covers three families and twelve released MODs, both themes")&&ok;
    const auto make=[&](const QString& collection,const QString& name,const QString& profile,const QString& base)
    {
        const QString pack=collection+"/map-"+name;put(pack+"/game_profile.ini",("[Game]\nId=MAP_"+name.toUpper().replace('-','_')+"\n[Resource]\nDependencyId="+base+"\n[UI]\nProfile="+profile+"\nBaseId="+base+"\nPreferLocal=1\n").toUtf8());return pack;
    };
    for(const QString& family:QStringList{"JXQY2","YYCS","XJXQY"})
    {const QString name=family=="JXQY2"?"jxqy2":family=="YYCS"?"yycs":"xjxqy";ok=edit(make(output,name,family,family),"original",family=="JXQY2"?6:1,name,authored)&&ok;}
    ok=edit(make(output,"qingyu","JXQY2","JXQY2"),"qingyu",1,"qingyu",authored)&&ok;
    const QString profileFallback=make(output,"profile-fallback","YYCS","JXQY2");const auto pf=MenuPageContext::resolve(profileFallback);
    ok=check(pf.mapThumbnailBaseResource().contains("mapthumbnail/")&&pf.mapThumbnailLayout("original")=="yycs-derived","profile candidate absence falls back before theme without changing layout feature")&&ok;
    ok=edit(profileFallback,"original",1,"profile-fallback",authored)&&ok;
    const QString overridePack=make(output,"ui-override","XJXQY","YYCS");ok=edit(overridePack,"original",1,"ui-override",authored)&&ok;
    const QString fallback=output+"/fallback-collection";const auto yy=MenuPageContext::resolve(output+"/yycs");
    QSet<QString> copied;for(const QString& provider:yy.allReadRoots())
    {
        if(copied.contains(provider)) continue;copied.insert(provider);const QString relative=QDir(output).relativeFilePath(provider);
        if(relative.startsWith("../")) return false;const auto data=files(provider);for(auto it=data.cbegin();it!=data.cend();++it) if(!put(fallback+"/"+relative+"/"+it.key(),it.value())) return false;
    }
    put(fallback+"/engine/font/font.ttf",bytes(output+"/engine/font/font.ttf"));put(fallback+"/resources.ini",bytes(output+"/resources.ini"));
    const QString candidate=fallback+"/common/ini/ui/qingyu/littlemap/littlemap.menu.ini";ok=check(QFile::remove(candidate),"remove only copied Qingyu aggregate for controlled fallback fixture")&&ok;
    const QString fallbackPack=make(fallback,"qingyu-fallback","YYCS","YYCS");const auto fc=MenuPageContext::resolve(fallbackPack);
    ok=check(fc.qingyu("qingyu")&&fc.resource("mapthumbnail","qingyu")==fc.mapThumbnailBaseResource()&&fc.mapThumbnailLayout("qingyu")=="qingyu","effective Qingyu fallback uses original aggregate but skips original YY expansion")&&ok;
    ok=edit(fallbackPack,"qingyu",1,"qingyu-fallback",authored)&&ok;
    for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=check(bytes(inputRoot+"/"+it.key())==it.value()&&bytes(output+"/"+it.key())==it.value(),"map editing leaves frozen input and all providers unchanged")&&ok;
    put(output+"/map-thumbnail-inventory.json",QJsonDocument(inventory).toJson());put(output+"/map-thumbnail-edits.json",QJsonDocument(authored).toJson());
    QMap<QString,QString> matrix;for(const auto& row:authored){const auto v=row.toObject();const QString pack=v["pack"].toString();matrix[pack]=QStringList{pack,v["collection"].toString(),v["case"].toString(),v["theme"].toString(),v["layout"].toString(),v["entry"].toString(),v["role"].toString(),v["reference"].toString(),v["window"].toString(),v["geometry"].toString()}.join('\t');}
    put(output+"/map-thumbnail-matrix.tsv",matrix.values().join('\n').toUtf8()+"\n");return ok;
}
