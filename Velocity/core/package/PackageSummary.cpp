#include "package/PackageSummary.h"

#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <cctype>

namespace PackageEditing
{

PackageSummary ReadSummary(StfsPackage &package)
{
    PackageSummary summary;
    summary.pec = package.IsPEC();
    // a PEC has no XContent header of its own
    if (summary.pec)
        return summary;

    const XContentHeader &header = *package.metaData;
    summary.magic = header.magic;
    summary.magicName = MagicToString(header.magic);
    while (!summary.magicName.empty() && summary.magicName.back() == ' ')
        summary.magicName.pop_back();     // "CON "
    summary.displayName = header.displayName;
    try
    {
        summary.contentType = ContentTypeToString(header.contentType);
    }
    catch (...)
    {
        summary.contentType.clear();
    }
    summary.titleId = header.titleID;
    summary.profileId = HexString(header.profileID, sizeof(header.profileID));
    summary.deviceId = HexString(header.deviceID, sizeof(header.deviceID));
    summary.thumbnail = header.thumbnailImage;
    summary.idsEditable = header.magic == CON;
    summary.signedByMicrosoft = header.magic == LIVE || header.magic == PIRS;
    return summary;
}

std::string HexString(const u8 *bytes, size_t length)
{
    static const char digits[] = "0123456789ABCDEF";
    std::string text;
    text.reserve(length * 2);
    for (size_t i = 0; i < length; i++)
    {
        text += digits[bytes[i] >> 4];
        text += digits[bytes[i] & 0xF];
    }
    return text;
}

std::optional<std::vector<u8>> ParseHexString(const std::string &text, size_t length)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        begin++;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        end--;
    if (end - begin != length * 2)
        return std::nullopt;

    const auto value = [](char c) -> int
    {
        if (c >= '0' && c <= '9')
            return c - '0';
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };

    std::vector<u8> bytes(length);
    for (size_t i = 0; i < length; i++)
    {
        const int high = value(text[begin + i * 2]);
        const int low = value(text[begin + i * 2 + 1]);
        if (high < 0 || low < 0)
            return std::nullopt;
        bytes[i] = static_cast<u8>(high << 4 | low);
    }
    return bytes;
}

} // namespace PackageEditing
