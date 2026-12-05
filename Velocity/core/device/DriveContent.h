#ifndef VELOCITY_CORE_DEVICE_DRIVECONTENT_H
#define VELOCITY_CORE_DEVICE_DRIVECONTENT_H

// Reading a FATX drive for the device viewer: its name, its space, folder
// listings and the files below a selection. No Qt.

#include <XboxInternals/Fatx/FatxDrive.h>

#include <functional>
#include <string>
#include <vector>

namespace DeviceBrowsing
{

// Called while a long read runs, so a GUI can keep painting.
using Pump = std::function<void()>;

// The name in Drive:\Content\name.txt, or "Hard Drive" / "Flash Drive".
std::wstring ReadDriveName(FatxDrive &drive);
std::wstring DefaultDriveName(FatxDriveType type);

// The dashboard shows at most this many characters of a drive's name.
constexpr size_t kMaxDriveNameLength = 26;

struct DriveSpace
{
    u64 used = 0;
    u64 free = 0;
};

// Sums every partition; the first call per partition scans its chain map.
DriveSpace ReadDriveSpace(FatxDrive &drive, const Pump &pump = {});

// The entries of `folder` that aren't deleted, in on-disk order. Reads the
// magic of each file when `readMagic` is set (for icons and "Open").
std::vector<FatxFileEntry *> ListFolder(FatxDrive &drive, FatxFileEntry &folder, bool readMagic,
        const Pump &pump = {});

// The folders among them.
std::vector<FatxFileEntry *> ListSubfolders(FatxDrive &drive, FatxFileEntry &folder);

// Every file in `selection`, folders replaced by the files below them.
std::vector<FatxFileEntry *> CollectFiles(FatxDrive &drive, const std::vector<FatxFileEntry *> &selection);

bool IsDirectory(const FatxFileEntry &entry);
// "Drive:\Partition\Folder\" for a folder, the full path for a file.
std::string FullPath(const FatxFileEntry &entry);

} // namespace DeviceBrowsing

#endif // VELOCITY_CORE_DEVICE_DRIVECONTENT_H
