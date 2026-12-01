#include "../ui/MenuEditorWindow.h"
#include "../core/DurableFileTransaction.h"
#include "../core/INIFileEditor.h"
#include "../core/EditorAssetPath.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLayout>
#include <QMessageBox>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <iostream>

namespace
{
QByteArray bytes(const QString& path)
{
    QFile file(path); if (!file.open(QIODevice::ReadOnly)) return {}; return file.readAll();
}
bool write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).path()); QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}
QMap<QString,QByteArray> files(const QString& root)
{
    QMap<QString,QByteArray> result;
    QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);
    while (it.hasNext()) { const auto p=it.next(); result[QDir(root).relativeFilePath(p)]=bytes(p); }
    return result;
}
bool check(bool value,const QString& message)
{
    if (!value) std::cerr << "FAIL U2-B: " << message.toStdString() << std::endl;
    return value;
}
QString provider(const MenuPageContext& context,const QString& source)
{
    for(const auto& root:context.allReadRoots())
        if(EditorAssetPath::isLexicallyInside(root,source)) return context.providers.value(EditorAssetPath::logicalComparisonKey(root));
    return {};
}
bool select(QTreeWidget* tree,const QString& name)
{
    for (int i=0;i<tree->topLevelItemCount();++i)
        if (tree->topLevelItem(i)->text(1)==name) { tree->setCurrentItem(tree->topLevelItem(i));return true; }
    return false;
}
bool edit(const QString& pack,const QString& page,bool themed,QJsonArray& records)
{
    bool ok=true; int stableCount=-1; QString lastReference; int lastLeft=0;
    for (int round=0;round<6;++round)
    {
        MenuEditorWindow editor; if (!editor.setAssetsBasePath(pack)) return false;
        auto* theme=editor.findChild<QComboBox*>("menuThemeCombo");theme->setCurrentIndex(theme->findData(themed?"qingyu":"original"));
        const QString actualPage=MenuPageContext::resolve(pack).menuPageForRole(page,themed?"qingyu":"original");
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(actualPage));
        if (!check(editor.currentPage()==actualPage && editor.readOnlyReason().isEmpty(),"fixed page editable: "+page+" "+editor.readOnlyReason()))
        {
            const auto context=MenuPageContext::resolve(pack);
            std::cerr << "context " << pack.toStdString() << " page=" << editor.currentPage().toStdString() << " actual=" << editor.pageSourcePath().toStdString() << " source=" << context.source(page,themed?"qingyu":"original").toStdString() << " roots=" << context.readRoots.join("|").toStdString() << std::endl;
            return false;
        }
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");
        auto* undo=editor.findChild<QAction*>("menuEditorUndoAction");auto* redo=editor.findChild<QAction*>("menuEditorRedoAction");
        const auto dirty=[&](){return editor.currentProjectDocuments().first().dirty;};
        const auto render=[&](int state)
        {
            const QString directory=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
            if(directory.isEmpty() || round!=0 || !pack.contains("products")) return;
            QDir().mkpath(directory);editor.resize(1280,900);editor.ensurePolished();
            if(editor.layout()) editor.layout()->activate();
            QImage image(editor.size(),QImage::Format_ARGB32);image.fill(Qt::transparent);editor.render(&image);
            ok=check(image.save(directory+"/editor-"+QFileInfo(pack).fileName()+"-"+page+"-"+QString::number(themed)+"-"+QString::number(state)+".png"),"render production editor offscreen") && ok;
        };
        const auto before=files(pack); const auto source=editor.pageSourcePath();
        if (page=="partnerhead")
        {
            auto* preview=editor.findChild<QComboBox*>("partnerHeadPreviewState");
            for(int i=0;i<preview->count();++i) { preview->setCurrentIndex(i);render(i); }
            preview->setCurrentIndex(0);
        }
        ok=check(!dirty() && !undo->isEnabled() && (page!="partnerhead" || (editor.saveCurrentPage() && files(pack)==before)),"default/preview/no-op save is clean and writes nothing") && ok;
        const QString object=page=="partnerhead"?"head":"characterSelector";
        if (!select(tree,object)) return check(false,"real fixed component exists: "+object);
        auto* left=editor.findChild<QSpinBox*>("leftSpin");const int previous=left->value();
        ok=check(left->isEnabled(),"geometry editable") && ok;
        ok=check(!editor.findChild<QLineEdit*>("nameEdit")->isEnabled() && !editor.findChild<QLineEdit*>("textEdit")->isEnabled(),"identity and dynamic text read-only") && ok;
        const int componentCount=tree->topLevelItemCount();
        for(const char* slot:{"onAddComponent","onRemoveComponent","onDefinitionPropertyChanged"}) QMetaObject::invokeMethod(&editor,slot,Qt::DirectConnection);
        ok=check(!dirty() && tree->topLevelItemCount()==componentCount,"structural slots reject before mutation") && ok;
        select(tree,object);left->setValue(previous+1);
        ok=check(dirty() && undo->isEnabled(),"geometry records real operation") && ok;
        undo->trigger();select(tree,object);
        ok=check(!dirty() && left->value()==previous,"Undo restores defaults or configured values") && ok;
        redo->trigger();select(tree,object);
        ok=check(dirty() && left->value()==previous+1,"Redo restores ownership and geometry") && ok;
        if(page=="partnerhead")
        {
            auto* stretch=editor.findChild<QCheckBox*>("stretchCheck");stretch->setChecked(true);select(tree,"head");
            editor.findChild<QSpinBox*>("widthSpin")->setValue(40);
            editor.findChild<QSpinBox*>("heightSpin")->setValue(36);
            if(round==0) editor.findChild<QSpinBox*>("partnerHeadSpacingY")->setValue(7);
            select(tree,"level");editor.findChild<QSpinBox*>("leftSpin")->setValue(8);
            editor.findChild<QSpinBox*>("topSpin")->setValue(-20);
            editor.findChild<QSpinBox*>("heightSpin")->setValue(20);
            editor.findChild<QSpinBox*>("labelFontSpin")->setValue(14);
            editor.findChild<QLineEdit*>("labelColorEdit")->setText("0xFF43A769");
        }
        else
        {
            editor.findChild<QSpinBox*>("labelFontSpin")->setValue(19);
            editor.findChild<QLineEdit*>("labelColorEdit")->setText("0xFF43A769");
        }
        if(round==0)
        {
            QTimer timer; bool handled=false;
            QObject::connect(&timer,&QTimer::timeout,[&](){ for(auto* w:QApplication::topLevelWidgets()) if(auto* box=qobject_cast<QMessageBox*>(w)) { if(box->windowTitle()==MenuEditorWindow::tr("保存失败")) { handled=true;box->accept(); } } });
            timer.start(10);
            DurableFileTransaction::setFaultInjectorForTests([](DurableFileTransaction::FaultPoint,int){return DurableFileTransaction::FaultAction::Fail;});
            const bool saved=editor.saveCurrentPage();
            DurableFileTransaction::setFaultInjectorForTests({});timer.stop();
            ok=check(!saved && handled && dirty() && files(pack)==before && editor.pageSourcePath()==source,"transaction failure preserves source, edits and every original byte") && ok;
        }
        select(tree,object); const auto* selected=tree->currentItem();lastReference=selected->text(2);lastLeft=previous+1;
        ok=check(editor.saveCurrentPage() && !dirty() && tree->currentItem()==selected && editor.pageSourcePath()==editor.pageTargetPath(),"production save refreshes local source and preserves selection") && ok;
        render(9);
        const auto after=files(pack);int count=0;for(auto it=after.cbegin();it!=after.cend();++it) count+=it.key().endsWith(".ini");
        if(round==0) stableCount=count; else ok=check(count==stableCount,"six reopen saves retain stable INI count") && ok;
        ok=check(QFileInfo::exists(pack+"/"+lastReference),"edited reference points to local file") && ok;
        records.append(QJsonObject{{"pack",pack},{"page",page},{"theme",themed},{"round",round},{"read",source},{"entry",editor.pageTargetPath()},{"component",lastReference},{"left",lastLeft},{"iniCount",count}});
        const auto saved=files(pack); ok=check(editor.saveCurrentPage() && files(pack)==saved,"repeat save stable") && ok;
        undo->trigger();ok=check(dirty(),"post-save Undo remains writable") && ok;redo->trigger();ok=check(!dirty(),"post-save Redo returns to save point") && ok;
    }
    MenuEditorWindow reopened;reopened.setAssetsBasePath(pack);
    auto* themes=reopened.findChild<QComboBox*>("menuThemeCombo");themes->setCurrentIndex(themes->findData(themed?"qingyu":"original"));
    auto* pages=reopened.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData(MenuPageContext::resolve(pack).menuPageForRole(page,themed?"qingyu":"original")));
    auto* tree=reopened.findChild<QTreeWidget*>("componentTree");
    ok=check(select(tree,page=="partnerhead"?"head":"characterSelector") && tree->currentItem()->text(2)==lastReference
        && reopened.findChild<QSpinBox*>("leftSpin")->value()==lastLeft,"fresh fixed page selects stable authored reference and coordinates") && ok;
    return ok;
}
}

