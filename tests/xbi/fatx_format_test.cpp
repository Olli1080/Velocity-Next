// FatxFormatter: formats image files and reads them back through FatxDrive.
// Nothing here opens a device.

#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/Fatx/FatxFormatter.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

using namespace XboxInternals;
using namespace XbiTest;

namespace
{
    constexpr u64 kContentAddress = 0x10000;

    // An image with the header of a drive formatted by a newer dashboard (a
    // partition table, as the device viewer tests use) and a Content partition
    // of `contentSize` bytes, every byte of it 0xAB, so a format that leaves
    // old data behind shows.
    class Image
    {
    public:
        Image(const std::string &name, u64 contentSize) : path(TempPath(name))
        {
            std::vector<u8> head(kContentAddress, 0);
            putBE16(head, 0, 2);
            putBE16(head, 4, 1525);
            putBE16(head, 6, 1);
            putBE32(head, 8, static_cast<u32>(kContentAddress / FAT_SECTOR_SIZE));
            putBE32(head, 12, static_cast<u32>(contentSize / FAT_SECTOR_SIZE));
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char *>(head.data()), static_cast<std::streamsize>(head.size()));
            const std::vector<char> garbage(0x100000, static_cast<char>(0xAB));
            for (u64 left = contentSize; left > 0;)
            {
                const u64 now = std::min<u64>(left, garbage.size());
                out.write(garbage.data(), static_cast<std::streamsize>(now));
                left -= now;
            }
        }

        ~Image()
        {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }

        std::unique_ptr<BaseIO> io() const { return std::make_unique<FileIO>(Utils::PathToUtf8(path)); }

        std::unique_ptr<FatxDrive> drive() const
        {
            return std::make_unique<FatxDrive>(io(), FatxDriveType::HardDrive);
        }

        std::filesystem::path path;
    };

    Partition *Content(FatxDrive &drive)
    {
        for (Partition *partition : drive.GetPartitions())
            if (partition->name == "Content")
                return partition;
        return nullptr;
    }
}

TEST(FatxFormat, ReadsBackWhatTheFormatterWrote)
{
    const u64 size = 4 * 1024 * 1024;
    Image image("format_read_back.img", size);

    FatxFormatOptions options;
    options.partitionId = 0x12345678;
    FatxLayout layout;
    {
        auto io = image.io();
        layout = FatxFormatter::FormatPartition(*io, kContentAddress, size, options);
    }
    CHECK(layout.sectorsPerCluster == 0x20 && layout.clusterSize == 0x4000, "the default cluster is 16 KiB");
    CHECK(layout.entrySize == FAT16, "a 4 MiB partition has a 2-byte cluster map");

    auto drive = image.drive();
    Partition *content = Content(*drive);
    ASSERT_TRUE(content != nullptr);
    CHECK(content->partitionId == 0x12345678, "the partition ID is read back");
    CHECK(content->sectorsPerCluster == layout.sectorsPerCluster, "sectors per cluster read back");
    CHECK(content->rootDirectoryCluster == 1, "the root directory is cluster 1");
    CHECK(content->clusterSize == layout.clusterSize, "cluster size read back");
    CHECK(content->clusterEntrySize == layout.entrySize, "cluster map entry size read back");
    CHECK(content->chainmapSize == layout.chainMapSize, "cluster map size read back");
    CHECK(content->clusterStartingAddress == kContentAddress + layout.clusterStart, "first cluster address read back");
    CHECK(content->clusterCount == layout.clusterCount, "cluster count read back");

    // Free space: every cluster but the media entry and the root directory.
    CHECK(drive->GetFreeMemory(content) == static_cast<u64>(layout.clusterCount - 2) * layout.clusterSize,
          "a new partition is empty but for the root directory");

    drive->GetChildFileEntries(&content->root);
    CHECK(content->root.cachedFiles.empty(), "the root directory holds no entries");
}

TEST(FatxFormat, AFormattedPartitionTakesFiles)
{
    const u64 size = 4 * 1024 * 1024;
    Image image("format_takes_files.img", size);
    {
        auto io = image.io();
        FatxFormatter::FormatPartition(*io, kContentAddress, size);
    }

    std::vector<u8> data(40000);
    for (size_t i = 0; i < data.size(); i++)
        data[i] = static_cast<u8>(i * 7);
    const auto source = TempPath("format_takes_files.bin");
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
    }

    {
        auto drive = image.drive();
        Partition *content = Content(*drive);
        ASSERT_TRUE(content != nullptr);
        drive->GetFreeMemory(content);
        FatxFileEntry *folder = drive->CreateFolder(&content->root, "Games");
        drive->InjectFile(folder, "data.bin", Utils::PathToUtf8(source));
    }

    auto drive = image.drive();
    FatxFileEntry *entry = drive->GetFileEntry("Drive:\\Content\\Games\\data.bin");
    ASSERT_TRUE(entry != nullptr);
    CHECK(entry->fileSize == data.size(), "the file's size is read back");
    FatxIO io = drive->GetFatxIO(entry);
    std::vector<u8> back(data.size());
    io.SetPosition(0);
    io.ReadBytes(back.data(), static_cast<u32>(back.size()));
    CHECK(back == data, "the file's data is read back");
    std::filesystem::remove(source);
}

