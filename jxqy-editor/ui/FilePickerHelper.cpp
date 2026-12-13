#include "FilePickerHelper.h"
#include "../core/AuthoringMutationGate.h"
#include "../core/EditorAssetPath.h"
#include "../core/ContentAuthoring.h"
#include "../core/AssetPreviewLoader.h"
#include "../core/INIFileEditor.h"
#include "../core/LegacyTextDecoder.h"
#include "../core/MenuPageContext.h"

#include <QCoreApplication>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QInputDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QRegularExpression>
#include <QListWidget>
#include <QSplitter>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QSaveFile>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace
{
const QString dialoguePortraitDirectory = QStringLiteral("asf/portrait/");
const QString legacyPortraitDirectory = QStringLiteral("mpc/portrait/");
constexpr int portraitLabelRole = Qt::UserRole + 1;

bool isDialoguePortrait(const ContentFileEntry& entry)
{
    static const QStringList imageSuffixes = AssetPreviewLoader::imageSuffixes();
    return (entry.resourcePath.startsWith(dialoguePortraitDirectory, Qt::CaseInsensitive) ||
            entry.resourcePath.startsWith(legacyPortraitDirectory, Qt::CaseInsensitive)) &&
        imageSuffixes.contains(QFileInfo(entry.resourcePath).suffix(), Qt::CaseInsensitive);
}

QHash<QString, QStringList> dialoguePortraitNumbers(const MenuPageContext& context)
{
    QFile file(context.readable(QStringLiteral("ini/ui/dialog/headfile.ini")));
    if (!file.open(QIODevice::ReadOnly))
        return {};

    std::string utf8;
    INIFileEditor heads;
    if (!LegacyTextDecoder::decodeToUtf8(file.readAll().toStdString(), LegacyTextEncoding::Auto, utf8) ||
        !heads.loadFromString(utf8))
        return {};

    QMap<int, QString> pathsByNumber;
    for (const auto& key : heads.getKeyNames("PORTRAIT"))
    {
        const auto text = QString::fromStdString(key);
        bool numeric = false;
        const int number = text.toInt(&numeric);
        // The script passes an integer and the runtime looks up its decimal form.
        if (!numeric || number < 0 || QString::number(number) != text)
            continue;

        QString name;
        if (EditorAssetPath::normalizeResourcePath(QString::fromStdString(heads.get("PORTRAIT", key)), name))
            pathsByNumber.insert(number, (dialoguePortraitDirectory + name).toCaseFolded());
    }

    QHash<QString, QStringList> numbers;
    for (auto it = pathsByNumber.cbegin(); it != pathsByNumber.cend(); ++it)
        numbers[it.value()].append(QString::number(it.key()));
    return numbers;
}
}

