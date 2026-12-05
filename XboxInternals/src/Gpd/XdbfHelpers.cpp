#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/AvatarAsset/AssetHelpers.h>
#include <XboxInternals/Hex.h>
#include <XboxInternals/Narrow.h>
#include <ctime>
#include <sstream>

using std::stringstream;

namespace
{
    constexpr u64 kUnixEpochTicks = 116444736000000000ULL;
    constexpr u64 kTicksPerSecond = 10000000ULL;

    u64 FileTimeTicks(FileTime time)
    {
        return (static_cast<u64>(time.highDateTime) << 32) | time.lowDateTime;
    }

    FileTime FileTimeFromTicks(u64 ticks)
    {
        FileTime time;
        time.lowDateTime = static_cast<u32>(ticks);         // the two halves of the 64-bit value
        time.highDateTime = static_cast<u32>(ticks >> 32);
        return time;
    }
}

std::string XdbfHelpers::EntryTypeToString(EntryType type)
{
    if (type < 1 || type > 6)
        throw XboxInternals::Error("Xdbf: Invalid entry type.\n");

    std::string strings[6] = { "Achievement", "Image", "Setting", "Title", "String", "Avatar Award" };
    return strings[type - 1];
}

std::string XdbfHelpers::SettingEntryTypeToString(SettingEntryType type)
{
    if (type < 0 || type > 7)
        throw XboxInternals::Error("Xdbf: Invalid setting entry type.\n");

    std::string strings[8] = { "Context", "Int32", "Int64", "Double", "Unicode String", "Float", "Binary", "DataTime" };
    return strings[type];
}

bool XdbfHelpers::CompareEntries(XdbfEntry a, XdbfEntry b)
{
    if (a.type != b.type)
        return a.type < b.type;
    else
        return a.id < b.id;
}

time_t XdbfHelpers::FILETIMEtoTimeT(FileTime time)
{
    const u64 ticks = FileTimeTicks(time);
    if (ticks >= kUnixEpochTicks)
        return static_cast<time_t>((ticks - kUnixEpochTicks) / kTicksPerSecond);

    // Floor, so a time before 1970 does not round toward zero.
    return -static_cast<time_t>((kUnixEpochTicks - ticks + kTicksPerSecond - 1) / kTicksPerSecond);
}

unsigned int XdbfHelpers::FILETIMEtoMilliseconds(FileTime time)
{
    // The epoch offset is a whole number of seconds, so the remainder is the
    // sub-second part for dates on both sides of 1970.
    return static_cast<unsigned int>((FileTimeTicks(time) % kTicksPerSecond) / 10000);
}

FileTime XdbfHelpers::TimeTtoFILETIME(time_t time)
{
    return TimeTtoFILETIME(time, 0);
}

FileTime XdbfHelpers::TimeTtoFILETIME(time_t time, unsigned int millis)
{
    millis = millis % 1000; // make sure 0-999 ms

    // A time before 1970 is negative; the unsigned arithmetic wraps it to the
    // right tick count for any date after 1601.
    const u64 ticks = static_cast<u64>(time) * kTicksPerSecond + u64{millis} * 10000 + kUnixEpochTicks;
    return FileTimeFromTicks(ticks);
}

std::string XdbfHelpers::GetAchievementState(AchievementEntry *entry)
{
    if (entry->flags & UnlockedOnline)
        return "Unlocked Online";
    else if (entry->flags & Unlocked)
        return "Unlocked Offline";
    else
        return "Locked";
}

std::string XdbfHelpers::AchievementTypeToString(AchievementFlags type)
{
    switch (type)
    {
        case Completion:
            return std::string("Completion");
        case Leveling:
            return std::string("Leveling");
        case Unlock:
            return std::string("Unlock");
        case Event:
            return std::string("Event");
        case Tournament:
            return std::string("Tournament");
        case Checkpoint:
            return std::string("Checkpoint");
        case Other:
            return std::string("Other");
        default:
            throw XboxInternals::Error("Gpd: Invalid achievement type.\n");
    }
}

std::string XdbfHelpers::AssetSubcategoryToString(AssetSubcategory category)
{
    return AssetHelpers::AssetSubcategoryToString(category);
}

std::string XdbfHelpers::AssetGenderToString(AssetGender gender)
{
    return AssetHelpers::AssetGenderToString(gender);
}

