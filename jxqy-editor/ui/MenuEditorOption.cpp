#include "MenuEditorWindow.h"
#include "../../src/Game/Menu/OptionLayout.h"
#include "../../src/Game/Menu/MoreSettingsLayout.h"
#include "../../src/Types/ComponentTypes.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QFile>
#include "../core/INIFileEditor.h"
#include <limits>
#include <QUuid>
#include <cmath>
#include <QSignalBlocker>

namespace
{
bool enabled(const QString& value)
{
    return QStringList{"1", "true", "yes", "on"}.contains(value.toLower());
}


}

bool MenuEditorWindow::optionAutomaticSaveAvailable() const
{
    const QString resource = effectiveQingyuTheme() ? "ini/ui/qingyu/saveload/listBox.ini" : "ini/ui/saveload/listbox.ini";
    QFile file(pageResources.readable(resource));
    if (!file.open(QIODevice::ReadOnly)) return false;
    INIFileEditor ini;
    ini.loadFromString(file.readAll().toStdString(), INIFileEditor::UnrecognizedLinePolicy::Preserve);
    return enabled(QString::fromStdString(ini.get("Init", "AutomaticSave")));
}

QMap<QString, ComponentIniProperties> MenuEditorWindow::optionDefaultProperties(bool controllerPresent)
{
    if (isMoreSettingsMenu()) return moreSettingsDefaultProperties(controllerPresent);
    QMap<QString, ComponentIniProperties> values;
    QMap<QString, const MenuComponentDefinition*> definitions;
    for (const auto& component : currentDefinition.components)
    {
        definitions[component.name] = &component;
        ComponentIniProperties properties;
        QString local;
        resolveLocalResourcePath(component.file, local);
        const auto staged = modifiedComponentInis.constFind(local);
        if (staged != modifiedComponentInis.constEnd() && staged->stagedForWrite) properties = staged->properties;
        else if (!component.runtimeDefault)
        {
            const QString source = pageResources.readable(component.file);
            if (!source.isEmpty()) readComponentIniProperties(source, properties);
        }
        else if (const auto* defaults = OptionLayout::find(component.name.toStdString()))
        {
            properties.font = defaults->font;
            properties.fontSet = defaults->font > 0;
            properties.color = defaults->color;
            if (!defaults->dynamicText) properties.text = QString::fromUtf8(defaults->text);
            properties.stretch = component.type == "FlatTextButton";
            if (component.type == "Label")
            {
                properties.autoShrink = properties.autoShrinkSet = true;
                properties.rawValues["centertext"] = "true";
                properties.rawValues["minimumfont"] = component.name == "cheatPanelTitle" ? "14" : "12";
            }
        }
        values[component.name] = properties;
    }
    if (definitions.contains("experienceMultiplierButton") && definitions["experienceMultiplierButton"]->runtimeDefault
        && definitions.contains("cheatSettingsButton"))
    {
        const auto& source = values["cheatSettingsButton"];
        auto& target = values["experienceMultiplierButton"];
        target.font = source.font; target.fontSet = source.fontSet;
        target.color = source.color; target.image = source.image;
        target.stretch = source.stretch; target.stretchSet = source.stretchSet;
        target.up = source.up; target.down = source.down; target.track = source.track;
        for (const QString& key : {QString("backgroundcolor"), QString("hoverbackgroundcolor"), QString("pressedbackgroundcolor")})
            if (source.rawValues.contains(key)) target.rawValues[key] = source.rawValues.value(key);
    }
    const auto window = propertiesForResource(currentDefinition.windowFile);
    const QSize viewport = previewModeCombo && previewModeCombo->currentIndex() == 1 ? previewWindowSize() : QSize(1280, 720);
    const QRect panel = previewPanelRectangle(window, viewport);
    Rect reference{panel.x(), panel.y(), panel.width(), panel.height()};
    if (hasMoreSettingsEntry())
    {
        optionDefaultHeight = window.height;
        return values;
    }
    const double scaleX = window.width > 0 ? double(qMax(1, reference.w))/window.width : 1;
    const double scaleY = window.height > 0 ? double(qMax(1, reference.h))/window.height : 1;
    const auto global = [&](const ComponentIniProperties& p)
    {
        return Rect{reference.x + int(std::lround(p.left*scaleX)), reference.y + int(std::lround(p.top*scaleY)),
            int(std::lround(p.width*scaleX)), int(std::lround(p.height*scaleY))};
    };
    const auto assign = [&](ComponentIniProperties& p, const OptionLayout::Geometry& geometry)
    {
        p.left = int(std::lround((geometry.rectangle.x-reference.x)/scaleX));
        p.top = int(std::lround((geometry.rectangle.y-reference.y)/scaleY));
        p.width = int(std::lround(geometry.rectangle.w/scaleX)); p.height = int(std::lround(geometry.rectangle.h/scaleY));
        if (geometry.font > 0) { p.font = geometry.font; p.fontSet = true; }
    };
    const bool realCheat = definitions.contains("cheatSettingsButton") && !definitions["cheatSettingsButton"]->runtimeDefault;
    const bool legacy = realCheat && definitions["cheatSettingsButton"]->optionLayout != OptionLayout::Explicit;
    const Rect returnButton = global(values.value("rtnBtn"));
    const Rect legacyCheat = global(values.value("cheatSettingsButton"));
    const bool realTouch = definitions.contains("touchControlsButton") && !definitions["touchControlsButton"]->runtimeDefault;
    const auto footer = OptionLayout::footer(reference, definitions.contains("rtnBtn") ? &returnButton : nullptr, viewport.height(),
        realTouch || controllerPresent, definitions.contains("themeButton"), optionAutomaticSaveAvailable(), legacy ? &legacyCheat : nullptr);
    for (const auto& entry : footer.controls)
    {
        const QString name = QString::fromStdString(entry.first);
        if (definitions.contains(name) && definitions[name]->optionLayout.isEmpty()) assign(values[name], entry.second);
    }
    reference.h = footer.windowHeight;
    optionDefaultHeight = int(std::lround(reference.h/scaleY));
    Rect background = OptionLayout::cheatBounds(reference);
    if (definitions.contains("cheatPanelBackground") && !definitions["cheatPanelBackground"]->optionLayout.isEmpty())
        background = global(values["cheatPanelBackground"]);
    else assign(values["cheatPanelBackground"], {background});
    std::map<std::string, OptionLayout::Geometry> configured;
    for (const auto& component : currentDefinition.components)
    {
        if (OptionLayout::find(component.name.toStdString()) && !component.optionLayout.isEmpty())
        {
            configured[component.name.toStdString()] = {global(values[component.name])};
        }
    }
    for (const auto& entry : OptionLayout::cheat(background, configured))
    {
        const QString name = QString::fromStdString(entry.first);
        if (!definitions.contains(name)) continue;
        const Rect previous = global(values[name]);
        const Rect rectangle = entry.second.rectangle;
        if (definitions[name]->optionLayout.isEmpty() || previous.x != rectangle.x || previous.y != rectangle.y
            || previous.w != rectangle.w || previous.h != rectangle.h)
        {
            assign(values[name], entry.second);
        }
    }
    return values;
}

