#ifndef VELOCITY_CORE_DEVICE_FOLDERHISTORY_H
#define VELOCITY_CORE_DEVICE_FOLDERHISTORY_H

// Where the device viewer's back button goes. No Qt.

#include <XboxInternals/Fatx/FatxDrive.h>

#include <vector>

namespace DeviceBrowsing
{

// A drive's partition list (folder null) or a folder on it.
struct Location
{
    FatxDrive *drive = nullptr;
    FatxFileEntry *folder = nullptr;

    bool isPartitionList() const { return folder == nullptr; }
    bool operator==(const Location &other) const
    {
        return drive == other.drive && folder == other.folder;
    }
};

class FolderHistory
{
public:
    // Forgets everything; nothing is shown.
    void clear() { locations.clear(); }

    // Moves to `location`; staying put adds nothing.
    void visit(Location location);

    bool empty() const { return locations.empty(); }
    // Only valid while not empty().
    const Location &current() const { return locations.back(); }

    bool canGoBack() const { return locations.size() > 1; }
    // Where back() goes; only valid while canGoBack().
    const Location &previous() const { return locations[locations.size() - 2]; }
    // Drops the current location, once the previous one is shown.
    void back();

    // Drops every location on `drive` (it was restored or removed).
    void forgetDrive(FatxDrive *drive);

private:
    std::vector<Location> locations;
};

} // namespace DeviceBrowsing

#endif // VELOCITY_CORE_DEVICE_FOLDERHISTORY_H
