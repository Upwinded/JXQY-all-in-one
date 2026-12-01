#include "TestSupport.h"
#include "../core/ContentAuthoring.h"
#include "../core/EditorAssetPath.h"
#include "../core/DesktopRunCurrentTarget.h"
#include "../core/ProjectManager.h"
#include "../ui/AssetBrowser.h"
#include "../ui/FilePickerHelper.h"
#include "../ui/ScriptApiList.h"
#include "../ui/ScriptCallDialog.h"
#include "../ui/ScriptEditorWindow.h"
#include "../ui/NpcDataEditorWindow.h"

#include <QtWidgets>
#include <cstdio>
#include <algorithm>

using namespace TestSupport;
namespace
{
bool put(const QString& path, const QByteArray& bytes)
{
    return QDir().mkpath(QFileInfo(path).absolutePath()) && writeRawFile(path, bytes);
}

bool resourceLookupAndPicker(const QString& collection)
{
    const QString project = collection + "/project", base = collection + "/base", theme = collection + "/theme";
    put(collection + "/resources.ini", "[Collection]\nCommonPath=common\n");
    QDir().mkpath(collection + "/common");
    put(base + "/game_profile.ini", "[Game]\nId=BASE\nName=Base\nType=1\n[UI]\nProfile=YYCS\n");
    put(theme + "/game_profile.ini", "[Game]\nId=THEME\nName=Theme\nType=1\n[UI]\nProfile=YYCS\n");
    put(project + "/game_profile.ini", "[Game]\nId=PROJECT\nName=Project\nType=1\n[Resource]\nDependencyId=BASE\n[UI]\nProfile=YYCS\nBaseId=THEME\nPreferLocal=0\n");
    put(base + "/ini/magic/shared.ini", "[Init]\nName=Base version\n");
    put(project + "/ini/magic/shared.ini", "[Init]\nName=Project version\n");
    put(base + "/ini/magic/inherited.ini", "[Init]\nName=Inherited\n");
    put(theme + "/image/ui/chosen.txt", "theme UI");
    put(project + "/image/ui/chosen.txt", "local UI");
    put(project + "/.jxqy_editor/internal.txt", "editor state");
    put(project + "/.jxqy_asset_migration_marker", "internal marker");
    put(project + "/script/map/sample/current.lua", "say(\"current\")\n");
    put(base + "/script/map/sample/inherited.lua", "say(\"inherited\")\n");
    QString error;
    const auto files = ContentAuthoring::files(project, {}, {}, &error);
    QMap<QString, QString> sources;
    for (const auto& file : files) sources[file.resourcePath] = file.sourcePath;
    if (!check(error.isEmpty() && sources.value("ini/magic/shared.ini") == project + "/ini/magic/shared.ini" &&
        sources.value("ini/magic/inherited.ini") == base + "/ini/magic/inherited.ini" &&
        sources.value("image/ui/chosen.txt") == theme + "/image/ui/chosen.txt" &&
        !sources.contains(".jxqy_editor/internal.txt") && !sources.contains(".jxqy_asset_migration_marker"), "search uses content and UI routing without editor metadata")) return false;
    const auto ini = ContentAuthoring::files(project, {"ini/magic"}, {"*.ini"});
    if (!check(ini.size() == 2, "same-path dependency version is deduplicated")) return false;

    QTimer choose;
    QObject::connect(&choose, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "resourceFileDialog" && widget->isVisible())
            {
                widget->findChild<QLineEdit*>("resourceFileSearch")->setText("inherited.ini");
                widget->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Open)->click();
            }
    });
    choose.start(10);
    const QString chosen = FilePickerHelper::chooseResourceFile(nullptr, project, {"ini/magic"}, {"*.ini"});
    choose.stop();
    if (!check(chosen == base + "/ini/magic/inherited.ini", "one searchable dialog selects inherited content without a source dialog")) return false;

    AssetBrowser browser;
    browser.setAssetsBasePath(project);
    browser.enableProjectResourceSearch();
    QString opened;
    QObject::connect(&browser, &AssetBrowser::resolvedFileOpenRequested, [&](const QString& path) { opened = path; });
    choose.start(10);
    browser.findChild<QPushButton*>("projectFindResourceButton")->click();
    choose.stop();
    return check(opened == chosen, "project resource search opens the same inherited file as the picker");
}

