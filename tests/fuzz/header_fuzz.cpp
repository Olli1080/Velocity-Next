// XContent header alone (what xbstore-cli header and the metadata dialog read).
#include "common.h"

#include <XboxInternals/IO/MemoryIO.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include <vector>

using namespace XboxInternals;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    std::vector<u8> buffer(data, data + size);
    return Run([&] {
        MemoryIO io(buffer.data(), buffer.size());
        XContentHeader header(&io);
    });
}
