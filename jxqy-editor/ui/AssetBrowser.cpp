#include "AssetBrowser.h"
#include "ui_AssetBrowser.h"
#include "AssetDragDrop.h"
#include "FilePickerHelper.h"
#include "ResourceBrowserModel.h"
#include "../core/MenuPageContext.h"
#include "../core/EditorAssetPath.h"
#include "../core/GameProfile.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QAudioOutput>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QButtonGroup>
#include <QCheckBox>
#include <QFutureWatcher>
#include <QPromise>
#include <QSignalBlocker>
#include <QThreadPool>
#include <QToolButton>
#include <QStyle>
#include <QMediaPlayer>
#include <QMenu>
#include <QDesktopServices>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QSplitter>
#include <QTextCursor>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

namespace
{
QStringList globPatterns(const QStringList& suffixes)
{
    QStringList patterns;
    patterns.reserve(suffixes.size());
    for (const QString& suffix : suffixes)
        patterns.append(QStringLiteral("*.%1").arg(suffix));
    return patterns;
}

QString byteSizeText(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KiB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
}

QString timeText(qint64 milliseconds)
{
    const qint64 totalSeconds = (std::max<qint64>)(0, milliseconds) / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0)
    {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes)
        .arg(seconds, 2, 10, QLatin1Char('0'));
}
}

DarkFileSystemProxyModel::DarkFileSystemProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
}

void DarkFileSystemProxyModel::setAssetsBasePath(const QString& path)
{
    assetsBasePath = path.trimmed().isEmpty()
        ? QString() : EditorAssetPath::normalizedAbsolutePath(path);
}

QVariant DarkFileSystemProxyModel::data(const QModelIndex& index, int role) const
{
    if (role == Qt::ForegroundRole)
        return QApplication::palette().color(QPalette::Text);
    return QSortFilterProxyModel::data(index, role);
}

Qt::ItemFlags DarkFileSystemProxyModel::flags(const QModelIndex& index) const
{
    Qt::ItemFlags itemFlags = QSortFilterProxyModel::flags(index);
    const auto* source = sourceModel();
    const auto* fileSystem = qobject_cast<const QFileSystemModel*>(source);
    if (!source)
        return itemFlags & ~Qt::ItemIsDragEnabled & ~Qt::ItemIsDropEnabled;
    const QModelIndex sourceIndex = mapToSource(index);
    if (!index.isValid() || index.column() != 0 || !fileSystem ||
        fileSystem->isDir(sourceIndex))
    {
        itemFlags &= ~Qt::ItemIsDragEnabled;
    }
    else
    {
        itemFlags |= Qt::ItemIsDragEnabled;
    }
    itemFlags &= ~Qt::ItemIsDropEnabled;
    return itemFlags;
}

QStringList DarkFileSystemProxyModel::mimeTypes() const
{
    return {AssetDragDrop::mimeType()};
}

QMimeData* DarkFileSystemProxyModel::mimeData(
    const QModelIndexList& indexes) const
{
    const auto* fileSystem = qobject_cast<const QFileSystemModel*>(sourceModel());
    if (!fileSystem || assetsBasePath.isEmpty())
        return nullptr;

    QString selectedPath;
    for (const QModelIndex& index : indexes)
    {
        if (!index.isValid() || index.column() != 0)
            continue;
        const QModelIndex sourceIndex = mapToSource(index);
        if (fileSystem->isDir(sourceIndex))
            continue;
        const QString filePath = fileSystem->filePath(sourceIndex);
        if (!selectedPath.isEmpty() &&
            EditorAssetPath::logicalComparisonKey(selectedPath) !=
                EditorAssetPath::logicalComparisonKey(filePath))
        {
            return nullptr;
        }
        selectedPath = filePath;
    }
    QString relativePath;
    if (selectedPath.isEmpty() ||
        !EditorAssetPath::makeLogicalResourceRelativePath(
            assetsBasePath, selectedPath, relativePath))
    {
        return nullptr;
    }

    return AssetDragDrop::createMimeData(
        assetsBasePath, relativePath);
}

Qt::DropActions DarkFileSystemProxyModel::supportedDragActions() const
{
    return Qt::CopyAction;
}

bool DarkFileSystemProxyModel::filterAcceptsRow(
    int sourceRow, const QModelIndex& sourceParent) const
{
    const auto* source = sourceModel();
    if (!source)
        return false;
    const QModelIndex sourceIndex = source->index(sourceRow, 0, sourceParent);
    const auto* fileSystem = qobject_cast<const QFileSystemModel*>(source);

    if (fileSystem && EditorAssetPath::isInternalResourceName(fileSystem->fileName(sourceIndex)) &&
        EditorAssetPath::isLexicallyInside(assetsBasePath, fileSystem->filePath(sourceIndex)))
        return false;

    // QFileSystemModel loads subdirectories lazily. Keep directory navigation
    // available so recursive filtering can discover matching files after expand.
    if (fileSystem && fileSystem->isDir(sourceIndex))
        return true;
    return QSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent);
}

