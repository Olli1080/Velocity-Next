#pragma once

#include <XboxInternals/Flags.h>
#include <XboxInternals/Types.h>
#include <XboxInternals/EnumTraits.h>
#include <XboxInternals/FileTime.h>
#include "../AvatarAsset/AvatarAssetDefinitions.h"
#include <iostream>
#include <optional>
#include <vector>

#include <XboxInternals/Export.h>

namespace XboxInternals
{

// Description: different types of entries in an Xdbf file
enum class EntryType : u16
{
    Undefined,
    Achievement,
    Image,
    Setting,
    Title,
    String,
    AvatarAward,
    Unknown = 0xFF
};

struct XdbfHeader
{
    u32 magic;
    u32 version;
    u32 entryTableLength;
    u32 entryCount;
    u32 freeMemTableLength;
    u32 freeMemTableEntryCount;
};

struct XdbfEntry
{
    EntryType type = static_cast<EntryType>(0);
    u64 id = 0;
    u32 addressSpecifier = 0;
    u32 length = 0;
};

struct XdbfFreeMemEntry
{
    u32 addressSpecifier;
    u32 length;
};

struct SyncEntry
{
    u64 entryID;
    u64 syncValue;
};

struct SyncList
{
    std::vector<SyncEntry> synced;
    std::vector<SyncEntry> toSync;
    bool lengthChanged = false;

    XdbfEntry entry{};
};

struct SyncData
{
    u64 nextSyncID = 0, lastSyncID = 0;
    FileTimePoint lastSyncedTime{};

    XdbfEntry entry{};
};

struct XdbfEntryGroup
{
    std::vector<XdbfEntry> entries;
    SyncData syncData;
    SyncList syncs;
};

// The values are the type byte stored in a setting entry, so they must stay
// 0 to 7; the sentinel goes last, or it would shift them.
enum class SettingEntryType : u8
{
    Context = 0,
    Int32,
    Int64,
    Double,
    UnicodeString,
    Float,
    Binary,
    TimeStamp,
    Unknown = 0xFF
};

template <>
struct EnumTraits<EntryType>
{
    static EntryType FromRaw(u64 raw)
    {
        return RawInRange(raw, EntryType::Undefined, EntryType::AvatarAward) ? static_cast<EntryType>(raw) : EntryType::Unknown;
    }
};

template <>
struct EnumTraits<SettingEntryType>
{
    static SettingEntryType FromRaw(u64 raw)
    {
        return RawInRange(raw, SettingEntryType::Context, SettingEntryType::TimeStamp) ? static_cast<SettingEntryType>(raw) : SettingEntryType::Unknown;
    }
};

struct SettingEntry
{
    SettingEntryType type = SettingEntryType::Context;
    XdbfEntry entry{};
    unsigned int int32 = 0;
    i64 int64 = 0;
    double doubleData = 0.0;
    float floatData = 0.0f;
    std::vector<u8> binaryData;
    std::wstring str;
    FileTimePoint timeStamp{};
};

struct StringEntry
{
    std::wstring ws;

    XdbfEntry entry;
    u32 initialLength;
};

struct ImageEntry
{
    std::vector<u8> image;
    u32 length = 0;

    XdbfEntry entry{};
    u32 initialLength = 0;
};

enum class AchievementFlags : u32
{
    Completion = 1,             //The player has completed a game.
    Leveling = 2,               //The player has increased their level.
    Unlock = 3,                 //The player has unlocked a new game feature.
    Event = 4,                  //The player has completed a special goal in the game.
    Tournament = 5,             //The player has received an award in a tournament-level event.
    Checkpoint = 6,             //The player has reached a certain point or completed a specific portion of the game.
    Other = 7,                  //Other achievement type.
    Secret = 8,                 //Achievment details not shown before unlocked.
    UnlockedOnline = 0x10000,   //Indicates the achievement was achieved online.
    Unlocked = 0x20000,         //Indicates the achievement was achieved.
    UnlockedMarker = 0x100000   //The dashboard sets this alongside Unlocked.
};

template <>
struct EnableFlags<AchievementFlags> : std::true_type {};

struct AchievementEntry
{
    XdbfEntry entry;
    u32 initialLength;

