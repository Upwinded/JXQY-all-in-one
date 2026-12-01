#include "MenuPreviewWindowCases.h"
#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#include "../ui/MenuEditorWindow.h"
#include "../ui/MenuPreviewCanvas.h"
#include "../core/EditorAssetPath.h"
#include "../core/DurableFileTransaction.h"
#include "../../src/Game/Menu/ControllerHelpLayout.h"
#include <iostream>

struct MenuControllerHelpTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
    static auto values(MenuEditorWindow& editor) {return editor.propertiesForResource(ControllerHelpLayout::File).rawValues;}
};
namespace
{
bool check(bool value,const QString& message)
{
    if(!value)std::cerr<<"FAIL U3-C3 authoring: "<<message.toStdString()<<std::endl;return value;
}
QByteArray bytes(const QString& path) {QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();}
bool put(const QString& path,const QByteArray& value)
{
    QDir().mkpath(QFileInfo(path).path());QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(value)==value.size();
}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> out;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);
    while(it.hasNext()){const auto path=it.next();out[QDir(root).relativeFilePath(path)]=bytes(path);}return out;
}
QString target(const QString& pack) {return EditorAssetPath::normalizedAbsolutePath(pack+"/"+ControllerHelpLayout::File);}
void fixture(const QString& pack,const QString& dependency={},bool prefer=true)
{
    put(pack+"/game_profile.ini",QString("[Game]\nId=HELP_%1\n[Resource]\nDependencyId=%2\n[UI]\nProfile=YYCS\nBaseId=%3\nPreferLocal=%4\n")
        .arg(QFileInfo(pack).fileName().toUpper().replace('-','_'),dependency,dependency.section(',',0,0)).arg(prefer?1:0).toUtf8());
}
bool dirty(MenuEditorWindow& editor) {const auto docs=editor.currentProjectDocuments();return !docs.isEmpty()&&docs.first().dirty;}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& theme="original",bool readonly=false)
{
    if(!editor.setAssetsBasePath(pack))return false;
    auto* themes=editor.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");const int index=pages->findData("controllerhelp");
    if(!check(index>=0,"real fixed-page selector contains controllerhelp"))return false;pages->setCurrentIndex(index);
    return check(editor.currentPage()=="controllerhelp"&&(readonly?!editor.readOnlyReason().isEmpty():editor.readOnlyReason().isEmpty()),
        "fixed page loads with expected permissions: "+editor.readOnlyReason());
}
void edit(MenuEditorWindow& editor,const QString& field,const QString& value)
{
    auto* control=editor.findChild<DisplayPropertyEditor*>("runtime_"+field);
    if(control&&check(control->isEnabled(),"actual field enabled: "+field))control->setText(value);
}
bool transient(MenuEditorWindow& editor,const QString& pack,const QString& pictures={})
{
    bool ok=true;const auto before=files(pack);const auto history=MenuControllerHelpTestAccess::history(editor);const bool wasDirty=dirty(editor);
    auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto sizes=std::make_unique<MenuPreviewWindowCases>(editor);
    auto* canvas=editor.findChild<MenuPreviewCanvas*>();
    ok=check(states->count()==3,"only three real Presenter label themes are offered")&&ok;
    for(const QSize size:{QSize(640,480),QSize(640,600),QSize(1099,720),QSize(1100,720),QSize(1280,720),QSize(960,480)})
    {
        sizes->setCurrentIndex(sizes->findData(size));
        for(int state=0;state<states->count();++state)
        {
            states->setCurrentIndex(state);canvas->componentMoved("menu/window",900,900);canvas->componentResized("menu/window",1,2,3,4);
            if(!pictures.isEmpty())
            {
                QDir().mkpath(pictures);QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);
                ok=check(image.save(pictures+QString("/%1-%2.png").arg(size.width()).arg(state)),"Qt preview output saved")&&ok;
            }
        }
    }
    ok=check(files(pack)==before&&MenuControllerHelpTestAccess::history(editor)==history&&dirty(editor)==wasDirty,
        "label/viewport/canvas sample changes neither disk nor dirty/history")&&ok;return ok;
}
}