AssetBrowser::AssetBrowser(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::AssetBrowser)
{
    ui->setupUi(this);

    ui->filterCombo->setItemData(0, "");
    ui->filterCombo->setItemData(
        1, globPatterns(AssetPreviewLoader::imageSuffixes()).join(','));
    ui->filterCombo->setItemData(2, "*.ini");
    ui->filterCombo->setItemData(3, "*.txt,*.lua");
    ui->filterCombo->setItemData(4, "*.map,*.tmx");
    ui->filterCombo->setItemData(
        5, globPatterns(AssetPreviewLoader::audioSuffixes()).join(','));
    ui->filterCombo->setItemData(6, "*.avi,*.mp4,*.mkv");

    fileSystemModel = new QFileSystemModel(this);
    fileSystemModel->setFilter(
        QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
    fileSystemModel->setReadOnly(true);
    fileSystemModel->setResolveSymlinks(false);

    proxyModel = new DarkFileSystemProxyModel(this);
    proxyModel->setSourceModel(fileSystemModel);
    // Directories are accepted explicitly, including the ancestors of the root.
    // Recursive acceptance would make hidden metadata folders reappear for matching children.
    proxyModel->setRecursiveFilteringEnabled(false);
    proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);

    ui->treeView->setModel(proxyModel);
    ui->treeView->setDragEnabled(true);
    ui->treeView->setDragDropMode(QAbstractItemView::DragOnly);
    ui->treeView->setDefaultDropAction(Qt::CopyAction);
    ui->treeView->hideColumn(1);
    ui->treeView->hideColumn(2);
    ui->treeView->hideColumn(3);
    ui->treeView->header()->setStretchLastSection(true);

    setupPreviewUi();

    audioOutput = new QAudioOutput(this);
    audioOutput->setVolume(0.35f);
    mediaPlayer = new QMediaPlayer(this);
    mediaPlayer->setObjectName(QStringLiteral("assetAudioMediaPlayer"));
    mediaPlayer->setAudioOutput(audioOutput);

    connect(ui->searchEdit, &QLineEdit::textChanged,
        this, &AssetBrowser::onSearchTextChanged);
    connect(ui->filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &AssetBrowser::onFilterChanged);
    connect(ui->treeView, &QTreeView::clicked,
        this, &AssetBrowser::onFileClicked);
    connect(ui->treeView, &QTreeView::doubleClicked,
        this, &AssetBrowser::onFileDoubleClicked);
    connect(audioPlayPauseButton, &QPushButton::clicked,
        this, &AssetBrowser::onAudioPlayPause);
    connect(audioStopButton, &QPushButton::clicked,
        this, &AssetBrowser::onAudioStop);
    connect(audioPositionSlider, &QSlider::sliderMoved,
        this, [this](int position)
        {
            if (isCurrentAudioSource())
                mediaPlayer->setPosition(position);
        });
    connect(mediaPlayer, &QMediaPlayer::positionChanged,
        this, [this](qint64 position)
        {
            if (!isCurrentAudioSource())
                return;
            if (!audioPositionSlider->isSliderDown())
            {
                audioPositionSlider->setValue(static_cast<int>((std::min)(
                    position,
                    static_cast<qint64>((std::numeric_limits<int>::max)()))));
            }
            updateAudioTimeLabel();
        });
    connect(mediaPlayer, &QMediaPlayer::durationChanged,
        this, [this](qint64 duration)
        {
            if (!isCurrentAudioSource())
                return;
            audioPositionSlider->setRange(0, static_cast<int>((std::min)(
                duration,
                static_cast<qint64>((std::numeric_limits<int>::max)()))));
            updatePreviewSummary();
            updateAudioTimeLabel();
        });
    connect(mediaPlayer, &QMediaPlayer::mediaStatusChanged,
        this, [this](QMediaPlayer::MediaStatus)
        {
            if (!isCurrentAudioSource())
                return;
            updateAudioControls();
        });
    connect(mediaPlayer, &QMediaPlayer::playbackStateChanged,
        this, [this](QMediaPlayer::PlaybackState)
        {
            if (!isCurrentAudioSource())
                return;
            updateAudioControls();
        });
    connect(mediaPlayer, &QMediaPlayer::errorOccurred,
        this, [this](QMediaPlayer::Error, const QString& errorText)
        {
            if (!isCurrentAudioSource())
                return;
            previewStatusLabel->setText(
                tr("音频加载失败：%1").arg(errorText));
            audioPlayPauseButton->setEnabled(false);
        });

    clearPreview();
}

AssetBrowser::~AssetBrowser()
{
    if (listing) listing->cancel();
    stopAndClearAudio();
    proxyModel->setSourceModel(nullptr);
    delete ui;
}

void AssetBrowser::setupPreviewUi()
{
    ui->mainLayout->removeWidget(ui->treeView);
    browserSplitter = new QSplitter(Qt::Vertical, this);
    browserSplitter->setObjectName(QStringLiteral("assetBrowserSplitter"));
    browserSplitter->addWidget(ui->treeView);

    previewGroupBox = new QGroupBox(browserSplitter);
    previewGroupBox->setObjectName(QStringLiteral("assetPreviewGroupBox"));
    auto* previewLayout = new QVBoxLayout(previewGroupBox);
    previewLayout->setContentsMargins(6, 6, 6, 6);
    previewLayout->setSpacing(4);

    previewSummaryLabel = new QLabel(previewGroupBox);
    previewSummaryLabel->setObjectName(QStringLiteral("assetPreviewSummaryLabel"));
    previewSummaryLabel->setWordWrap(true);
    previewSummaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    previewLayout->addWidget(previewSummaryLabel);

    previewStatusLabel = new QLabel(previewGroupBox);
    previewStatusLabel->setObjectName(QStringLiteral("assetPreviewStatusLabel"));
    previewStatusLabel->setWordWrap(true);
    previewLayout->addWidget(previewStatusLabel);

    previewStack = new QStackedWidget(previewGroupBox);
    previewStack->setObjectName(QStringLiteral("assetPreviewStack"));

    emptyPreviewLabel = new QLabel(previewStack);
    emptyPreviewLabel->setObjectName(QStringLiteral("assetPreviewEmptyLabel"));
    emptyPreviewLabel->setAlignment(Qt::AlignCenter);
    emptyPreviewLabel->setWordWrap(true);
    previewStack->addWidget(emptyPreviewLabel);

    imageScrollArea = new QScrollArea(previewStack);
    imageScrollArea->setObjectName(QStringLiteral("assetImagePreviewScrollArea"));
    imageScrollArea->setWidgetResizable(true);
    imageScrollArea->setAlignment(Qt::AlignCenter);
    imagePreviewLabel = new QLabel(imageScrollArea);
    imagePreviewLabel->setObjectName(QStringLiteral("assetImagePreviewLabel"));
    imagePreviewLabel->setAlignment(Qt::AlignCenter);
    imagePreviewLabel->setMinimumSize(80, 80);
    imageScrollArea->setWidget(imagePreviewLabel);
    previewStack->addWidget(imageScrollArea);

    textPreviewEdit = new QPlainTextEdit(previewStack);
    textPreviewEdit->setObjectName(QStringLiteral("assetTextPreviewEdit"));
    textPreviewEdit->setReadOnly(true);
    textPreviewEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
    previewStack->addWidget(textPreviewEdit);

    auto* audioPage = new QWidget(previewStack);
    audioPage->setObjectName(QStringLiteral("assetAudioPreviewPage"));
    auto* audioLayout = new QVBoxLayout(audioPage);
    audioFileLabel = new QLabel(audioPage);
    audioFileLabel->setObjectName(QStringLiteral("assetAudioFileLabel"));
    audioFileLabel->setWordWrap(true);
    audioLayout->addWidget(audioFileLabel);
    audioTimeLabel = new QLabel(audioPage);
    audioTimeLabel->setObjectName(QStringLiteral("assetAudioTimeLabel"));
    audioLayout->addWidget(audioTimeLabel);
    audioPositionSlider = new QSlider(Qt::Horizontal, audioPage);
    audioPositionSlider->setObjectName(QStringLiteral("assetAudioPositionSlider"));
    audioLayout->addWidget(audioPositionSlider);
    auto* buttonLayout = new QHBoxLayout();
    audioPlayPauseButton = new QPushButton(audioPage);
    audioPlayPauseButton->setObjectName(QStringLiteral("assetAudioPlayPauseButton"));
    buttonLayout->addWidget(audioPlayPauseButton);
    audioStopButton = new QPushButton(audioPage);
    audioStopButton->setObjectName(QStringLiteral("assetAudioStopButton"));
    buttonLayout->addWidget(audioStopButton);
    buttonLayout->addStretch(1);
    audioLayout->addLayout(buttonLayout);
    audioLayout->addStretch(1);
    previewStack->addWidget(audioPage);

    previewLayout->addWidget(previewStack, 1);
    browserSplitter->addWidget(previewGroupBox);
    browserSplitter->setStretchFactor(0, 3);
    browserSplitter->setStretchFactor(1, 2);
    browserSplitter->setSizes({360, 260});
    ui->mainLayout->addWidget(browserSplitter, 1);
    updatePreviewTranslations();
}