void MenuEditorWindow::prepareOptionDefaults()
{
    if (isMoreSettingsMenu() || hasMoreSettingsEntry()) return;
    if (selectedPage != "option" || !pageResources.valid) return;
    const auto window = propertiesForResource(currentDefinition.windowFile);
    if (window.width <= 16 || window.height <= 16)
    {
        documentStructureIssue = tr("选项窗口尺寸无效，无法推导运行时默认控件；原内容只读保留。");
        return;
    }
    const bool automatic = optionAutomaticSaveAvailable();
    for (const auto& control : OptionLayout::controls())
    {
        const QString name = QString::fromUtf8(control.name);
        bool found = false;
        for (const auto& component : currentDefinition.components) found |= component.name == name;
        if (found || (name == "automaticSaveButton" && !automatic)
            || (name == "themeButton" && !pageResources.qingyu("qingyu"))) continue;
        MenuComponentDefinition component;
        component.editorId = "component/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        component.name = name; component.type = QString::fromUtf8(control.type);
        component.file = QFileInfo(pageEntryResource).path() + "/runtime-default/" + name + ".ini";
        component.runtimeDefault = true;
        currentDefinition.components.append(component);
    }
    const auto values = optionDefaultProperties(true);
    for (const auto& component : currentDefinition.components)
    {
        if (!OptionLayout::find(component.name.toStdString())) continue;
        QString local;
        if (!resolveLocalResourcePath(component.file, local)) continue;
        auto existing = modifiedComponentInis.find(local);
        if (existing != modifiedComponentInis.end() && existing->stagedForWrite) continue;
        auto& value = modifiedComponentInis[local];
        value.properties = values.value(component.name);
        value.resourcePath = component.file;
        value.sourcePath = pageResources.readable(component.file);
        value.owners.insert(component.editorId);
        value.ownerComponentTypes[component.editorId] = component.type;
        value.stagedForWrite = false;
    }
}

