#include <QProgressBar>
#include <QTabBar>
#include <QSettings>
#include "deviceviewer.h"

#include "commanderitemdelegate.h"
#include "fatxfiledialog.h"
#include "fatxformatdialog.h"
#include "flashdriveconfigdatadialog.h"
#include "partitiondialog.h"
#include "qthelpers.h"
#include "securitysectordialog.h"
#include "singleprogressdialog.h"
#include "transferqueuedialog.h"
#include "windowselevation.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{
// Queueing a copy never authorizes the drag source to remove its files.
bool acceptCopy(QDropEvent *event)
{
    if (!event->possibleActions().testFlag(Qt::CopyAction))
    {
        event->ignore();
        return false;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    return true;
}

QString cleanFatxPath(QString path)
{
    path.replace('/', '\\');
    if (path.compare("Drive:", Qt::CaseInsensitive) == 0)
        path = "Drive:\\";
    while (path.size() > 7 && path.endsWith('\\'))
        path.chop(1);
    return path;
}

QString localItemName(const QString &path)
{
    QFileInfo info(path);
    QString name = info.fileName();
    if (name.isEmpty())
        name = QDir::fromNativeSeparators(info.absoluteFilePath()).section('/', -2, -2);
    return name;
}
}

DeviceViewer::DeviceViewer(QStatusBar *statusBar, QList<QAction*> gpdActions,
        QList<QAction*> gameActions, QWidget *parent) :
    QDialog(parent), gpdActions(std::move(gpdActions)), gameActions(std::move(gameActions)),
    statusBar(statusBar)
{
    buildUi();
    wireUi();
    populateLocalDrives();
    navigateLocal(QDir::homePath());
    navigateFatx("Drive:\\");
    setActivePane(ActivePane::Local);
}

DeviceViewer::~DeviceViewer()
{
    for (FatxDrive *drive : loadedDrives)
        delete drive;
}

void DeviceViewer::buildUi()
{
    setWindowTitle("Total Velocity Storage Manager");
    setWindowIcon(QIcon(":/Images/TotalVelocity.png"));
    resize(1320, 760);
    setMinimumSize(1000, 600);

    auto *mainLayout = new QVBoxLayout(this);
    auto *deviceBar = new QHBoxLayout();
    deviceBar->addWidget(new QLabel("Xbox device:", this));
    deviceCombo = new QComboBox(this);
    deviceCombo->setMinimumWidth(210);
    deviceBar->addWidget(deviceCombo);
    auto *reloadDevices = new QPushButton("Reload", this);
    reloadDevices->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    reloadDevices->setToolTip("Scan for Xbox disks");
    reloadDevices->setObjectName("reloadDevicesButton");
    deviceBar->addWidget(reloadDevices);
    formatDriveButton = new QPushButton("Format…", this);
    formatDriveButton->setToolTip("Safely erase a selected non-system disk and create an RGH/JTAG Xbox 360 XTAF layout");
    deviceBar->addWidget(formatDriveButton);
    deviceBar->addSpacing(18);
    deviceBar->addWidget(new QLabel("Name:", this));
    driveNameEdit = new QLineEdit(this);
    driveNameEdit->setMaxLength(26);
    driveNameEdit->setEnabled(false);
    deviceBar->addWidget(driveNameEdit, 1);
    securityButton = new QPushButton("Security Blob", this);
    partitionsButton = new QPushButton("Partitions", this);
    backupButton = new QPushButton("Backup", this);
    restoreButton = new QPushButton("Restore", this);
    for (QPushButton *button : { securityButton, partitionsButton, backupButton, restoreButton })
        button->setEnabled(false);
    deviceBar->addWidget(securityButton);
    deviceBar->addWidget(partitionsButton);
    deviceBar->addWidget(backupButton);
    deviceBar->addWidget(restoreButton);
    mainLayout->addLayout(deviceBar);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(buildLocalPane());
    splitter->addWidget(buildFatxPane());
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setChildrenCollapsible(false);
    mainLayout->addWidget(splitter, 1);

    auto *commandBar = new QHBoxLayout();
    commandBar->addStretch();
    copyToFatxButton = new QPushButton("F5  PC → Xbox", this);
    copyToFatxButton->setToolTip("Copy selected PC files to the current Xbox folder (F5)");
    copyToLocalButton = new QPushButton("F5  Xbox → PC", this);
    copyToLocalButton->setToolTip("Copy selected Xbox files to the current PC folder (F5)");
    commandBar->addWidget(copyToFatxButton);
    commandBar->addWidget(copyToLocalButton);
    setupCommands(commandBar);
    commandBar->addStretch();
    auto *hint=new QLabel("Right-click to mark   •   Hold for menu   •   Tab changes pane   •   Ctrl+T opens tab   •   Ctrl+R refreshes");
    hint->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(hint);
    mainLayout->addLayout(commandBar);

    auto *footer = new QHBoxLayout();
    spaceLabel = new QLabel("Connect an Xbox FATX device to begin.", this);
    footer->addWidget(spaceLabel, 1);
    footer->addWidget(new QLabel("Content = Hdd1    |    System Partition = HddX", this));
    mainLayout->addLayout(footer);

    auto *f5 = new QShortcut(QKeySequence(Qt::Key_F5), this);
    f5->setContext(Qt::WidgetWithChildrenShortcut);
    connect(f5, &QShortcut::activated, this, &DeviceViewer::copyActivePane);
    auto *deleteShortcut = new QShortcut(QKeySequence(Qt::Key_Delete), localView);
    connect(new QShortcut(QKeySequence(Qt::Key_Delete),fatxView), &QShortcut::activated,this,&DeviceViewer::deleteActivePaneSelection);
    deleteShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(deleteShortcut, &QShortcut::activated, this, &DeviceViewer::deleteActivePaneSelection);
    auto *refreshShortcut = new QShortcut(QKeySequence("Ctrl+R"), this);
    refreshShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(refreshShortcut, &QShortcut::activated, this, [this]() {
        activePane == ActivePane::Local ? refreshLocal() : refreshFatx(true);
    });
    connect(reloadDevices, &QPushButton::clicked, this, &DeviceViewer::LoadDrives);
    connect(formatDriveButton, &QPushButton::clicked, this, &DeviceViewer::showFormatTool);
}

