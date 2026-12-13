#include "MapSceneLists.h"
#include "ContentAuthoring.h"
#include "EditorAssetPath.h"
#include "EditorSettings.h"
#include "INIFileEditor.h"
#include "MapFileEditor.h"
#include "MenuPageContext.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSettings>

namespace
{
QString settingKey(const QString& root, const QString& map, bool npc)
{
    const auto path = EditorAssetPath::logicalComparisonKey(QDir(root).absoluteFilePath(map));
    const auto key = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex();
    return "mapLists/" + QString::fromLatin1(key) + (npc ? "/npc" : "/object");
}

// Read only [Head]. Loading all entity records here is expensive for large maps.
bool readListMap(const QString& path, QString& name)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QByteArray header;
    while (!file.atEnd())
    {
        const auto line = file.readLine();
        if (line.isEmpty()) break;
        auto trimmed = line.trimmed();
        if (trimmed.startsWith("\xEF\xBB\xBF")) trimmed.remove(0, 3);
        if (trimmed.startsWith('['))
        {
            if (!header.isEmpty()) break;
            if (trimmed.toLower().startsWith("[head]")) header = "[Head]\n";
        }
        else if (!header.isEmpty()) header += line;
    }
    INIFileEditor ini;
    if (header.isEmpty() || !ini.loadFromString(header.toStdString())) return false;
    name = QString::fromStdString(ini.get("Head", "Map")).trimmed();
    return true;
}
}

QString MapSceneLists::mapResource(QString name)
{
    name = name.trimmed().replace('\\', '/');
    if (name.isEmpty()) return {};
    if (!name.startsWith("map/", Qt::CaseInsensitive)) name.prepend("map/");
    if (!name.endsWith(".map", Qt::CaseInsensitive) && !name.endsWith(".tmx", Qt::CaseInsensitive))
        name += ".map";
    QString relative;
    return EditorAssetPath::normalizeResourcePath(name, relative) ? relative : QString();
}

bool MapSceneLists::hasMapHeader(const QString& path)
{
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) return false;
    const auto header = input.read(MAP_EDITOR_HEADSTR_LEN);
    return MapFileEditor::isMapData(reinterpret_cast<const uint8_t*>(header.constData()), header.size());
}

QString MapSceneLists::mapForScript(const QString& root, const QString& name)
{
    const QString base = "map/" + name;
    if (!ContentAuthoring::resolve(root, base + ".map").isEmpty()) return base + ".map";
    const auto tmx = ContentAuthoring::resolve(root, base + ".tmx");
    return !tmx.isEmpty() && hasMapHeader(tmx) ? base + ".tmx" : base + ".map";
}

MapSceneLists MapSceneLists::resolve(const QString& root, const QString& mapPath)
{
    MapSceneLists result;
    if (root.isEmpty() || mapPath.isEmpty()) return result;
    const auto context = MenuPageContext::resolve(root);
    if (!context.recoveryErrors.isEmpty()) return result;
    const QString stem = QFileInfo(mapPath).completeBaseName();
    QString legacyNpc;
    QString legacyObject;
    QSet<QString> seen;
    for (const auto& provider : context.contentRoots)
    {
        QString folder;
        if (!EditorAssetPath::resolveLogicalResourcePath(provider, "ini/save", folder)) continue;
        for (const auto& file : QDir(folder).entryInfoList({"*.npc", "*.obj"}, QDir::Files))
        {
            const QString key = file.fileName().toCaseFolded();
            if (seen.contains(key)) continue;
            seen.insert(key);
            QString name;
            if (!readListMap(file.absoluteFilePath(), name)) continue;
            const bool npc = key.endsWith(".npc");
            const QString relative = "ini/save/" + file.fileName();
            if (name.isEmpty())
            {
                if (file.completeBaseName().compare(stem, Qt::CaseInsensitive) == 0)
                    (npc ? legacyNpc : legacyObject) = relative;
            }
            else if (mapResource(name).compare(mapPath, Qt::CaseInsensitive) == 0)
                (npc ? result.npcs : result.objects).append(relative);
        }
    }
    auto settings = EditorSettings::create();
    const auto select = [&](QStringList& choices, bool npc, const QString& legacy)
    {
        if (choices.isEmpty() && !legacy.isEmpty()) choices.append(legacy);
        choices.sort(Qt::CaseInsensitive);
        const auto saved = settings.value(settingKey(root, mapPath, npc));
        if (saved.isValid() && saved.toString().isEmpty()) return QStringLiteral("");
        for (const auto& choice : choices)
            if (choice.compare(saved.toString(), Qt::CaseInsensitive) == 0) return choice;
        return choices.size() == 1 ? choices.first() : QString();
    };
    result.selectedNpc = select(result.npcs, true, legacyNpc);
    result.selectedObject = select(result.objects, false, legacyObject);
    return result;
}

void MapSceneLists::remember(const QString& root, const QString& mapPath, bool npc, const QString& relative)
{
    if (root.isEmpty() || mapPath.isEmpty()) return;
    auto settings = EditorSettings::create();
    EditorSettings::setValueIfChanged(settings, settingKey(root, mapPath, npc), relative);
}
