#pragma once

#include "../core/ContentAuthoring.h"

#include <QAbstractItemModel>
#include <array>

// Category headings are available before the user requests a file listing.
// File rows refer to a single snapshot, also used for flat search results.
class ResourceBrowserModel : public QAbstractItemModel
{
public:
    enum Category { Maps, Scripts, Entities, Magic, Goods, Interface, Images, Audio, Other, CategoryCount };
    explicit ResourceBrowserModel(QObject* parent);

    void setFiles(QList<ContentFileEntry> files, const QString& localRoot);
    void clear();
    void filter(const QString& query, const QStringList& suffixes, bool overridesOnly = false);
    QString stateName(const ContentFileEntry& file) const;
    bool isLoaded() const { return loaded; }
    bool isGrouped() const { return grouped; }
    const ContentFileEntry* entry(const QModelIndex& index) const;
    QString sourceName(const QString& root) const;
    QModelIndex findFile(const QString& path) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    QModelIndex parent(const QModelIndex& index) const override;
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& = {}) const override { return 2; }
    QVariant data(const QModelIndex& index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction; }

private:
    static Category category(const QString& relative);
    QList<ContentFileEntry> files;
    QHash<QString, QString> names;
    std::array<QList<int>, CategoryCount> groups;
    QList<int> matches;
    QString activeRoot;
    bool grouped = true;
    bool loaded = false;
};
