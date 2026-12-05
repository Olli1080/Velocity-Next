#include "profile/Gamercard.h"

#include <XboxInternals/Error.h>

using namespace XboxInternals;

namespace ProfileEditing
{

namespace
{
    void Ensure(DashboardGpd &dashboard, SettingEntry &setting, SettingEntryType type, u64 id)
    {
        if (setting.entry.type != EntryType::Undefined)
            return;

        setting.type = type;
        setting.int32 = 0;
        setting.floatData = 0.0f;
        setting.str.clear();
        setting.binaryData.clear();
        dashboard.CreateSettingEntry(&setting, id);
    }

    void WriteString(DashboardGpd &dashboard, SettingEntry &setting, const std::wstring &value)
    {
        setting.str = value;
        dashboard.WriteSettingEntry(setting);
    }

    void WriteInt32(DashboardGpd &dashboard, SettingEntry &setting, u32 value)
    {
        setting.int32 = value;
        dashboard.WriteSettingEntry(setting);
    }
}

void EnsureGamercardSettings(DashboardGpd &dashboard)
{
    Ensure(dashboard, dashboard.gamerName, SettingEntryType::UnicodeString, SettingIDs::GamercardUserName);
    Ensure(dashboard, dashboard.gamerscoreUnlocked, SettingEntryType::Int32, SettingIDs::GamercardCred);
    Ensure(dashboard, dashboard.achievementsUnlocked, SettingEntryType::Int32, SettingIDs::GamercardAchievementsEarned);
    Ensure(dashboard, dashboard.motto, SettingEntryType::UnicodeString, SettingIDs::GamercardMotto);
    Ensure(dashboard, dashboard.gamerLocation, SettingEntryType::UnicodeString, SettingIDs::GamercardUserLocation);
    Ensure(dashboard, dashboard.gamerzone, SettingEntryType::Int32, SettingIDs::GamercardZone);
    Ensure(dashboard, dashboard.gamercardRegion, SettingEntryType::Int32, SettingIDs::GamercardRegion);
    Ensure(dashboard, dashboard.yearsOnLive, SettingEntryType::Int32, SettingIDs::YearsOnLive);
    Ensure(dashboard, dashboard.reputation, SettingEntryType::Float, SettingIDs::GamercardRep);
    Ensure(dashboard, dashboard.gamerBio, SettingEntryType::UnicodeString, SettingIDs::GamercardUserBio);
}

Gamercard ReadGamercard(Account &account, const DashboardGpd &dashboard)
{
    Gamercard card;
    card.gamertag = account.GetGamertag();
    card.liveEnabled = account.IsLiveEnabled();
    card.recovering = account.IsRecovering();
    card.passcodeEnabled = account.IsPasscodeEnabled();
    account.GetPasscode(card.passcode.data());
    card.serviceProvider = account.GetServiceProvider();

    card.name = dashboard.gamerName.str;
    card.motto = dashboard.motto.str;
    card.location = dashboard.gamerLocation.str;
    card.bio = dashboard.gamerBio.str;
    card.zone = dashboard.gamerzone.int32;
    card.region = dashboard.gamercardRegion.int32;
    card.yearsOnLive = dashboard.yearsOnLive.int32;
    card.reputation = dashboard.reputation.floatData;
    return card;
}

void WriteGamercard(Account &account, DashboardGpd &dashboard, const Gamercard &card)
{
    if (card.bio.size() > kMaxBioLength)
        throw XboxInternals::Error("Profile: The bio is longer than 499 characters.\n");

    account.SetGamertag(card.gamertag);
    account.SetPasscodeEnabled(card.passcodeEnabled);
    account.SetLiveEnabled(card.liveEnabled);
    account.SetRecovering(card.recovering);
    std::array<u8, 4> passcode = card.passcode;
    account.SetPasscode(passcode.data());
    if (card.serviceProvider == XboxLiveServiceProvider::ProductionNet || card.serviceProvider == XboxLiveServiceProvider::PartnerNet)
        account.SetOnlineServiceProvider(card.serviceProvider);

    EnsureGamercardSettings(dashboard);
    WriteString(dashboard, dashboard.gamerName, card.name);
    WriteString(dashboard, dashboard.motto, card.motto);
    WriteString(dashboard, dashboard.gamerLocation, card.location);
    WriteString(dashboard, dashboard.gamerBio, card.bio);
    WriteInt32(dashboard, dashboard.gamerzone, card.zone);
    WriteInt32(dashboard, dashboard.gamercardRegion, card.region);
    WriteInt32(dashboard, dashboard.yearsOnLive, card.yearsOnLive);
    dashboard.reputation.floatData = card.reputation;
    dashboard.WriteSettingEntry(dashboard.reputation);
}

} // namespace ProfileEditing
