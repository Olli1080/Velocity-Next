// Garbage input for every image opener, and safe extraction paths.

#include <XboxInternals/AvatarAsset/AvatarAsset.h>
#include <XboxInternals/Disc/ISO.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

TEST(Robustness, SafeExtractionPaths)
{
    namespace fs = std::filesystem;

    CHECK(Utils::IsSafeRelativePath("a/b.txt"), "safe path accepts nested relative names");
    CHECK(!Utils::IsSafeRelativePath("../x"), "safe path rejects leading '..'");
    CHECK(!Utils::IsSafeRelativePath("a/../b"), "safe path rejects an inner '..'");
    CHECK(!Utils::IsSafeRelativePath("a/./b"), "safe path rejects an inner '.'");
    CHECK(!Utils::IsSafeRelativePath("/abs"), "safe path rejects absolute paths");
    CHECK(!Utils::IsSafeRelativePath("C:/x"), "safe path rejects drive/ADS separators");
    CHECK(!Utils::IsSafeRelativePath("a:b"), "safe path rejects ADS separators");
    CHECK(!Utils::IsSafeRelativePath(""), "safe path rejects empty names");

    std::string joined;
    CHECK(Utils::SafeJoin("/tmp/out", "a/b.txt", joined),
          "safe join accepts a relative path");
    CHECK(fs::path(joined) == (fs::path("/tmp/out") / "a" / "b.txt"),
          "safe join keeps the root prefix");
    CHECK(!Utils::SafeJoin("/tmp/out", "../x", joined),
          "safe join rejects traversal");
}

TEST(Robustness, GarbageImages)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("garbage.bin");

    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        for (int i = 0; i < 128; ++i)
            file.put(static_cast<char>(0xA5));
    }

    {
        XboxInternals::Iso::IsoImage image;
        CHECK(!image.open(Utils::PathToUtf8(path)), "garbage ISO is rejected");
        CHECK(!image.open(Utils::PathToUtf8(TempPath("missing.iso"))), "missing ISO is rejected");
    }

    {
        // StfsPackage takes a path and parses in its constructor; either it
        // rejects the header or it throws. Both are fine, a crash is not.
        (void)throws([&] {
            StfsPackage package(Utils::PathToUtf8(path));
            (void)package;
        });
    }

    std::error_code ignored;
    fs::remove(path, ignored);
}

namespace
{
    void WriteFile(const std::filesystem::path &path, const std::vector<u8> &data)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
    }

    // One GDF directory record: no subtrees, then sector, size, attributes, name.
    void PutIsoRecord(std::vector<u8> &image, std::size_t offset, u32 sector, u32 size, u8 attributes,
            const std::string &name)
    {
        putLE32(image, offset, 0);
        putLE32(image, offset + 4, sector);
        putLE32(image, offset + 8, size);
        image[offset + 0x0C] = attributes;
        image[offset + 0x0D] = static_cast<u8>(name.size());
        std::copy(name.begin(), name.end(), image.begin() + static_cast<std::ptrdiff_t>(offset + 0x0E));
    }
}

// A name missing from a folder kept the folder's own match and looked for it
// again, forever, which hung the GUI when a file was opened from the image.
TEST(Robustness, IsoLookupOfAMissingFile)
{
    constexpr std::size_t kSector = 0x800;
    std::vector<u8> image(36 * kSector, 0);
    std::fill(image.begin() + 33 * kSector, image.begin() + 35 * kSector, u8{0xFF});

    // the volume descriptor in sector 32, with the root directory in sector 33
    const std::string magic = "MICROSOFT*XBOX*MEDIA";
    std::copy(magic.begin(), magic.end(), image.begin() + 32 * kSector);
    std::copy(magic.begin(), magic.end(), image.begin() + 32 * kSector + 0x7EC);
    putLE32(image, 32 * kSector + 20, 33);
    putLE32(image, 32 * kSector + 24, kSector);

    PutIsoRecord(image, 33 * kSector, 34, kSector, 0x10, "DIR");
    PutIsoRecord(image, 34 * kSector, 35, 4, 0x20, "A.BIN");
    std::fill_n(image.begin() + 35 * kSector, 4, u8{0x5A});

    const std::filesystem::path path = TempPath("lookup.iso");
    WriteFile(path, image);

    {
        XboxInternals::Iso::IsoImage iso;
        ASSERT_TRUE(iso.open(Utils::PathToUtf8(path)));
        iso.GetFileListing();
        GdfxFileEntry *found = iso.GetFileEntry("DIR\\A.BIN");
        ASSERT_NE(found, nullptr);
        EXPECT_EQ(found->size, 4u);
        EXPECT_EQ(iso.GetFileEntry("dir/a.bin"), found);
        EXPECT_THROW(iso.GetFileEntry("DIR\\missing.bin"), XboxInternals::Error);
        EXPECT_THROW(iso.GetFileEntry("missing\\A.BIN"), XboxInternals::Error);
        EXPECT_THROW(iso.GetFileEntry("DIR\\A.BIN\\deeper"), XboxInternals::Error);
    }

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

// The color table's entry count was trusted: 0xFFFFFFFF entries asked for
// about 100 GB before the first read failed.
TEST(Robustness, AvatarColorTableCount)
{
    std::vector<u8> asset(0x27, 0);
    putBE32(asset, 0, 0x53545242);     // "STRB"
    asset[0x04] = 0;                    // no stored block alignment
    asset[0x05] = 0;                    // big endian
    asset[0x16] = 1;                    // block id size
    asset[0x17] = 4;                    // block span size

    // one color table block (id 7): data length, field size, then the count
    asset[0x1A] = 7;
    putBE32(asset, 0x1B, 4);
    putBE32(asset, 0x1F, 4);
    putLE32(asset, 0x23, 0xFFFFFFFF);

    const std::filesystem::path path = TempPath("colors.bin");
    WriteFile(path, asset);
    EXPECT_THROW(AvatarAsset{Utils::PathToUtf8(path)}, XboxInternals::Error);

    // the same table with the one entry it has room for still reads
    putLE32(asset, 0x23, 1);
    asset.resize(0x27 + 0x18, 0x11);
    WriteFile(path, asset);
    EXPECT_NO_THROW(AvatarAsset{Utils::PathToUtf8(path)});

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}