QWidget *DeviceViewer::buildLocalPane()
{
    auto *group = new QGroupBox("PC", this);
    group->setObjectName("CommanderPane");
    auto *layout = new QVBoxLayout(group);
    auto *toolbar = new QHBoxLayout();
    localDriveCombo = new QComboBox(group);
    localDriveCombo->setMinimumWidth(105);
    localBackButton = new QPushButton("Back", group);
    localForwardButton = new QPushButton("Forward", group);
    localUpButton = new QPushButton("Up", group);
    auto *refresh = new QPushButton("Refresh", group);
    refresh->setObjectName("localRefreshButton");
    toolbar->addWidget(localDriveCombo);
    toolbar->addWidget(localBackButton);
    toolbar->addWidget(localForwardButton);
    toolbar->addWidget(localUpButton);
    toolbar->addWidget(refresh);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    localPathEdit = new QLineEdit(group);
    localPathEdit->setObjectName("CommanderPath");
    layout->addWidget(localPathEdit);
    localModel = new QFileSystemModel(group);
    localModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::AllDirs);
    localModel->setReadOnly(false);
    localModel->setRootPath(QString());
    localView = new QTreeView(group);
    localView->setObjectName("CommanderTable");
    localView->setModel(localModel);
    localView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    localView->setSelectionBehavior(QAbstractItemView::SelectRows);
    localView->setAlternatingRowColors(false);
    localView->setSortingEnabled(true);
    localView->sortByColumn(0, Qt::AscendingOrder);
    localView->setRootIsDecorated(false);
    localView->setItemsExpandable(false);
    localView->setExpandsOnDoubleClick(false);
    localView->setIndentation(0);
    localView->setUniformRowHeights(true);
    localView->setDragEnabled(true);
    localView->setDefaultDropAction(Qt::CopyAction);
    localView->setAcceptDrops(true);
    localView->setDragDropMode(QAbstractItemView::DragDrop);
    localView->setDropIndicatorShown(true);
    localView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    localView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    localView->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    localView->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    localView->setContextMenuPolicy(Qt::NoContextMenu);
    localView->setItemDelegate(new CommanderItemDelegate([this](const QModelIndex &index) {
        return localMarks.contains(localPathForIndex(index));
    }, localView));
    layout->addWidget(localView, 1);
    localMarkLabel = new QLabel("Marked: 0 items", group);
    localMarkLabel->setObjectName("CommanderMarkStatus");
    auto *bottom=new QHBoxLayout;
    bottom->addWidget(localMarkLabel,1);
    usage[0]=new QProgressBar;
    usage[0]->setRange(0,100);
    usage[0]->setMaximumWidth(205);
    bottom->addWidget(usage[0]);
    layout->addLayout(bottom);
    addNavigation(true,layout);
    for (auto *b : { localBackButton, localForwardButton, localUpButton, refresh }) {
        b->setToolTip(b->text());
        b->setIcon(style()->standardIcon(b==localBackButton?QStyle::SP_ArrowBack:
            b==localForwardButton?QStyle::SP_ArrowForward:b==localUpButton?QStyle::SP_ArrowUp:QStyle::SP_BrowserReload));
        b->setText({});
        b->setMinimumWidth(30);
    }
    return group;
}

QWidget *DeviceViewer::buildFatxPane()
{
    auto *group = new QGroupBox("Xbox 360 FATX", this);
    group->setObjectName("CommanderPane");
    auto *layout = new QVBoxLayout(group);
    auto *toolbar = new QHBoxLayout();
    fatxBackButton = new QPushButton("Back", group);
    fatxForwardButton = new QPushButton("Forward", group);
    fatxUpButton = new QPushButton("Up", group);
    auto *refresh = new QPushButton("Refresh", group);
    refresh->setObjectName("fatxRefreshButton");
    toolbar->addWidget(fatxBackButton);
    toolbar->addWidget(fatxForwardButton);
    toolbar->addWidget(fatxUpButton);
    toolbar->addWidget(refresh);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    fatxPathEdit = new QLineEdit(group);
    fatxPathEdit->setObjectName("CommanderPath");
    layout->addWidget(fatxPathEdit);
    fatxView = new DragDropTreeWidget(group);
    fatxView->setObjectName("CommanderTable");
    fatxView->setColumnCount(4);
    fatxView->setHeaderLabels({ "Name", "Size", "Type", "Modified" });
    fatxView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    fatxView->setSelectionBehavior(QAbstractItemView::SelectRows);
    fatxView->setAlternatingRowColors(false);
    fatxView->setSortingEnabled(true);
    fatxView->sortByColumn(0, Qt::AscendingOrder);
    fatxView->setRootIsDecorated(false);
    fatxView->setItemsExpandable(false);
    fatxView->setExpandsOnDoubleClick(false);
    fatxView->setIndentation(0);
    fatxView->setUniformRowHeights(true);
    fatxView->setDragEnabled(true);
    fatxView->setDefaultDropAction(Qt::CopyAction);
    fatxView->setAcceptDrops(true);
    fatxView->setDragDropMode(QAbstractItemView::DragDrop);
    fatxView->setContextMenuPolicy(Qt::NoContextMenu);
    fatxView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    fatxView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    fatxView->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    fatxView->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    fatxView->setItemDelegate(new CommanderItemDelegate([this](const QModelIndex &index) {
        return fatxMarks.contains(fatxPathForIndex(index));
    }, fatxView));
    layout->addWidget(fatxView, 1);
    fatxMarkLabel = new QLabel("Marked: 0 items", group);
    fatxMarkLabel->setObjectName("CommanderMarkStatus");
    auto *bottom=new QHBoxLayout;
    bottom->addWidget(fatxMarkLabel,1);
    usage[1]=new QProgressBar;
    usage[1]->setRange(0,100);
    usage[1]->setMaximumWidth(205);
    bottom->addWidget(usage[1]);
    layout->addLayout(bottom);
    addNavigation(false,layout);
    for (auto *b : { fatxBackButton, fatxForwardButton, fatxUpButton, refresh }) {
        b->setToolTip(b->text());
        b->setIcon(style()->standardIcon(b==fatxBackButton?QStyle::SP_ArrowBack:
            b==fatxForwardButton?QStyle::SP_ArrowForward:b==fatxUpButton?QStyle::SP_ArrowUp:QStyle::SP_BrowserReload));
        b->setText({});
        b->setMinimumWidth(30);
    }
    return group;
}

