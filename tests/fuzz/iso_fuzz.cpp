// Xbox disc image: GDFX layout detection, directory tree, then every file read through IsoIO.
#include "common.h"

#include <XboxInternals/Disc/ISO.h>
#include <XboxInternals/IO/IsoIO.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <memory>
#include <vector>

using namespace XboxInternals;
using namespace XboxInternals::Iso;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    std::vector<u8> buffer(data, data + size);
    return Run([&] {
        IsoImage image;
        if (!image.open(std::make_unique<MemoryIO>(buffer.data(), buffer.size())))
            return;
        (void)image.GetXGDVersion();
        int budget = 64;
        for (const IsoEntry &entry : image.listEntries())
        {
            if (entry.type != IsoEntryType::File || --budget < 0)
                continue;
            try
            {
                std::unique_ptr<IsoIO> io = image.GetIO(entry.path);
                std::vector<u8> bytes(static_cast<size_t>(std::min<u64>(entry.size, 0x40000)));
                io->SetPosition(0);
                if (!bytes.empty())
                    io->ReadBytes(bytes.data(), static_cast<u32>(bytes.size()));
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
