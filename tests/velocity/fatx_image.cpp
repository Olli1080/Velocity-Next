#include "fatx_image.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Utils.h>

#include <fstream>
#include <random>
#include <stdexcept>

using namespace XboxInternals;

namespace VelocityTest
{

namespace fs = std::filesystem;

namespace
{
    constexpr u64 kContentAddress = 0x10000;
    constexpr u32 kSectorsPerCluster = 0x20;    // 16 KiB clusters

    void Put16(std::vector<u8> &image, u64 offset, u16 value)
    {
        image[offset] = static_cast<u8>(value >> 8);
        image[offset + 1] = static_cast<u8>(value);
    }

    void Put32(std::vector<u8> &image, u64 offset, u32 value)
    {
        Put16(image, offset, static_cast<u16>(value >> 16));
        Put16(image, offset + 2, static_cast<u16>(value));
    }

    fs::path UniqueDirectory()
    {
        std::random_device random;
        for (int attempt = 0; attempt < 16; attempt++)
        {
            const fs::path candidate = fs::temp_directory_path() /
                    ("velocity_fatx_" + std::to_string(random()) + std::to_string(random()));
            if (fs::create_directory(candidate))
                return candidate;
        }
        throw std::runtime_error("could not create a temporary directory");
    }

    // Marks errors from the drive with "FATX: " in a failing test's output.
    template <typename F>
    auto Rethrow(F &&f) -> decltype(f())
    {
        try
        {
            return f();
        }
        catch (const XboxInternals::Error &error)
        {
            throw std::runtime_error("FATX: " + std::string(error.what()));
        }
    }
}

FatxImage::FatxImage(u64 contentSize) :
    root(UniqueDirectory()), imagePath(root / "drive.img")
{
    const u64 clusterSize = kSectorsPerCluster * FATX_SECTOR_SIZE;
    if (contentSize % clusterSize != 0 || contentSize < 4 * clusterSize)
        throw std::invalid_argument("FatxImage: bad content size");

    std::vector<u8> image(kContentAddress + contentSize, 0);

    // Drive header: format version 2.0.1525.1, then the partition table in
    // sectors: Content, and an empty dashboard partition (dropped on load).
    Put16(image, 0, 2);
    Put16(image, 2, 0);
    Put16(image, 4, 1525);
    Put16(image, 6, 1);
    Put32(image, 8, static_cast<u32>(kContentAddress / FAT_SECTOR_SIZE));
    Put32(image, 12, static_cast<u32>(contentSize / FAT_SECTOR_SIZE));

    // Partition header.
    Put32(image, kContentAddress, FATX_MAGIC);
    Put32(image, kContentAddress + 4, 0x12345678);     // partition ID
    Put32(image, kContentAddress + 8, kSectorsPerCluster);
    Put32(image, kContentAddress + 12, 1);              // root directory cluster

    // The chain map follows the header; FatxDrive sizes it the same way.
    const u64 clusters = contentSize / clusterSize + 1;
    const bool fat32 = clusters >= FAT_CLUSTER16_RESERVED;
    const u64 entrySize = fat32 ? 4 : 2;
    const u64 chainMapSize = (clusters * entrySize + 0xFFF) & ~u64(0xFFF);
    const u64 chainMap = kContentAddress + FATX_HEADER_SIZE;
    if (fat32)
    {
        Put32(image, chainMap, 0xFFFFFFF8);             // reserved
        Put32(image, chainMap + 4, FAT_CLUSTER_LAST);   // root directory
    }
    else
    {
        Put16(image, chainMap, 0xFFF8);
        Put16(image, chainMap + 2, FAT_CLUSTER16_LAST);
    }

    // The root directory (cluster 1) holds no entries yet.
    const u64 rootCluster = chainMap + chainMapSize;
    std::fill(image.begin() + static_cast<std::ptrdiff_t>(rootCluster),
              image.begin() + static_cast<std::ptrdiff_t>(rootCluster + clusterSize), 0xFF);

    std::ofstream out(imagePath, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
    if (!out)
        throw std::runtime_error("could not write " + Utils::PathToUtf8(imagePath));
}

FatxImage::~FatxImage()
{
    open.reset();
    std::error_code ignored;
    fs::remove_all(root, ignored);
}

FatxDrive &FatxImage::drive()
{
    if (!open)
    {
        open = Rethrow([&] {
            return std::make_unique<FatxDrive>(std::make_unique<FileIO>(Utils::PathToUtf8(imagePath)), FatxDriveType::HardDrive);
        });
        // fills the free cluster list that allocation draws from
        for (Partition *partition : open->GetPartitions())
            Rethrow([&] { return open->GetFreeMemory(partition); });
    }
    return *open;
}

void FatxImage::reopen()
{
    open.reset();
}

Partition &FatxImage::content()
{
    for (Partition *partition : drive().GetPartitions())
        if (partition->name == "Content")
            return *partition;
    throw std::runtime_error("the image has no Content partition");
}

FatxFileEntry *FatxImage::folder(FatxFileEntry &parent, const std::string &name)
{
    return Rethrow([&] { return drive().CreateFolder(&parent, name); });
}

void FatxImage::addFile(FatxFileEntry &parent, const std::string &name, const std::vector<u8> &data)
{
    const fs::path source = root / ("source" + std::to_string(scratch++));
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    Rethrow([&] { drive().InjectFile(&parent, name, Utils::PathToUtf8(source)); return 0; });
    fs::remove(source);
}

std::vector<u8> FatxImage::read(const std::string &path)
{
    return Rethrow([&] {
        FatxFileEntry *entry = drive().GetFileEntry(path);
        if (entry == nullptr)
            throw std::runtime_error("no such file: " + path);
        FatxIO io = drive().GetFatxIO(entry);
        std::vector<u8> data(entry->fileSize);
        io.SetPosition(0);
        if (!data.empty())
            io.ReadBytes(data.data(), static_cast<u32>(data.size()));
        return data;
    });
}

} // namespace VelocityTest