void DeviceViewer::wireUi()
{
    localView->installEventFilter(this);
    localView->viewport()->installEventFilter(this);
    fatxView->installEventFilter(this);
    fatxView->viewport()->installEventFilter(this);
    connect(localView, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        const QString path = localModel->filePath(index);
        if (QFileInfo(path).isDir())
            navigateLocal(path);
    });
    connect(fatxView, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *item, int) {
        FatxFileEntry *entry = item->data(0, EntryRole).value<FatxFileEntry*>();
        if (entry && item->data(0, DirectoryRole).toBool())
            navigateFatx(entryPath(entry));
    });
    connect(localPathEdit, &QLineEdit::returnPressed, this,
            [this]() { navigateLocal(localPathEdit->text()); });
    connect(localModel, &QFileSystemModel::directoryLoaded, this, [this](const QString &path) {
        if (QDir::cleanPath(path).compare(QDir::cleanPath(localPathEdit->text()),
                Qt::CaseInsensitive) != 0)
            return;
        syncLocalSelectionToMarks();
        updateMarkStatus();
        refreshMarkPainting();
    });
    connect(fatxPathEdit, &QLineEdit::returnPressed, this,
            [this]() { navigateFatx(fatxPathEdit->text()); });
    connect(localDriveCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0)
            navigateLocal(localDriveCombo->itemData(index).toString());
    });
    connect(deviceCombo, &QComboBox::currentIndexChanged, this, &DeviceViewer::selectDrive);
    connect(localBackButton, &QPushButton::clicked, this, [this]() {
        if (localHistoryIndex > 0)
            navigateLocal(localHistory.at(--localHistoryIndex), false);
    });
    connect(localForwardButton, &QPushButton::clicked, this, [this]() {
        if (localHistoryIndex + 1 < localHistory.size())
            navigateLocal(localHistory.at(++localHistoryIndex), false);
    });
    connect(localUpButton, &QPushButton::clicked, this, [this]() {
        QDir dir(localPathEdit->text());
        if (dir.cdUp())
            navigateLocal(dir.absolutePath());
    });
    connect(fatxBackButton, &QPushButton::clicked, this, [this]() {
        if (fatxHistoryIndex > 0)
            navigateFatx(fatxHistory.at(--fatxHistoryIndex), false);
    });
    connect(fatxForwardButton, &QPushButton::clicked, this, [this]() {
        if (fatxHistoryIndex + 1 < fatxHistory.size())
            navigateFatx(fatxHistory.at(++fatxHistoryIndex), false);
    });
    connect(fatxUpButton, &QPushButton::clicked, this, [this]() {
        if (currentFatxPath == "Drive:\\")
            return;
        const int slash = currentFatxPath.lastIndexOf('\\');
        navigateFatx(slash <= 6 ? "Drive:\\" : currentFatxPath.left(slash));
    });
    connect(findChild<QPushButton*>("localRefreshButton"), &QPushButton::clicked,
            this, &DeviceViewer::refreshLocal);
    connect(findChild<QPushButton*>("fatxRefreshButton"), &QPushButton::clicked,
            this, [this]() { refreshFatx(true); });
    connect(copyToFatxButton, &QPushButton::clicked, this,
            [this]() { startLocalToFatx(selectedLocalPaths()); });
    connect(copyToLocalButton, &QPushButton::clicked, this,
            [this]() { startFatxToLocal(selectedFatxEntries()); });
    connect(securityButton, &QPushButton::clicked, this, &DeviceViewer::showSecurityTool);
    connect(partitionsButton, &QPushButton::clicked, this, &DeviceViewer::showPartitionTool);
    connect(backupButton, &QPushButton::clicked, this, &DeviceViewer::backupDevice);
    connect(restoreButton, &QPushButton::clicked, this, &DeviceViewer::restoreDevice);
    connect(driveNameEdit, &QLineEdit::editingFinished, this, &DeviceViewer::updateDriveName);
    connect(fatxView, &DragDropTreeWidget::dragDropped, this, [this](QDropEvent *event) {
        if (!event->mimeData()->hasUrls())
            return;
        QStringList paths;
        for (const QUrl &url : event->mimeData()->urls())
            if (url.isLocalFile())
                paths << url.toLocalFile();
        if (!paths.isEmpty() && acceptCopy(event))
            startLocalToFatx(paths);
    });
    connect(fatxView, &DragDropTreeWidget::dragEntered, this, [this](QDragEnterEvent *event) {
        if (currentFatxDirectory && event->mimeData()->hasUrls())
            acceptCopy(event);
        else
            event->ignore();
    });
}

