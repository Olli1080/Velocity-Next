#include <XboxInternals/IO/FileIO.h>
#include <vector>
#include <filesystem>

FileIO::FileIO(std::string path, bool truncate) :
    BaseIO(), filePath(path)
{
    std::ios_base::openmode mode = std::fstream::in | std::fstream::out | std::fstream::binary;
    if (truncate)
        mode |= std::fstream::trunc;

#ifdef _WIN32
    // Callers hand us UTF-8 (QString::toStdString); the narrow fstream constructor would
    // decode it in the ANSI code page and fail on paths containing e.g. umlauts.
    std::filesystem::path nativePath;
    try
    {
        nativePath = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
    }
    catch (const std::exception&)
    {
        // not valid UTF-8 - fall back to the previous narrow-path behavior
        nativePath = std::filesystem::path(path);
    }
    fstr = std::make_unique<std::fstream>(nativePath, mode);
#else
    fstr = std::make_unique<std::fstream>(path.c_str(), mode);
#endif

    // A read-only file (a mounted ISO, a package on read-only media) can still
    // be read. Only writers need the read-write handle.
    if ((!fstr || !fstr->is_open()) && !truncate)
    {
#ifdef _WIN32
        fstr = std::make_unique<std::fstream>(nativePath, std::fstream::in | std::fstream::binary);
#else
        fstr = std::make_unique<std::fstream>(path.c_str(), std::fstream::in | std::fstream::binary);
#endif
        readOnly = true;
    }

    if (!fstr || !fstr->is_open())
    {
        std::string ex("FileIO: Error opening the file. ");
        ex += strerror(errno);
        ex += "\n";
        throw ex;
    }

    endian = BigEndian;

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
    if (fstr)
        fstr->close();
}

void FileIO::Flush()
{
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

    fstr->read((std::fstream::char_type*)outBuffer, len);
    if (fstr->fail())
    {
        // A partial transfer has moved the position and left failbit set; clear
        // it so the stream is usable. The caller must seek again.
        fstr->clear();
        writeNeedsSync = true;
        throw std::string("FileIO: Error reading from file.\n");
    }

    writeNeedsSync = true;
}

void FileIO::WriteBytes(u8 *buffer, u32 len)
{
    if (readOnly)
        throw std::string("FileIO: File was opened read-only.\n");

    // Mirror ReadBytes: a read does not move the put pointer, so resync it.
    if (writeNeedsSync)
    {
        fstr->seekp(fstr->tellg());
        writeNeedsSync = false;
    }

    fstr->write((std::fstream::char_type*)buffer, len);
    if (fstr->fail())
    {
        // A partial transfer has moved the position and left failbit set; clear
        // it so the stream is usable. The caller must seek again.
        fstr->clear();
        readNeedsSync = true;
        throw std::string("FileIO: Error writing to file.\n");
    }

    const u64 end = static_cast<u64>(fstr->tellp());
    if (end > length)
        length = end;

    readNeedsSync = true;
}

FileIO::~FileIO(void)
{
    if (fstr && fstr->is_open())
        fstr->close();
}


