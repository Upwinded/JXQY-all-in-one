#include "../ui/DisplayPropertyEditor.h"
#include <QtWidgets>
#define private public
#include "../ui/MenuPreviewCanvas.h"
#undef private
#include "MenuPreviewWindowCases.h"
#include "../ui/MenuEditorWindow.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <iostream>
#include <QScopeGuard>

struct MenuConversationTestAccess
{
    static QString page(const QString& text, int capacity, bool last)
    {
        return MenuEditorWindow::conversationPreviewPage(text, capacity, last);
    }
    static auto history(const MenuEditorWindow& editor)
    {
        return qMakePair(editor.history.size(), editor.historyIndex);
    }
};

namespace
{
QByteArray read(const QString& path) {QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();}
bool writeFile(const QString& path,const QByteArray& bytes)
{QDir().mkpath(QFileInfo(path).path());QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result;QDirIterator iterator(root,QDir::Files,QDirIterator::Subdirectories);
    while(iterator.hasNext()) {const auto path=iterator.next();result[QDir(root).relativeFilePath(path)]=read(path);}return result;
}
bool check(bool value,const QString& text) {if(!value) std::cerr<<"FAIL U3-B1: "<<text.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& editor) {return editor.currentProjectDocuments().first().dirty;}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& page,const QString& theme)
{
    if(!editor.setAssetsBasePath(pack)) return false;
    auto* themes=editor.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
    return check(editor.currentPage()==page&&editor.readOnlyReason().isEmpty(),"production page "+page+" "+theme+": "+editor.readOnlyReason());
}
bool select(MenuEditorWindow& editor,const QString& name)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(int i=0;i<tree->topLevelItemCount();++i) if(tree->topLevelItem(i)->text(1)==name) {tree->setCurrentItem(tree->topLevelItem(i));return true;}return false;
}
QString reference(const QString& aggregate,const QString& name)
{
    INIFileEditor ini;ini.loadFromFile(aggregate.toStdString());
    for(int i=1;;++i) {const auto section="component"+std::to_string(i);if(!ini.hasSection(section)) break;if(ini.get(section,"name")==name.toStdString()) return QString::fromStdString(ini.get(section,"file"));}return {};
}
bool testConversationPreviewBoundaries()
{
    bool ok = true;
    struct PageCase { QString text; int capacity; QString first; QString last; };
    const QList<PageCase> pages = {
        {{}, 3, {}, {}},
        {QStringLiteral("江湖"), 3, QStringLiteral("江湖"), QStringLiteral("江湖")},
        {QStringLiteral("天地玄黄宇宙洪荒"), 4, QStringLiteral("天地玄黄"), QStringLiteral("宇宙洪荒")},
        {QStringLiteral("天地玄黄宇宙洪荒日"), 4, QStringLiteral("天地玄黄"), QStringLiteral("日")}
    };
    for (const auto& page : pages)
    {
        ok = check(MenuConversationTestAccess::page(page.text,page.capacity,false)==page.first
            &&MenuConversationTestAccess::page(page.text,page.capacity,true)==page.last,
            "preview page boundaries cover empty, short, exact and remainder content") && ok;
    }
    QTemporaryDir temporary;
    if (!temporary.isValid()) return false;
    const QString root = temporary.path(), pack = root+"/pack";
    if (!writeFile(root+"/resources.ini","[Collection]\nCommonPath=common\n")
        ||!writeFile(pack+"/game_profile.ini","[Game]\nId=B1_PREVIEW_REGRESSION\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")
        ||!writeFile(pack+"/ini/ui/dialog/dialog.menu.ini","[menu]\nwindow=ini/ui/dialog/window.ini\n[component1]\nname=label\ntype=TalkLabel\nfile=ini/ui/dialog/label.ini\n[component2]\nname=head1\ntype=ImageContainer\nfile=ini/ui/dialog/head1.ini\n[component3]\nname=head2\ntype=ImageContainer\nfile=ini/ui/dialog/head2.ini\n")
        ||!writeFile(pack+"/ini/ui/dialog/window.ini","[Init]\nWidth=800\nHeight=300\n")
        ||!writeFile(pack+"/ini/ui/dialog/label.ini","[Init]\nLeft=140\nTop=20\nWidth=600\nHeight=180\nFont=20\nLineCount=3\nCharactersPerLine=17\nLineHeight=26\n")) return false;
    QDir().mkpath(pack+"/asf/portrait");
    for (const bool black : {false,true})
    {
        QImage image(100,100,QImage::Format_ARGB32);image.fill(black?Qt::black:Qt::transparent);
        {QPainter painter(&image);painter.fillRect(QRect(20,30,60,40),Qt::red);}
        if (!image.save(pack+"/asf/portrait/"+(black?"black.png":"transparent.png"))) return false;
    }
    const auto heads = [&](const QByteArray& left,const QByteArray& right,bool black=false)
    {
        return writeFile(pack+"/ini/ui/dialog/head1.ini","[Init]\nLeft=20\nTop=20\nWidth=80\nHeight=60\n"+left)
            &&writeFile(pack+"/ini/ui/dialog/head2.ini","[Init]\nLeft=700\nTop=20\nWidth=80\nHeight=60\n"+right)
            &&writeFile(pack+"/ini/ui/dialog/headfile.ini",black?"[PORTRAIT]\n0=black.png\n":"[PORTRAIT]\n0=transparent.png\n");
    };
    const auto component = [](MenuEditorWindow& editor,const QString& name)
    {
        for (const auto& value : editor.findChild<MenuPreviewCanvas*>()->components)
            if (value.name==name) return value;
        return PreviewComponent();
    };
    QJsonArray records;
    const auto frame = [&](const PreviewComponent& head,const QString& name)
    {
        MenuPreviewCanvas display;display.setMenuRect(QRect(0,0,800,300));display.setComponents({head});
        QImage image(display.size(),QImage::Format_ARGB32);image.fill(Qt::transparent);display.render(&image);
        const QString directory=qEnvironmentVariable("JXQY_TEST_CONVERSATION_PREVIEW_DIRECTORY");
        if (!directory.isEmpty())
        {
            QDir().mkpath(directory);ok=check(image.save(directory+"/regression-"+name+".png"),"portrait regression frame saved")&&ok;
        }
        records.append(QJsonObject{{"case",name},{"sourceWidth",head.image.width()},{"sourceHeight",head.image.height()},
            {"x",head.rect.x()},{"y",head.rect.y()},{"width",head.rect.width()},{"height",head.rect.height()}});
        return image;
    };
    const auto pixel = [](const QImage& image,const PreviewComponent& head,int x,int y)
    { return image.pixelColor(head.rect.topLeft()+QPoint(20+x,20+y)); };
    if (!heads("Stretch=true\nCropContent=true\n","Stretch=true\nCropContent=false\n")) return false;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")||!select(editor,"label")) return false;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");
        const QString sample=QCoreApplication::translate("MenuEditorWindow","对话内容示例，文字与头像由剧情提供。")+QString(400,QChar(0x6c5f));
        states->setCurrentIndex(4);QString first=component(editor,"label").text;first.remove('\n');
        states->setCurrentIndex(5);QString last=component(editor,"label").text;last.remove('\n');
        const int tail=(sample.size()-1)%51+1;
        ok=check(first==sample.left(51)&&last==sample.right(tail),"production long preview uses the actual final page, not the last full capacity")&&ok;
        records.append(QJsonObject{{"case","pagination"},{"sampleCharacters",sample.size()},{"first",first.size()},{"last",last.size()},{"expectedLast",tail}});
        auto* columns=editor.findChild<DisplayPropertyEditor*>("runtime_charactersperline");columns->setText("20");QMetaObject::invokeMethod(columns,"editingFinished",Qt::DirectConnection);
        last=component(editor,"label").text;last.remove('\n');
        ok=check(last==sample.right((sample.size()-1)%60+1)&&dirty(editor),"changing a legal column input immediately repaginates the last page")&&ok;
        const auto history=MenuConversationTestAccess::history(editor);const auto bytes=files(pack);
        auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
        for(int state=1;state<6;++state) for(int size=0;size<3;++size) {states->setCurrentIndex(state);viewport->setCurrentIndex(size);}
        ok=check(dirty(editor)&&history==MenuConversationTestAccess::history(editor)&&bytes==files(pack),"preview state and viewport preserve dirty, history and files")&&ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(!dirty(editor),"preview does not insert undo steps after the layout edit")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();states->setCurrentIndex(5);
        last=component(editor,"label").text;last.remove('\n');
        ok=check(last==sample.right((sample.size()-1)%60+1),"redo restores the edited page boundary")&&ok;
    }
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")) return false;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");states->setCurrentIndex(2);
        auto head=component(editor,"head1");auto image=frame(head,"fixed-crop-left");
        ok=check(head.image.size()==QSize(60,40)&&head.rect==QRect(20,20,80,60)&&pixel(image,head,5,5)==Qt::red,"fixed stretched portrait crops the transparent source before drawing")&&ok;
        states->setCurrentIndex(3);head=component(editor,"head2");image=frame(head,"fixed-uncropped-right");
        ok=check(head.image.size()==QSize(100,100)&&pixel(image,head,5,5)!=Qt::red&&pixel(image,head,40,30)==Qt::red,"right portrait retains its own disabled crop flag")&&ok;
    }
    if(!heads("Stretch=false\nCropContent=false\n","Stretch=false\nCropContent=true\n")) return false;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")) return false;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");states->setCurrentIndex(2);
        auto head=component(editor,"head1");auto image=frame(head,"fixed-original-size");
        ok=check(head.image.size()==QSize(100,100)&&pixel(image,head,25,35)==Qt::red&&pixel(image,head,10,10)!=Qt::red,"default non-stretched portrait keeps its source dimensions")&&ok;
        states->setCurrentIndex(3);head=component(editor,"head2");image=frame(head,"fixed-crop-original-size");
        ok=check(head.image.size()==QSize(60,40)&&head.rect==QRect(700,20,80,60)&&pixel(image,head,55,35)==Qt::red&&pixel(image,head,65,35)!=Qt::red,"cropped non-stretched right portrait draws natural content size without dialog reflow")&&ok;
    }
    if(!heads("Stretch=true\nCropContent=true\nKeepAspect=true\n","Stretch=true\nCropContent=true\n")) return false;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")) return false;
        editor.findChild<QComboBox*>("toolTipPreviewState")->setCurrentIndex(2);const auto head=component(editor,"head1");const auto image=frame(head,"fixed-crop-aspect");
        ok=check(head.image.size()==QSize(60,40)&&pixel(image,head,35,1)!=Qt::red&&pixel(image,head,35,30)==Qt::red&&pixel(image,head,35,58)!=Qt::red,"crop precedes aspect-fit and keeps the source ratio")&&ok;
    }
    if(!heads("Stretch=true\nCropContent=true\nCropBlack=false\n","Stretch=true\nCropContent=true\nCropBlack=true\n",true)) return false;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")) return false;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");states->setCurrentIndex(2);
        auto head=component(editor,"head1");auto image=frame(head,"fixed-black-retained");
        ok=check(head.image.size()==QSize(100,100)&&pixel(image,head,5,5)==Qt::black,"opaque black borders remain when this portrait does not crop black")&&ok;
        states->setCurrentIndex(3);head=component(editor,"head2");image=frame(head,"fixed-black-cropped");
        ok=check(head.image.size()==QSize(60,40)&&pixel(image,head,5,5)==Qt::red,"each portrait uses its own CropBlack value")&&ok;
    }
    if(!heads("Stretch=false\nCropContent=true\n","Stretch=false\nCropContent=false\n")) return false;
    {
        MenuEditorWindow editor;if(!open(editor,pack,"dialog","original")) return false;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");states->setCurrentIndex(2);
        auto head=component(editor,"head1");frame(head,"adaptive-left");
        ok=check(head.rect==QRect(20,240,60,40)&&head.image.size()==QSize(60,40)&&component(editor,"label").rect.x()==100,"head1 crop without stretch activates the existing dialog content positioning")&&ok;
        states->setCurrentIndex(3);head=component(editor,"head2");frame(head,"adaptive-right-own-flags");
        ok=check(head.rect==QRect(720,240,60,40)&&head.image.size()==QSize(100,100)&&component(editor,"label").rect.x()==20,"adaptive right position does not force the left portrait's display crop")&&ok;
        ok=check(!dirty(editor),"portrait preview examples remain outside the document")&&ok;
    }
    const QString directory=qEnvironmentVariable("JXQY_TEST_CONVERSATION_PREVIEW_DIRECTORY");
    if(!directory.isEmpty()) ok=writeFile(directory+"/preview-regression.json",QJsonDocument(records).toJson())&&ok;
    return ok;
}
bool exercise(const QString& pack,const QString& page,const QString& theme,int rounds,QJsonArray& records)
{
    const QString role=page=="dialog"?"label":"selectA";bool ok=true;QString previous;int count=-1;
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow editor;if(!open(editor,pack,page,theme)||!select(editor,role)) return false;
        auto* font=editor.findChild<QSpinBox*>("labelFontSpin");auto* top=editor.findChild<QSpinBox*>("topSpin");
        if(!check(font->isEnabled()&&top->isEnabled(),"verified display fields available")) return false;
        if(round==0)
        {
            const auto before=files(pack);auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
            ok=check(states->count()==(page=="dialog"?6:8),"only page-supported preview states")&&ok;
            for(int state=0;state<states->count();++state) for(int size=0;size<3;++size)
            {
                states->setCurrentIndex(state);viewport->setCurrentIndex(size);
                auto* canvas=editor.findChild<MenuPreviewCanvas*>();
                ok=check(canvas->menuRect.width()>0&&canvas->menuRect.height()>0,"nonempty production preview")&&ok;
                if(page=="choose") ok=check(canvas->windowStretch,"choice preview follows the runtime's forced background stretch")&&ok;
                if(page=="choose"&&state==2)
                {
                    bool hasHidden=false,hasOriginal=false;for(const auto& c:canvas->components) {hasHidden|=c.name=="choice-1";hasOriginal|=c.name=="choice-2";}
                    ok=check(!hasHidden&&hasOriginal,"preview retains script indices after hidden options")&&ok;
                }
                if(state>0) for(const auto& c:canvas->components) ok=check(!c.movable&&!c.resizable,"derived preview geometry cannot be written by canvas")&&ok;
                if(state>0&&size==0&&!qEnvironmentVariable("JXQY_TEST_CONVERSATION_PREVIEW_DIRECTORY").isEmpty())
                {
                    const QString path=qEnvironmentVariable("JXQY_TEST_CONVERSATION_PREVIEW_DIRECTORY")+"/"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(state)+".png";
                    QDir().mkpath(QFileInfo(path).path());QImage image(canvas->size(),QImage::Format_ARGB32);image.fill(Qt::transparent);QPainter painter(&image);canvas->render(&painter);painter.end();
                    ok=check(image.save(path),"production offscreen conversation preview image")&&ok;
                }
            }
            states->setCurrentIndex(0);viewport->setCurrentIndex(0);
            if(page=="choose")
            {
                auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
                ok=check(!editor.findChild<QCheckBox*>("menuWindowStretchCheck")->isEnabled(),"runtime-controlled choice stretch cannot be edited")&&ok;
                select(editor,role);
            }
            ok=check(!dirty(editor)&&files(pack)==before,"preview is separate from files, dirty and history")&&ok;
            const bool adaptive=page=="dialog"&&!editor.findChild<QSpinBox*>("leftSpin")->isEnabled();
            if(adaptive) ok=check(!editor.findChild<QSpinBox*>("widthSpin")->isEnabled(),"cropped portrait mode locks derived body bounds")&&ok;
        }
        const int start=top->value();top->setValue(start+1);
        if(round==0)
        {
            editor.findChild<QAction*>("menuEditorUndoAction")->trigger();ok=check(!dirty(editor),"undo restores original document")&&ok;
            editor.findChild<QAction*>("menuEditorRedoAction")->trigger();select(editor,role);
        }
        font->setValue(page=="dialog"?22:27);
        if(page=="dialog")
        {
            auto* color=editor.findChild<QLineEdit*>("labelColorEdit");color->setText("0xFF334466");QMetaObject::invokeMethod(color,"editingFinished",Qt::DirectConnection);
            auto* width=editor.findChild<QSpinBox*>("widthSpin");auto* height=editor.findChild<QSpinBox*>("heightSpin");
            if(width->isEnabled()) width->setValue(qMax(width->value(),374));
            if(height->isEnabled()) height->setValue(qMax(height->value(),100));
            const QMap<QString,QString> fields={{"linecount","3"},{"charactersperline","17"},{"lineheight","26"}};
            for(auto it=fields.cbegin();it!=fields.cend();++it) {auto* edit=editor.findChild<DisplayPropertyEditor*>("runtime_"+it.key());ok=check(edit&&edit->isEnabled(),"TalkLabel consumes "+it.key())&&ok;if(edit) {edit->setText(it.value());QMetaObject::invokeMethod(edit,"editingFinished",Qt::DirectConnection);}}
        }
        else
        {
            auto* color=editor.findChild<QLineEdit*>("normalColorEdit");ok=check(color&&color->isEnabled(),"normal color is editable through production control")&&ok;
            color->setText("0xFF229944");QMetaObject::invokeMethod(color,"editingFinished",Qt::DirectConnection);
            ok=check(!editor.findChild<QLineEdit*>("textEdit")->isEnabled(),"script option text stays read-only")&&ok;
        }
        if(!check(editor.saveCurrentPage()&&!dirty(editor),"production conversation save")) return false;
        const QString entry=editor.pageTargetPath(),resource=reference(entry,role);INIFileEditor ini;ini.loadFromFile((pack+"/"+resource).toStdString());
        ok=check(ini.getInteger("Init","Font")== (page=="dialog"?22:27)&&ini.getInteger("Init","Top")==start+1,"saved display fields read back from actual reference")&&ok;
        if(page=="dialog") ok=check(ini.getInteger("Init","LineCount")==3&&ini.getInteger("Init","CharactersPerLine")==17&&ini.getInteger("Init","LineHeight")==26,"TalkLabel fields persist")&&ok;
        else ok=check(ini.get("Init","NormalColor")=="0xff229944","normal color reaches the actual saved template")&&ok;
        if(round==0) count=files(pack).size();else ok=check(files(pack).size()==count&&resource==previous,"six reopens reuse owned component without file growth")&&ok;
        previous=resource;
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",theme},{"round",round},{"source",editor.pageSourcePath()},{"entry",entry},{"role",role},{"file",resource},{"font",page=="dialog"?22:27},{"files",files(pack).size()}});
    }
    MenuEditorWindow reopened;if(!open(reopened,pack,page,theme)||!select(reopened,role)) return false;
    ok=check(reopened.findChild<QSpinBox*>("labelFontSpin")->value()==(page=="dialog"?22:27),"final saved layout reopens through fixed page")&&ok;
    return ok;
}
}

