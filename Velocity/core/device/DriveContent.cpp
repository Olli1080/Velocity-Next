#include "device/DriveContent.h"

#include <XboxInternals/IO/FatxIO.h>

using namespace XboxInternals;

namespace DeviceBrowsing
{

namespace
{
    void PumpCallback(void *arg, bool)
    {
        const Pump &pump = *static_cast<const Pump *>(arg);
        if (pump)
            pump();
    }

    void Collect(FatxDrive &drive, FatxFileEntry &entry, std::vector<FatxFileEntry *> &files)
    {
        if (!IsDirectory(entry))
        {
            files.push_back(&entry);
            return;
        }

        drive.GetChildFileEntries(&entry);
        for (size_t i = 0; i < entry.cachedFiles.size(); i++)
            if (entry.cachedFiles.at(i).nameLen != FATX_ENTRY_DELETED)
                Collect(drive, entry.cachedFiles.at(i), files);
    }
}

bool IsDirectory(const FatxFileEntry &entry)
{
    return XboxInternals::HasFlag(entry.fileAttributes, FatxDirentAttributes::Directory);
}

std::string FullPath(const FatxFileEntry &entry)
{
    // a partition's root is named after the partition and has path "Drive:\"
    std::string path = entry.path + entry.name;
    if (IsDirectory(entry))
        path += "\\";
    return path;
}

std::wstring DefaultDriveName(FatxDriveType type)
{
    return type == FatxDriveType::HardDrive ? L"Hard Drive" : L"Flash Drive";
}

std::wstring ReadDriveName(FatxDrive &drive)
{
    std::wstring name = DefaultDriveName(drive.GetFatxDriveType());

    FatxFileEntry *nameEntry = drive.GetFileEntry("Drive:\\Content\\name.txt");
    if (nameEntry == nullptr || nameEntry->fileSize < 4)
        return name;

    FatxIO file = drive.GetFatxIO(nameEntry);
    file.SetPosition(0);

    // the dashboard writes a byte order mark first
    if (file.ReadWord() == 0xFEFF)
    {
        const u32 characters = nameEntry->fileSize > 0x36 ? kMaxDriveNameLength :
                (nameEntry->fileSize - 2) / 2;
        name = file.ReadWString(characters);
    }
    return name;
}

DriveSpace ReadDriveSpace(FatxDrive &drive, const Pump &pump)
{
    u64 total = 0;
    u64 free = 0;
    for (Partition *partition : drive.GetPartitions())
    {
        free += drive.GetFreeMemory(partition, PumpCallback, const_cast<Pump *>(&pump));
        total += static_cast<u64>(partition->clusterCount) * partition->clusterSize;
    }
    return { total > free ? total - free : 0, free };
}

std::vector<FatxFileEntry *> ListFolder(FatxDrive &drive, FatxFileEntry &folder, bool readMagic,
        const Pump &pump)
{
    drive.GetChildFileEntries(&folder, PumpCallback, const_cast<Pump *>(&pump));

    std::vector<FatxFileEntry *> entries;
    for (size_t i = 0; i < folder.cachedFiles.size(); i++)
    {
        FatxFileEntry &entry = folder.cachedFiles.at(i);
        if (entry.nameLen == FATX_ENTRY_DELETED)
            continue;
        if (readMagic && !IsDirectory(entry))
            drive.GetFileEntryMagic(&entry);
        entries.push_back(&entry);
    }
    return entries;
}

std::vector<FatxFileEntry *> ListSubfolders(FatxDrive &drive, FatxFileEntry &folder)
{
    std::vector<FatxFileEntry *> folders;
    for (FatxFileEntry *entry : ListFolder(drive, folder, false))
        if (IsDirectory(*entry))
            folders.push_back(entry);
    return folders;
}

std::vector<FatxFileEntry *> CollectFiles(FatxDrive &drive, const std::vector<FatxFileEntry *> &selection)
{
    std::vector<FatxFileEntry *> files;
    for (FatxFileEntry *entry : selection)
        Collect(drive, *entry, files);
    return files;
}

} // namespace DeviceBrowsing
