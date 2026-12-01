#include "../ui/DisplayPropertyEditor.h"
#include "../ui/MenuEditorWindow.h"
#include "../ui/MenuPreviewCanvas.h"
#include "../core/DurableFileTransaction.h"
#include "../core/INIFileEditor.h"
#include "../../src/Game/Menu/DiceGameLayout.h"
#include <QApplication>
#include <QAbstractButton>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>

struct MenuDiceTestAccess
{
    static int history(const MenuEditorWindow& editor) { return editor.history.size(); }
};
namespace
{
bool check(bool value,const char* message)
{
    if (!value) std::cerr << "FAILED Dice editor: " << message << '\n';
    return value;
}
bool put(const QString& path,const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath()); QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
}
QByteArray bytes(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray(); }
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result; QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);
    while(it.hasNext()) { const auto path=it.next(); result[QDir(root).relativeFilePath(path)]=bytes(path); } return result;
}
QString manifest(const QString& pack) { return pack+"/"+DiceGameLayout::File; }
void pack(const QString& path,const QString& id,const QString& dependency={},bool prefer=true)
{
    put(path+"/game_profile.ini",QString("[Game]\nId=%1\n[Resource]\nDependencyId=%2\n[UI]\nProfile=YYCS\nBaseId=%2\nPreferLocal=%3\n").arg(id,dependency).arg(prefer?1:0).toUtf8());
}
QByteArray fixtureManifest()
{
    QByteArray result="; retained dice manifest\n[Window]\nWidth=549\nHeight=300\n";
    for (const auto& role:DiceGameLayout::roles()) if (*role.imageKey && std::string(role.imageSection)=="Window")
        result+=QByteArray(role.imageKey)+"=image/ui/dice-test.png\n";
    result+="[Dice]\n";
    for(int i=1;i<=6;++i) result+="Face"+QByteArray::number(i)+"=image/ui/dice-test.png\n";
    result+="[PlayerName]\n; name uses points only\nLeft=0x11\nCustomName=untouched\n[Extension]\nOpaque=yes\n";
    return result;
}
bool open(MenuEditorWindow& editor,const QString& path)
{
    if (!editor.setAssetsBasePath(path)) return false;
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo"); const int index=pages->findData("dicegame");
    if (!check(index>=0,"production selector contains DiceGame")) return false;
    pages->setCurrentIndex(index);
    return check(editor.currentPage()=="dicegame","fixed selector opens actual manifest");
}
bool role(MenuEditorWindow& editor,const QString& id)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(auto* item:tree->findItems("*",Qt::MatchWildcard|Qt::MatchRecursive))
        if(item->toolTip(0)==id) { tree->setCurrentItem(item); return true; }
    return false;
}
void edit(MenuEditorWindow& editor,const char* field,const QString& value)
{
    auto* control=editor.findChild<DisplayPropertyEditor*>("dice_"+QString(field));
    if (check(control && control->isEnabled(),"actual display control is enabled"))
    {control->setText(value); QMetaObject::invokeMethod(control,"editingFinished",Qt::DirectConnection);}
}
bool dirty(MenuEditorWindow& editor) { return editor.currentProjectDocuments().first().dirty; }
}