bool testMenuConversations()
{
    const QFont oldFont=QApplication::font();const QString fontPath=qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");
    const int fontId=fontPath.isEmpty()?-1:QFontDatabase::addApplicationFont(fontPath);
    const auto restoreFont=qScopeGuard([&]() {QApplication::setFont(oldFont);if(fontId>=0) QFontDatabase::removeApplicationFont(fontId);});
    if(!fontPath.isEmpty()&&!check(fontId>=0,"explicit offscreen CJK font")) return false;
    if(fontId>=0) {QFont font=oldFont;font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first());QApplication::setFont(font);}
    const bool previewOk=testConversationPreviewBoundaries();
    QTemporaryDir temporary;
    if(!temporary.isValid()) return false;
    const QString root=temporary.path(),pack=root+"/pack";
    const auto write=[](const QString& name,const QByteArray& bytes)
    {
        QDir().mkpath(QFileInfo(name).path());QFile file(name);
        return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();
    };
    if(!write(root+"/resources.ini","[Collection]\nCommonPath=common\n")
        ||!write(pack+"/game_profile.ini","[Game]\nId=CONVERSATION_TEST\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")
        ||!write(pack+"/ini/ui/dialog/dialog.menu.ini","[menu]\nwindow=ini/ui/dialog/window.ini\n[component1]\nname=label\ntype=TalkLabel\nfile=ini/ui/dialog/label.ini\n[component2]\nname=head1\ntype=ImageContainer\nfile=ini/ui/dialog/head1.ini\n[component3]\nname=head2\ntype=ImageContainer\nfile=ini/ui/dialog/head2.ini\n")
        ||!write(pack+"/ini/ui/dialog/window.ini","[Init]\nWidth=640\nHeight=160\n")
        ||!write(pack+"/ini/ui/dialog/label.ini","[Init]\n; author comment\nUnknownField=keep\nLeft=20\nTop=20\nWidth=580\nHeight=100\nFont=20\nLineCount=3\n")
        ||!write(pack+"/ini/ui/dialog/head1.ini","[Init]\nWidth=64\nHeight=100\n")
        ||!write(pack+"/ini/ui/dialog/head2.ini","[Init]\nWidth=64\nHeight=100\n")) return false;
    MenuEditorWindow editor;
    if(!editor.setAssetsBasePath(pack)) return false;
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");
    bool ok=pages->findData("choose")>=0&&previewOk;
    if(!ok) std::cerr<<"FAIL U3-B1: fixed-page selector must offer choose"<<std::endl;
    pages->setCurrentIndex(pages->findData("dialog"));
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(int i=0;i<tree->topLevelItemCount();++i)
        if(tree->topLevelItem(i)->text(1)=="label") tree->setCurrentItem(tree->topLevelItem(i));
    const bool editable=editor.readOnlyReason().isEmpty()&&editor.findChild<QSpinBox*>("labelFontSpin")->isEnabled();
    if(!editable) std::cerr<<"FAIL U3-B1: production dialog label display fields must be editable"<<std::endl;
    ok=ok&&editable;
    QJsonArray synthetic;
    ok=exercise(pack,"dialog","original",1,synthetic)&&ok;
    const QString entry=pack+"/ini/ui/dialog/dialog.menu.ini",originalFile=reference(entry,"label");
    const auto originalBytes=read(pack+"/"+originalFile);
    ok=check(originalBytes.contains("; author comment")&&originalBytes.contains("UnknownField=keep"),"unknown fields and comments retain their owner")&&ok;
    writeFile(pack+"/ini/ui/other/other.menu.ini",("[menu]\nname=Other\n[component1]\nname=shared\ntype=TalkLabel\nfile="+originalFile+"\n").toUtf8());
    {
        MenuEditorWindow shared;if(!open(shared,pack,"dialog","original")||!select(shared,"label")) return false;
        shared.findChild<QSpinBox*>("labelFontSpin")->setValue(23);
        ok=check(shared.saveCurrentPage()&&reference(entry,"label")!=originalFile&&read(pack+"/"+originalFile)==originalBytes,"new external reference triggers independent copy on write")&&ok;
        auto* invalid=shared.findChild<DisplayPropertyEditor*>("runtime_linecount");invalid->setText("-1");QMetaObject::invokeMethod(invalid,"editingFinished",Qt::DirectConnection);
        ok=check(!dirty(shared),"invalid new line count rejected before dirty/history")&&ok;
        shared.findChild<QSpinBox*>("labelFontSpin")->setValue(24);
        const auto saved=read(entry);QFile::remove(entry);QDir().mkdir(entry);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&]() {for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&shared) box->accept();});timer.start(5);
        ok=check(!shared.saveCurrentPage()&&dirty(shared),"controlled failed save retains legal edits")&&ok;
        QDir().rmdir(entry);writeFile(entry,saved);timer.stop();ok=check(shared.saveCurrentPage()&&!dirty(shared),"failed preflight restores and retries without losing edits")&&ok;
    }
    {
        MenuEditorWindow window;if(!open(window,pack,"dialog","original")) return false;
        auto* tree=window.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));
        auto* scale=window.findChild<DisplayPropertyEditor*>("runtime_scale");auto* aspect=window.findChild<DisplayPropertyEditor*>("runtime_keepaspect");
        ok=check(scale&&aspect&&scale->isEnabled()&&aspect->isEnabled(),"panel transform inputs are available")&&ok;
        scale->setText("0.75");QMetaObject::invokeMethod(scale,"editingFinished",Qt::DirectConnection);
        aspect->setText("true");QMetaObject::invokeMethod(aspect,"editingFinished",Qt::DirectConnection);
        window.findChild<QComboBox*>("menuPreviewMode")->setCurrentIndex(1);
        ok=check(window.findChild<MenuPreviewCanvas*>()->menuRect.size()==QSize(480,120)
            &&window.findChild<MenuPreviewCanvas*>()->windowKeepAspect,"panel scale and aspect reach the actual canvas")&&ok;
        ok=check(window.saveCurrentPage(),"save panel display fields through production controls")&&ok;
        INIFileEditor menu,ini;menu.loadFromFile(entry.toStdString());ini.loadFromFile((pack+"/"+QString::fromStdString(menu.get("menu","window"))).toStdString());
        ok=check(ini.get("Init","Scale")=="0.75"&&ini.get("Init","KeepAspect")=="true"&&!ini.hasKey("Init","Image"),"panel transform edits persist sparsely")&&ok;
    }
    {
        MenuPreviewCanvas canvas;
        canvas.setMenuRect(QRect(0,0,80,80));canvas.resize(120,120);
        canvas.backgroundImage=QPixmap(40,20);canvas.backgroundImage.fill(Qt::red);
        canvas.setWindowStretch(true,true);
        QImage image(canvas.size(),QImage::Format_ARGB32);canvas.render(&image);
        ok=check(image.pixelColor(31,31)!=Qt::red&&image.pixelColor(31,51)==Qt::red,
            "aspect-fit panel background is centered without stretching the image")&&ok;
        canvas.setWindowStretch(true);canvas.render(&image);
        ok=check(image.pixelColor(31,31)==Qt::red,"other page calls retain the existing stretch behavior")&&ok;
    }
    {
        const QString labelFile=reference(entry,"label");
        writeFile(pack+"/"+labelFile,"[Init]\n; historical display values\nWidth=50000\nHeight=50000\nFont=10\nLineCount=0\nCharactersPerLine=0\nLineHeight=legacy\n");
        MenuEditorWindow guard;if(!open(guard,pack,"dialog","original")||!select(guard,"label")) return false;
        guard.findChild<QSpinBox*>("labelFontSpin")->setValue(1);
        ok=check(!dirty(guard),"new font cannot overflow the effective TalkLabel character count")&&ok;
        guard.findChild<QSpinBox*>("labelFontSpin")->setValue(11);
        ok=check(guard.saveCurrentPage(),"safe edit preserves historical automatic and unknown fields")&&ok;
        INIFileEditor ini;ini.loadFromFile((pack+"/"+reference(entry,"label")).toStdString());
        ok=check(ini.get("Init","LineHeight")=="legacy"&&ini.getInteger("Init","Width")==50000,"unmodified historical values remain original")&&ok;
    }
    {
        writeFile(root+"/common/ini/ui/qingyu/theme.ini","[Theme]\nName=fixture\n");
        QImage image(2,2,QImage::Format_ARGB32);image.fill(Qt::white);QDir().mkpath(root+"/common/asf/ui/qingyu");image.save(root+"/common/asf/ui/qingyu/panel.png");
        MenuEditorWindow fallback;if(!open(fallback,pack,"dialog","qingyu")) return false;
        ok=check(!fallback.pageSourcePath().contains("/qingyu/")&&fallback.currentPage()=="dialog","missing Qingyu page candidate selects the actual original entry")&&ok;
    }
    const QString input=qEnvironmentVariable("JXQY_TEST_CONVERSATION_INPUT"),output=qEnvironmentVariable("JXQY_TEST_CONVERSATION_OUTPUT");
    {
        const auto head=read(pack+"/ini/ui/dialog/head2.ini");QFile::remove(pack+"/ini/ui/dialog/head2.ini");
        MenuEditorWindow missing;missing.setAssetsBasePath(pack);auto* pages=missing.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("dialog"));
        ok=check(missing.currentPage()=="dialog"&&!missing.readOnlyReason().isEmpty()&&!missing.saveCurrentPage(),"missing fixed component config is diagnosed without creating a blank replacement")&&ok;
        writeFile(pack+"/ini/ui/dialog/head2.ini",head);
    }
    if(!input.isEmpty()&&!output.isEmpty())
    {
        if(!check(!QFileInfo::exists(output),"independent new authored collection")) return false;
        const auto frozen=files(input);for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=writeFile(output+"/"+it.key(),it.value())&&ok;
        QJsonArray inventory,records;
        const auto published=QJsonDocument::fromJson(read(input+"/published-scope.json")).array();QSet<QString> ids;for(const auto& id:published) ids.insert(id.toString());
        for(const QString& name:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(output+"/"+name);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id))) continue;
            for(const QString theme:{QString("original"),QString("qingyu")}) for(const QString page:{QString("dialog"),QString("choose")})
            {
                const QString source=context.source(page,theme);INIFileEditor menu;menu.loadFromFile(source.toStdString());QJsonArray references;
                const auto append=[&](const QString& role,const QString& type,const QString& reference)
                {const QString actual=context.readable(reference);QString provider;for(const auto& providerRoot:context.readRoots) if(actual.startsWith(providerRoot+"/",Qt::CaseInsensitive)) {provider=context.providers.value(EditorAssetPath::logicalComparisonKey(providerRoot));break;}
                    references.append(QJsonObject{{"role",role},{"type",type},{"reference",reference},{"source",actual},{"provider",provider}});};
                append("window","Panel",QString::fromStdString(menu.get("menu","window")));
                for(int i=1;;++i) {const auto section="component"+std::to_string(i);if(menu.get(section,"type").empty()) break;append(QString::fromStdString(menu.get(section,"name")),QString::fromStdString(menu.get(section,"type")),QString::fromStdString(menu.get(section,"file")));}
                MenuEditorWindow reader;reader.setAssetsBasePath(output+"/"+name);auto* themes=reader.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));auto* pages=reader.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
                inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"page",page},{"theme",theme},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"resource",context.resource(page,theme)},{"source",source},{"available",context.canLoad(page,theme)},{"writeTarget",reader.pageTargetPath()},{"readOnlyReason",reader.readOnlyReason()},{"references",references}});
            }
        }
        ok=check(inventory.size()==60,"three base games plus twelve published MODs have source records for both pages and themes")&&ok;
        for(const QString family:{QString("jxqy2"),QString("yycs"),QString("xjxqy")}) for(const QString theme:{QString("original"),QString("qingyu")})
        {
            const auto base=MenuPageContext::resolve(output+"/"+family);const QString id=QString::fromStdString(base.manifest.id),profile=QString::fromStdString(base.manifest.uiProfile);
            const QString pack=output+"/edit-"+family+"-"+theme;
            ok=writeFile(pack+"/game_profile.ini",("[Game]\nId=CONVERSATION_"+family+"_"+theme+"\n[Resource]\nDependencyId="+id+"\n[UI]\nProfile="+profile+"\nBaseId="+id+"\nPreferLocal=1\n").toUtf8())&&ok;
            ok=exercise(pack,"dialog",theme,1,records)&&ok;
            ok=exercise(pack,"choose",theme,family=="jxqy2"&&theme=="original"?6:1,records)&&ok;
        }
        const QString layered=output+"/edit-layered";
        ok=writeFile(layered+"/game_profile.ini","[Game]\nId=CONVERSATION_LAYERED\n[Resource]\nDependencyId=CONVERSATION_jxqy2_original\n[UI]\nProfile=JXQY2\nBaseId=CONVERSATION_jxqy2_original\nPreferLocal=1\n")&&ok;
        ok=exercise(layered,"dialog","original",1,records)&&ok;ok=exercise(layered,"choose","original",1,records)&&ok;
        const QString shadow=output+"/edit-shadow";
        writeFile(shadow+"/game_profile.ini","[Game]\nId=CONVERSATION_SHADOW\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=0\n");
        writeFile(shadow+"/ini/ui/dialog/dialog.menu.ini","[menu]\nname=UnusedLocalCopy\n");
        const auto shadowBytes=files(shadow);
        {MenuEditorWindow restricted;restricted.setAssetsBasePath(shadow);auto* pages=restricted.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("dialog"));
            ok=check(restricted.currentPage()=="dialog"&&!restricted.readOnlyReason().isEmpty()&&!restricted.saveCurrentPage()&&files(shadow)==shadowBytes,"PreferLocal=false does not write an ineffective local page")&&ok;}
        for(auto it=frozen.cbegin();it!=frozen.cend();++it) ok=check(read(output+"/"+it.key())==it.value(),"original shared input remains unchanged: "+it.key())&&ok;
        ok=check(files(input)==frozen,"input collection remains byte-identical")&&ok;
        ok=writeFile(output+"/conversation-inventory.json",QJsonDocument(inventory).toJson())&&ok;
        ok=writeFile(output+"/conversation-edits.json",QJsonDocument(records).toJson())&&ok;
        ok=writeFile(output+"/conversation-synthetic.json",QJsonDocument(synthetic).toJson())&&ok;
        QSet<QString> matrix;
        for(const auto& item:records)
        {const auto row=item.toObject();matrix.insert(row["pack"].toString()+"\t"+row["page"].toString()+"\t"+row["theme"].toString()+"\t"+row["entry"].toString()+"\t"+row["file"].toString());}
        QStringList rows=matrix.values();rows.sort();ok=writeFile(output+"/conversation-matrix.tsv",rows.join('\n').toUtf8()+"\n")&&ok;
    }
    return ok;
}
