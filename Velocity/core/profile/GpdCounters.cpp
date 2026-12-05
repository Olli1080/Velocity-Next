#include "profile/GpdCounters.h"

using namespace XboxInternals;

namespace ProfileEditing
{

namespace
{
    // The stored copy of setting `id`, created with value 0 when missing.
    SettingEntry FindOrCreateInt32(GpdBase &gpd, u64 id)
    {
        for (const SettingEntry &setting : gpd.settings)
            if (setting.entry.id == id)
                return setting;

        SettingEntry setting;
        setting.type = SettingEntryType::Int32;
        setting.int32 = 0;
        gpd.CreateSettingEntry(&setting, id);
        return setting;
    }

    void AddToInt32(GpdBase &gpd, u64 id, int delta)
    {
        SettingEntry setting = FindOrCreateInt32(gpd, id);
        setting.int32 = AddClamped(setting.int32, delta);
        gpd.WriteSettingEntry(setting);
    }

    void SetInt32(GpdBase &gpd, u64 id, u32 value)
    {
        SettingEntry setting = FindOrCreateInt32(gpd, id);
        setting.int32 = value;
        gpd.WriteSettingEntry(setting);
    }
}

void EnsureInt32Setting(GpdBase &gpd, SettingEntry &setting, u64 id)
{
    if (setting.entry.type != EntryType::Undefined)
        return;

    setting.type = SettingEntryType::Int32;
    setting.int32 = 0;
    gpd.CreateSettingEntry(&setting, id);
}

void AddToGamercardTotals(DashboardGpd &dashboard, int achievements, int gamerscore)
{
    EnsureInt32Setting(dashboard, dashboard.achievementsUnlocked, SettingIDs::GamercardAchievementsEarned);
    EnsureInt32Setting(dashboard, dashboard.gamerscoreUnlocked, SettingIDs::GamercardCred);

    if (achievements != 0)
    {
        dashboard.achievementsUnlocked.int32 = AddClamped(dashboard.achievementsUnlocked.int32,
                achievements);
        dashboard.WriteSettingEntry(dashboard.achievementsUnlocked);
    }
    if (gamerscore != 0)
    {
        dashboard.gamerscoreUnlocked.int32 = AddClamped(dashboard.gamerscoreUnlocked.int32,
                gamerscore);
        dashboard.WriteSettingEntry(dashboard.gamerscoreUnlocked);
    }
}

void AddToTitleSettings(GameGpd &gpd, int achievements, int gamerscore)
{
    AddToInt32(gpd, SettingIDs::GamercardTitleAchievementsEarned, achievements);
    AddToInt32(gpd, SettingIDs::GamercardTitleCredEarned, gamerscore);
}

void SetTitleSettings(GameGpd &gpd, u32 achievements, u32 gamerscore)
{
    SetInt32(gpd, SettingIDs::GamercardTitleAchievementsEarned, achievements);
    SetInt32(gpd, SettingIDs::GamercardTitleCredEarned, gamerscore);
}

} // namespace ProfileEditing
