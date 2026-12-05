// The XEX LZX decoder's building blocks (XboxInternals/src/Xex): the bit reader
// and the canonical Huffman decoder. They are not exported, so xbi_tests
// compiles their sources in directly (see tests/CMakeLists.txt).

#include "Xex/LzxBitReader.h"
#include "Xex/LzxHuffman.h"

#include "test_helpers.h"

#include <XboxInternals/Error.h>

#include <string>

using namespace XboxInternals;

using XexLzx::BitReader;
using XexLzx::Huffman;

TEST(LzxBitReader, ReadsLittleEndianWordsMsbFirst)
{
    // The words 0x1234 and 0xABCD, each stored little-endian.
    const u8 data[] = {0x34, 0x12, 0xCD, 0xAB};
    BitReader bits(data, sizeof data);

    EXPECT_EQ(bits.Get(4), 0x1u);
    EXPECT_EQ(bits.Get(8), 0x23u);
    EXPECT_EQ(bits.Get(8), 0x4Au) << "a read spanning two words";
    EXPECT_EQ(bits.Get(12), 0xBCDu);
    EXPECT_EQ(bits.GetConsumedBytes(), 4u);
    EXPECT_EQ(bits.GetLeftoverBits(), 0);
    EXPECT_EQ(bits.Get(0), 0u);
}

TEST(LzxBitReader, PadsPastTheEndOfTheChunk)
{
    // A trailing odd byte is the high half of the last word; past the end the
    // reader yields zero bits instead of reading out of bounds.
    const u8 data[] = {0xAB};
    BitReader bits(data, sizeof data);

    EXPECT_EQ(bits.Get(16), 0xAB00u);
    EXPECT_EQ(bits.Get(16), 0u);
    EXPECT_EQ(bits.GetConsumedBytes(), 1u);
}

TEST(LzxBitReader, RawReadsStayInsideTheChunk)
{
    const u8 data[] = {1, 2, 3, 4};
    BitReader bits(data, sizeof data);

    u8 out[3] = {};
    bits.ReadRaw(out, 2);
    EXPECT_EQ(out[0], 1);
    EXPECT_EQ(out[1], 2);

    EXPECT_THROW(bits.ReadRaw(out, 3), XboxInternals::Error);
    EXPECT_THROW(bits.Skip(3), XboxInternals::Error);

    bits.Skip(2);
    EXPECT_EQ(bits.GetConsumedBytes(), 4u);
}

TEST(LzxBitReader, AlignDropsTheRestOfTheWord)
{
    const u8 data[] = {0xFF, 0xFF, 0x34, 0x12};
    BitReader bits(data, sizeof data);

    EXPECT_EQ(bits.Get(3), 0x7u);
    bits.AlignToWord();
    EXPECT_EQ(bits.GetLeftoverBits(), 0);
    EXPECT_EQ(bits.Get(16), 0x1234u);
}

TEST(LzxHuffman, DecodesCanonicalCodes)
{
    // Lengths 1, 2, 3, 3 give the canonical codes 0, 10, 110, 111.
    const u8 lengths[] = {1, 2, 3, 3};
    Huffman tree;
    ASSERT_TRUE(tree.Build(lengths, 4));
    EXPECT_FALSE(tree.empty);

    // Symbols 3, 0, 2, 1 = 111 0 110 10, padded to one word: 0xED00.
    const u8 data[] = {0x00, 0xED};
    BitReader bits(data, sizeof data);
    EXPECT_EQ(tree.Decode(bits), 3);
    EXPECT_EQ(tree.Decode(bits), 0);
    EXPECT_EQ(tree.Decode(bits), 2);
    EXPECT_EQ(tree.Decode(bits), 1);
}

TEST(LzxHuffman, RejectsInvalidLengths)
{
    Huffman tree;

    const u8 oversubscribed[] = {1, 1, 1};
    EXPECT_FALSE(tree.Build(oversubscribed, 3)) << "three one-bit codes";

    const u8 tooLong[] = {Huffman::MaxCodeLength + 1, 1};
    EXPECT_FALSE(tree.Build(tooLong, 2)) << "a code longer than MaxCodeLength";
}

TEST(LzxHuffman, EmptyAndIncompleteTrees)
{
    Huffman tree;

    // An all-zero tree is legal (the length tree of a block without matches).
    const u8 none[] = {0, 0, 0};
    EXPECT_TRUE(tree.Build(none, 3));
    EXPECT_TRUE(tree.empty);

    // Two two-bit codes (00, 01) leave 1x unassigned: such a code decodes to -1.
    const u8 incomplete[] = {2, 2};
    ASSERT_TRUE(tree.Build(incomplete, 2));
    const u8 ones[] = {0xFF, 0xFF};
    BitReader bits(ones, sizeof ones);
    EXPECT_EQ(tree.Decode(bits), -1);
}
