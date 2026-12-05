#include "content/ContentType.h"

#include <XboxInternals/Stfs/StfsConstants.h>

#include <QFileInfo>
#include <QSet>

#include <array>
#include <utility>

using namespace XboxInternals;

namespace Content
{

namespace
{

const std::array<std::pair<ContentType, const char *>, 14> kKeys = {{
    {ContentType::Stfs, "STFS"},
    {ContentType::Svod, "SVOD"},
    {ContentType::Pec, "PEC"},
    {ContentType::Xex, "XEX"},
    {ContentType::Xuiz, "XUIZ"},
    {ContentType::Xdbf, "Xdbf"},
    {ContentType::Strb, "STRB"},
    {ContentType::Ytgr, "YTGR"},
    {ContentType::Image, "Image"},
    {ContentType::Archive, "Archive"},
    {ContentType::Text, "Text"},
    {ContentType::Xml, "XML"},
    {ContentType::Video, "Video"},
    {ContentType::Iso, "ISO"},
}};

// Extensions Qt reads without the qtimageformats plugins.
const QSet<QString> kImageExtensions = {"png", "jpg", "jpeg", "bmp", "gif"};
const QSet<QString> kXmlExtensions = {"xml", "xsd", "xsl", "xslt"};
const QSet<QString> kTextExtensions = {
    "txt", "ini", "cfg", "json", "log", "toc",
    "lua", "h", "c", "cpp", "hlsl", "fx", "shader"
};
const QSet<QString> kVideoExtensions = {
    "wmv", "asf", "avi", "mp4", "m4v", "mov", "mkv", "webm", "bik"
};

ContentType FromMagic(u32 magic, FileSystem fileSystem)
{
    switch (magic)
    {
        case XboxInternals::ToUnderlying(Magic::CON):
        case XboxInternals::ToUnderlying(Magic::LIVE):
        case XboxInternals::ToUnderlying(Magic::PIRS):
            return fileSystem == FileSystem::SVOD ? ContentType::Svod : ContentType::Stfs;
        case 0x58444246:    // XDBF
            return ContentType::Xdbf;
        case 0x53545242:    // STRB
            return ContentType::Strb;
        case 0x58455831:    // XEX1
        case 0x58455832:    // XEX2
            return ContentType::Xex;
        case 0x3026B275:    // ASF (WMV/WMA)
        case 0x1A45DFA3:    // EBML (Matroska/WebM)
            return ContentType::Video;
        case 0x5855495A:    // XUIZ
            return ContentType::Xuiz;
        case 0x59544752:    // YTGR
            return ContentType::Ytgr;
        case 0x89504E47:    // PNG
        case 0x47494638:    // GIF8
            return ContentType::Image;
        case 0x504B0304:    // ZIP (PK..)
        case 0x504B0506:    // ZIP (empty archive)
        case 0x504B0708:    // ZIP (spanned archive)
        case 0x377ABCAF:    // 7z ("7z¼¯'")
        case 0x52617221:    // RAR ("Rar!")
            return ContentType::Archive;
        default:
            break;
    }

    // Bink 1: "BIK" plus a revision letter as the fourth byte.
    if ((magic & 0xFFFFFF00u) == 0x42494B00u)
        return ContentType::Video;
    // JPEG: SOI marker followed by the first segment's marker.
    if ((magic & 0xFFFFFF00u) == 0xFFD8FF00u)
        return ContentType::Image;

    return ContentType::Unknown;
}

} // namespace

ContentType Detect(u32 magic, const QString &fileName, FileSystem fileSystem)
{
    const ContentType byMagic = FromMagic(magic, fileSystem);
    if (byMagic != ContentType::Unknown)
        return byMagic;

    // Award packages are stored without a header magic the viewers know.
    if (fileName == "PEC")
        return ContentType::Pec;

    const QString extension = QFileInfo(fileName).suffix().toLower();
    if (kImageExtensions.contains(extension))
        return ContentType::Image;
    if (kVideoExtensions.contains(extension))
        return ContentType::Video;
    if (extension == "iso")
        return ContentType::Iso;
    if (kXmlExtensions.contains(extension))
        return ContentType::Xml;
    if (kTextExtensions.contains(extension))
        return ContentType::Text;

    return ContentType::Unknown;
}

bool IsVideoFileName(const QString &fileName)
{
    return kVideoExtensions.contains(QFileInfo(fileName).suffix().toLower());
}

QString Key(ContentType type)
{
    for (const auto &[keyType, key] : kKeys)
        if (keyType == type)
            return QString::fromLatin1(key);
    return {};
}

ContentType FromKey(const QString &key)
{
    for (const auto &[type, typeKey] : kKeys)
        if (key == QLatin1String(typeKey))
            return type;
    return ContentType::Unknown;
}

QString SizeProblem(ContentType type, u64 size)
{
    if (type != ContentType::Image && type != ContentType::Text && type != ContentType::Xml)
        return {};

    if (size == 0)
        return QStringLiteral("The file is empty.");
    if (size > kMaxInMemorySize)
        return QStringLiteral("The file is too large to open in memory (limit 64 MiB).");
    return {};
}

QString VideoCopyProblem(u64 size, std::optional<u64> freeBytes)
{
    if (size > kMaxVideoCopySize)
        return QStringLiteral("The video is larger than 2 GiB and cannot be copied to the "
                              "temporary directory.");
    if (freeBytes && *freeBytes < size + kVideoCopyReserve)
        return QStringLiteral("There is not enough free space in the temporary directory "
                              "for this video.");
    return {};
}

} // namespace Content