bool commandForms(const QString& collection)
{
    const QString project = collection + "/project";
    QString error;
    auto& manager = ProjectManager::instance();
    manager.closeProject();
    if (!manager.newProject(collection + "/project.jxqyproj")) return false;
    const QString configuration = collection + "/.jxqy_editor/script_api.json";
    const QByteArray custom = R"JSON({"version":1,"commands":[{"name":"futurepulse","signature":"FuturePulse(text, count)","parameters":[{"id":"text","type":"string","label":"Text"},{"id":"count","type":"integer","default":"7"}]},{"name":"futureimage","parameters":[{"id":"file","type":"string","resourceDirectory":"image/ui","resourceFilters":["*.txt"]}]}]})JSON";
    put(configuration, custom);
    const auto apis = buildScriptApiList(&error);
    const auto found = std::find_if(apis.cbegin(), apis.cend(), [](const ApiInfo& api) { return api.parameterForm.runtimeName == "futurepulse"; });
    if (!check(error.isEmpty() && found != apis.cend() && found->hasParameterForm &&
        ScriptCallTemplate::build(found->parameterForm, {{"text", "a\"b"}, {"count", "7"}}).call == "futurepulse(\"a\\\"b\", 7);",
        "a new configured command builds a typed and escaped call without compiled command registration")) return false;
    ScriptCallDialog dialog(nullptr, project, project + "/script/map/sample/current.lua");
    auto* apisCombo = dialog.findChild<QComboBox*>("scriptCallApiComboBox");
    apisCombo->setCurrentIndex(apisCombo->findData("addmagic"));
    auto* picker = dialog.findChild<QPushButton*>("scriptCallResource_fileName");
    if (!check(picker && picker->isEnabled(), "configured magic argument has a resource picker")) return false;
    QTimer choose;
    QString query = "inherited.ini";
    QObject::connect(&choose, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "resourceFileDialog" && widget->isVisible())
            {
                widget->findChild<QLineEdit*>("resourceFileSearch")->setText(query);
                widget->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Open)->click();
            }
    });
    choose.start(10);
    picker->click();
    choose.stop();
    if (!check(dialog.findChild<QLineEdit*>("scriptCallArgument_fileName")->text() == "inherited.ini", "picker inserts a runtime reference rather than an absolute path")) return false;
    dialog.findChild<QDialogButtonBox*>("scriptCallButtonBox")->button(QDialogButtonBox::Ok)->click();
    if (!check(dialog.generatedCall() == "addmagic(\"inherited.ini\");", "typed dialog produces the real AddMagic argument")) return false;
    apisCombo->setCurrentIndex(apisCombo->findData("futureimage"));
    query = "chosen.txt";
    choose.start(10);
    dialog.findChild<QPushButton*>("scriptCallResource_file")->click();
    choose.stop();
    if (!check(dialog.findChild<QLineEdit*>("scriptCallArgument_file")->text() == "chosen.txt",
        "theme resource arguments retain logical paths rather than escaping to a provider folder")) return false;
    put(configuration, R"({"version":1,"commands":[{"name":"badform","parameters":[{"id":"file","type":"string","resourceDirectory":"../outside"}]}]})");
    loadScriptApiList(defaultScriptApiConfigurationPath(), configuration, &error);
    return check(error.contains("parameters"), "invalid resource paths in command metadata are rejected");
}

