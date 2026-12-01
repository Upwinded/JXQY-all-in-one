#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#define private public
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QPainter>
#include <QFontDatabase>
#include <QScopeGuard>
#include <iostream>

namespace
{
QByteArray read(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }
bool write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).path()); QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result; QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);
    while(it.hasNext()) { const auto path=it.next(); result[QDir(root).relativeFilePath(path)]=read(path); }
    return result;
}
bool check(bool value, const QString& message)
{ if(!value) std::cerr << "FAIL U3-A4: " << message.toStdString() << std::endl; return value; }
bool dirty(MenuEditorWindow& editor) { return editor.currentProjectDocuments().first().dirty; }
QTreeWidgetItem* select(MenuEditorWindow& editor, const QString& name)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(int i=0;i<tree->topLevelItemCount();++i)
        if(tree->topLevelItem(i)->text(1)==name) { tree->setCurrentItem(tree->topLevelItem(i));return tree->currentItem(); }
    return nullptr;
}
bool open(MenuEditorWindow& editor,const QString& pack)
{
    if(!editor.setAssetsBasePath(pack)) return false;
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo"); pages->setCurrentIndex(pages->findData("titleteam"));
    return check(editor.currentPage()=="titleteam","production fixed-page selection: "+pack);
}
QString reference(const QString& pack,const QString& name)
{
    INIFileEditor ini; ini.loadFromFile((pack+"/ini/ui/titleteam/titleteam.menu.ini").toStdString());
    for(int i=1;i<=3;++i)
    {
        const std::string section="component"+std::to_string(i);
        if(ini.get(section,"name")==name.toStdString()) return QString::fromStdString(ini.get(section,"file"));
    }
    return {};
}
bool checkAlignmentPreview(MenuEditorWindow& editor, bool fullSize, const QString& stage, QJsonArray& records)
{
    auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
    auto* canvas=editor.findChild<MenuPreviewCanvas*>();
    auto* undo=editor.findChild<QAction*>("menuEditorUndoAction");
    auto* redo=editor.findChild<QAction*>("menuEditorRedoAction");
    const bool wasDirty=dirty(editor),canUndo=undo->isEnabled(),canRedo=redo->isEnabled();
    const int original=viewport->currentIndex();
    const QRect fullBodies[]={{91,51,1147,567},{45,34,574,378},{68,38,860,425}};
    const QRect smallBodies[]={{91,51,267,67},{45,34,334,118},{68,38,300,105}};
    const QRect fullReturns[]={{1122,672,116,34},{503,432,116,34},{812,492,116,34}};
    const QRect smallReturns[]={{242,172,116,34},{263,172,116,34},{252,172,116,34}};
    const auto rectangle=[](const QRect& value) { return QJsonArray{value.x(),value.y(),value.width(),value.height()}; };
    bool ok=true;
    for(int i=0;i<3;++i)
    {
        viewport->setCurrentIndex(i);
        const QSize size=viewport->currentData().toSize();
        const QRect expectedPanel(QPoint(),fullSize?size:QSize(400,220));
        const QRect expectedBody=fullSize?fullBodies[i]:smallBodies[i];
        const QRect expectedReturn=fullSize?fullReturns[i]:smallReturns[i];
        QJsonObject snapshot{{"stage",stage},{"width",size.width()},{"height",size.height()},{"panel",rectangle(canvas->menuRect)}};
        ok=check(canvas->menuRect==expectedPanel,stage+": effective panel follows runtime alignment")&&ok;
        for(const auto& component:canvas->components)
        {
            snapshot[component.name]=rectangle(component.rect);
            if(component.name=="body") ok=check(component.rect==expectedBody,stage+": body uses effective panel size")&&ok;
            if(component.name=="closeBtn") ok=check(component.rect==expectedReturn,stage+": return uses effective panel size")&&ok;
            if(component.name=="scrollHint") ok=check(component.rect.topLeft()==QPoint(expectedBody.x(),expectedReturn.y()+7),stage+": hint follows body and return")&&ok;
        }
        ok=check(snapshot.contains("body")&&snapshot.contains("closeBtn")&&snapshot.contains("scrollHint"),stage+": all fixed roles previewed")&&ok;
        records.append(snapshot);
    }
    viewport->setCurrentIndex(original);
    return check(dirty(editor)==wasDirty&&undo->isEnabled()==canUndo&&redo->isEnabled()==canRedo,
        stage+": viewport changes preserve dirty and history")&&ok;
}
bool editClientAlignment(const QString& pack,QJsonArray& records)
{
    bool ok=write(pack+"/game_profile.ini","[Game]\nId=TEAM_CLIENT_ALIGNMENT\n[UI]\nProfile=JXQY2\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n[Title]\nTeamVideo=\n");
    ok=write(pack+"/team.txt",QString::fromUtf8("制作名单：面板尺寸回归\n感谢作者和玩家\n").toUtf8())&&ok;
    {
        MenuEditorWindow editor;if(!open(editor,pack)) return false;
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
        ok=check(editor.findChild<QLabel*>("menuEditStatusLabel")->isHidden()&&editor.readOnlyReason().isEmpty(),"default title-team layout opens directly for editing without source metadata")&&ok;
        ok=checkAlignmentPreview(editor,true,"missing dimensions and alignment",records)&&ok;
        auto* width=editor.findChild<QSpinBox*>("menuWindowWidthSpin");
        auto* height=editor.findChild<QSpinBox*>("menuWindowHeightSpin");
        auto* alignment=editor.findChild<QComboBox*>("menuWindowAlignCombo");
        width->setValue(400);height->setValue(220);
        ok=checkAlignmentPreview(editor,false,"explicit 400x220 alNone",records)&&ok;
        alignment->setCurrentIndex(alignment->findData("alClient"));
        ok=checkAlignmentPreview(editor,true,"alClient before save",records)&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=checkAlignmentPreview(editor,false,"undo alClient",records)&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok=checkAlignmentPreview(editor,true,"redo alClient",records)&&ok;
        if(!check(editor.saveCurrentPage()&&!dirty(editor),"save production-authored alClient without baking effective dimensions")) return false;
        ok=checkAlignmentPreview(editor,true,"alClient saved",records)&&ok;
    }
    {
        const auto before=files(pack);
        MenuEditorWindow editor;if(!open(editor,pack)) return false;
        ok=checkAlignmentPreview(editor,true,"alClient reopened",records)&&ok;
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&files(pack)==before,"reopen and preview keep sparse saved bytes unchanged")&&ok;
        INIFileEditor aggregate,window;aggregate.loadFromFile((pack+"/ini/ui/titleteam/titleteam.menu.ini").toStdString());
        window.loadFromFile((pack+"/"+QString::fromStdString(aggregate.get("menu","window"))).toStdString());
        ok=check(window.get("Init","Align")=="alClient"&&window.getInteger("Init","Width")==400&&window.getInteger("Init","Height")==220
            &&!window.hasKey("Init","AlignX")&&!window.hasKey("Init","AlignY")&&!window.hasKey("Init","BackgroundColor")
            &&!aggregate.hasKey("component1","file"),"stored dimensions and anchor remain authored; defaults are not materialized")&&ok;
        // Test-only expected rectangles; runtime reads the editor's INI without modifying it.
        QByteArray expected;
        for(const auto& value:records)
        {
            const auto row=value.toObject();if(row["stage"]!="alClient reopened") continue;
            QStringList numbers{QString::number(row["width"].toInt()),QString::number(row["height"].toInt())};
            for(const QString name:{QString("panel"),QString("body"),QString("closeBtn"),QString("scrollHint")})
            {
                const auto rect=row[name].toArray();
                for(int i=0;i<(name=="scrollHint"?2:4);++i) numbers.append(QString::number(rect[i].toInt()));
            }
            expected+=numbers.join(' ').toUtf8()+'\n';
        }
        ok=write(pack+"/titleteam-preview.txt",expected)&&ok;
    }
    return ok;
}
bool alignmentVariants(const QString& root,QJsonArray& records)
{
    bool ok=true;int index=0;
    for(const QString alignment:{QString("aLcLiEnT"),QString("1"),QString("0x1"),QString("01"),QString("+1"),
        QString("alNone"),QString("0"),QString("ALCENTER"),QString("unknown"),QString("99"),QString(),QString("1legacy"),QString("alClient")})
    {
        const QString pack=root+"/alignment-"+QString::number(index++);
        write(pack+"/game_profile.ini",("[Game]\nId=TEAM_ALIGNMENT_VARIANT_"+QString::number(index)+"\n[UI]\nProfile=JXQY2\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n[Title]\nTeamVideo=\n").toUtf8());
        write(pack+"/team.txt","Alignment preview source preservation");
        write(pack+"/ini/ui/titleteam/titleteam.menu.ini","[menu]\nwindow=ini/ui/titleteam/window.ini\n");
        const bool missingDimensions=alignment=="alClient";
        write(pack+"/ini/ui/titleteam/window.ini",("[Init]\n; preserved author dimensions\n"+(missingDimensions?QString():"Width=400\nHeight=220\n")
            +(alignment.isEmpty()?QString():"Align="+alignment+"\n")).toUtf8());
        const bool client=index<=5||alignment=="1legacy"||missingDimensions;
        {
            MenuEditorWindow editor;if(!open(editor,pack)) return false;
            ok=checkAlignmentPreview(editor,client,"loaded "+alignment,records)&&ok;
            auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
            auto* background=editor.findChild<DisplayPropertyEditor*>("runtime_backgroundcolor");background->setText("20,80,120,170");
            QMetaObject::invokeMethod(background,"editingFinished",Qt::DirectConnection);
            ok=check(editor.saveCurrentPage(),"save unrelated field with alignment "+alignment)&&ok;
        }
        MenuEditorWindow reopened;if(!open(reopened,pack)) return false;
        ok=checkAlignmentPreview(reopened,client,"reopened "+alignment,records)&&ok;
        INIFileEditor aggregate,window;aggregate.loadFromFile((pack+"/ini/ui/titleteam/titleteam.menu.ini").toStdString());
        const auto bytes=read(pack+"/"+QString::fromStdString(aggregate.get("menu","window")));
        window.loadFromString(bytes.toStdString());
        const bool dimensionsPreserved=missingDimensions?(!window.hasKey("Init","Width")&&!window.hasKey("Init","Height"))
            :(window.getInteger("Init","Width")==400&&window.getInteger("Init","Height")==220);
        ok=check(window.get("Init","Align")==alignment.toStdString()&&dimensionsPreserved
            &&bytes.contains("; preserved author dimensions"),"unrelated save preserves alignment spelling and original dimensions")&&ok;
    }
    return ok;
}
bool edit(const QString& pack, QJsonArray& records)
{
    bool ok=true; QString previous; int count=-1;
    const auto text=read(pack+"/team.txt");
    for(int round=0;round<6;++round)
    {
        MenuEditorWindow editor; if(!open(editor,pack)) return false;
        if(!check(editor.readOnlyReason().isEmpty(),"text layout is editable: "+editor.readOnlyReason())) return false;
        const auto before=files(pack);
        if(round==0)
        {
            auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");
            auto sizes=std::make_unique<MenuPreviewWindowCases>(editor);
            for(int i=0;i<4;++i)
            {
                states->setCurrentIndex(i);sizes->setCurrentIndex(i%3);
                auto* canvas=editor.findChild<MenuPreviewCanvas*>();QImage image(canvas->size(),QImage::Format_ARGB32);image.fill(Qt::transparent);
                QPainter painter(&image);canvas->render(&painter);
                painter.end();
                const QString artifacts=qEnvironmentVariable("JXQY_TEST_TEAM_PREVIEW_DIRECTORY");
                if(!artifacts.isEmpty())
                {
                    QDir().mkpath(artifacts);
                    ok=check(image.save(artifacts+"/"+QFileInfo(pack).fileName()+"-"+QString::number(i)+".png"),"offscreen production preview saved")&&ok;
                }
            }
            ok=check(!dirty(editor) && editor.saveCurrentPage() && files(pack)==before,"preview and unchanged save do not write responsive defaults")&&ok;
        }
        auto* row=select(editor,"body"); if(!check(row!=nullptr,"fixed body role")) return false;
        ok=check(editor.findChild<QSpinBox*>("labelFontSpin")->maximum()==256,"TitleTeam font input matches its runtime bound without changing other page limits")&&ok;
        ok=check(editor.findChild<QSpinBox*>("widthSpin")->maximum()==100000,"TitleTeam geometry input matches its runtime bound")&&ok;
        auto* left=editor.findChild<QSpinBox*>("leftSpin"); const int start=left->value();left->setValue(start+3);
        if(round==0)
        {
            editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
            ok=check(!dirty(editor),"one edit undo restores the missing-layout state")&&ok;
            editor.findChild<QAction*>("menuEditorRedoAction")->trigger(); select(editor,"body");
        }
        if(!check(editor.saveCurrentPage()&&!dirty(editor),"save production TitleTeam local overlay")) return false;
        ok=check(EditorAssetPath::logicalComparisonKey(editor.pageSourcePath())==EditorAssetPath::logicalComparisonKey(pack+"/ini/ui/titleteam/titleteam.menu.ini"),
            "source refresh immediately points at the local aggregate")&&ok;
        ok=check(editor.findChild<QTreeWidget*>("componentTree")->currentItem()->text(1)=="body","save retains the component selection")&&ok;
        const auto body=reference(pack,"body");
        INIFileEditor ini;ini.loadFromFile((pack+"/"+body).toStdString());
        ok=check(ini.getInteger("Init","left",-1)==start+3 && !ini.hasKey("Init","width") && !ini.hasKey("Init","font"),
            "only the edited body field is materialized")&&ok;
        if(round==0) count=files(pack).size();
        else ok=check(body==previous&&files(pack).size()==count,"six reopens reuse independent bounded names")&&ok;
        previous=body;
        ok=check(read(pack+"/team.txt")==text,"production layout edits preserve team text")&&ok;
        records.append(QJsonObject{{"pack",pack},{"round",round},{"body",body},{"left",start+3},{"files",files(pack).size()}});
    }
    return ok;
}
bool style(const QString& pack)
{
    MenuEditorWindow editor;if(!open(editor,pack)) return false;
    auto setRaw=[&](const char* key,const QString& value)
    { auto* field=editor.findChild<DisplayPropertyEditor*>(QString("runtime_")+key);field->setText(value);QMetaObject::invokeMethod(field,"editingFinished",Qt::DirectConnection); };
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));setRaw("backgroundcolor","20,80,120,170");
    auto* font=editor.findChild<QSpinBox*>("labelFontSpin");if(!check(font!=nullptr,"existing production font control")) return false;
    select(editor,"body");font->setValue(28);setRaw("linegap","8");editor.findChild<QSpinBox*>("widthSpin")->setValue(450);
    select(editor,"scrollHint");font->setValue(16);
    select(editor,"closeBtn");editor.findChild<QSpinBox*>("widthSpin")->setValue(124);setRaw("backgroundcolor","35,90,55,220");
    return check(editor.saveCurrentPage()&&!dirty(editor),"author all four display roles through real production controls");
}
}

