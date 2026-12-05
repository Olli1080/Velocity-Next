// The sync list of a GPD: every changed entry is queued for the next sync
// exactly once, and the list on disk matches the one in memory.

#include "gpd_fixture.h"

#include <XboxInternals/Gpd/GameGpd.h>

#include <gtest/gtest.h>

#include <algorithm>

using namespace XboxInternals;

using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    size_t SyncCount(const XdbfEntryGroup &group, u64 entryId)
    {
        const auto isEntry = [entryId](const SyncEntry &sync) { return sync.entryID == entryId; };
        return static_cast<size_t>(std::count_if(group.syncs.synced.begin(), group.syncs.synced.end(), isEntry) +
                std::count_if(group.syncs.toSync.begin(), group.syncs.toSync.end(), isEntry));
    }

    u32 ExpectedListLength(const XdbfEntryGroup &group)
    {
        return static_cast<u32>((group.syncs.synced.size() + group.syncs.toSync.size()) * 0x10);
    }
}

// Writing an entry that was the last one queued queued it a second time, and
// the longer list was written over the old one's place without moving it, so
// its last 16 bytes landed on whatever followed it in the file.
TEST(GpdSync, AnEntryIsQueuedOnce)
{
    TestProfile profile({ GameSpec{ 0x4D5307E6, L"A Game", { AchievementSpec{}, AchievementSpec{} }, {} } });
    {
        GameGpd &gpd = *profile.game(0).gpd;
        const XdbfEntryGroup &group = gpd.xdbf->achievements;
        for (const AchievementEntry &achievement : gpd.achievements)
            EXPECT_EQ(SyncCount(group, achievement.entry.id), 1u);

        const u64 first = gpd.achievements.at(0).entry.id;
        {
            GameGpdWriter writer(gpd);
            gpd.WriteAchievementEntry(&gpd.achievements.at(0));
            gpd.WriteAchievementEntry(&gpd.achievements.at(0));
        }
        EXPECT_EQ(SyncCount(group, first), 1u);
        EXPECT_EQ(group.syncs.toSync.back().entryID, first);
        EXPECT_EQ(group.syncs.entry.length, ExpectedListLength(group));
    }

    profile.reopen();
    GameGpd &gpd = *profile.game(0).gpd;
    const XdbfEntryGroup &group = gpd.xdbf->achievements;
    for (const AchievementEntry &achievement : gpd.achievements)
        EXPECT_EQ(SyncCount(group, achievement.entry.id), 1u);
    EXPECT_EQ(group.syncs.toSync.back().entryID, gpd.achievements.at(0).entry.id);
    EXPECT_EQ(group.syncs.entry.length, ExpectedListLength(group));
}

// Deleting an entry removes its sync, also from the file.
TEST(GpdSync, DeletingAnEntryDropsItsSync)
{
    TestProfile profile({ GameSpec{ 0x4D5307E6, L"A Game", { AchievementSpec{}, AchievementSpec{} }, {} } });
    u64 deleted = 0;
    {
        GameGpd &gpd = *profile.game(0).gpd;
        AchievementEntry achievement = gpd.achievements.at(0);
        deleted = achievement.entry.id;
        GameGpdWriter writer(gpd);
        gpd.DeleteAchievement(&achievement);
        EXPECT_EQ(SyncCount(gpd.xdbf->achievements, deleted), 0u);
    }

    profile.reopen();
    const XdbfEntryGroup &group = profile.game(0).gpd->xdbf->achievements;
    EXPECT_EQ(SyncCount(group, deleted), 0u);
    EXPECT_EQ(group.syncs.entry.length, ExpectedListLength(group));
}
