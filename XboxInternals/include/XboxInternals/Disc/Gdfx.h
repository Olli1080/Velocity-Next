#pragma once

#include <XboxInternals/Flags.h>
#include <XboxInternals/Types.h>
#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/Gpd/XdbfDefinitions.h>
#include <iostream>
#include <vector>

namespace XboxInternals
{

struct GdfxHeader
{
    u8 magic[0x14];   // MICROSOFT*XBOX*MEDIA
    u32 rootSector;
    u32 rootSize;
    FileTime creationTime;
};

enum class GdfxDirentAttributes : u8
{
    ReadOnly = 0x01,
    Hidden = 0x02,
    System = 0x04,
    Directory = 0x10,
    Archive = 0x20,
    Device = 0x40,
    Normal = 0x80
};

template <>
struct EnableFlags<GdfxDirentAttributes> : std::true_type {};

struct GdfxFileEntry
{
    // in the file
    u32 unknown;
    u32 sector;
    u32 size;
    GdfxDirentAttributes attributes;
    u8 nameLen;
    std::string name;

    // extra stuff
    std::string filePath;
    std::vector<GdfxFileEntry> files;
    u32 address;
    u32 fileIndex;
    u32 magic;  // file type identifier (first 4 bytes)
};

// Read the GDFX header, seek io to position of header beforehand
void GdfxReadHeader(BaseIO *io, GdfxHeader *header);

// Read the next file entry in the listing, returns false on listing end
bool GdfxReadFileEntry(BaseIO *io, GdfxFileEntry *entry);

// Write a file entry back to the listing
void GdfxWriteFileEntry(BaseIO *io, GdfxFileEntry *entry);

// Order entries so directories come first
int DirectoryFirstCompareGdfxEntries(const GdfxFileEntry &a, const GdfxFileEntry &b);

} // namespace XboxInternals
