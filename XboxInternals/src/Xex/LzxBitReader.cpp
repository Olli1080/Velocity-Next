#include "LzxBitReader.h"

#include "LzxError.h"

#include <cstring>

namespace XboxInternals
{

namespace XexLzx
{

// ---------------------------------------------------------------------------
// Bit reader: 16-bit little-endian words, bits taken MSB-first (the XEX engine
// keeps the valid bits at the top of a 32-bit register and shifts in one word
// at a time, sub_80159260 / sub_801592C8).
// ---------------------------------------------------------------------------
BitReader::BitReader(const u8 *data, size_t length) :
    data(data), length(length), position(0), buffer(0), bitCount(0)
{
}

void BitReader::Ensure(int bits)
{
    while (bitCount < bits)
    {
        u32 word = 0;

        if (position + 1 < length)
        {
            word = static_cast<u32>(data[position]) |
                   (static_cast<u32>(data[position + 1]) << 8);
            position += 2;
        }
        else if (position < length)
        {
            // defensive: a trailing odd byte is used as the high half
            word = static_cast<u32>(data[position]) << 8;
            position += 1;
        }

        buffer = ((buffer << 16) | word) & 0xFFFFFFFFFFFFull;
        bitCount += 16;
    }
}

u32 BitReader::Get(int bits)
{
    if (bits <= 0)
        return 0;

    Ensure(bits);
    bitCount -= bits;

    return static_cast<u32>((buffer >> bitCount) & ((1ull << bits) - 1));
}

void BitReader::AlignToWord()
{
    // Discard the residual bits of the current 16-bit word; `position` already
    // points past the last word that was fetched, which is the alignment point
    // the kernel uses for stored blocks.
    buffer = 0;
    bitCount = 0;
}

void BitReader::Skip(size_t bytes)
{
    if (bytes > length - position)
        Throw("stored block runs past the end of the chunk");

    position += bytes;
}

void BitReader::ReadRaw(u8 *outBuffer, size_t bytes)
{
    if (bytes > length - position)
        Throw("stored block header runs past the end of the chunk");

    std::memcpy(outBuffer, data + position, bytes);
    position += bytes;
}

int BitReader::GetLeftoverBits() const
{
    return bitCount;
}

size_t BitReader::GetConsumedBytes() const
{
    return position;
}

} // namespace XexLzx

} // namespace XboxInternals
