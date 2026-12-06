#include <XboxInternals/Fatx/FatxFormatter.h>

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/DeviceIO.h>
#include <XboxInternals/Utils.h>

#include <algorithm>
#include <vector>

namespace XboxInternals
{

namespace
{
    constexpr u64 kWriteChunk = 0x100000;

    bool ValidSectorsPerCluster(u32 value)
    {
        switch (value)
        {
        case 0x2:
        case 0x4:
        case 0x8:
        case 0x10:
        case 0x20:
        case 0x40:
        case 0x80:
            return true;
        default:
            return false;
        }
    }

    void PutBig32(u8 *at, u32 value)
    {
        at[0] = static_cast<u8>(value >> 24);
        at[1] = static_cast<u8>(value >> 16);
        at[2] = static_cast<u8>(value >> 8);
        at[3] = static_cast<u8>(value);
    }

    void PutBig16(u8 *at, u16 value)
    {
        at[0] = static_cast<u8>(value >> 8);
        at[1] = static_cast<u8>(value);
    }

    void WriteRepeated(BaseIO &io, u64 address, u64 bytes, u8 value)
    {
        std::vector<u8> chunk(static_cast<size_t>(std::min(bytes, kWriteChunk)), value);
        io.SetPosition(address);
        for (u64 left = bytes; left > 0;)
        {
            const u32 now = static_cast<u32>(std::min<u64>(left, chunk.size()));
            io.WriteBytes(chunk.data(), now);
            left -= now;
        }
    }
}

u32 FatxFormatter::DefaultSectorsPerCluster(u64 partitionSize)
{
    // The first size whose cluster count fits the file system. 16 KiB is what
    // the drives this project has seen use; larger partitions are unconfirmed.
    for (u32 sectors = 0x20; sectors <= 0x80; sectors *= 2)
    {
        const u64 clusters = partitionSize / (static_cast<u64>(sectors) * FATX_SECTOR_SIZE);
        if (clusters < FAT_CLUSTER_RESERVED)
            return sectors;
    }
    return 0x80;
}

FatxLayout FatxFormatter::ComputeLayout(u64 partitionSize, const FatxFormatOptions &options)
{
    FatxLayout layout;
    layout.sectorsPerCluster = options.sectorsPerCluster != 0 ? options.sectorsPerCluster : DefaultSectorsPerCluster(partitionSize);
    if (!ValidSectorsPerCluster(layout.sectorsPerCluster))
        throw Error("FATX format: the sectors per cluster must be 2, 4, 8, 0x10, 0x20, 0x40 or 0x80.");
    if (partitionSize % FATX_SECTOR_SIZE != 0)
        throw Error("FATX format: the partition size must be a whole number of sectors.");

    layout.clusterSize = layout.sectorsPerCluster * FATX_SECTOR_SIZE;

    // The same arithmetic as FatxDrive::processBootSector, which reads this back.
    const u64 totalClusters = partitionSize / layout.clusterSize + 1;
    layout.entrySize = (options.forceFat32 || totalClusters >= FAT_CLUSTER16_RESERVED) ? FAT32 : FAT16;
    // A media entry that reads as free would hand out cluster 0 (as many bytes as the map's entries hold).
    if ((layout.entrySize == FAT32 ? options.mediaEntry : (options.mediaEntry & 0xFFFF)) == 0)
        throw Error("FATX format: the media entry must not read as a free cluster.");
    layout.chainMapSize = Utils::RoundToNearestHex1000(totalClusters * layout.entrySize);
    if (partitionSize <= FATX_HEADER_SIZE + layout.chainMapSize)
        throw Error("FATX format: the partition is too small for its header and cluster map.");

    const u64 clusters = (partitionSize - FATX_HEADER_SIZE - layout.chainMapSize) / layout.clusterSize;
    if (clusters >= FAT_CLUSTER_RESERVED)
        throw Error("FATX format: the partition has more clusters than the file system can address.");
    if (clusters < 1)
        throw Error("FATX format: the partition has no room for the root directory.");

    layout.clusterCount = static_cast<u32>(clusters);
    layout.clusterStart = FATX_HEADER_SIZE + layout.chainMapSize;
    return layout;
}

FatxLayout FatxFormatter::FormatPartition(BaseIO &io, u64 address, u64 size, const FatxFormatOptions &options)
{
    if (dynamic_cast<DeviceIO *>(&io) != nullptr)
        throw Error("FATX format: refusing a device; this formats image files only.");

    const FatxLayout layout = ComputeLayout(size, options);

    // The header: magic, partition ID, sectors per cluster and the root
    // directory's cluster (always 1), big-endian, then the fill.
    std::vector<u8> header(FATX_HEADER_SIZE, options.headerFill);
    PutBig32(&header[0], static_cast<u32>(FATX_MAGIC));
    PutBig32(&header[4], options.partitionId);
    PutBig32(&header[8], layout.sectorsPerCluster);
    PutBig32(&header[12], 1);
    io.SetPosition(address);
    io.WriteBytes(header.data(), static_cast<u32>(header.size()));

    // The cluster map: every cluster free but the first entry (the media
    // marker) and cluster 1, the root directory, which ends its own chain.
    const u64 chainMap = address + FATX_HEADER_SIZE;
    WriteRepeated(io, chainMap, layout.chainMapSize, 0);
    u8 entries[8] = {};
    if (layout.entrySize == FAT32)
    {
        PutBig32(&entries[0], options.mediaEntry);
        PutBig32(&entries[4], FAT_CLUSTER_LAST);
    }
    else
    {
        PutBig16(&entries[0], static_cast<u16>(options.mediaEntry));
        PutBig16(&entries[2], FAT_CLUSTER16_LAST);
    }
    io.SetPosition(chainMap);
    io.WriteBytes(entries, 2 * layout.entrySize);

    // The root directory holds no entries: a directory's free space reads as 0xFF.
    WriteRepeated(io, address + layout.clusterStart, layout.clusterSize, 0xFF);

    io.Flush();
    return layout;
}

} // namespace XboxInternals