namespace FilePickerHelper
{

QString chooseResourceFile(QWidget* parent, const QString& assetsBasePath,
    const QStringList& folders, const QStringList& nameFilters, const QString& query, QString* resourcePath,
    bool includeDependencies)
{
    if (resourcePath) resourcePath->clear();
    auto tr = [](const char* text) { return QCoreApplication::translate("FilePickerHelper", text); };
    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto context = MenuPageContext::resolve(assetsBasePath);
    auto searchContext = context;
    if (!includeDependencies)
        searchContext.contentRoots = searchContext.readRoots = {context.activeRoot};
    const auto entries = ContentAuthoring::files(searchContext, folders, nameFilters, &error);
    QApplication::restoreOverrideCursor();
    if (!error.isEmpty())
    {
        QMessageBox::warning(parent, tr("无法查找资源"), error);
        return {};
    }
    QDialog dialog(parent);
    dialog.setObjectName("resourceFileDialog");
    const bool portraitBrowser = !folders.isEmpty() && std::all_of(
        folders.cbegin(), folders.cend(), [](const QString& folder)
        {
            return folder + '/' == dialoguePortraitDirectory || folder + '/' == legacyPortraitDirectory;
        });
    dialog.setWindowTitle(portraitBrowser ? tr("对白头像") : tr("查找资源"));
    const bool hasPortraits = std::any_of(entries.cbegin(), entries.cend(), isDialoguePortrait);
    const auto portraitNumbers = hasPortraits ? dialoguePortraitNumbers(context) : QHash<QString, QStringList>();
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = new QLabel(portraitBrowser ? tr("图下的编号可以直接用在对白脚本里。")
        : tr("按文件名或路径查找。"), &dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* searchRow = new QHBoxLayout;
    auto* search = new QLineEdit(&dialog);
    search->setObjectName("resourceFileSearch");
    search->setPlaceholderText(tr("搜索文件名或路径…"));
    searchRow->addWidget(search, 1);
    auto* portraitsOnly = new QPushButton(tr("对白头像"), &dialog);
    portraitsOnly->setObjectName("resourceFilePortraitsOnly");
    portraitsOnly->setCheckable(true);
    portraitsOnly->setChecked(portraitBrowser);
    portraitsOnly->setVisible(hasPortraits && !portraitBrowser);
    searchRow->addWidget(portraitsOnly);
    layout->addLayout(searchRow);
    auto* splitter = new QSplitter(&dialog);
    auto* list = new QListWidget(splitter);
    list->setObjectName("resourceFileList");
    list->setUniformItemSizes(true);
    list->setResizeMode(QListView::Adjust);
    auto* preview = new QLabel(splitter);
    preview->setObjectName("resourceFilePreview");
    preview->setAlignment(Qt::AlignCenter);
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    preview->setMinimumSize(220, 180);
    splitter->setSizes({480, 260});
    layout->addWidget(splitter, 1);
    auto* status = new QLabel(&dialog);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    for (int index = 0; index < entries.size(); ++index)
    {
        auto* item = new QListWidgetItem(entries[index].resourcePath, list);
        item->setData(Qt::UserRole, index);
        item->setToolTip(entries[index].resourcePath);
        if (isDialoguePortrait(entries[index]))
        {
            const auto numbers = portraitNumbers.value(entries[index].resourcePath.toCaseFolded());
            const QString label = numbers.isEmpty() ? tr("无编号") : tr("编号 %1").arg(numbers.join(", "));
            item->setData(portraitLabelRole, label);
            item->setToolTip(label + '\n' + entries[index].resourcePath);
        }
    }
    QObject::connect(list, &QListWidget::currentItemChanged, &dialog, [&](QListWidgetItem* item)
    {
        preview->clear();
        buttons->button(QDialogButtonBox::Open)->setEnabled(item);
        if (!item) return;
        const auto& entry = entries[item->data(Qt::UserRole).toInt()];
        const QString portraitLabel = item->data(portraitLabelRole).toString();
        QString description = portraitLabel.isEmpty() ? entry.resourcePath :
            entry.resourcePath + QStringLiteral("  ·  ") + portraitLabel;
        description += tr("\n来自 %1").arg(QFileInfo(entry.rootPath).fileName());
        AssetPreviewData data;
        const bool loaded = AssetPreviewLoader::load(entry.rootPath, entry.resourcePath, &data);
        preview->setAlignment(data.kind == AssetPreviewKind::Text ? Qt::AlignLeft | Qt::AlignTop : Qt::AlignCenter);
        if (loaded && !data.image.isNull())
        {
            preview->setPixmap(QPixmap::fromImage(data.image).scaled(300, 260, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            status->setText(tr("%1\n%2×%3，%4帧").arg(description).arg(data.imageWidth).arg(data.imageHeight).arg(data.frameCount));
        }
        else
        {
            if (loaded && data.kind == AssetPreviewKind::Text) preview->setText(data.text.left(1200));
            status->setText(description);
        }
    });
    const QSize thumbnailSize(94, 76);
    QHash<int, QIcon> thumbnails;
    auto filter = [&]()
    {
        const QString text = search->text().trimmed();
        const bool restrictToPortraits = portraitsOnly->isChecked();
        QListWidgetItem* first = nullptr;
        bool onlyPortraitsMatch = true;
        QList<int> visiblePortraits;
        for (int row = 0; row < list->count(); ++row)
        {
            auto* item = list->item(row);
            const bool portrait = item->data(portraitLabelRole).isValid();
            const bool matches = (!restrictToPortraits || portrait) &&
                entries[row].resourcePath.contains(text, Qt::CaseInsensitive);
            item->setHidden(!matches);
            if (!matches)
                continue;
            if (!first)
                first = item;
            if (portrait)
                visiblePortraits.append(row);
            else
                onlyPortraitsMatch = false;
        }

        const bool gallery = restrictToPortraits || (first && onlyPortraitsMatch);
        const auto viewMode = gallery ? QListView::IconMode : QListView::ListMode;
        if (list->viewMode() != viewMode)
        {
            list->setViewMode(viewMode);
            list->setMovement(QListView::Static);
            list->setUniformItemSizes(!gallery);
            list->setWrapping(gallery);
            list->setWordWrap(gallery);
            list->setGridSize(gallery ? QSize(114, 120) : QSize());
            list->setIconSize(gallery ? thumbnailSize : QSize());
            if (!gallery)
            {
                for (auto it = thumbnails.cbegin(); it != thumbnails.cend(); ++it)
                {
                    auto* item = list->item(it.key());
                    item->setText(entries[it.key()].resourcePath);
                    item->setIcon(QIcon());
                }
            }
        }
        if (gallery)
        {
            for (const int row : visiblePortraits)
            {
                const auto& entry = entries[row];
                if (!thumbnails.contains(row))
                {
                    AssetPreviewData data;
                    QIcon thumbnail;
                    if (AssetPreviewLoader::load(entry.rootPath, entry.resourcePath, &data) && !data.image.isNull())
                    {
                        const QPixmap image = QPixmap::fromImage(
                            data.image.scaled(thumbnailSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                        thumbnail.addPixmap(image);
                        thumbnail.addPixmap(image, QIcon::Selected);
                    }
                    thumbnails.insert(row, thumbnail);
                }
                auto* item = list->item(row);
                item->setText(item->data(portraitLabelRole).toString() + '\n' + QFileInfo(entry.resourcePath).fileName());
                item->setIcon(thumbnails.value(row));
            }
        }
        list->setCurrentItem(first);
        buttons->button(QDialogButtonBox::Open)->setEnabled(first);
        if (!first) status->setText(tr("没有匹配的资源，请换一个文件名或路径。"));
    };
    search->setText(query);
    QObject::connect(search, &QLineEdit::textChanged, &dialog, filter);
    QObject::connect(portraitsOnly, &QPushButton::toggled, &dialog, filter);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, [&]() { dialog.accept(); });
    filter();
    search->setFocus();
    dialog.resize(820, 560);
    if (dialog.exec() != QDialog::Accepted || !list->currentItem()) return {};
    const auto& selected = entries[list->currentItem()->data(Qt::UserRole).toInt()];
    if (resourcePath) *resourcePath = selected.resourcePath;
    return selected.sourcePath;
}

void addScriptAuthoringButtons(QLineEdit* fileEdit,
    std::function<QString()> assetsBasePathGetter,
    std::function<QString()> mapNameGetter, QWidget* parent,
    std::function<void(const QString&)> openScript)
{
    auto* wrapper = fileEdit ? fileEdit->parentWidget() : nullptr;
    auto* layout = wrapper ? qobject_cast<QHBoxLayout*>(wrapper->layout()) : nullptr;
    if (!layout) return;
    auto tr = [](const char* text) { return QCoreApplication::translate("FilePickerHelper", text); };
    auto* edit = new QPushButton(tr("编辑"), wrapper);
    edit->setObjectName(fileEdit->objectName() + "OpenScriptButton");
    edit->setToolTip(tr("打开已绑定的脚本"));
    auto* create = new QPushButton(tr("新建脚本"), wrapper);
    create->setObjectName(fileEdit->objectName() + "NewScriptButton");
    layout->addWidget(edit);
    layout->addWidget(create);
    QObject::connect(edit, &QPushButton::clicked, parent, [=]()
    {
        const QString path = ContentAuthoring::bindingScript(assetsBasePathGetter(), mapNameGetter(), fileEdit->text());
        if (path.isEmpty()) QMessageBox::information(parent, tr("脚本未找到"), tr("请先选择已有脚本，或点击“新建脚本”。"));
        else openScript(path);
    });
    QObject::connect(create, &QPushButton::clicked, parent, [=]()
    {
        bool accepted = false;
        const QString name = QInputDialog::getText(parent, tr("新建并绑定脚本"), tr("脚本名称"), QLineEdit::Normal, {}, &accepted);
        if (!accepted) return;
        QString error;
        const QString path = ContentAuthoring::createBindingScript(assetsBasePathGetter(), mapNameGetter(), name, error);
        if (path.isEmpty()) QMessageBox::warning(parent, tr("无法创建脚本"), error);
        else
        {
            fileEdit->setText(QFileInfo(path).fileName());
            openScript(path);
        }
    });
}

namespace
{

struct EntityResourceRule
{
    QStringList allowedFolders;
    bool fileNameOnly = false;
    bool alternateFoldersDirectFilesOnly = false;
    bool list = false;
};

EntityResourceRule entityResourceRule(EntityResourceField field)
{
    switch (field)
    {
    case EntityResourceField::NpcIni:
        return {{QStringLiteral("ini/npcres"), QStringLiteral("ini/npc")},
                false, true, false};
    case EntityResourceField::ObjFile:
        return {{QStringLiteral("ini/objres")}, false, false, false};
    case EntityResourceField::ScriptFile:
        return {{QStringLiteral("script")}, true, false, false};
    case EntityResourceField::BodyIni:
    case EntityResourceField::DropIni:
        return {{QStringLiteral("ini/obj")}, false, false, false};
    case EntityResourceField::FlyIni:
    case EntityResourceField::MagicIni:
        return {{QStringLiteral("ini/magic")}, false, false, false};
    case EntityResourceField::FlyInis:
        return {{QStringLiteral("ini/magic")}, false, false, true};
    case EntityResourceField::WavFile:
        return {{QStringLiteral("sound")}, false, false, false};
    case EntityResourceField::ReviveNpcIni:
        return {{QStringLiteral("ini/npc")}, false, false, false};
    }
    return {};
}

QStringList entityResourceBasePaths(const QString& assetsBasePath,
                                    EntityResourceField field)
{
    QStringList paths;
    for (const QString& folder : entityResourceRule(field).allowedFolders)
        paths.append(QDir(assetsBasePath).filePath(folder));
    return paths;
}

bool normalizeSingleEntityResourceReference(const QString& input,
                                            const EntityResourceRule& rule,
                                            QString& output)
{
    output.clear();
    if (input.trimmed().isEmpty())
        return true;

    QString normalized;
    if (!EditorAssetPath::normalizeResourcePath(input, normalized))
        return false;

    bool removedKnownFolder = false;
    for (int folderIndex = 0; folderIndex < rule.allowedFolders.size(); ++folderIndex)
    {
        QString folder = rule.allowedFolders[folderIndex];
        folder.replace('\\', '/');
        while (folder.endsWith('/'))
            folder.chop(1);
        if (normalized.startsWith(folder + '/', Qt::CaseInsensitive))
        {
            normalized = normalized.mid(folder.size() + 1);
            if (rule.alternateFoldersDirectFilesOnly && folderIndex > 0 &&
                normalized.contains('/'))
            {
                return false;
            }
            removedKnownFolder = true;
            break;
        }
    }

    const QString topFolder = normalized.section('/', 0, 0).toLower();
    if (!removedKnownFolder &&
        (topFolder == QStringLiteral("ini") ||
         topFolder == QStringLiteral("script") ||
         topFolder == QStringLiteral("sound")))
    {
        return false;
    }

    QString validated;
    if (!EditorAssetPath::normalizeResourcePath(normalized, validated))
        return false;
    if (rule.fileNameOnly)
        validated = validated.section('/', -1);
    validated.replace('/', '\\');
    output = validated;
    return true;
}

bool normalizeEntityResourceList(const QString& input,
                                 const EntityResourceRule& rule,
                                 QString& output)
{
    QString canonicalInput = input;
    canonicalInput.replace(QChar(0xFF1B), QChar(';'));

    QStringList normalizedItems;
    const QStringList items = canonicalInput.split(';', Qt::KeepEmptyParts);
    EntityResourceRule itemRule = rule;
    itemRule.list = false;
    for (QString item : items)
    {
        item = item.trimmed();
        if (item.isEmpty())
        {
            normalizedItems.append(QString());
            continue;
        }

        item.replace(QChar(0xFF1A), QChar(':'));
        QString fileName = item;
        QString distanceSuffix;
        const int colon = item.lastIndexOf(':');
        if (colon >= 0)
        {
            if (item.indexOf(':') != colon)
                return false;
            bool distanceOk = false;
            const QString distance = item.mid(colon + 1).trimmed();
            distance.toInt(&distanceOk);
            if (!distanceOk)
                return false;
            fileName = item.left(colon).trimmed();
            if (fileName.isEmpty())
                return false;
            distanceSuffix = QStringLiteral(":") + distance;
        }

        QString normalizedFile;
        if (!normalizeSingleEntityResourceReference(fileName, itemRule, normalizedFile))
            return false;
        normalizedItems.append(normalizedFile + distanceSuffix);
    }
    output = normalizedItems.join(';');
    return true;
}

bool confirmAndCreateLocalOverride(QWidget* parent,
                                   const EntityResourceSelection& selection)
{
    bool overwrite = false;
    if (QFileInfo::exists(selection.localOverridePath) &&
        EditorAssetPath::logicalComparisonKey(selection.localOverridePath) !=
            EditorAssetPath::logicalComparisonKey(selection.sourceFilePath))
    {
        const QMessageBox::StandardButton answer = QMessageBox::question(parent,
            QCoreApplication::translate("FilePickerHelper", "覆盖本地资源"),
            QCoreApplication::translate("FilePickerHelper",
                "本地覆盖文件已存在，是否用所选来源替换？\n\n%1")
                .arg(selection.localOverridePath),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return false;
        overwrite = true;
    }

    QString errorMessage;
    if (!copyEntityResourceToLocalOverride(selection, overwrite, errorMessage))
    {
        QMessageBox::warning(parent,
            QCoreApplication::translate("FilePickerHelper", "复制失败"),
            QCoreApplication::translate("FilePickerHelper",
                "无法创建本地覆盖：%1").arg(errorMessage));
        return false;
    }
    return true;
}

bool resolveInheritedSelectionAction(QWidget* parent,
                                     const EntityResourceSelection& selection)
{
    QMessageBox dialog(parent);
    dialog.setObjectName(QStringLiteral("entityResourceInheritanceDialog"));
    dialog.setWindowTitle(QCoreApplication::translate(
        "FilePickerHelper", "继承资源处理"));
    dialog.setIcon(selection.referenceResolvesToSource
        ? QMessageBox::Question : QMessageBox::Warning);

    QPushButton* referenceButton = nullptr;
    if (selection.referenceResolvesToSource)
    {
        dialog.setText(QCoreApplication::translate("FilePickerHelper",
            "所选文件来自只读资源根。仅保存引用不会复制文件；运行时会继续从该继承根读取。"));
        referenceButton = dialog.addButton(QCoreApplication::translate(
            "FilePickerHelper", "仅保存引用"), QMessageBox::AcceptRole);
        referenceButton->setObjectName(QStringLiteral("saveInheritedReferenceButton"));
    }
    else
    {
        if (selection.effectiveFilePath.isEmpty())
        {
            dialog.setText(QCoreApplication::translate("FilePickerHelper",
                "该相对引用无法解析到所选文件，请复制为本地覆盖。"));
        }
        else
        {
            dialog.setText(QCoreApplication::translate("FilePickerHelper",
                "该相对引用会优先解析到另一个同名文件，不能直接引用所选来源。请复制为本地覆盖。"));
            dialog.setInformativeText(QCoreApplication::translate(
                "FilePickerHelper", "当前优先文件：%1")
                .arg(selection.effectiveFilePath));
        }
    }
    QPushButton* copyButton = dialog.addButton(QCoreApplication::translate(
        "FilePickerHelper", "复制为本地覆盖"), QMessageBox::ActionRole);
    copyButton->setObjectName(QStringLiteral("copyLocalOverrideButton"));
    QPushButton* cancelButton = dialog.addButton(QMessageBox::Cancel);
    cancelButton->setObjectName(QStringLiteral("cancelInheritedResourceButton"));
    dialog.exec();

    if (dialog.clickedButton() == referenceButton)
        return true;
    if (dialog.clickedButton() != copyButton)
        return false;
    return confirmAndCreateLocalOverride(parent, selection);
}

bool pickEntityResourceReference(QWidget* parent, const QString& filter,
                                 const QString& title,
                                 const QString& activeAssetsPath,
                                 EntityResourceField field,
                                 const std::function<QString()>& localDefaultDirGetter,
                                 QString& resourceReference)
{
    resourceReference.clear();
    if (activeAssetsPath.isEmpty() || !QDir(activeAssetsPath).exists())
    {
        QMessageBox::warning(parent,
            QCoreApplication::translate("FilePickerHelper", "路径未配置"),
            QCoreApplication::translate("FilePickerHelper",
                "找不到资源目录。请在“游戏 → 选择资源目录”中选择资源根目录或游戏文件夹。"));
        return false;
    }

    const ResourceContentRootResolution resolution =
        ResourcePackScanner::resolveContentRoots(activeAssetsPath);
    if (!resolution.recoveryErrors.isEmpty())
    {
        QMessageBox::critical(parent,
            QCoreApplication::translate(
                "FilePickerHelper", "文件事务恢复失败"),
            QCoreApplication::translate(
                "FilePickerHelper",
                "资源目录中存在未能安全恢复的保存事务，无法选择资源：\n%1")
                .arg(resolution.recoveryErrors.join('\n')));
        return false;
    }
    QStringList folders = entityResourceFolders(field);
    if (field == EntityResourceField::ScriptFile && localDefaultDirGetter)
    {
        QString relative;
        if (EditorAssetPath::makeLogicalResourceRelativePath(activeAssetsPath, localDefaultDirGetter(), relative)
            && relative.startsWith("script/map/"))
            folders = {relative, "script/goods", "script/common"};
    }
    const auto patterns = QRegularExpression("\\(([^)]+)\\)").match(filter);
    const QStringList filters = patterns.hasMatch()
        ? patterns.captured(1).split(' ', Qt::SkipEmptyParts) : QStringList();
    const QString filePath = chooseResourceFile(parent, activeAssetsPath, folders, filters);
    if (filePath.isEmpty()) return false;

    EntityResourceSelection selection;
    if (!inspectEntityResourceSelection(activeAssetsPath, resolution.roots,
            field, filePath, selection))
    {
        QMessageBox::warning(parent,
            QCoreApplication::translate("FilePickerHelper", "文件范围限制"),
            QCoreApplication::translate("FilePickerHelper",
                "所选路径不是可读取的文件、不在该字段对应的逻辑资源目录内，或无法生成安全的相对资源路径。"));
        return false;
    }

    if (selection.referenceResolvesToSource || resolveInheritedSelectionAction(parent, selection))
    {
        resourceReference = selection.resourceReference;
        return true;
    }
    return false;
}

/// 在指定 QFormLayout 中查找 fileEdit 所在行号，找不到返回 -1。
int findFormLayoutRow(QFormLayout* formLayout, QLineEdit* fileEdit)
{
    for (int i = 0; i < formLayout->rowCount(); i++)
    {
        QLayoutItem* item = formLayout->itemAt(i, QFormLayout::FieldRole);
        if (item && item->widget() == fileEdit)
        {
            return i;
        }
    }
    return -1;
}

/// 沿 layout 的父对象链向上查找第一个 QWidget，用于嵌套 addLayout 的场景。
/// commonForm 这类通过 addLayout 嵌入的子 layout，其 parentWidget() 在部分 Qt
/// 版本中可能为空，需要向上遍历到真正挂载的 widget。
QWidget* resolveLayoutOwningWidget(QFormLayout* formLayout, QLineEdit* fileEdit,
                                   QWidget* explicitParent)
{
    if (formLayout)
    {
        if (QWidget* widget = formLayout->parentWidget())
        {
            return widget;
        }
        // 子 layout 的 parentWidget() 可能为空，沿 QObject parent 向上找 widget。
        for (QObject* obj = formLayout->parent(); obj; obj = obj->parent())
        {
            if (obj->isWidgetType())
            {
                return static_cast<QWidget*>(obj);
            }
        }
    }
    if (fileEdit)
    {
        if (QWidget* widget = fileEdit->parentWidget())
        {
            return widget;
        }
    }
    return explicitParent;
}

/// 为 fileEdit 包装"输入框 + 按钮"并插入 formLayout。
/// @param buttonLabel    按钮文字（"..." 或 "+..."）
/// @param buttonWidth    按钮宽度
/// @param buttonTip      按钮提示
/// @param onClicked      按钮点击回调
/// @param explicitParent 当 formLayout/fileEdit 的 parentWidget 为空时的备用父控件
void wrapFileEditWithButton(QLineEdit* fileEdit, QFormLayout* formLayout,
                            int targetRow, const QString& buttonLabel,
                            int buttonWidth, const QString& buttonTip,
                            std::function<void()> onClicked,
                            QWidget* explicitParent)
{
    QWidget* parentWidget = resolveLayoutOwningWidget(formLayout, fileEdit, explicitParent);
    if (!parentWidget) return;

    auto wrapper = new QWidget(parentWidget);
    auto hLayout = new QHBoxLayout(wrapper);
    hLayout->setContentsMargins(0, 0, 0, 0);
    hLayout->setSpacing(2);

    formLayout->removeWidget(fileEdit);
    fileEdit->setParent(wrapper);
    hLayout->addWidget(fileEdit, 1);

    auto button = new QPushButton(buttonLabel, wrapper);
    if (fileEdit && !fileEdit->objectName().isEmpty())
    {
        button->setObjectName(fileEdit->objectName() +
            (buttonLabel.startsWith(QLatin1Char('+'))
                ? QStringLiteral("AppendPickerButton")
                : QStringLiteral("PickerButton")));
    }
    button->setFixedSize(buttonWidth, fileEdit->sizeHint().height());
    button->setToolTip(buttonTip);
    hLayout->addWidget(button);

    formLayout->setWidget(targetRow, QFormLayout::FieldRole, wrapper);

    QObject::connect(button, &QPushButton::clicked, parentWidget, [onClicked]() { onClicked(); });
}

/// 构建文件选择并写入 fileEdit 的通用逻辑。
/// @param restrictToAssets 为 true 且 assets 路径无效时，提示并拒绝写入
/// @param defaultDirGetter 返回文件对话框默认打开目录的回调（绝对路径），为空则使用 assetsBasePath
void pickFileAndSetResult(QLineEdit* fileEdit, QWidget* dialogParent,
                          const QString& filter, const QString& title,
                          std::function<QString()> assetsBasePathGetter,
                          bool restrictToAssets,
                          std::function<QString()> defaultDirGetter,
                          std::function<QString()> resourceBasePathGetter,
                          bool fileNameOnly,
                          std::function<QStringList()> resourceBasePathsGetter,
                          bool alternateRootsDirectFilesOnly)
{
    QString assetsBasePath = assetsBasePathGetter();

    if (restrictToAssets && (assetsBasePath.isEmpty() || !QDir(assetsBasePath).exists()))
    {
        QMessageBox::warning(dialogParent, QCoreApplication::translate("FilePickerHelper", "路径未配置"),
            QCoreApplication::translate("FilePickerHelper", "找不到资源目录。请在“游戏 → 选择资源目录”中选择资源根目录或游戏文件夹。"));
        return;
    }

    QString startDir;
    if (defaultDirGetter)
    {
        QString candidateDir = defaultDirGetter();
        if (!candidateDir.isEmpty() && QDir(candidateDir).exists())
        {
            startDir = candidateDir;
        }
    }
    if (startDir.isEmpty())
    {
        startDir = assetsBasePath;
        if (startDir.isEmpty())
        {
            startDir = QDir::currentPath();
        }
    }

    QString filePath = QFileDialog::getOpenFileName(
        dialogParent, title, startDir, filter, nullptr,
        QFileDialog::DontResolveSymlinks);

    if (filePath.isEmpty()) return;

    QStringList resourceBasePaths;
    if (resourceBasePathsGetter)
        resourceBasePaths = resourceBasePathsGetter();
    else
        resourceBasePaths.append(resourceBasePathGetter ? resourceBasePathGetter() : assetsBasePath);
    resourceBasePaths.removeAll(QString());
    QString relativePath;
    if (!makeResourceReference(
            assetsBasePath, resourceBasePaths, filePath, relativePath, fileNameOnly,
            alternateRootsDirectFilesOnly))
    {
        QMessageBox::warning(dialogParent, QCoreApplication::translate("FilePickerHelper", "文件范围限制"),
            QCoreApplication::translate("FilePickerHelper",
                "所选路径不是可读取的文件、不在该字段对应的逻辑资源目录内，或无法生成安全的相对资源路径。\n\n"
                "字段资源目录: %1\n文件路径: %2")
                .arg(resourceBasePaths.join(QStringLiteral("; ")), filePath));
        return;
    }

    fileEdit->setText(relativePath);
}

} // anonymous namespace

bool normalizeEntityResourceReference(EntityResourceField field,
                                      const QString& input,
                                      QString& output)
{
    const EntityResourceRule rule = entityResourceRule(field);
    if (rule.allowedFolders.isEmpty())
    {
        output.clear();
        return false;
    }
    return rule.list
        ? normalizeEntityResourceList(input, rule, output)
        : normalizeSingleEntityResourceReference(input, rule, output);
}

QStringList entityResourceFolders(EntityResourceField field)
{
    return entityResourceRule(field).allowedFolders;
}

bool inspectEntityResourceSelection(
    const QString& activeAssetsPath,
    const QList<ResourceContentRoot>& orderedRoots,
    EntityResourceField field,
    const QString& selectedFilePath,
    EntityResourceSelection& selection)
{
    selection = {};
    const EntityResourceRule rule = entityResourceRule(field);
    if (activeAssetsPath.isEmpty() || orderedRoots.isEmpty() ||
        rule.allowedFolders.isEmpty() || selectedFilePath.isEmpty())
    {
        return false;
    }

    const QString localRoot = EditorAssetPath::normalizedAbsolutePath(activeAssetsPath);
    const QString selectedPath = EditorAssetPath::normalizedAbsolutePath(selectedFilePath);
    if (localRoot.isEmpty() || selectedPath.isEmpty() ||
        !QFileInfo(selectedPath).isFile())
    {
        return false;
    }

    int sourceRootIndex = -1;
    int sourceFolderIndex = -1;
    QString reference;
    for (int rootIndex = 0; rootIndex < orderedRoots.size() && sourceRootIndex < 0;
         ++rootIndex)
    {
        const ResourceContentRoot& root = orderedRoots[rootIndex];
        QString rootRelativePath;
        if (!root.available ||
            !EditorAssetPath::makeLogicalResourceRelativePath(
                root.rootPath, selectedPath, rootRelativePath))
        {
            continue;
        }
        for (int folderIndex = 0; folderIndex < rule.allowedFolders.size(); ++folderIndex)
        {
            const QString basePath = QDir(root.rootPath).filePath(
                rule.allowedFolders[folderIndex]);
            QString normalized;
            if (!EditorAssetPath::makeLogicalResourceRelativePath(
                    basePath, selectedPath, normalized))
                continue;
            if (rule.alternateFoldersDirectFilesOnly && folderIndex > 0 &&
                normalized.contains('/'))
            {
                continue;
            }
            if (rule.fileNameOnly)
                normalized = normalized.section('/', -1);
            normalized.replace('/', '\\');
            sourceRootIndex = rootIndex;
            sourceFolderIndex = folderIndex;
            reference = normalized;
            break;
        }
    }
    if (sourceRootIndex < 0 || sourceFolderIndex < 0 || reference.isEmpty())
        return false;

    QString normalizedReference = reference;
    normalizedReference.replace('\\', '/');
    QString effectivePath;
    // 业务目录候选在调用端按声明顺序尝试；每个候选再按内容根顺序回退。
    // 因此 NpcIni 的 npcres 优先级高于所有根中的 legacy ini/npc。
    for (int folderIndex = 0;
         folderIndex < rule.allowedFolders.size() && effectivePath.isEmpty();
         ++folderIndex)
    {
        if (rule.alternateFoldersDirectFilesOnly && folderIndex > 0 &&
            normalizedReference.contains('/'))
        {
            continue;
        }
        for (const ResourceContentRoot& root : orderedRoots)
        {
            if (!root.available)
                continue;
            const QString relativeCandidate =
                rule.allowedFolders[folderIndex] + QLatin1Char('/') +
                normalizedReference;
            QString candidate;
            if (EditorAssetPath::resolveLogicalResourcePath(
                    root.rootPath, relativeCandidate, candidate) &&
                QFileInfo(candidate).isFile())
            {
                effectivePath = candidate;
                break;
            }
        }
    }

    const QString localOverrideRelativePath =
        rule.allowedFolders.front() + QLatin1Char('/') + normalizedReference;
    QString targetPath;
    if (!EditorAssetPath::resolveLogicalResourcePath(
            localRoot, localOverrideRelativePath, targetPath))
        return false;

    selection.resourceReference = reference;
    selection.sourceFilePath = selectedPath;
    selection.sourceRootPath = EditorAssetPath::normalizedAbsolutePath(
        orderedRoots[sourceRootIndex].rootPath);
    selection.localRootPath = localRoot;
    selection.localOverridePath = targetPath;
    selection.effectiveFilePath = effectivePath;
    selection.inherited =
        EditorAssetPath::logicalComparisonKey(selection.sourceRootPath) !=
        EditorAssetPath::logicalComparisonKey(localRoot);
    selection.referenceResolvesToSource = !effectivePath.isEmpty() &&
        EditorAssetPath::logicalComparisonKey(effectivePath) ==
            EditorAssetPath::logicalComparisonKey(selectedPath);
    return true;
}

bool copyEntityResourceToLocalOverride(const EntityResourceSelection& selection,
                                       bool overwrite,
                                       QString& errorMessage)
{
    errorMessage.clear();
    QString sourceRelativePath;
    if (selection.sourceFilePath.isEmpty() || selection.sourceRootPath.isEmpty() ||
        selection.localRootPath.isEmpty() || selection.localOverridePath.isEmpty() ||
        !EditorAssetPath::makeLogicalResourceRelativePath(
            selection.sourceRootPath, selection.sourceFilePath,
            sourceRelativePath) ||
        !EditorAssetPath::isInside(selection.localRootPath, selection.localOverridePath))
    {
        errorMessage = QCoreApplication::translate(
            "FilePickerHelper", "来源或目标路径无效。");
        return false;
    }
    if (EditorAssetPath::logicalComparisonKey(selection.sourceFilePath) ==
        EditorAssetPath::logicalComparisonKey(selection.localOverridePath))
    {
        return true;
    }
    AuthoringMutationGate::Lease mutationLease =
        AuthoringMutationGate::instance().acquireMutationLeaseForPath(
            selection.localOverridePath);
    if (!mutationLease ||
        !mutationLease.addResourcePath(selection.sourceFilePath))
    {
        errorMessage = QCoreApplication::translate(
            "FilePickerHelper", "资源包正在更新或进行其他写入");
        return false;
    }
    if (!QFileInfo(selection.sourceFilePath).isFile())
    {
        errorMessage = QCoreApplication::translate(
            "FilePickerHelper", "来源文件不存在。");
        return false;
    }
    if (QFileInfo::exists(selection.localOverridePath) && !overwrite)
    {
        errorMessage = QCoreApplication::translate(
            "FilePickerHelper", "本地覆盖文件已存在。");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(selection.localOverridePath).dir().absolutePath()))
    {
        errorMessage = QCoreApplication::translate(
            "FilePickerHelper", "无法创建目标目录。");
        return false;
    }

    QFile source(selection.sourceFilePath);
    if (!source.open(QIODevice::ReadOnly))
    {
        errorMessage = source.errorString();
        return false;
    }
    QSaveFile target(selection.localOverridePath);
    if (!target.open(QIODevice::WriteOnly))
    {
        errorMessage = target.errorString();
        return false;
    }
    QByteArray buffer;
    buffer.resize(64 * 1024);
    while (true)
    {
        const qint64 readCount = source.read(buffer.data(), buffer.size());
        if (readCount < 0)
        {
            errorMessage = source.errorString();
            target.cancelWriting();
            return false;
        }
        if (readCount == 0)
            break;
        if (target.write(buffer.constData(), readCount) != readCount)
        {
            errorMessage = target.errorString();
            target.cancelWriting();
            return false;
        }
    }
    if (!target.commit())
    {
        errorMessage = target.errorString();
        return false;
    }
    return true;
}

bool makeResourceReference(const QString& assetsBasePath,
                           const QString& resourceBasePath,
                           const QString& selectedFilePath,
                           QString& resourceReference,
                           bool fileNameOnly)
{
    return makeResourceReference(assetsBasePath, QStringList{resourceBasePath},
        selectedFilePath, resourceReference, fileNameOnly, false);
}

bool makeResourceReference(const QString& assetsBasePath,
                           const QStringList& resourceBasePaths,
                           const QString& selectedFilePath,
                           QString& resourceReference,
                           bool fileNameOnly,
                           bool alternateRootsDirectFilesOnly)
{
    resourceReference.clear();
    QString selectedAssetsRelativePath;
    if (assetsBasePath.isEmpty() || resourceBasePaths.isEmpty() ||
        selectedFilePath.isEmpty() ||
        !EditorAssetPath::makeLogicalResourceRelativePath(
            assetsBasePath, selectedFilePath, selectedAssetsRelativePath))
    {
        return false;
    }

    for (int rootIndex = 0; rootIndex < resourceBasePaths.size(); ++rootIndex)
    {
        const QString& resourceBasePath = resourceBasePaths[rootIndex];
        if (resourceBasePath.isEmpty() ||
            !EditorAssetPath::isLexicallyInside(
                assetsBasePath, resourceBasePath))
        {
            continue;
        }

        QString normalized;
        if (!EditorAssetPath::makeLogicalResourceRelativePath(
                resourceBasePath, selectedFilePath, normalized))
            continue;
        if (alternateRootsDirectFilesOnly && rootIndex > 0 && normalized.contains('/'))
            continue;
        if (fileNameOnly)
            normalized = normalized.section('/', -1);
        normalized.replace('/', '\\');
        resourceReference = normalized;
        return true;
    }
    return false;
}

void addEntityResourcePickerButton(QLineEdit* fileEdit, const QString& filter,
                                   std::function<QString()> assetsBasePathGetter,
                                   EntityResourceField field, QWidget* parent,
                                   std::function<QString()> defaultDirGetter)
{
    QWidget* parentWidget = fileEdit ? fileEdit->parentWidget() : nullptr;
    QFormLayout* formLayout = parentWidget
        ? qobject_cast<QFormLayout*>(parentWidget->layout()) : nullptr;
    addEntityResourcePickerButton(fileEdit, formLayout, filter,
        std::move(assetsBasePathGetter), field, parent, std::move(defaultDirGetter));
}

void addEntityResourcePickerButton(QLineEdit* fileEdit, QFormLayout* formLayout,
                                   const QString& filter,
                                   std::function<QString()> assetsBasePathGetter,
                                   EntityResourceField field, QWidget* parent,
                                   std::function<QString()> defaultDirGetter)
{
    if (!formLayout || !fileEdit)
        return;
    const int targetRow = findFormLayoutRow(formLayout, fileEdit);
    if (targetRow < 0)
        return;
    wrapFileEditWithButton(fileEdit, formLayout, targetRow,
        QCoreApplication::translate("FilePickerHelper", "..."), 28,
        QCoreApplication::translate("FilePickerHelper", "选择文件"),
        [parent, fileEdit, filter, assetsBasePathGetter, field, defaultDirGetter]()
        {
            QString reference;
            if (pickEntityResourceReference(parent, filter,
                    QCoreApplication::translate("FilePickerHelper", "选择文件"),
                    assetsBasePathGetter(), field, defaultDirGetter, reference))
            {
                fileEdit->setText(reference);
            }
        }, parent);
}

void addEntityResourcePickerButton(
    QLineEdit* fileEdit, QFormLayout* formLayout, const QString& filter,
    std::function<QString()> assetsBasePathGetter,
    std::function<EntityResourceField()> fieldGetter, QWidget* parent,
    std::function<QString()> defaultDirGetter)
{
    if (!formLayout)
        return;
    const int targetRow = findFormLayoutRow(formLayout, fileEdit);
    if (targetRow < 0)
        return;

    wrapFileEditWithButton(fileEdit, formLayout, targetRow,
        QCoreApplication::translate("FilePickerHelper", "..."), 28,
        QCoreApplication::translate("FilePickerHelper", "选择文件"),
        [parent, fileEdit, filter, assetsBasePathGetter, fieldGetter,
         defaultDirGetter]()
        {
            const EntityResourceField field = fieldGetter();
            QString reference;
            if (pickEntityResourceReference(parent, filter,
                    QCoreApplication::translate("FilePickerHelper", "选择文件"),
                    assetsBasePathGetter(), field, defaultDirGetter, reference))
            {
                fileEdit->setText(reference);
            }
        },
        parent);
}

void addEntityResourceAppendPickerButton(QLineEdit* fileEdit, const QString& filter,
                                         std::function<QString()> assetsBasePathGetter,
                                         EntityResourceField field, QWidget* parent)
{
    QWidget* parentWidget = fileEdit ? fileEdit->parentWidget() : nullptr;
    QFormLayout* formLayout = parentWidget
        ? qobject_cast<QFormLayout*>(parentWidget->layout()) : nullptr;
    if (!formLayout)
        return;
    const int targetRow = findFormLayoutRow(formLayout, fileEdit);
    if (targetRow < 0)
        return;
    wrapFileEditWithButton(fileEdit, formLayout, targetRow,
        QCoreApplication::translate("FilePickerHelper", "+..."), 36,
        QCoreApplication::translate("FilePickerHelper", "追加选择文件"),
        [parent, fileEdit, filter, assetsBasePathGetter, field]()
        {
            QString reference;
            if (!pickEntityResourceReference(parent, filter,
                    QCoreApplication::translate("FilePickerHelper", "追加选择文件"),
                    assetsBasePathGetter(), field, {}, reference))
            {
                return;
            }
            QString currentText = fileEdit->text().trimmed();
            if (!currentText.isEmpty())
                currentText += QLatin1Char(';');
            fileEdit->setText(currentText + reference);
        }, parent);
}

// ========== 自动查找 QFormLayout 的重载 ==========

void addFilePickerButton(QLineEdit* fileEdit, const QString& filter,
                         std::function<QString()> assetsBasePathGetter,
                         bool restrictToAssets, QWidget* parent,
                         std::function<QString()> defaultDirGetter,
                         std::function<QString()> resourceBasePathGetter,
                         bool fileNameOnly,
                         std::function<QStringList()> resourceBasePathsGetter,
                         bool alternateRootsDirectFilesOnly)
{
    QWidget* parentWidget = fileEdit->parentWidget();
    if (!parentWidget) return;

    QFormLayout* formLayout = qobject_cast<QFormLayout*>(parentWidget->layout());
    if (!formLayout) return;

    addFilePickerButton(fileEdit, formLayout, filter, assetsBasePathGetter,
        restrictToAssets, parent, defaultDirGetter, resourceBasePathGetter,
        fileNameOnly, resourceBasePathsGetter, alternateRootsDirectFilesOnly);
}

// ========== 显式传入 QFormLayout 的重载 ==========

void addFilePickerButton(QLineEdit* fileEdit, QFormLayout* formLayout,
                         const QString& filter,
                         std::function<QString()> assetsBasePathGetter,
                         bool restrictToAssets, QWidget* parent,
                         std::function<QString()> defaultDirGetter,
                         std::function<QString()> resourceBasePathGetter,
                         bool fileNameOnly,
                         std::function<QStringList()> resourceBasePathsGetter,
                         bool alternateRootsDirectFilesOnly)
{
    if (!formLayout) return;

    int targetRow = findFormLayoutRow(formLayout, fileEdit);
    if (targetRow < 0) return;

    wrapFileEditWithButton(fileEdit, formLayout, targetRow,
        QCoreApplication::translate("FilePickerHelper", "..."), 28, QCoreApplication::translate("FilePickerHelper", "选择文件"),
        [parent, fileEdit, filter, assetsBasePathGetter, restrictToAssets,
         defaultDirGetter, resourceBasePathGetter, fileNameOnly, resourceBasePathsGetter,
         alternateRootsDirectFilesOnly]()
    {
        pickFileAndSetResult(fileEdit, parent, filter,
            QCoreApplication::translate("FilePickerHelper", "选择文件"), assetsBasePathGetter, restrictToAssets,
            defaultDirGetter, resourceBasePathGetter, fileNameOnly, resourceBasePathsGetter,
            alternateRootsDirectFilesOnly);
    },
        parent);
}

// ========== 追加文件选择按钮 ==========

void addAppendFilePickerButton(QLineEdit* fileEdit, const QString& filter,
                               std::function<QString()> assetsBasePathGetter,
                               QWidget* parent,
                               std::function<QString()> resourceBasePathGetter)
{
    QWidget* parentWidget = fileEdit->parentWidget();
    if (!parentWidget) return;

    QFormLayout* formLayout = qobject_cast<QFormLayout*>(parentWidget->layout());
    if (!formLayout) return;

    int targetRow = findFormLayoutRow(formLayout, fileEdit);
    if (targetRow < 0) return;

    wrapFileEditWithButton(fileEdit, formLayout, targetRow,
        QCoreApplication::translate("FilePickerHelper", "+..."), 36, QCoreApplication::translate("FilePickerHelper", "追加选择文件"),
        [parent, fileEdit, filter, assetsBasePathGetter, resourceBasePathGetter]()
    {
        QString assetsBasePath = assetsBasePathGetter();

        if (assetsBasePath.isEmpty() || !QDir(assetsBasePath).exists())
        {
            QMessageBox::warning(parent, QCoreApplication::translate("FilePickerHelper", "路径未配置"),
                QCoreApplication::translate("FilePickerHelper", "找不到资源目录。请在“游戏 → 选择资源目录”中选择资源根目录或游戏文件夹。"));
            return;
        }

        const QString configuredResourceBasePath = resourceBasePathGetter
            ? resourceBasePathGetter()
            : assetsBasePath;
        QString startDir = QDir(configuredResourceBasePath).exists()
            ? configuredResourceBasePath
            : assetsBasePath;

        QString filePath = QFileDialog::getOpenFileName(
            parent,
            QCoreApplication::translate("FilePickerHelper", "追加选择文件"),
            startDir, filter, nullptr,
            QFileDialog::DontResolveSymlinks);

        if (filePath.isEmpty()) return;

        const QString resourceBasePath = resourceBasePathGetter
            ? resourceBasePathGetter()
            : assetsBasePath;
        QString relativePath;
        if (!makeResourceReference(assetsBasePath, resourceBasePath, filePath, relativePath))
        {
            QMessageBox::warning(parent, QCoreApplication::translate("FilePickerHelper", "文件范围限制"),
                QCoreApplication::translate("FilePickerHelper",
                    "所选路径不是可读取的文件、不在该字段对应的逻辑资源目录内，或无法生成安全的相对资源路径。\n\n"
                    "字段资源目录: %1\n文件路径: %2")
                    .arg(resourceBasePath, filePath));
            return;
        }

        QString currentText = fileEdit->text().trimmed();
        if (!currentText.isEmpty())
        {
            // FlyInis 格式: file:distance;file:distance;...
            // 追加时只追加文件名，用户需要手动补充 :distance
            currentText += ";";
        }
        currentText += relativePath;
        fileEdit->setText(currentText);
    },
        parent);
}

} // namespace FilePickerHelper
