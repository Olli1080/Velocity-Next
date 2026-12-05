#ifndef VELOCITY_CORE_PROFILE_ACHIEVEMENTS_H
#define VELOCITY_CORE_PROFILE_ACHIEVEMENTS_H

// Achievement edits on an opened profile. Every function keeps three places in
// step: the achievement in the game GPD, the game's counters (its title entry
// in the dashboard GPD and two settings in the game GPD) and the gamercard
// totals in the dashboard GPD. Errors from XboxInternals are thrown as
// std::string, as everywhere else.

#include "profile/ProfileTitles.h"

#include <ctime>
#include <vector>

namespace ProfileEditing
{

// Locks or unlocks achievement `index` of `game`. Unlocking online also sets
// the unlock time and the game's last-played time to `now`. Setting the state
// an achievement already has changes nothing.
void SetAchievementState(DashboardGpd &dashboard, GameTitle &game, size_t index,
        UnlockState state, time_t now);

// Sets the unlock time of achievement `index`. Returns false when the time is
// already the stored one.
bool SetAchievementUnlockTime(GameTitle &game, size_t index, time_t seconds,
        unsigned int milliseconds);

// Unlocks every locked achievement of `game` offline. Achievements unlocked
// online stay online.
void UnlockAllAchievements(DashboardGpd &dashboard, GameTitle &game);

// Adds a new, locked achievement to `game` and returns its index. `png` may be
// empty; otherwise it must be a PNG image. The game's totals only change once
// the achievement has been written.
size_t AddAchievement(DashboardGpd &dashboard, GameTitle &game, AchievementEntry entry,
        const std::vector<u8> &png);

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_ACHIEVEMENTS_H