bool testMenuTitleTeam()
{
    const QFont oldFont=QApplication::font();
    const QString fontPath=qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");
    const int fontId=fontPath.isEmpty()?-1:QFontDatabase::addApplicationFont(fontPath);
    const auto restoreFont=qScopeGuard([&]() { QApplication::setFont(oldFont);if(fontId>=0) QFontDatabase::removeApplicationFont(fontId); });
    if(!fontPath.isEmpty()&&!check(fontId>=0,"load the explicit offscreen CJK font")) return false;
    if(fontId>=0) { QFont font=oldFont;font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first());QApplication::setFont(font); }
    QTemporaryDir temporary; if(!temporary.isValid()) return false;
    const QString root=temporary.path(); bool ok=true; QJsonArray records,alignmentRecords;
    ok=check(write(root+"/resources.ini","[Collection]\nCommonPath=common\n"),"declare the isolated collection before resolving sibling dependencies")&&ok;
    QDir().mkpath(root+"/common");
    ok=editClientAlignment(root+"/client-alignment",alignmentRecords)&&ok;
    ok=alignmentVariants(root,alignmentRecords)&&ok;
    for(const QString profile:{QString("JXQY2"),QString("YYCS"),QString("XJXQY")})
    {
        const QString pack=root+"/"+profile;
        write(pack+"/game_profile.ini",("[Game]\nId="+profile+"\n[UI]\nProfile="+profile+"\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n").toUtf8());
        write(pack+"/team.txt",QString::fromUtf8("制作：测试团队\n感谢每一位作者\n").toUtf8());
        ok=edit(pack,records)&&ok;
    }
    const QString textPack=root+"/JXQY2";
    {
        const QString old=root+"/invalid-existing";
        write(old+"/game_profile.ini","[Game]\nId=TEAM_INVALID_EXISTING\n[UI]\nProfile=JXQY2\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n");
        write(old+"/team.txt","Existing invalid display values");
        write(old+"/ini/ui/titleteam/titleteam.menu.ini","[menu]\nname=old\n[component1]\nname=body\ntype=Label\nfile=ini/ui/titleteam/body.ini\n");
        write(old+"/ini/ui/titleteam/body.ini","[Init]\nFont=9999\nWidth=-5\n");
        MenuEditorWindow editor;if(!open(editor,old)) return false;select(editor,"body");
        auto* left=editor.findChild<QSpinBox*>("leftSpin");left->setValue(left->value()+1);
        ok=check(editor.saveCurrentPage(),"edit a valid field while retaining invalid historical source values")&&ok;
        INIFileEditor ini;ini.loadFromFile((old+"/"+reference(old,"body")).toStdString());
        ok=check(ini.getInteger("Init","Font")==9999&&ini.getInteger("Init","Width")==-5,"effective fallback values do not silently rewrite invalid source fields")&&ok;
    }
    {
        const QString large=root+"/large-layout";
        write(large+"/game_profile.ini","[Game]\nId=TEAM_LARGE\n[UI]\nProfile=XJXQY\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n");
        write(large+"/team.txt","Large display field preservation");
        write(large+"/ini/ui/titleteam/titleteam.menu.ini","[menu]\nname=large\n[component1]\nname=body\ntype=Label\nfile=ini/ui/titleteam/body.ini\n");
        write(large+"/ini/ui/titleteam/body.ini","[Init]\nLeft=12000\nWidth=12000\nFont=200\n");
        MenuEditorWindow editor;if(!open(editor,large)) return false;select(editor,"body");
        ok=check(editor.findChild<QSpinBox*>("leftSpin")->value()==12000&&editor.findChild<QSpinBox*>("labelFontSpin")->value()==200,
            "valid authored values above the legacy widget limits are not clamped on load")&&ok;
        auto* gap=editor.findChild<DisplayPropertyEditor*>("runtime_linegap");gap->setText("8");QMetaObject::invokeMethod(gap,"editingFinished",Qt::DirectConnection);
        ok=check(editor.saveCurrentPage(),"save unrelated spacing with larger valid source fields")&&ok;
        INIFileEditor ini;ini.loadFromFile((large+"/"+reference(large,"body")).toStdString());
        ok=check(ini.getInteger("Init","Left")==12000&&ini.getInteger("Init","Width")==12000&&ini.getInteger("Init","Font")==200,
            "unrelated edit preserves the original large geometry and font")&&ok;
    }
    {
        MenuEditorWindow editor; if(!open(editor,textPack)) return false; select(editor,"body");
        const auto before=files(textPack);const int start=editor.findChild<QSpinBox*>("leftSpin")->value();
        auto* field=editor.findChild<DisplayPropertyEditor*>("runtime_linegap");field->setText("-1");QMetaObject::invokeMethod(field,"editingFinished",Qt::DirectConnection);
        ok=check(!dirty(editor)&&files(textPack)==before,"negative new line gap rejected without a history entry")&&ok;
        editor.findChild<QSpinBox*>("leftSpin")->setValue(start+1);
        // Deterministic transaction failure; only this editor's modal warning is acknowledged.
        const auto entry=textPack+"/ini/ui/titleteam/titleteam.menu.ini";
        const auto saved=read(entry);QFile::remove(entry);QDir().mkdir(entry);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&]()
        { for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor) box->accept(); });timer.start(5);
        ok=check(!editor.saveCurrentPage()&&dirty(editor),"failed save preserves edits")&&ok;
        QDir().rmdir(entry);write(entry,saved);
    }
    const QString inherited=root+"/inherited";
    write(inherited+"/game_profile.ini","[Game]\nId=TEAM_INHERITED\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n");
    write(inherited+"/team.txt","Independent active-pack credits");
    const QString sharedBody=reference(textPack,"body");
    ok=check(write(textPack+"/"+sharedBody,read(textPack+"/"+sharedBody)+"\n; author comment\nUnknownDisplayField=keep me\n[Legacy]\nValue=unchanged\n"),"write unknown source fixture")&&ok;
    const QString aggregate=textPack+"/ini/ui/titleteam/titleteam.menu.ini";
    ok=check(write(aggregate,read(aggregate)+"\n; author extension\n[component2]\nname=authorMark\ntype=Label\nfile=ini/ui/titleteam/custom.ini\n"),"write custom aggregate fixture")&&ok;
    ok=check(write(textPack+"/ini/ui/titleteam/custom.ini","[Init]\nLeft=7\nText=Preserve custom source\n"),"write custom component fixture")&&ok;
    const auto dependency=files(textPack);
    {
        MenuEditorWindow editor;if(!open(editor,inherited)) return false; select(editor,"body");
        const auto original=reference(textPack,"body");
        editor.findChild<QSpinBox*>("topSpin")->setValue(33);
        ok=check(editor.saveCurrentPage()&&reference(inherited,"body")!=original&&files(textPack)==dependency,"inherited and shared body copied on write without touching the provider")&&ok;
        const auto copied=read(inherited+"/"+reference(inherited,"body"));
        if(!copied.contains("; author comment"))
        {
            std::cerr<<"U3-A4 inherited fixture roots: "<<MenuPageContext::resolve(inherited).readRoots.join("|").toStdString()
                <<"\nbase aggregate: "<<read(aggregate).toStdString()<<"\nlocal aggregate: "<<read(inherited+"/ini/ui/titleteam/titleteam.menu.ini").toStdString()
                <<"\ncopied body: "<<copied.toStdString()<<std::endl;
        }
        ok=check(copied.contains("; author comment")&&copied.contains("UnknownDisplayField=keep me")&&copied.contains("[Legacy]"),"unknown fields, comments and sections retain their owner")&&ok;
        select(editor,"authorMark");ok=check(!editor.findChild<QSpinBox*>("leftSpin")->isEnabled(),"custom functional identity is retained read-only")&&ok;
    }
    {
        const QString body=reference(inherited,"body");const auto shared=read(inherited+"/"+body);
        write(inherited+"/ini/ui/other/other.menu.ini",("[menu]\nname=other\n[component1]\nname=shared\ntype=Label\nfile="+body+"\n").toUtf8());
        MenuEditorWindow editor;if(!open(editor,inherited)) return false;select(editor,"body");
        auto* left=editor.findChild<QSpinBox*>("leftSpin");left->setValue(left->value()+1);
        ok=check(editor.saveCurrentPage()&&reference(inherited,"body")!=body&&read(inherited+"/"+body)==shared,"a newly shared local file still receives copy-on-write protection")&&ok;
    }
    {
        const QString video=root+"/video";
        write(video+"/game_profile.ini","[Game]\nId=TEAM_VIDEO\n[UI]\nProfile=YYCS\n[Title]\nTeamVideo=team.avi\n"); write(video+"/video/team.avi","read-only content fixture");
        const auto before=files(video);MenuEditorWindow editor;ok=open(editor,video)&&ok;
        ok=check(!editor.readOnlyReason().isEmpty()&&!editor.saveCurrentPage()&&files(video)==before,"pure video page does not generate a text overlay")&&ok;
        write(video+"/team.txt",QByteArray("bad\0text",8));
        write(video+"/game_profile.ini","[Game]\nId=TEAM_BAD\n[UI]\nProfile=YYCS\n[Team]\nInfoFile=team.txt\n");
        MenuEditorWindow bad;ok=open(bad,video)&&ok;ok=check(!bad.readOnlyReason().isEmpty(),"invalid local text diagnosed without dependency fallback")&&ok;
    }
    {
        const QString missing=root+"/missing";
        write(missing+"/game_profile.ini","[Game]\nId=TEAM_MISSING\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\n[Team]\nInfoFile=team.txt\n");
        const auto context=MenuPageContext::resolve(missing);
        ok=check(context.teamInfoText.isEmpty()&&!context.teamContentProblem.isEmpty(),"text in a UI/content dependency cannot supply missing active-pack credits")&&ok;
        write(missing+"/game_profile.ini","[Game]\nId=TEAM_ABSENT\n[UI]\nProfile=JXQY2\n[Title]\nTeamVideo=\n");
        const auto absent=MenuPageContext::resolve(missing);
        ok=check(!absent.menuPages("original").contains("titleteam"),"no content does not become an editable page")&&ok;
    }
    const QString input=qEnvironmentVariable("JXQY_TEST_TEAM_COLLECTION"),output=qEnvironmentVariable("JXQY_TEST_TEAM_OUTPUT");
    if(!input.isEmpty()&&!output.isEmpty())
    {
        if(!check(!QFileInfo::exists(output),"new physical authored collection")) return false;
        const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=write(output+"/"+it.key(),it.value())&&ok;
        const auto scope=QJsonDocument::fromJson(read(input+"/published-scope.json")).array();
        QSet<QString> published;for(const auto& id:scope) published.insert(id.toString());
        QJsonArray inventory;
        for(const QString& name:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(output+"/"+name);
            if(!context.valid) continue;
            if(!published.isEmpty()&&!published.contains(QString::fromStdString(context.manifest.id))) continue;
            MenuEditorWindow editor;const bool offered=context.menuPages("original").contains("titleteam");
            if(offered) ok=open(editor,output+"/"+name)&&ok;
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                {"text",context.teamInfoPath},{"video",context.teamVideoPath},{"offered",offered},{"readOnly",editor.readOnlyReason()},
                {"layoutSource",context.source("titleteam","original")},{"openedSource",editor.pageSourcePath()},{"saveTarget",editor.pageTargetPath()},
                {"runtimeDefault",context.source("titleteam","original").isEmpty()}});
        }
        if(!published.isEmpty()) ok=check(inventory.size()==15,"all fifteen published games inspected through the fixed-page entry")&&ok;
        QSet<QString> families;
        QByteArray publishedText;
        for(const QString& name:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(output+"/"+name);
            const QString family=QString::fromStdString(context.manifest.uiProfile);
            if(context.teamInfoText.isEmpty()||families.contains(family)) continue;
            families.insert(family);publishedText=read(output+"/"+name+"/team.txt");
            ok=edit(output+"/"+name,records)&&ok;ok=style(output+"/"+name)&&ok;
        }
        // No published XJXQY text page exists; this is explicitly a compatibility fixture.
        const QString compatibility=output+"/team-xjxqy-compatibility";
        write(compatibility+"/game_profile.ini","[Game]\nId=TEAM_XJXQY_COMPATIBILITY\n[UI]\nProfile=XJXQY\nPreferLocal=1\n[Team]\nInfoFile=team.txt\n");
        write(compatibility+"/team.txt",publishedText);
        ok=edit(compatibility,records)&&ok;ok=style(compatibility)&&ok;
        QJsonArray authoredAlignment;
        ok=editClientAlignment(output+"/team-client-alignment",authoredAlignment)&&ok;
        write(output+"/titleteam-alignment.json",QJsonDocument(authoredAlignment).toJson());
        ok=check(families.size()==2,"published text uses two families; the third is marked compatibility")&&ok;
        write(output+"/titleteam-inventory.json",QJsonDocument(inventory).toJson());
        write(output+"/titleteam-edits.json",QJsonDocument(records).toJson());
        ok=check(files(input)==frozen,"published input remains byte-identical")&&ok;
    }
    const QString artifacts=qEnvironmentVariable("JXQY_TEST_TEAM_PREVIEW_DIRECTORY");
    if(!artifacts.isEmpty()) ok=write(artifacts+"/titleteam-alignment.json",QJsonDocument(alignmentRecords).toJson())&&ok;
    return ok;
}
