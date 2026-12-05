#pragma once

#include "device/ContentLabels.h"
#include "device/DriveContent.h"
#include "device/FolderHistory.h"

#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QList>
#include <QString>

#include <vector>

class IUserPrompt;

namespace DeviceBrowsing
{

// The rows carry the FATX pointers as handles: the dialogs the viewer opens
// for an entry (transfers, properties, "Open As") still take them.

struct PartitionRow
{
    XboxInternals::Partition *partition = nullptr;
    QString name;
    u64 size = 0;
};

struct DriveRow
{
    XboxInternals::FatxDrive *drive = nullptr;
    QString name;
    bool harddrive = false;
    QList<PartitionRow> partitions;
};

struct DriveHeader
{
    XboxInternals::FatxDrive *drive = nullptr;
    QString name;
    bool harddrive = false;
    u64 used = 0;
    u64 free = 0;
};

struct EntryRow
{
    XboxInternals::FatxFileEntry *entry = nullptr;     // a partition row: the partition's root
    XboxInternals::Partition *partition = nullptr;     // set for a partition row
    QString name;                       // as shown
    bool directory = false;
    u64 size = 0;                       // files and partitions
    QDate created;                      // invalid for partitions
    QByteArray thumbnail;               // a cover found on the drive; empty: none
};

// Title names from outside the drive (a cache, optionally an online lookup).
class ITitleNameSource
{
public:
    virtual ~ITitleNameSource() = default;
    virtual QString cachedTitleName(const QString &titleId) = 0;
    // Asks for the name; the view calls refreshNames() when one arrives.
    virtual void requestTitleName(const QString &titleId) = 0;
};

// The device viewer, as the presenter sees it.
class IDeviceBrowserView
{
public:
    virtual ~IDeviceBrowserView() = default;

    // The navigation tree: drives with their partitions.
    virtual void showDrives(const QList<DriveRow> &drives) = 0;
    virtual void showDriveName(XboxInternals::FatxDrive *drive, const QString &name) = 0;
    virtual void showDriveHeader(const DriveHeader &header) = 0;

    // The file list: a drive's partitions or a folder's entries.
    virtual void showEntries(const QList<EntryRow> &rows) = 0;
    virtual void appendEntry(const EntryRow &row) = 0;
    virtual void removeEntry(XboxInternals::FatxFileEntry *entry) = 0;
    virtual void updateEntry(const EntryRow &row) = 0;

    virtual void showPath(const QString &path) = 0;
    virtual void setBackEnabled(bool enabled) = 0;
    // Selects the location in the navigation tree, without reporting it back.
    virtual void revealLocation(const Location &location) = 0;

    // A long operation runs; `lockInput` also disables the controls.
    virtual void setBusy(bool busy, bool lockInput) = 0;

    // Empty: cancelled.
    virtual QString askFolderName() = 0;
    virtual QString askEntryName(const QString &current, bool previousWasInvalid) = 0;
};

// The device viewer's browsing: drives, partitions, folders, the back button,
// the path box, names and the file operations that need no dialog of their
// own (new folder, rename, delete, drive name).
class DeviceBrowserPresenter
{
public:
    DeviceBrowserPresenter(IDeviceBrowserView &view, IUserPrompt &prompt, ITitleNameSource &titleNames,
            Pump pump = {});

    // The drives to browse (they outlive the presenter or the next call);
    // shows the first one's partitions.
    void setDrives(const std::vector<XboxInternals::FatxDrive *> &drives);

    XboxInternals::FatxDrive *currentDrive() const;
    // Null while a partition list is shown.
    XboxInternals::FatxFileEntry *currentFolder() const;
    bool isLoading() const { return loading; }

    void showPartitions(XboxInternals::FatxDrive *drive);
    // `reveal`: also select the folder in the navigation tree. False if the
    // folder couldn't be listed (or another listing is still running).
    bool openFolder(XboxInternals::FatxFileEntry *folder, bool reveal);
    void goBack();
    void openTypedPath(const QString &text);
    void refresh();

    bool friendlyNames() const { return friendly; }
    void setFriendlyNames(bool enabled);
    // Labels changed (a title name arrived, a GPD was edited): shows them.
    void refreshNames();
    void forgetLabel(const XboxInternals::FatxFileEntry &file);

    QString displayName(XboxInternals::FatxFileEntry &entry);
    // For the navigation tree.
    QList<EntryRow> subfolders(XboxInternals::FatxFileEntry &folder);

    void renameDrive(const QString &name);
    void createFolder();
    void renameEntry(XboxInternals::FatxFileEntry *entry);
    void deleteEntries(const std::vector<XboxInternals::FatxFileEntry *> &entries);
    // The files to copy for a selection, folders expanded.
    std::vector<XboxInternals::FatxFileEntry *> filesBelow(const std::vector<XboxInternals::FatxFileEntry *> &selection);

    // After copying files to or from the drive.
    void updateSpace();
    // After restoring a backup onto the current drive.
    void reloadDrive();

private:
    EntryRow row(XboxInternals::FatxFileEntry &entry);
    QList<EntryRow> partitionRows(XboxInternals::FatxDrive &drive);
    void showHeader(XboxInternals::FatxDrive &drive);
    void showLocation();
    void reportFailure(const QString &title, const QString &message, std::exception_ptr error);

    IDeviceBrowserView &view;
    IUserPrompt &prompt;
    ITitleNameSource &titleNames;
    Pump pump;

    std::vector<XboxInternals::FatxDrive *> drives;
    XboxInternals::FatxDrive *drive = nullptr;
    FolderHistory history;
    std::vector<XboxInternals::FatxFileEntry *> shown;     // the folder's entries on screen
    QHash<XboxInternals::FatxDrive *, QString> driveNames;
    ContentLabels labels;
    bool friendly = false;
    bool loading = false;
};

} // namespace DeviceBrowsing
