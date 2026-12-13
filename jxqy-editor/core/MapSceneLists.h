#pragma once

#include <QStringList>

// All paths in this selection are relative to the active game, even for inherited files.
struct MapSceneLists
{
    QStringList npcs;
    QStringList objects;
    // Null means unresolved. An explicit empty selection means "do not load".
    QString selectedNpc;
    QString selectedObject;

    static MapSceneLists resolve(const QString& root, const QString& mapPath);
    static void remember(const QString& root, const QString& mapPath, bool npc, const QString& relative);
    static QString mapResource(QString name);
    static QString mapForScript(const QString& root, const QString& name);
    static bool hasMapHeader(const QString& path);
};
