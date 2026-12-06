// XDBF (GPD) parsing: corrupt files, setting types and FILETIME conversion.

#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/Gpd/Xdbf.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

TEST(Xdbf, Corrupt)
{
    namespace fs = std::filesystem;

    std::vector<u8> buffer(0x40, 0);
    putBE32(buffer, 0x00, 0x58444246);  // "XDBF"
    putBE32(buffer, 0x04, 1);           // version
    putBE32(buffer, 0x08, 0x12);        // entry table length
    putBE32(buffer, 0x0C, 1);           // entry count
    putBE32(buffer, 0x10, 8);           // free-mem table length
    putBE32(buffer, 0x14, 1);           // free-mem entry count
    buffer[0x18] = 0x00;
    buffer[0x19] = 0x7F;                // unknown entry type

    const fs::path path = TempPath("corrupt.xdbf");
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char *>(buffer.data()),
                   static_cast<std::streamsize>(buffer.size()));
    }

    // Unknown entry types are legal; the contract is "no UB, no crash".
    try
    {
        Xdbf xdbf(Utils::PathToUtf8(path));
        (void)xdbf;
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

    std::error_code ignored;
    fs::remove(path, ignored);
}

TEST(Xdbf, FileTimeConversion)
{
    using namespace std::chrono;
    using XboxInternals::ToFileTime;
    using XboxInternals::ToTimePoint;

    // A FILETIME is 100 ns ticks since 1601-01-01 UTC.
    CHECK(ToTimePoint(FileTime{ 0, 0 }) == sys_days(year(1601) / January / 1),
          "FILETIME 0 is 1601-01-01");
    CHECK(ToTimePoint(FileTime{ 0x019DB1DE, 0xD53E8000 }) == sys_days(year(1970) / January / 1),
          "the Unix epoch in FILETIME");

    const FileTimePoint in2009 = ToTimePoint(FileTime{ 0x01C9C380, 0 });
    CHECK(floor<seconds>(in2009) == sys_seconds(seconds(1240428288)), "a 2009 timestamp decodes");

    // every tick survives the trip, also before 1970 and past the last valid
    // FILETIME (the top bit set, which only a damaged file holds)
    const FileTime samples[] = { { 0, 1 }, { 0x01C9C380, 0x12345677 }, { 0x019DB1DE, 0xD53E7FFF },
                                 { 0x7FFFFFFF, 0xFFFFFFFF }, { 0xFFFFFFFF, 0xFFFFFFFF } };
    for (const FileTime &sample : samples)
    {
        const FileTime back = ToFileTime(ToTimePoint(sample));
        CHECK(back.highDateTime == sample.highDateTime && back.lowDateTime == sample.lowDateTime,
              "a FILETIME round-trips through FileTimePoint");
    }

    const FileTimePoint withMs = sys_seconds(seconds(1234567890)) + milliseconds(123);
    CHECK(ToTimePoint(ToFileTime(withMs)) == withMs, "milliseconds round-trip through FILETIME");
    const FileTimePoint pre1970 = sys_seconds(seconds(-1)) + FileTimeTicks(1);
    CHECK(ToTimePoint(ToFileTime(pre1970)) == pre1970, "a time before 1970 round-trips");

    // GPDs store 0 for "no time"
    CHECK(!XboxInternals::ToOptionalTimePoint(FileTime{ 0, 0 }), "FILETIME 0 is no time");
    const FileTime none = ToFileTime(std::optional<FileTimePoint>());
    CHECK(none.highDateTime == 0 && none.lowDateTime == 0, "no time is written as 0");
}

