// Internal to XboxInternals: canonical Huffman decoding for the XEX LZX decoder.
#pragma once

#include "LzxBitReader.h"

#include <XboxInternals/Xex/XexLzxDecoder.h>

namespace XboxInternals
{

namespace XexLzx
{
    struct Huffman
    {
        static constexpr int MaxCodeLength = 16;
        static constexpr int MaxSymbols = XexLzxDecoder::MaxMainSymbols;

        Huffman();

        // Build a canonical MSB-first decode table. Returns false when the
        // code lengths are over-subscribed.
        bool Build(const u8 *lengths, int symbolCount);

        // The next symbol, or -1 when no code of up to MaxCodeLength bits matches.
        int Decode(BitReader &bits) const;

        int count[MaxCodeLength + 1];
        int symbol[MaxSymbols];
        bool empty;
    };
}

} // namespace XboxInternals
