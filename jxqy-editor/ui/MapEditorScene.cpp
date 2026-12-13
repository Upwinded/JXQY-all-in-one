#include "MapEditorWindow.h"
#include "NpcDataEditorWindow.h"
#include "ui_MapEditorWindow.h"
#include "../core/ContentAuthoring.h"
#include "../core/EditorAssetPath.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QSignalBlocker>

QString MapEditorWindow::sceneMapPath() const
{
    QString relative;
    if (assetsBasePath.isEmpty() || currentMapFileName.isEmpty() ||
        !EditorAssetPath::makeLogicalResourceRelativePath(assetsBasePath, currentMapFileName, relative))
        return {};
    return relative;
}

void MapEditorWindow::setupSceneSelectors()
{
    sceneSelectors = new QWidget(this);
    auto* layout = new QHBoxLayout(sceneSelectors);
    layout->setContentsMargins(6, 2, 6, 2);
    sceneMapLabel = new QLabel;
    sceneMapLabel->setTextFormat(Qt::PlainText);
    sceneMapLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(sceneMapLabel, 1);
    for (bool npc : {true, false})
    {
        auto* combo = new QComboBox;
        (npc ? sceneNpcCombo : sceneObjectCombo) = combo;
        combo->setObjectName(npc ? "mapSceneNpcCombo" : "mapSceneObjectCombo");
        combo->setMinimumContentsLength(9);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        layout->addWidget(new QLabel(npc ? tr("NPC 列表") : tr("物体列表")));
        layout->addWidget(combo, 1);
        connect(combo, &QComboBox::activated, this, [this, combo, npc](int index)
        {
            chooseSceneList(npc, combo->itemData(index).toString());
            updateSceneSelectors();
        });
    }
    ui->mainLayout->addWidget(sceneSelectors);
}

void MapEditorWindow::loadSceneLists()
{
    const auto map = sceneMapPath();
    sceneLists = MapSceneLists::resolve(assetsBasePath, map);
    linkedNpc.clear();
    linkedObject.clear();
    const QFileInfo info(currentMapFileName);
    for (bool npc : {true, false})
    {
        const auto& choices = npc ? sceneLists.npcs : sceneLists.objects;
        const auto& selected = npc ? sceneLists.selectedNpc : sceneLists.selectedObject;
        QString source;
        if (!selected.isEmpty())
            source = ContentAuthoring::resolve(assetsBasePath, selected);
        else if (selected.isNull() && choices.isEmpty())
            source = info.dir().filePath(info.completeBaseName() + (npc ? "_npc.ini" : "_obj.ini"));
        if (source.isEmpty() || !QFileInfo(source).isFile()) continue;
        if (!selected.isEmpty() && standaloneListLookup &&
            standaloneListLookup(QDir(assetsBasePath).filePath(selected)))
        {
            (npc ? linkedNpc : linkedObject) = selected;
            continue;
        }
        if (npc) loadNpcListFromFile(source, false);
        else loadObjectListFromFile(source, false);
    }
    updateSceneSelectors();
}

void MapEditorWindow::updateSceneSelectors()
{
    if (!sceneSelectors) return;
    sceneSelectors->setVisible(mapEditor.isLoaded());
    if (!mapEditor.isLoaded()) return;
    sceneMapLabel->setText(currentMapFileName.isEmpty() ? tr("未命名地图") : QFileInfo(currentMapFileName).fileName());
    sceneMapLabel->setToolTip(QDir::toNativeSeparators(mapFileState.sourcePath()));
    for (bool npc : {true, false})
    {
        auto* combo = npc ? sceneNpcCombo : sceneObjectCombo;
        const auto& choices = npc ? sceneLists.npcs : sceneLists.objects;
        const auto& current = npc ? currentNpcFileName : currentObjectFileName;
        const bool open = npc ? isNpcListOpen : isObjectListOpen;
        const bool dirty = npc ? isNpcListModified : isObjectListModified;
        const QSignalBlocker blocker(combo);
        combo->clear();
        const auto linked = linkedSceneList(npc);
        const auto& selected = npc ? sceneLists.selectedNpc : sceneLists.selectedObject;
        if (!open && linked.isEmpty() && selected.isNull())
            combo->addItem(choices.isEmpty() ? tr("未找到关联列表") :
                tr("选择列表（%1）").arg(choices.size()), "current");
        combo->addItem(tr("不加载"), QStringLiteral(""));
        int active = 0;
        for (const auto& choice : choices)
        {
            const QString target = QDir(assetsBasePath).filePath(choice);
            const bool separate = !linked.isEmpty() && choice == linked;
            if (separate || (open && current.compare(target, Qt::CaseInsensitive) == 0))
                active = combo->count();
            const auto name = QFileInfo(choice).fileName();
            combo->addItem(separate ? tr("%1（试玩关联）").arg(name) : name, choice);
        }
        if (open && !active)
        {
            active = combo->count();
            combo->addItem(current.isEmpty() ? tr("新建列表") : QFileInfo(current).fileName(), "current");
        }
        if (dirty && active) combo->setItemText(active, combo->itemText(active) + " *");
        combo->insertSeparator(combo->count());
        combo->addItem(tr("打开其他列表…"), "browse");
        if (!currentMapFileName.isEmpty() && !assetsBasePath.isEmpty())
            combo->addItem(tr("新建列表…"), "new");
        combo->setCurrentIndex(active);
        const auto& state = npc ? npcFileState : objectFileState;
        if (!linked.isEmpty())
            combo->setToolTip(tr("试玩使用 %1。关闭单独打开的列表后，重新选择即可在地图上编辑。").arg(linked));
        else combo->setToolTip(open ? tr("读取 %1\n保存 %2").arg(QDir::toNativeSeparators(state.sourcePath()),
            (npc ? npcListLoadedFromRuntimeSave : objectListLoadedFromRuntimeSave) ?
                tr("需要另存为") : QDir::toNativeSeparators(current)) : tr("按列表中的 Head.Map 匹配当前地图"));
    }
}