bool DeviceViewer::eventFilter(QObject *watched, QEvent *event)
{
    const bool localObject = watched == localView || watched == localView->viewport();
    const bool fatxObject = watched == fatxView || watched == fatxView->viewport();
    const bool localViewport = watched == localView->viewport();
    const bool fatxViewport = watched == fatxView->viewport();

    if (localObject &&
            (event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress))
        setActivePane(ActivePane::Local);
    else if (fatxObject &&
            (event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress))
        setActivePane(ActivePane::Fatx);

    if ((localObject || fatxObject) && event->type() == QEvent::KeyPress)
    {
        auto *key = static_cast<QKeyEvent*>(event);
        auto p=localObject?0:1;
        if (key->modifiers()==Qt::ControlModifier) {
            if(key->key()==Qt::Key_C || key->key()==Qt::Key_X) { captureSelection(key->key()==Qt::Key_X); return true; }
            if(key->key()==Qt::Key_V) { pasteSelection(); return true; }
            if (key->key()==Qt::Key_F) { filters[p]->setFocus(); filters[p]->selectAll(); return true; }
            if (key->key()==Qt::Key_T) {
                auto *bar=tabs[p];
                int n=bar->addTab(bar->tabText(bar->currentIndex()));
                bar->setTabData(n,bar->tabData(bar->currentIndex()));
                bar->setCurrentIndex(n); return true;
            }
            if (key->key()==Qt::Key_W) { if (tabs[p]->count()>1) tabs[p]->removeTab(tabs[p]->currentIndex()); return true; }
        }
        if(key->key()==Qt::Key_Tab) { if (localObject) fatxView->setFocus(); else localView->setFocus(); return true; }
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
                key->modifiers() == Qt::NoModifier)
        {
            if (activePane == ActivePane::Local)
            {
                const QString path = localPathForIndex(localView->currentIndex());
                if (QFileInfo(path).isDir())
                    navigateLocal(path);
            }
            else
            {
                QTreeWidgetItem *item = fatxView->currentItem();
                FatxFileEntry *entry = item ? item->data(0, EntryRole).value<FatxFileEntry*>() : nullptr;
                if (entry && item->data(0, DirectoryRole).toBool())
                    navigateFatx(entryPath(entry));
            }
            return true;
        }
        if (key->key() == Qt::Key_Backspace && key->modifiers() == Qt::NoModifier)
        {
            if (activePane == ActivePane::Local)
                localUpButton->click();
            else
                fatxUpButton->click();
            return true;
        }
        if ((key->key() == Qt::Key_Space || key->key() == Qt::Key_Insert) &&
                key->modifiers() == Qt::NoModifier)
        {
            toggleCurrentMark();
            if(key->key()==Qt::Key_Space) measureMarkedFolder();
            return true;
        }
        if (key->key() == Qt::Key_A && key->modifiers() == Qt::ControlModifier)
        {
            markAllVisible();
            return true;
        }
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier)
        {
            clearActiveMarks();
            return true;
        }
        if (key->key() == Qt::Key_Menu ||
                (key->key() == Qt::Key_F10 && key->modifiers() == Qt::ShiftModifier))
        {
            if (activePane == ActivePane::Local)
            {
                const QModelIndex current = localView->currentIndex();
                const QPoint point = current.isValid() ? localView->visualRect(current).center() : QPoint(8, 8);
                showLocalContextMenu(point);
            }
            else
            {
                QTreeWidgetItem *item = fatxView->currentItem();
                const QPoint point = item ? fatxView->visualItemRect(item).center() : QPoint(8, 8);
                showFatxContextMenu(point);
            }
            return true;
        }
    }

    if ((localViewport || fatxViewport) && event->type() == QEvent::MouseButtonPress)
    {
        auto *mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::RightButton)
        {
            setActivePane(localViewport ? ActivePane::Local : ActivePane::Fatx);
            rightClickPane = localViewport ? RightClickPane::Local : RightClickPane::Fatx;
            rightClickTimer.start();
            return true;
        }
        if (localViewport && mouse->button() == Qt::LeftButton && !localMarks.isEmpty())
            QTimer::singleShot(0, this, &DeviceViewer::syncLocalSelectionToMarks);
    }

    if ((localViewport || fatxViewport) && event->type() == QEvent::MouseButtonRelease)
    {
        auto *mouse = static_cast<QMouseEvent*>(event);
        const RightClickPane releasedPane = localViewport ? RightClickPane::Local : RightClickPane::Fatx;
        if (mouse->button() == Qt::RightButton && rightClickPane == releasedPane)
        {
            const QPoint point = mouse->position().toPoint();
            const bool contextMenu = rightClickTimer.isValid() && rightClickTimer.elapsed() >= 550;
            if (localViewport)
            {
                const QModelIndex index = localView->indexAt(point);
                if (index.isValid())
                    localView->setCurrentIndex(index.siblingAtColumn(0));
                if (contextMenu)
                {
                    if (localMarks.isEmpty() && index.isValid())
                        localView->selectionModel()->select(index,
                                QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    showLocalContextMenu(point);
                }
                else if (index.isValid())
                    toggleLocalMark(index);
            }
            else
            {
                const QModelIndex index = fatxView->indexAt(point);
                if (index.isValid())
                    fatxView->setCurrentItem(fatxView->topLevelItem(index.row()));
                if (contextMenu)
                {
                    if (fatxMarks.isEmpty() && index.isValid())
                        fatxView->setCurrentItem(fatxView->topLevelItem(index.row()), 0,
                                QItemSelectionModel::ClearAndSelect);
                    showFatxContextMenu(point);
                }
                else if (index.isValid())
                    toggleFatxMark(index);
            }
            rightClickPane = RightClickPane::None;
            return true;
        }
    }

    if (localViewport && (event->type() == QEvent::DragEnter ||
            event->type() == QEvent::DragMove || event->type() == QEvent::Drop))
    {
        auto *drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasFormat("application/x-velocity-fatx"))
        {
            if (acceptCopy(drop) && event->type() == QEvent::Drop)
                startFatxToLocal(selectedFatxEntries());
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void DeviceViewer::populateLocalDrives()
{
    QSignalBlocker blocker(localDriveCombo);
    localDriveCombo->clear();
    for (const QFileInfo &drive : QDir::drives())
    {
        const QString path = QDir::toNativeSeparators(drive.absoluteFilePath());
        localDriveCombo->addItem(path, drive.absoluteFilePath());
    }
}

void DeviceViewer::navigateLocal(const QString &path, bool addHistory)
{
    QFileInfo info(path);
    if (!info.exists() || !info.isDir())
    {
        QMessageBox::warning(this, "Folder not found", "Velocity could not open:\n" + path);
        return;
    }
    const QString absolute = QDir(info.absoluteFilePath()).absolutePath();
    const QString previous = QDir::cleanPath(QDir::fromNativeSeparators(localPathEdit->text()));
    if (!previous.isEmpty() && previous.compare(QDir::cleanPath(absolute), Qt::CaseInsensitive) != 0)
    {
        localMarks.clear();
        updateMarkStatus();
    }
    filters[0]->clear();
    localModel->setRootPath(absolute);
    localView->setRootIndex(localModel->index(absolute));
    localPathEdit->setText(QDir::toNativeSeparators(absolute));
    syncLocation(true);
    if (addHistory)
    {
        while (localHistory.size() > localHistoryIndex + 1)
            localHistory.removeLast();
        if (localHistory.isEmpty() || localHistory.last() != absolute)
            localHistory << absolute;
        localHistoryIndex = localHistory.size() - 1;
    }
    updateNavigationButtons();
}

void DeviceViewer::navigateFatx(const QString &path, bool addHistory)
{
    const QString cleaned = cleanFatxPath(path);
    if (cleaned.compare(currentFatxPath, Qt::CaseInsensitive) != 0)
    {
        fatxMarks.clear();
        updateMarkStatus();
    }
    if (!currentDrive && cleaned != "Drive:\\")
        return;
    if (cleaned == "Drive:\\")
        loadFatxRoot();
    else
    {
        FatxFileEntry *entry = nullptr;
        try
        {
            entry = currentDrive->GetFileEntry(cleaned.toStdString());
        }
        catch (const std::string &error)
        {
            QMessageBox::warning(this, "FATX path error", QString::fromStdString(error));
            return;
        }
        if (!entry || !(entry->fileAttributes & FatxDirectory))
        {
            QMessageBox::warning(this, "Folder not found", "Velocity could not open:\n" + cleaned);
            return;
        }
        loadFatxDirectory(entry);
    }
    filters[1]->clear();
    currentFatxPath = cleaned;
    syncLocation(false);
    fatxPathEdit->setText(cleaned + (cleaned.endsWith('\\') ? "" : "\\"));
    if (addHistory)
    {
        while (fatxHistory.size() > fatxHistoryIndex + 1)
            fatxHistory.removeLast();
        if (fatxHistory.isEmpty() || fatxHistory.last() != cleaned)
            fatxHistory << cleaned;
        fatxHistoryIndex = fatxHistory.size() - 1;
    }
    updateNavigationButtons();
}

void DeviceViewer::loadFatxRoot()
{
    fatxView->clear();
    currentFatxDirectory = nullptr;
    usage[1]->reset();
    if (!currentDrive)
        return;
    for (Partition *partition : currentDrive->GetPartitions())
    {
        auto *item = new QTreeWidgetItem(fatxView);
        item->setIcon(0, QIcon(":/Images/partition.png"));
        item->setText(0, QString::fromStdString(partition->name));
        item->setText(1, QString::fromStdString(ByteSizeToString(partition->size)));
        item->setText(2, "Partition");
        item->setData(0, EntryRole, QVariant::fromValue(&partition->root));
        item->setData(0, DirectoryRole, true);
        item->setData(0, PathRole, "Drive:\\" + QString::fromStdString(partition->name));
    }
    QSet<QString> visiblePaths;
    for (int row = 0; row < fatxView->topLevelItemCount(); row++)
        visiblePaths.insert(cleanFatxPath(fatxView->topLevelItem(row)->data(0, PathRole).toString()));
    fatxMarks.intersect(visiblePaths);
    updateMarkStatus();
    refreshMarkPainting();
    spaceLabel->setText("Choose Content for Hdd1 files. System Partition is HddX compatibility data.");
}

void DeviceViewer::loadFatxDirectory(FatxFileEntry *directory)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    try
    {
        currentDrive->GetChildFileEntries(directory);
        fatxView->setSortingEnabled(false);
        fatxView->clear();
        for (FatxFileEntry &entry : directory->cachedFiles)
        {
            if (entry.nameLen == FATX_ENTRY_DELETED)
                continue;
            auto *item = new QTreeWidgetItem(fatxView);
            const bool isDirectory = (entry.fileAttributes & FatxDirectory) != 0;
            item->setIcon(0, QIcon(isDirectory ? ":/Images/FolderFileIcon.png" : ":/Images/DefaultFileIcon.png"));
            item->setText(0, QString::fromStdString(entry.name));
            if (!isDirectory)
                item->setText(1, QString::fromStdString(ByteSizeToString(entry.fileSize)));
            item->setText(2, isDirectory ? "Folder" : QFileInfo(QString::fromStdString(entry.name)).suffix().toUpper());
            const MSTime modified = DWORDToMSTime(entry.lastWriteDate);
            const QDate date(modified.year, modified.month, modified.monthDay);
            if (date.isValid())
                item->setText(3, date.toString("yyyy-MM-dd")+" "+QTime(modified.hours,modified.minutes,modified.seconds * 2).toString("HH:mm:ss"));
            item->setData(0, EntryRole, QVariant::fromValue(&entry));
            item->setData(0, DirectoryRole, isDirectory);
            item->setData(0, PathRole, entryPath(&entry));
        }
        fatxView->setSortingEnabled(true);
        filterRows(false,filters[1]->text());
        QSet<QString> visiblePaths;
        for (int row = 0; row < fatxView->topLevelItemCount(); row++)
            visiblePaths.insert(cleanFatxPath(fatxView->topLevelItem(row)->data(0, PathRole).toString()));
        fatxMarks.intersect(visiblePaths);
        currentFatxDirectory = directory;
        updateSpaceLabel(directory->partition);
        updateMarkStatus();
        refreshMarkPainting();
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "FATX folder error", QString::fromStdString(error));
    }
    QApplication::restoreOverrideCursor();
}

