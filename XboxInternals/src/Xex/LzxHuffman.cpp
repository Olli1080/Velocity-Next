#include "LzxHuffman.h"

namespace XboxInternals
{

namespace XexLzx
{

// ---------------------------------------------------------------------------
// Canonical MSB-first Huffman decoding (the kernel's tables are 10/8/3 bits
// wide and fall back to a bit-by-bit walk for longer codes).
// ---------------------------------------------------------------------------
Huffman::Huffman() :
    count(), symbol(), empty(true)
{
}

bool Huffman::Build(const u8 *lengths, int symbolCount)
{
    for (int i = 0; i <= MaxCodeLength; i++)
        count[i] = 0;

    for (int i = 0; i < symbolCount; i++)
    {
        // A code length is at most MaxCodeLength bits. A larger byte can only
        // come from a corrupt stream and would index past `count`.
        if (lengths[i] > MaxCodeLength)
            return false;

        count[lengths[i]]++;
    }

    int total = 0;
    for (int i = 1; i <= MaxCodeLength; i++)
        total += count[i];

    if (total == 0)
    {
        // an empty tree is legal for the length tree (no matches in the block)
        empty = true;
        return true;
    }

    empty = false;

    int left = 1;
    for (int length = 1; length <= MaxCodeLength; length++)
    {
        left <<= 1;
        left -= count[length];

        if (left < 0)
            return false;
    }

    int offsets[MaxCodeLength + 1] = {};
    for (int length = 1; length < MaxCodeLength; length++)
        offsets[length + 1] = offsets[length] + count[length];

    for (int i = 0; i < symbolCount; i++)
    {
        if (lengths[i] != 0)
            symbol[offsets[lengths[i]]++] = i;
    }

    return true;
}

int Huffman::Decode(BitReader &bits) const
{
    int code = 0;
    int first = 0;
    int index = 0;

    for (int length = 1; length <= MaxCodeLength; length++)
    {
        code |= static_cast<int>(bits.Get(1));

        const int currentCount = count[length];
        if (code - first < currentCount)
            return symbol[index + code - first];

        index += currentCount;
        first = (first + currentCount) << 1;
        code <<= 1;
    }

    return -1;
}

} // namespace XexLzx

} // namespace XboxInternals
