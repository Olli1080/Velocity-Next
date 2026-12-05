#ifndef SVODMULTIFILEIO_H
#define SVODMULTIFILEIO_H

#include <iostream>
#include <limits>
#include <memory>
#include <vector>

#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Export.h>

class XBOXINTERNALS_EXPORT SvodMultiFileIO : public BaseIO
{
public:
    SvodMultiFileIO(std::string fileDirectory);
    ~SvodMultiFileIO() override;

    // the index SetPosition takes for the current file
    static constexpr u32 CurrentFile = std::numeric_limits<u32>::max();

    // seek to a certain address in the file of the given index
    void SetPosition(u32 address, u32 index = CurrentFile);

    // get the current position of the io
    void GetPosition(u32 *addressOut, u32 *indexOut);

    // read len bytes from the current file at the current position into buffer
    void ReadBytes(u8 *outBuffer, u32 len) override;

    // Write len bytes to the file at the current position
    void WriteBytes(u8 *buffer, u32 len) override;

    void Close() override;

    void Flush() override;

    u64 Length() override;

    // get the number of files in the directory
    u32 FileCount();

    // get the number of bytes in the current file
    u32 CurrentFileLength();

    // unused
    void SetPosition(u64 position, std::ios_base::seekdir dir = std::ios_base::beg) override;
    u64 GetPosition() override;

private:
    u32 addressInFile;
    u32 fileIndex;

    std::unique_ptr<FileIO> currentIO;
    std::vector<std::string> files;

    // get all the file names in the directory
    void loadDirectories(std::string path);
};

#endif // SVODMULTIFILEIO_H


