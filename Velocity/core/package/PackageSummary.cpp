#include "package/PackageSummary.h"

#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <XboxInternals/Hex.h>

#include <cctype>

using namespace XboxInternals;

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
    summary.magic = XboxInternals::ToUnderlying(header.magic);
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
    summary.idsEditable = header.magic == Magic::CON;
    summary.signedByMicrosoft = header.magic == Magic::LIVE || header.magic == Magic::PIRS;
    return summary;
}

std::string HexString(const u8 *bytes, size_t length)
{
    return Hex::Bytes(bytes, length);
}

std::optional<std::vector<u8>> ParseHexString(const std::string &text, size_t length)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        begin++;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        end--;
    return Hex::ParseBytes(std::string_view(text).substr(begin, end - begin), length);
}

} // namespace PackageEditing