void DeviceViewer::refreshFatx(bool rereadDisk)
{
    if (!currentDrive)
        return;
    if (currentFatxPath == "Drive:\\")
    {
        loadFatxRoot();
        return;
    }
    FatxFileEntry *directory = currentDrive->GetFileEntry(currentFatxPath.toStdString());
    if (!directory)
    {
        navigateFatx("Drive:\\");
        return;
    }
    if (rereadDisk)
    {
        directory->cachedFiles.clear();
        directory->readDirectories = false;
    }
    loadFatxDirectory(directory);
}

void DeviceViewer::refreshLocal()
{
    const QString path = localPathEdit->text();
    localModel->setRootPath(QString());
    navigateLocal(path, false);
    updateMarkStatus();
    refreshMarkPainting();
    syncLocalSelectionToMarks();
}

void DeviceViewer::LoadDrives()
{
    held.clear();
    measuredFolders.clear();
    if (changingDevice)
        return;
    changingDevice = true;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    deviceCombo->clear();
    currentDrive = nullptr;
    currentFatxDirectory = nullptr;
    fatxMarks.clear();
    updateMarkStatus();
    loadFatxRoot();
    driveNameEdit->clear();
    driveNameEdit->setEnabled(false);
    for (QPushButton *button : { securityButton, partitionsButton, backupButton, restoreButton })
        button->setEnabled(false);
    for (FatxDrive *drive : loadedDrives)
        delete drive;
    loadedDrives.clear();
    std::vector<std::string> warnings;
    try
    {
        loadedDrives = FatxDriveDetection::GetAllFatxDrives(&warnings);
    }
    catch (const std::string &error)
    {
        QApplication::restoreOverrideCursor();
        changingDevice = false;
        QMessageBox::critical(this, "Problem loading FATX devices", QString::fromStdString(error));
        return;
    }
    QApplication::restoreOverrideCursor();
    if (!warnings.empty())
    {
        QStringList details;
        for (const auto &warning : warnings)
            details << QString::fromStdString(warning).trimmed();
        QMessageBox::warning(this, "Some disks were skipped",
                "Total Velocity could not scan the following disks. Other devices are still available.\n\n"
                + details.join("\n"));
    }
#ifdef _WIN32
    if (loadedDrives.empty() && !WindowsElevation::isElevated() && !elevationAttempted)
    {
        elevationAttempted = true;
        if (WindowsElevation::relaunchElevated(QCoreApplication::arguments().mid(1)))
        {
            changingDevice = false;
            QCoreApplication::quit();
            return;
        }
    }
#endif
    if (loadedDrives.empty())
    {
        loadFatxRoot();
        spaceLabel->setText("No FATX device detected. Connect the drive and click Reload Devices.");
        if (statusBar)
            statusBar->showMessage("No FATX devices detected", 4000);
        changingDevice = false;
        return;
    }
    for (FatxDrive *drive : loadedDrives)
        deviceCombo->addItem(driveDisplayName(drive));
    changingDevice = false;
    selectDrive(0);
    if (statusBar)
        statusBar->showMessage("FATX device loaded", 3000);
}

void DeviceViewer::selectDrive(int index)
{
    if (changingDevice || index < 0 || index >= static_cast<int>(loadedDrives.size()))
        return;
    if(currentDrive!=loadedDrives.at(index)) {
        QSignalBlocker blocked(tabs[1]);
        while(tabs[1]->count()>1) tabs[1]->removeTab(1);
    }
    currentDrive = loadedDrives.at(index);
    measuredFolders.clear();
    fatxMarks.clear();
    updateMarkStatus();
    driveNameEdit->setText(driveDisplayName(currentDrive));
    driveNameEdit->setEnabled(true);
    for (QPushButton *button : { securityButton, partitionsButton, backupButton, restoreButton })
        button->setEnabled(true);
    securityButton->setText(currentDrive->GetFatxDriveType() == FatxHarddrive ?
            "Security Blob" : "Config Data");
    fatxHistory.clear();
    fatxHistoryIndex = -1;
    navigateFatx("Drive:\\");
}

QString DeviceViewer::driveDisplayName(FatxDrive *drive) const
{
    QString name = drive->GetFatxDriveType() == FatxHarddrive ? "Xbox Hard Drive" : "Xbox Flash Drive";
    try
    {
        FatxFileEntry *nameEntry = drive->GetFileEntry("Drive:\\Content\\name.txt");
        if (nameEntry && nameEntry->fileSize >= 2)
        {
            FatxIO nameFile = drive->GetFatxIO(nameEntry);
            nameFile.SetPosition(0);
            if (nameFile.ReadWord() == 0xFEFF)
            {
                const DWORD chars = (nameEntry->fileSize > 0x36) ? 26 : (nameEntry->fileSize - 2) / 2;
                name = QString::fromStdWString(nameFile.ReadWString(chars));
            }
        }
    }
    catch (...)
    {
    }
    return name;
}

QString DeviceViewer::entryPath(const FatxFileEntry *entry) const
{
    return cleanFatxPath(QString::fromStdString(entry->path + entry->name));
}

FatxFileEntry *DeviceViewer::selectedFatxEntry() const
{
    const QList<FatxFileEntry*> entries = selectedFatxEntries();
    return entries.size() == 1 ? entries.first() : nullptr;
}

QList<FatxFileEntry*> DeviceViewer::selectedFatxEntries() const
{
    QList<FatxFileEntry*> entries;
    if (!fatxMarks.isEmpty())
    {
        for (int row = 0; row < fatxView->topLevelItemCount(); row++)
        {
            QTreeWidgetItem *item = fatxView->topLevelItem(row);
            if (!fatxMarks.contains(cleanFatxPath(item->data(0, PathRole).toString())))
                continue;
            FatxFileEntry *entry = item->data(0, EntryRole).value<FatxFileEntry*>();
            if (entry)
                entries << entry;
        }
        if (!entries.isEmpty())
            return entries;
    }
    for (QTreeWidgetItem *item : fatxView->selectedItems())
    {
        FatxFileEntry *entry = item->data(0, EntryRole).value<FatxFileEntry*>();
        if (entry)
            entries << entry;
    }
    return entries;
}

QStringList DeviceViewer::selectedLocalPaths() const
{
    QStringList paths;
    if (!localMarks.isEmpty())
    {
        for (const QString &path : localMarks)
            if (QFileInfo::exists(path))
                paths << path;
        paths.sort(Qt::CaseInsensitive);
        if (!paths.isEmpty())
            return paths;
    }
    const QModelIndexList rows = localView->selectionModel()->selectedRows(0);
    for (const QModelIndex &index : rows)
        paths << localModel->filePath(index);
    return paths;
}

