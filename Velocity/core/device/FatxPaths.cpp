#include "device/FatxPaths.h"

#include <XboxInternals/AsciiCase.h>
#include <XboxInternals/Fatx/FatxDrive.h>

#include <algorithm>
#include <cctype>

using namespace XboxInternals;

namespace DeviceBrowsing
{

namespace
{
    constexpr const char *kDrivePrefix = "Drive:\\";

    std::string Trimmed(const std::string &text)
    {
        const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
        const auto first = std::find_if_not(text.begin(), text.end(), space);
        const auto last = std::find_if_not(text.rbegin(), text.rend(), space).base();
        return first < last ? std::string(first, last) : std::string();
    }
}

TypedPath ParseTypedPath(const std::string &text, const std::vector<std::string> &partitionNames)
{
    std::string path = Trimmed(text);
    std::replace(path.begin(), path.end(), '/', '\\');

    // collapse repeated separators, then drop a trailing one
    path.erase(std::unique(path.begin(), path.end(),
            [](char a, char b) { return a == '\\' && b == '\\'; }), path.end());

    TypedPath result;
    if (path.size() <= 7 && AsciiCase::StartsWith(kDrivePrefix, path) && path.size() >= 6)
    {
        // "Drive:" or "Drive:\"
        result.kind = TypedPath::Kind::DriveRoot;
        return result;
    }
    if (!AsciiCase::StartsWith(path, kDrivePrefix))
        return result;

    if (path.back() == '\\')
        path.pop_back();

    // FatxDrive compares the "Drive:\" prefix exactly and the partition name
    // with ==; spell both the way the drive does.
    const std::string rest = path.substr(7);
    const size_t separator = rest.find('\\');
    const std::string partition = rest.substr(0, separator);

    for (const std::string &name : partitionNames)
    {
        if (FatxDrive::NamesEqual(name, partition))
        {
            result.kind = TypedPath::Kind::Location;
            result.path = kDrivePrefix + name;
            if (separator != std::string::npos)
                result.path += rest.substr(separator);
            return result;
        }
    }

    result.kind = TypedPath::Kind::UnknownPartition;
    return result;
}

} // namespace DeviceBrowsing
