#include <XboxInternals/Error.h>
#include <XboxInternals/AvatarAsset/AssetHelpers.h>

std::string AssetHelpers::AssetSubcategoryToString(AssetSubcategory category)
{
    switch (category)
    {
        case CarryableCarryable:
            return std::string("Carryable, Carryable");
        case CostumeCasualSuit:
            return std::string("Costume, Casual Suit");
        case CostumeCostume:
            return std::string("Costume, Costume");
        case CostumeFormalSuit:
            return std::string("Costume, Formal Suit");
        case CostumeLast:
            return std::string("Costume, Last");
        case CostumeLongDress:
            return std::string("Costume, Long Dress");
        case CostumeShortDress:
            return std::string("Costume, Short Dress");
        case EarringsDanglers:
            return std::string("Earrings, Danglers");
        case EarringsLargehoops:
            return std::string("Earrings, Largehoops");
        case EarringsSingleDangler:
            return std::string("Earrings, Single Dangler");
        case EarringsSingleLargeHoop:
            return std::string("Earrings, Single Large Hoop");
        case EarringsSingleSmallHoop:
            return std::string("Earrings, Single Small Hoop");
        case EarringsSingleStud:
            return std::string("Earrings, Single Stud");
        case EarringsSmallHoops:
            return std::string("Earrings, Small Hoops");
        case EarringsStuds:
            return std::string("Earrings, Studs");
        case GlassesCostume:
            return std::string("Glasses, Costume");
        case GlassesGlasses:
            return std::string("Glasses, Glasses");
        case GlassesSunglasses:
            return std::string("Glasses, Sunglasses");
        case GlovesFingerless:
            return std::string("Gloves, Fingerless");
        case GlovesFullFingered:
            return std::string("Gloves, Full Fingered");
        case HatBaseballCap:
            return std::string("Hat, Baseball Cap");
        case HatBeanie:
            return std::string("Hat, Beanie");
        case HatBearskin:
            return std::string("Hat, Bearskin");
        case HatBrimmed:
            return std::string("Hat, Brimmed");
        case HatCostume:
            return std::string("Hat, Costume");
        case HatFez:
            return std::string("Hat, Fez");
        case HatFlatCap:
            return std::string("Hat, Flat Cap");
        case HatHeadwrap:
            return std::string("Hat, Headwrap");
        case HatHelmet:
            return std::string("Hat, Helmet");
        case HatPeakCap:
            return std::string("Hat, Peak Cap");
        case RingLast:
            return std::string("Ring, Last");
        case RingLeft:
            return std::string("Ring, Left");
        case RingRight:
            return std::string("Ring, Right");
        case ShirtCoat:
            return std::string("Shirt, Coat");
        case ShirtHoodie:
            return std::string("Shirt, Hoodie");
        case ShirtJacket:
            return std::string("Shirt, Jacket");
        case ShirtLongSleeveShirt:
            return std::string("Shirt, Long Sleeve Shirt");
        case ShirtLongSleeveTee:
            return std::string("Shirt, Long Sleeve Tee");
        case ShirtPolo:
            return std::string("Shirt, Polo");
        case ShirtShortSleeveShirt:
            return std::string("Shirt, Short Sleeve Shirt");
        case ShirtSportsTee:
            return std::string("Shirt, Sports Tee");
        case ShirtSweater:
            return std::string("Shirt, Sweater");
        case ShirtTee:
            return std::string("Shirt, Tee");
        case ShirtVest:
            return std::string("Shirt, Vest");
        case ShoesCostume:
            return std::string("Shoes, Costume");
        case ShoesFormal:
            return std::string("Shoes, Formal");
        case ShoesHeels:
            return std::string("Shoes, Heels");
        case ShoesHighBoots:
            return std::string("Shoes, High Boots");
        case ShoesPumps:
            return std::string("Shoes, Pumps");
        case ShoesSandals:
            return std::string("Shoes, Sandals");
        case ShoesShortBoots:
            return std::string("Shoes, Short Boots");
        case ShoesTrainers:
            return std::string("Shoes, Trainers");
        case TrousersCargo:
            return std::string("Trousers, Cargo");
        case TrousersHotpants:
            return std::string("Trousers, Hotpants");
        case TrousersJeans:
            return std::string("Trousers, Jeans");
        case TrousersKilt:
            return std::string("Trousers, Kilt");
        case TrousersLeggings:
            return std::string("Trousers, Leggings");
        case TrousersLongShorts:
            return std::string("Trousers, Long Shorts");
        case TrousersLongSkirt:
            return std::string("Trousers, Long Skirt");
        case TrousersShorts:
            return std::string("Trousers, Shorts");
        case TrousersShortSkirt:
            return std::string("Trousers, Short Skirt");
        case TrousersTrousers:
            return std::string("Trousers, Trousers");
        case WristwearBands:
            return std::string("Wristwear, Bands");
        case WristwearBracelet:
            return std::string("Wristwear, Bracelet");
        case WristwearSweatbands:
            return std::string("Wristwear, Sweatbands");
        case WristwearWatch:
            return std::string("Wristwear, Watch");
        default:
            throw XboxInternals::Error("Asset: Error converting 'AssetSubcategory' to string, invalid value.\n");
    }
}

std::string AssetHelpers::AssetGenderToString(AssetGender gender)
{
    switch (gender)
    {
        case Male:
            return std::string("Male");
        case Female:
            return std::string("Female");
        case Both:
            return std::string("Both");
        default:
            throw XboxInternals::Error("Asset: Error converting 'AssetGender' to string, invalid value.");
    }
}

std::string AssetHelpers::SkeletonVersionToString(SkeletonVersion version)
{
    switch (version)
    {
        case Nxe:
            return std::string("Nxe");
        case Natal:
            return std::string("Natal");
        default:
            throw XboxInternals::Error("Asset: Invalid 'Skeleton Version' value.\n");
    }
}

std::string AssetHelpers::BlockIDToString(STRRBBlockId id)
{
    switch (id)
    {
        case STRBAnimation:
            return std::string("Animation");
        case STRBAssetMetadata:
            return std::string("Asset Metadata");
        case STRBAssetMetadataVersioned:
            return std::string("Asset Metadata Versioned");
        case STRBCustomColorTable:
            return std::string("Custom Color Table");
        case STRBEof:
            return std::string("Eof");
        case STRBInvalid:
            return std::string("Invalid");
        case STRBModel:
            return std::string("Model");
        case STRBShapeOverrides:
            return std::string("Shape Overrides");
        case STRBSkeleton:
            return std::string("Skeleton");
        case STRBTexture:
            return std::string("Texture");
        default:
            throw XboxInternals::Error("STRB: Invalid 'STRBBlockId' value.\n");
    }
}

std::string AssetHelpers::BinaryAssetTypeToString(BinaryAssetType type)
{
    switch (type)
    {
        case Component:
            return std::string("Component");
        case Texture:
            return std::string("Texture");
        case ShapeOverride:
            return std::string("ShapeOverride");
        case Animation:
            return std::string("Animation");
        case ShapeOverridePost:
            return std::string("ShapeOverridePost");
        default:
            throw XboxInternals::Error("Asset: Invalid 'BinaryAssetType' value.\n");
    }
}


