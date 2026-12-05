#ifndef VELOCITY_CORE_DEVICE_FATXPATHS_H
#define VELOCITY_CORE_DEVICE_FATXPATHS_H

// Paths typed into the device viewer's path box. No Qt.

#include <string>
#include <vector>

namespace DeviceBrowsing
{

struct TypedPath
{
    enum Kind
    {
        DriveRoot,          // "Drive:" or "Drive:\": the partition list
        Location,           // `path` is the location to look up
        NotFatx,            // doesn't start with "Drive:\"
        UnknownPartition,   // no partition of that name
    };

    Kind kind = NotFatx;
    // For Location: the path with "Drive:" and the partition spelled as the
    // drive reports them, backslashes only, no trailing backslash.
    std::string path;
};

// `text` as typed: surrounding spaces and forward slashes are fine, and
// "drive:" and the partition name may use any case.
TypedPath ParseTypedPath(const std::string &text, const std::vector<std::string> &partitionNames);

} // namespace DeviceBrowsing

#endif // VELOCITY_CORE_DEVICE_FATXPATHS_H
