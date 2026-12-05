// Hex and decimal text (XboxInternals/Hex.h) and the IDs, names and URLs
// built with it; case folding of names (XboxInternals/AsciiCase.h).

#include <XboxInternals/AsciiCase.h>
#include <XboxInternals/Gpd/AvatarAwardGpd.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Hex.h>
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <vector>

using namespace XboxInternals;

TEST(Hex, FormatsNumbersAndBytes)
{
    EXPECT_EQ(Hex::Number(0x4D5307E6), "4D5307E6");
    EXPECT_EQ(Hex::Number(0xAB, 8), "000000AB");
    EXPECT_EQ(Hex::Number(0), "0");
    EXPECT_EQ(Hex::LowerNumber(0x4D5307E6), "4d5307e6");
    EXPECT_EQ(Hex::Number(0x123456789ABCull, 12), "123456789ABC");

    const u8 bytes[] = {0x00, 0x0F, 0xA0, 0xFF};
    EXPECT_EQ(Hex::Bytes(bytes, 4), "000FA0FF");
    EXPECT_EQ(Hex::Bytes(bytes, 0), "");
}

TEST(Hex, ParsesOnlyWholeNumbers)
{
    EXPECT_EQ(Hex::ParseNumber("4d5307E6", 8), 0x4D5307E6u);
    EXPECT_EQ(Hex::ParseNumber("0"), 0u);
    EXPECT_EQ(Hex::ParseNumber("FFFFFFFFFFFFFFFF"), ~0ull);

    EXPECT_FALSE(Hex::ParseNumber(""));
    EXPECT_FALSE(Hex::ParseNumber("123456789", 8));
    EXPECT_FALSE(Hex::ParseNumber("0x12"));
    EXPECT_FALSE(Hex::ParseNumber(" 12"));
    EXPECT_FALSE(Hex::ParseNumber("12 "));
    EXPECT_FALSE(Hex::ParseNumber("-1"));
    EXPECT_FALSE(Hex::ParseNumber("+1"));
    EXPECT_FALSE(Hex::ParseNumber("1G"));

    EXPECT_EQ(Hex::ParseBytes("000fA0FF", 4), (std::vector<u8>{0x00, 0x0F, 0xA0, 0xFF}));
    EXPECT_FALSE(Hex::ParseBytes("000FA0F", 4));
    EXPECT_FALSE(Hex::ParseBytes("000FA0FF00", 4));
    EXPECT_FALSE(Hex::ParseBytes("+0FA0FF", 4));
    EXPECT_FALSE(Hex::ParseBytes("0 FA0FF0", 4));
}

TEST(Hex, ParsesDecimalsUpToAMaximum)
{
    EXPECT_EQ(Hex::ParseDecimal("255", 255), 255u);
    EXPECT_EQ(Hex::ParseDecimal("18446744073709551615"), ~0ull);
    EXPECT_FALSE(Hex::ParseDecimal("256", 255));
    EXPECT_FALSE(Hex::ParseDecimal("18446744073709551616"));
    EXPECT_FALSE(Hex::ParseDecimal(""));
    EXPECT_FALSE(Hex::ParseDecimal("1e3"));
    EXPECT_FALSE(Hex::ParseDecimal("-0"));
}

TEST(Hex, UtilsKeepTheirFormat)
{
    u8 bytes[] = {0xAB, 0x01};
    EXPECT_EQ(Utils::ConvertToHexString(bytes, 2), "AB01");
    EXPECT_EQ(Utils::ConvertToHexString(bytes, 2, std::nouppercase), "ab01");
    EXPECT_EQ(Utils::ConvertToHexString(0xBEEFull), "BEEF");
    EXPECT_EQ(Utils::ConvertToHexString(0xBEEFull, std::nouppercase), "beef");
    EXPECT_EQ(Utils::VersionToString(Version{2, 0, 17559, 0}), "2.0.17559.0");
    EXPECT_EQ(XdbfHelpers::IDtoString(0x12AB), "0x12ab");
}

TEST(AsciiCase, FoldsOnlyAsciiLetters)
{
    EXPECT_EQ(AsciiCase::ToUpper("fffe07d1.gpd"), "FFFE07D1.GPD");
    EXPECT_EQ(AsciiCase::ToLower("Content\\0000"), "content\\0000");
    // bytes outside a-z/A-Z stay as they are, whatever the locale
    EXPECT_EQ(AsciiCase::ToUpper("\xE4z@[`{"), "\xE4Z@[`{");
    EXPECT_EQ(AsciiCase::ToLower("\xC4Z@[`{"), "\xC4z@[`{");
}

TEST(AsciiCase, ComparesWithoutCase)
{
    EXPECT_TRUE(AsciiCase::Equal("Account", "aCCOUNT"));
    EXPECT_TRUE(AsciiCase::Equal("", ""));
    EXPECT_FALSE(AsciiCase::Equal("Account", "Accounts"));
    EXPECT_FALSE(AsciiCase::Equal("a@", "a`"));

    EXPECT_TRUE(AsciiCase::StartsWith("drive:\\Content", "Drive:\\"));
    EXPECT_FALSE(AsciiCase::StartsWith("Dri", "Drive:\\"));
    EXPECT_TRUE(AsciiCase::EndsWith("4D5307E6.GPD", ".gpd"));
    EXPECT_FALSE(AsciiCase::EndsWith("gpd", ".gpd"));
}

TEST(Hex, BuildsAwardAndBoxArtAddresses)
{
    AvatarAwardData award{};
    award.clothingType = 0x2;
    award.awardFlags = 0x0001000200030004ull;
    award.titleID = 0x4D5307E6;
    // the flags as 16-bit words in memory order, highest first
    EXPECT_EQ(AvatarAwardGpd::GetGUID(&award), "00000002-0001-0002-0003-00044d5307e6");
    EXPECT_EQ(AvatarAwardGpd::GetLittleAwardImageURL(&award),
            "http://avatar.xboxlive.com/global/t.4d5307e6/avataritem/00000002-0001-0002-0003-00044d5307e6/64");

    TitleEntry title{};
    title.titleID = 0x4D5307E6;
    EXPECT_EQ(DashboardGpd::GetSmallBoxArtURL(&title),
            "http://tiles.xbox.com/consoleAssets/4d5307e6/en-us/smallboxart.jpg");
}
