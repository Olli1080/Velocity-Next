// FATX hard drive image (newer dashboard layout with its own partition table): partitions,
// cluster chain map, directory tree, free cluster scan, then every file read through FatxIO.
#include "common.h"

#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <memory>
#include <vector>

using namespace XboxInternals;

namespace
{
    void Walk(FatxDrive &drive, FatxFileEntry &folder, int depth, int &budget)
    {
        if (depth > 6 || --budget < 0)
            return;
        drive.GetChildFileEntries(&folder);
        for (size_t i = 0; i < folder.cachedFiles.size(); ++i)
        {
            FatxFileEntry &child = folder.cachedFiles[i];
            if (--budget < 0)
                return;
            try
            {
                if (HasFlag(child.fileAttributes, FatxDirentAttributes::Directory))
                {
                    Walk(drive, child, depth + 1, budget);
                    continue;
                }
                FatxIO io = drive.GetFatxIO(&child);
                std::vector<u8> bytes(std::min<u32>(child.fileSize, 0x40000));
                io.SetPosition(0);
                if (!bytes.empty())
                    io.ReadBytes(bytes.data(), static_cast<u32>(bytes.size()));
            }
            catch (const std::bad_alloc &)
            {
                throw;
            }
            catch (const std::exception &)
            {
            }
        }
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    std::vector<u8> buffer(data, data + size);
    return Run([&] {
        FatxDrive drive(std::make_unique<MemoryIO>(buffer.data(), buffer.size()), FatxDriveType::HardDrive);
        int budget = 256;
        for (Partition *partition : drive.GetPartitions())
        {
            try
            {
                (void)drive.GetFreeMemory(partition);
                Walk(drive, partition->root, 0, budget);
            }
            catch (const std::bad_alloc &)
            {
                throw;
            }
            catch (const std::exception &)
            {
            }
        }
    });
}