void AssetBrowser::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        const int filterIndex = ui->filterCombo->currentIndex();
        ui->retranslateUi(this);
        ui->filterCombo->setCurrentIndex(filterIndex);
        updatePathLabel();
        if (resourceModel)
        {
            updateResourceControls();
            resourceResults->viewport()->update();
            if (filePane->currentWidget() == resourceResults)
            {
                if (const auto* entry = resourceModel->entry(resourceResults->currentIndex()))
                    showResourceDetails(*entry);
            }
            else if (filePane->currentWidget() == resourceStatus && listingError.isEmpty())
                resourceStatus->setText(listing ? tr("正在查找资源…") : tr("没有匹配的文件"));
        }
        updatePreviewTranslations();
    }
    QWidget::changeEvent(event);
}

void AssetBrowser::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateImagePreview();
}

void AssetBrowser::updatePreviewTranslations()
{
    previewGroupBox->setTitle(tr("单文件预览"));
    emptyPreviewLabel->setText(tr("请选择图片、音频或文本文件。"));
    audioStopButton->setText(tr("停止"));
    updatePreviewSummary();
    if (lastPreviewFailure.error != AssetPreviewError::None)
        previewStatusLabel->setText(previewFailureText(lastPreviewFailure));
    else if (currentPreview.kind == AssetPreviewKind::None)
        previewStatusLabel->setText(tr("尚未选择可预览文件。"));
    else if (currentPreview.kind == AssetPreviewKind::Audio)
        updateAudioControls();
    else
        previewStatusLabel->setText(tr("预览已就绪。"));
}

void AssetBrowser::updatePathLabel()
{
    if (assetsBasePath.isEmpty() || !QDir(assetsBasePath).exists())
    {
        ui->pathLabel->setText(tr("资源目录: 未设置"));
    }
    else
    {
        GameProfile profile;
        profile.loadFromFile(ResourcePackScanner::manifestPath(assetsBasePath));
        ui->pathLabel->setText(profile.name.isEmpty() ? QFileInfo(assetsBasePath).fileName() : profile.name);
    }
    ui->pathLabel->setToolTip(assetsBasePath);
}

void AssetBrowser::setAssetsBasePath(const QString& path)
{
    clearPreview();
    if (resourceModel)
    {
        const QSignalBlocker blockText(ui->searchEdit);
        const QSignalBlocker blockType(ui->filterCombo);
        if (assetsBasePath != path)
        {
            ui->searchEdit->clear();
            ui->filterCombo->setCurrentIndex(0);
            const QSignalBlocker blockOverrides(overridesOnly);
            const QSignalBlocker blockDependencies(includeDependencies);
            overridesOnly->setChecked(false);
            includeDependencies->setChecked(true);
            includeDependencies->setEnabled(true);
            resourceResults->collapseAll();
            expandedCategories.clear();
        }
        invalidateResourceList();
    }
    assetsBasePath = path;
    proxyModel->setAssetsBasePath(path);
    updatePathLabel();

    if (path.isEmpty() || !QDir(path).exists())
    {
        if (resourceModel) updateResourceView();
        fileSystemModel->setRootPath("");
        ui->treeView->setRootIndex(
            proxyModel->mapFromSource(fileSystemModel->index("")));
        return;
    }

    fileSystemModel->setRootPath(path);
    ui->treeView->setRootIndex(
        proxyModel->mapFromSource(fileSystemModel->index(path)));
    onFilterChanged(ui->filterCombo->currentIndex());
}

QString AssetBrowser::getAssetsBasePath() const
{
    return assetsBasePath;
}

