#pragma once

#include <XboxInternals/Types.h>
#include <XboxInternals/IO/BaseIO.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT MemoryIO : public BaseIO
{
public:
    MemoryIO(u8 *data, size_t length);
    ~MemoryIO() override;

    void SetPosition(u64 position, std::ios_base::seekdir dir = std::ios_base::beg) override;
    u64 GetPosition() override;
    u64 Length() override;

    void ReadBytes(u8 *outBuffer, u32 len) override;
    void WriteBytes(u8 *buffer, u32 len) override;

    void Close() override;
    void Flush() override;

private:
    u8 *memory;
    size_t length;

    u64 pos;
};

} // namespace XboxInternals
