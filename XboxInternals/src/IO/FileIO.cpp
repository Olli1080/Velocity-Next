#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Utils.h>
#include <cerrno>
#include <filesystem>
#include <system_error>
#include <vector>

#ifdef XBOXINTERNALS_FUZZ_MEMFILES
#include "FuzzMemoryFile.h"
#endif

namespace XboxInternals
{

#ifdef XBOXINTERNALS_FUZZ_MEMFILES
std::map<std::string, std::string> &FuzzMemoryFiles()
{
    static std::map<std::string, std::string> files;
    return files;
}
#else
// The stream is always a file; the fuzz builds also have memory files.
static bool StreamIsOpen(std::fstream *s) { return s->is_open(); }
static void StreamClose(std::fstream *s) { s->close(); }
static void SaveMemoryFile(const std::string &, std::fstream *) {}
#endif

FileIO::FileIO(std::string path, bool truncate) :
    BaseIO(), filePath(path)
{
#ifdef XBOXINTERNALS_FUZZ_MEMFILES
    if (path.rfind("mem:", 0) == 0)
    {
        const auto found = FuzzMemoryFiles().find(path);
        if (found == FuzzMemoryFiles().end())
            throw XboxInternals::Error("FileIO: Error opening the file.\n");
        fstr = std::make_unique<fuzz_detail::MemStream>(found->second);
        endian = EndianType::Big;
        fstr->seekp(0, std::ios_base::end);
        length = static_cast<u64>(fstr->tellp());
        fstr->seekp(0);
        return;
    }
#endif

    std::ios_base::openmode mode = std::fstream::in | std::fstream::out | std::fstream::binary;
    if (truncate)
        mode |= std::fstream::trunc;

    // The path is UTF-8 (Utils::Utf8ToPath); the narrow fstream constructor
    // would read it in the Windows ANSI code page.
    const std::filesystem::path nativePath = Utils::Utf8ToPath(path);
    fstr = std::make_unique<std::fstream>(nativePath, mode);

    // A read-only file (a mounted ISO, a package on read-only media) can still
    // be read. Only writers need the read-write handle.
    if ((!fstr || !StreamIsOpen(fstr.get())) && !truncate)
    {
        fstr = std::make_unique<std::fstream>(nativePath, std::fstream::in | std::fstream::binary);
        readOnly = true;
    }

    if (!fstr || !StreamIsOpen(fstr.get()))
    {
        std::string ex("FileIO: Error opening the file. ");
        ex += std::generic_category().message(errno);
        ex += "\n";
        throw XboxInternals::Error(ex);
    }

    endian = EndianType::Big;

    // Use default std::fstream buffering for best performance
    if (readOnly)
    {
        fstr->seekg(0, std::ios_base::end);
        length = fstr->tellg();
        fstr->seekg(0);
    }
    else
    {
        fstr->seekp(0, std::ios_base::end);
        length = fstr->tellp();
        fstr->seekp(0);
    }
}

void FileIO::SetPosition(u64 pos, std::ios_base::seekdir dir)
{
    if (readOnly)
    {
        fstr->seekg(pos, static_cast<std::ios_base::seekdir>(dir));
        return;
    }

    // A read-write fstream keeps separate get and put positions. BaseIO has a
    // single position, so move both pointers to the same absolute offset;
    // otherwise a read after a write starts at the stale get position.
    u64 target;
    if (dir == std::ios_base::beg)
    {
        target = pos;
    }
    else
    {
        // Resolve cur/end against the put position, then seek both absolutely.
        fstr->seekp(pos, static_cast<std::ios_base::seekdir>(dir));
        target = static_cast<u64>(fstr->tellp());
    }

    fstr->seekp(static_cast<std::streamoff>(target), std::ios_base::beg);
    fstr->seekg(static_cast<std::streamoff>(target), std::ios_base::beg);
    readNeedsSync = false;
    writeNeedsSync = false;
}

u64 FileIO::GetPosition()
{
    // The get pointer is current after a read (or a fresh seek); the put pointer
    // is current after a write.
    return (readOnly || writeNeedsSync) ? fstr->tellg() : fstr->tellp();
}

u64 FileIO::Length()
{
    return length;
}

void FileIO::Close()
{
    SaveMemoryFile(filePath, fstr.get());
    if (fstr)
        StreamClose(fstr.get());
}

void FileIO::Flush()
{
    SaveMemoryFile(filePath, fstr.get());
    if (fstr && !readOnly)
        fstr->flush();
}

std::string FileIO::GetFilePath()
{
    return filePath;
}

void FileIO::ReadBytes(u8 *outBuffer, u32 len)
{
    // Reading does not move the put pointer; if a write left it elsewhere, first
    // bring the get pointer to the logical position the caller expects.
    if (readNeedsSync)
    {
        fstr->seekg(fstr->tellp());
        readNeedsSync = false;
    }

    fstr->read(reinterpret_cast<std::fstream::char_type*>(outBuffer), len);
    if (fstr->fail())
    {
        // A partial transfer has moved the position and left failbit set; clear
        // it so the stream is usable. The caller must seek again.
        fstr->clear();
        writeNeedsSync = true;
        throw XboxInternals::Error("FileIO: Error reading from file.\n");
    }

    writeNeedsSync = true;
}

void FileIO::WriteBytes(u8 *buffer, u32 len)
{
    if (readOnly)
        throw XboxInternals::Error("FileIO: File was opened read-only.\n");

    // Mirror ReadBytes: a read does not move the put pointer, so resync it.
    if (writeNeedsSync)
    {
        fstr->seekp(fstr->tellg());
        writeNeedsSync = false;
    }

    fstr->write(reinterpret_cast<std::fstream::char_type*>(buffer), len);
    if (fstr->fail())
    {
        // A partial transfer has moved the position and left failbit set; clear
        // it so the stream is usable. The caller must seek again.
        fstr->clear();
        readNeedsSync = true;
        throw XboxInternals::Error("FileIO: Error writing to file.\n");
    }

    const u64 end = static_cast<u64>(fstr->tellp());
    if (end > length)
        length = end;

    readNeedsSync = true;
}

FileIO::~FileIO(void)
{
    SaveMemoryFile(filePath, fstr.get());
    if (fstr && StreamIsOpen(fstr.get()))
        StreamClose(fstr.get());
}

} // namespace XboxInternals