bool scriptOpenDirectory(const QString& collection)
{
    ScriptEditorWindow script;
    const QString root = collection + "/project";
    script.setAssetsBasePath(root);
    const QString path = root + "/script/map/sample/current.lua";
    if (!script.openFile(path)) return false;
    QString openedAt;
    QTimer observe;
    QObject::connect(&observe, &QTimer::timeout, [&]()
    {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* dialog = qobject_cast<QFileDialog*>(widget); dialog && dialog->isVisible())
            { openedAt = dialog->directory().absolutePath(); dialog->reject(); }
    });
    observe.start(10);
    QMetaObject::invokeMethod(&script, "onOpenFile", Qt::DirectConnection);
    observe.stop();
    return check(QDir::cleanPath(openedAt) == QFileInfo(path).absolutePath() && script.currentFilePath() == path,
        "Open Script starts beside the current script and cancelling keeps the document");
}

bool entityListPlaytestTarget(const QString& collection)
{
    ProjectRuntimeConfiguration configuration;
    ProjectScene first;
    first.id = "default";
    first.mapPath = "map/other.map";
    first.npcPath = "ini/save/old.npc";
    first.entryScriptPath = "script/common/unrelated.lua";
    ProjectScene matching = first;
    matching.id = "matching";
    matching.mapPath = "map/sample.map";
    matching.npcPath = "ini/save/old-sample.npc";
    matching.objectPath = "ini/save/sample.obj";
    configuration.defaultSceneId = first.id;
    configuration.scenes = {first, matching};
    const auto target = selectCurrentEntityListTarget(configuration, "ini/save/current.npc", true,
        "map/sample.map", Qt::CaseInsensitive, first.id);
    bool ok = check(target.succeeded() && target.target->mapPath == matching.mapPath &&
        target.target->npcPath == "ini/save/current.npc" && target.target->objectPath == matching.objectPath &&
        target.target->entryScriptPath.isEmpty() && configuration.scenes.first().entryScriptPath == first.entryScriptPath,
        "current NPC list selects its own map environment, replaces the list and skips the saved entry script");
    const auto missing = selectCurrentEntityListTarget(configuration, "ini/save/current.npc", true,
        "map/missing.map", Qt::CaseInsensitive);
    ok = check(!missing.succeeded() && missing.diagnosticCode == "editor_run.current_list.map_scene_missing",
        "an unrelated default map cannot silently stand in for the current list map") && ok;
    const auto object = selectCurrentEntityListTarget(configuration, "ini/save/current.obj", false,
        "map/sample.map", Qt::CaseInsensitive);
    ok = check(object.succeeded() && object.target->objectPath == "ini/save/current.obj" &&
        object.target->npcPath == matching.npcPath, "current object list retains the matching scene NPC list") && ok;

    const QString root = collection + "/project";
    put(root + "/ini/save/current.npc", "[Head]\nMap=sample.map\nCount=0\n");
    put(root + "/ini/save/current.obj", "[Head]\nMap=sample.map\nCount=0\n");
    NpcDataEditorWindow window;
    window.setAssetsBasePath(root);
    if (!window.openNpcFile(root + "/ini/save/current.npc") || !window.openObjectFile(root + "/ini/save/current.obj")) return false;
    auto* tabs = window.findChild<QTabWidget*>("entityTabWidget");
    tabs->setCurrentIndex(0);
    const auto npc = window.currentPlaytestList();
    tabs->setCurrentIndex(1);
    const auto obj = window.currentPlaytestList();
    return check(npc && obj && npc->type == ProjectDocumentType::NpcList && obj->type == ProjectDocumentType::ObjectList &&
        window.currentPlaytestMap() == "sample.map", "the visible entity tab determines the current playtest list") && ok;
}
}

int main(int argc, char** argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication application(argc, argv);
    application.setOrganizationName("JXQY-Resource-Workflow-Tests");
    application.setApplicationName("Editor");
    QTemporaryDir work;
    application.setProperty("configFilePath", work.filePath("editor_config.ini"));
    QDir::setCurrent(work.path());
    bool ok = resourceLookupAndPicker(work.path());
    ok = commandForms(work.path()) && ok;
    ok = scriptOpenDirectory(work.path()) && ok;
    ok = entityListPlaytestTarget(work.path()) && ok;
    ProjectManager::instance().closeProject();
    return ok ? 0 : 1;
}
