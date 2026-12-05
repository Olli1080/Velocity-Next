#pragma once

#include <fstream>
#include <iostream>
#include <memory>
#include <XboxInternals/Types.h>
#include <XboxInternals/IO/BaseIO.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT FileIO : public BaseIO
{
public:
    FileIO(std::string path, bool truncate = false);
    void SetPosition(u64 pos, std::ios_base::seekdir dir = std::ios_base::beg) override;
    u64 GetPosition() override;
    u64 Length() override;

    void ReadBytes(u8 *outBuffer, u32 len) override;
    void WriteBytes(u8 *buffer, u32 len) override;

    void Close() override;
    void Flush() override;

    std::string GetFilePath();

    ~FileIO() override;
private:
    EndianType endian;
    u64 length;
    bool readOnly = false;
    // A read-write fstream keeps separate get and put positions. These track
    // which one is stale so the next operation can resync before it runs.
    bool readNeedsSync = false;
    bool writeNeedsSync = false;
    void ReadBytesWithChecks(void *buffer, i32 size);
    std::unique_ptr<std::fstream> fstr;
    const std::string filePath;
};

} // namespace XboxInternals