bool testMenuPartnerEditing()
{
    QTemporaryDir temporary;if(!temporary.isValid()) return false;bool ok=true;QJsonArray records,sources;
    const QString root=temporary.path();
    write(root+"/resources.ini","[Collection]\nCommonPath=common\n");QDir().mkpath(root+"/common");
    const QList<QByteArray> spacingLines = {"SpacingY=", "SpacingY= \t ",
        "SpacingY= ; author expects default spacing", "SpacingY=4 ; explicit spacing"};
    for (int index = 0; index < spacingLines.size(); ++index)
    {
        const QString pack = root + "/spacing-" + QString::number(index);
        const QString menu = pack + "/ini/ui/partnerhead/partnerhead.menu.ini";
        const QByteArray custom("[component2]\nname=custom\ntype=Label\nfile=ini/ui/partnerhead/custom.ini\nSpacingY= ; unrelated metadata\n");
        const QByteArray original = "[menu]\nname=PartnerHeadMenu\n[component1]\nname=head\ntype=Item\nfile=ini/ui/partnerhead/head.ini\n"
            + spacingLines[index] + "\nUnknown=preserved\n" + custom;
        ok = check(write(pack+"/game_profile.ini", "[Game]\nId=SPACING_"+QByteArray::number(index)+"\n[UI]\nProfile=YYCS\nPreferLocal=1\n[Features]\nPartnerHeadMenu=1\n")
            && write(menu, original)
            && write(pack+"/ini/ui/partnerhead/head.ini", "[Init]\nLeft=5\nTop=5\nWidth=32\nHeight=32\n")
            && write(pack+"/ini/ui/partnerhead/custom.ini", "[Init]\nWidth=20\nHeight=20\n"), "create spacing preservation fixture") && ok;
        MenuEditorWindow editor;
        editor.setAssetsBasePath(pack);
        auto* pages = editor.findChild<QComboBox*>("menuPageCombo");
        pages->setCurrentIndex(pages->findData("partnerhead"));
        auto* tree = editor.findChild<QTreeWidget*>("componentTree");
        ok = check(select(tree,"head"), "select spacing head through fixed page") && ok;
        auto* spacing = editor.findChild<QSpinBox*>("partnerHeadSpacingY");
        const int initial = index == 3 ? 4 : 2;
        ok = check(spacing->value()==initial, "empty spacing uses runtime default without materializing it") && ok;
        editor.findChild<QSpinBox*>("leftSpin")->setValue(6);
        ok = check(editor.saveCurrentPage(), "save geometry without editing spacing") && ok;
        const QByteArray geometry = bytes(menu);
        ok = check(QByteArray(geometry).replace("\r\n","\n").toLower().contains(spacingLines[index].toLower()+"\n")
            && geometry.contains("Unknown=preserved") && geometry.contains("SpacingY= ; unrelated metadata"),
            "geometry save preserves empty/whitespace/comment spacing and unrelated metadata") && ok;
        spacing->setValue(7);
        ok = check(editor.saveCurrentPage(), "explicit spacing change saves") && ok;
        const QByteArray explicitSpacing = bytes(menu);
        ok = check(explicitSpacing.contains("spacingy=7")
            && (index != 2 || explicitSpacing.contains("spacingy=7 ; author expects default spacing"))
            && (index != 3 || explicitSpacing.contains("spacingy=7 ; explicit spacing"))
            && explicitSpacing.contains("SpacingY= ; unrelated metadata"), "explicit spacing keeps author comments and custom metadata") && ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok = check(editor.saveCurrentPage() && bytes(menu)==geometry, "Undo across save restores original spacing line") && ok;
        editor.findChild<QAction*>("menuEditorRedoAction")->trigger();
        ok = check(editor.saveCurrentPage() && bytes(menu)==explicitSpacing, "Redo restores explicit spacing without losing comments") && ok;
        MenuEditorWindow reopened;
        reopened.setAssetsBasePath(pack);
        auto* reopenedPages = reopened.findChild<QComboBox*>("menuPageCombo");
        reopenedPages->setCurrentIndex(reopenedPages->findData("partnerhead"));
        ok = check(reopened.findChild<QSpinBox*>("partnerHeadSpacingY")->value()==7
            && select(reopened.findChild<QTreeWidget*>("componentTree"),"head")
            && reopened.findChild<QSpinBox*>("leftSpin")->value()==6, "spacing and geometry reopen through fixed page") && ok;
        const QString artifacts = qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
        if (!artifacts.isEmpty())
        {
            const QString evidence = artifacts+"/spacing-"+QString::number(index);
            ok = check(write(evidence+"/before.ini",original) && write(evidence+"/geometry.ini",geometry)
                && write(evidence+"/explicit.ini",explicitSpacing) && write(evidence+"/reopened.ini",bytes(menu)), "preserve actual spacing save outputs") && ok;
        }
    }
    for(const QString family:{QString("JXQY2"),QString("YYCS"),QString("XJXQY")})
    {
        const QString base=root+"/"+family,local=root+"/MOD-"+family;
        write(base+"/game_profile.ini",("[Game]\nId="+family+"\nName=Base\n[UI]\nProfile="+family+"\nPreferLocal=true\n[Features]\nPartnerHeadMenu=1\n").toUtf8());
        write(local+"/game_profile.ini",("[Game]\nId=MOD_"+family+"\n[Resource]\nDependencyId="+family+"\n[UI]\nProfile="+family+"\nBaseId="+family+"\nPreferLocal=true\n[Features]\nPartnerHeadMenu=1\n").toUtf8());
        for(const QString page:{QString("equip"),QString("state")})
        {
            const QString prefix="ini/ui/"+page+"/";
            write(base+"/"+prefix+page+".menu.ini",("; keep header\n[menu]\nname="+page+"\n[component1]\ntype=TextButton\nname=characterSelector\nfile=ini/ui/shared-selector.ini\nSpacingY= ; keep unrelated component metadata\nUnknown=keep\n").toUtf8());
        }
        write(base+"/ini/ui/shared-selector.ini","; shared original comment\n[Init]\nLeft=1\nTop=2\nWidth=120\nHeight=30\nFont=18\nOpaque=preserved\n");
        const auto original=files(base);
        ok=edit(local,"equip",false,records) && ok;
        ok=edit(local,"state",false,records) && ok;
        ok=edit(local,"partnerhead",false,records) && ok;
        ok=check(files(base)==original,"inherited and shared source bytes unchanged") && ok;
        ok=check(bytes(local+"/ini/ui/equip/equip.menu.ini").contains("SpacingY= ; keep unrelated component metadata")
            && bytes(local+"/ini/ui/state/state.menu.ini").contains("SpacingY= ; keep unrelated component metadata"),"unrelated same-name metadata stays byte-preserved") && ok;
        write(local+"/game_profile.ini",bytes(local+"/game_profile.ini").replace("PartnerHeadMenu=1","PartnerHeadMenu=0"));
        MenuEditorWindow disabled;disabled.setAssetsBasePath(local);auto* pages=disabled.findChild<QComboBox*>("menuPageCombo");
        const auto before=files(local);
        ok=check(pages->findData("partnerhead")<0 && !disabled.selectPage("partnerhead") && disabled.currentPage().isEmpty()
            && files(local)==before,"feature-off menu is absent and normal selection cannot mutate the document or manifest") && ok;
        ok=check(disabled.openMenuDefinition(local+"/ini/ui/partnerhead/partnerhead.menu.ini") && disabled.currentPage()=="partnerhead"
            && !disabled.readOnlyReason().isEmpty() && !disabled.saveCurrentPage() && files(local)==before,
            "explicit viewing of a disabled menu remains read-only without manifest mutation") && ok;
    }
    // A real inherited template and a newly shared local override use the same COW/save boundary.
    {
        const QString collection=root+"/shared",base=collection+"/base",local=collection+"/local";
        write(collection+"/resources.ini","[Collection]\nCommonPath=common\n");QDir().mkpath(collection+"/common");
        write(base+"/game_profile.ini","[Game]\nId=YYCS\n[UI]\nProfile=YYCS\n[Features]\nPartnerHeadMenu=1\n");
        write(local+"/game_profile.ini","[Game]\nId=HEAD_MOD\n[Resource]\nDependencyId=YYCS\n[UI]\nBaseId=YYCS\nProfile=YYCS\nPreferLocal=1\n");
        write(base+"/ini/ui/partnerhead/partnerhead.menu.ini","; inherited template\n[menu]\nname=PartnerHeadMenu\n[component1]\nname=head\ntype=Item\nfile=ini/ui/partnerhead/shared.ini\nSpacingY=4\n[component2]\nname=custom\ntype=Label\nfile=ini/ui/partnerhead/custom.ini\nSpacingY= ; preserve unknown custom metadata\n");
        write(base+"/ini/ui/partnerhead/custom.ini","[Init]\nWidth=30\nHeight=20\nFont=10\n");
        write(base+"/ini/ui/partnerhead/shared.ini","; preserve template comment\n[Init]\nLeft=5\nTop=5\nWidth=32\nHeight=32\nOpaque=original\n");
        const auto original=files(base);
        MenuEditorWindow editor;editor.setAssetsBasePath(local);
        auto* pages=editor.findChild<QComboBox*>("menuPageCombo");pages->setCurrentIndex(pages->findData("partnerhead"));
        auto* tree=editor.findChild<QTreeWidget*>("componentTree");select(tree,"head");
        ok=check(editor.pageSourcePath()==base+"/ini/ui/partnerhead/partnerhead.menu.ini" && editor.readOnlyReason().isEmpty(),"real inherited head template is selected without a file picker") && ok;
        editor.findChild<QSpinBox*>("leftSpin")->setValue(8);
        ok=check(editor.saveCurrentPage() && bytes(editor.pageTargetPath()).contains("SpacingY= ; preserve unknown custom metadata"),"save inherited template and preserve unknown custom component metadata") && ok;
        const QString first=tree->currentItem()->text(2);const auto firstBytes=bytes(local+"/"+first);
        ok=check(first!="ini/ui/partnerhead/shared.ini" && firstBytes.contains("; preserve template comment") && firstBytes.contains("Opaque=original"),"inherited template COW retains unknown values and comments") && ok;
        const QString other=local+"/ini/ui/another/another.menu.ini";
        editor.findChild<QSpinBox*>("leftSpin")->setValue(9);
        write(other,("[menu]\nname=another\n[component1]\nname=shared\ntype=Item\nfile="+first+"\n").toUtf8());
        const auto otherBytes=bytes(other);
        ok=check(editor.saveCurrentPage() && tree->currentItem()->text(2)!=first
            && bytes(local+"/"+first)==firstBytes && bytes(other)==otherBytes && files(base)==original,
            "reference added after first save protects the now shared local template") && ok;
        editor.findChild<QAction*>("menuEditorUndoAction")->trigger();
        ok=check(select(tree,"head"),"Undo restores the head component for subsequent inspection") && ok;
        const QString restoredReference=tree->currentItem()?tree->currentItem()->text(2):QString();
        ok=check(!restoredReference.isEmpty() && editor.saveCurrentPage() && bytes(local+"/"+first)==firstBytes && bytes(other)==otherBytes,
            "Undo writeback also protects the newly shared old template") && ok;
        MenuEditorWindow reopened;reopened.setAssetsBasePath(local);
        auto* reopenedPages=reopened.findChild<QComboBox*>("menuPageCombo");reopenedPages->setCurrentIndex(reopenedPages->findData("partnerhead"));
        select(reopened.findChild<QTreeWidget*>("componentTree"),"head");
        ok=check(reopened.findChild<QSpinBox*>("leftSpin")->value()==8 && files(base)==original,"inherited/shared head edit reopens with expected geometry") && ok;
        const QString artifacts=qEnvironmentVariable("JXQY_TEST_ARTIFACT_DIRECTORY");
        const auto shared=files(collection);
        if(!artifacts.isEmpty()) for(auto it=shared.cbegin();it!=shared.cend();++it) write(artifacts+"/shared-fixture/"+it.key(),it.value());
        write(local+"/game_profile.ini",bytes(local+"/game_profile.ini").replace("PreferLocal=1","PreferLocal=0"));
        MenuEditorWindow shadowed;shadowed.setAssetsBasePath(local);
        auto* shadowedPages=shadowed.findChild<QComboBox*>("menuPageCombo");shadowedPages->setCurrentIndex(shadowedPages->findData("partnerhead"));
        const auto before=files(collection);
        ok=check(!shadowed.readOnlyReason().isEmpty() && shadowed.pageSourcePath()==base+"/ini/ui/partnerhead/partnerhead.menu.ini"
            && !shadowed.saveCurrentPage() && files(collection)==before,"PreferLocal=false blocks a shadowed local head write") && ok;
        if(!artifacts.isEmpty()) write(artifacts+"/shared-record.json",QJsonDocument(QJsonObject{{"inherited",base+"/ini/ui/partnerhead/partnerhead.menu.ini"},{"firstLocal",first},{"referenceAddedAfterEdit",true},{"finalReference",restoredReference},{"sharedSourcePreserved",bytes(local+"/"+first)==firstBytes},{"basePreserved",files(base)==original},{"shadowedReason",shadowed.readOnlyReason()},{"shadowedRead",shadowed.pageSourcePath()}}).toJson());
    }
    const QString input=qEnvironmentVariable("JXQY_TEST_PARTNER_COLLECTION"),output=qEnvironmentVariable("JXQY_TEST_PARTNER_OUTPUT");
    if(!input.isEmpty() && !output.isEmpty())
    {
        if(!check(!QFileInfo::exists(output),"fresh production output")) return false;
        const auto original=files(input);
        for(const QString& folder:QDir(input).entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        {
            const auto context=MenuPageContext::resolve(input+"/"+folder);const QString id=QString::fromStdString(context.manifest.id);
            if(!context.valid || id.contains("MG") || id.contains("TEST")) continue;
            for(const QString theme:{QString("original"),QString("qingyu")}) for(const QString page:{QString("equip"),QString("state"),QString("partnerhead")})
            {
                const QString resource=context.resource(page,theme),path=context.readable(resource);QJsonArray components;
                INIFileEditor menu;menu.loadFromString(bytes(path).toStdString(),INIFileEditor::UnrecognizedLinePolicy::Preserve);
                for(int i=1;!menu.get("component"+std::to_string(i),"type").empty();++i)
                {
                    const auto section="component"+std::to_string(i);const QString reference=QString::fromStdString(menu.get(section,"file"));
                    components.append(QJsonObject{{"name",QString::fromStdString(menu.get(section,"name"))},{"type",QString::fromStdString(menu.get(section,"type"))},{"reference",reference},{"source",context.readable(reference)},{"provider",provider(context,context.readable(reference))}});
                }
                const QString window=QString::fromStdString(menu.get("menu","window"));
                sources.append(QJsonObject{{"id",id},{"pack",context.activeRoot},{"profile",QString::fromStdString(context.manifest.uiProfile)},{"theme",theme},{"page",page},{"entry",resource},{"source",path},{"entryProvider",provider(context,path)},{"runtimeDefault",page=="partnerhead" && path.isEmpty()},{"writeTarget",context.activeRoot+"/"+resource},{"uiBase",QString::fromStdString(context.manifest.uiBaseId)},{"preferLocal",context.manifest.preferLocalUi},{"windowSource",context.readable(window)},{"windowProvider",provider(context,context.readable(window))},{"partnerFeature",context.partnerHeadsAvailable()},{"components",components},{"uiRoots",QJsonArray::fromStringList(context.readRoots)}});
            }
        }
        ok=check(sources.size()==90,"3 bases + 12 published MODs, 2 themes, 3 actual page entries") && ok;
        for(auto it=original.cbegin();it!=original.cend();++it) ok=write(output+"/"+it.key(),it.value()) && ok;
        for(const QString family:{QString("jxqy2"),QString("yycs"),QString("xjxqy")}) for(bool theme:{false,true})
        {
            const QString pack=output+"/"+family;
            for(const QString page:{QString("equip"),QString("state")})
            {
                const auto context=MenuPageContext::resolve(pack);const auto path=context.source(page,theme?"qingyu":"original");
                if(bytes(path).contains("characterSelector")) ok=edit(pack,page,theme,records) && ok;
            }
            if(MenuPageContext::resolve(pack).partnerHeadsAvailable()) ok=edit(pack,"partnerhead",theme,records) && ok;
        }
        write(output+"/partner-source-inventory.json",QJsonDocument(sources).toJson());
        write(output+"/partner-edit-records.json",QJsonDocument(records).toJson());
        ok=check(files(input)==original,"source collection and earlier evidence unchanged") && ok;
    }
    return ok;
}
