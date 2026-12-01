#include "../core/EditorSettings.h"
#include "../core/ProjectManager.h"
#include "TestSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdio>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
using TestSupport::check;
using TestSupport::readRawFile;

bool checkDiskValues(const QString& path, const QString& copyPath,
                     const QMap<QString, QVariant>& expected)
{
    // A different path avoids QSettings' shared same-file cache.
    if (!check(QFile::copy(path, copyPath), "copy saved settings for independent disk read"))
        return false;
    QSettings disk(copyPath, QSettings::IniFormat);
    bool ok = check(disk.status() == QSettings::NoError, "saved INI is readable");
    for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        ok = check(disk.value(it.key()) == it.value(), "saved disk value matches") && ok;
    return ok;
}

#ifdef Q_OS_WIN
class ReplacementBlocker
{
public:
    explicit ReplacementBlocker(const QString& path)
        : handle(CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr))
    {
    }
    ~ReplacementBlocker()
    {
        release();
    }
    bool valid() const
    {
        return handle != INVALID_HANDLE_VALUE;
    }
    void release()
    {
        if (valid())
            CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
    }
private:
    HANDLE handle;
};

ReplacementBlocker* releaseOnFailure = nullptr;
QtMessageHandler previousHandler = nullptr;
QString observedPath;
QByteArray expectedOldBytes;
bool oldBytesPreservedAtFailure = false;
int observedFailures = 0;

void observeSettingsFailure(QtMsgType type, const QMessageLogContext& context,
                            const QString& message)
{
    if (message.startsWith("Editor settings sync failed:") && message.contains(observedPath))
    {
        ++observedFailures;
        oldBytesPreservedAtFailure = readRawFile(observedPath) == expectedOldBytes;
        if (releaseOnFailure)
            releaseOnFailure->release();
    }
    if (previousHandler)
        previousHandler(type, context, message);
    else
        std::fprintf(stderr, "%s\n", message.toUtf8().constData());
}

class FailureObservation
{
public:
    FailureObservation(const QString& path, const QByteArray& oldBytes,
                       ReplacementBlocker* release = nullptr)
    {
        observedPath = path;
        expectedOldBytes = oldBytes;
        oldBytesPreservedAtFailure = false;
        observedFailures = 0;
        releaseOnFailure = release;
        previousHandler = qInstallMessageHandler(observeSettingsFailure);
    }
    ~FailureObservation()
    {
        qInstallMessageHandler(previousHandler);
        releaseOnFailure = nullptr;
    }
};
#endif
}

