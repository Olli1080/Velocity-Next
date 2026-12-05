#pragma once

#include <XboxInternals/Flags.h>
#include <XboxInternals/Types.h>
#include <XboxInternals/EnumTraits.h>

namespace XboxInternals
{

enum class StfsPackageFlags : u32
{
    PEC = 1,
    Create = 2,
    Female = 4,    // only used when creating a packge
    DeleteIO = 8,
    DontReadFileListing = 16
};

template <>
struct EnableFlags<StfsPackageFlags> : std::true_type {};

enum class Sex
{
    Female = 0,
    Male
};

enum class Level
{
    Zero,
    One,
    Two
};

enum class ConsoleType
{
    DevKit = 1,
    Retail = 2
};

enum class ConsoleTypeFlags : u32
{
    TestKit = 0x40000000,
    RecoveryGenerated = 0x80000000
};

template <>
struct EnableFlags<ConsoleTypeFlags> : std::true_type {};

enum class Magic : u32
{
    Unknown = 0,
    CON = 0x434F4E20,
    LIVE = 0x4C495645,
    PIRS = 0x50495253
};

enum class FileEntryFlags : u8
{
    ConsecutiveBlocks = 1,
    Folder = 2
};

template <>
struct EnableFlags<FileEntryFlags> : std::true_type {};

enum class InstallerType
{
    Unknown = -1,
    None = 0,
    SystemUpdate = 0x53555044,
    TitleUpdate = 0x54555044,
    SystemUpdateProgressCache = 0x50245355,
    TitleUpdateProgressCache = 0x50245455,
    TitleContentProgressCache = 0x50245443
};

enum class ContentType : u32
{
    Unknown = 0,
    ArcadeGame = 0xD0000,
    AvatarAssetPack = 0x8000,
    AvatarItem = 0x9000,
    CacheFile = 0x40000,
    CommunityGame = 0x2000000,
    GameDemo = 0x80000,
    GameOnDemand = 0x7000,
    GamerPicture = 0x20000,
    GamerTitle = 0xA0000,
    GameTrailer = 0xC0000,
    GameVideo = 0x400000,
    InstalledGame = 0x4000,
    Installer = 0xB0000,
    IPTVPauseBuffer = 0x2000,
    LicenseStore = 0xF0000,
    MarketPlaceContent = 2,
    Movie = 0x100000,
    MusicVideo = 0x300000,
    PodcastVideo = 0x500000,
    Profile = 0x10000,
    Publisher = 3,
    SavedGame = 1,
    StorageDownload = 0x50000,
    Theme = 0x30000,
    Video = 0x200000,
    ViralVideo = 0x600000,
    XboxDownload = 0x70000,
    XboxOriginalGame = 0x5000,
    XboxSavedGame = 0x60000,
    Xbox360Title = 0x1000,
    XNA = 0xE0000,
    IndieGame = XNA
};

template <>
struct EnumTraits<ContentType>
{
    static ContentType FromRaw(u64 raw)
    {
        return raw <= XboxInternals::ToUnderlying(ContentType::CommunityGame) ? static_cast<ContentType>(raw) : ContentType::Unknown;
    }
};

template <>
struct EnumTraits<InstallerType>
{
    static InstallerType FromRaw(u64 raw)
    {
        return RawOneOf(raw,
                { InstallerType::None, InstallerType::SystemUpdate, InstallerType::TitleUpdate, InstallerType::SystemUpdateProgressCache, InstallerType::TitleUpdateProgressCache, InstallerType::TitleContentProgressCache },
                InstallerType::Unknown);
    }
};

enum class BlockStatusLevelZero : u8
{
    Unallocated = 0,
    PreviouslyAllocated = 0x40,
    Allocated = 0x80,
    NewlyAllocated = 0xC0
};

// this is from eaton
enum class SVODFeatures : u8
{
    EnhancedGDFLayout = 0x40,
    ShouldBeZeroForDownLevelClients = 0x80
};

template <>
struct EnableFlags<SVODFeatures> : std::true_type {};

struct Version
{
    u16 major, minor, build, revision;
};

} // namespace XboxInternals