void MapEditorWindow::rememberSceneList(bool npc)
{
    const auto map = sceneMapPath();
    if (map.isEmpty()) return;
    const auto& current = npc ? currentNpcFileName : currentObjectFileName;
    const QString relative = current.isEmpty() ? QString() : QDir(assetsBasePath).relativeFilePath(current);
    if (!relative.isEmpty() && !(npc ? sceneLists.npcs : sceneLists.objects).contains(relative, Qt::CaseInsensitive))
        return;
    (npc ? sceneLists.selectedNpc : sceneLists.selectedObject) =
        relative.isEmpty() ? QStringLiteral("") : relative;
    MapSceneLists::remember(assetsBasePath, map, npc, relative);
}

void MapEditorWindow::chooseSceneList(bool npc, const QString& choice)
{
    if (choice == "current") return;
    if (choice.isEmpty())
    {
        if (npc && isNpcListOpen) onCloseNpcList();
        if (!npc && isObjectListOpen) onCloseObjectList();
        if (!(npc ? isNpcListOpen : isObjectListOpen))
        {
            (npc ? linkedNpc : linkedObject).clear();
            rememberSceneList(npc);
        }
        return;
    }
    if (choice == "browse")
    {
        (npc ? ui->actionLoadNpcList : ui->actionLoadObjectList)->trigger();
        return;
    }
    QString path;
    if (choice == "new")
    {
        if (npc ? isNpcListModified : isObjectListModified)
        {
            QMessageBox::information(this, tr("新建列表"), tr("请先保存当前列表或关闭它，再创建新列表。"));
            return;
        }
        bool accepted = false;
        const QFileInfo map(currentMapFileName);
        const auto name = QInputDialog::getText(this, npc ? tr("新建 NPC 列表") : tr("新建物体列表"),
            tr("文件名（不含扩展名）"), QLineEdit::Normal, map.completeBaseName(), &accepted);
        if (!accepted) return;
        QString error;
        path = NpcDataEditorWindow::createEntityFile(assetsBasePath,
            npc ? ProjectDocumentType::NpcList : ProjectDocumentType::ObjectList, name, map.fileName(), &error);
        if (path.isEmpty())
        {
            QMessageBox::warning(this, tr("无法新建列表"), error);
            return;
        }
        sceneLists = MapSceneLists::resolve(assetsBasePath, sceneMapPath());
    }
    else
    {
        const auto& current = npc ? currentNpcFileName : currentObjectFileName;
        if (current.compare(QDir(assetsBasePath).filePath(choice), Qt::CaseInsensitive) == 0) return;
        sceneLists = MapSceneLists::resolve(assetsBasePath, sceneMapPath());
        if (!(npc ? sceneLists.npcs : sceneLists.objects).contains(choice))
        {
            QMessageBox::information(this, tr("列表已变化"), tr("该列表已不存在或所属地图已变更，请重新选择。"));
            return;
        }
        if (standaloneListLookup && standaloneListLookup(QDir(assetsBasePath).filePath(choice)))
        {
            if (npc && isNpcListOpen) onCloseNpcList();
            if (!npc && isObjectListOpen) onCloseObjectList();
            if (npc ? isNpcListOpen : isObjectListOpen) return;
            (npc ? linkedNpc : linkedObject) = choice;
            MapSceneLists::remember(assetsBasePath, sceneMapPath(), npc, choice);
            return;
        }
        path = ContentAuthoring::resolve(assetsBasePath, choice);
    }
    if (npc ? loadNpcListFromFile(path) : loadObjectListFromFile(path))
        rememberSceneList(npc);
}