bool testEditorSettingsPersistence()
{
    QTemporaryDir temporary;
    if (!check(temporary.isValid(), "create settings persistence fixture"))
        return false;
    const QString path = temporary.filePath("editor_config.ini");
    QSettings settings(path, QSettings::IniFormat);
    const QMap<QString, QVariant> original{
        {QStringLiteral("unknown/value"), QStringLiteral("保留未知字段")},
        {QStringLiteral("recentFiles"), QStringList{QStringLiteral("中文/脚本.lua"), "two.ini"}},
        {QStringLiteral("windowGeometry"), QRect(10, 20, 640, 480)},
        {QStringLiteral("windowState"), QByteArray("\0\1\2", 3)},
        {QStringLiteral("theme"), QStringLiteral("light")}};
    for (auto it = original.cbegin(); it != original.cend(); ++it)
        EditorSettings::setValueIfChanged(settings, it.key(), it.value());
    bool ok = check(EditorSettings::synchronize(settings).succeeded(), "seed settings file");
    ok = checkDiskValues(path, temporary.filePath("seed-read.ini"), original) && ok;
    const QByteArray oldBytes = readRawFile(path);

#ifdef Q_OS_WIN
    {
        ReplacementBlocker blocker(path);
        if (!check(blocker.valid(), "hold real target without delete sharing"))
            return false;
        for (auto it = original.cbegin(); it != original.cend(); ++it)
            ok = check(!EditorSettings::setValueIfChanged(settings, it.key(), it.value()),
                       "unchanged settings do not become pending writes") && ok;
        const auto unchanged = EditorSettings::synchronize(settings);
        ok = check(unchanged.succeeded() && unchanged.attempts == 1 &&
                       readRawFile(path) == oldBytes,
                   "unchanged save needs no replacement even when replacement is blocked") && ok;

        EditorSettings::setValueIfChanged(settings, "theme", QStringLiteral("dark"));
        FailureObservation observation(path, oldBytes, &blocker);
        const auto recovered = EditorSettings::synchronize(settings);
        ok = check(recovered.succeeded() && recovered.attempts == 2 &&
                       recovered.firstError == QSettings::AccessError &&
                       settings.status() == QSettings::AccessError &&
                       observedFailures == 1 && oldBytesPreservedAtFailure,
                   "first refusal keeps old bytes and a real second atomic save recovers") && ok;
    }
    auto changed = original;
    changed["theme"] = QStringLiteral("dark");
    ok = checkDiskValues(path, temporary.filePath("recovered-read.ini"), changed) && ok;
    {
        QSettings next(path, QSettings::IniFormat);
        const QByteArray before = readRawFile(path);
        ReplacementBlocker blocker(path);
        if (!check(blocker.valid(), "hold target for permanent refusal"))
            return false;
        EditorSettings::setValueIfChanged(next, "theme", QStringLiteral("light"));
        next.remove("unknown/value");
        FailureObservation observation(path, before);
        const auto refused = EditorSettings::synchronize(next);
        ok = check(!refused.succeeded() && refused.attempts == 4 &&
                       refused.firstError == QSettings::AccessError &&
                       refused.status == QSettings::AccessError && observedFailures == 1 &&
                       oldBytesPreservedAtFailure && readRawFile(path) == before,
                   "persistent refusal exhausts four attempts without truncating or changing old INI") && ok;
        blocker.release();
        const auto laterSave = EditorSettings::synchronize(next);
        ok = check(laterSave.succeeded() && next.status() == QSettings::AccessError,
                   "later operation succeeds despite Qt's retained first error") && ok;
    }
    changed["theme"] = QStringLiteral("light");
    changed["unknown/value"] = QVariant();
    ok = checkDiskValues(path, temporary.filePath("later-read.ini"), changed) && ok;
    {
        QSettings executable(path, QSettings::IniFormat);
        const QString key = QString::fromLatin1(EditorSettings::DesktopGameExecutableKey);
        const QByteArray before = readRawFile(path);
        ReplacementBlocker blocker(path);
        if (!check(blocker.valid(), "block executable preference commit"))
            return false;
        QString error;
        ok = check(!EditorSettings::writeDesktopGameExecutable(
                       executable, QCoreApplication::applicationFilePath(), &error) &&
                       !error.isEmpty() && !executable.contains(key) &&
                       readRawFile(path) == before,
                   "failed executable preference preserves old disk and restores missing key") && ok;
        blocker.release();
        ok = check(EditorSettings::synchronize(executable).succeeded(),
                   "explicit rollback can finish after access recovers") && ok;
        ok = checkDiskValues(path, temporary.filePath("rollback-read.ini"), {{key, QVariant()}}) && ok;
    }
#else
    std::fprintf(stdout, "Windows replacement-denial cases are platform-specific.\n");
#endif

    const QVariant previousPath = qApp->property("configFilePath");
    const QString projectSettings = temporary.filePath("project-settings.ini");
    qApp->setProperty("configFilePath", projectSettings);
    auto& project = ProjectManager::instance();
    if (!check(!project.isProjectOpen(), "project persistence fixture starts without open project"))
    {
        qApp->setProperty("configFilePath", previousPath);
        return false;
    }
    const QString projectPath = temporary.filePath("local.jxqyproj");
    ok = check(project.newProject(projectPath), "create isolated project for grouped saves") && ok;
    project.setRecentFiles({"first.ini", "second.ini", "first.ini"});
    const QByteArray state("saved dock state");
    project.setWindowPlacement(QRect(20, 30, 800, 600), WindowDisplayMode::Maximized, state);
    ok = check(project.recentFiles() == QStringList{"first.ini", "second.ini"},
               "recent files preserve order and remove duplicates in one update") && ok;
    const QByteArray projectBytes = readRawFile(projectSettings);
#ifdef Q_OS_WIN
    {
        ReplacementBlocker blocker(projectSettings);
        FailureObservation observation(projectSettings, projectBytes);
        ok = check(blocker.valid(), "block replacement of unchanged project preferences") && ok;
        project.setRecentFiles({"first.ini", "second.ini"});
        project.setWindowPlacement(QRect(20, 30, 800, 600), WindowDisplayMode::Maximized, state);
        ok = check(project.saveProject() && observedFailures == 0 &&
                       readRawFile(projectSettings) == projectBytes,
                   "saving unchanged project makes no settings replacement") && ok;
    }
#endif
    ok = check(project.closeProject() && project.openProject(projectPath) &&
                   project.recentFiles() == QStringList{"first.ini", "second.ini"} &&
                   project.windowGeometry() == QRect(20, 30, 800, 600) &&
                   project.windowMode() == WindowDisplayMode::Maximized &&
                   project.windowState() == state,
               "grouped recent files and window placement survive project reopen") && ok;
    project.closeProject();
    qApp->setProperty("configFilePath", previousPath);
    return ok;
}
