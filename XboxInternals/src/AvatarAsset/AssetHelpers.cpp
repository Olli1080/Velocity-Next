#include <XboxInternals/Error.h>
#include <XboxInternals/AvatarAsset/AssetHelpers.h>

namespace XboxInternals
{

std::string AssetHelpers::AssetSubcategoryToString(AssetSubcategory category)
{
    switch (category)
    {
        case AssetSubcategory::CarryableCarryable:
            return std::string("Carryable, Carryable");
        case AssetSubcategory::CostumeCasualSuit:
            return std::string("Costume, Casual Suit");
        case AssetSubcategory::CostumeCostume:
            return std::string("Costume, Costume");
        case AssetSubcategory::CostumeFormalSuit:
            return std::string("Costume, Formal Suit");
        case AssetSubcategory::CostumeLast:
            return std::string("Costume, Last");
        case AssetSubcategory::CostumeLongDress:
            return std::string("Costume, Long Dress");
        case AssetSubcategory::CostumeShortDress:
            return std::string("Costume, Short Dress");
        case AssetSubcategory::EarringsDanglers:
            return std::string("Earrings, Danglers");
        case AssetSubcategory::EarringsLargehoops:
            return std::string("Earrings, Largehoops");
        case AssetSubcategory::EarringsSingleDangler:
            return std::string("Earrings, Single Dangler");
        case AssetSubcategory::EarringsSingleLargeHoop:
            return std::string("Earrings, Single Large Hoop");
        case AssetSubcategory::EarringsSingleSmallHoop:
            return std::string("Earrings, Single Small Hoop");
        case AssetSubcategory::EarringsSingleStud:
            return std::string("Earrings, Single Stud");
        case AssetSubcategory::EarringsSmallHoops:
            return std::string("Earrings, Small Hoops");
        case AssetSubcategory::EarringsStuds:
            return std::string("Earrings, Studs");
        case AssetSubcategory::GlassesCostume:
            return std::string("Glasses, Costume");
        case AssetSubcategory::GlassesGlasses:
            return std::string("Glasses, Glasses");
        case AssetSubcategory::GlassesSunglasses:
            return std::string("Glasses, Sunglasses");
        case AssetSubcategory::GlovesFingerless:
            return std::string("Gloves, Fingerless");
        case AssetSubcategory::GlovesFullFingered:
            return std::string("Gloves, Full Fingered");
        case AssetSubcategory::HatBaseballCap:
            return std::string("Hat, Baseball Cap");
        case AssetSubcategory::HatBeanie:
            return std::string("Hat, Beanie");
        case AssetSubcategory::HatBearskin:
            return std::string("Hat, Bearskin");
        case AssetSubcategory::HatBrimmed:
            return std::string("Hat, Brimmed");
        case AssetSubcategory::HatCostume:
            return std::string("Hat, Costume");
        case AssetSubcategory::HatFez:
            return std::string("Hat, Fez");
        case AssetSubcategory::HatFlatCap:
            return std::string("Hat, Flat Cap");
        case AssetSubcategory::HatHeadwrap:
            return std::string("Hat, Headwrap");
        case AssetSubcategory::HatHelmet:
            return std::string("Hat, Helmet");
        case AssetSubcategory::HatPeakCap:
            return std::string("Hat, Peak Cap");
        case AssetSubcategory::RingLast:
            return std::string("Ring, Last");
        case AssetSubcategory::RingLeft:
            return std::string("Ring, Left");
        case AssetSubcategory::RingRight:
            return std::string("Ring, Right");
        case AssetSubcategory::ShirtCoat:
            return std::string("Shirt, Coat");
        case AssetSubcategory::ShirtHoodie:
            return std::string("Shirt, Hoodie");
        case AssetSubcategory::ShirtJacket:
            return std::string("Shirt, Jacket");
        case AssetSubcategory::ShirtLongSleeveShirt:
            return std::string("Shirt, Long Sleeve Shirt");
        case AssetSubcategory::ShirtLongSleeveTee:
            return std::string("Shirt, Long Sleeve Tee");
        case AssetSubcategory::ShirtPolo:
            return std::string("Shirt, Polo");
        case AssetSubcategory::ShirtShortSleeveShirt:
            return std::string("Shirt, Short Sleeve Shirt");
        case AssetSubcategory::ShirtSportsTee:
            return std::string("Shirt, Sports Tee");
        case AssetSubcategory::ShirtSweater:
            return std::string("Shirt, Sweater");
        case AssetSubcategory::ShirtTee:
            return std::string("Shirt, Tee");
        case AssetSubcategory::ShirtVest:
            return std::string("Shirt, Vest");
        case AssetSubcategory::ShoesCostume:
            return std::string("Shoes, Costume");
        case AssetSubcategory::ShoesFormal:
            return std::string("Shoes, Formal");
        case AssetSubcategory::ShoesHeels:
            return std::string("Shoes, Heels");
        case AssetSubcategory::ShoesHighBoots:
            return std::string("Shoes, High Boots");
        case AssetSubcategory::ShoesPumps:
            return std::string("Shoes, Pumps");
        case AssetSubcategory::ShoesSandals:
            return std::string("Shoes, Sandals");
        case AssetSubcategory::ShoesShortBoots:
            return std::string("Shoes, Short Boots");
        case AssetSubcategory::ShoesTrainers:
            return std::string("Shoes, Trainers");
        case AssetSubcategory::TrousersCargo:
            return std::string("Trousers, Cargo");
        case AssetSubcategory::TrousersHotpants:
            return std::string("Trousers, Hotpants");
        case AssetSubcategory::TrousersJeans:
            return std::string("Trousers, Jeans");
        case AssetSubcategory::TrousersKilt:
            return std::string("Trousers, Kilt");
        case AssetSubcategory::TrousersLeggings:
            return std::string("Trousers, Leggings");
        case AssetSubcategory::TrousersLongShorts:
            return std::string("Trousers, Long Shorts");
        case AssetSubcategory::TrousersLongSkirt:
            return std::string("Trousers, Long Skirt");
        case AssetSubcategory::TrousersShorts:
            return std::string("Trousers, Shorts");
        case AssetSubcategory::TrousersShortSkirt:
            return std::string("Trousers, Short Skirt");
        case AssetSubcategory::TrousersTrousers:
            return std::string("Trousers, Trousers");
        case AssetSubcategory::WristwearBands:
            return std::string("Wristwear, Bands");
        case AssetSubcategory::WristwearBracelet:
            return std::string("Wristwear, Bracelet");
        case AssetSubcategory::WristwearSweatbands:
            return std::string("Wristwear, Sweatbands");
        case AssetSubcategory::WristwearWatch:
            return std::string("Wristwear, Watch");
        default:
            throw XboxInternals::Error("Asset: Error converting 'AssetSubcategory' to string, invalid value.\n");
    }
}

std::string AssetHelpers::AssetGenderToString(AssetGender gender)
{
    switch (gender)
    {
        case AssetGender::Male:
            return std::string("Male");
        case AssetGender::Female:
            return std::string("Female");
        case AssetGender::Both:
            return std::string("Both");
        default:
            throw XboxInternals::Error("Asset: Error converting 'AssetGender' to string, invalid value.");
    }
}

std::string AssetHelpers::SkeletonVersionToString(SkeletonVersion version)
{
    switch (version)
    {
        case SkeletonVersion::Nxe:
            return std::string("Nxe");
        case SkeletonVersion::Natal:
            return std::string("Natal");
        default:
            throw XboxInternals::Error("Asset: Invalid 'Skeleton Version' value.\n");
    }
}

std::string AssetHelpers::BlockIDToString(STRRBBlockId id)
{
    switch (id)
    {
        case STRRBBlockId::Animation:
            return std::string("Animation");
        case STRRBBlockId::AssetMetadata:
            return std::string("Asset Metadata");
        case STRRBBlockId::AssetMetadataVersioned:
            return std::string("Asset Metadata Versioned");
        case STRRBBlockId::CustomColorTable:
            return std::string("Custom Color Table");
        case STRRBBlockId::Eof:
            return std::string("Eof");
        case STRRBBlockId::Invalid:
            return std::string("Invalid");
        case STRRBBlockId::Model:
            return std::string("Model");
        case STRRBBlockId::ShapeOverrides:
            return std::string("Shape Overrides");
        case STRRBBlockId::Skeleton:
            return std::string("Skeleton");
        case STRRBBlockId::Texture:
            return std::string("Texture");
        default:
            throw XboxInternals::Error("STRB: Invalid 'STRBBlockId' value.\n");
    }
}

std::string AssetHelpers::BinaryAssetTypeToString(BinaryAssetType type)
{
    switch (type)
    {
        case BinaryAssetType::Component:
            return std::string("Component");
        case BinaryAssetType::Texture:
            return std::string("Texture");
        case BinaryAssetType::ShapeOverride:
            return std::string("ShapeOverride");
        case BinaryAssetType::Animation:
            return std::string("Animation");
        case BinaryAssetType::ShapeOverridePost:
            return std::string("ShapeOverridePost");
        default:
            throw XboxInternals::Error("Asset: Invalid 'BinaryAssetType' value.\n");
    }
}

} // namespace XboxInternals
