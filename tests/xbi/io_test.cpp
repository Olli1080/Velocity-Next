// MemoryIO, FileIO and the multi-file IO used for split images.

#include <XboxInternals/Utils.h>
#include <XboxInternals/ByteOrder.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/IO/LocalIndexableMultiFileIO.h>
#include <XboxInternals/IO/MemoryIO.h>

#include "test_helpers.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

TEST(Io, MemoryIO)
{
    u8 raw[256] = {};

    MemoryIO io(raw, sizeof(raw));
    io.SetEndian(EndianType::Little);
    io.Write(static_cast<u32>(0x11223344));
    io.Write(static_cast<u16>(0xBEEF));
    io.Write(static_cast<u64>(0x0102030405060708ull));
    io.Write(std::string("hello"));

    io.SetPosition(0);
    CHECK(io.ReadDword() == 0x11223344u, "little-endian DWORD round-trip");
    CHECK(io.ReadWord() == 0xBEEFu, "little-endian WORD round-trip");
    CHECK(io.ReadUInt64() == 0x0102030405060708ull, "little-endian UINT64 round-trip");
    CHECK(io.ReadString() == "hello", "NUL-terminated string round-trip");

    u8 fp[16] = {};
    MemoryIO fpio(fp, sizeof(fp));
    fpio.SetEndian(EndianType::Little);
    fpio.Write(static_cast<u32>(0x3F800000)); // 1.0f
    fpio.Write(static_cast<u64>(0x3FF0000000000000ull)); // 1.0
    fpio.SetPosition(0);
    CHECK(fpio.ReadFloat() == 1.0f, "little-endian Float bit round-trip");
    CHECK(fpio.ReadDouble() == 1.0, "little-endian Double bit round-trip");

    u8 be[16] = {};
    MemoryIO big(be, sizeof(be));
    big.SetEndian(EndianType::Big);
    big.Write(static_cast<u32>(0x11223344));
    CHECK(be[0] == 0x11 && be[1] == 0x22 && be[2] == 0x33 && be[3] == 0x44,
          "big-endian DWORD is written MSB first");
    big.SetPosition(0);
    CHECK(big.ReadDword() == 0x11223344u, "big-endian DWORD round-trip");

    // Bounds rejection: a fixed window must refuse both directions.
    CHECK(throws([&] {
        MemoryIO tiny(raw, 2);
        tiny.ReadDword();
    }), "read past the end throws");

    CHECK(throws([&] {
        MemoryIO tiny(raw, 2);
        u8 two[4] = {1, 2, 3, 4};
        tiny.WriteBytes(two, sizeof(two));
    }), "write past the end throws");

    CHECK(throws([&] {
        MemoryIO tiny(raw, 2);
        tiny.SetPosition(3);
    }), "seek past the end throws");
}

TEST(Io, BigEndianLayout)
{
    static_assert(ByteOrder::Swap(static_cast<u16>(0x1122)) == 0x2211);
    static_assert(ByteOrder::Swap(0x11223344u) == 0x44332211u);
    static_assert(ByteOrder::Swap(0x0102030405060708ull) == 0x0807060504030201ull);
    static_assert(ByteOrder::Swap(static_cast<u8>(0xAB)) == 0xAB);

    u8 raw[17] = {};
    MemoryIO io(raw, sizeof(raw));
    io.Write(static_cast<u16>(0x1122));
    io.WriteInt24(0x334455);
    io.Write(static_cast<u32>(0x66778899));
    io.Write(static_cast<u64>(0x0102030405060708ull));

    const u8 expected[17] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99,
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    CHECK(std::memcmp(raw, expected, sizeof(raw)) == 0, "big-endian writes put the high byte first");

    io.SetPosition(0);
    CHECK(io.ReadWord() == 0x1122u, "big-endian WORD read");
    CHECK(io.ReadInt24() == 0x334455u, "big-endian INT24 read");
    CHECK(io.ReadDword() == 0x66778899u, "big-endian DWORD read");
    CHECK(io.ReadUInt64() == 0x0102030405060708ull, "big-endian UINT64 read");

    // a value of more than 24 bits used to lose its top byte
    io.SetPosition(2);
    EXPECT_THROW(io.WriteInt24(0x1000000), XboxInternals::Error);
    io.SetPosition(2);
    CHECK(io.ReadInt24() == 0x334455u, "a rejected INT24 leaves the bytes alone");
}

TEST(Io, FileIOReadWritePosition)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("fileio_rw.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    {
        FileIO io(Utils::PathToUtf8(path), true);
        CHECK(io.GetPosition() == 0, "FileIO starts at position 0");

        io.WriteBytes(reinterpret_cast<u8*>(const_cast<char*>("abcdefgh")), 8);
        CHECK(io.GetPosition() == 8, "FileIO write advances the position");

        // A read-write fstream has separate get/put pointers; BaseIO has one.
        io.SetPosition(0);
        u8 buf[8] = {};
        io.ReadBytes(buf, 4);
        CHECK(std::memcmp(buf, "abcd", 4) == 0, "FileIO reads after a write");
        CHECK(io.GetPosition() == 4, "FileIO read advances the position");

        // A write after a read must continue at the read position, not at
        // the stale put pointer.
        io.WriteBytes(reinterpret_cast<u8*>(const_cast<char*>("WXYZ")), 4);
        CHECK(io.GetPosition() == 8, "FileIO write continues after the read");

        io.SetPosition(0);
        io.ReadBytes(buf, 8);
        CHECK(std::memcmp(buf, "abcdWXYZ", 8) == 0,
              "FileIO read/write share one logical position");

        // A read after a write must continue at the write position.
        io.SetPosition(0);
        io.WriteBytes(reinterpret_cast<u8*>(const_cast<char*>("1234")), 4);
        io.ReadBytes(buf, 4);
        CHECK(std::memcmp(buf, "WXYZ", 4) == 0, "FileIO reads after the write");

        io.SetPosition(0);
        io.ReadBytes(buf, 8);
        CHECK(std::memcmp(buf, "1234WXYZ", 8) == 0,
              "FileIO interleaved read/write keeps one position");

        CHECK(io.Length() == 8, "FileIO Length follows appends");

        // A failed read must not poison the stream for later operations.
        CHECK(throws([&] {
            io.SetPosition(0x100);
            u8 one = 0;
            io.ReadBytes(&one, 1);
        }), "FileIO read past EOF throws");
        io.SetPosition(0);
        u8 first = 0;
        io.ReadBytes(&first, 1);
        CHECK(first == '1', "FileIO reads again after a failed read");
    }

    fs::remove(path, ignored);
}