void DeviceViewer::setActivePane(ActivePane pane)
{
    if (activePane == pane && localView->property("activePane").isValid())
        return;
    activePane = pane;
    localView->setProperty("activePane", pane == ActivePane::Local);
    fatxView->setProperty("activePane", pane == ActivePane::Fatx);
    for (QWidget *view : { static_cast<QWidget*>(localView), static_cast<QWidget*>(fatxView) })
    {
        view->style()->unpolish(view);
        view->style()->polish(view);
        view->update();
    }
}

QString DeviceViewer::localPathForIndex(const QModelIndex &index) const
{
    if (!index.isValid())
        return QString();
    return QDir::cleanPath(localModel->filePath(index.siblingAtColumn(0)));
}

QString DeviceViewer::fatxPathForIndex(const QModelIndex &index) const
{
    if (!index.isValid())
        return QString();
    return cleanFatxPath(index.siblingAtColumn(0).data(PathRole).toString());
}

void DeviceViewer::toggleLocalMark(const QModelIndex &index)
{
    const QString path = localPathForIndex(index);
    if (path.isEmpty())
        return;
    if (localMarks.contains(path))
        localMarks.remove(path);
    else
        localMarks.insert(path);
    syncLocalSelectionToMarks();
    updateMarkStatus();
    refreshMarkPainting();
}

void DeviceViewer::toggleFatxMark(const QModelIndex &index)
{
    const QString path = fatxPathForIndex(index);
    if (path.isEmpty())
        return;
    if (fatxMarks.contains(path))
        fatxMarks.remove(path);
    else
        fatxMarks.insert(path);
    updateMarkStatus();
    refreshMarkPainting();
}

void DeviceViewer::toggleCurrentMark()
{
    if (activePane == ActivePane::Local)
        toggleLocalMark(localView->currentIndex());
    else
        toggleFatxMark(fatxView->currentIndex());
}

void DeviceViewer::markAllVisible()
{
    if (activePane == ActivePane::Local)
    {
        QStringList visible;
        const QModelIndex root = localView->rootIndex();
        for (int row = 0; row < localModel->rowCount(root); row++)
        {
            const QString path = localPathForIndex(localModel->index(row, 0, root));
            if (!localView->isRowHidden(row,root) && !path.isEmpty())
                visible << path;
        }
        const bool allMarked = !visible.isEmpty() && std::all_of(visible.cbegin(), visible.cend(),
                [this](const QString &path) { return localMarks.contains(path); });
        for (const QString &path : visible)
        {
            if (allMarked)
                localMarks.remove(path);
            else
                localMarks.insert(path);
        }
        syncLocalSelectionToMarks();
    }
    else
    {
        QStringList visible;
        for (int row = 0; row < fatxView->topLevelItemCount(); row++)
        {
            const QString path = cleanFatxPath(fatxView->topLevelItem(row)->data(0, PathRole).toString());
            if (!fatxView->topLevelItem(row)->isHidden() && !path.isEmpty())
                visible << path;
        }
        const bool allMarked = !visible.isEmpty() && std::all_of(visible.cbegin(), visible.cend(),
                [this](const QString &path) { return fatxMarks.contains(path); });
        for (const QString &path : visible)
        {
            if (allMarked)
                fatxMarks.remove(path);
            else
                fatxMarks.insert(path);
        }
    }
    updateMarkStatus();
    refreshMarkPainting();
}

void DeviceViewer::clearActiveMarks()
{
    if (activePane == ActivePane::Local)
    {
        localMarks.clear();
        syncLocalSelectionToMarks();
    }
    else
        fatxMarks.clear();
    updateMarkStatus();
    refreshMarkPainting();
}

void DeviceViewer::updateMarkStatus()
{
    quint64 localBytes = 0;
    for (const QString &path : localMarks)
    {
        const QFileInfo info(path);
        if (info.isFile())
            localBytes += static_cast<quint64>(info.size());
        else localBytes+=measuredFolders.value(path);
    }
    if (localMarkLabel)
    {
        QString text = QString("Marked: %1 item(s)").arg(localMarks.size());
        if (localBytes > 0)
            text += " — " + QString::fromStdString(ByteSizeToString(localBytes));
        localMarkLabel->setText(text);
    }

    quint64 fatxBytes = 0;
    int visibleMarks = 0;
    if (fatxView)
    {
        for (int row = 0; row < fatxView->topLevelItemCount(); row++)
        {
            QTreeWidgetItem *item = fatxView->topLevelItem(row);
            if (!fatxMarks.contains(cleanFatxPath(item->data(0, PathRole).toString())))
                continue;
            visibleMarks++;
            FatxFileEntry *entry = item->data(0, EntryRole).value<FatxFileEntry*>();
            if (entry && !(entry->fileAttributes & FatxDirectory))
                fatxBytes += entry->fileSize;
            else if(entry) fatxBytes+=measuredFolders.value(entryPath(entry));
        }
    }
    if (fatxMarkLabel)
    {
        QString text = QString("Marked: %1 item(s)").arg(visibleMarks);
        if (fatxBytes > 0)
            text += " — " + QString::fromStdString(ByteSizeToString(fatxBytes));
        fatxMarkLabel->setText(text);
    }
}

void DeviceViewer::refreshMarkPainting()
{
    if (localView)
        localView->viewport()->update();
    if (fatxView)
        fatxView->viewport()->update();
}

