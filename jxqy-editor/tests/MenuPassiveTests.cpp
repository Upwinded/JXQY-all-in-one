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

struct MenuPassiveTestAccess
{
    static auto history(const MenuEditorWindow& editor) {return qMakePair(editor.history.size(),editor.historyIndex);}
    static bool qingyu(const MenuEditorWindow& editor) {return editor.effectiveQingyuTheme();}
    static bool changeText(MenuEditorWindow& editor)
    {
        const auto& component=editor.currentDefinition.components.first();const auto original=editor.propertiesForResource(component.file);auto value=original;
        value.text="forbidden";value.rawValues["text"]="forbidden";
        const auto before=history(editor);
        const bool result=editor.stageComponentProperties(component.editorId,component.file,value,component.type,false,nullptr);
        const auto after=editor.propertiesForResource(component.file);
        return result&&after.text==original.text&&after.rawValues==original.rawValues&&before==history(editor);
    }
    static QString& name(MenuEditorWindow& editor) {return editor.currentDefinition.components.first().name;}
    static QJsonArray references(MenuEditorWindow& editor)
    {
        QJsonArray result;
        const auto append=[&](const QString& role,const QString& reference)
        {
            const auto source=editor.pageResources.readable(reference);QString provider;
            for(const auto& root:editor.pageResources.readRoots) if(source.startsWith(root+"/",Qt::CaseInsensitive)) {provider=editor.pageResources.providers.value(EditorAssetPath::logicalComparisonKey(root));break;}
            result.append(QJsonObject{{"role",role},{"reference",reference},{"source",source},{"provider",provider}});
        };
        append("window",editor.currentDefinition.windowFile);
        for(const auto& component:editor.currentDefinition.components) append(component.name,component.file);
        return result;
    }
};

