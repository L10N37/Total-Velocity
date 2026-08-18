#ifndef DEVICEVIEWER_H
#define DEVICEVIEWER_H

#include <QDialog>
#include <QList>
#include <QStringList>

#include "Fatx/FatxDrive.h"
#include "Fatx/FatxDriveDetection.h"
#include "dragdroptreewidget.h"
#include "transfertypes.h"

class QAction;
class QComboBox;
class QEvent;
class QFileSystemModel;
class QLineEdit;
class QLabel;
class QModelIndex;
class QPushButton;
class QPoint;
class QStatusBar;
class QTreeView;

Q_DECLARE_METATYPE(FatxFileEntry*)
Q_DECLARE_METATYPE(FatxDrive*)
Q_DECLARE_METATYPE(Partition*)

class DeviceViewer : public QDialog
{
    Q_OBJECT

public:
    explicit DeviceViewer(QStatusBar *statusBar, QList<QAction*> gpdActions,
            QList<QAction*> gameActions, QWidget *parent = nullptr);
    ~DeviceViewer() override;

    void LoadDrives();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class ActivePane
    {
        Local,
        Fatx
    };

    enum ItemRole
    {
        EntryRole = Qt::UserRole,
        DirectoryRole = Qt::UserRole + 1
    };

    void buildUi();
    QWidget *buildLocalPane();
    QWidget *buildFatxPane();
    void wireUi();

    void populateLocalDrives();
    void navigateLocal(const QString &path, bool addHistory = true);
    void navigateFatx(const QString &path, bool addHistory = true);
    void loadFatxDirectory(FatxFileEntry *directory);
    void loadFatxRoot();
    void refreshFatx(bool rereadDisk = false);
    void refreshLocal();
    void selectDrive(int index);
    QString driveDisplayName(FatxDrive *drive) const;
    QString entryPath(const FatxFileEntry *entry) const;
    FatxFileEntry *selectedFatxEntry() const;
    QList<FatxFileEntry*> selectedFatxEntries() const;
    QStringList selectedLocalPaths() const;
    void updateNavigationButtons();
    void updateSpaceLabel(Partition *partition);

    void collectLocalPath(const QString &path, const QString &relativePath,
            QList<VelocityTransferItem> &items) const;
    void collectFatxEntry(FatxFileEntry *entry, const QString &relativePath,
            QList<VelocityTransferItem> &items);
    void startLocalToFatx(const QStringList &paths);
    void startFatxToLocal(const QList<FatxFileEntry*> &entries);
    void startTransfer(VelocityTransferDirection direction,
            const QList<VelocityTransferItem> &items);

    void showLocalContextMenu(const QPoint &point);
    void showFatxContextMenu(const QPoint &point);
    void createLocalFolder();
    void createFatxFolder();
    void renameLocalSelection();
    void renameFatxSelection();
    void deleteLocalSelection();
    void deleteFatxSelection();
    void copyActivePane();
    void deleteActivePaneSelection();

    void showSecurityTool();
    void showPartitionTool();
    void backupDevice();
    void restoreDevice();
    void updateDriveName();
    void showFormatTool();

    QFileSystemModel *localModel = nullptr;
    QTreeView *localView = nullptr;
    DragDropTreeWidget *fatxView = nullptr;
    QComboBox *localDriveCombo = nullptr;
    QComboBox *deviceCombo = nullptr;
    QLineEdit *localPathEdit = nullptr;
    QLineEdit *fatxPathEdit = nullptr;
    QLineEdit *driveNameEdit = nullptr;
    QPushButton *localBackButton = nullptr;
    QPushButton *localForwardButton = nullptr;
    QPushButton *localUpButton = nullptr;
    QPushButton *fatxBackButton = nullptr;
    QPushButton *fatxForwardButton = nullptr;
    QPushButton *fatxUpButton = nullptr;
    QPushButton *copyToFatxButton = nullptr;
    QPushButton *copyToLocalButton = nullptr;
    QPushButton *securityButton = nullptr;
    QPushButton *partitionsButton = nullptr;
    QPushButton *backupButton = nullptr;
    QPushButton *restoreButton = nullptr;
    QPushButton *formatDriveButton = nullptr;
    QLabel *spaceLabel = nullptr;

    std::vector<FatxDrive*> loadedDrives;
    FatxDrive *currentDrive = nullptr;
    FatxFileEntry *currentFatxDirectory = nullptr;
    QString currentFatxPath = "Drive:\\";
    QStringList localHistory;
    int localHistoryIndex = -1;
    QStringList fatxHistory;
    int fatxHistoryIndex = -1;
    ActivePane activePane = ActivePane::Local;
    bool changingDevice = false;
    bool elevationAttempted = false;

    QList<QAction*> gpdActions;
    QList<QAction*> gameActions;
    QStatusBar *statusBar = nullptr;
};

#endif // DEVICEVIEWER_H
