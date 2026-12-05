// The achievement model (Velocity/core/profile/Achievements.h) on real GPD
// files: every test changes the profile, reopens it and checks what was written.

#include "gpd_fixture.h"

#include "profile/Achievements.h"

#include <XboxInternals/Error.h>

#include <gtest/gtest.h>

#include <chrono>

using namespace XboxInternals;

using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr u32 kTitleId = 0x41560817;
    constexpr FileTimePoint kNow = std::chrono::sys_seconds{ std::chrono::seconds{ 1700000000 } };

    // One game: a locked 10G, an offline 20G and an online 30G achievement.
    TestProfile MixedProfile()
    {
        return TestProfile({ { kTitleId, L"Test Game",
            { { 10, UnlockState::Locked },
              { 20, UnlockState::UnlockedOffline },
              { 30, UnlockState::UnlockedOnline, FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1600000000 } }) } },
            {} } });
    }

    struct Totals
    {
        u32 titleUnlocked, titleOnline, titleGamerscore;
        long long gameAchievements, gameGamerscore;
        u32 profileAchievements, profileGamerscore;
    };

    Totals Read(TestProfile &profile)
    {
        const GameTitle &game = profile.game(0);
        return { game.title->achievementsUnlocked, game.title->achievementsUnlockedOnline,
                 game.title->gamerscoreUnlocked,
                 TestProfile::Setting(*game.gpd, SettingIDs::GamercardTitleAchievementsEarned),
                 TestProfile::Setting(*game.gpd, SettingIDs::GamercardTitleCredEarned),
                 profile.dashboard().achievementsUnlocked.int32,
                 profile.dashboard().gamerscoreUnlocked.int32 };
    }
}

TEST(Achievements, FixtureStartsConsistent)
{
    TestProfile profile = MixedProfile();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleUnlocked, 2u);
    EXPECT_EQ(totals.titleOnline, 1u);
    EXPECT_EQ(totals.titleGamerscore, 50u);
    EXPECT_EQ(totals.gameAchievements, 2);
    EXPECT_EQ(totals.gameGamerscore, 50);
    EXPECT_EQ(totals.profileAchievements, 2u);
    EXPECT_EQ(totals.profileGamerscore, 50u);
    EXPECT_FALSE(profile.game(0).modified);
}

TEST(Achievements, UnlockOfflineUpdatesEveryCounter)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 0, UnlockState::UnlockedOffline, kNow);
    EXPECT_TRUE(profile.game(0).modified);

    profile.reopen();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleUnlocked, 3u);
    EXPECT_EQ(totals.titleOnline, 1u);
    EXPECT_EQ(totals.titleGamerscore, 60u);
    EXPECT_EQ(totals.gameAchievements, 3);
    EXPECT_EQ(totals.gameGamerscore, 60);
    EXPECT_EQ(totals.profileAchievements, 3u);
    EXPECT_EQ(totals.profileGamerscore, 60u);
    EXPECT_EQ(StateFromFlags(profile.game(0).gpd->achievements[0].flags), UnlockState::UnlockedOffline);
    EXPECT_TRUE(XboxInternals::HasFlag(profile.game(0).title->flags, TitleEntryFlags::SyncAchievement));
}

TEST(Achievements, UnlockOnlineSetsTheTimes)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 0, UnlockState::UnlockedOnline, kNow);

    profile.reopen();
    const AchievementEntry &achievement = profile.game(0).gpd->achievements[0];
    EXPECT_EQ(StateFromFlags(achievement.flags), UnlockState::UnlockedOnline);
    EXPECT_EQ(achievement.unlockTime, kNow);
    EXPECT_EQ(profile.game(0).title->lastPlayed, kNow);
    EXPECT_EQ(Read(profile).titleOnline, 2u);
}

TEST(Achievements, OnlineToOfflineDropsTheOnlineCount)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 2, UnlockState::UnlockedOffline, kNow);

    profile.reopen();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleOnline, 0u);
    EXPECT_EQ(totals.titleUnlocked, 2u) << "still unlocked";
    EXPECT_EQ(totals.profileGamerscore, 50u);
    EXPECT_EQ(StateFromFlags(profile.game(0).gpd->achievements[2].flags), UnlockState::UnlockedOffline);
}

TEST(Achievements, OfflineToOnlineAddsToTheOnlineCount)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 1, UnlockState::UnlockedOnline, kNow);

    profile.reopen();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleOnline, 2u);
    EXPECT_EQ(totals.titleUnlocked, 2u);
    EXPECT_EQ(totals.profileAchievements, 2u);
}

TEST(Achievements, LockReversesTheCounters)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 2, UnlockState::Locked, kNow);

    profile.reopen();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleUnlocked, 1u);
    EXPECT_EQ(totals.titleOnline, 0u);
    EXPECT_EQ(totals.titleGamerscore, 20u);
    EXPECT_EQ(totals.gameAchievements, 1);
    EXPECT_EQ(totals.gameGamerscore, 20);
    EXPECT_EQ(totals.profileAchievements, 1u);
    EXPECT_EQ(totals.profileGamerscore, 20u);
    EXPECT_EQ(StateFromFlags(profile.game(0).gpd->achievements[2].flags), UnlockState::Locked);
}

TEST(Achievements, LockClampsBrokenCountersAtZero)
{
    TestProfile profile = MixedProfile();
    GameTitle &game = profile.game(0);
    game.title->achievementsUnlocked = 0;
    game.title->gamerscoreUnlocked = 5;
    game.title->achievementsUnlockedOnline = 0;

    SetAchievementState(profile.dashboard(), game, 2, UnlockState::Locked, kNow);
    EXPECT_EQ(game.title->achievementsUnlocked, 0u);
    EXPECT_EQ(game.title->gamerscoreUnlocked, 0u);
    EXPECT_EQ(game.title->achievementsUnlockedOnline, 0u);
}

