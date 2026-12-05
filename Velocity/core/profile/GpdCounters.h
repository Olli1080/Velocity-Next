#ifndef VELOCITY_CORE_PROFILE_GPDCOUNTERS_H
#define VELOCITY_CORE_PROFILE_GPDCOUNTERS_H

// Internal to the profile model: the achievement counters that live as settings
// in the dashboard GPD (gamercard totals) and in each game GPD (per-title
// totals).

#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/GameGpd.h>

#include <limits>

namespace ProfileEditing
{

// value + delta, clamped to the range of T. Counters in a profile can already
// be inconsistent; a lock must not wrap a zero count around to 4 billion.
template <typename T>
T AddClamped(T value, long long delta)
{
    const long long result = static_cast<long long>(value) + delta;
    if (result < 0)
        return 0;
    if (result > static_cast<long long>(std::numeric_limits<T>::max()))
        return std::numeric_limits<T>::max();
    return static_cast<T>(result);
}

// Creates `setting` as an Int32 setting with value 0 if the GPD doesn't have it.
void EnsureInt32Setting(GpdBase &gpd, SettingEntry &setting, u64 id);

// The gamercard totals (dashboard settings GamercardAchievementsEarned and
// GamercardCred), created when missing.
void AddToGamercardTotals(DashboardGpd &dashboard, int achievements, int gamerscore);

// The per-title totals in a game GPD (GamercardTitleAchievementsEarned and
// GamercardTitleCredEarned), created when missing. The GPD must be open for
// writing.
void AddToTitleSettings(GameGpd &gpd, int achievements, int gamerscore);
void SetTitleSettings(GameGpd &gpd, u32 achievements, u32 gamerscore);

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_GPDCOUNTERS_H