void MenuEditorWindow::adjustOptionPreview(const MenuComponentDefinition& definition, PreviewComponent& component)
{
    if (isMoreSettingsMenu())
    {
        component.visible = component.rawValues.value("moresettingsvisible") != "false";
        return;
    }
    if (hasMoreSettingsEntry()) return;
    if (definition.name == "moreSettingsButton")
    {
        component.visible = false;
        return;
    }
    if (selectedPage != "option") return;
    const auto* control = OptionLayout::find(definition.name.toStdString());
    const int view = optionViewCombo->currentIndex();
    if (!control) { component.visible = view == 0; return; }
    component.visible = control->cheatPanel == (view != 0);
    if (definition.name == "automaticSaveButton") component.visible &= optionAutomaticSaveAvailable();
    if (definition.name == "themeButton") component.visible &= pageResources.qingyu("qingyu");
    if (definition.name == "touchControlsButton") component.visible &= optionControllerPreview->isChecked();
    if (control->dynamicText) component.text = QString::fromUtf8(control->text);
    if (definition.name == "themeButton" && effectiveQingyuTheme()) component.text = tr("界面：青玉 · 重进游戏生效");
    if (view == 2 && definition.name == "cheatModeButton") component.text = tr("作弊模式：开");
    if (view == 2 && definition.name == "cheatResultLabel") component.text = tr("作弊模式当前已开启");
    if (definition.name == "cheatPanelBackground" && (component.imagePath.isEmpty()
        || previewCanvas->loadImageFromGamePath(component.imagePath).isNull())) component.rawValues["optiondefaultbackground"] = "true";
    if (view == 1 && QStringList{"invincibilityButton","runWithoutThewCostButton","restoreResourcesButton","increaseMagicLevelButton","increasePlayerLevelButton","addMoneyButton"}.contains(definition.name))
    {
        component.color = 0xFFAAAAAA;
        component.rawValues["optionunavailable"] = "true";
        component.rawValues["backgroundcolor"] = "0xE1232323";
        component.rawValues["hoverbackgroundcolor"] = "0xE6322D28";
        component.rawValues["pressedbackgroundcolor"] = "0xE640342A";
    }
}

bool MenuEditorWindow::isMoreSettingsMenu() const
{
    QString window = currentDefinition.windowFile;
    window.replace('\\', '/');
    return window.contains("/moresettings/");
}

bool MenuEditorWindow::hasMoreSettingsEntry() const
{
    for (const auto& component : currentDefinition.components)
        if (component.name == "moreSettingsButton")
            return pageResources.hasComponentData(pageResources.resource("moresettings", selectedTheme));
    return false;
}