void AssetBrowser::enableProjectResourceSearch()
{
    if (resourceModel) return;
    ui->pathLabel->setTextFormat(Qt::PlainText);
    ui->pathLabel->setStyleSheet({});
    ui->pathLabel->setMargin(4);
    auto titleFont = ui->pathLabel->font();
    titleFont.setBold(true);
    ui->pathLabel->setFont(titleFont);
    ui->filterLayout->removeWidget(ui->searchEdit);
    ui->mainLayout->insertWidget(1, ui->searchEdit);
    ui->searchEdit->setClearButtonEnabled(true);
    ui->filterCombo->setMinimumWidth(92);
    ui->filterCombo->setMaximumWidth(150);
    ui->filterCombo->setItemData(3, "*.txt,*.lua,*.script");
    ui->filterCombo->addItem(tr("人物与物体"), "*.npc,*.obj,*_npc.ini,*_obj.ini");
    ui->filterCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    includeDependencies = new QCheckBox(this);
    includeDependencies->setObjectName("includeDependencies");
    includeDependencies->setChecked(true);
    ui->filterLayout->addWidget(includeDependencies);
    localScope = new QLabel(this);
    ui->filterLayout->addWidget(localScope);
    ui->filterLayout->addStretch();

    auto* modes = new QHBoxLayout;
    auto* buttons = new QButtonGroup(this);
    categoriesButton = new QToolButton(this);
    categoriesButton->setObjectName("resourceCategoriesButton");
    directoryButton = new QToolButton(this);
    directoryButton->setObjectName("resourceDirectoryButton");
    for (auto* button : {categoriesButton, directoryButton})
    {
        button->setCheckable(true);
        button->setStyleSheet("QToolButton:checked { background: palette(highlight); color: palette(highlighted-text);"
                              "border: 1px solid palette(highlight); border-radius: 2px; font-weight: bold; }");
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        buttons->addButton(button);
        modes->addWidget(button);
    }
    categoriesButton->setChecked(true);
    overridesOnly = new QToolButton(this);
    overridesOnly->setObjectName("localOverridesOnly");
    overridesOnly->setCheckable(true);
    modes->addWidget(overridesOnly);
    refreshButton = new QToolButton(this);
    refreshButton->setObjectName("refreshResourcesButton");
    refreshButton->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    modes->addWidget(refreshButton);
    ui->mainLayout->insertLayout(3, modes);
    portraitsButton = new QPushButton(this);
    portraitsButton->setObjectName("projectDialoguePortraitButton");
    ui->mainLayout->insertWidget(4, portraitsButton);

    filePane = new QStackedWidget;
    auto* tree = browserSplitter->replaceWidget(0, filePane);
    filePane->addWidget(tree);
    resourceResults = new QTreeView(filePane);
    resourceResults->setObjectName("inlineResourceSearchResults");
    resourceModel = new ResourceBrowserModel(resourceResults);
    resourceResults->setModel(resourceModel);
    resourceResults->setUniformRowHeights(true);
    resourceResults->setStyleSheet("QTreeView::item { padding-top: 3px; padding-bottom: 3px; }");
    resourceResults->setHeaderHidden(true);
    resourceResults->setIndentation(14);
    resourceResults->setTextElideMode(Qt::ElideLeft);
    resourceResults->setSelectionBehavior(QAbstractItemView::SelectRows);
    resourceResults->setDragDropMode(QAbstractItemView::DragOnly);
    resourceResults->setDefaultDropAction(Qt::CopyAction);
    resourceResults->header()->setStretchLastSection(false);
    resourceResults->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    resourceResults->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    resourceResults->setColumnWidth(1, fontMetrics().height() * 4);
    resourceResults->setExpandsOnDoubleClick(false);
    filePane->addWidget(resourceResults);
    resourceStatus = new QLabel(filePane);
    resourceStatus->setObjectName("resourceSearchStatus");
    resourceStatus->setAlignment(Qt::AlignCenter);
    resourceStatus->setWordWrap(true);
    resourceStatus->setTextFormat(Qt::PlainText);
    filePane->addWidget(resourceStatus);
    resourceDetails = new QLabel(this);
    resourceDetails->setObjectName("resourceDetails");
    resourceDetails->setTextFormat(Qt::PlainText);
    resourceDetails->setMargin(4);
    resourceDetails->setBackgroundRole(QPalette::AlternateBase);
    resourceDetails->setAutoFillBackground(true);
    resourceDetails->setWordWrap(true);
    resourceDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    resourceDetails->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ui->mainLayout->addWidget(resourceDetails);

    connect(categoriesButton, &QToolButton::toggled, this, [this]()
    {
        updateResourceControls();
        invalidateResourceList();
        updateResourceView();
    });
    connect(includeDependencies, &QCheckBox::toggled, this, [this]()
    {
        invalidateResourceList();
        updateResourceView();
    });
    connect(overridesOnly, &QToolButton::toggled, this, [this](bool checked)
    {
        includeDependencies->setEnabled(!checked);
        invalidateResourceList();
        updateResourceView();
    });
    resourceResults->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(resourceResults, &QTreeView::customContextMenuRequested, this, [this](const QPoint& pos)
    {
        const auto index = resourceResults->indexAt(pos);
        resourceResults->setCurrentIndex(index);
        if (const auto* file = resourceModel->entry(index))
            showResourceMenu(*file, resourceResults->viewport()->mapToGlobal(pos));
    });
    ui->treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeView, &QTreeView::customContextMenuRequested, this, [this](const QPoint& pos)
    {
        const auto index = proxyModel->mapToSource(ui->treeView->indexAt(pos));
        if (!index.isValid() || fileSystemModel->isDir(index)) return;
        const auto file = fileSystemModel->filePath(index);
        const auto relative = QDir(assetsBasePath).relativeFilePath(file);
        showResourceMenu({relative, file, assetsBasePath, MenuPageContext::resolve(assetsBasePath).inheritedSource(relative)},
            ui->treeView->viewport()->mapToGlobal(pos));
    });
    connect(refreshButton, &QToolButton::clicked, this, [this]()
    {
        invalidateResourceList();
        updateResourceView();
    });
    connect(resourceResults, &QTreeView::expanded, this, [this](const QModelIndex& index)
    {
        expandedCategories.insert(index.row());
        requestResourceList();
        updatePortraitButton();
    });
    connect(resourceResults, &QTreeView::collapsed, this, [this](const QModelIndex& index)
    {
        expandedCategories.remove(index.row());
        updatePortraitButton();
    });
    connect(resourceResults, &QTreeView::clicked, this, [this](const QModelIndex& index)
    {
        if (resourceModel->isGrouped() && !index.parent().isValid())
        {
            const auto group = index.siblingAtColumn(0);
            resourceResults->setExpanded(group, !resourceResults->isExpanded(group));
        }
    });
    connect(resourceResults->selectionModel(), &QItemSelectionModel::currentChanged, this,
        [this](const QModelIndex& index)
        {
            const auto* entry = resourceModel->entry(index);
            if (!entry)
            {
                resourceDetails->hide();
                clearPreview();
                return;
            }
            showResourceDetails(*entry);
            if (previewGroupBox->isChecked()) previewFile(entry->rootPath, entry->resourcePath);
        });
    connect(resourceResults, &QTreeView::activated, this, [this](const QModelIndex& index)
    {
        if (const auto* file = resourceModel->entry(index))
        {
            const QString path = file->sourcePath;
            emit resolvedFileOpenRequested(path);
        }
    });
    previewGroupBox->setCheckable(true);
    connect(previewGroupBox, &QGroupBox::toggled, this, [this](bool expanded)
    {
        previewSummaryLabel->setVisible(expanded);
        previewStatusLabel->setVisible(expanded);
        previewStack->setVisible(expanded);
        previewGroupBox->setMaximumHeight(expanded ? QWIDGETSIZE_MAX : previewGroupBox->fontMetrics().height() + 14);
        if (expanded) showCurrentPreview();
        else clearPreview();
        if (filePane->currentWidget() == resourceResults)
        {
            if (const auto* file = resourceModel->entry(resourceResults->currentIndex()))
                showResourceDetails(*file);
        }
    });
    previewGroupBox->setChecked(false);
    connect(portraitsButton, &QPushButton::clicked, this, [this]()
    {
        const QString path = FilePickerHelper::chooseResourceFile(this, assetsBasePath,
            {"asf/portrait", "mpc/portrait"}, globPatterns(AssetPreviewLoader::imageSuffixes()), {}, nullptr,
            categoriesButton->isChecked() && includeDependencies->isChecked());
        if (!path.isEmpty()) emit resolvedFileOpenRequested(path);
    });
    updateResourceControls();
    updateResourceView();
}

