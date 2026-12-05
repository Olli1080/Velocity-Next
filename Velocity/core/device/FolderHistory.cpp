#include "device/FolderHistory.h"

#include <algorithm>

using namespace XboxInternals;

namespace DeviceBrowsing
{

void FolderHistory::visit(Location location)
{
    if (locations.empty() || !(current() == location))
        locations.push_back(location);
}

void FolderHistory::back()
{
    if (canGoBack())
        locations.pop_back();
}

void FolderHistory::forgetDrive(FatxDrive *drive)
{
    locations.erase(std::remove_if(locations.begin(), locations.end(),
            [drive](const Location &location) { return location.drive == drive; }), locations.end());

    // two visits of the same place may now be next to each other
    locations.erase(std::unique(locations.begin(), locations.end()), locations.end());
}

} // namespace DeviceBrowsing
