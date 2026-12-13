#include "ResourceBrowserModel.h"
#include "AssetBrowser.h"
#include "AssetDragDrop.h"
#include "../core/EditorAssetPath.h"
#include "../core/GameProfile.h"

#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QMimeData>
#include <QRegularExpression>
#include <utility>

ResourceBrowserModel::ResourceBrowserModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

ResourceBrowserModel::Category ResourceBrowserModel::category(const QString& relative)
{
    const QString path = relative.toLower();
    const QString suffix = path.section('.', -1);
    if (suffix == "map" || suffix == "tmx") return Maps;
    if (suffix == "npc" || suffix == "obj" || path.endsWith("_npc.ini") || path.endsWith("_obj.ini") ||
        path.startsWith("ini/npc/") || path.startsWith("ini/npcres/") ||
        path.startsWith("ini/obj/") || path.startsWith("ini/objres/")) return Entities;
    if (path.startsWith("ini/magic/")) return Magic;
    if (path.startsWith("ini/goods/") || path.startsWith("ini/buy/")) return Goods;
    if (path.startsWith("ini/ui/") || path.endsWith(".menu.ini")) return Interface;
    if (suffix == "lua" || suffix == "script" || (suffix == "txt" && path.startsWith("script/")))
        return Scripts;
    static const QStringList images = AssetPreviewLoader::imageSuffixes();
    static const QStringList audio = AssetPreviewLoader::audioSuffixes();
    if (images.contains(suffix)) return Images;
    if (audio.contains(suffix)) return Audio;
    return Other;
}

void ResourceBrowserModel::setFiles(QList<ContentFileEntry> entries, const QString& localRoot)
{
    beginResetModel();
    activeRoot = EditorAssetPath::logicalComparisonKey(localRoot);
    files = std::move(entries);
    groups = {};
    matches.clear();
    names.clear();
    for (int i = 0; i < files.size(); ++i)
    {
        const auto& file = files[i];
        groups[category(file.resourcePath)].append(i);
        if (names.contains(file.rootPath)) continue;
        GameProfile profile;
        profile.loadFromFile(ResourcePackScanner::manifestPath(file.rootPath));
        names.insert(file.rootPath, profile.name.trimmed().isEmpty() ? QFileInfo(file.rootPath).fileName() : profile.name);
    }
    loaded = true;
    endResetModel();
}

void ResourceBrowserModel::clear()
{
    beginResetModel();
    files.clear();
    groups = {};
    matches.clear();
    names.clear();
    loaded = false;
    endResetModel();
}

void ResourceBrowserModel::filter(const QString& query, const QStringList& suffixes, bool overridesOnly)
{
    beginResetModel();
    matches.clear();
    grouped = query.isEmpty() && suffixes.isEmpty() && !overridesOnly;
    if (!grouped)
    {
        QStringList patterns;
        for (const auto& wildcard : suffixes)
            patterns.append(QRegularExpression::wildcardToRegularExpression(wildcard));
        const QRegularExpression filter(patterns.join('|'), QRegularExpression::CaseInsensitiveOption);
        for (int i = 0; i < files.size(); ++i)
        {
            if (overridesOnly && files[i].fallbackPath.isEmpty()) continue;
            const auto& path = files[i].resourcePath;
            if (!path.contains(query, Qt::CaseInsensitive)) continue;
            if (patterns.isEmpty() || filter.match(path.section('/', -1)).hasMatch())
                matches.append(i);
        }
    }
    endResetModel();
}

QString ResourceBrowserModel::stateName(const ContentFileEntry& file) const
{
    if (EditorAssetPath::logicalComparisonKey(file.rootPath) != activeRoot)
        return AssetBrowser::tr("依赖资源");
    return file.fallbackPath.isEmpty() ? AssetBrowser::tr("本地资源") : AssetBrowser::tr("本地覆盖");
}

QString ResourceBrowserModel::sourceName(const QString& root) const
{
    return names.value(root);
}