void AssetBrowser::updateResourceControls()
{
    ui->searchEdit->setPlaceholderText(tr("搜索文件名或路径…"));
    const QStringList labels{tr("全部类型"), tr("图片"), tr("INI 文件"), tr("脚本与文本"), tr("地图"), tr("音频"), tr("视频"), tr("人物与物体")};
    for (int i = 0; i < labels.size(); ++i)
        ui->filterCombo->setItemText(i, labels[i]);
    categoriesButton->setText(tr("按分类"));
    directoryButton->setText(tr("按目录"));
    directoryButton->setToolTip(tr("浏览当前游戏的实际文件夹"));
    refreshButton->setToolTip(tr("刷新资源列表"));
    portraitsButton->setText(tr("浏览对白头像…"));
    includeDependencies->setVisible(categoriesButton->isChecked());
    includeDependencies->setText(tr("包含依赖资源"));
    overridesOnly->setVisible(categoriesButton->isChecked());
    overridesOnly->setText(tr("仅看本地覆盖"));
    localScope->setVisible(!categoriesButton->isChecked());
    localScope->setText(tr("仅当前游戏"));
}

void AssetBrowser::updatePortraitButton()
{
    portraitsButton->setVisible(ui->filterCombo->currentIndex() == 1 ||
        (filePane->currentWidget() == resourceResults && resourceModel->isGrouped() &&
            resourceResults->isExpanded(resourceModel->index(ResourceBrowserModel::Images, 0))));
}

void AssetBrowser::showCurrentPreview()
{
    if (filePane->currentWidget() == resourceResults)
    {
        if (const auto* file = resourceModel->entry(resourceResults->currentIndex()))
            previewFile(file->rootPath, file->resourcePath);
    }
    else if (filePane->currentWidget() == ui->treeView)
    {
        const auto index = proxyModel->mapToSource(ui->treeView->currentIndex());
        if (index.isValid() && !fileSystemModel->isDir(index))
            previewRelativePath(getRelativePath(fileSystemModel->filePath(index)));
    }
}

void AssetBrowser::setFilterSuffix(const QString& suffix)
{
    currentSuffixes = suffix.split(',', Qt::SkipEmptyParts);
    applyFilter();
}

void AssetBrowser::setFilterSuffixes(const QStringList& suffixes)
{
    currentSuffixes = suffixes;
    applyFilter();
}

void AssetBrowser::onSearchTextChanged(const QString& text)
{
    if (resourceModel)
    {
        pendingSelection.clear();
        updateResourceView();
    }
    else proxyModel->setFilterFixedString(text);
}

void AssetBrowser::invalidateResourceList()
{
    if (listing)
    {
        listing->cancel();
        listing->deleteLater();
        listing = nullptr;
    }
    listingError.clear();
    pendingSelection.clear();
    resourceModel->clear();
}

void AssetBrowser::requestResourceList()
{
    if (listing || resourceModel->isLoaded() || !listingError.isEmpty() || assetsBasePath.isEmpty()) return;
    auto context = MenuPageContext::resolve(assetsBasePath);
    if (!context.recoveryErrors.isEmpty())
    {
        listingError = context.recoveryErrors.join('\n');
        resourceStatus->setText(listingError);
        filePane->setCurrentWidget(resourceStatus);
        return;
    }
    dependencyUiFirst = !context.readRoots.isEmpty() &&
        EditorAssetPath::logicalComparisonKey(context.readRoots.first()) != EditorAssetPath::logicalComparisonKey(assetsBasePath);
    const auto fullContext = context;
    if (!categoriesButton->isChecked() || !includeDependencies->isChecked() || overridesOnly->isChecked())
        context.readRoots = context.contentRoots = {context.activeRoot};

    // Resolve the game on the GUI thread. Only file enumeration uses the worker.
    auto* watcher = new QFutureWatcher<QList<ContentFileEntry>>(this);
    listing = watcher;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]()
    {
        watcher->deleteLater();
        if (listing != watcher || watcher->isCanceled()) return;
        listing = nullptr;
        resourceModel->setFiles(watcher->result(), assetsBasePath);
        updateResourceView();
    });
    auto promise = std::make_shared<QPromise<QList<ContentFileEntry>>>();
    promise->start();
    watcher->setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, context, fullContext]()
    {
        const auto cancelled = [&]() { return promise->isCanceled(); };
        auto files = ContentAuthoring::files(context, {}, {}, nullptr, cancelled);
        for (auto& file : files)
        {
            if (cancelled()) break;
            if (EditorAssetPath::isLexicallyInside(context.activeRoot, file.sourcePath))
                file.fallbackPath = fullContext.inheritedSource(file.resourcePath);
        }
        if (!cancelled()) promise->addResult(std::move(files));
        promise->finish();
    });
}

