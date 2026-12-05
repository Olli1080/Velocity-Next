#pragma once

#include <errno.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <string.h>
#include <XboxInternals/Types.h>
#include <XboxInternals/IO/BaseIO.h>

class XBOXINTERNALS_EXPORT FileIO : public BaseIO
{
public:
    FileIO(std::string path, bool truncate = false);
    void SetPosition(u64 pos, std::ios_base::seekdir dir = std::ios_base::beg);
    u64 GetPosition();
    u64 Length();

    void ReadBytes(u8 *outBuffer, u32 len);
    void WriteBytes(u8 *buffer, u32 len);

    void Close();
    void Flush();

    std::string GetFilePath();

    virtual ~FileIO();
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



