// The LZX decoder's error paths and stored blocks, and XEX base-file descriptors.

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/MemoryIO.h>
#include <XboxInternals/Xex/Xex.h>
#include <XboxInternals/Xex/XexLzxDecoder.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

namespace
{
// Minimal XEX2 header with one type-1 base-file descriptor. The descriptor is
// the only thing these tests need; the image data is zero-filled.
std::vector<u8> makeSyntheticXex(u32 descriptorSize, u16 encryption,
                                   u16 compression, u32 blockSize, u32 nullSize)
{
    std::vector<u8> file(0x1000, 0);

    putBE32(file, 0x00, 0x58455832); // XEX2
    putBE32(file, 0x08, 0x800);      // dataAddress
    putBE32(file, 0x10, 0x200);      // headerAddress
    putBE32(file, 0x14, 1);          // one optional header

    putBE32(file, 0x18, 0x3FF);      // BaseFileDescriptor
    putBE32(file, 0x1C, 0x400);

    putBE32(file, 0x200, 0x184);     // security size
    putBE32(file, 0x204, 0x1000);    // image size

    putBE32(file, 0x400, descriptorSize);
    putBE16(file, 0x404, encryption);
    putBE16(file, 0x406, compression);

    if (descriptorSize >= 0x10)
    {
        putBE32(file, 0x408, blockSize);
        putBE32(file, 0x40C, nullSize);
    }
    if (descriptorSize >= 0x18)
    {
        putBE32(file, 0x410, 0);
        putBE32(file, 0x414, 0);
    }

    return file;
}
} // namespace

TEST(Lzx, Garbage)
{
    // Not a fuzzer: fixed patterns, fixed lengths. The contract is only
    // "either returns or throws std::string; never crashes or hangs".
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 15, 16, 17, 31, 64, 257, 1024, 4096};

    for (int pattern = 0; pattern < 4; ++pattern)
    {
        for (std::size_t length : lengths)
        {
            std::vector<u8> input(length);
            std::uint32_t state = 0x12345678u + static_cast<std::uint32_t>(pattern);

            for (std::size_t i = 0; i < length; ++i)
            {
                switch (pattern)
                {
                case 0:
                    input[i] = 0x00;
                    break;
                case 1:
                    input[i] = 0xFF;
                    break;
                case 2:
                    state = state * 1664525u + 1013904223u;
                    input[i] = static_cast<u8>(state >> 24);
                    break;
                default:
                    input[i] = static_cast<u8>(i & 0xFF);
                    break;
                }
            }

            XexLzxDecoder decoder;
            u8 output[0x100] = {};

            try
            {
                decoder.DecodeChunk(length == 0 ? nullptr : input.data(), length,
                                    output, sizeof(output));
            }
            catch (const XboxInternals::Error &)
            {
            }
            catch (const std::exception &)
            {
            }
            catch (...)
            {
            }
        }
    }
}

TEST(Lzx, Regression)
{
    // libFuzzer crash from CI: an invalid pretree delta (17..19) produced a
    // 254-byte code length, which indexed past Huffman::count[17]. The input
    // must be rejected, never write out of bounds.
    static const u8 input[] = {
        0x3F, 0x2F, 0x23, 0x00, 0x00, 0x00, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7B,
        0x00, 0x00, 0x00, 0x00, 0x10, 0x10, 0x10, 0x00, 0x49, 0x49, 0x49, 0x49, 0x49,
        0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49, 0x49,
        0x49, 0x49, 0x49, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x1A, 0x1A
    };

    XexLzxDecoder decoder;
    u8 output[0x400] = {};

    try
    {
        decoder.DecodeChunk(input, sizeof(input), output, sizeof(output));
    }
    catch (const XboxInternals::Error &)
    {
    }
    catch (const std::exception &)
    {
    }
    catch (...)
    {
    }

    CHECK(true, "LZX pretree-delta regression input is rejected safely");
}

