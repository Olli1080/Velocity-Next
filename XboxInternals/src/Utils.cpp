#include <XboxInternals/Utils.h>

#include <XboxInternals/Hex.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <filesystem>
#include <random>

namespace fs = std::filesystem;


std::string Utils::NormalizeFilePath(std::string path, char cur_separater, char replacement_separator)
{
    for (u32 i = 0; i < path.length(); i++)
        if (path.at(i) == cur_separater)
            path.at(i) = replacement_separator;
    return path;
}


namespace
{
    // What the manipulator does to a stream: comparing it with std::uppercase
    // compares addresses, which differ between this library and its callers.
    bool IsUppercase(std::ios_base&(letterCase)(std::ios_base&))
    {
        std::ostringstream probe;
        letterCase(probe);
        return (probe.flags() & std::ios_base::uppercase) != 0;
    }
}


std::string Utils::ConvertToHexString(u8 *buffer, u32 len, std::ios_base&(letterCase)(std::ios_base&))
{
    std::string text = Hex::Bytes(buffer, len);
    if (!IsUppercase(letterCase))
        std::transform(text.begin(), text.end(), text.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}


std::string Utils::ConvertToHexString(u64 value, std::ios_base&(letterCase)(std::ios_base&))
{
    return IsUppercase(letterCase) ? Hex::Number(value) : Hex::LowerNumber(value);
}


std::string Utils::VersionToString(const Version& ver)
{
    return std::format("{}.{}.{}.{}", ver.major, ver.minor, ver.build, ver.revision);
}


std::vector<std::string> Utils::FilesInDirectory(std::string directoryPath)
{
    std::vector<std::string> toReturn;

    try {
        if (fs::exists(directoryPath) && fs::is_directory(directoryPath)) {
            for (const auto& entry : fs::directory_iterator(directoryPath)) {
                if (entry.is_regular_file()) {
                    toReturn.push_back(entry.path().string());
                }
            }
        } else {
            throw std::string("Utils: Error opening directory\n");
        }
    } catch (const fs::filesystem_error&) {
        throw std::string("Utils: Error opening directory\n");
    }

    return toReturn;
}


u64 Utils::RoundToNearestHex1000(u64 num)
{
    return (num + 0xFFF) & ~0xFFF;
}


bool Utils::CreateLocalDirectory(std::string filePath)
{
    try {
        return fs::create_directories(filePath);
    } catch (const fs::filesystem_error&) {
        return false;
    }
}


std::string Utils::GetTemporaryFileName()
{
    // The name has to be unique across processes too: a clock reading or
    // _tempnam() hands two programs started together the same file.
    std::random_device random;
    const fs::path directory = fs::temp_directory_path();
    fs::path tempPath;
    for (int attempt = 0; attempt < 16; ++attempt)
    {
        tempPath = directory / std::format("velocity_{:08X}{:08X}.tmp", random(), random());
        if (!fs::exists(tempPath))
            break;
    }
    return tempPath.string();
}


bool Utils::DeleteLocalFile(std::string path)
{
    try {
        return fs::remove(path);
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

bool Utils::IsSafeRelativePath(const std::string &relative)
{
    std::string normalized = relative;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    // On Windows a leading '/' is root-relative rather than absolute, so
    // is_absolute() alone would accept it.
    if (normalized.empty() || normalized.front() == '/')
        return false;

    std::filesystem::path candidate(normalized);
    if (candidate.is_absolute())
        return false;

    for (const auto &part : candidate)
    {
        const std::string name = part.string();
        if (name.empty() || name == "." || name == "..")
            return false;
        if (name.find(':') != std::string::npos ||
            name.find('\0') != std::string::npos)
            return false;
    }

    return true;
}

bool Utils::SafeJoin(const std::string &root, const std::string &relative, std::string &out)
{
    if (!IsSafeRelativePath(relative))
        return false;

    out = (std::filesystem::path(root) / std::filesystem::path(relative)).string();
    return true;
}
