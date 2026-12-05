#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/AvatarAsset/AssetHelpers.h>
#include <XboxInternals/Hex.h>
#include <XboxInternals/Narrow.h>
#include <sstream>

namespace XboxInternals
{

using std::stringstream;

std::string XdbfHelpers::EntryTypeToString(EntryType type)
{
    if (type < EntryType::Achievement || type > EntryType::AvatarAward)
        throw XboxInternals::Error("Xdbf: Invalid entry type.\n");

    std::string strings[6] = { "Achievement", "Image", "Setting", "Title", "String", "Avatar Award" };
    return strings[XboxInternals::ToUnderlying(type) - 1];
}

std::string XdbfHelpers::SettingEntryTypeToString(SettingEntryType type)
{
    if (type > SettingEntryType::TimeStamp)
        throw XboxInternals::Error("Xdbf: Invalid setting entry type.\n");

    std::string strings[8] = { "Context", "Int32", "Int64", "Double", "Unicode String", "Float", "Binary", "DataTime" };
    return strings[XboxInternals::ToUnderlying(type)];
}

bool XdbfHelpers::CompareEntries(XdbfEntry a, XdbfEntry b)
{
    if (a.type != b.type)
        return a.type < b.type;
    else
        return a.id < b.id;
}

std::string XdbfHelpers::GetAchievementState(AchievementEntry *entry)
{
    if (XboxInternals::HasFlag(entry->flags, AchievementFlags::UnlockedOnline))
        return "Unlocked Online";
    else if (XboxInternals::HasFlag(entry->flags, AchievementFlags::Unlocked))
        return "Unlocked Offline";
    else
        return "Locked";
}

std::string XdbfHelpers::AchievementTypeToString(AchievementFlags type)
{
    switch (type)
    {
        case AchievementFlags::Completion:
            return std::string("Completion");
        case AchievementFlags::Leveling:
            return std::string("Leveling");
        case AchievementFlags::Unlock:
            return std::string("Unlock");
        case AchievementFlags::Event:
            return std::string("Event");
        case AchievementFlags::Tournament:
            return std::string("Tournament");
        case AchievementFlags::Checkpoint:
            return std::string("Checkpoint");
        case AchievementFlags::Other:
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
        case SettingIDs::WebConnectionSpeed:
            return std::string("Web Connection Speed");
        case SettingIDs::WebEmailFormat:
            return std::string("Web Email Format");
        case SettingIDs::WebFavoriteGame:
            return std::string("Web Favorite Game");
        case SettingIDs::WebFavoriteGame1:
            return std::string("Web Favorite Game1");
        case SettingIDs::WebFavoriteGame2:
            return std::string("Web Favorite Game 2");
        case SettingIDs::WebFavoriteGame3:
            return std::string("Web Favorite Game 3");
        case SettingIDs::WebFavoriteGame4:
            return std::string("Web Favorite Game 4");
        case SettingIDs::WebFavoriteGame5:
            return std::string("Web Favorite Game 5");
        case SettingIDs::WebFavoriteGenre:
            return std::string("Web Favorite Genre");
        case SettingIDs::WebFlags:
            return std::string("Web Flags");
        case SettingIDs::WebFlash:
            return std::string("Web Flash");
        case SettingIDs::WebPlatformsOwned:
            return std::string("Web Platforms Owned");
        case SettingIDs::WebSpam:
            return std::string("Web Spam");
        case SettingIDs::WebVideoPreference:
            return std::string("Web Video Preference");
        case SettingIDs::CruxBgLargePublic:
            return std::string("Crux Bg Large Public");
        case SettingIDs::CruxBgSmallPublic:
            return std::string("Crux Bg Small Public");
        case SettingIDs::CruxBio:
            return std::string("Crux Bio");
        case SettingIDs::CruxBkgdImage:
            return std::string("Crux Bkgd Image");
        case SettingIDs::CruxLastChangeTime:
            return std::string("Crux Last Change Time");
        case SettingIDs::CruxMediaMotto:
            return std::string("Crux Media Motto");
        case SettingIDs::CruxMediaPicture:
            return std::string("Crux Media Picture");
        case SettingIDs::CruxMediaStyle1:
            return std::string("Crux Media Style 1");
        case SettingIDs::CruxMediaStyle2:
            return std::string("Crux Media Style 2");
        case SettingIDs::CruxMediaStyle3:
            return std::string("Crux Media Style 3");
        case SettingIDs::CruxOfflineId:
            return std::string("Crux Offline Id");
        case SettingIDs::CruxTopAlbum1:
            return std::string("Crux Top Album 1");
        case SettingIDs::CruxTopAlbum2:
            return std::string("Crux Top Album 2");
        case SettingIDs::CruxTopAlbum3:
            return std::string("Crux Top Album 3");
        case SettingIDs::CruxTopAlbum4:
            return std::string("Crux Top Album 4");
        case SettingIDs::CruxTopAlbum5:
            return std::string("Crux Top Album 5");
        case SettingIDs::CruxTopMediaid1:
            return std::string("Crux Top Mediaid 1");
        case SettingIDs::CruxTopMediaid2:
            return std::string("Crux Top Mediaid 2");
        case SettingIDs::CruxTopMediaid3:
            return std::string("Crux Top Mediaid 3");
        case SettingIDs::CruxTopMusic:
            return std::string("Crux Top Music");
        case SettingIDs::FriendsappShowBuddies:
            return std::string("Friendsapp Show Buddies");
        case SettingIDs::GamerActionAutoAim:
            return std::string("Gamer Action Auto Aim");
        case SettingIDs::GamerActionAutoCenter:
            return std::string("Gamer Action Auto Center");
        case SettingIDs::GamerActionMovementControl:
            return std::string("Gamer Action Movement Control");
        case SettingIDs::GamerControlSensitivity:
            return std::string("Gamer Control Sensitivity");
        case SettingIDs::GamerDifficulty:
            return std::string("Gamer Difficulty");
        case SettingIDs::GamerPreferredColorFirst:
            return std::string("Gamer Preferred Color First");
        case SettingIDs::GamerPreferredColorSecond:
            return std::string("Gamer Preferred Color Second");
        case SettingIDs::GamerPresenceUserState:
            return std::string("Gamer Presence User State");
        case SettingIDs::GamerRaceAcceleratorControl:
            return std::string("Gamer Race Accelerator Control");
        case SettingIDs::GamerRaceBrakeControl:
            return std::string("Gamer Race Brake Control");
        case SettingIDs::GamerRaceCameraLocation:
            return std::string("Gamer Race Camera Location");
        case SettingIDs::GamerRaceTransmission:
            return std::string("Gamer Race Transmission");
        case SettingIDs::GamerTier:
            return std::string("Gamer Tier");
        case SettingIDs::GamerType:
            return std::string("Gamer Type");
        case SettingIDs::YearsOnLive:
            return std::string("Years On LIVE");
        case SettingIDs::GamerYaxisInversion:
            return std::string("Gamer Yaxis Inversion");
        case SettingIDs::GamercardAchievementsEarned:
            return std::string("Gamercard Achievements Earned");
        case SettingIDs::GamercardAvatarInfo1:
            return std::string("Gamercard Avatar Info 1");
        case SettingIDs::GamercardAvatarInfo2:
            return std::string("Gamercard Avatar Info 2");
        case SettingIDs::GamercardCred:
            return std::string("Gamercard Cred");
        case SettingIDs::GamercardHasVision:
            return std::string("Gamercard Has Vision");
        case SettingIDs::GamercardMotto:
            return std::string("Gamercard Motto");
        case SettingIDs::GamercardPartyInfo:
            return std::string("Gamercard Party Info");
        case SettingIDs::GamercardPersonalPicture:
            return std::string("Gamercard Personal Picture");
        case SettingIDs::GamercardPictureKey:
            return std::string("Gamercard Picture Key");
        case SettingIDs::GamercardRegion:
            return std::string("Gamercard Region");
        case SettingIDs::GamercardRep:
            return std::string("Gamercard Rep");
        case SettingIDs::GamercardServiceTypeFlags:
            return std::string("Gamercard Service Type Flags");
        case SettingIDs::GamercardTitleAchievementsEarned:
            return std::string("Gamercard Title Achievements Earned");
        case SettingIDs::GamercardTitleCredEarned:
            return std::string("Gamercard Title Cred Earned");
        case SettingIDs::GamercardTitlesPlayed:
            return std::string("Gamercard Titles Played");
        case SettingIDs::GamercardUserBio:
            return std::string("Gamercard User Bio");
        case SettingIDs::GamercardUserLocation:
            return std::string("Gamercard User Location");
        case SettingIDs::GamercardUserName:
            return std::string("Gamercard User Name");
        case SettingIDs::GamercardUserUrl:
            return std::string("Gamercard User Url");
        case SettingIDs::GamercardZone:
            return std::string("Gamercard Zone");
        case SettingIDs::MessengerAutoSignin:
            return std::string("Messenger Auto Signin");
        case SettingIDs::MessengerSignupState:
            return std::string("Messenger Signup State");
        case SettingIDs::OptionControllerVibration:
            return std::string("Option Controller Vibration");
        case SettingIDs::OptionVoiceMuted:
            return std::string("Option Voice Muted");
        case SettingIDs::OptionVoiceThruSpeakers:
            return std::string("Option Voice Thru Speakers");
        case SettingIDs::OptionVoiceVolume:
            return std::string("Option Voice Volume");
        case SettingIDs::Permissions:
            return std::string("Permissions");
        case SettingIDs::SaveWindowsLivePassword:
            return std::string("Save Windows Live Password");
        case SettingIDs::TitleSpecific1:
            return std::string("Title Specific 1");
        case SettingIDs::TitleSpecific2:
            return std::string("Title Specific 2");
        case SettingIDs::TitleSpecific3:
            return std::string("Title Specific 3");
        case SettingIDs::LastOnLIVE:
            return std::string("Last On LIVE");
        case SettingIDs::TitleInformation:
            return std::string("Title Information");
        case SettingIDs::AvatarImage:
            return std::string("Avatar Image");
        default:
            return "0x" + Hex::LowerNumber(id);
    }
}

std::string XdbfHelpers::RegionIDtoString(XboxLiveCountry id)
{
    switch (id)
    {
        case XboxLiveCountry::Albania:
            return std::string("Albania");
        case XboxLiveCountry::Algeria:
            return std::string("Algeria");
        case XboxLiveCountry::Argentina:
            return std::string("Argentina");
        case XboxLiveCountry::Armenia:
            return std::string("Armenia");
        case XboxLiveCountry::Australia:
            return std::string("Australia");
        case XboxLiveCountry::Austria:
            return std::string("Austria");
        case XboxLiveCountry::Azerbaijan:
            return std::string("Azerbaijan");
        case XboxLiveCountry::Bahrain:
            return std::string("Bahrain");
        case XboxLiveCountry::Belarus:
            return std::string("Belarus");
        case XboxLiveCountry::Belgium:
            return std::string("Belgium");
        case XboxLiveCountry::Belize:
            return std::string("Belize");
        case XboxLiveCountry::Bolivia:
            return std::string("Bolivia");
        case XboxLiveCountry::Brazil:
            return std::string("Brazil");
        case XboxLiveCountry::BruneiDarussalam:
            return std::string("Brunei Darussalam");
        case XboxLiveCountry::Bulgaria:
            return std::string("Bulgaria");
        case XboxLiveCountry::Canada:
            return std::string("Canada");
        case XboxLiveCountry::Chile:
            return std::string("Chile");
        case XboxLiveCountry::China:
            return std::string("China");
        case XboxLiveCountry::Colombia:
            return std::string("Colombia");
        case XboxLiveCountry::CostaRica:
            return std::string("CostaRica");
        case XboxLiveCountry::Croatia:
            return std::string("Croatia");
        case XboxLiveCountry::CzechRepublic:
            return std::string("Czech Republic");
        case XboxLiveCountry::Denmark:
            return std::string("Denmark");
        case XboxLiveCountry::DominicanRepublic:
            return std::string("Dominican Republic");
        case XboxLiveCountry::Ecuador:
            return std::string("Ecuador");
        case XboxLiveCountry::Egypt:
            return std::string("Egypt");
        case XboxLiveCountry::ElSalvador:
            return std::string("ElSalvador");
        case XboxLiveCountry::Estonia:
            return std::string("Estonia");
        case XboxLiveCountry::FaroeIslands:
            return std::string("Faroe Islands");
        case XboxLiveCountry::Finland:
            return std::string("Finland");
        case XboxLiveCountry::France:
            return std::string("France");
        case XboxLiveCountry::Georgia:
            return std::string("Georgia");
        case XboxLiveCountry::Germany:
            return std::string("Germany");
        case XboxLiveCountry::Greece:
            return std::string("Greece");
        case XboxLiveCountry::Guatemala:
            return std::string("Guatemala");
        case XboxLiveCountry::Honduras:
            return std::string("Honduras");
        case XboxLiveCountry::HongKong:
            return std::string("HongKong");
        case XboxLiveCountry::Hungary:
            return std::string("Hungary");
        case XboxLiveCountry::Iceland:
            return std::string("Iceland");
        case XboxLiveCountry::India:
            return std::string("India");
        case XboxLiveCountry::Indonesia:
            return std::string("Indonesia");
        case XboxLiveCountry::Iran:
            return std::string("Iran");
        case XboxLiveCountry::Iraq:
            return std::string("Iraq");
        case XboxLiveCountry::Ireland:
            return std::string("Ireland");
        case XboxLiveCountry::Israel:
            return std::string("Israel");
        case XboxLiveCountry::Italy:
            return std::string("Italy");
        case XboxLiveCountry::Jamaica:
            return std::string("Jamaica");
        case XboxLiveCountry::Japan:
            return std::string("Japan");
        case XboxLiveCountry::Jordan:
            return std::string("Jordan");
        case XboxLiveCountry::Kazakhstan:
            return std::string("Kazakhstan");
        case XboxLiveCountry::Kenya:
            return std::string("Kenya");
        case XboxLiveCountry::Korea:
            return std::string("Korea");
        case XboxLiveCountry::Kuwait:
            return std::string("Kuwait");
        case XboxLiveCountry::Kyrgyzstan:
            return std::string("Kyrgyzstan");
        case XboxLiveCountry::Latvia:
            return std::string("Latvia");
        case XboxLiveCountry::Lebanon:
            return std::string("Lebanon");
        case XboxLiveCountry::LibyanArabJamahiriya:
            return std::string("Libyan Arab Jamahiriya");
        case XboxLiveCountry::Liechtenstein:
            return std::string("Liechtenstein");
        case XboxLiveCountry::Lithuania:
            return std::string("Lithuania");
        case XboxLiveCountry::Luxembourg:
            return std::string("Luxembourg");
        case XboxLiveCountry::Macao:
            return std::string("Macao");
        case XboxLiveCountry::Macedonia:
            return std::string("Macedonia");
        case XboxLiveCountry::Malaysia:
            return std::string("Malaysia");
        case XboxLiveCountry::Maldives:
            return std::string("Maldives");
        case XboxLiveCountry::Mexico:
            return std::string("Mexico");
        case XboxLiveCountry::Monaco:
            return std::string("Monaco");
        case XboxLiveCountry::Mongolia:
            return std::string("Mongolia");
        case XboxLiveCountry::Morocco:
            return std::string("Morocco");
        case XboxLiveCountry::Netherlands:
            return std::string("Netherlands");
        case XboxLiveCountry::NewZealand:
            return std::string("New Zealand");
        case XboxLiveCountry::Nicaragua:
            return std::string("Nicaragua");
        case XboxLiveCountry::Norway:
            return std::string("Norway");
        case XboxLiveCountry::Oman:
            return std::string("Oman");
        case XboxLiveCountry::Pakistan:
            return std::string("Pakistan");
        case XboxLiveCountry::Panama:
            return std::string("Panama");
        case XboxLiveCountry::Paraguay:
            return std::string("Paraguay");
        case XboxLiveCountry::Peru:
            return std::string("Peru");
        case XboxLiveCountry::Philippines:
            return std::string("Philippines");
        case XboxLiveCountry::Poland:
            return std::string("Poland");
        case XboxLiveCountry::Portugal:
            return std::string("Portugal");
        case XboxLiveCountry::PuertoRico:
            return std::string("Puerto Rico");
        case XboxLiveCountry::Qatar:
            return std::string("Qatar");
        case XboxLiveCountry::Romania:
            return std::string("Romania");
        case XboxLiveCountry::RussianFederation:
            return std::string("Russian Federation");
        case XboxLiveCountry::SaudiArabia:
            return std::string("SaudiArabia");
        case XboxLiveCountry::Singapore:
            return std::string("Singapore");
        case XboxLiveCountry::Slovakia:
            return std::string("Slovakia");
        case XboxLiveCountry::Slovenia:
            return std::string("Slovenia");
        case XboxLiveCountry::SouthAfrica:
            return std::string("SouthAfrica");
        case XboxLiveCountry::Spain:
            return std::string("Spain");
        case XboxLiveCountry::Sweden:
            return std::string("Sweden");
        case XboxLiveCountry::Switzerland:
            return std::string("Switzerland");
        case XboxLiveCountry::SyrianArabRepublic:
            return std::string("Syrian Arab Republic");
        case XboxLiveCountry::Taiwan:
            return std::string("Taiwan");
        case XboxLiveCountry::Thailand:
            return std::string("Thailand");
        case XboxLiveCountry::TrinidadAndTobago:
            return std::string("Trinidad And Tobago");
        case XboxLiveCountry::Tunisia:
            return std::string("Tunisia");
        case XboxLiveCountry::Turkey:
            return std::string("Turkey");
        case XboxLiveCountry::Ukraine:
            return std::string("Ukraine");
        case XboxLiveCountry::UnitedArabEmirates:
            return std::string("United Arab Emirates");
        case XboxLiveCountry::UnitedKingdom:
            return std::string("United Kingdom");
        case XboxLiveCountry::UnitedStates:
            return std::string("United States");
        case XboxLiveCountry::Unknown:
            return std::string("Unknown");
        case XboxLiveCountry::Uruguay:
            return std::string("Uruguay");
        case XboxLiveCountry::Uzbekistan:
            return std::string("Uzbekistan");
        case XboxLiveCountry::Venezuela:
            return std::string("Venezuela");
        case XboxLiveCountry::Vietnam:
            return std::string("Vietnam");
        case XboxLiveCountry::Yemen:
            return std::string("Yemen");
        case XboxLiveCountry::Zimbabwe:
            return std::string("Zimbabwe");
        default:
            throw XboxInternals::Error("Gpd: Error converting region ID to string, invalid region.\n");
    }
}

} // namespace XboxInternals
