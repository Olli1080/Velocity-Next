// XDBF (GPD) parsing of corrupt files and FILETIME conversion.

#include <XboxInternals/Gpd/Xdbf.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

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
        Xdbf xdbf(path.string());
        (void)xdbf;
    }
    catch (const std::string &)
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
