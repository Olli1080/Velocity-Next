#include "text/CodePageDecoder.h"
#include "text/EncodingDetector.h"

#include <gtest/gtest.h>

using Velocity::TextEncoding::CodePage;
using Velocity::TextEncoding::CodePageDecoder;
using Velocity::TextEncoding::EncodingDetector;

namespace {

QString Decode(CodePage codePage, const char *bytes)
{
    return CodePageDecoder(codePage).decode(QByteArray(bytes));
}

} // namespace

// One known character per code page: also shows that every grid made it from
// the Qt resource into the binary.
TEST(CodePageDecoder, DecodesAPairInEachCodePage)
{
    EXPECT_EQ(Decode(CodePage::Cp932, "\x88\x9F"), QString(u"\u4E9C"));
    EXPECT_EQ(Decode(CodePage::Cp932, "\x82\xA0"), QString(u"\u3042"));
    EXPECT_EQ(Decode(CodePage::Cp936, "\xB0\xA1"), QString(u"\u554A"));
    EXPECT_EQ(Decode(CodePage::Cp949, "\xB0\xA1"), QString(u"\uAC00"));
    EXPECT_EQ(Decode(CodePage::Cp950, "\xA4\x40"), QString(u"\u4E00"));
}

TEST(CodePageDecoder, KeepsAsciiAroundPairs)
{
    EXPECT_EQ(Decode(CodePage::Cp932, "a\x88\x9F" "b"),
              QString(u"a\u4E9Cb"));
    EXPECT_EQ(Decode(CodePage::Cp950, "Hello"), QStringLiteral("Hello"));
}

TEST(CodePageDecoder, ShiftJisHalfWidthKatakanaAreSingleBytes)
{
    EXPECT_EQ(Decode(CodePage::Cp932, "\xA1\xB1\xDF"),
              QString(u"\uFF61\uFF71\uFF9F"));
    // The same bytes are a double-byte pair in GBK.
    EXPECT_EQ(Decode(CodePage::Cp936, "\xB0\xA1").size(), 1);
}

TEST(CodePageDecoder, UnmappedPairIsOneReplacementAndBothBytesAreUsed)
{
    // 0x7F is never a trail byte, so the pair is unmapped; 'A' survives.
    EXPECT_EQ(Decode(CodePage::Cp932, "\x81\x7F" "A"), QString(u"\uFFFDA"));
    EXPECT_EQ(Decode(CodePage::Cp950, "\xA1\x30" "A"), QString(u"\uFFFDA"));
}

TEST(CodePageDecoder, ByteThatStartsNothingIsReplaced)
{
    EXPECT_EQ(Decode(CodePage::Cp932, "\x80" "A"), QString(u"\uFFFDA"));
    EXPECT_EQ(Decode(CodePage::Cp932, "\xA0" "A"), QString(u"\uFFFDA"));
    EXPECT_EQ(Decode(CodePage::Cp950, "\xFA" "A"), QString(u"\uFFFDA"));
}

TEST(CodePageDecoder, LeadByteAtTheEndIsReplaced)
{
    EXPECT_EQ(Decode(CodePage::Cp932, "A\x88"), QString(u"A\uFFFD"));
    EXPECT_EQ(Decode(CodePage::Cp936, "\xB0"), QString(u"\uFFFD"));
}

TEST(CodePageDecoder, EmptyInputGivesEmptyText)
{
    EXPECT_TRUE(CodePageDecoder(CodePage::Cp949).decode(QByteArray()).isEmpty());
}

TEST(EncodingDetector, CreatesDecodersOnlyForTheCodePages)
{
    using Encoding = EncodingDetector::Encoding;
    for (auto encoding : {Encoding::CP932, Encoding::CP936, Encoding::CP949, Encoding::CP950})
        EXPECT_NE(EncodingDetector::createDecoder(encoding), nullptr);
    for (auto encoding : {Encoding::Unknown, Encoding::UTF8, Encoding::UTF16LE, Encoding::Latin1})
        EXPECT_EQ(EncodingDetector::createDecoder(encoding), nullptr);

    EXPECT_EQ(EncodingDetector::createDecoder(Encoding::CP932)->decode(QByteArray("\x88\x9F")),
              QString(u"\u4E9C"));
}

TEST(EncodingDetector, RecognisesBomsAndUtf8)
{
    using Encoding = EncodingDetector::Encoding;
    EXPECT_EQ(EncodingDetector::detect(QByteArray("\xEF\xBB\xBFtext")), Encoding::UTF8);
    EXPECT_EQ(EncodingDetector::detect(QByteArray("\xFF\xFEt\0", 4)), Encoding::UTF16LE);
    EXPECT_EQ(EncodingDetector::detect(QByteArray("plain ascii")), Encoding::UTF8);
    EXPECT_EQ(EncodingDetector::detect(QByteArray("gr\xC3\xBC\xC3\x9F")), Encoding::UTF8);
    EXPECT_EQ(EncodingDetector::detect(QByteArray()), Encoding::Unknown);
}
