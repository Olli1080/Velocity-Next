// XDBF (GPD) parsing: corrupt files, setting types and FILETIME conversion.

#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/Gpd/Xdbf.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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
    // A FILETIME is 100 ns ticks since 1601; time_t is seconds since 1970.
    FileTime zero = {0, 0};
    CHECK(XdbfHelpers::FILETIMEtoTimeT(zero) == -11644473600LL,
          "FILETIME 0 decodes to 1601-01-01");
    CHECK(XdbfHelpers::FILETIMEtoMilliseconds(zero) == 0,
          "FILETIME 0 has zero milliseconds");

    FileTime tick = {0, 1};
    CHECK(XdbfHelpers::FILETIMEtoTimeT(tick) == -11644473600LL,
          "a sub-second pre-1970 time floors");
    CHECK(XdbfHelpers::FILETIMEtoMilliseconds(tick) == 0,
          "a sub-second pre-1970 time has no milliseconds");

    FileTime in2009 = {0x01C9C380, 0};
    CHECK(XdbfHelpers::FILETIMEtoTimeT(in2009) == 1240428288LL,
          "a 2009 timestamp decodes");
    CHECK(static_cast<unsigned int>(XdbfHelpers::FILETIMEtoTimeT(zero)) == 1240428288u,
          "an unset FILETIME truncates to the 2009 value");

    FileTime withMs = XdbfHelpers::TimeTtoFILETIME(1234567890, 123);
    CHECK(XdbfHelpers::FILETIMEtoTimeT(withMs) == 1234567890LL,
          "seconds round-trip through FILETIME");
    CHECK(XdbfHelpers::FILETIMEtoMilliseconds(withMs) == 123,
          "milliseconds round-trip through FILETIME");

    FileTime pre1970 = XdbfHelpers::TimeTtoFILETIME(-1, 0);
    CHECK(XdbfHelpers::FILETIMEtoTimeT(pre1970) == -1LL,
          "pre-1970 seconds round-trip");
    CHECK(XdbfHelpers::FILETIMEtoMilliseconds(pre1970) == 0,
          "pre-1970 milliseconds are not negative");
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
        EXPECT_EQ(gpd.settings[0].type, Int32);
        EXPECT_EQ(gpd.settings[0].int32, 1234u);
        EXPECT_EQ(gpd.settings[1].type, UnicodeString);
        EXPECT_EQ(gpd.settings[1].str, L"Hi");
        gpd.Close();
    }

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}