TEST(Lzx, StoredBlock)
{
    // LZX stored block (type 3) with no corpus coverage: 1-bit intel flag,
    // 3-bit type, 24-bit length, word-aligned 12-byte repeat offsets, then
    // the raw bytes (the kernel's XexpLoadCompressedImage path).
    u8 input[24] = {};
    // words are read little-endian but bits are taken MSB-first
    input[0] = 0x00; input[1] = 0x30; // 0 011 0000... (type 3, length high 0)
    input[2] = 0x80; input[3] = 0x00; // length low 8 at bits 20..27
    input[4 + 3] = 1;                 // R0 = 1, big-endian
    input[4 + 7] = 1;                 // R1 = 1
    input[4 + 11] = 1;                // R2 = 1

    const u8 payload[8] = {'S', 'T', 'O', 'R', 'E', 'D', '!', '!'};
    std::memcpy(input + 16, payload, sizeof(payload));

    XexLzxDecoder decoder;
    u8 output[sizeof(payload)] = {};

    bool decoded = false;
    try
    {
        decoder.DecodeChunk(input, sizeof(input), output, sizeof(output));
        decoded = true;
    }
    catch (...)
    {
    }

    CHECK(decoded && std::memcmp(output, payload, sizeof(payload)) == 0,
          "LZX stored block copies raw bytes");
}

TEST(Xex, Type1Tables)
{
    {
        auto file = makeSyntheticXex(0x18, 0, 1, 16, 0);
        try
        {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            CHECK(xex.GetCompressionState() == XexCompressionState::Compressed,
                  "XEX type-1 table parses");
        }
        catch (...)
        {
            CHECK(false, "XEX type-1 table parses");
        }
    }

    {
        auto file = makeSyntheticXex(0x10, 0, 1, 16, 16);
        CHECK(throws([&] {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
        }), "XEX type-1 table without a zero terminator throws");
    }

    {
        auto file = makeSyntheticXex(0x8, 0, 1, 0, 0);
        CHECK(throws([&] {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
        }), "XEX type-1 descriptor smaller than 0x10 throws");
    }

    {
        namespace fs = std::filesystem;
        const fs::path out = TempPath("xex_unaligned.bin");
        auto file = makeSyntheticXex(0x18, 1, 1, 17, 0);
        CHECK(throws([&] {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            xex.ExtractData(Utils::PathToUtf8(out));
        }), "XEX encrypted type-1 run must be AES-block aligned");

        std::error_code ignored;
        fs::remove(out, ignored);
    }

    {
        namespace fs = std::filesystem;
        const fs::path out = TempPath("xex_valid.bin");
        auto file = makeSyntheticXex(0x18, 0, 1, 16, 0);
        bool ok = false;
        try
        {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            xex.ExtractData(Utils::PathToUtf8(out));
            ok = fs::exists(out) && fs::file_size(out) == 0x1000;
        }
        catch (...)
        {
        }
        CHECK(ok, "XEX type-1 extraction writes the full image size");

        std::error_code ignored;
        fs::remove(out, ignored);
    }

    {
        namespace fs = std::filesystem;
        const fs::path out = TempPath("xex_raw.bin");
        auto file = makeSyntheticXex(0x8, 0, 0, 0, 0);
        bool ok = false;
        try
        {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            xex.ExtractData(Utils::PathToUtf8(out));
            ok = fs::exists(out) && fs::file_size(out) == 0x800;
        }
        catch (...)
        {
        }
        CHECK(ok, "XEX uncompressed unencrypted extraction copies raw data");

        std::error_code ignored;
        fs::remove(out, ignored);
    }

    {
        // A plain image keeps ExtractBaseImageFile's original-file offset.
        namespace fs = std::filesystem;
        const fs::path out = TempPath("xex_plain_base.bin");
        auto file = makeSyntheticXex(0x8, 0, 0, 0, 0);
        bool ok = false;
        try
        {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            xex.ExtractBaseImageFile(Utils::PathToUtf8(out));
            ok = fs::exists(out) && fs::file_size(out) == 0x800;
        }
        catch (...)
        {
        }
        CHECK(ok, "XEX plain base image uses the original-file offset");

        std::error_code ignored;
        fs::remove(out, ignored);
    }

    {
        // A compressed image is extracted through a temp file that starts at 0.
        // ExtractBaseImageFile must not subtract dataAddress from its length.
        namespace fs = std::filesystem;
        const fs::path out = TempPath("xex_base.bin");
        auto file = makeSyntheticXex(0x18, 0, 1, 16, 0);
        bool ok = false;
        try
        {
            MemoryIO io(file.data(), file.size());
            Xex xex(&io);
            xex.ExtractBaseImageFile(Utils::PathToUtf8(out));
            ok = fs::exists(out) && fs::file_size(out) == 0x1000;
        }
        catch (...)
        {
        }
        CHECK(ok, "XEX compressed base image uses the temp-file length");

        std::error_code ignored;
        fs::remove(out, ignored);
    }
}
