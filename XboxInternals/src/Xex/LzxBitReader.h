// Internal to XboxInternals: the bit reader of the XEX LZX decoder.
#pragma once

#include <XboxInternals/Types.h>

#include <cstddef>

namespace XboxInternals
{

namespace XexLzx
{
    // 16-bit little-endian words, bits taken MSB-first. One reader covers one
    // container chunk; the decoder creates a new one per DecodeChunk() call.
    struct BitReader
    {
        BitReader(const u8 *data, size_t length);

        void Ensure(int bits);
        u32 Get(int bits);
        void AlignToWord();
        void Skip(size_t bytes);
        void ReadRaw(u8 *outBuffer, size_t bytes);
        int GetLeftoverBits() const;
        size_t GetConsumedBytes() const;

        const u8 *data;
        size_t length;
        size_t position;
        u64 buffer;
        int bitCount;
    };
}

} // namespace XboxInternals
