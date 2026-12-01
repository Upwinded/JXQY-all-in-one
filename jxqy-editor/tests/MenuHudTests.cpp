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

struct MenuHudTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
};

namespace
{
QByteArray bytes(const QString& p) {QFile f(p);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
bool put(const QString& p,const QByteArray& data) {QDir().mkpath(QFileInfo(p).path());QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}
QMap<QString,QByteArray> files(const QString& root) {QMap<QString,QByteArray> result;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){const auto p=it.next();result[QDir(root).relativeFilePath(p)]=bytes(p);}return result;}
bool check(bool value,const QString& message) {if(!value) std::cerr<<"FAIL U3-B4: "<<message.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& e) {return e.currentProjectDocuments().first().dirty;}
void input(MenuEditorWindow& e,const QString& name,const QString& value) {auto* w=e.findChild<DisplayPropertyEditor*>(name);w->setText(value);QMetaObject::invokeMethod(w,"editingFinished",Qt::DirectConnection);}
bool select(MenuEditorWindow& e,const QString& name)
{
    auto* tree=e.findChild<QTreeWidget*>("componentTree");for(int i=0;i<tree->topLevelItemCount();++i) if(tree->topLevelItem(i)->text(1)==name){tree->setCurrentItem(tree->topLevelItem(i));return true;}return false;
}
bool open(MenuEditorWindow& e,const QString& pack,const QString& page,const QString& theme)
{
    if(!e.setAssetsBasePath(pack)) return false;
    auto* themes=e.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=e.findChild<QComboBox*>("menuPageCombo");if(pages->findData(page)<0) return check(false,"page missing: "+page);
    pages->setCurrentIndex(pages->findData(page));return check(e.currentPage()==page&&e.readOnlyReason().isEmpty(),page+" "+e.readOnlyReason());
}
QString reference(const QString& entry,const QString& role)
{
    INIFileEditor ini;ini.loadFromFile(entry.toStdString());
    for(int i=1;i<100;++i) {const auto s="component"+std::to_string(i);if(ini.get(s,"name")==role.toStdString()) return QString::fromStdString(ini.get(s,"file"));}return {};
}
void fixture(const QString& pack,const QString& family,const QByteArray& features={})
{
    put(pack+"/game_profile.ini","[Game]\nId="+QFileInfo(pack).fileName().toUtf8()+"\n[UI]\nProfile="+family.toUtf8()+"\nPreferLocal=1\n"+features);
    for(const QString& page:QStringList{"top","bottom","column"})
    {
        QByteArray menu="[menu]\nwindow=ini/ui/"+page.toUtf8()+"/window.ini\n";QStringList names;
        if(page=="top") names={"equipBtn","goodsBtn","notesBtn","optionBtn"};
        if(page=="bottom") names={"goodsItem1","goodsItem2","goodsItem3","magicItem1","magicItem2","magicItem3","magicItem4","magicItem5"};
        if(page=="column") names={"columnLife","columnThew","columnMana"};
        for(int i=0;i<names.size();++i)
        {
            const QString file="ini/ui/"+page+"/"+names[i]+".ini";
            menu+="[component"+QByteArray::number(i+1)+"]\nname="+names[i].toUtf8()+"\ntype="+(page=="top"?QByteArray("CheckBox"):page=="bottom"?QByteArray("Item"):QByteArray("ColumnImage"))+"\nfile="+file.toUtf8()+"\n";
            put(pack+"/"+file,"[Init]\n; HUD author comment\nUnknownHud=keep\nStretch=\nLeft="+QByteArray::number(12+i*26)+"\nTop=3\nWidth=24\nHeight=20\nFont=18\n");
        }
        put(pack+"/ini/ui/"+page+"/"+page+".menu.ini",menu);put(pack+"/ini/ui/"+page+"/window.ini","[Init]\nWidth=300\nHeight=45\nAlign=alBottomCenter\n");
    }
}
bool testHudClientBackground(const QString& pack)
{
    fixture(pack, "YYCS");
    QDir().mkpath(pack + "/bmp/ui");
    QImage background(64, 48, QImage::Format_ARGB32);
    background.fill(QColor(180, 40, 20));
    if (!background.save(pack + "/bmp/ui/client.png")) return false;
    bool ok = true;
    for (const auto& alignment : QStringList{"alClient", "1", "0x1"})
    {
        if (!put(pack + "/ini/ui/top/window.ini", "[Init]\nWidth=640\nHeight=480\nAlign=" + alignment.toUtf8()
            + "\nStretch=false\nImage=bmp/ui/client.png\n")) return false;
        const auto before = files(pack);
        MenuEditorWindow editor;
        editor.resize(1200, 800);
        if (!open(editor, pack, "top", "original")) return false;
        editor.show();
        editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(1280);
        editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(720);
        for (int index = 0; index < 5; ++index) QApplication::processEvents();
        editor.findChild<QPushButton*>("menuPreviewActualSize")->click();
        for (int index = 0; index < 5; ++index) QApplication::processEvents();
        auto* canvas = editor.findChild<MenuPreviewCanvas*>();
        QImage image(canvas->size(), QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        canvas->render(&image);
        ok = check(canvas->menuRect.size() == QSize(1280, 720)
            && image.pixelColor(QPoint(620, 320)) == QColor(180, 40, 20),
            "HUD full-window background stretches for textual and numeric alClient: " + alignment) && ok;
        ok = check(!dirty(editor) && files(pack) == before, "HUD viewport preview preserves author files") && ok;
        editor.close();
    }
    {
        MenuEditorWindow editor;
        editor.resize(1200, 800);
        if (!open(editor, pack, "top", "original") || !select(editor, "goodsBtn")) return false;
        editor.show();
        for (int index = 0; index < 5; ++index) QApplication::processEvents();
        auto* text = editor.findChild<QLineEdit*>("textEdit");
        ok = check(text->isVisible() && text->isEnabled(), "HUD checkbox exposes its static caption") && ok;
        text->setText(QString::fromUtf8("行囊"));
        editor.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        editor.findChild<QSpinBox*>("menuPreviewWidth")->setValue(1280);
        editor.findChild<QSpinBox*>("menuPreviewHeight")->setValue(720);
        editor.findChild<QTreeWidget*>("componentTree")->setCurrentItem(editor.findChild<QTreeWidget*>("componentTree")->topLevelItem(0));
        for (int index = 0; index < 5; ++index) QApplication::processEvents();
        editor.findChild<QPushButton*>("menuPreviewActualSize")->click();
        auto* canvas = editor.findChild<MenuPreviewCanvas*>();
        for (int state = 0; state < 3; ++state)
        {
            editor.findChild<QComboBox*>("menuPreviewButtonState")->setCurrentIndex(state);
            QImage image(canvas->size(), QImage::Format_ARGB32);
            image.fill(Qt::transparent); canvas->render(&image);
            ok = check(image.pixelColor(QPoint(97, 25)) == (state ? QColor(36,77,67) : QColor(238,227,197)),
                "HUD caption without an image paints the runtime checkbox style in every button state") && ok;
        }
        ok = check(editor.saveCurrentPage(), "HUD checkbox caption saves through its production page") && ok;
        editor.close();
        MenuEditorWindow reopened;
        if (!open(reopened, pack, "top", "original") || !select(reopened, "goodsBtn")) return false;
        ok = check(reopened.findChild<QLineEdit*>("textEdit")->text() == QString::fromUtf8("行囊"),
            "HUD checkbox caption survives destruction and reopening") && ok;
    }
    return ok;
}
bool prepareInput(const QString& seed,const QString& target,const QString& formal)
{
    if(QFileInfo::exists(target)) return check(QFileInfo::exists(target+"/hud-input-provenance.json"),"input preparation was incomplete; preserve it and select a new evidence directory");
    const auto frozen=files(seed);for(auto it=frozen.cbegin();it!=frozen.cend();++it) if(!put(target+"/"+it.key(),it.value())) return false;
    QJsonArray provenance;QSet<QString> copied;
    const auto copy=[&](const QString& source)
    {
        const QString relative=QDir(formal).relativeFilePath(source);if(relative.startsWith("../")||copied.contains(source)) return;
        const auto data=bytes(source);if(!put(target+"/"+relative,data)) return;
        copied.insert(source);provenance.append(QJsonObject{{"source",source},{"target",relative},{"sha256",QString(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex())}});
    };
    const auto ids=QJsonDocument::fromJson(bytes(seed+"/published-scope.json")).array();
    for(const auto& folder:QDir(seed).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        if(!QFileInfo::exists(seed+"/"+folder+"/game_profile.ini")) continue;
        INIFileEditor identity;identity.loadFromFile((seed+"/"+folder+"/game_profile.ini").toStdString());
        if(!ids.contains(QString::fromStdString(identity.get("Game","Id")))) continue;
        const auto context=MenuPageContext::resolve(formal+"/"+folder);if(!check(context.valid,"prepare formal context "+folder+": "+context.problem)) return false;
        // MenuController instantiates the fixed menu set. Copy those UI definitions, and resolve their media through the same catalog context.
        for(const QString& root:context.readRoots)
        {
            QDirIterator it(root+"/ini/ui",QStringList{"*.ini"},QDir::Files,QDirIterator::Subdirectories);
            while(it.hasNext())
            {
                const QString path=it.next();copy(path);INIFileEditor ini;ini.loadFromFile(path.toStdString());
                for(const auto& key:std::vector<std::string>{"Image","Bitmap","BackImage1","BackImage2","Sound"})
                {
                    QString resource;if(!EditorAssetPath::normalizeResourcePath(QString::fromStdString(ini.get("Init",key)),resource)) continue;
                    const QString media=context.readable(resource);if(!media.isEmpty()) copy(media);
                }
            }
        }
    }
    return put(target+"/hud-input-provenance.json",QJsonDocument(provenance).toJson());
}
bool edit(const QString& pack,const QString& page,const QString& theme,int rounds,QJsonArray& records)
{
    bool ok=true;QString previous;int count=-1;
    const QString role=page=="bottom"?"goodsItem1":page=="top"?"goodsBtn":"columnLife";
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow e;if(!open(e,pack,page,theme)||!select(e,role)) return false;
        auto* left=e.findChild<QSpinBox*>("leftSpin");auto* width=e.findChild<QSpinBox*>("widthSpin");
        ok=check(left->isEnabled()&&width->isEnabled()&&!e.findChild<QLineEdit*>("nameEdit")->isEnabled(),"known HUD geometry is open, internal role is locked")&&ok;
        if(page=="column") ok=check(!e.findChild<QWidget*>("percentSpin")->isEnabled(),"player percent stays readonly")&&ok;
        if(page=="bottom") ok=check(!e.findChild<QWidget*>("imageEdit")->isEnabled(),"runtime icon field stays readonly")&&ok;
        const auto before=files(pack);auto* undo=e.findChild<QAction*>("menuEditorUndoAction");auto* redo=e.findChild<QAction*>("menuEditorRedoAction");
        const auto unchangedHistory=MenuHudTestAccess::history(e);
        for(const char* slot:{"onAddComponent","onRemoveComponent","onAddSubMenu","onComponentMovedUp","onComponentMovedDown"}) QMetaObject::invokeMethod(&e,slot,Qt::DirectConnection);
        e.findChild<QLineEdit*>("nameEdit")->setText("illegal-renamed-role");
        MenuEditorWindow::BagGridSettings grid;
        ok=check(!e.applyBagGrid(grid)&&!dirty(e)&&unchangedHistory==MenuHudTestAccess::history(e)&&before==files(pack),"HUD public structure/name and bag-array bypasses are refused before changing data")&&ok;
        auto* states=e.findChild<QComboBox*>("toolTipPreviewState");auto viewports=std::make_unique<MenuPreviewWindowCases>(e, QList<QSize>{{640,480},{1280,720},{960,540}});
        for(int state=0;state<states->count();++state) for(int size=0;size<viewports->count();++size)
        {
            states->setCurrentIndex(state);viewports->setCurrentIndex(size);
            if(state>0)
            {
                auto* canvas=e.findChild<MenuPreviewCanvas*>();const auto id=canvas->getSelectedComponent();
                canvas->componentMoved(id,991,992);canvas->componentResized(id,991,992,99,99);canvas->componentPropertyChanged(id,991,992,99,99);
            }
            ok=check(!dirty(e)&&!undo->isEnabled()&&before==files(pack),"HUD preview and readonly canvas signals leave dirty, history and disk unchanged")&&ok;
        }
        states->setCurrentIndex(0);select(e,role);const int newLeft=left->value()+2;left->setValue(newLeft);
        undo->trigger();ok=check(!dirty(e),"HUD undo restores savepoint")&&ok;redo->trigger();
        if(!select(e,role)) return false;
        const int newWidth=width->value()+(round==0?4:0);
        if(round==0)
        {
            width->setValue(newWidth);
            if(page=="bottom") {e.findChild<QSpinBox*>("itemFontSpin")->setValue(17);input(e,"runtime_drawslot","true");}
            if(page=="column")
            {
                auto* horizontal=e.findChild<DisplayPropertyEditor*>("runtime_horizontal");const QString prior=horizontal->text();
                const auto history=MenuHudTestAccess::history(e);input(e,"runtime_horizontal","bad-bool");ok=check(history==MenuHudTestAccess::history(e),"invalid horizontal value is rejected before changing history/document")&&ok;
                input(e,"runtime_horizontal",prior);if(prior=="1"||prior=="true") input(e,"runtime_fillcolor","30,180,70,10");
            }
            if(page=="bottom"&&QFileInfo(pack).fileName()=="hud-qingyu")
            {
                auto* tree=e.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
                auto* align=e.findChild<QComboBox*>("menuWindowAlignCombo");align->setCurrentIndex(align->findData("alClient"));select(e,role);
            }
            if(page=="column"&&select(e,"valueLife"))
            {
                ok=check(!e.findChild<QWidget*>("textEdit")->isEnabled(),"bound HUD text remains runtime-owned while its font is editable")&&ok;
                e.findChild<QSpinBox*>("labelFontSpin")->setValue(19);select(e,role);
            }
        }
        ok=check(e.saveCurrentPage()&&!dirty(e)&&e.pageSourcePath()==e.pageTargetPath(),"production HUD save refreshes local source")&&ok;
        const QString entry=e.pageTargetPath(),ref=reference(entry,role);INIFileEditor saved;saved.loadFromFile((pack+"/"+ref).toStdString());
        ok=check(saved.getInteger("Init","Left")==newLeft,"saved HUD geometry reads back")&&ok;
        ok=check(saved.getInteger("Init","Width")==newWidth,"saved HUD width is the value entered after selecting the restored component")&&ok;
        if(page=="bottom") ok=check(saved.getInteger("Init","Font")==17&&saved.get("Init","DrawSlot")=="true","actual saved quick-slot font/frame properties reach disk")&&ok;
        if(round>0) ok=check(previous==ref&&count==files(pack).size(),"six HUD reopen saves retain file identity/count")&&ok;
        previous=ref;count=files(pack).size();
        QStringList panels;
        for(int size=0;size<viewports->count();++size)
        {
            viewports->setCurrentIndex(size);const QRect panel=e.findChild<QLabel*>("conversationLayoutResult")->property("hudPanel").toRect();
            panels.append(QString("%1,%2,%3,%4").arg(panel.x()).arg(panel.y()).arg(panel.width()).arg(panel.height()));
        }
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",theme},{"role",role},{"reference",ref},{"left",newLeft},{"width",newWidth},{"files",count},{"host",MenuPageContext::resolve(pack).hudColumnHost(theme)},{"panels",panels.join(';')}});
        const QString shots=qEnvironmentVariable("JXQY_TEST_HUD_PREVIEW_DIRECTORY");if(round==0&&!shots.isEmpty())
        {
            const auto history=MenuHudTestAccess::history(e);QDir().mkpath(shots);auto* canvas=e.findChild<MenuPreviewCanvas*>();
            for(int state=1;state<=3;++state) for(int size=0;size<viewports->count();++size)
            {states->setCurrentIndex(state);viewports->setCurrentIndex(size);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=check(image.save(shots+"/"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(state)+"-"+QString::number(size)+".png"),"save authored Qt HUD frame")&&ok;}
            ok=check(!dirty(e)&&history==MenuHudTestAccess::history(e),"state preview preserves the existing saved history")&&ok;
        }
    }
    MenuEditorWindow reopened;return open(reopened,pack,page,theme)&&ok;
}

bool testHudColumnRectangles(const QString& pack)
{
    fixture(pack,"JXQY2");
    const QString sourceFile=pack+"/ini/ui/column/columnLife.ini";
    put(sourceFile,"[Init]\nLeft=10\nTop=10\nWidth=20\nHeight=20\nStretch=false\nImage=bar.png\n");
    QImage image(20,40,QImage::Format_RGB32);
    image.fill(Qt::red);
    image.save(pack+"/bar.png");
    MenuEditorWindow editor;
    if(!open(editor,pack,"column","original")||!select(editor,"columnLife")) return false;
    auto* height=editor.findChild<QSpinBox*>("heightSpin");
    auto* stretch=editor.findChild<QCheckBox*>("stretchCheck");
    height->setValue(100);
    stretch->setChecked(true);
    auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");
    auto* canvas=editor.findChild<MenuPreviewCanvas*>();
    const auto currentLife=[&]()
    {
        for(const auto& component:canvas->components) if(component.name=="columnLife") return component;
        return PreviewComponent();
    };
    const auto history=MenuHudTestAccess::history(editor);
    const auto pendingFiles=files(pack);
    bool ok=true;
    for(int state=0;state<states->count();++state)
    {
        states->setCurrentIndex(state);
        ok=check(dirty(editor)&&history==MenuHudTestAccess::history(editor)&&pendingFiles==files(pack),"column state preview preserves pending property edits, history and disk")&&ok;
    }
    states->setCurrentIndex(2);
    const auto life=currentLife();
    ok=check(life.rect.height()==100&&life.stretch&&life.image.size()==QSize(20,40),"production Height/Stretch edits immediately update the column preview")&&ok;

    struct Case
    {
        QString name;
        int imageHeight;
        int targetHeight;
        bool stretch;
        double percent;
        double lag;
        QRect lagSource,lagTarget,fillSource,fillTarget;
    };
    // Fixed rectangles from ColumnImage::onDraw, not the preview's scaling formula.
    const QList<Case> cases={
        {"stretched-lag",40,100,true,.5,.75,{0,10,20,10},{0,25,20,10},{0,20,20,20},{0,50,20,50}},
        {"native-control",40,100,false,.5,.75,{0,10,20,10},{0,10,20,10},{0,20,20,20},{0,20,20,20}},
        {"odd-stretched",7,13,true,.5,.75,{0,2,20,2},{0,4,20,2},{0,4,20,3},{0,7,20,6}},
        {"odd-native",7,13,false,.5,.75,{0,2,20,2},{0,2,20,2},{0,4,20,3},{0,4,20,3}},
        {"empty",40,100,true,0,0,{},{},{0,40,20,0},{0,100,20,0}},
        {"full",40,100,true,1,1,{},{},{0,0,20,40},{0,0,20,100}},
        {"odd-empty",7,13,true,0,0,{},{},{0,7,20,0},{0,13,20,0}},
        {"odd-full",7,13,true,1,1,{},{},{0,0,20,7},{0,0,20,13}}
    };
    MenuPreviewCanvas renderCanvas;
    renderCanvas.setMenuRect({0,0,40,120});
    renderCanvas.setWindowPreviewVisible(false);
    QJsonArray results;
    const QString output=qEnvironmentVariable("JXQY_TEST_HUD_RECT_DIRECTORY");
    if(!output.isEmpty()) QDir().mkpath(output);
    const auto compare=[&](const PreviewComponent& component,const QImage& expected,const QString& name)
    {
        renderCanvas.components={component};
        QImage frame(renderCanvas.size(),QImage::Format_RGB32);
        renderCanvas.render(&frame);
        const QImage actual=frame.copy(20,20,40,120);
        int mismatches=0;
        for(int y=0;y<120;++y) for(int x=0;x<40;++x) if(actual.pixel(x,y)!=expected.pixel(x,y)) ++mismatches;
        results.append(QJsonObject{{"case",name},{"mismatchedPixels",mismatches}});
        if(!output.isEmpty())
        {
            ok=check(actual.save(output+"/"+name+"-actual.png")&&expected.save(output+"/"+name+"-expected.png"),"write column rectangle evidence")&&ok;
        }
        ok=check(mismatches==0,"column destination rectangle pixels: "+name+" (different="+QString::number(mismatches)+")")&&ok;
    };
    for(const auto& test:cases)
    {
        auto component=life;
        component.rect={0,0,20,test.targetHeight};
        component.stretch=test.stretch;
        component.image=QPixmap(20,test.imageHeight);
        component.image.fill(Qt::red);
        component.rawValues["hudpercent"]=QString::number(test.percent);
        component.rawValues["hudlag"]=QString::number(test.lag);
        QImage expected(40,120,QImage::Format_RGB32);
        expected.fill(QColor(48,48,48));
        {
            QPainter painter(&expected);
            if(test.lag>test.percent)
            {
                painter.setOpacity(80.0/255);
                painter.drawPixmap(test.lagTarget,component.image,test.lagSource);
            }
            painter.setOpacity(1);
            painter.drawPixmap(test.fillTarget,component.image,test.fillSource);
        }
        compare(component,expected,test.name);
    }
    auto horizontal=life;
    horizontal.rect={0,0,20,100};horizontal.rawValues["horizontal"]="true";horizontal.color=qRgba(30,180,70,10);
    QImage expected(40,120,QImage::Format_RGB32);expected.fill(QColor(48,48,48));
    {
        QPainter painter(&expected);painter.fillRect(QRect(0,0,20,100),QColor(127,122,94));painter.fillRect(QRect(1,1,18,98),QColor(42,55,46));painter.fillRect(QRect(1,1,9,98),QColor(30,180,70));
    }
    compare(horizontal,expected,"horizontal-control");
    if(!output.isEmpty()) ok=put(output+"/rectangle-results.json",QJsonDocument(results).toJson())&&ok;

    select(editor,"columnLife");height->setValue(13);stretch->setChecked(false);
    ok=check(currentLife().rect.height()==13&&!currentLife().stretch,"later production Height/Stretch edits update the same preview")&&ok;
    ok=check(editor.saveCurrentPage()&&!dirty(editor),"production save retains only author inputs after rectangle preview")&&ok;
    INIFileEditor saved;saved.loadFromFile((pack+"/"+reference(editor.pageTargetPath(),"columnLife")).toStdString());
    if(!output.isEmpty())
    {
        const auto authored=files(pack);
        for(auto it=authored.cbegin();it!=authored.cend();++it) ok=put(output+"/saved-pack/"+it.key(),it.value())&&ok;
    }
    return check(saved.getInteger("Init","Height")==13&&saved.get("Init","Stretch")=="false"&&!saved.hasKey("Init","hudpercent")&&!saved.hasKey("Init","hudlag"),"column source inputs save without transient fill/lag state")&&ok;
}
}

