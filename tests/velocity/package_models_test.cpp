#include "gpd_fixture.h"
#include "stfs_fixture.h"

#include "package/PackageContent.h"
#include "package/PackageSummary.h"
#include "package/TextDecoding.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace XboxInternals;

using namespace PackageEditing;
using namespace VelocityTest;

namespace
{
    PackageContents Contents()
    {
        PackageContents contents;
        contents.folders = {"Saves", "Saves\\Slot 1"};
        contents.files = {
            {"FFFE07D1.gpd", Bytes("XDBF....")},
            {"Saves\\Slot 1\\save.dat", Bytes("first slot")},
            {"Saves\\index.txt", Bytes("index")},
            {"readme.txt", Bytes("hello")},
        };
        return contents;
    }

    const PackageItem *Child(const std::vector<PackageItem> &items, const std::string &name)
    {
        for (const PackageItem &item : items)
            if (item.name == name)
                return &item;
        return nullptr;
    }

    std::vector<std::string> Describe(const std::vector<ExtractItem> &items)
    {
        std::vector<std::string> result;
        for (const ExtractItem &item : items)
            result.push_back(item.folder + item.entry.name);
        std::sort(result.begin(), result.end());
        return result;
    }
}

TEST(PackageContent, ReadsTheTreeWithPaths)
{
    TestPackage test(Contents());
    const std::vector<PackageItem> tree = ReadTree(test.package().GetFileListing());

    ASSERT_EQ(tree.size(), 3u);
    // folders before files
    EXPECT_EQ(tree[0].name, "Saves");
    EXPECT_TRUE(tree[0].folder);

    const PackageItem *slot = Child(tree[0].children, "Slot 1");
    ASSERT_NE(slot, nullptr);
    EXPECT_TRUE(slot->folder);
    EXPECT_EQ(slot->path, "Saves\\Slot 1");
    EXPECT_EQ(tree[0].children.front().name, "Slot 1");

    ASSERT_EQ(slot->children.size(), 1u);
    EXPECT_EQ(slot->children[0].path, "Saves\\Slot 1\\save.dat");
    EXPECT_FALSE(slot->children[0].folder);
    EXPECT_EQ(slot->children[0].size, 10u);

    const PackageItem *readme = Child(tree, "readme.txt");
    ASSERT_NE(readme, nullptr);
    EXPECT_EQ(readme->path, "readme.txt");
    EXPECT_EQ(readme->blocks, 1u);
}

TEST(PackageContent, JoinsAndSplitsPaths)
{
    EXPECT_EQ(JoinPackagePath("", "a.txt"), "a.txt");
    EXPECT_EQ(JoinPackagePath("Saves", "a.txt"), "Saves\\a.txt");
    EXPECT_EQ(JoinPackagePath("Saves\\", "a.txt"), "Saves\\a.txt");
    EXPECT_EQ(PackageFileName("Saves\\Slot 1\\save.dat"), "save.dat");
    EXPECT_EQ(PackageFileName("readme.txt"), "readme.txt");
}

TEST(PackageContent, ListsFilesToExtract)
{
    TestPackage test(Contents());
    const StfsFileListing listing = test.package().GetFileListing();

    EXPECT_EQ(Describe(AllFiles(listing)), (std::vector<std::string>{
            "FFFE07D1.gpd", "Saves/Slot 1/save.dat", "Saves/index.txt", "readme.txt"}));

    // a file goes straight into the destination, a folder keeps its name;
    // names match without regard to case, unknown paths are left out
    EXPECT_EQ(Describe(FilesToExtract(listing, {"README.TXT", "saves\\slot 1", "missing.bin"})),
            (std::vector<std::string>{"Slot 1/save.dat", "readme.txt"}));
    EXPECT_EQ(Describe(FilesToExtract(listing, {"Saves"})),
            (std::vector<std::string>{"Saves/Slot 1/save.dat", "Saves/index.txt"}));
}

