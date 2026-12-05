#pragma once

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
std::wstring ReadDriveName(XboxInternals::FatxDrive &drive);
std::wstring DefaultDriveName(XboxInternals::FatxDriveType type);

// The dashboard shows at most this many characters of a drive's name.
constexpr size_t kMaxDriveNameLength = 26;

struct DriveSpace
{
    u64 used = 0;
    u64 free = 0;
};

// Sums every partition; the first call per partition scans its chain map.
DriveSpace ReadDriveSpace(XboxInternals::FatxDrive &drive, const Pump &pump = {});

// The entries of `folder` that aren't deleted, in on-disk order. Reads the
// magic of each file when `readMagic` is set (for icons and "Open").
std::vector<XboxInternals::FatxFileEntry *> ListFolder(XboxInternals::FatxDrive &drive, XboxInternals::FatxFileEntry &folder, bool readMagic,
        const Pump &pump = {});

// The folders among them.
std::vector<XboxInternals::FatxFileEntry *> ListSubfolders(XboxInternals::FatxDrive &drive, XboxInternals::FatxFileEntry &folder);

// Every file in `selection`, folders replaced by the files below them.
std::vector<XboxInternals::FatxFileEntry *> CollectFiles(XboxInternals::FatxDrive &drive, const std::vector<XboxInternals::FatxFileEntry *> &selection);

bool IsDirectory(const XboxInternals::FatxFileEntry &entry);
// "Drive:\Partition\Folder\" for a folder, the full path for a file.
std::string FullPath(const XboxInternals::FatxFileEntry &entry);

} // namespace DeviceBrowsing