void DeviceViewer::syncLocalSelectionToMarks()
{
    if (!localView || !localView->selectionModel())
        return;
    localView->selectionModel()->clearSelection();
    if (localMarks.isEmpty())
        return;
    const QModelIndex root = localView->rootIndex();
    for (int row = 0; row < localModel->rowCount(root); row++)
    {
        const QModelIndex index = localModel->index(row, 0, root);
        if (localMarks.contains(localPathForIndex(index)))
            localView->selectionModel()->select(index,
                    QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

void DeviceViewer::updateNavigationButtons()
{
    localBackButton->setEnabled(localHistoryIndex > 0);
    localForwardButton->setEnabled(localHistoryIndex + 1 < localHistory.size());
    QDir localDir(localPathEdit->text());
    localUpButton->setEnabled(localDir.cdUp());
    fatxBackButton->setEnabled(fatxHistoryIndex > 0);
    fatxForwardButton->setEnabled(fatxHistoryIndex + 1 < fatxHistory.size());
    fatxUpButton->setEnabled(currentFatxPath != "Drive:\\");
}

void DeviceViewer::updateSpaceLabel(Partition *partition)
{
    if (!partition || !currentDrive)
        return;
    try
    {
        const UINT64 free = currentDrive->GetFreeMemory(partition);
        if (partition->size) {
            usage[1]->setValue(int(100.0*(partition->size-free)/partition->size));
            usage[1]->setFormat(QString::fromStdString(ByteSizeToString(free))+" free");
        }
        spaceLabel->setText(QString("%1 — %2 free of %3")
                .arg(QString::fromStdString(partition->name),
                     QString::fromStdString(ByteSizeToString(free)),
                     QString::fromStdString(ByteSizeToString(partition->size))));
    }
    catch (const std::string &error)
    {
        spaceLabel->setText("Free-space scan failed: " + QString::fromStdString(error));
    }
}

void DeviceViewer::collectLocalPath(const QString &path, const QString &relativePath,
        QList<VelocityTransferItem> &items) const
{
    const QFileInfo info(path);
    if (!info.exists() || info.isSymLink())
        return;
    VelocityTransferItem item;
    item.directory = info.isDir();
    item.localPath = info.absoluteFilePath();
    item.relativePath = QDir::fromNativeSeparators(relativePath);
    item.size = info.isFile() ? static_cast<quint64>(info.size()) : 0;
    items << item;
    if (!info.isDir())
        return;
    const QDir dir(info.absoluteFilePath());
    const QFileInfoList children = dir.entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &child : children)
        collectLocalPath(child.absoluteFilePath(),
                item.relativePath + "/" + child.fileName(), items);
}

void DeviceViewer::collectFatxEntry(FatxFileEntry *entry, const QString &relativePath,
        QList<VelocityTransferItem> &items)
{
    if(relativePath.size()>1024 || entry->name=="." || entry->name==".." ||
        entry->name.find_first_of("/\\:")!=std::string::npos)
        throw std::string("Unsafe Xbox path or excessive depth.");
    VelocityTransferItem item;
    item.directory = (entry->fileAttributes & FatxDirectory) != 0;
    item.relativePath = QDir::fromNativeSeparators(relativePath);
    item.fatxEntry = entry;
    item.size = item.directory ? 0 : entry->fileSize;
    items << item;
    if (!item.directory)
        return;
    currentDrive->GetChildFileEntries(entry);
    for (FatxFileEntry &child : entry->cachedFiles)
    {
        if (child.nameLen != FATX_ENTRY_DELETED)
            collectFatxEntry(&child, item.relativePath + "/" + QString::fromStdString(child.name), items);
    }
}

void DeviceViewer::startLocalToFatx(const QStringList &paths,bool resume)
{
    if (paths.isEmpty())
        return;
    if (!currentDrive || !currentFatxDirectory)
    {
        QMessageBox::information(this, "Choose a FATX destination",
                "Open the Content partition (Hdd1) or another FATX folder before copying.");
        return;
    }
    QList<VelocityTransferItem> items;
    for (const QString &path : paths)
        collectLocalPath(path, localItemName(path), items);

    if (currentFatxPath.startsWith("Drive:\\System Partition", Qt::CaseInsensitive))
    {
        for (const VelocityTransferItem &item : items)
        {
            if (!item.directory && QFileInfo(item.relativePath).fileName().compare(
                    "launch.ini", Qt::CaseInsensitive) == 0)
            {
                QMessageBox::critical(this, "Wrong partition for launch.ini",
                        "launch.ini belongs at Drive:\\Content\\ (Hdd1), not System Partition (HddX).\n\n"
                        "Open Content and copy it there instead.");
                return;
            }
        }
    }

    if (!reviewPlan(items)) return;
    for(auto &item:items) item.resume=resume;
    startTransfer(VelocityTransferDirection::LocalToFatx, items);
}

void DeviceViewer::startFatxToLocal(const QList<FatxFileEntry*> &entries)
{
    if (entries.isEmpty())
        return;
    QList<VelocityTransferItem> items;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    try
    {
        for (FatxFileEntry *entry : entries)
            collectFatxEntry(entry, QString::fromStdString(entry->name), items);
    }
    catch (const std::string &error)
    {
        QApplication::restoreOverrideCursor();
        QMessageBox::warning(this, "Could not prepare transfer", QString::fromStdString(error));
        return;
    }
    QApplication::restoreOverrideCursor();
    for (auto &i:items) i.verify=QSettings("VajskiDs Consoles","Total Velocity").value("verify",false).toBool();
    startTransfer(VelocityTransferDirection::FatxToLocal, items);
}

void DeviceViewer::startTransfer(VelocityTransferDirection direction,
        const QList<VelocityTransferItem> &items)
{
    if (items.isEmpty())
    {
        QMessageBox::information(this, "Nothing to copy", "The selection contains no copyable files.");
        return;
    }
    measuredFolders.clear();
    auto *dialog = new TransferQueueDialog(direction, currentDrive,
            QDir(localPathEdit->text()).absolutePath(), currentFatxPath, items, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // XboxInternals owns a single raw-device cursor. Keep every other Velocity window from
    // issuing drive I/O while the worker owns that device.
    dialog->setWindowModality(Qt::ApplicationModal);
    connect(dialog,&TransferQueueDialog::continueQueue,this,&DeviceViewer::resumePending,Qt::QueuedConnection);
    connect(dialog, &TransferQueueDialog::transferCompleted, this, [this](bool changedDevice) {
        if (changedDevice)
            refreshFatx(false);
        else
            refreshLocal();
    });
    dialog->show();
    dialog->start();
}

void DeviceViewer::showLocalContextMenu(const QPoint &point)
{
    setActivePane(ActivePane::Local);
    const QStringList selection = selectedLocalPaths();
    QMenu menu(this);
    QAction *copy = menu.addAction("Copy selected to Xbox (F5)");
    menu.addSeparator();
    QAction *newFolder = menu.addAction("New Folder");
    QAction *rename = menu.addAction("Rename");
    QAction *remove = menu.addAction("Delete");
    menu.addSeparator();
    QAction *refresh = menu.addAction("Refresh");
    copy->setEnabled(!selection.isEmpty());
    rename->setEnabled(selection.size() == 1);
    remove->setEnabled(!selection.isEmpty());
    QAction *chosen = menu.exec(localView->viewport()->mapToGlobal(point));
    if (chosen == copy)
        startLocalToFatx(selectedLocalPaths());
    else if (chosen == newFolder)
        createLocalFolder();
    else if (chosen == rename)
        renameLocalSelection();
    else if (chosen == remove)
        deleteLocalSelection();
    else if (chosen == refresh)
        refreshLocal();
}

void DeviceViewer::showFatxContextMenu(const QPoint &point)
{
    setActivePane(ActivePane::Fatx);
    QMenu menu(this);
    QAction *copy = menu.addAction("Copy selected to PC (F5)");
    menu.addSeparator();
    QAction *newFolder = menu.addAction("New Folder");
    QAction *rename = menu.addAction("Rename");
    QAction *remove = menu.addAction("Delete");
    QAction *properties = menu.addAction("Properties");
    menu.addSeparator();
    QAction *refresh = menu.addAction("Refresh");
    const int count = selectedFatxEntries().size();
    copy->setEnabled(count > 0);
    newFolder->setEnabled(currentFatxDirectory != nullptr);
    rename->setEnabled(count == 1 && currentFatxDirectory != nullptr);
    remove->setEnabled(count > 0 && currentFatxDirectory != nullptr);
    properties->setEnabled(count == 1 && currentFatxDirectory != nullptr);
    QAction *chosen = menu.exec(fatxView->viewport()->mapToGlobal(point));
    if (chosen == copy)
        startFatxToLocal(selectedFatxEntries());
    else if (chosen == newFolder)
        createFatxFolder();
    else if (chosen == rename)
        renameFatxSelection();
    else if (chosen == remove)
        deleteFatxSelection();
    else if (chosen == properties)
    {
        FatxFileEntry *entry = selectedFatxEntry();
        FatxFileDialog dialog(currentDrive, entry, entry->partition->clusterSize,
                QString(), this);
        dialog.exec();
        refreshFatx(false);
    }
    else if (chosen == refresh)
        refreshFatx(true);
}

void DeviceViewer::createLocalFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New Folder", "Folder name:",
            QLineEdit::Normal, "New Folder", &ok);
    if (ok && !name.isEmpty() && !QDir(localPathEdit->text()).mkdir(name))
        QMessageBox::warning(this, "New Folder", "The folder could not be created.");
}

void DeviceViewer::createFatxFolder()
{
    if (!currentFatxDirectory)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New FATX Folder", "Folder name:",
            QLineEdit::Normal, "New Folder", &ok);
    if (!ok || name.isEmpty())
        return;
    if (!FatxDrive::ValidFileName(name.toStdString()))
    {
        QMessageBox::warning(this, "Invalid FATX name", "FATX names must use valid characters and be 42 characters or fewer.");
        return;
    }
    try
    {
        currentDrive->CreateFolder(currentFatxDirectory, name.toStdString());
        refreshFatx(false);
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "New FATX Folder", QString::fromStdString(error));
    }
}