TEST(PackageContent, FindsGpdTitleIds)
{
    PackageContents contents;
    contents.folders = {"Folder"};
    contents.files = {
        {"FFFE07D1.gpd", Bytes("a")},
        {"4D5307E6.GPD", Bytes("b")},
        {"notes.gpd", Bytes("c")},
        {"Folder\\58410889.gpd", Bytes("d")},
        {"12345678.txt", Bytes("e")},
    };
    TestPackage test(contents);
    std::vector<u32> ids = GpdTitleIds(test.package().GetFileListing());
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(ids, (std::vector<u32>{0x4D5307E6, 0xFFFE07D1}));
}

TEST(PackageSummary, ReadsTheHeader)
{
    PackageContents contents;
    contents.thumbnail = FakePng(24);
    TestPackage test(contents);
    StfsPackage &package = test.package();
    package.metaData->profileID[0] = 0xE0;
    package.metaData->deviceID[19] = 0xAB;

    const PackageSummary summary = ReadSummary(package);
    EXPECT_FALSE(summary.pec);
    EXPECT_EQ(summary.magic, static_cast<u32>(Magic::CON));
    EXPECT_EQ(summary.magicName, "CON");
    EXPECT_EQ(summary.displayName, L"A Save");
    EXPECT_EQ(summary.contentType, "Saved Game");
    EXPECT_EQ(summary.titleId, 0x4D5307E6u);
    EXPECT_EQ(summary.profileId, "E000000000000000");
    EXPECT_EQ(summary.deviceId, std::string(38, '0') + "AB");
    EXPECT_EQ(summary.thumbnail.size(), 24u);
    EXPECT_TRUE(summary.idsEditable);
    EXPECT_FALSE(summary.signedByMicrosoft);
}

TEST(PackageSummary, LivePackagesAreSignedByMicrosoft)
{
    PackageContents contents;
    contents.magic = Magic::LIVE;
    TestPackage test(contents);
    const PackageSummary summary = ReadSummary(test.package());
    EXPECT_EQ(summary.magicName, "LIVE");
    EXPECT_FALSE(summary.idsEditable);
    EXPECT_TRUE(summary.signedByMicrosoft);
}

TEST(PackageSummary, ParsesHexIds)
{
    const u8 bytes[] = {0x01, 0xAB, 0xFF};
    EXPECT_EQ(HexString(bytes, 3), "01ABFF");

    EXPECT_EQ(ParseHexString(" 01abFF ", 3), (std::vector<u8>{0x01, 0xAB, 0xFF}));
    EXPECT_FALSE(ParseHexString("01AB", 3));
    EXPECT_FALSE(ParseHexString("01ABFF00", 3));
    EXPECT_FALSE(ParseHexString("01AG FF", 3));
    // QtHelpers let "0x" through and parsed it as a zero byte
    EXPECT_FALSE(ParseHexString("0x01AB", 3));
}

TEST(TextDecoding, HonoursByteOrderMarks)
{
    EXPECT_EQ(DecodeText(QByteArray("\xEF\xBB\xBFgr\xC3\xBC\xC3\x9F", 9)), QString::fromUtf8("grüß"));
    EXPECT_EQ(DecodeText(QByteArray("\xFF\xFEh\0i\0", 6)), "hi");
    EXPECT_EQ(DecodeText(QByteArray("\xFE\xFF\0h\0i", 6)), "hi");
}

TEST(TextDecoding, FallsBackToLatin1)
{
    EXPECT_EQ(DecodeText(QByteArray("gr\xC3\xBC\xC3\x9F")), QString::fromUtf8("grüß"));
    // not UTF-8: Windows-1252 from a PC
    EXPECT_EQ(DecodeText(QByteArray("gr\xFC\xDF")), QString::fromUtf8("grüß"));
    // a replacement character that is really in the file stays UTF-8
    EXPECT_EQ(DecodeText(QByteArray("a\xEF\xBF\xBD")), QString::fromUtf8("a\xEF\xBF\xBD"));
}