namespace
{
    // UTF-16 code units for ws, without the terminator. A wchar_t above
    // 0xFFFF (Linux, where wchar_t is UTF-32) becomes a surrogate pair.
    u64 Utf16Units(const std::wstring &ws)
    {
        u64 units = 0;
        for (wchar_t c : ws)
            units += (static_cast<u32>(c) > 0xFFFF) ? 2 : 1;
        return units;
    }
}

u32 XdbfHelpers::StringBytes(const std::wstring &ws)
{
    return XboxInternals::Narrow<u32>((Utf16Units(ws) + 1) * 2, "GPD: The string length");
}

u32 XdbfHelpers::EntryLength(u32 fixedSize,
        std::initializer_list<std::reference_wrapper<const std::wstring>> strings)
{
    u64 length = fixedSize;
    for (const std::wstring &ws : strings)
        length += (Utf16Units(ws) + 1) * 2;
    return XboxInternals::Narrow<u32>(length, "GPD: The entry length");
}

std::string XdbfHelpers::IDtoString(u64 id)
{
    switch (id)
    {
        case WebConnectionSpeed:
            return std::string("Web Connection Speed");
        case WebEmailFormat:
            return std::string("Web Email Format");
        case WebFavoriteGame:
            return std::string("Web Favorite Game");
        case WebFavoriteGame1:
            return std::string("Web Favorite Game1");
        case WebFavoriteGame2:
            return std::string("Web Favorite Game 2");
        case WebFavoriteGame3:
            return std::string("Web Favorite Game 3");
        case WebFavoriteGame4:
            return std::string("Web Favorite Game 4");
        case WebFavoriteGame5:
            return std::string("Web Favorite Game 5");
        case WebFavoriteGenre:
            return std::string("Web Favorite Genre");
        case WebFlags:
            return std::string("Web Flags");
        case WebFlash:
            return std::string("Web Flash");
        case WebPlatformsOwned:
            return std::string("Web Platforms Owned");
        case WebSpam:
            return std::string("Web Spam");
        case WebVideoPreference:
            return std::string("Web Video Preference");
        case CruxBgLargePublic:
            return std::string("Crux Bg Large Public");
        case CruxBgSmallPublic:
            return std::string("Crux Bg Small Public");
        case CruxBio:
            return std::string("Crux Bio");
        case CruxBkgdImage:
            return std::string("Crux Bkgd Image");
        case CruxLastChangeTime:
            return std::string("Crux Last Change Time");
        case CruxMediaMotto:
            return std::string("Crux Media Motto");
        case CruxMediaPicture:
            return std::string("Crux Media Picture");
        case CruxMediaStyle1:
            return std::string("Crux Media Style 1");
        case CruxMediaStyle2:
            return std::string("Crux Media Style 2");
        case CruxMediaStyle3:
            return std::string("Crux Media Style 3");
        case CruxOfflineId:
            return std::string("Crux Offline Id");
        case CruxTopAlbum1:
            return std::string("Crux Top Album 1");
        case CruxTopAlbum2:
            return std::string("Crux Top Album 2");
        case CruxTopAlbum3:
            return std::string("Crux Top Album 3");
        case CruxTopAlbum4:
            return std::string("Crux Top Album 4");
        case CruxTopAlbum5:
            return std::string("Crux Top Album 5");
        case CruxTopMediaid1:
            return std::string("Crux Top Mediaid 1");
        case CruxTopMediaid2:
            return std::string("Crux Top Mediaid 2");
        case CruxTopMediaid3:
            return std::string("Crux Top Mediaid 3");
        case CruxTopMusic:
            return std::string("Crux Top Music");
        case FriendsappShowBuddies:
            return std::string("Friendsapp Show Buddies");
        case GamerActionAutoAim:
            return std::string("Gamer Action Auto Aim");
        case GamerActionAutoCenter:
            return std::string("Gamer Action Auto Center");
        case GamerActionMovementControl:
            return std::string("Gamer Action Movement Control");
        case GamerControlSensitivity:
            return std::string("Gamer Control Sensitivity");
        case GamerDifficulty:
            return std::string("Gamer Difficulty");
        case GamerPreferredColorFirst:
            return std::string("Gamer Preferred Color First");
        case GamerPreferredColorSecond:
            return std::string("Gamer Preferred Color Second");
        case GamerPresenceUserState:
            return std::string("Gamer Presence User State");
        case GamerRaceAcceleratorControl:
            return std::string("Gamer Race Accelerator Control");
        case GamerRaceBrakeControl:
            return std::string("Gamer Race Brake Control");
        case GamerRaceCameraLocation:
            return std::string("Gamer Race Camera Location");
        case GamerRaceTransmission:
            return std::string("Gamer Race Transmission");
        case GamerTier:
            return std::string("Gamer Tier");
        case GamerType:
            return std::string("Gamer Type");
        case YearsOnLive:
            return std::string("Years On LIVE");
        case GamerYaxisInversion:
            return std::string("Gamer Yaxis Inversion");
        case GamercardAchievementsEarned:
            return std::string("Gamercard Achievements Earned");
        case GamercardAvatarInfo1:
            return std::string("Gamercard Avatar Info 1");
        case GamercardAvatarInfo2:
            return std::string("Gamercard Avatar Info 2");
        case GamercardCred:
            return std::string("Gamercard Cred");
        case GamercardHasVision:
            return std::string("Gamercard Has Vision");
        case GamercardMotto:
            return std::string("Gamercard Motto");
        case GamercardPartyInfo:
            return std::string("Gamercard Party Info");
        case GamercardPersonalPicture:
            return std::string("Gamercard Personal Picture");
        case GamercardPictureKey:
            return std::string("Gamercard Picture Key");
        case GamercardRegion:
            return std::string("Gamercard Region");
        case GamercardRep:
            return std::string("Gamercard Rep");
        case GamercardServiceTypeFlags:
            return std::string("Gamercard Service Type Flags");
        case GamercardTitleAchievementsEarned:
            return std::string("Gamercard Title Achievements Earned");
        case GamercardTitleCredEarned:
            return std::string("Gamercard Title Cred Earned");
        case GamercardTitlesPlayed:
            return std::string("Gamercard Titles Played");
        case GamercardUserBio:
            return std::string("Gamercard User Bio");
        case GamercardUserLocation:
            return std::string("Gamercard User Location");
        case GamercardUserName:
            return std::string("Gamercard User Name");
        case GamercardUserUrl:
            return std::string("Gamercard User Url");
        case GamercardZone:
            return std::string("Gamercard Zone");
        case MessengerAutoSignin:
            return std::string("Messenger Auto Signin");
        case MessengerSignupState:
            return std::string("Messenger Signup State");
        case OptionControllerVibration:
            return std::string("Option Controller Vibration");
        case OptionVoiceMuted:
            return std::string("Option Voice Muted");
        case OptionVoiceThruSpeakers:
            return std::string("Option Voice Thru Speakers");
        case OptionVoiceVolume:
            return std::string("Option Voice Volume");
        case Permissions:
            return std::string("Permissions");
        case SaveWindowsLivePassword:
            return std::string("Save Windows Live Password");
        case TitleSpecific1:
            return std::string("Title Specific 1");
        case TitleSpecific2:
            return std::string("Title Specific 2");
        case TitleSpecific3:
            return std::string("Title Specific 3");
        case LastOnLIVE:
            return std::string("Last On LIVE");
        case TitleInformation:
            return std::string("Title Information");
        case AvatarImage:
            return std::string("Avatar Image");
        default:
            return "0x" + Hex::LowerNumber(id);
    }
}

