// FATX erase ranges, name comparison, file extents and FAT date/time packing.

#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include "test_helpers.h"

#include <ctime>
#include <vector>

using namespace XbiTest;

TEST(Fatx, MSTimeRoundTrip)
{
    // FATX directory entries store FAT-style date/time pairs, and the
    // helpers are also used for STFS metadata timestamps. The year used to
    // be offset by -4 and masked with 0xEF, which broke 1996, 2028, 2030:
    // a year with bit 4 set came back 16 years later.
    const int years[] = {1980, 1996, 2012, 2024, 2028, 2030, 2044, 2050};

    for (int year : years)
    {
        std::tm tm{};
        tm.tm_year = year - 1900;
        tm.tm_mon = 5;
        tm.tm_mday = 15;
        tm.tm_hour = 13;
        tm.tm_min = 37;
        tm.tm_sec = 20;
        tm.tm_isdst = -1;

        const std::time_t t = std::mktime(&tm);
        const MSTime back = DWORDToMSTime(MSTimeToDWORD(TimetToMSTime(t)));

        CHECK(back.year == year && back.month == 6 && back.monthDay == 15 &&
              back.hours == 13 && back.minutes == 37 && back.seconds == 20,
              "MSTime/FAT date-time round-trip");
    }

    // FAT stores seconds in two-second units: 21 must come back as 20.
    MSTime odd{};
    odd.year = 2024;
    odd.month = 6;
    odd.monthDay = 15;
    odd.hours = 13;
    odd.minutes = 37;
    odd.seconds = 21;
    CHECK(DWORDToMSTime(MSTimeToDWORD(odd)).seconds == 20,
          "FAT timestamp rounds seconds down to two-second units");
}

TEST(Fatx, EraseRanges)
{
    std::vector<u32> list = {1, 2, 3, 5, 7};
    FatxIO::EraseIndexRanges(list, std::vector<Range>{{0, 3}, {3, 2}});
    CHECK(list.empty(), "FATX erases used ranges in descending order");

    list = {1, 2, 3, 5, 7};
    FatxIO::EraseIndexRanges(list, std::vector<Range>{{3, 2}, {0, 3}});
    CHECK(list.empty(), "FATX erases ranges in any input order");

    list = {1, 2, 3, 5, 7, 9};
    FatxIO::EraseIndexRanges(list, std::vector<Range>{{1, 2}, {4, 2}});
    CHECK(list == std::vector<u32>{1, 5}, "FATX keeps the clusters that were not used");

    list = {1, 2};
    CHECK(throws([&] {
        FatxIO::EraseIndexRanges(list, std::vector<Range>{{1, 5}});
    }), "FATX rejects an out-of-bounds erase range");
}

TEST(Fatx, FileExtents)
{
    Partition part{};
    part.clusterSize = 0x4000;
    part.clusterStartingAddress = 0x100000;
    part.clusterCount = 64;

    const u32 fileSize = 5 * 0x4000 - 100;
    std::vector<u32> chain{1, 2, 3, 7, 9};
    std::vector<FileExtent> extents;

    CHECK(FatxDrive::ComputeFileExtents(&part, fileSize, chain, extents),
          "contiguous FATX runs are mapped");
    CHECK(extents.size() == 3, "FATX extents split at cluster gaps");
    if (extents.size() == 3)
    {
        CHECK(extents[0].fileOffset == 0 && extents[0].deviceOffset == 0x100000 &&
                extents[0].length == 3 * 0x4000, "first extent covers the run");
        CHECK(extents[1].fileOffset == 3 * 0x4000 &&
                extents[1].deviceOffset == 0x100000 + 6 * 0x4000 &&
                extents[1].length == 0x4000, "second extent starts after the gap");
        CHECK(extents[2].fileOffset == 4 * 0x4000 &&
                extents[2].deviceOffset == 0x100000 + 8 * 0x4000 &&
                extents[2].length == 0x4000 - 100, "last extent is clamped to fileSize");
    }

    std::vector<FileExtent> shortExtents;
    CHECK(!FatxDrive::ComputeFileExtents(&part, fileSize, std::vector<u32>{1, 2}, shortExtents),
          "a chain shorter than the file is rejected");

    std::vector<FileExtent> badExtents;
    CHECK(!FatxDrive::ComputeFileExtents(&part, fileSize, std::vector<u32>{0, 1}, badExtents),
          "cluster 0 is rejected");
    CHECK(!FatxDrive::ComputeFileExtents(&part, fileSize,
                  std::vector<u32>{65}, badExtents),
          "a cluster past clusterCount is rejected");

    CHECK(FatxDrive::ComputeFileExtents(&part, 0, std::vector<u32>{}, extents) &&
            extents.empty(), "an empty file has no extents");
}

TEST(Fatx, NamesEqual)
{
    CHECK(FatxDrive::NamesEqual("foo.bin", "FOO.BIN"),
          "FATX names compare case-insensitively");
    CHECK(FatxDrive::NamesEqual("Name.Txt", "nAME.tXT"),
          "FATX names fold in both directions");
    CHECK(!FatxDrive::NamesEqual("foo.bin", "foo.bi"),
          "FATX names compare length first");
}