void AssetBrowser::updateResourceView()
{
    clearPreview();
    resourceDetails->hide();
    const QString query = ui->searchEdit->text().trimmed().replace('\\', '/');
    if (!categoriesButton->isChecked() && query.isEmpty())
    {
        filePane->setCurrentWidget(ui->treeView);
        updatePortraitButton();
        return;
    }

    resourceModel->filter(query, currentSuffixes, categoriesButton->isChecked() && overridesOnly->isChecked());
    resourceResults->setRootIsDecorated(resourceModel->isGrouped());
    if (!resourceModel->isGrouped() || !pendingSelection.isEmpty() || !expandedCategories.isEmpty())
        requestResourceList();

    if (!listingError.isEmpty() || resourceModel->rowCount() == 0)
    {
        resourceStatus->setText(!listingError.isEmpty() ? listingError :
            listing ? tr("正在查找资源…") : tr("没有匹配的文件"));
        filePane->setCurrentWidget(resourceStatus);
    }
    else
    {
        filePane->setCurrentWidget(resourceResults);
        if (resourceModel->isGrouped())
        {
            const QSignalBlocker blockExpansion(resourceResults);
            for (int row : std::as_const(expandedCategories))
                resourceResults->expand(resourceModel->index(row, 0));
        }
        if (resourceModel->isLoaded() && !pendingSelection.isEmpty())
        {
            const auto selected = resourceModel->findFile(pendingSelection);
            pendingSelection.clear();
            if (selected.isValid())
            {
                if (selected.parent().isValid()) resourceResults->expand(selected.parent());
                resourceResults->setCurrentIndex(selected);
                resourceResults->scrollTo(selected);
            }
        }
    }
    updatePortraitButton();
}

void AssetBrowser::showResourceMenu(const ContentFileEntry& file, const QPoint& position)
{
    const QString relative = file.resourcePath;
    const QString source = file.sourcePath;
    const QString local = QDir(assetsBasePath).filePath(relative);
    const bool dependency = !EditorAssetPath::isLexicallyInside(assetsBasePath, source);
    const auto first = relative.section('/', 0, 0).toLower();
    QMenu menu(this);
    menu.setObjectName("resourceFileMenu");
    auto* open = menu.addAction(tr("打开"));
    auto* locate = menu.addAction(tr("在文件夹中显示"));
    if (first != "game_profile.ini" && first != "save" && !first.startsWith('.'))
    {
        menu.addSeparator();
        const bool hidden = MenuPageContext::isUiResource(relative) &&
            !EditorAssetPath::isLexicallyInside(assetsBasePath, MenuPageContext::resolve(assetsBasePath).readable(relative)) &&
            (dependency ? dependencyUiFirst : !file.fallbackPath.isEmpty());
        if (hidden)
            menu.addAction(tr("界面依赖优先，打开游戏设置…"))->setData("settings");
        if (!hidden && dependency && !QFileInfo::exists(local))
            menu.addAction(tr("创建本地副本"))->setData("copy");
        else if (!dependency && !file.fallbackPath.isEmpty())
            menu.addAction(tr("恢复使用依赖资源…"))->setData("restore");
        else if (!dependency)
        {
            menu.addAction(tr("重命名文件…"))->setData("rename");
            menu.addAction(tr("删除本地文件…"))->setData("delete");
        }
    }
    auto* selected = menu.exec(position);
    if (!selected) return;
    if (selected == open) emit resolvedFileOpenRequested(source);
    else if (selected == locate) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(source).absolutePath()));
    else emit resourceActionRequested(selected->data().toString(), source, relative);
}

void AssetBrowser::showResourceDetails(const ContentFileEntry& file)
{
    const auto source = resourceModel->sourceName(file.rootPath);
    const auto target = ui->pathLabel->text();
    const auto suffix = QFileInfo(file.resourcePath).suffix().toLower();
    QStringList lines{file.resourcePath, resourceModel->stateName(file) + "  " + tr("来源：%1").arg(source)};
    static const QStringList editableImages{"mpc", "asf", "shd", "img", "imp", "pic", "png"};
    if (AssetPreviewLoader::audioSuffixes().contains(suffix) ||
        (AssetPreviewLoader::imageSuffixes().contains(suffix) && !editableImages.contains(suffix)))
        lines.append(tr("仅预览"));
    else if (dependencyUiFirst && MenuPageContext::isUiResource(file.resourcePath))
        lines.append(tr("界面依赖优先，本地副本可能不生效"));
    else if (editableImages.contains(suffix))
        lines.append(tr("图片保存到：%1（IMG）").arg(target));
    else if (suffix == "lua" || suffix == "txt" || suffix == "ini" || suffix == "map" || suffix == "tmx" ||
        suffix == "npc" || suffix == "obj")
        lines.append(tr("修改将保存到：%1").arg(target));
    else if (AssetPreviewLoader::textSuffixes().contains(suffix))
        lines.append(tr("仅预览"));
    if (previewGroupBox->isChecked()) lines.removeFirst();
    resourceDetails->setText(lines.join('\n'));
    resourceDetails->setToolTip(QDir::toNativeSeparators(file.sourcePath));
    resourceDetails->show();
}

void AssetBrowser::onFilterChanged(int index)
{
    const QString filterData = ui->filterCombo->itemData(index).toString();
    currentSuffixes = filterData.split(',', Qt::SkipEmptyParts);
    applyFilter();
}