    u32 structSize;
    u32 achievementID;
    u32 imageID;
    u32 gamerscore;
    AchievementFlags flags{};
    std::optional<FileTimePoint> unlockTime;     // none: locked or unlocked offline
    std::wstring name;
    std::wstring lockedDescription;
    std::wstring unlockedDescription;
};

enum class TitleEntryFlags : u32
{
    SyncAchievement = 1,
    DownloadAchievementImage = 2,
    DownloadAvatarAward = 0x10,
    SyncAvatarAward = 0x20
};

template <>
struct EnableFlags<TitleEntryFlags> : std::true_type {};

struct TitleEntry
{
    XdbfEntry entry;
    u32 initialLength;

    u32 titleID;
    u32 achievementCount;
    u32 achievementsUnlocked;
    u32 totalGamerscore;
    u32 gamerscoreUnlocked;
    u16 achievementsUnlockedOnline;
    u8 avatarAwardsEarned;
    u8 avatarAwardCount;
    u8 maleAvatarAwardsEarned;
    u8 maleAvatarAwardCount;
    u8 femaleAvatarAwardsEarned;
    u8 femaleAvatarAwardCount;
    TitleEntryFlags flags{};
    std::optional<FileTimePoint> lastPlayed;     // none: never played
    std::wstring gameName;
};

enum class XboxLiveCountry : u8
{
    Albania = 2,
    Algeria = 0x1b,
    Argentina = 4,
    Armenia = 3,
    Australia = 6,
    Austria = 5,
    Azerbaijan = 7,
    Bahrain = 10,
    Belarus = 14,
    Belgium = 8,
    Belize = 15,
    Bolivia = 12,
    Brazil = 13,
    BruneiDarussalam = 11,
    Bulgaria = 9,
    Canada = 0x10,
    Chile = 0x13,
    China = 20,
    Colombia = 0x15,
    CostaRica = 0x16,
    Croatia = 0x29,
    CzechRepublic = 0x17,
    Denmark = 0x19,
    DominicanRepublic = 0x1a,
    Ecuador = 0x1c,
    Egypt = 30,
    ElSalvador = 0x5f,
    Estonia = 0x1d,
    FaroeIslands = 0x21,
    Finland = 0x20,
    France = 0x22,
    Georgia = 0x24,
    Germany = 0x18,
    Greece = 0x25,
    Guatemala = 0x26,
    Honduras = 40,
    HongKong = 0x27,
    Hungary = 0x2a,
    Iceland = 0x31,
    India = 0x2e,
    Indonesia = 0x2b,
    Iran = 0x30,
    Iraq = 0x2f,
    Ireland = 0x2c,
    Israel = 0x2d,
    Italy = 50,
    Jamaica = 0x33,
    Japan = 0x35,
    Jordan = 0x34,
    Kazakhstan = 0x3a,
    Kenya = 0x36,
    Korea = 0x38,
    Kuwait = 0x39,
    Kyrgyzstan = 0x37,
    Latvia = 0x3f,
    Lebanon = 0x3b,
    LibyanArabJamahiriya = 0x40,
    Liechtenstein = 60,
    Lithuania = 0x3d,
    Luxembourg = 0x3e,
    Macao = 0x45,
    Macedonia = 0x43,
    Malaysia = 0x48,
    Maldives = 70,
    Mexico = 0x47,
    Monaco = 0x42,
    Mongolia = 0x44,
    Morocco = 0x41,
    Netherlands = 0x4a,
    NewZealand = 0x4c,
    Nicaragua = 0x49,
    Norway = 0x4b,
    Oman = 0x4d,
    Pakistan = 0x51,
    Panama = 0x4e,
    Paraguay = 0x55,
    Peru = 0x4f,
    Philippines = 80,
    Poland = 0x52,
    Portugal = 0x54,
    PuertoRico = 0x53,
    Qatar = 0x56,
    Romania = 0x57,
    RussianFederation = 0x58,
    SaudiArabia = 0x59,
    Singapore = 0x5b,
    Slovakia = 0x5d,
    Slovenia = 0x5c,
    SouthAfrica = 0x6d,
    Spain = 0x1f,
    Sweden = 90,
    Switzerland = 0x12,
    SyrianArabRepublic = 0x60,
    Taiwan = 0x65,
    Thailand = 0x61,
    TrinidadAndTobago = 100,
    Tunisia = 0x62,
    Turkey = 0x63,
    Ukraine = 0x66,
    UnitedArabEmirates = 1,
    UnitedKingdom = 0x23,
    UnitedStates = 0x67,
    Unknown = 0,
    Uruguay = 0x68,
    Uzbekistan = 0x69,
    Venezuela = 0x6a,
    Vietnam = 0x6b,
    Yemen = 0x6c,
    Zimbabwe = 110
};

enum class GeneralDifficulty : u32
{
    Medium = 0,
    Easy,
    Hard
};

// The ids of the setting and image entries the dashboard knows; they are
// compared with XdbfEntry::id, so they are plain ids rather than an enum.
namespace SettingIDs
{
    inline constexpr u64 WebConnectionSpeed = 0x1004200b;
    inline constexpr u64 WebEmailFormat = 0x10042000;
    inline constexpr u64 WebFavoriteGame = 0x10042004;
    inline constexpr u64 WebFavoriteGame1 = 0x10042005;
    inline constexpr u64 WebFavoriteGame2 = 0x10042006;
    inline constexpr u64 WebFavoriteGame3 = 0x10042007;
    inline constexpr u64 WebFavoriteGame4 = 0x10042008;
    inline constexpr u64 WebFavoriteGame5 = 0x10042009;
    inline constexpr u64 WebFavoriteGenre = 0x10042003;
    inline constexpr u64 WebFlags = 0x10042001;
    inline constexpr u64 WebFlash = 0x1004200c;
    inline constexpr u64 WebPlatformsOwned = 0x1004200a;
    inline constexpr u64 WebSpam = 0x10042002;
    inline constexpr u64 WebVideoPreference = 0x1004200d;
    inline constexpr u64 CruxBgLargePublic = 0x406403fe;
    inline constexpr u64 CruxBgSmallPublic = 0x406403fd;
    inline constexpr u64 CruxBio = 0x43e803fa;
    inline constexpr u64 CruxBkgdImage = 0x100403f3;
    inline constexpr u64 CruxLastChangeTime = 0x700803f4;
    inline constexpr u64 CruxMediaMotto = 0x410003f6;
    inline constexpr u64 CruxMediaPicture = 0x406403e8;
    inline constexpr u64 CruxMediaStyle1 = 0x100403ea;
    inline constexpr u64 CruxMediaStyle2 = 0x100403eb;
    inline constexpr u64 CruxMediaStyle3 = 0x100403ec;
    inline constexpr u64 CruxOfflineId = 0x603403f2;
    inline constexpr u64 CruxTopAlbum1 = 0x100403ed;
    inline constexpr u64 CruxTopAlbum2 = 0x100403ee;
    inline constexpr u64 CruxTopAlbum3 = 0x100403ef;
    inline constexpr u64 CruxTopAlbum4 = 0x100403f0;
    inline constexpr u64 CruxTopAlbum5 = 0x100403f1;
    inline constexpr u64 CruxTopMediaid1 = 0x601003f7;
    inline constexpr u64 CruxTopMediaid2 = 0x601003f8;
    inline constexpr u64 CruxTopMediaid3 = 0x601003f9;
    inline constexpr u64 CruxTopMusic = 0x60a803f5;
    inline constexpr u64 FriendsappShowBuddies = 0x1004003e;
    inline constexpr u64 GamerActionAutoAim = 0x10040022;
    inline constexpr u64 GamerActionAutoCenter = 0x10040023;
    inline constexpr u64 GamerActionMovementControl = 0x10040024;
    inline constexpr u64 GamerControlSensitivity = 0x10040018;
    inline constexpr u64 GamerDifficulty = 0x10040015;
    inline constexpr u64 GamerPreferredColorFirst = 0x1004001d;
    inline constexpr u64 GamerPreferredColorSecond = 0x1004001e;
    inline constexpr u64 GamerPresenceUserState = 0x10040007;
    inline constexpr u64 GamerRaceAcceleratorControl = 0x10040029;
    inline constexpr u64 GamerRaceBrakeControl = 0x10040028;
    inline constexpr u64 GamerRaceCameraLocation = 0x10040027;
    inline constexpr u64 GamerRaceTransmission = 0x10040026;
    inline constexpr u64 GamerTier = 0x1004003a;
    inline constexpr u64 GamerType = 0x10040001;
    inline constexpr u64 GamerYaxisInversion = 0x10040002;
    inline constexpr u64 GamercardAchievementsEarned = 0x10040013;
    inline constexpr u64 GamercardAvatarInfo1 = 0x63e80044;
    inline constexpr u64 GamercardAvatarInfo2 = 0x63e80045;
    inline constexpr u64 GamercardCred = 0x10040006;
    inline constexpr u64 GamercardHasVision = 0x10040008;
    inline constexpr u64 GamercardMotto = 0x402c0011;
    inline constexpr u64 GamercardPartyInfo = 0x60800046;
    inline constexpr u64 GamercardPersonalPicture = 0x40640010;
    inline constexpr u64 GamercardPictureKey = 0x4064000f;
    inline constexpr u64 GamercardRegion = 0x10040005;
    inline constexpr u64 GamercardRep = 0x5004000b;
    inline constexpr u64 GamercardServiceTypeFlags = 0x1004003f;
    inline constexpr u64 GamercardTitleAchievementsEarned = 0x10040039;
    inline constexpr u64 GamercardTitleCredEarned = 0x10040038;
    inline constexpr u64 GamercardTitlesPlayed = 0x10040012;
    inline constexpr u64 GamercardUserBio = 0x43e80043;
    inline constexpr u64 GamercardUserLocation = 0x40520041;
    inline constexpr u64 GamercardUserName = 0x41040040;
    inline constexpr u64 GamercardUserUrl = 0x41900042;
    inline constexpr u64 GamercardZone = 0x10040004;
    inline constexpr u64 MessengerAutoSignin = 0x1004003c;
    inline constexpr u64 MessengerSignupState = 0x1004003b;
    inline constexpr u64 OptionControllerVibration = 0x10040003;
    inline constexpr u64 OptionVoiceMuted = 0x1004000c;
    inline constexpr u64 OptionVoiceThruSpeakers = 0x1004000d;
    inline constexpr u64 OptionVoiceVolume = 0x1004000e;
    inline constexpr u64 Permissions = 0x10040000;
    inline constexpr u64 SaveWindowsLivePassword = 0x1004003d;
    inline constexpr u64 TitleSpecific1 = 0x63e83fff;
    inline constexpr u64 TitleSpecific2 = 0x63e83ffe;
    inline constexpr u64 TitleSpecific3 = 0x63e83ffd;
    inline constexpr u64 LastOnLIVE = 0x7008004F;
    inline constexpr u64 YearsOnLive = 0x10040047;
    inline constexpr u64 TitleInformation = 0x8000;
    inline constexpr u64 AvatarImage = 0x8007;
}

enum class Gamerzone : u32
{
    None = 0,
    Recreational,
    Pro,
    Family,
    Underground
};

struct AvatarAwardData
{
    XdbfEntry entry;
    u32 initialSize;

    u32 structSize;
    u32 clothingType;
    u64 awardFlags;
    u32 titleID;
    u32 imageID;
    AchievementFlags flags{};
    std::optional<FileTimePoint> unlockTime;     // none: locked or unlocked offline
    AssetSubcategory subcategory;
    u32 colorizable;
    std::wstring name;
    std::wstring unlockedDescription;
    std::wstring lockedDescription;
};

enum class AvatarComponentMasks : u32
{
    Body = 2,
    Carryable = 0x1000,
    Earrings = 0x400,
    Glasses = 0x100,
    Gloves = 0x80,
    Hair = 4,
    Hat = 0x40,
    Head = 1,
    Ring = 0x800,
    Shirt = 8,
    Shoes = 0x20,
    Trousers = 0x10,
    Wristwear = 0x200
};

template <>
struct EnableFlags<AvatarComponentMasks> : std::true_type {};

} // namespace XboxInternals