TEST(FatxFormat, FormattingAgainEmptiesThePartition)
{
    const u64 size = 4 * 1024 * 1024;
    Image image("format_again.img", size);
    {
        auto io = image.io();
        FatxFormatter::FormatPartition(*io, kContentAddress, size);
    }
    {
        auto drive = image.drive();
        Partition *content = Content(*drive);
        drive->GetFreeMemory(content);
        drive->CreateFolder(&content->root, "Left over");
    }
    {
        auto io = image.io();
        FatxFormatter::FormatPartition(*io, kContentAddress, size);
    }

    auto drive = image.drive();
    Partition *content = Content(*drive);
    drive->GetChildFileEntries(&content->root);
    CHECK(content->root.cachedFiles.empty(), "formatting again removes the old entries");
    CHECK(drive->GetFreeMemory(content) == static_cast<u64>(content->clusterCount - 2) * content->clusterSize,
          "formatting again frees every cluster");
}

TEST(FatxFormat, ALargePartitionGetsA4ByteClusterMap)
{
    // 1 KiB clusters make 70 MiB hold more clusters than 2-byte entries can number.
    const u64 size = 70 * 1024 * 1024;
    Image image("format_fat32.img", size);
    FatxFormatOptions options;
    options.sectorsPerCluster = 2;
    FatxLayout layout;
    {
        auto io = image.io();
        layout = FatxFormatter::FormatPartition(*io, kContentAddress, size, options);
    }
    CHECK(layout.entrySize == FAT32, "70 MiB of 1 KiB clusters needs a 4-byte cluster map");

    auto drive = image.drive();
    Partition *content = Content(*drive);
    ASSERT_TRUE(content != nullptr);
    CHECK(content->clusterEntrySize == FAT32, "the drive reads the 4-byte map");
    CHECK(content->clusterCount == layout.clusterCount, "cluster count read back");
    CHECK(drive->GetFreeMemory(content) == static_cast<u64>(layout.clusterCount - 2) * layout.clusterSize,
          "the 4-byte map is empty but for the root directory");
}

TEST(FatxFormat, TheClusterMapStartsWithTheMediaEntryAndTheRoot)
{
    const u64 size = 4 * 1024 * 1024;
    Image image("format_map_bytes.img", size);
    FatxFormatOptions options;
    options.forceFat32 = true;        // as a flash drive's content partition
    options.headerFill = 0x5A;
    FatxLayout layout;
    {
        auto io = image.io();
        layout = FatxFormatter::FormatPartition(*io, kContentAddress, size, options);
    }
    CHECK(layout.entrySize == FAT32, "forceFat32 gives 4-byte entries");

    std::ifstream in(image.path, std::ios::binary);
    std::vector<u8> head(0x1000 + 16);
    in.seekg(static_cast<std::streamoff>(kContentAddress));
    in.read(reinterpret_cast<char *>(head.data()), static_cast<std::streamsize>(head.size()));
    const std::vector<u8> expectHeader = {'X', 'T', 'A', 'F', 0, 0, 0, 0, 0, 0, 0, 0x20, 0, 0, 0, 1};
    CHECK(std::vector<u8>(head.begin(), head.begin() + 16) == expectHeader, "the header: magic, ID, sectors, root");
    CHECK(head[16] == 0x5A && head[0xFFF] == 0x5A, "the header's fill byte");
    const std::vector<u8> expectMap = {0xFF, 0xFF, 0xFF, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    CHECK(std::vector<u8>(head.begin() + 0x1000, head.begin() + 0x1000 + 12) == expectMap,
          "the map: media entry, root cluster ends its chain, then free");
}

TEST(FatxFormat, RefusesBadShapes)
{
    FatxFormatOptions options;
    options.sectorsPerCluster = 3;
    CHECK(throws([&] { FatxFormatter::ComputeLayout(4 * 1024 * 1024, options); }), "bad sectors per cluster");

    CHECK(throws([] { FatxFormatter::ComputeLayout(4 * 1024 * 1024 + 1, {}); }), "size not a whole number of sectors");
    CHECK(throws([] { FatxFormatter::ComputeLayout(0x1000, {}); }), "a partition too small for header and map");
    CHECK(throws([] { FatxFormatter::ComputeLayout(0x1000 + 0x1000 + 0x200, {}); }), "a partition with no room for the root");

    // 0x12340000 is not free as a 4-byte entry, but its low 16 bits are, which a 2-byte map would store.
    FatxFormatOptions freeMedia;
    freeMedia.mediaEntry = 0x12340000;
    CHECK(throws([&] { FatxFormatter::ComputeLayout(4 * 1024 * 1024, freeMedia); }), "a media entry that reads as free (2-byte map)");
    freeMedia.forceFat32 = true;
    CHECK(!throws([&] { FatxFormatter::ComputeLayout(4 * 1024 * 1024, freeMedia); }), "the same value in a 4-byte map is not free");
    freeMedia.mediaEntry = 0;
    CHECK(throws([&] { FatxFormatter::ComputeLayout(4 * 1024 * 1024, freeMedia); }), "a zero media entry (4-byte map)");

    FatxFormatOptions fixed;
    fixed.sectorsPerCluster = 2;
    CHECK(throws([&] { FatxFormatter::ComputeLayout(u64(1) << 52, fixed); }), "more clusters than the file system can address");
}

TEST(FatxFormat, TheDefaultClusterGrowsWithThePartition)
{
    CHECK(FatxFormatter::DefaultSectorsPerCluster(4 * 1024 * 1024) == 0x20, "small: 16 KiB");
    CHECK(FatxFormatter::DefaultSectorsPerCluster(u64(1) << 40) == 0x20, "1 TiB: still 16 KiB (64 Mi clusters fit)");
    const u32 huge = FatxFormatter::DefaultSectorsPerCluster(u64(1) << 47);
    CHECK(huge > 0x20, "past 64 TiB the cluster grows");
    CHECK(!throws([&] {
        FatxFormatOptions options;
        options.sectorsPerCluster = huge;
        FatxFormatter::ComputeLayout(u64(1) << 47, options);
    }), "the default size makes a valid layout");
}