void AssetBrowser::onFileClicked(const QModelIndex& index)
{
    const QModelIndex sourceIndex = proxyModel->mapToSource(index);
    if (fileSystemModel->isDir(sourceIndex))
    {
        clearPreview();
        return;
    }

    const QString relativePath = getRelativePath(
        sourceIndex.data(QFileSystemModel::FilePathRole).toString());
    if (relativePath.isEmpty())
        return;
    if (!resourceModel || previewGroupBox->isChecked()) previewRelativePath(relativePath);
    emit fileSelected(relativePath);
}

void AssetBrowser::onFileDoubleClicked(const QModelIndex& index)
{
    const QModelIndex sourceIndex = proxyModel->mapToSource(index);
    if (fileSystemModel->isDir(sourceIndex))
        return;
    const QString relativePath = getRelativePath(
        sourceIndex.data(QFileSystemModel::FilePathRole).toString());
    if (!relativePath.isEmpty())
        emit fileDoubleClicked(relativePath);
}

QString AssetBrowser::getRelativePath(const QString& fullPath) const
{
    if (assetsBasePath.isEmpty())
        return fullPath;
    QString relative;
    if (!EditorAssetPath::makeLogicalResourceRelativePath(
            assetsBasePath, fullPath, relative))
    {
        return {};
    }
    relative.replace('/', '\\');
    return relative;
}

void AssetBrowser::applyFilter()
{
    fileSystemModel->setNameFilters(currentSuffixes);
    fileSystemModel->setNameFilterDisables(false);
    if (resourceModel)
    {
        pendingSelection.clear();
        updateResourceView();
    }
}

void AssetBrowser::revealRelativePath(const QString& relativePath)
{
    if (resourceModel)
    {
        invalidateResourceList();
        const QString target = QDir::fromNativeSeparators(relativePath);
        const QString query = ui->searchEdit->text().trimmed().replace('\\', '/');
        if (!target.contains(query, Qt::CaseInsensitive))
            ui->searchEdit->clear();
        if (!currentSuffixes.isEmpty() && !QDir::match(currentSuffixes, QFileInfo(target).fileName()))
            ui->filterCombo->setCurrentIndex(0);
        if (categoriesButton->isChecked() || !ui->searchEdit->text().trimmed().isEmpty())
        {
            pendingSelection = target;
            updateResourceView();
            return;
        }
    }
    const QString path = QDir(assetsBasePath).filePath(QDir::fromNativeSeparators(relativePath));
    if (!EditorAssetPath::isLexicallyInside(assetsBasePath, path))
        return;
    const QModelIndex source = fileSystemModel->index(path);
    QModelIndex index = proxyModel->mapFromSource(source);
    if (!index.isValid() && !ui->searchEdit->text().isEmpty())
    {
        ui->searchEdit->clear();
        index = proxyModel->mapFromSource(source);
    }
    if (index.isValid())
    {
        for (QModelIndex parent = index.parent(); parent.isValid() && parent != ui->treeView->rootIndex(); parent = parent.parent())
            ui->treeView->expand(parent);
        ui->treeView->setCurrentIndex(index);
        ui->treeView->scrollTo(index);
    }
    if (!resourceModel || previewGroupBox->isChecked()) previewRelativePath(relativePath);
}

bool AssetBrowser::previewRelativePath(const QString& relativePath)
{
    return previewFile(assetsBasePath, relativePath);
}

bool AssetBrowser::previewFile(const QString& root, const QString& relativePath)
{
    stopAndClearAudio();
    currentPreview = {};
    lastPreviewFailure = {};
    previewStack->setCurrentIndex(0);
    previewSummaryLabel->clear();
    imagePreviewLabel->clear();
    textPreviewEdit->clear();

    AssetPreviewData preview;
    AssetPreviewFailure failure;
    if (!AssetPreviewLoader::load(
            root, relativePath, &preview, &failure))
    {
        lastPreviewFailure = failure;
        previewStatusLabel->setText(previewFailureText(failure));
        return false;
    }

    displayPreview(std::move(preview));
    return true;
}

void AssetBrowser::clearPreview()
{
    stopAndClearAudio();
    currentPreview = {};
    lastPreviewFailure = {};
    previewSummaryLabel->clear();
    previewStatusLabel->setText(tr("尚未选择可预览文件。"));
    previewStack->setCurrentIndex(0);
    imagePreviewLabel->clear();
    textPreviewEdit->clear();
    audioFileLabel->clear();
}

void AssetBrowser::displayPreview(AssetPreviewData preview)
{
    currentPreview = std::move(preview);
    lastPreviewFailure = {};
    updatePreviewSummary();
    switch (currentPreview.kind)
    {
    case AssetPreviewKind::Image:
        previewStack->setCurrentWidget(imageScrollArea);
        previewStatusLabel->setText(tr("预览已就绪。"));
        updateImagePreview();
        break;
    case AssetPreviewKind::Text:
        previewStack->setCurrentWidget(textPreviewEdit);
        textPreviewEdit->setPlainText(currentPreview.text);
        textPreviewEdit->moveCursor(QTextCursor::Start);
        previewStatusLabel->setText(tr("预览已就绪。"));
        break;
    case AssetPreviewKind::Audio:
        previewStack->setCurrentIndex(3);
        audioFileLabel->setText(currentPreview.relativePath);
        previewStatusLabel->setText(tr("正在加载音频…"));
        mediaPlayer->setSource(QUrl::fromLocalFile(currentPreview.absolutePath));
        updateAudioControls();
        break;
    case AssetPreviewKind::None:
        previewStack->setCurrentIndex(0);
        break;
    }
}

QString AssetBrowser::previewFailureText(
    const AssetPreviewFailure& failure) const
{
    switch (failure.error)
    {
    case AssetPreviewError::InvalidRoot:
        return tr("无法预览：资源目录无效。");
    case AssetPreviewError::InvalidPath:
        return tr("无法预览：文件路径不在当前资源目录内。");
    case AssetPreviewError::MissingFile:
        return tr("无法预览：文件不存在。");
    case AssetPreviewError::NotRegularFile:
        return tr("无法预览：所选对象不是普通文件。");
    case AssetPreviewError::FileNotReadable:
        return tr("无法预览：文件不可读。");
    case AssetPreviewError::UnsupportedType:
        return tr("无法预览：暂不支持该文件类型。");
    case AssetPreviewError::ImageDecodeFailed:
        return tr("无法预览：图片解码失败。");
    case AssetPreviewError::TextReadFailed:
        return tr("无法预览：文本读取失败。");
    case AssetPreviewError::BinaryText:
        return tr("无法预览：文件包含二进制数据。");
    case AssetPreviewError::TextEncodingFailed:
        return tr("无法预览：文本不是有效的 UTF-8 或 GBK。");
    case AssetPreviewError::None:
        break;
    }
    return tr("无法预览文件。");
}

