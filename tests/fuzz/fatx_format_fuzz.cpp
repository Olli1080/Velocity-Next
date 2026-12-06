// FatxFormatter: a partition of any size and options chosen by the input is formatted in memory.
// A shape the formatter refuses must leave the buffer untouched; one it accepts must write only
// inside the partition, write what its layout says (header, cluster map, root directory), and
// read back through FatxDrive with the numbers the layout gave. Any difference is a finding.
#include <XboxInternals/Error.h>
#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/Fatx/FatxFormatter.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace XboxInternals;

namespace
{
    constexpr u64 kAddress = 0x10000;
    constexpr u8 kFill = 0xAB;
    constexpr u32 kMaxSectors = 0x2000;    // 4 MiB: an input costs no more memory than that

    [[noreturn]] void Fail(const char *what)
    {
        std::fprintf(stderr, "FATX format: %s\n", what);
        std::abort();
    }

    struct Input
    {
        const std::uint8_t *data;
        std::size_t size;

        u8 byte()
        {
            if (size == 0)
                return 0;
            size--;
            return *data++;
        }

        u32 word()
        {
            u32 value = 0;
            for (int i = 0; i < 4; i++)
                value = (value << 8) | byte();
            return value;
        }
    };

    u32 BE32(const std::vector<u8> &buffer, u64 at)
    {
        return (u32(buffer[at]) << 24) | (u32(buffer[at + 1]) << 16) | (u32(buffer[at + 2]) << 8) | buffer[at + 3];
    }

