// The avatar award model (Velocity/core/profile/AvatarAwards.h) on real GPD
// files.

#include "gpd_fixture.h"

#include "profile/AvatarAwards.h"

#include <gtest/gtest.h>

#include <chrono>

using namespace XboxInternals;

using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr u32 kTitleId = 0x4D5307E6;
    constexpr FileTimePoint kNow = std::chrono::sys_seconds{ std::chrono::seconds{ 1700000000 } };

    // One game with one achievement and three awards: a locked male award, a
    // locked female award and an offline award for both.
    TestProfile AwardProfile()
    {
        return TestProfile({ { kTitleId, L"Award Game",
            { { 10, UnlockState::Locked } },
            { { AssetGender::Male, UnlockState::Locked },
              { AssetGender::Female, UnlockState::Locked },
              { AssetGender::Both, UnlockState::UnlockedOffline } } } });
    }
}

TEST(AvatarAwards, UnlockCountsByGender)
{
    TestProfile profile = AwardProfile();
    SetAvatarAwardState(profile.dashboard(), profile.awardGame(0), 0, UnlockState::UnlockedOffline, kNow);
    SetAvatarAwardState(profile.dashboard(), profile.awardGame(0), 1, UnlockState::UnlockedOffline, kNow);
    EXPECT_TRUE(profile.awardGame(0).modified);

    profile.reopen();
    const TitleEntry &title = *profile.awardGame(0).title;
    EXPECT_EQ(title.avatarAwardsEarned, 3);
    EXPECT_EQ(title.maleAvatarAwardsEarned, 1);
    EXPECT_EQ(title.femaleAvatarAwardsEarned, 1);
    EXPECT_TRUE(XboxInternals::HasFlag(title.flags, TitleEntryFlags::SyncAvatarAward));
    EXPECT_EQ(StateFromFlags(profile.awardGame(0).gpd->avatarAwards[0].flags), UnlockState::UnlockedOffline);
}

TEST(AvatarAwards, UnlockOnlineSetsTheTimes)
{
    TestProfile profile = AwardProfile();
    SetAvatarAwardState(profile.dashboard(), profile.awardGame(0), 0, UnlockState::UnlockedOnline, kNow);

    profile.reopen();
    const AvatarAwardData &award = profile.awardGame(0).gpd->avatarAwards[0];
    EXPECT_EQ(StateFromFlags(award.flags), UnlockState::UnlockedOnline);
    EXPECT_EQ(award.unlockTime, kNow);
    EXPECT_EQ(profile.awardGame(0).title->lastPlayed, kNow);
}

TEST(AvatarAwards, LockAndSwitchingOnlineOffline)
{
    TestProfile profile = AwardProfile();
    AwardTitle &game = profile.awardGame(0);

    SetAvatarAwardState(profile.dashboard(), game, 2, UnlockState::UnlockedOnline, kNow);
    EXPECT_EQ(game.title->avatarAwardsEarned, 1) << "offline to online is not a new award";

    SetAvatarAwardState(profile.dashboard(), game, 2, UnlockState::Locked, kNow);
    profile.reopen();
    EXPECT_EQ(profile.awardGame(0).title->avatarAwardsEarned, 0);
    EXPECT_EQ(StateFromFlags(profile.awardGame(0).gpd->avatarAwards[2].flags), UnlockState::Locked);
}

TEST(AvatarAwards, UnlockAllSetsTheTotals)
{
    TestProfile profile = AwardProfile();
    UnlockAllAvatarAwards(profile.dashboard(), profile.awardGame(0));

    profile.reopen();
    const TitleEntry &title = *profile.awardGame(0).title;
    EXPECT_EQ(title.avatarAwardsEarned, 3);
    EXPECT_EQ(title.maleAvatarAwardsEarned, 1);
    EXPECT_EQ(title.femaleAvatarAwardsEarned, 1);
    for (const AvatarAwardData &award : profile.awardGame(0).gpd->avatarAwards)
        EXPECT_NE(StateFromFlags(award.flags), UnlockState::Locked);
}

TEST(AvatarAwards, UnlockTimeIsWrittenOnlyWhenItChanges)
{
    TestProfile profile = AwardProfile();
    const FileTimePoint time = FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1650000000 } }) + std::chrono::milliseconds(500);
    EXPECT_TRUE(SetAvatarAwardUnlockTime(profile.awardGame(0), 0, time));
    EXPECT_FALSE(SetAvatarAwardUnlockTime(profile.awardGame(0), 0, time));

    profile.reopen();
    EXPECT_EQ(profile.awardGame(0).gpd->avatarAwards[0].unlockTime, time);
}

TEST(AvatarAwards, AwardImagesAreAddedOnce)
{
    TestProfile profile = AwardProfile();
    EXPECT_TRUE(AddAwardImage(profile.game(0), 0x101, FakePng(32)));
    EXPECT_TRUE(profile.game(0).modified);
    EXPECT_FALSE(AddAwardImage(profile.game(0), 0x101, FakePng(32)));
    EXPECT_FALSE(AddAwardImage(profile.game(0), 0x102, {})) << "nothing to add";

    profile.reopen();
    int found = 0;
    for (const ImageEntry &image : profile.game(0).gpd->images)
        if (image.entry.id == 0x101)
        {
            found++;
            EXPECT_EQ(image.image, FakePng(32));
        }
    EXPECT_EQ(found, 1);
}