bool testMenuControllerHelpPage()
{
    bool ok=true;QTemporaryDir temporary;const auto root=temporary.path();fixture(root+"/default");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/default"))return false;const auto initial=files(root+"/default");
        ok=check(editor.saveCurrentPage()&&initial==files(root+"/default")&&!dirty(editor),"optional default no-op creates no file")&&ok;
        ok=transient(editor,root+"/default")&&ok;
        const auto history=MenuControllerHelpTestAccess::history(editor);
        for(const char* slot:{"onAddComponent","onAddSubMenu","onRemoveComponent","onComponentMovedUp","onComponentMovedDown"})
            QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
        ok=check(initial==files(root+"/default")&&history==MenuControllerHelpTestAccess::history(editor),"structure bypasses rejected before modification")&&ok;
        edit(editor,"textfontsize","0");ok=check(!dirty(editor)&&history==MenuControllerHelpTestAccess::history(editor),"invalid new font rejected before history")&&ok;
    }
    const QByteArray original="[Init]\n; retain raw defaults\nOuterMargin=0x18\nTextFontSize=\nColumnGap=bad ; retain invalid\nCustomHelp=unchanged\n[Extension]\nKeep=yes\n";
    fixture(root+"/raw");put(target(root+"/raw"),original);
    {
        MenuEditorWindow editor;if(!open(editor,root+"/raw"))return false;
        edit(editor,"linespacing","7");ok=check(editor.saveCurrentPage(),"one valid change with old invalid fields saves")&&ok;
        const auto saved=bytes(target(root+"/raw"));
        ok=check(saved.contains("OuterMargin=0x18")&&saved.contains("TextFontSize=")&&saved.contains("ColumnGap=bad ; retain invalid")
            &&saved.contains("CustomHelp=unchanged")&&saved.contains("; retain raw defaults")&&saved.contains("Keep=yes"),"unknown sections/comments/hex/empty/invalid untouched")&&ok;
        edit(editor,"outermargin","");ok=check(editor.saveCurrentPage(),"clearing optional numeric value saves")&&ok;
        ok=check(MenuControllerHelpTestAccess::values(editor).value("outermargin").isEmpty(),"cleared value is dynamic default")&&ok;
    }
    fixture(root+"/syntax");put(target(root+"/syntax"),"[Init\nOuterMargin=80\n");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/syntax","original",true))return false;
        ok=check(!editor.saveCurrentPage()&&!dirty(editor),"syntax errors stay explicitly read-only and preserve bytes")&&ok;
    }
    const auto collection=root+"/collection";put(collection+"/resources.ini","[Collection]\nCommonPath=common\n");QDir().mkpath(collection+"/common");
    const auto provider=collection+"/provider";fixture(provider);put(target(provider),original);
    for(int i=0;i<3;++i)
    {
        const auto consumer=collection+"/consumer"+QString::number(i);fixture(consumer,"HELP_PROVIDER",i!=2);
        if(i==1)put(consumer+"/ini/ui/other.menu.ini","[menu]\nwindow=ini/ui/controller_help/window.ini\n");
        MenuEditorWindow editor;if(!open(editor,consumer,"original",i!=0))return false;
        const auto initial=files(consumer);
        if(i)
        {
            auto* control=editor.findChild<DisplayPropertyEditor*>("runtime_linespacing");
            ok=check(!control->isEnabled(),"shared/shadowed field is disabled in the actual UI")&&ok;
            control->setText("8");
        }
        else edit(editor,"linespacing","8");
        if(i)ok=check(!editor.saveCurrentPage()&&files(consumer)==initial,"shared first override / PreferLocal false refuse ineffective write")&&ok;
        else
        {
            ok=check(editor.pageSourcePath()==target(provider),"initial source really inherited")&&ok;
            ok=check(editor.saveCurrentPage()&&editor.pageSourcePath()==target(consumer)&&!dirty(editor),"first local override refreshes source immediately")&&ok;
            ok=check(editor.findChild<QLabel*>("menuEditStatusLabel")->isHidden()&&editor.pageTargetPath()==target(consumer),"resource selection remains automatic without a persistent source status")&&ok;
        }
        ok=check(bytes(target(provider))==original,"provider remains unchanged")&&ok;
    }
    fixture(root+"/conflict");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/conflict"))return false;edit(editor,"outermargin","29");
        const auto history=MenuControllerHelpTestAccess::history(editor);put(target(root+"/conflict"),"[Init]\nOuterMargin=30\n");
        bool overwrite=false;
        QTimer answer;
        QObject::connect(&answer,&QTimer::timeout,[&]()
        {
            for(auto* widget:QApplication::topLevelWidgets())
                if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)
                    for(auto* button:box->buttons())
                        if(box->buttonRole(button)==(overwrite?QMessageBox::AcceptRole:QMessageBox::RejectRole))button->click();
        });
        answer.start(5);
        const auto before=files(root+"/conflict");ok=check(!editor.saveCurrentPage()&&dirty(editor)&&files(root+"/conflict")==before
            &&history==MenuControllerHelpTestAccess::history(editor),"external disk change blocks overwrite and preserves pending history")&&ok;
        overwrite=true;
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&bytes(target(root+"/conflict")).contains("OuterMargin=29"),
            "explicit confirmation saves the pending help layout over the external version")&&ok;
        answer.stop();
    }
    const auto late=collection+"/late";fixture(late,"HELP_PROVIDER");
    {
        MenuEditorWindow editor;if(!open(editor,late))return false;edit(editor,"linespacing","9");
        put(late+"/ini/ui/other.menu.ini","[menu]\nwindow=ini/ui/controller_help/window.ini\n");const auto before=files(late);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets())
            if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)box->accept();});timer.start(5);
        ok=check(!editor.saveCurrentPage()&&dirty(editor)&&files(late)==before,"save independently rechecks newly shared references")&&ok;timer.stop();
        QFile::remove(late+"/ini/ui/other.menu.ini");ok=check(editor.saveCurrentPage(),"pending legal edit survives failed save")&&ok;
    }
    fixture(root+"/transaction");
    {
        MenuEditorWindow editor;if(!open(editor,root+"/transaction"))return false;edit(editor,"outermargin","32");
        const auto before=files(root+"/transaction");const auto history=MenuControllerHelpTestAccess::history(editor);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets())
            if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)box->accept();});timer.start(5);
        DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint point,int)
        {return point==DurableFileTransaction::FaultPoint::AfterPrepared?DurableFileTransaction::FaultAction::Fail:DurableFileTransaction::FaultAction::Continue;});
        const bool result=editor.saveCurrentPage();DurableFileTransaction::setFaultInjectorForTests({});timer.stop();
        ok=check(!result&&dirty(editor)&&files(root+"/transaction")==before&&history==MenuControllerHelpTestAccess::history(editor),"injected transaction failure leaves original bytes/history and pending edit")&&ok;
        ok=check(editor.saveCurrentPage()&&!dirty(editor),"same pending edit saves after scoped failure removed")&&ok;
        edit(editor,"outermargin","34");const auto pending=MenuControllerHelpTestAccess::history(editor);
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo");const int originalPage=pages->currentIndex();
        QTimer cancel;QObject::connect(&cancel,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets())
            if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)if(auto* button=box->button(QMessageBox::Cancel))button->click();});cancel.start(5);
        pages->setCurrentIndex(pages->findData("npcinfo"));cancel.stop();
        ok=check(pages->currentIndex()==originalPage&&editor.currentPage()=="controllerhelp"&&dirty(editor)&&pending==MenuControllerHelpTestAccess::history(editor),"cancelled page change retains selection/content/history")&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        pages->setCurrentIndex(pages->findData("npcinfo"));
        ok=check(editor.currentPage()=="npcinfo"&&editor.findChild<QSpinBox*>("menuWindowWidthSpin")->isEnabled()&&!editor.findChild<DisplayPropertyEditor*>("runtime_outermargin")->isEnabled(),"other fixed page restores its own field permissions")&&ok;
        pages->setCurrentIndex(originalPage);auto* theme=editor.findChild<QComboBox*>("menuThemeCombo");theme->setCurrentIndex(theme->findData("qingyu"));
        ok=check(editor.currentPage()=="controllerhelp"&&!dirty(editor)&&MenuControllerHelpTestAccess::values(editor).value("outermargin")=="32","theme switch shares exact optional file without new history")&&ok;
    }
    const auto input=qEnvironmentVariable("JXQY_TEST_CONTROLLER_HELP_INPUT"),output=qEnvironmentVariable("JXQY_TEST_CONTROLLER_HELP_OUTPUT");
    if(input.isEmpty()||output.isEmpty())return ok;
    if(QFileInfo::exists(output))return check(false,"new output directory required");
    const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it)if(!put(output+"/"+it.key(),it.value()))return false;
    const auto ids=QJsonDocument::fromJson(bytes(input+"/published-scope.json")).array();QJsonArray sources;
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto pack=output+"/"+folder;const auto context=MenuPageContext::resolve(pack);
        if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id)))continue;
        for(const auto& theme:QStringList{"original","qingyu"})
            sources.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},
                {"theme",theme},{"entry",context.resource("controllerhelp",theme)},{"source",context.source("controllerhelp",theme)},
                {"imageSource",context.readable(ControllerHelpLayout::DefaultImage)},{"available",context.canLoad("controllerhelp",theme)}});
    }
    ok=check(sources.size()==30,"three families / twelve MODs / both themes resolved once")&&ok;
    QJsonArray products;QStringList matrix;
    const auto parent=output+"/help-provider";fixture(parent,"YYCS");put(target(parent),original);
    const QMap<QString,QString> desired={{"outermargin","31"},{"contentpadding","19"},{"titlefontsize","27"},{"textfontsize","15"},
        {"linespacing","6"},{"columngap","43"},{"backgroundcolor","11,22,33,255"},{"panelcolor","31,42,53,255"},
        {"accentcolor","205,122,33,255"},{"titlecolor","240,213,152,255"},{"sectioncolor","222,171,116,255"},
        {"textcolor","192,221,231,255"},{"mutedtextcolor","135,164,183,255"},{"image","image/ui/controller_help/custom.png"}};
    QImage custom(160,80,QImage::Format_ARGB32);custom.fill(QColor(73,145,211,170));
    for(const auto& theme:QStringList{"original","qingyu"})
    {
        const auto pack=output+"/help-"+theme;fixture(pack,"HELP_HELP_PROVIDER");QDir().mkpath(pack+"/image/ui/controller_help");
        custom.save(pack+"/image/ui/controller_help/custom.png");
        for(int round=0;round<3;++round)
        {
            MenuEditorWindow editor;if(!open(editor,pack,theme))return false;
            for(auto it=desired.cbegin();it!=desired.cend();++it)edit(editor,it.key(),it.key()=="outermargin"?QString::number(31+round):it.value());
            const auto values=MenuControllerHelpTestAccess::values(editor);ok=check(dirty(editor),"real controls stage new display inputs")&&ok;
            editor.findChild<QAction*>("menuEditorUndoAction")->trigger();editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
            ok=check(values==MenuControllerHelpTestAccess::values(editor)&&editor.saveCurrentPage()&&!dirty(editor),"Undo/Redo and production save preserve all inputs")&&ok;
            const auto saved=files(pack);editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
            ok=check(dirty(editor)&&files(pack)==saved,"post-save Undo never writes disk")&&ok;
            editor.findChild<QAction*>("menuEditorRedoAction")->trigger();ok=check(!dirty(editor)&&files(pack)==saved,"Redo returns clean save point")&&ok;
            if(round==2)ok=transient(editor,pack,qEnvironmentVariable("JXQY_TEST_CONTROLLER_HELP_PREVIEW_DIRECTORY")+"/"+theme)&&ok;
            ok=check(saved.size()==3,"three reopen rounds keep profile/window/image only, fixed name")&&ok;
        }
        MenuEditorWindow reopened;if(!open(reopened,pack,theme))return false;
        ok=check(MenuControllerHelpTestAccess::values(reopened).value("outermargin")=="33","third saved layout reopens")&&ok;
        products.append(QJsonObject{{"pack",pack},{"theme",theme},{"source",reopened.pageSourcePath()},{"files",files(pack).size()}});
        matrix.append(QStringList{pack,theme}.join('\t'));
    }
    for(const auto& variant:QStringList{"default","empty","default-image","missing-image","single-field","old-invalid"})
    {
        const auto pack=output+"/help-"+variant;fixture(pack,"YYCS");
        if(variant=="empty")put(target(pack),"[Init]\n; empty defaults\nImage=\nTextFontSize=\n");
        if(variant=="old-invalid")put(target(pack),"[Init]\n; preserve invalid legacy display text\nOuterMargin=broken\nContentPadding=-1\nTextFontSize=0\nPanelColor=invalid\n");
        MenuEditorWindow editor;if(!open(editor,pack))return false;
        if(variant=="default-image")edit(editor,"outermargin","25");
        else if(variant=="missing-image")edit(editor,"image","image/ui/controller_help/does-not-exist.png");
        else if(variant=="single-field")edit(editor,"outermargin","33");
        else if(variant=="old-invalid")edit(editor,"columngap","43");
        ok=check(editor.saveCurrentPage(),"variant saved through fixed page: "+variant)&&ok;
        matrix.append(QStringList{pack,variant}.join('\t'));
    }
    for(auto it=frozen.cbegin();it!=frozen.cend();++it)ok=check(bytes(input+"/"+it.key())==it.value()&&bytes(output+"/"+it.key())==it.value(),"frozen input and dependency copies unchanged")&&ok;
    put(output+"/controller-help-sources.json",QJsonDocument(sources).toJson());put(output+"/controller-help-products.json",QJsonDocument(products).toJson());
    put(output+"/controller-help-matrix.tsv",matrix.join('\n').toUtf8()+"\n");return ok;
}