bool testMenuHudPages()
{
    bool ok=true;QTemporaryDir temporary;const QString root=temporary.path();
    ok=testHudColumnRectangles(root+"/rectangles")&&ok;
    ok=testHudClientBackground(root+"/client-background")&&ok;
    fixture(root+"/jx","JXQY2");fixture(root+"/yy","YYCS");fixture(root+"/xx","XJXQY","[Features]\nTopButtonsLayout=false\n");
    fixture(root+"/on","JXQY2","[Features]\nTopButtonsLayout=true\n");fixture(root+"/off","YYCS","[Features]\nTopButtonsLayout=false\nStateEquipIntegratedLayout=false\n");
    const auto jx=MenuPageContext::resolve(root+"/jx"),yy=MenuPageContext::resolve(root+"/yy"),xx=MenuPageContext::resolve(root+"/xx");
    ok=check(!jx.menuPages("original").contains("top")&&jx.hudColumnHost("original")=="bottom-fallback"&&yy.hudColumnHost("original")=="independent"&&xx.hudTopButtons("original"),"HUD instance set follows final feature closure")&&ok;
    ok=check(MenuPageContext::resolve(root+"/on").hudTopButtons("original")&&!MenuPageContext::resolve(root+"/off").hudTopButtons("original"),"explicit valid Features override profile defaults")&&ok;
    put(root+"/jx/ini/ui/bottom/bottom.menu.ini",bytes(root+"/jx/ini/ui/bottom/bottom.menu.ini")+"[submenu1]\nname=decorativeColumn\nfile=ini/ui/column/column.menu.ini\n");
    const auto generic=MenuPageContext::resolve(root+"/jx");ok=check(generic.hudColumnHost("original")=="generic-submenu"&&!generic.menuPages("original").contains("column")&&generic.menuPageForRole("column","original").isEmpty(),"explicit generic submenu is not a dynamic ColumnMenu page")&&ok;
    const QString shared=root+"/yy/ini/ui/top/goodsBtn.ini";
    const QByteArray originalShared=bytes(shared),witness=bytes(root+"/yy/ini/ui/top/top.menu.ini");
    put(root+"/yy/ini/ui/witness/witness.menu.ini",witness);
    QJsonArray records;ok=edit(root+"/yy","top","original",1,records)&&ok;
    const QString authoredFile=root+"/yy/"+reference(root+"/yy/ini/ui/top/top.menu.ini","goodsBtn");
    INIFileEditor preserved;preserved.loadFromFile(authoredFile.toStdString());
    ok=check(authoredFile!=shared&&bytes(shared)==originalShared&&bytes(root+"/yy/ini/ui/witness/witness.menu.ini")==witness
        &&bytes(authoredFile).contains("; HUD author comment")&&bytes(authoredFile).contains("UnknownHud=keep")
        &&preserved.hasKey("Init","Stretch")&&preserved.get("Init","Stretch").empty(),"local shared consumer, comment, unknown and untouched blank key survive HUD COW")&&ok;
    {
        MenuEditorWindow e;if(!open(e,root+"/yy","top","original")||!select(e,"goodsBtn")) return false;
        e.findChild<QSpinBox*>("leftSpin")->setValue(e.findChild<QSpinBox*>("leftSpin")->value()+1);
        const auto history=MenuHudTestAccess::history(e);const QString entry=e.pageTargetPath();const auto original=bytes(entry);
        QFile::remove(entry);QDir().mkdir(entry);const auto blocked=files(root+"/yy");int dialogs=0;QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,[&]()
        {for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&e) {++dialogs;box->accept();}});timer.start(5);
        ok=check(!e.saveCurrentPage()&&dirty(e)&&history==MenuHudTestAccess::history(e)&&blocked==files(root+"/yy"),"controlled HUD save failure writes no partial output and retains edit/history")&&ok;
        timer.stop();QDir().rmdir(entry);put(entry,original);
        std::cout<<"U3-B4 controlled save failure: handled own message boxes="<<dialogs<<std::endl;
        ok=check(e.saveCurrentPage()&&!dirty(e),"HUD failed save recovers after restoring only the owned blocked target")&&ok;
    }
    fixture(root+"/missing","YYCS");QFile::remove(root+"/missing/ini/ui/top/goodsBtn.ini");
    {
        MenuEditorWindow e;e.setAssetsBasePath(root+"/missing");e.selectPage("top");
        ok=check(e.findChild<QComboBox*>("menuPageCombo")->findData("top")>=0&&!e.readOnlyReason().isEmpty(),"an expected but missing HUD component is diagnosed separately from an uninstantiated page")&&ok;
    }
    fixture(root+"/qingyu-fallback","JXQY2");put(root+"/qingyu-fallback/ini/ui/qingyu/theme.ini","[Theme]\nName=fixture\n");
    put(root+"/qingyu-fallback/asf/ui/qingyu/panel.png","fixture-presence-only");
    {
        MenuEditorWindow e;ok=open(e,root+"/qingyu-fallback","top","qingyu")&&ok;
        ok=check(e.pageSourcePath()==root+"/qingyu-fallback/ini/ui/top/top.menu.ini","effective Qingyu with missing per-page candidate selects the actual original aggregate")&&ok;
    }
    const QString inputRoot=qEnvironmentVariable("JXQY_TEST_HUD_INPUT"),output=qEnvironmentVariable("JXQY_TEST_HUD_OUTPUT");if(inputRoot.isEmpty()||output.isEmpty()) return ok;
    const QString seed=qEnvironmentVariable("JXQY_TEST_HUD_SEED_INPUT"),formal=QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).absoluteFilePath("../../assets");
    if(!prepareInput(seed,inputRoot,formal)||QFileInfo::exists(output)) return false;
    const auto frozen=files(inputRoot);for(auto it=frozen.cbegin();it!=frozen.cend();++it) if(!put(output+"/"+it.key(),it.value())) return false;
    const auto ids=QJsonDocument::fromJson(bytes(inputRoot+"/published-scope.json")).array();QJsonArray inventory,authored;
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto context=MenuPageContext::resolve(output+"/"+folder);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id))) continue;
        for(const QString& theme:QStringList{"original","qingyu"}) for(const QString& page:QStringList{"top","bottom","column"})
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"theme",theme},{"page",page},{"applicable",context.menuPages(theme).contains(page)},{"topButtons",context.hudTopButtons(theme)},{"columnHost",context.hudColumnHost(theme)},{"entry",context.resource(page,theme)},{"source",context.source(page,theme)},{"uiRoots",QJsonArray::fromStringList(context.readRoots)}});
    }
    ok=check(inventory.size()==90,"HUD source/host inventory covers three families and twelve published MODs")&&ok;
    for(const auto& family:QStringList{"JXQY2","YYCS","XJXQY","QINGYU"})
    {
        const QString base=family=="QINGYU"?"JXQY2":family,pack=output+"/hud-"+family.toLower(),theme=family=="QINGYU"?"qingyu":"original";
        put(pack+"/game_profile.ini",("[Game]\nId=HUD_"+family+"\n[Resource]\nDependencyId="+base+"\n[UI]\nProfile="+base+"\nBaseId="+base+"\nPreferLocal=1\n").toUtf8());
        const auto context=MenuPageContext::resolve(pack);
        for(const QString& page:QStringList{"top","bottom","column"}) if(context.menuPages(theme).contains(page)) ok=edit(pack,page,theme,family=="JXQY2"&&page=="bottom"?6:1,authored)&&ok;
    }
    for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=check(bytes(output+"/"+it.key())==it.value()&&bytes(inputRoot+"/"+it.key())==it.value(),"HUD editing leaves provider/input bytes unchanged")&&ok;
    put(output+"/hud-inventory.json",QJsonDocument(inventory).toJson());put(output+"/hud-edits.json",QJsonDocument(authored).toJson());
    QMap<QString,QString> finalRows;for(const auto& r:authored){const auto v=r.toObject();const QString key=v["pack"].toString()+"\t"+v["page"].toString();finalRows[key]=key+"\t"+v["theme"].toString()+"\t"+v["reference"].toString()+"\t"+QString::number(v["left"].toInt())+"\t"+QString::number(v["width"].toInt())+"\t"+v["panels"].toString()+"\t"+v["host"].toString();}
    put(output+"/hud-matrix.tsv",finalRows.values().join('\n').toUtf8()+"\n");
    return ok;
}