bool testMenuDicePage()
{
    bool ok=true; QTemporaryDir temporary;
    const QString root=QDir::fromNativeSeparators(qEnvironmentVariable("JXQY_DICE_EDITOR_PRODUCT_ROOT",temporary.path()));
    const QString provider=root+"/provider", consumer=root+"/consumer";
    put(root+"/resources.ini","[Collection]\nCommonPath=common\n"); QDir().mkpath(root+"/common");
    pack(provider,"DICE_PROVIDER"); pack(consumer,"DICE_CONSUMER","DICE_PROVIDER");
    const auto original=fixtureManifest(); put(manifest(provider),original);
    QDir().mkpath(provider+"/image/ui"); QImage image(12,12,QImage::Format_ARGB32); image.fill(QColor(80,140,200));
    ok=check(image.save(provider+"/image/ui/dice-test.png"),"test media fixture writes")&&ok;
    image.fill(QColor(220,80,40)); ok=check(image.save(provider+"/image/ui/dice-other.png"),"alternate media writes")&&ok;
    const auto inherited=files(provider);
    {
        MenuEditorWindow editor; if(!open(editor,consumer)) return false;
        ok=check(editor.readOnlyReason().isEmpty()&&editor.pageSourcePath()==manifest(provider),"inherits same File route")&&ok;
        auto* canvas=editor.findChild<MenuPreviewCanvas*>();
        QImage preview(canvas->size(),QImage::Format_ARGB32);canvas->render(&preview);
        ok=check(canvas->getScaleFactor()>0&&!preview.isNull(),"production canvas renders the fixed dice view")&&ok;
        const auto before=files(consumer);
        ok=check(editor.saveCurrentPage()&&files(consumer)==before,"unmodified page creates no override")&&ok;
        role(editor,"Frame"); edit(editor,"Image","image/ui/dice-other.png");
        role(editor,"PlayerName"); edit(editor,"Color","0xff22aa44");
        ok=check(editor.findChild<DisplayPropertyEditor*>("dice_Width")->isHidden(),"point text does not expose ineffective dimensions")&&ok;
        role(editor,"Bet"); edit(editor,"Left","320");
        const auto history=MenuDiceTestAccess::history(editor);
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState"); for(int i=0;i<states->count();++i)states->setCurrentIndex(i);
        ok=check(MenuDiceTestAccess::history(editor)==history&&dirty(editor),"preview states preserve dirty/history")&&ok;
        QMetaObject::invokeMethod(&editor,"onUndo"); QMetaObject::invokeMethod(&editor,"onRedo");
        role(editor,"Bet"); ok=check(editor.findChild<DisplayPropertyEditor*>("dice_Left")->text()=="320","Undo/Redo restores full manifest values")&&ok;
        ok=check(editor.saveCurrentPage()&&!dirty(editor),"first inherited override saves")&&ok;
        ok=check(editor.pageSourcePath()==manifest(consumer)&&editor.findChild<QLabel*>("menuEditStatusLabel")->toolTip().isEmpty(),"saved resource becomes effective without a separate source display")&&ok;
        const auto saved=bytes(manifest(consumer));
        ok=check(saved.contains("CustomName=untouched")&&saved.contains("; name uses points only")&&saved.contains("Opaque=yes")&&saved.contains("Width=549")&&saved.contains("Face6="),"unknown data/comments and mandatory image contract preserved")&&ok;
        QMetaObject::invokeMethod(&editor,"onUndo");
        ok=check(editor.findChild<QLabel*>("menuEditStatusLabel")->text().contains(QCoreApplication::translate("MenuEditorWindow","（未保存）")),"Undo refreshes resident dirty information immediately")&&ok;
        ok=check(editor.saveCurrentPage(),"Undo across save point persists removed optional key")&&ok;
        INIFileEditor reverted;reverted.loadFromFile(manifest(consumer).toStdString());
        ok=check(reverted.get("Bet","Left").empty(),"Undo before first geometry edit returns runtime default on disk")&&ok;
        QMetaObject::invokeMethod(&editor,"onRedo");ok=check(editor.saveCurrentPage(),"Redo across saved undo persists geometry again")&&ok;
        const auto count=files(consumer).size(); ok=check(editor.saveCurrentPage()&&files(consumer).size()==count,"repeated save adds no files")&&ok;
        role(editor,"PlayerName"); edit(editor,"Font","0"); ok=check(!dirty(editor),"invalid new value rejected before history")&&ok;
        role(editor,"Bet"); edit(editor,"Top","258");
        const auto pending=files(consumer);
        QTimer modal; QObject::connect(&modal,&QTimer::timeout,[&](){for(auto* widget:QApplication::topLevelWidgets())
            if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor)box->accept();});modal.start(5);
        DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint point,int)
        {return point==DurableFileTransaction::FaultPoint::AfterPrepared?DurableFileTransaction::FaultAction::Fail:DurableFileTransaction::FaultAction::Continue;});
        const bool result=editor.saveCurrentPage(); DurableFileTransaction::setFaultInjectorForTests({}); modal.stop();
        ok=check(!result&&dirty(editor)&&files(consumer)==pending,"failed transaction keeps pending edit and bytes")&&ok;
        ok=check(editor.saveCurrentPage()&&!dirty(editor),"same pending edit saves after failure")&&ok;
    }
    for(int round=0;round<3;++round)
    {
        MenuEditorWindow editor; if(!open(editor,consumer))return false;
        role(editor,"Bet");ok=check(editor.findChild<DisplayPropertyEditor*>("dice_Left")->text()=="320","reopen retains authored reference and position")&&ok;
        edit(editor,"Top",QString::number(256+round));ok=check(editor.saveCurrentPage()&&files(consumer).size()==2,"three reopens retain bounded single manifest")&&ok;
    }
    {
        MenuEditorWindow editor; if(!open(editor,consumer))return false;
        role(editor,"Bet");edit(editor,"Top","");ok=check(editor.saveCurrentPage(),"clear optional field saves default")&&ok;
        INIFileEditor saved;saved.loadFromFile(manifest(consumer).toStdString());ok=check(saved.get("Bet","Top").empty(),"clear remains empty on disk")&&ok;
        edit(editor,"Top","259");
        const auto history=MenuDiceTestAccess::history(editor);put(manifest(consumer),bytes(manifest(consumer))+"; external edit\n");const auto before=files(consumer);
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
        ok=check(!editor.saveCurrentPage()&&dirty(editor)&&files(consumer)==before&&MenuDiceTestAccess::history(editor)==history,"external conflict preserves legal pending edit")&&ok;
        overwrite=true;
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&bytes(manifest(consumer)).contains("Top=259")&&
            bytes(manifest(consumer)).contains("external edit"),"explicit overwrite saves authored fields and retains unknown external text")&&ok;
        answer.stop();
    }
    for(int i=0;i<2;++i)
    {
        const auto path=root+"/blocked"+QString::number(i);pack(path,"DICE_BLOCKED"+QString::number(i),"DICE_PROVIDER",i==0);
        if(i==0)put(path+"/ini/ui/other.menu.ini","[menu]\nwindow=ini/ui/dicegame/window.ini\n");
        MenuEditorWindow editor;if(!open(editor,path))return false;
        const auto before=files(path);ok=check(!editor.readOnlyReason().isEmpty()&&!editor.saveCurrentPage()&&files(path)==before,"shared or shadowed first override blocked")&&ok;
    }
    ok=check(files(provider)==inherited,"all inherited media/manifest bytes unchanged")&&ok;
    std::cout<<"Dice editor product: "<<manifest(consumer).toStdString()<<'\n';
    return ok;
}
