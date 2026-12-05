#pragma once

// qt
#include <QDialog>
#include <QTreeWidget>
#include <QFileDialog>
#include <QDesktopServices>
#include <QMenu>
#include <QMessageBox>
#include <QDateTime>
#include <QUrl>
#include <QStatusBar>
#include <QInputDialog>
#include <QProgressBar>
#include <QPixmap>
#include <QHash>
#include <QAction>
#include "qthelpers.h"

// forms
#include "multiprogressdialog.h"
#include "clustertooldialog.h"
#include "securitysectordialog.h"
#include "fatxfiledialog.h"
#include "partitiondialog.h"
#include "singleprogressdialog.h"
#include "packageviewer.h"
#include "xexdialog.h"
#include "svoddialog.h"
#include "flashdriveconfigdatadialog.h"
#include "devicehelperclient.h"

// xbox
#include <XboxInternals/Fatx/FatxDriveDetection.h>
#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

// widgets
#include "storagechart.h"
#include "dragdroptreewidget.h"
#include "fatxmetatypes.h"

// presenters
#include "UserPrompt.h"
#include "device/DeviceBrowserPresenter.h"

#include <memory>

namespace Ui
{
class DeviceViewer;
}

// A view for DeviceBrowsing::DeviceBrowserPresenter (docs/MVP.md): the
// presenter browses drives and folders and runs the file operations without a
// dialog of their own. Drive detection, the transfer and property dialogs,
// drag and drop and opening files stay here.
class DeviceViewer : public QDialog,
    private IUserPrompt,
    private DeviceBrowsing::IDeviceBrowserView,
    private DeviceBrowsing::ITitleNameSource
{
    Q_OBJECT

public:
    explicit DeviceViewer(QStatusBar *statusBar, QList<QAction *> gpdActions,
            QList<QAction *> gameActions, QWidget *parent = 0);

    void LoadDrives();
    ~DeviceViewer();

private slots:
    void showContextMenu(QPoint point);
    void on_treeWidget_doubleClicked(const QModelIndex &index);
    void on_btnBack_clicked();
    void on_treeWidget_2_itemExpanded(QTreeWidgetItem *item);
    void on_treeWidget_2_itemClicked(QTreeWidgetItem *item, int column);
    void on_btnSecurityBlob_clicked();
    void on_btnPartitions_clicked();
    void onDragDropped(QDropEvent *event);
    void onDragEntered(QDragEnterEvent *event);
    void onDragLeft(QDragLeaveEvent *event);
    void on_btnBackup_clicked();
    void on_btnRestore_clicked();
    void on_txtSearch_textChanged(const QString &arg1);
    void on_btnShowAll_clicked();
    void on_txtPath_returnPressed();
    void on_txtDriveName_editingFinished();

private:
    Ui::DeviceViewer *ui;
    std::vector<std::unique_ptr<XboxInternals::FatxDrive>> loadedDrives;
    QList<QAction *> gpdActions, gameActions;
    QStatusBar *statusBar;
    QProgressBar *progressBar;
    std::unique_ptr<DeviceBrowsing::DeviceBrowserPresenter> browser;
    // What the presenter last asked of the back button; restored after the
    // controls were locked for a long operation.
    bool backEnabled;
    // True between a Ctrl+press on the file-list header and its release, so a
    // filtered click never leaves the header half-way through a section move.
    bool headerCtrlClick;
    // Set while a device file is open in a modal viewer. Title-name callbacks
    // can fire during exec() and would read the same FATX drive as the viewer.
    bool openingDeviceFile;
    bool refreshTreePending;
    // Covers from the online title lookup, by upper-case title ID.
    QHash<QString, QPixmap> onlineTitleIcons;
    std::shared_ptr<HelperClient> helperClient;

    // Helper-backed drives: keep the client and handle so a stream reader can
    // issue offset reads without the drive's shared IO position.
    struct HelperDriveSource
    {
        std::shared_ptr<HelperClient> client;
        HelperDeviceHandle handle;
    };
    QHash<XboxInternals::FatxDrive *, HelperDriveSource> helperSources;

    // IUserPrompt
    void showStatus(const QString &message) override;
    void showError(const QString &title, const QString &message) override;
    void showWarning(const QString &title, const QString &message) override;
    void showInformation(const QString &title, const QString &message) override;
    bool confirm(const QString &title, const QString &question) override;

    // IDeviceBrowserView
    void showDrives(const QList<DeviceBrowsing::DriveRow> &drives) override;
    void showDriveName(XboxInternals::FatxDrive *drive, const QString &name) override;
    void showDriveHeader(const DeviceBrowsing::DriveHeader &header) override;
    void showEntries(const QList<DeviceBrowsing::EntryRow> &rows) override;
    void appendEntry(const DeviceBrowsing::EntryRow &row) override;
    void removeEntry(XboxInternals::FatxFileEntry *entry) override;
    void updateEntry(const DeviceBrowsing::EntryRow &row) override;
    void showPath(const QString &path) override;
    void setBackEnabled(bool enabled) override;
    void revealLocation(const DeviceBrowsing::Location &location) override;
    void setBusy(bool busy, bool lockInput) override;
    QString askFolderName() override;
    QString askEntryName(const QString &current, bool previousWasInvalid) override;

    // ITitleNameSource
    QString cachedTitleName(const QString &titleId) override;
    void requestTitleName(const QString &titleId) override;

    void FillEntryItem(QTreeWidgetItem *item, const DeviceBrowsing::EntryRow &row);
    QTreeWidgetItem *FindEntryItem(XboxInternals::FatxFileEntry *entry);
    void SelectNavigationItem(XboxInternals::FatxFileEntry *entry);
    QTreeWidgetItem *FindNavigationDriveItem(XboxInternals::FatxDrive *drive);
    QTreeWidgetItem *FindNavigationChild(QTreeWidgetItem *parent, XboxInternals::FatxFileEntry *entry,
            const std::string &name);
    void ToggleFriendlyNames();
    void RefreshTreeNames();
    void ApplyTitleIcon(const QString &titleId, const QPixmap &icon);
    bool eventFilter(QObject *watched, QEvent *event) override;
    void LoadFolderTree(QTreeWidgetItem *item);
    void GetSubFilesLocal(QString parent, QStringList &files);
    XboxInternals::FatxFileEntry* GetFatxFileEntry(QTreeWidgetItem *item);
    std::vector<XboxInternals::FatxFileEntry *> SelectedEntries();
    // Opens a row with the viewer for its detected type. Returns false for
    // directories and unknown types.
    bool OpenFileEntry(QTreeWidgetItem *item);
    // Opens a row with a specific viewer. Returns true when a viewer was
    // attempted (even if it failed), so callers do not fall through.
    bool OpenEntryAs(QTreeWidgetItem *item, const QString &type);
    static bool IsOpenableType(const QString &type);
    void InjectFiles(const QStringList &files, const QString &rootPath);
    void SetWidgetsEnabled(bool enabled);
};