std::string XdbfHelpers::RegionIDtoString(XboxLiveCountry id)
{
    switch (id)
    {
        case Albania:
            return std::string("Albania");
        case Algeria:
            return std::string("Algeria");
        case Argentina:
            return std::string("Argentina");
        case Armenia:
            return std::string("Armenia");
        case Australia:
            return std::string("Australia");
        case Austria:
            return std::string("Austria");
        case Azerbaijan:
            return std::string("Azerbaijan");
        case Bahrain:
            return std::string("Bahrain");
        case Belarus:
            return std::string("Belarus");
        case Belgium:
            return std::string("Belgium");
        case Belize:
            return std::string("Belize");
        case Bolivia:
            return std::string("Bolivia");
        case Brazil:
            return std::string("Brazil");
        case BruneiDarussalam:
            return std::string("Brunei Darussalam");
        case Bulgaria:
            return std::string("Bulgaria");
        case Canada:
            return std::string("Canada");
        case Chile:
            return std::string("Chile");
        case China:
            return std::string("China");
        case Colombia:
            return std::string("Colombia");
        case CostaRica:
            return std::string("CostaRica");
        case Croatia:
            return std::string("Croatia");
        case CzechRepublic:
            return std::string("Czech Republic");
        case Denmark:
            return std::string("Denmark");
        case DominicanRepublic:
            return std::string("Dominican Republic");
        case Ecuador:
            return std::string("Ecuador");
        case Egypt:
            return std::string("Egypt");
        case ElSalvador:
            return std::string("ElSalvador");
        case Estonia:
            return std::string("Estonia");
        case FaroeIslands:
            return std::string("Faroe Islands");
        case Finland:
            return std::string("Finland");
        case France:
            return std::string("France");
        case Georgia:
            return std::string("Georgia");
        case Germany:
            return std::string("Germany");
        case Greece:
            return std::string("Greece");
        case Guatemala:
            return std::string("Guatemala");
        case Honduras:
            return std::string("Honduras");
        case HongKong:
            return std::string("HongKong");
        case Hungary:
            return std::string("Hungary");
        case Iceland:
            return std::string("Iceland");
        case India:
            return std::string("India");
        case Indonesia:
            return std::string("Indonesia");
        case Iran:
            return std::string("Iran");
        case Iraq:
            return std::string("Iraq");
        case Ireland:
            return std::string("Ireland");
        case Israel:
            return std::string("Israel");
        case Italy:
            return std::string("Italy");
        case Jamaica:
            return std::string("Jamaica");
        case Japan:
            return std::string("Japan");
        case Jordan:
            return std::string("Jordan");
        case Kazakhstan:
            return std::string("Kazakhstan");
        case Kenya:
            return std::string("Kenya");
        case Korea:
            return std::string("Korea");
        case Kuwait:
            return std::string("Kuwait");
        case Kyrgyzstan:
            return std::string("Kyrgyzstan");
        case Latvia:
            return std::string("Latvia");
        case Lebanon:
            return std::string("Lebanon");
        case LibyanArabJamahiriya:
            return std::string("Libyan Arab Jamahiriya");
        case Liechtenstein:
            return std::string("Liechtenstein");
        case Lithuania:
            return std::string("Lithuania");
        case Luxembourg:
            return std::string("Luxembourg");
        case Macao:
            return std::string("Macao");
        case Macedonia:
            return std::string("Macedonia");
        case Malaysia:
            return std::string("Malaysia");
        case Maldives:
            return std::string("Maldives");
        case Mexico:
            return std::string("Mexico");
        case Monaco:
            return std::string("Monaco");
        case Mongolia:
            return std::string("Mongolia");
        case Morocco:
            return std::string("Morocco");
        case Netherlands:
            return std::string("Netherlands");
        case NewZealand:
            return std::string("New Zealand");
        case Nicaragua:
            return std::string("Nicaragua");
        case Norway:
            return std::string("Norway");
        case Oman:
            return std::string("Oman");
        case Pakistan:
            return std::string("Pakistan");
        case Panama:
            return std::string("Panama");
        case Paraguay:
            return std::string("Paraguay");
        case Peru:
            return std::string("Peru");
        case Philippines:
            return std::string("Philippines");
        case Poland:
            return std::string("Poland");
        case Portugal:
            return std::string("Portugal");
        case PuertoRico:
            return std::string("Puerto Rico");
        case Qatar:
            return std::string("Qatar");
        case Romania:
            return std::string("Romania");
        case RussianFederation:
            return std::string("Russian Federation");
        case SaudiArabia:
            return std::string("SaudiArabia");
        case Singapore:
            return std::string("Singapore");
        case Slovakia:
            return std::string("Slovakia");
        case Slovenia:
            return std::string("Slovenia");
        case SouthAfrica:
            return std::string("SouthAfrica");
        case Spain:
            return std::string("Spain");
        case Sweden:
            return std::string("Sweden");
        case Switzerland:
            return std::string("Switzerland");
        case SyrianArabRepublic:
            return std::string("Syrian Arab Republic");
        case Taiwan:
            return std::string("Taiwan");
        case Thailand:
            return std::string("Thailand");
        case TrinidadAndTobago:
            return std::string("Trinidad And Tobago");
        case Tunisia:
            return std::string("Tunisia");
        case Turkey:
            return std::string("Turkey");
        case Ukraine:
            return std::string("Ukraine");
        case UnitedArabEmirates:
            return std::string("United Arab Emirates");
        case UnitedKingdom:
            return std::string("United Kingdom");
        case UnitedStates:
            return std::string("United States");
        case UnknownCountry:
            return std::string("Unknown");
        case Uruguay:
            return std::string("Uruguay");
        case Uzbekistan:
            return std::string("Uzbekistan");
        case Venezuela:
            return std::string("Venezuela");
        case Vietnam:
            return std::string("Vietnam");
        case Yemen:
            return std::string("Yemen");
        case Zimbabwe:
            return std::string("Zimbabwe");
        default:
            throw XboxInternals::Error("Gpd: Error converting region ID to string, invalid region.\n");
    }
}