TEST(Achievements, SettingTheCurrentStateChangesNothing)
{
    TestProfile profile = MixedProfile();
    SetAchievementState(profile.dashboard(), profile.game(0), 1, UnlockState::UnlockedOffline, kNow);
    EXPECT_FALSE(profile.game(0).modified);
}

TEST(Achievements, OutOfRangeThrowsWithoutChanges)
{
    TestProfile profile = MixedProfile();
    EXPECT_THROW(SetAchievementState(profile.dashboard(), profile.game(0), 3,
            UnlockState::UnlockedOffline, kNow), XboxInternals::Error);
    EXPECT_FALSE(profile.game(0).modified);
}

TEST(Achievements, AFailedWriteLeavesTheCountersAlone)
{
    TestProfile profile = MixedProfile();
    std::filesystem::remove(profile.gamePath(0));

    EXPECT_ANY_THROW(SetAchievementState(profile.dashboard(), profile.game(0), 0,
            UnlockState::UnlockedOffline, kNow));
    EXPECT_EQ(profile.game(0).title->achievementsUnlocked, 2u);
    EXPECT_EQ(profile.dashboard().achievementsUnlocked.int32, 2u);
    EXPECT_FALSE(profile.game(0).modified);
}

TEST(Achievements, UnlockTimeIsWrittenOnlyWhenItChanges)
{
    TestProfile profile = MixedProfile();
    EXPECT_FALSE(SetAchievementUnlockTime(profile.game(0), 2, FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1600000000 } })));
    EXPECT_FALSE(profile.game(0).modified);

    const FileTimePoint time = FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1650000000 } }) + std::chrono::milliseconds(250);
    EXPECT_TRUE(SetAchievementUnlockTime(profile.game(0), 2, time));
    profile.reopen();
    EXPECT_EQ(profile.game(0).gpd->achievements[2].unlockTime, time);
}

TEST(Achievements, UnlockAllAddsToTheGamercardTotals)
{
    TestProfile profile = MixedProfile();
    UnlockAllAchievements(profile.dashboard(), profile.game(0));
    EXPECT_TRUE(profile.game(0).modified);

    profile.reopen();
    const Totals totals = Read(profile);
    EXPECT_EQ(totals.titleUnlocked, 3u);
    EXPECT_EQ(totals.titleGamerscore, 60u);
    EXPECT_EQ(totals.gameAchievements, 3);
    EXPECT_EQ(totals.gameGamerscore, 60);
    EXPECT_EQ(totals.profileAchievements, 3u) << "the achievement count, not just the gamerscore";
    EXPECT_EQ(totals.profileGamerscore, 60u);

    const std::vector<AchievementEntry> &achievements = profile.game(0).gpd->achievements;
    EXPECT_EQ(StateFromFlags(achievements[0].flags), UnlockState::UnlockedOffline);
    EXPECT_EQ(StateFromFlags(achievements[2].flags), UnlockState::UnlockedOnline) << "online stays online";
}

TEST(Achievements, AddAchievementWritesItAndTheTotals)
{
    TestProfile profile = MixedProfile();
    AchievementEntry entry{};
    entry.structSize = 0x1C;
    entry.gamerscore = 25;
    entry.flags = AchievementFlags::Other;
    entry.name = L"New";
    entry.lockedDescription = L"Do something";
    entry.unlockedDescription = L"Did something";

    const size_t index = AddAchievement(profile.dashboard(), profile.game(0), entry, FakePng());
    EXPECT_EQ(index, 3u);
    EXPECT_TRUE(profile.game(0).modified);

    profile.reopen();
    const GameTitle &game = profile.game(0);
    ASSERT_EQ(game.gpd->achievements.size(), 4u);
    const AchievementEntry &added = game.gpd->achievements[3];
    EXPECT_EQ(added.name, L"New");
    EXPECT_EQ(added.gamerscore, 25u);
    EXPECT_EQ(StateFromFlags(added.flags), UnlockState::Locked);
    EXPECT_EQ(added.imageID, 4u) << "the next image ID after the existing ones";
    EXPECT_EQ(game.title->achievementCount, 4u);
    EXPECT_EQ(game.title->totalGamerscore, 85u);

    ImageEntry thumbnail;
    AchievementEntry copy = added;
    EXPECT_TRUE(game.gpd->GetAchievementThumbnail(&copy, &thumbnail));
    EXPECT_EQ(thumbnail.image, FakePng());
}

TEST(Achievements, AddAchievementWithoutImage)
{
    TestProfile profile = MixedProfile();
    AchievementEntry entry{};
    entry.structSize = 0x1C;
    entry.gamerscore = 5;
    entry.name = L"Plain";

    AddAchievement(profile.dashboard(), profile.game(0), entry, {});
    profile.reopen();
    EXPECT_EQ(profile.game(0).gpd->achievements.size(), 4u);
    EXPECT_EQ(profile.game(0).title->achievementCount, 4u);
}

TEST(Achievements, AFailedAddLeavesTheTotalsAlone)
{
    TestProfile profile = MixedProfile();
    AchievementEntry entry{};
    entry.structSize = 0x1C;
    entry.gamerscore = 5;
    entry.name = L"Broken";

    EXPECT_THROW(AddAchievement(profile.dashboard(), profile.game(0), entry, { 1, 2, 3 }),
            XboxInternals::Error);
    EXPECT_EQ(profile.game(0).title->achievementCount, 3u);
    EXPECT_EQ(profile.game(0).title->totalGamerscore, 60u);
}