TEST(Xdbf, SettingTypesMatchTheStoredByte)
{
    // A GPD with two settings: an Int32 (type byte 1) and a UnicodeString
    // (type byte 4). SettingEntryType once started at 0x100, so no setting read
    // from a file had a known type and none of their values were read.
    constexpr std::size_t kTable = 0x18;                // entry table: 4 entries
    constexpr std::size_t kFree = kTable + 4 * 0x12;    // free memory table: 2 entries
    constexpr std::size_t kData = kFree + 2 * 8;
    constexpr u32 kIntSize = 0x18;
    constexpr u32 kStringSize = 0x18 + 3 * 2;           // "Hi" and the terminator

    std::vector<u8> file(kData + kIntSize + kStringSize, 0);
    putBE32(file, 0x00, 0x58444246);    // "XDBF"
    putBE32(file, 0x04, 0x10000);
    putBE32(file, 0x08, 4);             // entry table length
    putBE32(file, 0x0C, 2);             // entries
    putBE32(file, 0x10, 2);             // free memory table length
    putBE32(file, 0x14, 1);             // free memory entries

    putBE16(file, kTable, 3);           // Setting
    putBE64(file, kTable + 2, 0x10040013);
    putBE32(file, kTable + 10, 0);
    putBE32(file, kTable + 14, kIntSize);
    putBE16(file, kTable + 0x12, 3);
    putBE64(file, kTable + 0x14, 0x402C0011);
    putBE32(file, kTable + 0x1C, kIntSize);
    putBE32(file, kTable + 0x20, kStringSize);

    putBE32(file, kFree, kIntSize + kStringSize);
    putBE32(file, kFree + 4, 0xFFFFFFFF - (kIntSize + kStringSize));

    putBE32(file, kData, 0x10040013);
    file[kData + 8] = 1;                // Int32
    putBE32(file, kData + 0x10, 1234);

    const std::size_t text = kData + kIntSize;
    putBE32(file, text, 0x402C0011);
    file[text + 8] = 4;                 // UnicodeString
    putBE32(file, text + 0x10, 3 * 2);
    putBE16(file, text + 0x18, 'H');
    putBE16(file, text + 0x1A, 'i');

    const std::filesystem::path path = TempPath("settings.gpd");
    ASSERT_TRUE(writeTestFile(path, file));
    {
        GpdBase gpd(Utils::PathToUtf8(path));
        ASSERT_EQ(gpd.settings.size(), 2u);
        EXPECT_EQ(gpd.settings[0].type, SettingEntryType::Int32);
        EXPECT_EQ(gpd.settings[0].int32, 1234u);
        EXPECT_EQ(gpd.settings[1].type, SettingEntryType::UnicodeString);
        EXPECT_EQ(gpd.settings[1].str, L"Hi");
        gpd.Close();
    }

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

// Entry lengths were trusted. Sync data is read as fixed fields whatever its
// length, so such a file opened and Clean() then allocated the length whole,
// up to 4 GiB; a huge address wrapped into the header. Every entry has to lie
// in the file now.
TEST(Xdbf, EntriesLieInTheFile)
{
    constexpr std::size_t kTable = 0x18;                // one entry
    constexpr std::size_t kFree = kTable + 0x12;        // one free memory entry
    constexpr std::size_t kData = kFree + 8;
    constexpr u32 kSyncSize = 0x18;

    auto gpd = [&](u32 address, u32 length) {
        std::vector<u8> file(kData + kSyncSize, 0);
        putBE32(file, 0x00, 0x58444246);    // "XDBF"
        putBE32(file, 0x04, 0x10000);
        putBE32(file, 0x08, 1);             // entry table length
        putBE32(file, 0x0C, 1);
        putBE32(file, 0x10, 1);             // free memory table length
        putBE32(file, 0x14, 1);
        putBE16(file, kTable, 1);           // Achievement
        putBE64(file, kTable + 2, 0x200000000);     // the sync data
        putBE32(file, kTable + 10, address);
        putBE32(file, kTable + 14, length);
        putBE32(file, kFree, kSyncSize);
        putBE32(file, kFree + 4, 0xFFFFFFFF - kSyncSize);
        return file;
    };

    const std::filesystem::path path = TempPath("entry_extent.gpd");
    auto opens = [&](const std::vector<u8> &file) {
        EXPECT_TRUE(writeTestFile(path, file));
        try
        {
            Xdbf xdbf(Utils::PathToUtf8(path));
            return true;
        }
        catch (const XboxInternals::Error &)
        {
            return false;
        }
    };

    EXPECT_TRUE(opens(gpd(0, kSyncSize)));
    EXPECT_FALSE(opens(gpd(0, 0xFFFFFFF0)));
    EXPECT_FALSE(opens(gpd(1, kSyncSize)));
    EXPECT_FALSE(opens(gpd(0xFFFFFFF0, kSyncSize)));

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}