void AssetBrowser::updatePreviewSummary()
{
    if (currentPreview.kind == AssetPreviewKind::None)
    {
        previewSummaryLabel->clear();
        return;
    }

    QString typeText;
    QString detailText;
    switch (currentPreview.kind)
    {
    case AssetPreviewKind::Image:
        typeText = tr("图片");
        detailText = tr("尺寸 %1×%2；帧 %3；方向 %4；间隔 %5 ms；偏移 (%6, %7)")
            .arg(currentPreview.imageWidth)
            .arg(currentPreview.imageHeight)
            .arg(currentPreview.frameCount)
            .arg(currentPreview.directions)
            .arg(currentPreview.intervalMilliseconds)
            .arg(currentPreview.xOffset)
            .arg(currentPreview.yOffset);
        break;
    case AssetPreviewKind::Audio:
        typeText = tr("音频");
        detailText = mediaPlayer && mediaPlayer->duration() > 0
            ? tr("时长 %1").arg(timeText(mediaPlayer->duration()))
            : tr("等待媒体元数据");
        break;
    case AssetPreviewKind::Text:
        typeText = tr("文本");
        detailText = currentPreview.textTruncated
            ? tr("编码 %1；只显示前 256 KiB").arg(currentPreview.textEncoding)
            : tr("编码 %1；完整显示").arg(currentPreview.textEncoding);
        break;
    case AssetPreviewKind::None:
        break;
    }

    previewSummaryLabel->setText(
        tr("路径：%1\n类型：%2 / %3\n大小：%4（%5 字节）\n详情：%6")
            .arg(currentPreview.relativePath)
            .arg(typeText)
            .arg(currentPreview.formatName)
            .arg(byteSizeText(currentPreview.fileSize))
            .arg(currentPreview.fileSize)
            .arg(detailText));
}

void AssetBrowser::updateImagePreview()
{
    if (!imageScrollArea ||
        currentPreview.kind != AssetPreviewKind::Image ||
        currentPreview.image.isNull())
    {
        return;
    }
    const QSize available = imageScrollArea->viewport()->size() - QSize(12, 12);
    if (available.width() <= 0 || available.height() <= 0)
        return;
    imagePreviewLabel->setPixmap(QPixmap::fromImage(
        currentPreview.image.scaled(
            available, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

void AssetBrowser::stopAndClearAudio()
{
    if (!mediaPlayer)
        return;
    mediaPlayer->stop();
    mediaPlayer->setSource(QUrl());
    if (audioPositionSlider)
    {
        audioPositionSlider->setRange(0, 0);
        audioPositionSlider->setValue(0);
        audioPositionSlider->setEnabled(false);
    }
    if (audioPlayPauseButton)
        audioPlayPauseButton->setEnabled(false);
    if (audioStopButton)
        audioStopButton->setEnabled(false);
    if (audioTimeLabel)
        audioTimeLabel->setText(QStringLiteral("0:00 / 0:00"));
}

bool AssetBrowser::isCurrentAudioSource() const
{
    return mediaPlayer &&
        currentPreview.kind == AssetPreviewKind::Audio &&
        mediaPlayer->source() == QUrl::fromLocalFile(currentPreview.absolutePath);
}

void AssetBrowser::updateAudioControls()
{
    if (!isCurrentAudioSource())
        return;

    const QMediaPlayer::MediaStatus status = mediaPlayer->mediaStatus();
    const bool ready = status == QMediaPlayer::LoadedMedia ||
        status == QMediaPlayer::BufferedMedia ||
        status == QMediaPlayer::BufferingMedia ||
        status == QMediaPlayer::EndOfMedia;
    audioPlayPauseButton->setEnabled(ready);
    audioStopButton->setEnabled(ready);
    audioPositionSlider->setEnabled(ready && mediaPlayer->duration() > 0);
    audioPlayPauseButton->setText(
        mediaPlayer->playbackState() == QMediaPlayer::PlayingState
            ? tr("暂停") : tr("播放"));

    if (mediaPlayer->error() != QMediaPlayer::NoError)
    {
        previewStatusLabel->setText(
            tr("音频加载失败：%1").arg(mediaPlayer->errorString()));
    }
    else if (mediaPlayer->playbackState() == QMediaPlayer::PlayingState)
    {
        previewStatusLabel->setText(tr("正在播放音频。"));
    }
    else if (mediaPlayer->playbackState() == QMediaPlayer::PausedState)
    {
        previewStatusLabel->setText(tr("音频已暂停。"));
    }
    else if (ready)
    {
        previewStatusLabel->setText(tr("音频已就绪。"));
    }
    else
    {
        previewStatusLabel->setText(tr("正在加载音频…"));
    }
    updateAudioTimeLabel();
}

void AssetBrowser::updateAudioTimeLabel()
{
    if (!audioTimeLabel || !mediaPlayer)
        return;
    audioTimeLabel->setText(QStringLiteral("%1 / %2")
        .arg(timeText(mediaPlayer->position()))
        .arg(timeText(mediaPlayer->duration())));
}

void AssetBrowser::onAudioPlayPause()
{
    if (!isCurrentAudioSource())
        return;
    if (mediaPlayer->playbackState() == QMediaPlayer::PlayingState)
        mediaPlayer->pause();
    else
    {
        if (mediaPlayer->mediaStatus() == QMediaPlayer::EndOfMedia)
            mediaPlayer->setPosition(0);
        mediaPlayer->play();
    }
}

void AssetBrowser::onAudioStop()
{
    if (!isCurrentAudioSource())
        return;
    mediaPlayer->stop();
    mediaPlayer->setPosition(0);
    updateAudioControls();
}
