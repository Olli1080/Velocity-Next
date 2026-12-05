#pragma once

#include <XboxInternals/Types.h>
#include <XboxInternals/Export.h>
#include <XboxInternals/Stfs/StfsConstants.h>

#include <filesystem>
#include <string>
#include <stdexcept>
#include <string_view>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <vector>

namespace XboxInternals
{

namespace Utils
{
    // Paths held in a std::string are UTF-8 everywhere in XboxInternals (the
    // GUI passes QString::toStdString). These convert to and from
    // std::filesystem::path without the Windows ANSI code page, which would
    // garble or reject anything outside it; on POSIX the bytes pass unchanged.
    // Both throw XboxInternals::Error: Utf8ToPath if the text is not UTF-8
    // (only on Windows; POSIX paths are bytes), PathToUtf8 if a Windows name
    // is not valid UTF-16.
    std::filesystem::path XBOXINTERNALS_EXPORT Utf8ToPath(std::string_view utf8);
    std::string XBOXINTERNALS_EXPORT PathToUtf8(const std::filesystem::path &path);

    std::string XBOXINTERNALS_EXPORT NormalizeFilePath(std::string path, char cur_separater='/', char replacement_separator='\\');

    std::string XBOXINTERNALS_EXPORT ConvertToHexString(u8 *buffer, u32 len, std::ios_base&(letterCase)(std::ios_base&) = std::uppercase);
    std::string XBOXINTERNALS_EXPORT ConvertToHexString(u64 value, std::ios_base&(letterCase)(std::ios_base&) = std::uppercase);

    std::string XBOXINTERNALS_EXPORT VersionToString(const Version& ver);

    std::vector<std::string> FilesInDirectory(std::string directoryPath);

    u64 RoundToNearestHex1000(u64 num);

    bool CreateLocalDirectory(std::string filePath);

    std::string GetTemporaryFileName();

    bool DeleteLocalFile(std::string path);

    // True when `relative` is a non-empty relative path with no "."/".."
    // component, drive/ADS separator or NUL. Backslashes are separators.
    bool XBOXINTERNALS_EXPORT IsSafeRelativePath(const std::string &relative);

    // Join `root` with a validated relative path. False when the path is unsafe.
    bool XBOXINTERNALS_EXPORT SafeJoin(const std::string &root, const std::string &relative,
            std::string &out);
}

} // namespace XboxInternals