    void Put32(std::vector<u8> &buffer, u64 at, u32 value)
    {
        buffer[at] = static_cast<u8>(value >> 24);
        buffer[at + 1] = static_cast<u8>(value >> 16);
        buffer[at + 2] = static_cast<u8>(value >> 8);
        buffer[at + 3] = static_cast<u8>(value);
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    Input in{data, size};

    static const u32 kSectorsPerCluster[] = {0, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 1, 3, 0x100, 0xFFFFFFFF};
    FatxFormatOptions options;
    options.sectorsPerCluster = kSectorsPerCluster[in.byte() % (sizeof(kSectorsPerCluster) / sizeof(u32))];
    options.forceFat32 = (in.byte() & 1) != 0;
    options.headerFill = in.byte();
    options.partitionId = in.word();
    options.mediaEntry = in.word();

    u64 partitionSize = static_cast<u64>(in.word() % (kMaxSectors + 1)) * FATX_SECTOR_SIZE;
    if (in.byte() % 4 == 0)
        partitionSize += in.byte();    // sometimes not a whole number of sectors

    // The layout of tests/velocity/fatx_image.cpp: a newer dashboard's drive header with its own
    // partition table, one partition at kAddress, and a guard of old data after it.
    std::vector<u8> image(kAddress + partitionSize + kAddress, kFill);
    std::fill(image.begin(), image.begin() + kAddress, u8(0));
    // Format version 2.0.1525.1: four big-endian 16-bit words.
    image[1] = 2;
    image[4] = 0x05;
    image[5] = 0xF5;
    image[7] = 1;
    Put32(image, 8, static_cast<u32>(kAddress / FAT_SECTOR_SIZE));
    Put32(image, 12, static_cast<u32>(partitionSize / FAT_SECTOR_SIZE));

    const std::vector<u8> before = image;

    FatxLayout layout;
    bool refused = false;
    try
    {
        layout = FatxFormatter::ComputeLayout(partitionSize, options);
    }
    catch (const Error &)
    {
        refused = true;
    }

    try
    {
        MemoryIO io(image.data(), image.size());
        const FatxLayout written = FatxFormatter::FormatPartition(io, kAddress, partitionSize, options);
        if (refused)
            Fail("FormatPartition accepted what ComputeLayout refused");
        if (written.clusterStart != layout.clusterStart || written.clusterCount != layout.clusterCount ||
            written.entrySize != layout.entrySize || written.chainMapSize != layout.chainMapSize)
            Fail("FormatPartition and ComputeLayout disagree");
    }
    catch (const Error &)
    {
        if (!refused)
            Fail("FormatPartition refused what ComputeLayout accepted");
        if (image != before)
            Fail("a refused format changed the buffer");
        return 0;
    }

    // Only the partition may change.
    for (u64 i = 0; i < kAddress; i++)
        if (image[i] != before[i])
            Fail("wrote before the partition");
    for (u64 i = kAddress + partitionSize; i < image.size(); i++)
        if (image[i] != before[i])
            Fail("wrote after the partition");

    // Layout invariants.
    if (layout.chainMapSize % 0x1000 != 0 || layout.clusterStart != FATX_HEADER_SIZE + layout.chainMapSize)
        Fail("the cluster map is not page-aligned or the first cluster is misplaced");
    if (layout.clusterCount < 1 ||
        layout.clusterStart + static_cast<u64>(layout.clusterCount) * layout.clusterSize > partitionSize)
        Fail("the clusters do not fit the partition");
    if (layout.clusterSize != layout.sectorsPerCluster * FATX_SECTOR_SIZE)
        Fail("cluster size and sectors per cluster disagree");

    // Header.
    if (BE32(image, kAddress) != static_cast<u32>(FATX_MAGIC) || BE32(image, kAddress + 4) != options.partitionId ||
        BE32(image, kAddress + 8) != layout.sectorsPerCluster || BE32(image, kAddress + 12) != 1)
        Fail("the header is wrong");
    for (u64 i = 16; i < FATX_HEADER_SIZE; i++)
        if (image[kAddress + i] != options.headerFill)
            Fail("the header's fill is wrong");

    // Cluster map: the media entry, the root's end of chain, the rest free.
    const u64 map = kAddress + FATX_HEADER_SIZE;
    const u64 entry = layout.entrySize;
    for (u64 i = 2 * entry; i < layout.chainMapSize; i++)
        if (image[map + i] != 0)
            Fail("a cluster other than the root is not free");
    const u64 rootEnd = map + entry;
    for (u64 i = 0; i < entry; i++)
        if (image[rootEnd + i] != 0xFF)
            Fail("the root directory's chain does not end");
    if (entry == FAT32 && BE32(image, map) != options.mediaEntry)
        Fail("the media entry is wrong");
    if (entry == FAT16 && (image[map] != (options.mediaEntry >> 8 & 0xFF) || image[map + 1] != (options.mediaEntry & 0xFF)))
        Fail("the media entry is wrong");

    // Root directory: empty.
    for (u64 i = 0; i < layout.clusterSize; i++)
        if (image[kAddress + layout.clusterStart + i] != 0xFF)
            Fail("the root directory is not empty");

    // Read back through the drive, when the drive derives the same entry size (it does not know
    // forceFat32 outside a flash drive's content partition).
    const bool driveSeesSameMap = !options.forceFat32 || layout.entrySize == FAT32 && partitionSize / layout.clusterSize + 1 >= FAT_CLUSTER16_RESERVED;
    if (driveSeesSameMap)
    {
        try
        {
            FatxDrive drive(std::make_unique<MemoryIO>(image.data(), image.size()), FatxDriveType::HardDrive);
            Partition *content = nullptr;
            for (Partition *partition : drive.GetPartitions())
                if (partition->name == "Content")
                    content = partition;
            if (content == nullptr)
                Fail("the drive did not find the partition");
            if (content->partitionId != options.partitionId || content->sectorsPerCluster != layout.sectorsPerCluster ||
                content->clusterEntrySize != layout.entrySize || content->chainmapSize != layout.chainMapSize ||
                content->clusterCount != layout.clusterCount ||
                content->clusterStartingAddress != kAddress + layout.clusterStart)
                Fail("the drive reads other numbers than the layout");
            const u64 free = drive.GetFreeMemory(content);
            if (layout.clusterCount >= 2 && free != static_cast<u64>(layout.clusterCount - 2) * layout.clusterSize)
            {
                std::fprintf(stderr, "size %llu, %u sectors per cluster, entry %u, %u clusters, free %llu\n",
                        static_cast<unsigned long long>(partitionSize), layout.sectorsPerCluster, layout.entrySize,
                        layout.clusterCount, static_cast<unsigned long long>(free / layout.clusterSize));
                Fail("a new partition is not empty");
            }
            drive.GetChildFileEntries(&content->root);
            if (!content->root.cachedFiles.empty())
                Fail("a new partition's root holds entries");
        }
        catch (const Error &)
        {
            Fail("the drive refused a formatted partition");
        }
    }
    return 0;
}
