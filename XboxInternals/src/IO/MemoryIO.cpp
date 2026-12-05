#include <XboxInternals/Error.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <cstring>

namespace XboxInternals
{

MemoryIO::MemoryIO(u8 *data, size_t length) :
    BaseIO(), memory(data), length(length), pos(0)
{
    SetPosition(0);
}

MemoryIO::~MemoryIO()
{
    // Destructors must not throw; no seek is needed on teardown.
}

void MemoryIO::SetPosition(u64 position, std::ios_base::seekdir dir)
{
    u64 newPos;
    switch (dir)
    {
        case std::ios_base::beg:
            newPos = position;
            break;
        case std::ios_base::cur:
            newPos = this->pos + position;
            break;
        case std::ios_base::end:
            newPos = length + position;
            break;
        default:
            throw XboxInternals::Error("MemoryIO: Unsupported seek direction\n");
    }

    if (newPos > length)
        throw XboxInternals::Error("MemoryIO: Cannot seek beyond the end of the stream\n");
    this->pos = newPos;
}

u64 MemoryIO::GetPosition()
{
    return pos;
}

u64 MemoryIO::Length()
{
    return length;
}

void MemoryIO::ReadBytes(u8 *outBuffer, u32 len)
{
    if (pos + len > length)
        throw XboxInternals::Error("MemoryIO: Cannot read beyond the end of the stream\n");
    memcpy(outBuffer, memory + pos, len);
    pos += len;
}

void MemoryIO::WriteBytes(u8 *buffer, u32 len)
{
    if (pos + len > length)
        throw XboxInternals::Error("MemoryIO: Cannot write beyond the end of the stream\n");
    memcpy(memory + pos, buffer, len);
    pos += len;
}

void MemoryIO::Close()
{

}

void MemoryIO::Flush()
{

}

} // namespace XboxInternals