namespace
{
// "Ordner äöü/日本語.bin" as UTF-8 bytes: Latin-1 and CJK, so on Windows it
// needs more than any single ANSI code page.
const std::u8string kNonAnsiName = u8"Ordner äöü/日本語.bin";

std::string AsString(const std::u8string &text)
{
    return std::string(reinterpret_cast<const char *>(text.data()), text.size());
}
}

TEST(Io, Utf8PathsRoundTrip)
{
    const std::string utf8 = AsString(kNonAnsiName);
    const std::filesystem::path path = Utils::Utf8ToPath(utf8);

    CHECK(path.u8string() == kNonAnsiName, "Utf8ToPath reads the bytes as UTF-8");
    CHECK(Utils::PathToUtf8(path) == utf8, "PathToUtf8 gives the same bytes back");
    CHECK(Utils::PathToUtf8(path.filename()) == AsString(u8"日本語.bin"),
          "the file name survives on its own");
}

TEST(Io, FileIOOpensANonAnsiPath)
{
    namespace fs = std::filesystem;

    const fs::path dir = TempPath(AsString(u8"utf8_ä日"));
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);
    const fs::path path = dir / u8"日本語 ü.bin";

    {
        FileIO io(Utils::PathToUtf8(path), true);
        io.WriteBytes(reinterpret_cast<u8*>(const_cast<char*>("data")), 4);
    }
    CHECK(fs::file_size(path) == 4, "FileIO created the file under its real name");

    std::string joined;
    CHECK(Utils::SafeJoin(Utils::PathToUtf8(dir), AsString(u8"日本語 ü.bin"), joined),
          "SafeJoin accepts a non-ANSI name");
    {
        FileIO io(joined);
        u8 buf[4] = {};
        io.ReadBytes(buf, 4);
        CHECK(std::memcmp(buf, "data", 4) == 0, "FileIO reads it back through the joined path");
    }

    fs::remove_all(dir, ignored);
}

TEST(Io, Utf8ToPathRejectsInvalidUtf8OnWindows)
{
    const std::string notUtf8("caf\xE9.bin");    // Latin-1 é
#ifdef _WIN32
    CHECK(throws([&] { Utils::Utf8ToPath(notUtf8); }),
          "Windows has no byte path, so invalid UTF-8 is an error");
#else
    CHECK(Utils::PathToUtf8(Utils::Utf8ToPath(notUtf8)) == notUtf8,
          "POSIX paths are bytes and pass through unchanged");
#endif
}

TEST(Io, IndexableMultiFileIO)
{
    namespace fs = std::filesystem;

    const fs::path dir = TempPath("indexable");
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir, ignored);

    {
        std::ofstream f1(dir / "01.bin", std::ios::binary | std::ios::trunc);
        f1.write("abcdefgh", 8);
        std::ofstream f2(dir / "02.bin", std::ios::binary | std::ios::trunc);
        f2.write("ijklmnop", 8);
    }

    {
        LocalIndexableMultiFileIO io(Utils::PathToUtf8(dir));

        // Writing 12 bytes from position 4 ends exactly at the last part.
        std::vector<u8> payload(12, 'Z');
        io.SetPosition(u32{4}, 0);
        CHECK(!throws([&] { io.WriteBytes(payload.data(), 12); }),
              "MultiFileIO writes to the end of the last part");

        u32 addr = 0, index = 0;
        io.GetPosition(&addr, &index);
        CHECK(addr == 8 && index == 1,
              "MultiFileIO position after a boundary write");

        std::vector<u8> back(12);
        io.SetPosition(u32{4}, 0);
        io.ReadBytes(back.data(), static_cast<u32>(back.size()));
        CHECK(back == payload, "MultiFileIO reads across a part boundary");

        io.GetPosition(&addr, &index);
        CHECK(addr == 8 && index == 1,
              "MultiFileIO position after a boundary read");

        // Past the end must throw before any byte is read.
        io.SetPosition(u32{4}, 0);
        CHECK(throws([&] {
            std::vector<u8> over(13);
            io.ReadBytes(over.data(), static_cast<u32>(over.size()));
        }), "MultiFileIO rejects a read past the last part");
    }

    const auto readAll = [](const fs::path &p) {
        std::ifstream in(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>());
    };
    CHECK(readAll(dir / "01.bin") == "abcdZZZZ", "MultiFileIO wrote the first part");
    CHECK(readAll(dir / "02.bin") == "ZZZZZZZZ", "MultiFileIO wrote the second part");

    fs::remove_all(dir, ignored);
}
