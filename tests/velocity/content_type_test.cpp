#include "content/ContentType.h"

#include <XboxInternals/Stfs/StfsConstants.h>

#include <gtest/gtest.h>

using namespace XboxInternals;

using Type = Content::ContentType;
using Content::Detect;

TEST(ContentType, MagicDecides)
{
    EXPECT_EQ(Detect(XboxInternals::ToUnderlying(Magic::CON), "anything"), Type::Stfs);
    EXPECT_EQ(Detect(XboxInternals::ToUnderlying(Magic::LIVE), "x"), Type::Stfs);
    EXPECT_EQ(Detect(XboxInternals::ToUnderlying(Magic::PIRS), "x"), Type::Stfs);
    EXPECT_EQ(Detect(XboxInternals::ToUnderlying(Magic::LIVE), "x", FileSystem::SVOD), Type::Svod);
    EXPECT_EQ(Detect(0x58444246, "x"), Type::Xdbf);
    EXPECT_EQ(Detect(0x53545242, "x"), Type::Strb);
    EXPECT_EQ(Detect(0x58455831, "x"), Type::Xex);
    EXPECT_EQ(Detect(0x58455832, "x"), Type::Xex);
    EXPECT_EQ(Detect(0x5855495A, "x"), Type::Xuiz);
    EXPECT_EQ(Detect(0x59544752, "x"), Type::Ytgr);
    EXPECT_EQ(Detect(0x89504E47, "x"), Type::Image);
    EXPECT_EQ(Detect(0x47494638, "x"), Type::Image);
    EXPECT_EQ(Detect(0xFFD8FFE0, "x"), Type::Image);
    EXPECT_EQ(Detect(0x504B0304, "x"), Type::Archive);
    EXPECT_EQ(Detect(0x377ABCAF, "x"), Type::Archive);
    EXPECT_EQ(Detect(0x52617221, "x"), Type::Archive);
    EXPECT_EQ(Detect(0x3026B275, "x"), Type::Video);
    EXPECT_EQ(Detect(0x1A45DFA3, "x"), Type::Video);
    EXPECT_EQ(Detect(0x42494B69, "x"), Type::Video);  // "BIKi"
}

TEST(ContentType, MagicWinsOverExtension)
{
    EXPECT_EQ(Detect(0x58444246, "notes.txt"), Type::Xdbf);
    EXPECT_EQ(Detect(XboxInternals::ToUnderlying(Magic::CON), "movie.wmv"), Type::Stfs);
}

TEST(ContentType, NameDecidesWithoutKnownMagic)
{
    EXPECT_EQ(Detect(0, "PEC"), Type::Pec);
    EXPECT_EQ(Detect(0, "pec"), Type::Unknown);
    EXPECT_EQ(Detect(0, "cover.JPG"), Type::Image);
    EXPECT_EQ(Detect(0, "a.jpeg"), Type::Image);
    EXPECT_EQ(Detect(0, "a.bmp"), Type::Image);
    EXPECT_EQ(Detect(0, "intro.wmv"), Type::Video);
    EXPECT_EQ(Detect(0, "intro.bik"), Type::Video);
    EXPECT_EQ(Detect(0, "game.ISO"), Type::Iso);
    EXPECT_EQ(Detect(0, "config.xml"), Type::Xml);
    EXPECT_EQ(Detect(0, "schema.xsd"), Type::Xml);
    EXPECT_EQ(Detect(0, "readme.txt"), Type::Text);
    EXPECT_EQ(Detect(0, "default.toc"), Type::Text);
    EXPECT_EQ(Detect(0, "shader.hlsl"), Type::Text);
    EXPECT_EQ(Detect(0, "Account"), Type::Unknown);
    EXPECT_EQ(Detect(0, "data.bin"), Type::Unknown);
    EXPECT_EQ(Detect(0, "noextension"), Type::Unknown);
    // Textures Qt can't read without plugins get no image viewer.
    EXPECT_EQ(Detect(0, "texture.dds"), Type::Unknown);
}

TEST(ContentType, VideoFileNames)
{
    EXPECT_TRUE(Content::IsVideoFileName("a.WMV"));
    EXPECT_TRUE(Content::IsVideoFileName("dir/a.mkv"));
    EXPECT_FALSE(Content::IsVideoFileName("a.wmv.txt"));
    EXPECT_FALSE(Content::IsVideoFileName("wmv"));
}

TEST(ContentType, KeysRoundTrip)
{
    for (int i = static_cast<int>(Type::Stfs); i <= static_cast<int>(Type::Iso); ++i)
    {
        const auto type = static_cast<Type>(i);
        const QString key = Content::Key(type);
        EXPECT_FALSE(key.isEmpty()) << i;
        EXPECT_EQ(Content::FromKey(key), type) << key.toStdString();
    }

    // The keys the viewers stored in their tree items before.
    EXPECT_EQ(Content::Key(Type::Xdbf), "Xdbf");
    EXPECT_EQ(Content::Key(Type::Xml), "XML");
    EXPECT_EQ(Content::Key(Type::Unknown), "");
    EXPECT_EQ(Content::FromKey(""), Type::Unknown);
    EXPECT_EQ(Content::FromKey("xdbf"), Type::Unknown);
}

TEST(ContentType, InMemoryViewersLimitTheSize)
{
    EXPECT_FALSE(Content::SizeProblem(Type::Image, 0).isEmpty());
    EXPECT_FALSE(Content::SizeProblem(Type::Text, Content::kMaxInMemorySize + 1).isEmpty());
    EXPECT_TRUE(Content::SizeProblem(Type::Xml, Content::kMaxInMemorySize).isEmpty());
    EXPECT_TRUE(Content::SizeProblem(Type::Text, 1).isEmpty());

    // Other viewers stream or copy the file.
    EXPECT_TRUE(Content::SizeProblem(Type::Stfs, 0).isEmpty());
    EXPECT_TRUE(Content::SizeProblem(Type::Video, 1ull << 40).isEmpty());
}

TEST(ContentType, VideoCopyNeedsSpace)
{
    const u64 mib = 1ull << 20;
    EXPECT_TRUE(Content::VideoCopyProblem(100 * mib, std::nullopt).isEmpty());
    EXPECT_TRUE(Content::VideoCopyProblem(100 * mib, 164 * mib).isEmpty());
    EXPECT_FALSE(Content::VideoCopyProblem(100 * mib, 164 * mib - 1).isEmpty());
    EXPECT_FALSE(Content::VideoCopyProblem(Content::kMaxVideoCopySize + 1, std::nullopt).isEmpty());
    EXPECT_TRUE(Content::VideoCopyProblem(Content::kMaxVideoCopySize, std::nullopt).isEmpty());
}