int ResourceBrowserModel::rowCount(const QModelIndex& parent) const
{
    if (!parent.isValid()) return grouped ? int(CategoryCount) : int(matches.size());
    if (!grouped || parent.column() != 0 || parent.internalId() != 0) return 0;
    return loaded ? int(groups[parent.row()].size()) : 1;
}

QModelIndex ResourceBrowserModel::index(int row, int column, const QModelIndex& parent) const
{
    if (!hasIndex(row, column, parent)) return {};
    return createIndex(row, column, quintptr(parent.isValid() ? parent.row() + 1 : 0));
}

QModelIndex ResourceBrowserModel::parent(const QModelIndex& index) const
{
    if (!index.isValid() || !index.internalId()) return {};
    return createIndex(int(index.internalId()) - 1, 0, quintptr(0));
}

const ContentFileEntry* ResourceBrowserModel::entry(const QModelIndex& index) const
{
    if (!index.isValid() || !loaded) return nullptr;
    if (grouped && !index.internalId()) return nullptr;
    const auto& rows = grouped ? groups[index.internalId() - 1] : matches;
    if (index.row() >= rows.size()) return nullptr;
    return &files[rows[index.row()]];
}

QModelIndex ResourceBrowserModel::findFile(const QString& path) const
{
    const auto sensitivity = EditorAssetPath::caseSensitivity(activeRoot);
    const auto group = grouped ? index(category(path), 0) : QModelIndex();
    for (int i = 0; i < rowCount(group); ++i)
    {
        const auto candidate = index(i, 0, group);
        const auto* file = entry(candidate);
        if (file && file->resourcePath.compare(path, sensitivity) == 0) return candidate;
    }
    return {};
}

QVariant ResourceBrowserModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) return {};
    if (grouped && !index.internalId())
    {
        if (role == Qt::FontRole)
        {
            QFont font;
            font.setBold(true);
            return font;
        }
        if (role != Qt::DisplayRole) return {};
        if (index.column() == 1)
            return loaded ? QVariant(groups[index.row()].size()) : QVariant();
        switch (index.row())
        {
        case Maps: return AssetBrowser::tr("地图");
        case Scripts: return AssetBrowser::tr("剧情脚本");
        case Entities: return AssetBrowser::tr("人物与物体");
        case Magic: return AssetBrowser::tr("武功");
        case Goods: return AssetBrowser::tr("物品与商店");
        case Interface: return AssetBrowser::tr("游戏界面");
        case Images: return AssetBrowser::tr("图片");
        case Audio: return AssetBrowser::tr("音频");
        default: return AssetBrowser::tr("其他文件");
        }
    }
    const auto* file = entry(index);
    if (!file)
        return role == Qt::DisplayRole && !index.column() ? QVariant(AssetBrowser::tr("正在查找资源…")) : QVariant();
    if (role == Qt::UserRole) return file->sourcePath;
    if (role == Qt::ToolTipRole)
        return sourceName(file->rootPath) + '\n' + QDir::toNativeSeparators(file->sourcePath);
    if (role != Qt::DisplayRole) return {};
    if (!index.column()) return file->resourcePath;
    return stateName(*file);
}

Qt::ItemFlags ResourceBrowserModel::flags(const QModelIndex& index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    if (!entry(index) && index.internalId()) return Qt::NoItemFlags;
    auto flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (entry(index)) flags |= Qt::ItemIsDragEnabled;
    return flags;
}

QStringList ResourceBrowserModel::mimeTypes() const
{
    return {AssetDragDrop::mimeType()};
}

QMimeData* ResourceBrowserModel::mimeData(const QModelIndexList& indexes) const
{
    const ContentFileEntry* selected = nullptr;
    for (const auto& index : indexes)
    {
        const auto* item = entry(index);
        if (!item || (selected && item != selected)) return nullptr;
        selected = item;
    }
    return selected ? AssetDragDrop::createMimeData(selected->rootPath, selected->resourcePath) : nullptr;
}
