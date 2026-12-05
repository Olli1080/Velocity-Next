#include "device/FatxPaths.h"

#include <XboxInternals/Fatx/FatxDrive.h>

#include <algorithm>
#include <cctype>

namespace DeviceBrowsing
{

namespace
{
    constexpr const char *kDrivePrefix = "Drive:\\";

    bool StartsWithNoCase(const std::string &text, const std::string &prefix)
    {
        if (text.size() < prefix.size())
            return false;
        for (size_t i = 0; i < prefix.size(); i++)
            if (std::tolower(static_cast<unsigned char>(text[i])) !=
                    std::tolower(static_cast<unsigned char>(prefix[i])))
                return false;
        return true;
    }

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
    if (path.size() <= 7 && StartsWithNoCase(kDrivePrefix, path) && path.size() >= 6)
    {
        // "Drive:" or "Drive:\"
        result.kind = TypedPath::DriveRoot;
        return result;
    }
    if (!StartsWithNoCase(path, kDrivePrefix))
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
            result.kind = TypedPath::Location;
            result.path = kDrivePrefix + name;
            if (separator != std::string::npos)
                result.path += rest.substr(separator);
            return result;
        }
    }

    result.kind = TypedPath::UnknownPartition;
    return result;
}

} // namespace DeviceBrowsing