QMap<QString, ComponentIniProperties> MenuEditorWindow::moreSettingsDefaultProperties(bool controllerPresent)
{
    QMap<QString, ComponentIniProperties> values;
    for (const auto& component : currentDefinition.components) values[component.name] = propertiesForResource(component.file);
    const auto window = propertiesForResource(currentDefinition.windowFile);
    const QSize viewport = previewModeCombo && previewModeCombo->currentIndex() == 1 ? previewWindowSize() : QSize(1280, 720);
    const QRect panel = previewPanelRectangle(window, viewport);
    const Rect reference{panel.x(), panel.y(), panel.width(), panel.height()};
    const auto layout = MoreSettingsLayout::page(reference);
    optionDefaultHeight = window.height;
    const auto available = [&](const MoreSettingsLayout::Row& row)
    {
        const QString name = row.name;
        if (name == "touchControlsButton") return controllerPresent;
        if (name == "automaticSaveButton") return optionAutomaticSaveAvailable();
        if (name == "themeButton") return pageResources.qingyu("qingyu");
        return true;
    };
    const QPoint previous = optionViewCombo->currentData().toPoint();
    {
        const QSignalBlocker blocker(optionViewCombo);
        optionViewCombo->clear();
        const QStringList names{tr("声音画面"), tr("操作体验"), tr("游戏设置")};
        for (int page = 0; page < 3; ++page)
        {
            int count = 0;
            for (const auto& row : MoreSettingsLayout::rows()) if (row.page == page && available(row)) ++count;
            for (int offset = 0; offset < qMax(1, count); offset += layout.capacity)
            {
                const QString name = count <= layout.capacity ? names[page]
                    : names[page] + tr(" · %1").arg(offset / layout.capacity + 1);
                optionViewCombo->addItem(name, QPoint(page, offset));
            }
        }
        const int selected = optionViewCombo->findData(previous);
        optionViewCombo->setCurrentIndex(selected < 0 ? 0 : selected);
    }
    const QPoint selection = optionViewCombo->currentData().toPoint();
    const double scaleX = double(qMax(1, panel.width())) / qMax(1, window.width);
    const double scaleY = double(qMax(1, panel.height())) / qMax(1, window.height);
    const auto geometry = [&](const QString& name, const Rect& rectangle, bool visible = true)
    {
        auto& value = values[name];
        value.left = int(std::lround((rectangle.x - reference.x) / scaleX));
        value.top = int(std::lround((rectangle.y - reference.y) / scaleY));
        value.width = int(std::lround(rectangle.w / scaleX));
        value.height = int(std::lround(rectangle.h / scaleY));
        value.font = layout.font;
        value.fontSet = true;
        value.rawValues["moresettingsvisible"] = visible ? "true" : "false";
    };
    geometry("heading", layout.heading);
    values["heading"].text = tr("更多设置");
    values["heading"].font = 22;
    values["heading"].rawValues["centertext"] = "true";

    geometry("headingFrame", {reference.x + (reference.w - 180) / 2, reference.y + 5, 180, 42});
    geometry("settingsHelp", layout.help);
    values["settingsHelp"].font = 14;
    values["settingsHelp"].text = selection.x() == 1 ? tr("手指点按时，体力够跑完整路线才跑。")
        : selection.x() == 0 ? tr("界面主题在重新进入游戏后生效。") : tr("作弊设置仅本次运行有效。其他设置自动保存。");
    geometry("rtnBtn", layout.back);
    values["rtnBtn"].text = tr("返回");
    const QStringList tabs{"soundPageButton", "controlPageButton", "gamePageButton"};
    const QStringList labels{tr("声音画面"), tr("操作体验"), tr("游戏设置")};
    for (int index = 0; index < 3; ++index)
    {
        geometry(tabs[index], layout.tabs[index]);
        values[tabs[index]].text = labels[index];
        if (index == selection.x()) values[tabs[index]].rawValues["backgroundcolor"] = values[tabs[index]].rawValues.value("pressedbackgroundcolor");
    }
    int index = 0, drawn = 0;
    for (const auto& row : MoreSettingsLayout::rows())
    {
        const QString name = row.name;
        bool visible = row.page == selection.x() && available(row);
        if (visible)
        {
            const int current = index++;
            visible = current >= selection.y() && current < selection.y() + layout.capacity;
        }
        const auto positions = MoreSettingsLayout::row(layout, visible ? drawn++ : 0, row.kind);
        geometry(name + "Caption", positions.caption, visible);
        values[name + "Caption"].text = QString::fromUtf8(row.caption);
        geometry(name, positions.value, visible);
        if (*row.auxiliary) geometry(row.auxiliary, positions.auxiliary, visible);
        if (row.kind == MoreSettingsLayout::Kind::Movement)
        {
            const QStringList choices{"walkChoice", "runChoice", "automaticChoice"};
            const QStringList names{tr("默认走"), tr("默认跑"), tr("按体力")};
            for (int choice = 0; choice < 3; ++choice)
            {
                geometry(choices[choice], positions.choices[choice], visible);
                values[choices[choice]].text = names[choice];
                if (choice == 2) values[choices[choice]].rawValues["backgroundcolor"] = values[choices[choice]].rawValues.value("pressedbackgroundcolor");
            }
        }
    }
    geometry("previousSettingsButton", layout.previous, index > layout.capacity);
    geometry("nextSettingsButton", layout.next, index > layout.capacity);
    values["previousSettingsButton"].text = tr("上一页");
    values["nextSettingsButton"].text = tr("下一页");
    for (const QString name : {QString("alphaOption"), QString("combatStanceButton"), QString("loadingOption")}) values[name].text = tr("开");
    values["automaticSaveButton"].text = tr("关");
    values["touchControlsButton"].text = tr("开");
    values["hideNpcQuickSelectDigitsButton"].text = tr("保留");
    values["ignoreRunDisabledButton"].text = tr("关");
    values["ignoreJumpDisabledButton"].text = tr("关（不建议开启）");
    if (values["ignoreJumpDisabledButton"].rawValues.value("moresettingsvisible") == "true")
    {
        values["settingsHelp"].text = tr("忽略禁跳可能影响剧情，不建议开启。");
    }
    values["ignoreRunDisabledButton"].text = tr("关");
    values["ignoreJumpDisabledButton"].text = tr("关（不建议开启）");
    if (values.value("ignoreJumpDisabledButton").rawValues.value("visible") != "0"
        && selection.x() == 1)
        values["settingsHelp"].text = tr("忽略禁跳可能影响剧情，不建议开启。");
    values["themeButton"].text = effectiveQingyuTheme() ? tr("青玉") : tr("原版");
    values["experienceMultiplierButton"].text = tr("2 倍");
    values["cheatSettingsButton"].text = tr("进入设置");
    values["musicMuteButton"].text = values["soundMuteButton"].text = tr("静音");
    values["speedResetButton"].text = tr("默认");
    return values;
}
