#ifndef VELOCITY_CORE_PACKAGE_PACKAGESUMMARY_H
#define VELOCITY_CORE_PACKAGE_PACKAGESUMMARY_H

#include <XboxInternals/Stfs/StfsPackage.h>

#include <optional>
#include <string>
#include <vector>

namespace PackageEditing
{

// What the package viewer's header shows.
struct PackageSummary
{
    bool pec = false;
    u32 magic = 0;
    std::string magicName;
    std::wstring displayName;
    std::string contentType;            // empty: unknown
    u32 titleId = 0;
    std::string profileId;              // 16 hex digits
    std::string deviceId;               // 40 hex digits
    std::vector<u8> thumbnail;
    // The IDs can only be changed in CON packages. CON and PEC packages are
    // rehashed and resigned with a keyvault; LIVE and PIRS packages carry
    // Microsoft's signature over the header hash, which a rehash invalidates.
    bool idsEditable = false;
    bool signedByMicrosoft = false;
};

PackageSummary ReadSummary(StfsPackage &package);

// Upper-case hex digits.
std::string HexString(const u8 *bytes, size_t length);

// `length` bytes from exactly 2 * length hex digits (surrounding white space
// is ignored); nothing for anything else.
std::optional<std::vector<u8>> ParseHexString(const std::string &text, size_t length);

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_PACKAGESUMMARY_H
