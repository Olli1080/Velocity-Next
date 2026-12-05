#include <XboxInternals/Error.h>
#include <XboxInternals/IO/SvodMultiFileIO.h>
#include <XboxInternals/Narrow.h>
#include <XboxInternals/Utils.h>

#include <filesystem>
#include <memory>

namespace XboxInternals
{

SvodMultiFileIO::SvodMultiFileIO(std::string fileDirectory) :
    BaseIO(), addressInFile(0), fileIndex(0)
{
    loadDirectories(fileDirectory);

    // make sure that there is atleast one file in the directory
    if (files.size() == 0)
        throw XboxInternals::Error("MultiFileIO: Directory is empty\n");

    // open an IO on the first file at position 0
    currentIO = std::make_unique<FileIO>(files.at(0));
}

SvodMultiFileIO::~SvodMultiFileIO()
{
    if (currentIO)
        currentIO->Close();
}

void SvodMultiFileIO::loadDirectories(std::string path)
{
    files.clear();
    
    // Modern C++20 cross-platform directory iteration
    const std::filesystem::path dirPath = Utils::Utf8ToPath(path);
    
    if (!std::filesystem::exists(dirPath) || !std::filesystem::is_directory(dirPath))
    {
        throw XboxInternals::Error("MultiFileIO: Error opening directory\n");
    }
    
    try
    {
        for (const auto& entry : std::filesystem::directory_iterator(dirPath))
        {
            if (entry.is_regular_file())
            {
                files.push_back(Utils::PathToUtf8(entry.path()));
            }
        }
    }
    catch (const std::filesystem::filesystem_error& e)
    {
        throw XboxInternals::Error(std::string("MultiFileIO: Error reading directory - ") + e.what());
    }
}

void SvodMultiFileIO::SetPosition(u32 address, u32 index)
{
    // check if we're in the current file
    if (index == CurrentFile || index == this->fileIndex)
    {
        if (address >= CurrentFileLength())
            throw XboxInternals::Error("MultiFileIO: Cannot seek beyond the end of the file\n");

        currentIO->SetPosition(address);

        this->addressInFile = address;
    }
    else
    {
        if (index >= files.size())
            throw XboxInternals::Error("MultiFileIO: Specified file index is out of range\n");

        // open a new IO on the file
    currentIO->Close();
    currentIO = std::make_unique<FileIO>(files.at(index));

        if (address >= CurrentFileLength())
            throw XboxInternals::Error("MultiFileIO: Cannot seek beyond the end of the file\n");

        this->addressInFile = address;
        this->fileIndex = index;
    }
}

void SvodMultiFileIO::GetPosition(u32 *addressOut, u32 *indexOut)
{
    *addressOut = this->addressInFile;
    *indexOut = this->fileIndex;
}

u32 SvodMultiFileIO::CurrentFileLength()
{
    currentIO->SetPosition(0, std::ios_base::end);
    // SVOD addresses data files with 32-bit offsets.
    u32 fileLen = XboxInternals::Narrow<u32>(currentIO->GetPosition(), "SVOD: The data file length");
    currentIO->SetPosition(addressInFile);

    return fileLen;
}

void SvodMultiFileIO::ReadBytes(u8 *outBuffer, u32 len)
{
    while (len)
    {
        // calculate bytes to read in current file
        u32 bytesLeft = CurrentFileLength() - addressInFile;
        u32 amountToRead = (bytesLeft > len) ? len : bytesLeft;

        currentIO->ReadBytes(outBuffer, amountToRead);

        // seek to the next file if there's more to read
        if (len >= bytesLeft && (fileIndex + 1) < FileCount())
            SetPosition(u32{0}, fileIndex + 1);
        else if (len < bytesLeft)
            SetPosition(this->addressInFile + len);       // len < bytesLeft

        // update values for next iteration
        len -= amountToRead;
        outBuffer += amountToRead;
    }
}

void SvodMultiFileIO::WriteBytes(u8 *buffer, u32 len)
{
    while (len)
    {
        // calculate bytes to read in current file
        u32 bytesLeft = CurrentFileLength() - addressInFile;
        u32 amountToRead = (bytesLeft > len) ? len : bytesLeft;

        currentIO->Write(buffer, amountToRead);

        // seek to the next file if there's more to read
        if (len >= bytesLeft)
            SetPosition(u32{0}, fileIndex + 1);
        else
            SetPosition(this->addressInFile + len);       // len < bytesLeft

        // update values for next iteration
        len -= amountToRead;
        buffer += amountToRead;
    }
}

void SvodMultiFileIO::Close()
{
    currentIO->Close();
}

u32 SvodMultiFileIO::FileCount()
{
    // one file per data file, and the header counts those in a u32
    return static_cast<u32>(files.size());
}

void SvodMultiFileIO::SetPosition([[maybe_unused]] u64 position, [[maybe_unused]] std::ios_base::seekdir dir)
{
    throw XboxInternals::Error("MultiFileIO: Unused function has been called.\n");
}

u64 SvodMultiFileIO::GetPosition()
{
    throw XboxInternals::Error("MultiFileIO: Unused function has been called.\n");
}

void SvodMultiFileIO::Flush()
{
    currentIO->Flush();
}

u64 SvodMultiFileIO::Length()
{
    return currentIO->Length();
}

} // namespace XboxInternals
