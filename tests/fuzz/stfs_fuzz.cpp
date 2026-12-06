// STFS package: header, hash tables, file listing, then every file read through StfsIO.
#include "common.h"

#include <XboxInternals/IO/MemoryIO.h>
#include <XboxInternals/IO/StfsIO.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include <vector>

using namespace XboxInternals;

namespace
{
    void Walk(StfsPackage &package, const StfsFileListing &listing, int depth, int &budget)
    {
        if (depth > 8)
            return;
        for (const StfsFileEntry &entry : listing.fileEntries)
        {
            if (--budget < 0)
                return;
            try
            {
                std::unique_ptr<StfsIO> io = package.GetStfsIO(entry);
                std::vector<u8> data(std::min<u32>(entry.fileSize, 0x40000));
                io->SetPosition(0);
                if (!data.empty())
                    io->ReadBytes(data.data(), static_cast<u32>(data.size()));
            }
            catch (const std::bad_alloc &)
            {
                throw;
            }
            catch (const std::exception &)
            {
            }
        }
        for (const StfsFileListing &folder : listing.folderEntries)
            Walk(package, folder, depth + 1, budget);
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    std::vector<u8> buffer(data, data + size);
    return Run([&] {
        MemoryIO io(buffer.data(), buffer.size());
        StfsPackage package(&io);
        int budget = 64;
        Walk(package, package.GetFileListing(), 0, budget);
    });
}
