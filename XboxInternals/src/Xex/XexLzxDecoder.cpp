#include <XboxInternals/Error.h>
#include <XboxInternals/Xex/XexLzxDecoder.h>

#include "LzxBitReader.h"
#include "LzxError.h"
#include "LzxHuffman.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace XboxInternals
{

/* Ported from the validated prototype in tmp/lzx/xexlzx.cpp (see
 * tmp/lzx/REPORT.md for the byte-level evidence and the kernel dump
 * references). The algorithm is plain LZX; the XEX specifics are the per-chunk
 * bit reader reset, the fixed 32 KiB window and the E8 pass applied to the
 * chunk output. */

using XexLzx::BitReader;
using XexLzx::Huffman;
using XexLzx::Throw;

namespace
{
    constexpr u32 kMinMatch = 2;
    constexpr u32 kMaxMatch = 257;

    constexpr u8 ExtraBits(int slot)
    {
        // extra_bits[] = 0,0,0,0,1,1,2,2,3,3,4,4,...,17
        return slot < 4 ? 0 : (slot < 36 ? static_cast<u8>(slot / 2 - 1) : 17);
    }

    // position_base[slot] = sum(1 << extra_bits[i]) for i < slot; the kernel
    // precomputes base - 2 in its context (ctx+3016, see sub_801589F8).
    struct PositionBaseTable
    {
        u32 base[XexLzxDecoder::MaxNumPositionSlots];

        constexpr PositionBaseTable() : base()
        {
            u32 sum = 0;

            for (u32 i = 0; i < XexLzxDecoder::MaxNumPositionSlots; i++)
            {
                base[i] = sum;
                sum += 1u << ExtraBits(static_cast<int>(i));
            }
        }
    };

    constexpr PositionBaseTable kPositionBase;
}

// ---------------------------------------------------------------------------
// Decoder state. The public class only forwards to this, so the bit reader,
// the Huffman tables and the window stay out of the installed header.
// ---------------------------------------------------------------------------
struct XexLzxDecoder::Impl
{
    Impl();

    void SetWindowSize(u32 bytes);
    void Reset();
    void DecodeChunk(const u8 *data, size_t dataLength, u8 *outBuffer, size_t outLength);

    void ReadBlockHeader(BitReader &bits);
    void ReadCodeLengths(BitReader &bits, u8 *lengths, int first, int last);
    void DecodeSymbols(BitReader &bits, size_t end, size_t &produced);
    void ApplyE8Translation(u8 *data, size_t length);

    std::vector<u8> window;
    u32 windowSize;
    u32 windowMask;
    u32 numPositionSlots;
    u32 mainSymbols;
    u32 windowPosition;
    u64 totalOutput;

    u32 repeatOffsets[3];

    std::array<u8, MaxMainSymbols> mainCodeLengths;
    std::array<u8, 249> lengthCodeLengths;
    std::array<u8, 8> alignedCodeLengths;

    Huffman mainTree;
    Huffman lengthTree;
    Huffman alignedTree;

    int blockType;
    int previousBlockType;
    u32 blockLength;
    u32 blockRemaining;
    u32 previousBlockLength;

    bool headerRead;
    bool intelStarted;
    u32 intelFileSize;
    u64 chunkCount;

    bool restoreRepeatOffsets;
    bool e8Translation;

    size_t lastConsumedBytes;
    int lastLeftoverBits;
};

// ---------------------------------------------------------------------------
// Decoder
// ---------------------------------------------------------------------------
XexLzxDecoder::Impl::Impl() :
    window(DefaultWindowSize, 0), windowSize(DefaultWindowSize), windowMask(DefaultWindowSize - 1),
    numPositionSlots(30), mainSymbols(256 + 8 * 30), windowPosition(0), totalOutput(0),
    repeatOffsets(), mainCodeLengths(),
    lengthCodeLengths(), alignedCodeLengths(), mainTree(), lengthTree(), alignedTree(),
    blockType(0), previousBlockType(0), blockLength(0), blockRemaining(0), previousBlockLength(0),
    headerRead(false), intelStarted(false), intelFileSize(0), chunkCount(0),
    restoreRepeatOffsets(true), e8Translation(true), lastConsumedBytes(0), lastLeftoverBits(0)
{
    repeatOffsets[0] = 1;
    repeatOffsets[1] = 1;
    repeatOffsets[2] = 1;
}

void XexLzxDecoder::Impl::SetWindowSize(u32 bytes)
{
    if (bytes < DefaultWindowSize || bytes > MaxWindowSize || (bytes & (bytes - 1)) != 0)
        Throw("Invalid LZX window size.");

    u32 bits = 0;
    while ((1u << bits) < bytes)
        ++bits;

    u32 slots;
    switch (bits)
    {
        case 15: slots = 30; break;
        case 16: slots = 32; break;
        case 17: slots = 34; break;
        case 18: slots = 36; break;
        case 19: slots = 38; break;
        case 20:
        case 21: slots = 42; break;
        default:
            Throw("Unsupported LZX window size.");
    }

    windowSize = bytes;
    windowMask = bytes - 1;
    numPositionSlots = slots;
    mainSymbols = 256 + 8 * slots;

    // A size change invalidates any partially decoded history.
    window.assign(bytes, 0);
    windowPosition = 0;
}

void XexLzxDecoder::Impl::Reset()
{
    window.assign(windowSize, 0);
    windowPosition = 0;
    totalOutput = 0;

    repeatOffsets[0] = 1;
    repeatOffsets[1] = 1;
    repeatOffsets[2] = 1;

    mainCodeLengths.fill(0);
    lengthCodeLengths.fill(0);
    alignedCodeLengths.fill(0);

    mainTree = Huffman();
    lengthTree = Huffman();
    alignedTree = Huffman();

    blockType = 0;
    previousBlockType = 0;
    blockLength = 0;
    blockRemaining = 0;
    previousBlockLength = 0;

    headerRead = false;
    intelStarted = false;
    intelFileSize = 0;
    chunkCount = 0;

    lastConsumedBytes = 0;
    lastLeftoverBits = 0;
}

void XexLzxDecoder::Impl::DecodeChunk(const u8 *data, size_t dataLength, u8 *outBuffer, size_t outLength)
{
    if (outLength > FrameSize)
        Throw("chunk output is larger than one frame");

    if (data == nullptr || outBuffer == nullptr)
        Throw("null buffer");

    BitReader bits(data, dataLength);
    const u32 chunkStart = windowPosition;
    size_t produced = 0;

    while (produced < outLength)
    {
        if (blockRemaining == 0)
            ReadBlockHeader(bits);

        const size_t toProduce = std::min<size_t>(blockRemaining, outLength - produced);
        if (toProduce == 0)
            Throw("zero-length block");

        if (blockType == 3)
        {
            if (windowPosition + toProduce > windowSize)
                Throw("stored block crosses the frame boundary");

            const size_t sourceOffset = bits.GetConsumedBytes();
            bits.Skip(toProduce);
            std::memcpy(window.data() + windowPosition, data + sourceOffset, toProduce);

            windowPosition += static_cast<u32>(toProduce);
            produced += toProduce;
        }
        else
        {
            DecodeSymbols(bits, produced + toProduce, produced);
        }

        blockRemaining -= static_cast<u32>(toProduce);
    }

    if (windowPosition - chunkStart > outLength)
        Throw("decoder produced more than the chunk's expected output");

    if (windowPosition - chunkStart < outLength)
        Throw("chunk produced fewer bytes than expected");

    std::memcpy(outBuffer, window.data() + chunkStart, outLength);

    totalOutput += outLength;
    ApplyE8Translation(outBuffer, outLength);
    chunkCount++;

    lastConsumedBytes = bits.GetConsumedBytes();
    lastLeftoverBits = bits.GetLeftoverBits();

    if (windowPosition == windowSize)
        windowPosition = 0;
}

void XexLzxDecoder::Impl::ReadBlockHeader(BitReader &bits)
{
    if (previousBlockType == 3 && (previousBlockLength & 1) != 0)
    {
        // odd-length stored block: one pad byte up to the next 16-bit boundary
        bits.AlignToWord();
        bits.Skip(1);
    }

    if (!headerRead)
    {
        headerRead = true;

        if (bits.Get(1) != 0)
        {
            const u32 high = bits.Get(16);
            const u32 low = bits.Get(16);
            intelFileSize = (high << 16) | low;
        }
        else
        {
            intelFileSize = 0;
        }
    }

    blockType = static_cast<int>(bits.Get(3));

    // separate statements: the evaluation order of several Get() calls inside
    // one expression is unspecified
    const u32 lengthHigh = bits.Get(8);
    const u32 lengthMiddle = bits.Get(8);
    const u32 lengthLow = bits.Get(8);
    blockLength = (lengthHigh << 16) | (lengthMiddle << 8) | lengthLow;
    blockRemaining = blockLength;

    if (blockLength == 0)
        Throw("zero block length");

    if (blockType == 2)
    {
        for (size_t i = 0; i < alignedCodeLengths.size(); i++)
            alignedCodeLengths[i] = static_cast<u8>(bits.Get(3));

        if (!alignedTree.Build(alignedCodeLengths.data(), static_cast<int>(alignedCodeLengths.size())))
            Throw("invalid aligned-offset tree");
    }

    if (blockType == 1 || blockType == 2)
    {
        ReadCodeLengths(bits, mainCodeLengths.data(), 0, 256);
        ReadCodeLengths(bits, mainCodeLengths.data(), 256, static_cast<int>(mainSymbols));

        if (!mainTree.Build(mainCodeLengths.data(), static_cast<int>(mainSymbols)))
            Throw("invalid main tree");

        if (mainTree.empty)
            Throw("empty main tree");

        if (mainCodeLengths[0xE8] != 0)
            intelStarted = true;

        ReadCodeLengths(bits, lengthCodeLengths.data(), 0, static_cast<int>(lengthCodeLengths.size()));

        if (!lengthTree.Build(lengthCodeLengths.data(), static_cast<int>(lengthCodeLengths.size())))
            Throw("invalid length tree");
    }
    else if (blockType == 3)
    {
        intelStarted = true;
        bits.AlignToWord();

        // stored blocks start with 12 bytes of big-endian R0/R1/R2
        u8 repeatHeader[12];
        bits.ReadRaw(repeatHeader, sizeof(repeatHeader));

        if (restoreRepeatOffsets)
        {
            for (int i = 0; i < 3; i++)
            {
                const u8 *entry = repeatHeader + i * 4;

                repeatOffsets[i] = (static_cast<u32>(entry[0]) << 24) |
                                   (static_cast<u32>(entry[1]) << 16) |
                                   (static_cast<u32>(entry[2]) << 8) |
                                   static_cast<u32>(entry[3]);

                if (repeatOffsets[i] > windowSize)
                    Throw("stored block repeated offset out of range");
            }
        }
    }
    else
    {
        throw XboxInternals::Error(std::string("XEX LZX: invalid block type ") + std::to_string(blockType));
    }

    previousBlockType = blockType;
    previousBlockLength = blockLength;
}

void XexLzxDecoder::Impl::ReadCodeLengths(BitReader &bits, u8 *lengths, int first, int last)
{
    u8 preTreeLengths[20];

    for (size_t i = 0; i < sizeof(preTreeLengths); i++)
        preTreeLengths[i] = static_cast<u8>(bits.Get(4));

    Huffman preTree;
    if (!preTree.Build(preTreeLengths, static_cast<int>(sizeof(preTreeLengths))))
        Throw("invalid pretree");

    int index = first;

    while (index < last)
    {
        const int symbol = preTree.Decode(bits);

        if (symbol < 0)
            Throw("invalid pretree symbol");

        if (symbol == 17)
        {
            int runLength = static_cast<int>(bits.Get(4)) + 4;

            while (runLength-- > 0 && index < last)
                lengths[index++] = 0;
        }
        else if (symbol == 18)
        {
            int runLength = static_cast<int>(bits.Get(5)) + 20;

            while (runLength-- > 0 && index < last)
                lengths[index++] = 0;
        }
        else if (symbol == 19)
        {
            int runLength = static_cast<int>(bits.Get(1)) + 4;
            const int delta = preTree.Decode(bits);

            // The delta is a code length (0..16). The pretree can return 17..19
            // for a corrupt stream; subtracting that would wrap the cast below.
            if (delta < 0 || delta > 16)
                Throw("invalid pretree symbol");

            int value = lengths[index] - delta;
            if (value < 0)
                value += 17;

            while (runLength-- > 0 && index < last)
                lengths[index++] = static_cast<u8>(value);
        }
        else
        {
            int value = lengths[index] - symbol;
            if (value < 0)
                value += 17;

            lengths[index++] = static_cast<u8>(value);
        }
    }
}

void XexLzxDecoder::Impl::DecodeSymbols(BitReader &bits, size_t end, size_t &produced)
{
    while (produced < end)
    {
        const int symbol = mainTree.Decode(bits);

        if (symbol < 0)
            Throw("invalid main-tree symbol");

        if (symbol < 256)
        {
            if (windowPosition >= windowSize)
                Throw("literal past the frame boundary");

            window[windowPosition++] = static_cast<u8>(symbol);
            produced++;
            continue;
        }

        const int element = symbol - 256;

        u32 matchLength = static_cast<u32>(element) & 7;
        if (matchLength == 7)
        {
            if (lengthTree.empty)
                Throw("length tree needed but empty");

            const int footer = lengthTree.Decode(bits);
            if (footer < 0)
                Throw("invalid length-tree symbol");

            matchLength += static_cast<u32>(footer);
        }

        matchLength += kMinMatch;

        if (matchLength > kMaxMatch)
            Throw("match length out of range");

        const int slot = element >> 3;
        if (slot >= static_cast<int>(numPositionSlots))
            Throw("position slot out of range");

        u32 matchOffset;

        if (slot == 0)
        {
            matchOffset = repeatOffsets[0];
        }
        else if (slot == 1)
        {
            matchOffset = repeatOffsets[1];
            repeatOffsets[1] = repeatOffsets[0];
            repeatOffsets[0] = matchOffset;
        }
        else if (slot == 2)
        {
            matchOffset = repeatOffsets[2];
            repeatOffsets[2] = repeatOffsets[0];
            repeatOffsets[0] = matchOffset;
        }
        else
        {
            const u32 extra = ExtraBits(slot);
            matchOffset = kPositionBase.base[slot] - 2;

            if (extra >= 3 && blockType == 2)
            {
                if (extra > 3)
                    matchOffset += bits.Get(static_cast<int>(extra - 3)) << 3;

                const int alignedSymbol = alignedTree.Decode(bits);
                if (alignedSymbol < 0)
                    Throw("invalid aligned-offset symbol");

                matchOffset += static_cast<u32>(alignedSymbol);
            }
            else if (extra != 0)
            {
                matchOffset += bits.Get(static_cast<int>(extra));
            }

            repeatOffsets[2] = repeatOffsets[1];
            repeatOffsets[1] = repeatOffsets[0];
            repeatOffsets[0] = matchOffset;
        }

        if (matchOffset == 0 || matchOffset > windowSize)
            Throw("match offset out of range");

        if (windowPosition + matchLength > windowSize)
            Throw("match crosses the frame boundary");

        // Overlapping copies are byte-by-byte; the source is masked per byte,
        // which is the equivalent of the kernel's 261-byte window mirror.
        const u32 source = (windowPosition - matchOffset) & windowMask;

        for (u32 i = 0; i < matchLength; i++)
        {
            window[(windowPosition + i) & windowMask] =
                window[(source + i) & windowMask];
        }

        windowPosition += matchLength;
        produced += matchLength;
    }
}

void XexLzxDecoder::Impl::ApplyE8Translation(u8 *data, size_t length)
{
    if (!e8Translation || intelFileSize == 0 || !intelStarted || length <= 10)
        return;

    // the kernel uses a per-call counter and stops after 0x8000 calls
    if (chunkCount >= 0x8000)
        return;

    const i32 fileSize = static_cast<i32>(intelFileSize);
    i32 currentPosition = static_cast<i32>(totalOutput - length);
    const size_t limit = length - 10; // the last 6 bytes are never touched
    size_t i = 0;

    while (i < limit)
    {
        if (data[i] != 0xE8)
        {
            i++;
            currentPosition++;
            continue;
        }

        const i32 absoluteOffset = static_cast<i32>(
            static_cast<u32>(data[i + 1]) |
            (static_cast<u32>(data[i + 2]) << 8) |
            (static_cast<u32>(data[i + 3]) << 16) |
            (static_cast<u32>(data[i + 4]) << 24));

        if (absoluteOffset >= -currentPosition && absoluteOffset < fileSize)
        {
            const i32 relativeOffset = (absoluteOffset >= 0)
                ? absoluteOffset - currentPosition
                : absoluteOffset + fileSize;

            data[i + 1] = static_cast<u8>(relativeOffset);
            data[i + 2] = static_cast<u8>(relativeOffset >> 8);
            data[i + 3] = static_cast<u8>(relativeOffset >> 16);
            data[i + 4] = static_cast<u8>(relativeOffset >> 24);
        }

        i += 5;
        currentPosition += 5;
    }
}

// ---------------------------------------------------------------------------
// Public interface
// ---------------------------------------------------------------------------
XexLzxDecoder::XexLzxDecoder() :
    impl(std::make_unique<Impl>())
{
}

XexLzxDecoder::~XexLzxDecoder() = default;
XexLzxDecoder::XexLzxDecoder(XexLzxDecoder &&) noexcept = default;
XexLzxDecoder &XexLzxDecoder::operator=(XexLzxDecoder &&) noexcept = default;

void XexLzxDecoder::SetWindowSize(u32 bytes)
{
    impl->SetWindowSize(bytes);
}

u32 XexLzxDecoder::GetWindowSize() const
{
    return impl->windowSize;
}

void XexLzxDecoder::Reset()
{
    impl->Reset();
}

void XexLzxDecoder::DecodeChunk(const u8 *data, size_t dataLength, u8 *outBuffer, size_t outLength)
{
    impl->DecodeChunk(data, dataLength, outBuffer, outLength);
}

void XexLzxDecoder::SetRestoreRepeatOffsets(bool restore)
{
    impl->restoreRepeatOffsets = restore;
}

void XexLzxDecoder::SetE8Translation(bool enable)
{
    impl->e8Translation = enable;
}

bool XexLzxDecoder::IsE8TranslationEnabled() const
{
    return impl->e8Translation;
}

u32 XexLzxDecoder::GetIntelFileSize() const
{
    return impl->intelFileSize;
}

size_t XexLzxDecoder::GetConsumedBytes() const
{
    return impl->lastConsumedBytes;
}

int XexLzxDecoder::GetLeftoverBits() const
{
    return impl->lastLeftoverBits;
}

} // namespace XboxInternals
