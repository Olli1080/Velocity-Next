#pragma once

#include <fstream>
#include <iostream>
#include <memory>
#include <XboxInternals/Types.h>
#include <XboxInternals/IO/BaseIO.h>

#ifdef XBOXINTERNALS_FUZZ_MEMFILES
#include <map>
#include <string>
#endif

namespace XboxInternals
{

#ifdef XBOXINTERNALS_FUZZ_MEMFILES
// Fuzz builds only: a path starting with "mem:" names a file in this table
// instead of one on disk (see src/IO/FuzzMemoryFile.h).
XBOXINTERNALS_EXPORT std::map<std::string, std::string> &FuzzMemoryFiles();
#endif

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
#ifdef XBOXINTERNALS_FUZZ_MEMFILES
    std::unique_ptr<std::iostream> fstr;    // a file or a memory file
#else
    std::unique_ptr<std::fstream> fstr;
#endif
    const std::string filePath;
};

} // namespace XboxInternals
