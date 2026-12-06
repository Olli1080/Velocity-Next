#pragma once

// Formats one FATX partition: writes the header, an empty cluster map and an
// empty root directory, in the layout FatxDrive reads (processBootSector).
//
// It works on a BaseIO that is not a device. A DeviceIO is refused on purpose:
// this class is developed and tested against image files, and formatting a
// real drive is a step the owner takes with a tool they trust. What is written
// beyond what FatxDrive needs to read the partition back (the header's fill
// bytes, the cluster map's first entry, the cluster size chosen for a size) is
// unconfirmed against a console-formatted drive; each such choice is a field
// of FatxFormatOptions or is named in the .cpp, so a comparison with a dump
// changes one place.

#include <XboxInternals/Export.h>
#include <XboxInternals/Fatx/FatxConstants.h>
#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/Types.h>

namespace XboxInternals
{

struct FatxFormatOptions
{
    // The partition ID in the header (offset 4). FatxDrive reads it and does
    // nothing with it; the console may check it.
    u32 partitionId = 0;

    // 0: FatxFormatter::DefaultSectorsPerCluster. Otherwise 2, 4, 8, 0x10,
    // 0x20, 0x40 or 0x80.
    u32 sectorsPerCluster = 0;

    // The cluster map has 4-byte entries even when 2 would do. FatxDrive does
    // this for the content partition of a flash drive (UsbOffsets::Data).
    bool forceFat32 = false;

    // What the header holds after the first 16 bytes. Unconfirmed: a console
    // may leave zeros or 0xFF.
    u8 headerFill = 0xFF;

    // The cluster map's first entry (the "media" entry). Unconfirmed; FatxDrive
    // only needs it not to be free. Stored as the 32-bit value; with 2-byte
    // entries its low 16 bits are written.
    u32 mediaEntry = 0xFFFFFFF8;
};

// The numbers FatxDrive derives from a partition's header and size, so a
// caller (and a test) can see what a format will produce.
struct FatxLayout
{
    u32 sectorsPerCluster = 0;
    u32 clusterSize = 0;
    u32 entrySize = 0;          // FAT16 or FAT32: bytes per cluster map entry
    u64 chainMapSize = 0;       // bytes, a multiple of 0x1000
    u64 clusterStart = 0;       // offset of cluster 1 from the partition's start
    u32 clusterCount = 0;       // clusters that hold data
};

class XBOXINTERNALS_EXPORT FatxFormatter
{
public:
    // 16 KiB clusters, raised to the next valid size when the partition would
    // have too many clusters for the file system.
    static u32 DefaultSectorsPerCluster(u64 partitionSize);

    // Throws Error when the partition cannot hold a file system of this shape
    // (size not a whole number of sectors, bad cluster size, too small, too
    // many clusters, 2-byte entries needed for a size that does not fit them).
    static FatxLayout ComputeLayout(u64 partitionSize, const FatxFormatOptions &options);

    // Writes the partition at `address` of `io`, `size` bytes long. The data
    // area past the root directory is not touched (a quick format).
    // Throws Error for a bad layout or when `io` is a DeviceIO.
    static FatxLayout FormatPartition(BaseIO &io, u64 address, u64 size, const FatxFormatOptions &options = {});
};

} // namespace XboxInternals
