#pragma once

#include <iostream>
#include <XboxInternals/AvatarAsset/AvatarAssetDefinitions.h>

#include <XboxInternals/Export.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT AssetHelpers
{
public:
    static std::string AssetSubcategoryToString(AssetSubcategory category);

    static std::string AssetGenderToString(AssetGender gender);

    static std::string BinaryAssetTypeToString(BinaryAssetType type);

    static std::string SkeletonVersionToString(SkeletonVersion version);

    static std::string BlockIDToString(STRRBBlockId id);
};

} // namespace XboxInternals
