#include "device/DeviceBrowserPresenter.h"

#include "UserPrompt.h"
#include "device/ContentNames.h"
#include "device/FatxPaths.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <algorithm>
#include <exception>

using namespace XboxInternals;

namespace DeviceBrowsing
{

namespace
{
    // Rows built between two pumps of the event loop.
    constexpr size_t kRowsPerPump = 25;

    QString Describe(std::exception_ptr error)
    {
        try
        {
            std::rethrow_exception(error);
        }
        catch (const XboxInternals::Error &message)
        {
            return QString::fromUtf8(message.what());
        }
        catch (const std::exception &e)
        {
            return QString::fromUtf8(e.what());
        }
        catch (...)
        {
            return "Unknown error.";
        }
    }

    QByteArray Bytes(const std::vector<u8> &data)
    {
        return QByteArray(reinterpret_cast<const char *>(data.data()), static_cast<qsizetype>(data.size()));
    }

    QString PathText(const Location &location)
    {
        return location.isPartitionList() ? QString("Drive:\\") :
                QString::fromStdString(FullPath(*location.folder));
    }

    void RemovePump(void *arg)
    {
        const Pump &pump = *static_cast<const Pump *>(arg);
        if (pump)
            pump();
    }
}

DeviceBrowserPresenter::DeviceBrowserPresenter(IDeviceBrowserView &view, IUserPrompt &prompt,
        ITitleNameSource &titleNames, Pump pump) :
    view(view), prompt(prompt), titleNames(titleNames), pump(std::move(pump))
{
}

void DeviceBrowserPresenter::setDrives(const std::vector<FatxDrive *> &newDrives)
{
    drives = newDrives;
    drive = nullptr;
    history.clear();
    shown.clear();
    driveNames.clear();

    QList<DriveRow> rows;
    for (FatxDrive *each : drives)
    {
        DriveRow row;
        row.drive = each;
        row.harddrive = each->GetFatxDriveType() == FatxDriveType::HardDrive;
        try
        {
            row.name = QString::fromStdWString(ReadDriveName(*each));
        }
        catch (...)
        {
            row.name = QString::fromStdWString(DefaultDriveName(each->GetFatxDriveType()));
        }
        driveNames.insert(each, row.name);

        for (Partition *partition : each->GetPartitions())
            row.partitions.append({partition, QString::fromStdString(partition->name), partition->size});
        rows.append(row);
    }
    view.showDrives(rows);

    if (!drives.empty())
    {
        view.setBusy(true, false);
        showPartitions(drives.front());
        view.setBusy(false, false);
    }
}

FatxDrive *DeviceBrowserPresenter::currentDrive() const
{
    return drive;
}

FatxFileEntry *DeviceBrowserPresenter::currentFolder() const
{
    return history.empty() ? nullptr : history.current().folder;
}

void DeviceBrowserPresenter::showHeader(FatxDrive &target)
{
    DriveHeader header;
    header.drive = &target;
    header.name = driveNames.value(&target);
    header.harddrive = target.GetFatxDriveType() == FatxDriveType::HardDrive;
    try
    {
        const DriveSpace space = ReadDriveSpace(target, pump);
        header.used = space.used;
        header.free = space.free;
    }
    catch (...)
    {
        // the header still names the drive; the chart stays empty
    }
    view.showDriveHeader(header);
}

QList<EntryRow> DeviceBrowserPresenter::partitionRows(FatxDrive &target)
{
    QList<EntryRow> rows;
    for (Partition *partition : target.GetPartitions())
    {
        EntryRow row;
        row.entry = &partition->root;
        row.partition = partition;
        row.name = QString::fromStdString(partition->name);
        row.directory = true;
        row.size = partition->size;
        rows.append(row);
    }
    return rows;
}

EntryRow DeviceBrowserPresenter::row(FatxFileEntry &entry)
{
    EntryRow result;
    result.entry = &entry;
    result.directory = IsDirectory(entry);
    result.size = result.directory ? 0 : entry.fileSize;

    const MSTime created = DWORDToMSTime(entry.creationDate);
    result.created = QDate(created.year, created.month, created.monthDay);

    result.name = displayName(entry);
    if (friendly)
    {
        // the cover of what displayName() just read
        const ContentLabel *label = nullptr;
        if (result.directory && ContentNames::IsTitleId(entry.name))
            label = labels.cachedTitle(entry.name);
        else if (!result.directory && ContentNames::IsDataFile(entry.name))
            label = labels.cachedDataFile(entry);
        if (label != nullptr)
            result.thumbnail = Bytes(label->thumbnail);
    }
    return result;
}

QString DeviceBrowserPresenter::displayName(FatxFileEntry &entry)
{
    const bool directory = IsDirectory(entry);
    FatxDrive *owner = entry.partition != nullptr && entry.partition->drive != nullptr ?
            entry.partition->drive : drive;
    const QString raw = QString::fromStdString(entry.name);

    if (friendly && owner != nullptr)
    {
        if (directory && ContentNames::IsTitleId(entry.name))
        {
            QString title;
            if (const ContentLabel *label = labels.titleFolder(*owner, entry))
                title = QString::fromStdWString(label->name);
            if (title.isEmpty())
                title = titleNames.cachedTitleName(raw.toUpper());
            if (title.isEmpty())
                titleNames.requestTitleName(raw.toUpper());
            if (!title.isEmpty())
                return title + " (" + raw + ")";
        }

        // <title ID>.gpd files carry the game's name in their first string
        if (!directory && ContentNames::IsTitleIdFile(entry.name))
            if (const ContentLabel *label = labels.gpd(*owner, entry))
                return QString::fromStdWString(label->name) + " (" + raw + ")";

        // title updates and other data files carry their own name
        if (!directory && ContentNames::IsDataFile(entry.name))
            if (const ContentLabel *label = labels.dataFile(*owner, entry))
                return QString::fromStdWString(label->name) + " (" + raw + ")";
    }

    return ContentNames::Display(entry.name, directory, friendly);
}

void DeviceBrowserPresenter::showLocation()
{
    view.setBackEnabled(history.canGoBack());
}

void DeviceBrowserPresenter::showPartitions(FatxDrive *target)
{
    if (target == nullptr || loading)
        return;

    drive = target;
    showHeader(*target);
    shown.clear();
    view.showEntries(partitionRows(*target));
    view.showPath("Drive:\\");
    history.visit({target, nullptr});
    showLocation();
}

bool DeviceBrowserPresenter::openFolder(FatxFileEntry *folder, bool reveal)
{
    if (folder == nullptr || loading || !IsDirectory(*folder) || folder->partition == nullptr)
        return false;

    FatxDrive *owner = folder->partition->drive;
    loading = true;
    view.setBusy(true, false);

    std::vector<FatxFileEntry *> entries;
    QList<EntryRow> rows;
    try
    {
        if (owner != drive)
        {
            drive = owner;
            showHeader(*owner);
        }

        entries = ListFolder(*owner, *folder, true, pump);
        for (size_t i = 0; i < entries.size(); i++)
        {
            rows.append(row(*entries[i]));
            if (i % kRowsPerPump == kRowsPerPump - 1 && pump)
                pump();
        }
    }
    catch (...)
    {
        loading = false;
        view.setBusy(false, false);
        reportFailure("Problem Loading", "The folder failed to load.", std::current_exception());
        return false;
    }

    shown = std::move(entries);
    view.showEntries(rows);
    view.showPath(QString::fromStdString(FullPath(*folder)));
    loading = false;
    view.setBusy(false, false);

    history.visit({owner, folder});
    showLocation();
    if (reveal)
        view.revealLocation(history.current());
    return true;
}

void DeviceBrowserPresenter::goBack()
{
    if (!history.canGoBack() || loading)
        return;

    const Location target = history.previous();
    if (target.isPartitionList())
    {
        history.back();
        drive = target.drive;
        showHeader(*target.drive);
        shown.clear();
        view.showEntries(partitionRows(*target.drive));
        view.showPath("Drive:\\");
        view.revealLocation(target);
        showLocation();
        return;
    }

    // openFolder() adds the folder again, so it goes from the history first
    const FolderHistory before = history;
    history.back();
    history.back();
    if (!openFolder(target.folder, true))
    {
        // still showing where we were
        history = before;
        showLocation();
    }
}

void DeviceBrowserPresenter::openTypedPath(const QString &typed)
{
    if (loading)
        return;

    const QString shownPath = history.empty() ? QString() : PathText(history.current());
    const auto fail = [&](const QString &message)
    {
        prompt.showError("Error", message);
        view.showPath(shownPath);
    };

    if (drive == nullptr)
    {
        fail("No device is selected.");
        return;
    }

    QString text = typed.trimmed();
    text.replace('/', '\\');

    std::vector<std::string> partitionNames;
    for (Partition *partition : drive->GetPartitions())
        partitionNames.push_back(partition->name);

    const TypedPath path = ParseTypedPath(text.toStdString(), partitionNames);
    switch (path.kind)
    {
        case TypedPath::Kind::DriveRoot:
            showPartitions(drive);
            view.revealLocation(history.current());
            return;
        case TypedPath::Kind::NotFatx:
            fail("Velocity needs a FATX path such as Drive:\\Content\\...");
            return;
        case TypedPath::Kind::UnknownPartition:
            fail("Velocity can't find " + text + ". Check the spelling and try again.");
            return;
        case TypedPath::Kind::Location:
            break;
    }

    try
    {
        FatxFileEntry *folder = drive->GetFileEntry(path.path);
        if (folder == nullptr)
        {
            fail("Velocity can't find " + text + ". Check the spelling and try again.");
            return;
        }
        if (!IsDirectory(*folder))
        {
            fail(text + " is not a folder.");
            return;
        }
        if (!openFolder(folder, true))
            view.showPath(shownPath);
    }
    catch (...)
    {
        reportFailure("Problem Loading", "The folder failed to load.", std::current_exception());
        view.showPath(shownPath);
    }
}

void DeviceBrowserPresenter::refresh()
{
    if (history.empty() || loading)
        return;

    const Location location = history.current();
    if (location.isPartitionList())
        showPartitions(location.drive);
    else
        openFolder(location.folder, false);
}

void DeviceBrowserPresenter::setFriendlyNames(bool enabled)
{
    if (friendly == enabled)
        return;
    friendly = enabled;
    refresh();
}

void DeviceBrowserPresenter::refreshNames()
{
    if (loading)
        return;
    for (FatxFileEntry *entry : shown)
        view.updateEntry(row(*entry));
}

void DeviceBrowserPresenter::forgetLabel(const FatxFileEntry &file)
{
    labels.forget(file);
}

QList<EntryRow> DeviceBrowserPresenter::subfolders(FatxFileEntry &folder)
{
    QList<EntryRow> rows;
    if (folder.partition == nullptr || folder.partition->drive == nullptr)
        return rows;

    try
    {
        for (FatxFileEntry *entry : ListSubfolders(*folder.partition->drive, folder))
            rows.append(row(*entry));
    }
    catch (...)
    {
        reportFailure("Problem Loading", "The folder failed to load.", std::current_exception());
    }
    return rows;
}

void DeviceBrowserPresenter::renameDrive(const QString &name)
{
    if (drive == nullptr || name == driveNames.value(drive))
        return;

    try
    {
        drive->SetDriveName(name.toStdWString());
    }
    catch (...)
    {
        showHeader(*drive);     // puts the old name back
        reportFailure("Problem Renaming", "The drive could not be renamed.", std::current_exception());
        return;
    }

    driveNames.insert(drive, name);
    view.showDriveName(drive, name);
}

void DeviceBrowserPresenter::createFolder()
{
    FatxFileEntry *folder = currentFolder();
    if (folder == nullptr || drive == nullptr)
        return;

    const QString name = view.askFolderName();
    if (name.isEmpty())
        return;
    if (!FatxDrive::ValidFileName(name.toStdString()))
    {
        prompt.showError("Invalid Filename", "The inputted name is invalid.");
        return;
    }

    try
    {
        FatxFileEntry *created = drive->CreateFolder(folder, name.toStdString());
        shown.push_back(created);
        view.appendEntry(row(*created));
        updateSpace();
    }
    catch (...)
    {
        reportFailure("Problem", "The operation failed.", std::current_exception());
    }
}

void DeviceBrowserPresenter::renameEntry(FatxFileEntry *entry)
{
    FatxFileEntry *folder = currentFolder();
    if (entry == nullptr || folder == nullptr || drive == nullptr)
        return;

    const std::string current = entry->name;
    std::string name;
    bool invalid = false;
    for (;;)
    {
        const QString answer = view.askEntryName(QString::fromStdString(current), invalid);
        if (answer.isEmpty())
            return;

        name = answer.toStdString();
        if (name == current)
            return;

        // another entry may not have the name; changing only its case is fine
        const bool taken = !FatxDrive::NamesEqual(name, current) && drive->FileExists(folder, name);
        if (FatxDrive::ValidFileName(name) && !taken)
            break;
        invalid = true;
    }

    try
    {
        labels.forget(*entry);
        entry->name = name;
        FatxIO io = drive->GetFatxIO(entry);
        io.WriteEntryToDisk();
    }
    catch (...)
    {
        entry->name = current;
        reportFailure("Problem", "The operation failed.", std::current_exception());
        return;
    }
    view.updateEntry(row(*entry));
}

void DeviceBrowserPresenter::deleteEntries(const std::vector<FatxFileEntry *> &entries)
{
    if (entries.empty() || drive == nullptr || currentFolder() == nullptr)
        return;

    view.setBusy(true, true);
    try
    {
        for (FatxFileEntry *entry : entries)
        {
            drive->RemoveFile(entry, RemovePump, &pump);
            shown.erase(std::remove(shown.begin(), shown.end(), entry), shown.end());
            view.removeEntry(entry);
            updateSpace();
            if (pump)
                pump();
        }
    }
    catch (...)
    {
        view.setBusy(false, true);
        reportFailure("Problem", "The operation failed.", std::current_exception());
        return;
    }
    view.setBusy(false, true);
}

std::vector<FatxFileEntry *> DeviceBrowserPresenter::filesBelow(const std::vector<FatxFileEntry *> &selection)
{
    if (selection.empty() || selection.front()->partition == nullptr)
        return {};
    return CollectFiles(*selection.front()->partition->drive, selection);
}

void DeviceBrowserPresenter::updateSpace()
{
    if (drive != nullptr)
        showHeader(*drive);
}

void DeviceBrowserPresenter::reloadDrive()
{
    if (drive == nullptr)
        return;

    QString name;
    try
    {
        name = QString::fromStdWString(ReadDriveName(*drive));
    }
    catch (...)
    {
        name = QString::fromStdWString(DefaultDriveName(drive->GetFatxDriveType()));
    }
    driveNames.insert(drive, name);
    view.showDriveName(drive, name);

    // the folders shown before may be gone
    history.forgetDrive(drive);
    showPartitions(drive);
    view.revealLocation(history.current());
    prompt.showStatus("Successfully reloaded storage device");
}

void DeviceBrowserPresenter::reportFailure(const QString &title, const QString &message,
        std::exception_ptr error)
{
    prompt.showWarning(title, message + "\n\n" + Describe(error));
}

} // namespace DeviceBrowsing