void DeviceViewer::renameLocalSelection()
{
    const QStringList paths = selectedLocalPaths();
    if (paths.size() != 1)
        return;
    const QFileInfo info(paths.first());
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename", "New name:", QLineEdit::Normal,
            info.fileName(), &ok);
    if (!ok || name.isEmpty() || name == info.fileName())
        return;
    QDir parent(info.absolutePath());
    if (!parent.rename(info.fileName(), name))
        QMessageBox::warning(this, "Rename", "The item could not be renamed.");
    else
    {
        localMarks.clear();
        refreshLocal();
    }
}

void DeviceViewer::renameFatxSelection()
{
    FatxFileEntry *entry = selectedFatxEntry();
    if (!entry || !currentFatxDirectory)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename FATX item", "New name:",
            QLineEdit::Normal, QString::fromStdString(entry->name), &ok);
    if (!ok || name.isEmpty() || name == QString::fromStdString(entry->name))
        return;
    if (!FatxDrive::ValidFileName(name.toStdString()))
    {
        QMessageBox::warning(this, "Invalid FATX name", "FATX names must use valid characters and be 42 characters or fewer.");
        return;
    }
    if (currentDrive->FileExists(currentFatxDirectory, name.toStdString()))
    {
        QMessageBox::warning(this, "Rename", "An item with that name already exists.");
        return;
    }
    try
    {
        FatxIO io = currentDrive->GetFatxIO(entry);
        entry->name = name.toStdString();
        entry->nameLen = entry->name.size();
        entry->cachedFiles.clear();
        entry->readDirectories=false;
        io.WriteEntryToDisk();
        fatxMarks.clear();
        refreshFatx(false);
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "Rename", QString::fromStdString(error));
    }
}

void DeviceViewer::deleteLocalSelection()
{
    const QStringList paths = selectedLocalPaths();
    if (paths.isEmpty() || QMessageBox::question(this, "Delete local items",
            QString("Permanently delete %1 selected item(s)?").arg(paths.size())) != QMessageBox::Yes)
        return;
    for (const QString &path : paths)
    {
        const QFileInfo info(path);
        const bool ok = info.isDir() ? QDir(path).removeRecursively() : QFile::remove(path);
        if (!ok)
        {
            QMessageBox::warning(this, "Delete", "Could not delete:\n" + path);
            break;
        }
    }
    localMarks.clear();
    refreshLocal();
}

void DeviceViewer::deleteFatxSelection()
{
    const QList<FatxFileEntry*> entries = selectedFatxEntries();
    if (entries.isEmpty() || QMessageBox::question(this, "Delete FATX items",
            QString("Permanently delete %1 selected FATX item(s)?").arg(entries.size())) != QMessageBox::Yes)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    try
    {
        for (FatxFileEntry *entry : entries)
            currentDrive->RemoveFile(entry);
        QApplication::restoreOverrideCursor();
        fatxMarks.clear();
        refreshFatx(false);
    }
    catch (const std::string &error)
    {
        QApplication::restoreOverrideCursor();
        QMessageBox::warning(this, "Delete FATX items", QString::fromStdString(error));
    }
}

void DeviceViewer::copyActivePane()
{
    if (activePane == ActivePane::Local)
        startLocalToFatx(selectedLocalPaths());
    else
        startFatxToLocal(selectedFatxEntries());
}

void DeviceViewer::deleteActivePaneSelection()
{
    if (activePane == ActivePane::Local)
        deleteLocalSelection();
    else
        deleteFatxSelection();
}

void DeviceViewer::showSecurityTool()
{
    if (!currentDrive)
        return;
    if (currentDrive->GetFatxDriveType() == FatxHarddrive)
    {
        SecuritySectorDialog dialog(currentDrive, this);
        dialog.exec();
    }
    else
    {
        FlashDriveConfigDataDialog dialog(&currentDrive->configurationData, statusBar, this);
        dialog.exec();
    }
}

void DeviceViewer::showPartitionTool()
{
    if (!currentDrive)
        return;
    std::vector<Partition*> partitions = currentDrive->GetPartitions();
    PartitionDialog dialog(partitions, this);
    dialog.exec();
}

void DeviceViewer::backupDevice()
{
    if (!currentDrive)
        return;
    const QString path = QFileDialog::getSaveFileName(this, "Create device backup",
            QtHelpers::DefaultLocation() + "/Drive Backup.bin");
    if (path.isEmpty())
        return;
    SingleProgressDialog dialog(FileSystemFATX, currentDrive, OpBackup, "", path, nullptr, this);
    dialog.show();
    dialog.start();
}

void DeviceViewer::restoreDevice()
{
    if (!currentDrive)
        return;
    const QString path = QFileDialog::getOpenFileName(this, "Restore device backup",
            QtHelpers::DefaultLocation() + "/Drive Backup.bin");
    if (path.isEmpty())
        return;
    if (QMessageBox::warning(this, "Restore entire device",
            "This overwrites the complete physical device. Continue?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    SingleProgressDialog dialog(FileSystemFATX, currentDrive, OpRestore, "", path, nullptr, this);
    dialog.show();
    dialog.start();
    LoadDrives();
}

void DeviceViewer::updateDriveName()
{
    if (!currentDrive || driveNameEdit->text().isEmpty())
        return;
    try
    {
        currentDrive->SetDriveName(driveNameEdit->text().toStdWString());
        const int index = deviceCombo->currentIndex();
        if (index >= 0)
            deviceCombo->setItemText(index, driveNameEdit->text());
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "Drive name", QString::fromStdString(error));
    }
}

void DeviceViewer::showFormatTool()
{
#ifdef _WIN32
    if (!WindowsElevation::isElevated())
    {
        if (QMessageBox::question(this, "Administrator access required",
                "Formatting a physical disk requires Administrator access. Total Velocity will "
                "restart elevated; reopen Device Viewer and click Format….",
                QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok)
            return;
        if (WindowsElevation::relaunchElevated(QCoreApplication::arguments().mid(1)))
            QCoreApplication::quit();
        else
            QMessageBox::critical(this, "Elevation failed",
                    "Windows did not start the elevated Total Velocity process.");
        return;
    }
#endif

    FatxFormatDialog dialog(this);
    connect(&dialog, &FatxFormatDialog::driveFormatted, this, &DeviceViewer::LoadDrives);
    dialog.exec();
}
