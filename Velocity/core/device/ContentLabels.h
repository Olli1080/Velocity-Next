#pragma once

// Names for FATX entries read from the content on the drive, as GODspeed shows
// them: a title ID folder is named after a package of that title, a data file
// after its own header, a <title ID>.gpd after its first string. No Qt.

#include <XboxInternals/Fatx/FatxDrive.h>

#include <map>
#include <string>
#include <vector>

namespace DeviceBrowsing
{

struct ContentLabel
{
    std::wstring name;
    std::vector<u8> thumbnail;      // PNG from the package header; empty: none
};

// The folders that may hold packages of title `titleId` for a title folder in
// `parentPath` (e.g. "Drive:\Content\Content\E000012345678901\"), most likely
// first. A profile's folder is also looked up in the shared
// Content\0000000000000000 folder.
std::vector<std::string> TitleFolderCandidates(const std::string &parentPath, const std::string &titleId);

// Reads labels and remembers the ones it found; misses are looked up again.
class ContentLabels
{
public:
    // nullptr: nothing found.
    const ContentLabel *titleFolder(XboxInternals::FatxDrive &drive, const XboxInternals::FatxFileEntry &folder);
    const ContentLabel *dataFile(XboxInternals::FatxDrive &drive, XboxInternals::FatxFileEntry &file);
    const ContentLabel *gpd(XboxInternals::FatxDrive &drive, XboxInternals::FatxFileEntry &file);

    // The cached label of title `titleId`, if one was found.
    const ContentLabel *cachedTitle(const std::string &titleId) const;
    const ContentLabel *cachedDataFile(const XboxInternals::FatxFileEntry &file) const;

    // Drops what is known about `file`, after it was changed.
    void forget(const XboxInternals::FatxFileEntry &file);

private:
    std::map<std::string, ContentLabel> titles;     // by title ID
    std::map<std::string, ContentLabel> dataFiles;  // by upper-case path
    std::map<std::string, ContentLabel> gpds;       // by upper-case path
};

} // namespace DeviceBrowsing