namespace
{
QByteArray read(const QString& path) {QFile file(path);return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();}
bool write(const QString& path,const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).path());QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();
}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result;QDirIterator iterator(root,QDir::Files,QDirIterator::Subdirectories);
    while(iterator.hasNext()) {const auto path=iterator.next();result[QDir(root).relativeFilePath(path)]=read(path);}return result;
}
bool check(bool value,const QString& description) {if(!value) std::cerr<<"FAIL U3-B2: "<<description.toStdString()<<std::endl;return value;}
bool dirty(MenuEditorWindow& editor) {return editor.currentProjectDocuments().first().dirty;}
bool open(MenuEditorWindow& editor,const QString& pack,const QString& page,const QString& theme)
{
    if(!editor.setAssetsBasePath(pack)) return false;
    auto* themes=editor.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));
    auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(page));
    return check(editor.currentPage()==page&&editor.readOnlyReason().isEmpty()
        &&(theme!="qingyu"||MenuPassiveTestAccess::qingyu(editor)),"production page and effective theme "+page+" "+theme+": "+editor.readOnlyReason());
}
bool select(MenuEditorWindow& editor,const QString& name)
{
    auto* tree=editor.findChild<QTreeWidget*>("componentTree");
    for(int i=0;i<tree->topLevelItemCount();++i) if(tree->topLevelItem(i)->text(1)==name) {tree->setCurrentItem(tree->topLevelItem(i));return true;}return false;
}
QString reference(const QString& entry,const QString& role)
{
    INIFileEditor ini;ini.loadFromFile(entry.toStdString());
    for(int i=1;;++i) {const auto section="component"+std::to_string(i);if(!ini.hasSection(section)) break;if(ini.get(section,"name")==role.toStdString()) return QString::fromStdString(ini.get(section,"file"));}return {};
}
bool exercise(const QString& pack,const QString& page,const QString& theme,int rounds,QJsonArray& records)
{
    bool ok=true;QString previous;int count=-1;const QString role=page=="message"?"label":"timeLabel";
    for(int round=0;round<rounds;++round)
    {
        MenuEditorWindow editor;if(!open(editor,pack,page,theme)||!select(editor,role)) return false;
        auto* font=editor.findChild<QSpinBox*>("labelFontSpin");auto* top=editor.findChild<QSpinBox*>("topSpin");
        ok=check(font->isEnabled()&&top->isEnabled()&&!editor.findChild<QWidget*>("textEdit")->isEnabled(),"display fields enabled and dynamic text readonly")&&ok;
        ok=check(MenuPassiveTestAccess::changeText(editor)&&!dirty(editor),"property staging filters dynamic text without dirty or history")&&ok;
        if(page=="message") ok=check(!editor.findChild<QCheckBox*>("autoShrinkCheck")->isEnabled()&&!editor.findChild<DisplayPropertyEditor*>("runtime_autonextline")->isEnabled(),"message forced wrapping and shrink are readonly")&&ok;
        auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");auto viewport=std::make_unique<MenuPreviewWindowCases>(editor);
        const auto history=MenuPassiveTestAccess::history(editor);const auto before=files(pack);
        if(round==0) for(int state=0;state<states->count();++state) for(int size=0;size<3;++size)
        {
            states->setCurrentIndex(state);viewport->setCurrentIndex(size);auto* canvas=editor.findChild<MenuPreviewCanvas*>();
            for(const auto& component:canvas->components) if(component.name==role)
            {
                ok=check(component.passiveTextPreview,"actual passive text rendering branch")&&ok;
                if(page=="timer")
                {
                    const QString expected=state==2?"01分00秒":state==3?"00分00秒":state==4?"100分01秒":"01分01秒";
                    ok=check(component.text==expected&&component.visible==(state<5),"timer format and hidden/stopped states")&&ok;
                }
                if(state>0) ok=check(!component.movable&&!component.resizable,"state preview cannot write derived geometry")&&ok;
            }
            if(page=="message"&&state==4)
            {
                auto* info=editor.findChild<QLabel*>("conversationLayoutResult");const auto base=info->property("basePanel").toRect(),final=info->property("finalPanel").toRect();
                QList<QRect> context;for(const auto& c:canvas->components) if(c.editorId.startsWith("passive-context-")) context.append(c.rect.translated(final.topLeft()));
                if(context.size()==2) ok=check(base.intersects(context[0])?final.y()==context[1].y()-base.height()-12:final==base,"message final position follows actual timer/bottom context")&&ok;
            }
            if(state>0&&size==0&&!qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY").isEmpty())
            {
                const QString path=qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY")+"/"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(state)+".png";
                QDir().mkpath(QFileInfo(path).path());QImage image(canvas->size(),QImage::Format_ARGB32);canvas->render(&image);ok=check(image.save(path),"offscreen passive frame saved")&&ok;
                if(page=="message"&&state==3)
                {
                    int red=0,alpha=255;
                    for(const auto& component:canvas->components) if(component.name==role) alpha=qAlpha(component.color);
                    for(int y=0;y<image.height();++y) for(int x=0;x<image.width();++x)
                    {const QRgb pixel=image.pixel(x,y);if(qRed(pixel)*255>220*alpha&&qGreen(pixel)<40&&qBlue(pixel)<40) ++red;}
                    ok=check(red>4,"message preview retains tag alpha and draws red glyphs: "+QFileInfo(pack).fileName())&&ok;
                }
            }
        }
        ok=check(!dirty(editor)&&history==MenuPassiveTestAccess::history(editor)&&before==files(pack),"states/viewports preserve document, history and disk")&&ok;
        states->setCurrentIndex(0);viewport->setCurrentIndex(0);select(editor,role);
        top->setValue(top->value()+1);editor.findChild<QAction*>("menuEditorUndoAction")->trigger();ok=check(!dirty(editor),"undo restores passive display edit")&&ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();select(editor,role);font->setValue(22);
        auto* minimum=editor.findChild<DisplayPropertyEditor*>("runtime_minimumfont");minimum->setText("8");QMetaObject::invokeMethod(minimum,"editingFinished",Qt::DirectConnection);
        if(page=="timer") editor.findChild<QCheckBox*>("autoShrinkCheck")->setChecked(true);
        auto* color=editor.findChild<QLineEdit*>("labelColorEdit");color->setText("0xFF229944");QMetaObject::invokeMethod(color,"editingFinished",Qt::DirectConnection);
        const QString entry=editor.pageTargetPath();
        ok=check(editor.saveCurrentPage()&&!dirty(editor)&&editor.pageSourcePath()==entry,"save creates selected local entry and refreshes source")&&ok;
        const auto ref=reference(entry,role);const int current=files(pack).size();
        if(round>0) ok=check(previous==ref&&count==current,"reopen saves reuse owned file and reference")&&ok;
        previous=ref;count=current;INIFileEditor ini;ini.loadFromFile((pack+"/"+ref).toStdString());
        ok=check(ini.getInteger("Init","Font")==22,"saved passive font reopens")&&ok;
        ok=check(ini.getInteger("Init","MinimumFont")==8,"real minimum font field persists")&&ok;
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",theme},{"round",round},{"entry",entry},{"file",ref},{"files",count},{"references",MenuPassiveTestAccess::references(editor)}});
    }
    return ok;
}

bool testPassiveMinimumFontDefaults()
{
    QTemporaryDir directory;if(!directory.isValid()) return false;
    bool ok=true;
    const auto render=[](const PreviewComponent& component)
    {
        MenuPreviewCanvas canvas;canvas.setMenuRect(QRect(0,0,180,100));canvas.setBackgroundColor(Qt::black);canvas.setComponents({component});
        QImage image(canvas.size(),QImage::Format_ARGB32);image.fill(Qt::black);canvas.render(&image);return image;
    };
    for(const QString& page:QStringList{"message","timer"})
    {
        QMap<QString,QImage> frames;
        const QString role=page=="message"?"label":"timeLabel",entry=page=="message"?"msgbox.menu.ini":"timer.menu.ini",relative="ini/ui/"+page+"/";
        for(const QString& mode:QStringList{"absent","blank","seven","different","invalid"})
        {
            const QString collection=directory.path()+"/"+page+"-"+mode,provider=collection+"/provider",active=mode=="blank"?collection+"/active":provider;
            const QString id="MINIMUM_"+page+"_"+mode;
            QByteArray label="[Init]\n; minimum font author comment\nUnknownMinimum=preserve\nLeft=20\nTop=20\nWidth=64\nHeight=10\nFont=28\nColor=255,255,255\nAutoShrink=true\nAutoNextLine=true\n";
            if(mode!="absent") label+=("MinimumFont="+(mode=="blank"?QString():mode=="seven"?QString("7"):mode=="different"?QString("14"):QString("bad"))+"\n").toUtf8();
            if(!write(collection+"/resources.ini","[Collection]\nCommonPath=common\n")
                ||!write(provider+"/game_profile.ini",("[Game]\nId="+id+"\n[UI]\nProfile=JXQY2\nPreferLocal=1\n").toUtf8())
                ||!write(provider+"/"+relative+entry,("[menu]\nwindow="+relative+"window.ini\n[component1]\nname="+role+"\ntype=Label\nfile="+relative+"label.ini\n").toUtf8())
                ||!write(provider+"/"+relative+"window.ini","[Init]\nWidth=180\nHeight=100\n")||!write(provider+"/"+relative+"label.ini",label)) return false;
            if(mode=="blank"&&!write(active+"/game_profile.ini",("[Game]\nId="+id+"_ACTIVE\n[Resource]\nDependencyId="+id+"\n[UI]\nProfile=JXQY2\nBaseId="+id+"\nPreferLocal=1\n").toUtf8())) return false;
            QDir().mkpath(collection+"/common");const auto source=files(provider);
            {
                MenuEditorWindow editor;
                if(mode=="invalid")
                {
                    editor.setAssetsBasePath(active);editor.selectPage(page);
                    ok=check(!editor.readOnlyReason().isEmpty()&&!dirty(editor),"nonempty invalid minimum remains readonly: "+page)&&ok;continue;
                }
                if(!open(editor,active,page,"original")||!select(editor,role)) return false;
                const auto unchanged=files(collection);const auto history=MenuPassiveTestAccess::history(editor);
                auto* states=editor.findChild<QComboBox*>("toolTipPreviewState");states->setCurrentIndex(page=="message"?2:4);
                const auto* canvas=editor.findChild<MenuPreviewCanvas*>();bool found=false;
                for(const auto& component:canvas->components) if(component.name==role) {frames[mode]=render(component);found=true;}
                ok=check(found&&!dirty(editor)&&history==MenuPassiveTestAccess::history(editor)&&unchanged==files(collection),"default minimum preview preserves history and disk: "+page+" "+mode)&&ok;
                if(!qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY").isEmpty())
                {
                    const QString path=qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY")+"/minimum-"+page+"-"+mode+".png";
                    QDir().mkpath(QFileInfo(path).path());ok=check(frames[mode].save(path),"minimum font frame saved")&&ok;
                }
                if(mode=="blank")
                {
                    states->setCurrentIndex(0);select(editor,role);editor.findChild<QSpinBox*>("labelFontSpin")->setValue(27);
                    ok=check(editor.saveCurrentPage()&&!dirty(editor),"inherited blank minimum saves another field: "+page)&&ok;
                    const QString local=active+"/"+reference(editor.pageTargetPath(),role);INIFileEditor saved;saved.loadFromFile(local.toStdString());
                    ok=check(saved.hasKey("Init","MinimumFont")&&saved.get("Init","MinimumFont").empty()&&saved.getInteger("Init","Font")==27
                        &&read(local).contains("; minimum font author comment")&&read(local).contains("UnknownMinimum=preserve")&&source==files(provider),"blank key, author text and inherited source preserved: "+page)&&ok;
                    const QString output=qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY");
                    if(!output.isEmpty()) ok=check(write(output+"/minimum-saved-"+page+"-blank.ini",read(local)),"blank saved evidence retained")&&ok;
                }
            }
            if(mode=="blank")
            {
                MenuEditorWindow editor;if(!open(editor,active,page,"original")||!select(editor,role)) return false;
                auto* minimum=editor.findChild<DisplayPropertyEditor*>("runtime_minimumfont");
                ok=check(minimum->text().isEmpty()&&editor.findChild<QSpinBox*>("labelFontSpin")->value()==27&&!dirty(editor),"blank default survives destruction and reopening: "+page)&&ok;
                minimum->setText("12");QMetaObject::invokeMethod(minimum,"editingFinished",Qt::DirectConnection);
                ok=check(editor.saveCurrentPage(),"explicit minimum saves through controls: "+page)&&ok;
                minimum->clear();QMetaObject::invokeMethod(minimum,"editingFinished",Qt::DirectConnection);
                ok=check(editor.saveCurrentPage()&&!dirty(editor),"cleared minimum restores default through controls: "+page)&&ok;
                const QString local=active+"/"+reference(editor.pageTargetPath(),role);INIFileEditor saved;saved.loadFromFile(local.toStdString());
                ok=check(!saved.hasKey("Init","MinimumFont")&&source==files(provider),"explicit clear removes local key without modifying dependency: "+page)&&ok;
                const QString output=qEnvironmentVariable("JXQY_TEST_PASSIVE_PREVIEW_DIRECTORY");
                if(!output.isEmpty()) ok=check(write(output+"/minimum-saved-"+page+"-cleared.ini",read(local)),"cleared saved evidence retained")&&ok;
            }
        }
        ok=check(frames["absent"]==frames["blank"]&&frames["blank"]==frames["seven"],"absent/blank/seven share the production preview: "+page)&&ok;
        ok=check(frames["different"]!=frames["seven"],"explicit different minimum is honored: "+page)&&ok;
    }
    return ok;
}
}

bool testMenuPassivePages()
{
    const QFont oldFont=QApplication::font();const auto fontPath=qEnvironmentVariable("JXQY_TEST_EDITOR_FONT");
    const int fontId=fontPath.isEmpty()?-1:QFontDatabase::addApplicationFont(fontPath);
    const auto restore=qScopeGuard([&]() {QApplication::setFont(oldFont);if(fontId>=0) QFontDatabase::removeApplicationFont(fontId);});
    if(fontId>=0) {auto font=oldFont;font.setFamily(QFontDatabase::applicationFontFamilies(fontId).first());QApplication::setFont(font);}
    QTemporaryDir directory;if(!directory.isValid()) return false;const QString root=directory.path(),pack=root+"/pack";
    if(!write(root+"/resources.ini","[Collection]\nCommonPath=common\n")||!write(pack+"/game_profile.ini","[Game]\nId=PASSIVE_TEST\n[UI]\nProfile=JXQY2\nPreferLocal=1\n")) return false;
    for(const QString& page:QStringList{"message","timer"})
    {
        const QString entry=page=="message"?"msgbox":"timer",role=page=="message"?"label":"timeLabel";
        if(!write(pack+"/ini/ui/"+page+"/"+entry+".menu.ini",("[menu]\nwindow=ini/ui/"+page+"/window.ini\n[component1]\nname="+role+"\ntype=Label\nfile=ini/ui/"+page+"/label.ini\n").toUtf8())
            ||!write(pack+"/ini/ui/"+page+"/window.ini","[Init]\nWidth=400\nHeight=80\n")
            ||!write(pack+"/ini/ui/"+page+"/label.ini","[Init]\n; passive author comment\nUnknownPassive=keep\nText=runtime placeholder\nLeft=12\nTop=12\nWidth=376\nHeight=56\nFont=18\nAutoNextLine=false\nAutoShrink=false\n")) return false;
    }
    bool ok=testPassiveMinimumFontDefaults();QJsonArray records;
    for(const QString& page:QStringList{"message","timer"}) ok=exercise(pack,page,"original",1,records)&&ok;
    {
        const QString entry=pack+"/ini/ui/message/msgbox.menu.ini",source=reference(entry,"label");const auto bytes=read(pack+"/"+source);
        write(pack+"/ini/ui/other/other.menu.ini",("[component1]\nname=shared\ntype=Label\nfile="+source+"\n").toUtf8());
        MenuEditorWindow editor;if(!open(editor,pack,"message","original")||!select(editor,"label")) return false;
        editor.findChild<QSpinBox*>("labelFontSpin")->setValue(23);
        QTimer timer;QObject::connect(&timer,&QTimer::timeout,[&]() {for(auto* widget:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(widget);box&&box->parentWidget()==&editor) box->accept();});timer.start(5);
        const QString name=MenuPassiveTestAccess::name(editor);MenuPassiveTestAccess::name(editor)="invalid";
        const auto unchanged=files(pack);ok=check(!editor.saveCurrentPage()&&dirty(editor)&&unchanged==files(pack),"invalid role rejected before write")&&ok;MenuPassiveTestAccess::name(editor)=name;
        const auto original=read(entry);QFile::remove(entry);QDir().mkdir(entry);
        ok=check(!editor.saveCurrentPage()&&dirty(editor),"controlled save failure keeps pending display edit")&&ok;
        QDir().rmdir(entry);write(entry,original);timer.stop();ok=check(editor.saveCurrentPage(),"restored transaction target saves edit")&&ok;
        const auto newSource=reference(entry,"label");ok=check(newSource!=source&&read(pack+"/"+source)==bytes,"new shared reference splits local ownership")&&ok;
        ok=check(read(pack+"/"+newSource).contains("; passive author comment")&&read(pack+"/"+newSource).contains("UnknownPassive=keep"),"unknown fields/comments preserved")&&ok;
    }
    const QString input=qEnvironmentVariable("JXQY_TEST_PASSIVE_INPUT"),output=qEnvironmentVariable("JXQY_TEST_PASSIVE_OUTPUT");
    if(input.isEmpty()||output.isEmpty()) return ok;
    if(!check(!QFileInfo::exists(output),"new physical output collection")) return false;
    const auto frozen=files(input);for(auto i=frozen.cbegin();i!=frozen.cend();++i) if(!write(output+"/"+i.key(),i.value())) return false;
    QJsonArray inventory,authored;QSet<QString> ids;for(const auto& id:QJsonDocument::fromJson(read(input+"/published-scope.json")).array()) ids.insert(id.toString());
    for(const auto& folder:QDir(output).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
    {
        const auto context=MenuPageContext::resolve(output+"/"+folder);if(!context.valid||!ids.contains(QString::fromStdString(context.manifest.id))) continue;
        for(const QString& page:QStringList{"message","timer"}) for(const QString& theme:QStringList{"original","qingyu"})
        {
            MenuEditorWindow reader;reader.setAssetsBasePath(output+"/"+folder);auto* themes=reader.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));reader.selectPage(page);
            inventory.append(QJsonObject{{"id",QString::fromStdString(context.manifest.id)},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"page",page},{"theme",theme},{"source",reader.pageSourcePath()},{"target",reader.pageTargetPath()},{"readOnly",reader.readOnlyReason()},{"references",MenuPassiveTestAccess::references(reader)}});
        }
    }
    ok=check(inventory.size()==60,"fifteen identities, two pages/themes have real source or missing records")&&ok;
    for(const QString& family:QStringList{"jxqy2","yycs","xjxqy"}) for(const QString& theme:QStringList{"original","qingyu"})
    {
        const auto context=MenuPageContext::resolve(output+"/"+family);const QString pack=output+"/passive-"+family+"-"+theme;
        write(pack+"/game_profile.ini",("[Game]\nId=PASSIVE_"+family+"_"+theme+"\n[Resource]\nDependencyId="+QString::fromStdString(context.manifest.id)+"\n[UI]\nProfile="+QString::fromStdString(context.manifest.uiProfile)+"\nBaseId="+QString::fromStdString(context.manifest.id)+"\nPreferLocal=1\n").toUtf8());
        for(const QString& page:QStringList{"message","timer"})
        {
            if(context.source(page,theme).isEmpty())
            {MenuEditorWindow missing;missing.setAssetsBasePath(pack);auto* themes=missing.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(theme));missing.selectPage(page);ok=check(!missing.readOnlyReason().isEmpty()&&!missing.saveCurrentPage(),"missing definition stays readonly without blank template")&&ok;continue;}
            ok=exercise(pack,page,theme,family=="jxqy2"&&theme=="original"&&page=="message"?6:1,authored)&&ok;
        }
    }
    for(const auto& variant:QStringList{"layered","separate"})
    {
        const QString pack=output+"/passive-"+variant;
        write(pack+"/game_profile.ini",("[Game]\nId=PASSIVE_"+variant+"\n[Resource]\nDependencyId=PASSIVE_jxqy2_qingyu\n[UI]\nProfile=JXQY2\nBaseId=PASSIVE_jxqy2_qingyu\nPreferLocal=1\n").toUtf8());
        for(const QString& page:variant=="layered"?QStringList{"message","timer"}:QStringList{"message"}) ok=exercise(pack,page,"qingyu",1,authored)&&ok;
        if(variant=="separate")
        {
            MenuEditorWindow editor;if(!open(editor,pack,"message","qingyu")) return false;auto* tree=editor.findChild<QTreeWidget*>("componentTree");tree->setCurrentItem(tree->topLevelItem(0));editor.findChild<QSpinBox*>("menuWindowAlignYSpin")->setValue(180);ok=check(editor.saveCurrentPage(),"author nonintersecting position through controls")&&ok;
            auto record=authored.last().toObject();record["files"]=files(pack).size();record["references"]=MenuPassiveTestAccess::references(editor);authored[authored.size()-1]=record;
        }
    }
    const QString shadow=output+"/passive-shadow";write(shadow+"/game_profile.ini","[Game]\nId=PASSIVE_SHADOW\n[Resource]\nDependencyId=JXQY2\n[UI]\nProfile=JXQY2\nBaseId=JXQY2\nPreferLocal=0\n");
    {MenuEditorWindow editor;editor.setAssetsBasePath(shadow);editor.selectPage("message");ok=check(!editor.readOnlyReason().isEmpty()&&!editor.saveCurrentPage(),"shadowed local entry cannot promise runtime effect")&&ok;}
    for(auto i=frozen.cbegin();i!=frozen.cend();++i) ok=check(read(output+"/"+i.key())==i.value(),"provider input unchanged")&&ok;
    ok=check(files(input)==frozen,"frozen input unchanged")&&ok;
    write(output+"/passive-inventory.json",QJsonDocument(inventory).toJson());write(output+"/passive-edits.json",QJsonDocument(authored).toJson());
    QSet<QString> rows;for(const auto& value:authored) {const auto row=value.toObject();rows.insert(row["pack"].toString()+"\t"+row["page"].toString()+"\t"+row["theme"].toString()+"\t"+row["file"].toString());}
    auto matrix=rows.values();matrix.sort();write(output+"/passive-matrix.tsv",matrix.join('\n').toUtf8()+"\n");
    return ok;
}
