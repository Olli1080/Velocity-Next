#include "device/ContentLabels.h"

#include "device/DriveContent.h"

#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <random>

namespace fs = std::filesystem;

namespace DeviceBrowsing
{

namespace
{
    // GPDs larger than this are not read for their name.
    constexpr u32 kMaxGpdSize = 0x4000000;

    std::string Upper(std::string text)
    {
        for (char &c : text)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return text;
    }

    std::string Key(const FatxFileEntry &file)
    {
        return Upper(file.path + file.name);
    }

    std::string HexTitleId(u32 titleId)
    {
        char text[9];
        std::snprintf(text, sizeof(text), "%08X", titleId);
        return text;
    }

    // Where "Content\E0000xxxxxxxxxxx" (a profile's folder) starts in `path`.
    size_t FindProfileFolder(const std::string &path)
    {
        const std::string upper = Upper(path);
        const std::string marker = "CONTENT\\E0000";
        for (size_t at = upper.find(marker); at != std::string::npos; at = upper.find(marker, at + 1))
        {
            const size_t digits = at + marker.size();
            if (digits + 11 > upper.size())
                break;
            bool hex = true;
            for (size_t i = digits; i < digits + 11; i++)
                hex = hex && std::isxdigit(static_cast<unsigned char>(upper[i]));
            if (hex)
                return at;
        }
        return std::string::npos;
    }

    // The title name of the first package of `titleId` in `directory`.
    bool ReadFirstPackage(FatxDrive &drive, FatxFileEntry &directory, const std::string &titleId,
            ContentLabel &label)
    {
        drive.GetChildFileEntries(&directory);
        for (size_t i = 0; i < directory.cachedFiles.size(); i++)
        {
            FatxFileEntry &package = directory.cachedFiles.at(i);
            if (IsDirectory(package) || package.nameLen == FATX_ENTRY_DELETED)
                continue;

            try
            {
                FatxIO io = drive.GetFatxIO(&package);
                StfsPackage stfs(&io);

                // the package's own title ID has to agree with the folder
                const bool matches = HexTitleId(stfs.metaData->titleID) == titleId &&
                        !stfs.metaData->titleName.empty();
                if (matches)
                {
                    label.name = stfs.metaData->titleName;
                    label.thumbnail = stfs.metaData->thumbnailImage;
                }

                stfs.Close();
                io.Close();
                if (matches)
                    return true;
            }
            catch (...)
            {
                // not a package, or a damaged one: try the next file
            }
        }
        return false;
    }

    // FileIO takes UTF-8 paths.
    std::string Utf8(const fs::path &path)
    {
        const std::u8string text = path.u8string();
        return std::string(text.begin(), text.end());
    }

    fs::path TempFile()
    {
        std::random_device random;
        char name[48];
        std::snprintf(name, sizeof(name), "velocity-%08X%08X.gpd", random(), random());
        return fs::temp_directory_path() / name;
    }
}

std::vector<std::string> TitleFolderCandidates(const std::string &parentPath, const std::string &titleId)
{
    std::vector<std::string> bases{parentPath};
    const size_t profile = FindProfileFolder(parentPath);
    if (profile != std::string::npos)
    {
        std::string shared = parentPath;
        shared.replace(profile, std::string("Content\\E0000").size() + 11, "Content\\0000000000000000");
        bases.push_back(shared);
    }

    // 5841xxxx titles (Xbox LIVE Arcade, Games on Demand) keep their packages
    // in 000D0000, retail titles in 00007000; 00080000 covers the rest.
    const std::vector<std::string> typeFolders = titleId.rfind("5841", 0) == 0 ?
            std::vector<std::string>{"000D0000", "00080000"} :
            std::vector<std::string>{"00007000", "00080000", "000D0000"};

    std::vector<std::string> candidates;
    for (const std::string &base : bases)
        for (const std::string &type : typeFolders)
            candidates.push_back(base + titleId + "\\" + type);
    return candidates;
}

const ContentLabel *ContentLabels::titleFolder(FatxDrive &drive, const FatxFileEntry &folder)
{
    const std::string titleId = Upper(folder.name);
    if (const ContentLabel *known = cachedTitle(titleId))
        return known;

    ContentLabel label;
    for (const std::string &candidate : TitleFolderCandidates(folder.path, titleId))
    {
        try
        {
            FatxFileEntry *directory = drive.GetFileEntry(candidate);
            if (directory != nullptr && IsDirectory(*directory) &&
                    ReadFirstPackage(drive, *directory, titleId, label))
                return &(titles[titleId] = std::move(label));
        }
        catch (...)
        {
            // an unreadable folder: try the next one
        }
    }
    return nullptr;
}

const ContentLabel *ContentLabels::dataFile(FatxDrive &drive, FatxFileEntry &file)
{
    if (const ContentLabel *known = cachedDataFile(file))
        return known;

    ContentLabel label;
    try
    {
        FatxIO io = drive.GetFatxIO(&file);
        StfsPackage stfs(&io);

        label.name = stfs.metaData->displayName;
        if (stfs.metaData->installerType == TitleUpdate)
            label.name += L" (TU" + std::to_wstring(stfs.metaData->installerVersion.build) + L")";
        label.thumbnail = stfs.metaData->thumbnailImage;

        stfs.Close();
        io.Close();
    }
    catch (...)
    {
        return nullptr;
    }

    if (label.name.empty())
        return nullptr;
    return &(dataFiles[Key(file)] = std::move(label));
}

const ContentLabel *ContentLabels::gpd(FatxDrive &drive, FatxFileEntry &file)
{
    const std::string key = Key(file);
    const auto known = gpds.find(key);
    if (known != gpds.end())
        return &known->second;

    ContentLabel label;
    const fs::path temp = TempFile();
    try
    {
        FatxIO io = drive.GetFatxIO(&file);
        const u64 size = io.Length();
        if (size > 0 && size <= kMaxGpdSize)
        {
            io.SaveFile(Utf8(temp));
            io.Close();

            GpdBase gpd(Utf8(temp));
            for (const StringEntry &string : gpd.strings)
            {
                if (!string.ws.empty())
                {
                    label.name = string.ws;
                    break;
                }
            }
            gpd.Close();
        }
    }
    catch (...)
    {
        label.name.clear();
    }

    std::error_code ignored;
    fs::remove(temp, ignored);

    if (label.name.empty())
        return nullptr;
    return &(gpds[key] = std::move(label));
}

const ContentLabel *ContentLabels::cachedTitle(const std::string &titleId) const
{
    const auto known = titles.find(Upper(titleId));
    return known != titles.end() ? &known->second : nullptr;
}

const ContentLabel *ContentLabels::cachedDataFile(const FatxFileEntry &file) const
{
    const auto known = dataFiles.find(Key(file));
    return known != dataFiles.end() ? &known->second : nullptr;
}

void ContentLabels::forget(const FatxFileEntry &file)
{
    dataFiles.erase(Key(file));
    gpds.erase(Key(file));
}

} // namespace DeviceBrowsing
