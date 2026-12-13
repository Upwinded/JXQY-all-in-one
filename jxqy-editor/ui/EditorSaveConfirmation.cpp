#include "EditorSaveConfirmation.h"

#include "../core/DurableFileTransaction.h"
#include "../core/ContentAuthoring.h"
#include "../core/EditorAssetPath.h"
#include "../core/MenuPageContext.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>

bool EditorSaveConfirmation::checkTarget(QWidget* parent, const QString& activeRoot, const QString& path)
{
    if (activeRoot.isEmpty()) return true;
    if (path.isEmpty()) return false;
    const QString owner = ContentAuthoring::owningGameRoot(path);
    if (EditorAssetPath::isLexicallyInside(activeRoot, path))
    {
        const QString relative = QDir(activeRoot).relativeFilePath(path);
        if (MenuPageContext::isUiResource(relative))
        {
            const auto context = MenuPageContext::resolve(activeRoot);
            const QString effective = context.readable(relative);
            if (!effective.isEmpty() && !EditorAssetPath::isLexicallyInside(activeRoot, effective) &&
                !context.readRoots.isEmpty() &&
                EditorAssetPath::logicalComparisonKey(context.readRoots.first()) != EditorAssetPath::logicalComparisonKey(activeRoot))
            {
                QMessageBox::warning(parent, QCoreApplication::translate("EditorSaveConfirmation", "界面依赖优先"),
                    QCoreApplication::translate("EditorSaveConfirmation", "此副本无法生效。请在游戏设置中开启当前游戏界面优先。\n%1").arg(relative));
                return false;
            }
        }
        if ((owner.isEmpty() || EditorAssetPath::isLexicallyInside(owner, activeRoot)) &&
            EditorAssetPath::isInside(activeRoot, path))
            return true;
    }
    else if (owner.isEmpty())
    {
        // Standalone assets are editable, shared and dependent roots are read sources.
        const QString resolved = EditorAssetPath::comparisonKey(path);
        bool standalone = ContentAuthoring::owningGameRoot(resolved).isEmpty();
        for (const auto& root : MenuPageContext::resolve(activeRoot).allReadRoots())
        {
            if (EditorAssetPath::isLexicallyInside(root, path) ||
                EditorAssetPath::isLexicallyInside(EditorAssetPath::comparisonKey(root), resolved))
                standalone = false;
        }
        if (standalone) return true;
    }
    QMessageBox::warning(parent, QCoreApplication::translate("EditorSaveConfirmation", "保存位置不可用"),
        QCoreApplication::translate("EditorSaveConfirmation", "请将文件保存到当前游戏中，或先切换到文件所属的游戏。\n%1")
            .arg(QDir::toNativeSeparators(path)));
    return false;
}

bool EditorSaveConfirmation::checkDependency(QWidget* parent, const QString& activeRoot,
    const QString& source, const QString& target)
{
    if (source.isEmpty() || !EditorAssetPath::isLexicallyInside(activeRoot, target) ||
        EditorAssetPath::isLexicallyInside(activeRoot, source))
        return true;
    const auto context = MenuPageContext::resolve(activeRoot);
    const auto relative = QDir(activeRoot).relativeFilePath(target);
    if (context.recoveryErrors.isEmpty() && EditorAssetPath::logicalComparisonKey(context.inheritedSource(relative)) ==
        EditorAssetPath::logicalComparisonKey(source))
        return true;
    QMessageBox::warning(parent, QCoreApplication::translate("EditorSaveConfirmation", "依赖资源已改变"),
        QCoreApplication::translate("EditorSaveConfirmation", "请检查当前游戏的依赖设置，或将修改另存为新文件。\n%1").arg(relative));
    return false;
}

bool EditorSaveConfirmation::confirmOverwrite(QWidget* parent, const QStringList& changedPaths)
{
    QStringList paths = changedPaths;
    paths.removeDuplicates();
    QMessageBox message(QMessageBox::Warning,
        QCoreApplication::translate("EditorSaveConfirmation", "文件已有外部改动"),
        QCoreApplication::translate("EditorSaveConfirmation",
            "以下文件已被其它程序修改、删除或新建：\n%1\n\n覆盖保存将使用当前编辑内容，替换保存位置的外部版本。取消会保留当前修改，也可以返回后另存为。")
            .arg(paths.join('\n')),
        QMessageBox::NoButton, parent);
    auto* overwrite = message.addButton(
        QCoreApplication::translate("EditorSaveConfirmation", "覆盖保存"), QMessageBox::AcceptRole);
    auto* cancel = message.addButton(
        QCoreApplication::translate("EditorSaveConfirmation", "取消"), QMessageBox::RejectRole);
    message.setDefaultButton(cancel);
    message.setEscapeButton(cancel);
    message.exec();
    return message.clickedButton() == overwrite;
}

EditorFileState::OverwriteConfirmation EditorSaveConfirmation::forWindow(QWidget* parent)
{
    return [parent](const QStringList& paths) { return confirmOverwrite(parent, paths); };
}

bool EditorSaveConfirmation::prepareBytesWrite(QWidget* parent, DurableFileTransaction& transaction,
    const QString& path, const QByteArray& bytes,
    bool expectedExists, const QByteArray& expectedBytes, QString& error)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
    {
        error = QCoreApplication::translate("EditorSaveConfirmation", "无法创建保存目录：%1").arg(QFileInfo(path).absolutePath());
        return false;
    }
    const bool exists = QFileInfo::exists(path);
    QByteArray previous;
    if (exists)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            error = QCoreApplication::translate("EditorSaveConfirmation", "无法读取保存目标，当前修改已保留：%1").arg(path);
            return false;
        }
        previous = file.readAll();
        if (file.error() != QFileDevice::NoError)
        {
            error = file.errorString();
            return false;
        }
    }
    if ((exists != expectedExists || (exists && previous != expectedBytes)) && !confirmOverwrite(parent, {path}))
    {
        error.clear();
        return false;
    }
    return transaction.addBytesWriteChecked(path, bytes, exists, previous, error);
}
