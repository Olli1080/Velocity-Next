#include "profile/Achievements.h"

#include <XboxInternals/Error.h>

#include "profile/GpdCounters.h"

#include <algorithm>
#include <ctime>

namespace ProfileEditing
{

namespace
{
    // The flag bits that mark an achievement or award as unlocked, and the bit
    // the dashboard sets alongside them.
    constexpr u32 kUnlockBits = Unlocked | UnlockedOnline;
    constexpr u32 kUnlockedMarker = 0x100000;

    AchievementEntry &AchievementAt(GameTitle &game, size_t index)
    {
        if (game.gpd == nullptr || game.title == nullptr)
            throw XboxInternals::Error("Profile: The game has no GPD loaded.\n");
        if (index >= game.gpd->achievements.size())
            throw XboxInternals::Error("Profile: Achievement index out of range.\n");
        return game.gpd->achievements[index];
    }
}

void SetAchievementState(DashboardGpd &dashboard, GameTitle &game, size_t index,
        UnlockState state, time_t now)
{
    AchievementEntry &achievement = AchievementAt(game, index);
    const UnlockState current = StateFromFlags(achievement.flags);
    if (current == state)
        return;

    TitleEntry &title = *game.title;
    const bool wasUnlocked = current != UnlockState::Locked;
    const bool isUnlocked = state != UnlockState::Locked;

    GameGpdWriter writer(*game.gpd);

    // Counters first, from the old and the new state.
    int achievementDelta = 0;
    int gamerscoreDelta = 0;
    if (!wasUnlocked && isUnlocked)
    {
        achievementDelta = 1;
        gamerscoreDelta = static_cast<int>(achievement.gamerscore);
    }
    else if (wasUnlocked && !isUnlocked)
    {
        achievementDelta = -1;
        gamerscoreDelta = -static_cast<int>(achievement.gamerscore);
    }

    title.achievementsUnlocked = AddClamped(title.achievementsUnlocked, achievementDelta);
    title.gamerscoreUnlocked = AddClamped(title.gamerscoreUnlocked, gamerscoreDelta);
    if (current == UnlockState::UnlockedOnline)
        title.achievementsUnlockedOnline = AddClamped<u16>(title.achievementsUnlockedOnline, -1);
    if (state == UnlockState::UnlockedOnline)
        title.achievementsUnlockedOnline = AddClamped<u16>(title.achievementsUnlockedOnline, 1);

    if (achievementDelta != 0)
    {
        AddToGamercardTotals(dashboard, achievementDelta, gamerscoreDelta);
        AddToTitleSettings(*game.gpd, achievementDelta, gamerscoreDelta);
    }

    // Then the achievement itself.
    achievement.flags &= ~kUnlockBits;
    if (isUnlocked)
        achievement.flags |= Unlocked | kUnlockedMarker;
    if (state == UnlockState::UnlockedOnline)
    {
        achievement.flags |= UnlockedOnline;
        achievement.unlockTime = static_cast<unsigned int>(now);
        achievement.unlockTimeMilliseconds = 0;
        title.lastPlayed = now;
    }

    title.flags |= SyncAchievement | DownloadAchievementImage;

    game.gpd->WriteAchievementEntry(&achievement);
    dashboard.WriteTitleEntry(&title);
    game.modified = true;
}

bool SetAchievementUnlockTime(GameTitle &game, size_t index, time_t seconds,
        unsigned int milliseconds)
{
    AchievementEntry &achievement = AchievementAt(game, index);
    if (achievement.unlockTime == static_cast<unsigned int>(seconds) &&
            achievement.unlockTimeMilliseconds == milliseconds)
        return false;

    GameGpdWriter writer(*game.gpd);
    achievement.unlockTime = static_cast<unsigned int>(seconds);
    achievement.unlockTimeMilliseconds = milliseconds;
    game.gpd->WriteAchievementEntry(&achievement);
    game.modified = true;
    return true;
}

void UnlockAllAchievements(DashboardGpd &dashboard, GameTitle &game)
{
    if (game.gpd == nullptr || game.title == nullptr)
        throw XboxInternals::Error("Profile: The game has no GPD loaded.\n");

    int newlyUnlocked = 0;
    int gamerscoreAdded = 0;
    for (const AchievementEntry &achievement : game.gpd->achievements)
    {
        if ((achievement.flags & Unlocked) == 0)
        {
            newlyUnlocked++;
            gamerscoreAdded += static_cast<int>(achievement.gamerscore);
        }
    }

    TitleEntry &title = *game.title;
    {
        GameGpdWriter writer(*game.gpd);
        game.gpd->UnlockAllAchievementsOffline();
        SetTitleSettings(*game.gpd, title.achievementCount, title.totalGamerscore);
    }

    title.achievementsUnlocked = title.achievementCount;
    title.gamerscoreUnlocked = title.totalGamerscore;
    title.flags |= SyncAchievement | DownloadAchievementImage;
    dashboard.WriteTitleEntry(&title);

    AddToGamercardTotals(dashboard, newlyUnlocked, gamerscoreAdded);
    game.modified = true;
}

size_t AddAchievement(DashboardGpd &dashboard, GameTitle &game, AchievementEntry entry,
        const std::vector<u8> &png)
{
    if (game.gpd == nullptr || game.title == nullptr)
        throw XboxInternals::Error("Profile: The game has no GPD loaded.\n");
    // CreateAchievement reads the first four bytes to check the PNG signature.
    if (!png.empty() && png.size() < 8)
        throw XboxInternals::Error("Profile: The achievement thumbnail is not a PNG image.\n");

    // The thumbnail gets the next free image ID after the existing achievements'.
    u32 maxImageId = 0;
    for (const AchievementEntry &existing : game.gpd->achievements)
        maxImageId = std::max(maxImageId, existing.imageID);
    entry.imageID = maxImageId + 1;
    entry.flags &= ~kUnlockBits;

    {
        GameGpdWriter writer(*game.gpd);
        std::vector<u8> thumbnail = png;
        game.gpd->CreateAchievement(&entry, thumbnail.empty() ? nullptr : thumbnail.data(),
                static_cast<u32>(thumbnail.size()));
    }
    game.modified = true;

    TitleEntry &title = *game.title;
    title.achievementCount++;
    title.totalGamerscore += entry.gamerscore;
    dashboard.WriteTitleEntry(&title);

    return game.gpd->achievements.size() - 1;
}

} // namespace ProfileEditing
