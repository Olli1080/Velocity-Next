// AchievementsPresenter with a recording view: what the achievements tab shows
// and when it asks, without any widgets.

#include "fakes.h"
#include "gpd_fixture.h"

#include "profile/AchievementsPresenter.h"

#include <gtest/gtest.h>

#include <chrono>
#include <map>

using namespace XboxInternals;

using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr FileTimePoint kNow = std::chrono::sys_seconds{ std::chrono::seconds{ 1700000000 } };

    class FakeAchievementsView : public IAchievementsView
    {
    public:
        void showAchievements(const QList<AchievementRow> &newRows) override
        {
            rows = newRows;
            listShown++;
        }
        void appendAchievement(const AchievementRow &row) override { rows.append(row); }
        void setAchievementState(int row, UnlockState state) override
        {
            ASSERT_GE(row, 0);
            ASSERT_LT(row, rows.size());
            rows[row].state = state;
        }
        void showGameSummary(const GameSummary &newSummary) override { summary = newSummary; }
        void requestGameBoxArt(const QString &url) override { boxArtUrls.append(url); }
        void showAchievementDetails(const AchievementDetails &newDetails) override
        {
            details = newDetails;
        }
        void showAchievementUnlockTime(const QDateTime &time, bool editable) override
        {
            unlockTime = time;
            timeEditable = editable;
        }
        void showGamerscore(u32 value) override { gamerscore = value; }

        QList<AchievementRow> rows;
        int listShown = 0;
        GameSummary summary;
        QStringList boxArtUrls;
        AchievementDetails details;
        QDateTime unlockTime;
        bool timeEditable = false;
        long long gamerscore = -1;
    };

    TestProfile TwoGames()
    {
        return TestProfile({
            { 0x41560817, L"First Game",
              { { 10, UnlockState::Locked }, { 20, UnlockState::UnlockedOffline } }, {} },
            { 0x4D530842, L"Second Game",
              { { 50, UnlockState::Locked } }, {} } });
    }

    struct Fixture
    {
        TestProfile profile = TwoGames();
        FakeAchievementsView view;
        FakePrompt prompt;
        AchievementsPresenter presenter{ profile.titles(), view, prompt, [] { return kNow; } };
    };
}

TEST(AchievementsPresenter, SelectingAGameShowsItsAchievementsAndTheFirstDetails)
{
    Fixture f;
    f.presenter.selectGame(0);

    ASSERT_EQ(f.view.rows.size(), 2);
    EXPECT_EQ(f.view.rows[0].name, "Achievement 1");
    EXPECT_EQ(f.view.rows[0].state, UnlockState::Locked);
    EXPECT_EQ(f.view.rows[1].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.rows[1].gamerscore, 20u);

    EXPECT_EQ(f.view.summary.name, "First Game");
    EXPECT_EQ(f.view.summary.titleId, "41560817");
    EXPECT_EQ(f.view.summary.achievementsUnlocked, 1u);
    EXPECT_EQ(f.view.summary.achievementCount, 2u);
    EXPECT_EQ(f.view.summary.gamerscoreUnlocked, 20u);
    EXPECT_EQ(f.view.summary.totalGamerscore, 30u);
    ASSERT_EQ(f.view.boxArtUrls.size(), 1);
    EXPECT_TRUE(f.view.boxArtUrls[0].contains("41560817", Qt::CaseInsensitive));

    EXPECT_EQ(f.presenter.currentAchievement(), 0);
    EXPECT_EQ(f.view.details.name, "Achievement 1");
    EXPECT_EQ(f.view.details.lockedDescription, "Locked");
    EXPECT_EQ(f.view.details.gamerscore, 10u);
    EXPECT_FALSE(f.view.timeEditable);
}

TEST(AchievementsPresenter, AnInvalidGameShowsNothing)
{
    Fixture f;
    f.presenter.selectGame(5);
    f.presenter.selectAchievement(0);
    f.presenter.changeState(UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.listShown, 0);
    EXPECT_TRUE(f.prompt.statuses.isEmpty());
}

TEST(AchievementsPresenter, ChangingTheStateUpdatesRowSummaryAndGamerscore)
{
    Fixture f;
    f.presenter.selectGame(0);
    f.presenter.changeState(UnlockState::UnlockedOffline);

    EXPECT_EQ(f.view.rows[0].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.summary.achievementsUnlocked, 2u);
    EXPECT_EQ(f.view.summary.gamerscoreUnlocked, 30u);
    EXPECT_EQ(f.view.gamerscore, 30);
    ASSERT_EQ(f.prompt.statuses.size(), 1);
    EXPECT_EQ(f.prompt.statuses[0], "Updated Achievement 1");
    EXPECT_TRUE(f.profile.game(0).modified);
}

TEST(AchievementsPresenter, LockingAlsoUpdatesTheSummary)
{
    Fixture f;
    f.presenter.selectGame(0);
    f.presenter.selectAchievement(1);
    f.presenter.changeState(UnlockState::Locked);

    EXPECT_EQ(f.view.rows[1].state, UnlockState::Locked);
    EXPECT_EQ(f.view.summary.achievementsUnlocked, 0u);
    EXPECT_EQ(f.view.summary.gamerscoreUnlocked, 0u);
    EXPECT_EQ(f.view.gamerscore, 0);
}

TEST(AchievementsPresenter, OnlineUnlockMakesTheTimeEditable)
{
    Fixture f;
    f.presenter.selectGame(0);
    f.presenter.changeState(UnlockState::UnlockedOnline);

    EXPECT_TRUE(f.view.timeEditable);
    EXPECT_EQ(f.view.unlockTime, QDateTime::fromSecsSinceEpoch(1700000000));

    f.presenter.changeUnlockTime(QDateTime::fromSecsSinceEpoch(1700000060).addMSecs(5));
    EXPECT_EQ(f.profile.game(0).gpd->achievements[0].unlockTime,
            kNow + std::chrono::seconds(60) + std::chrono::milliseconds(5));
}

TEST(AchievementsPresenter, ReselectingTheCurrentStateIsNotAnEdit)
{
    Fixture f;
    f.presenter.selectGame(0);
    f.presenter.changeState(UnlockState::Locked);
    f.presenter.changeUnlockTime(f.view.unlockTime);

    EXPECT_TRUE(f.prompt.statuses.isEmpty());
    EXPECT_FALSE(f.profile.game(0).modified);
}

TEST(AchievementsPresenter, UnlockAllAsksFirst)
{
    Fixture f;
    f.presenter.selectGame(0);

    f.prompt.answer = false;
    f.presenter.unlockAllInGame();
    ASSERT_EQ(f.prompt.questions.size(), 1);
    EXPECT_TRUE(f.prompt.questions[0].contains("First Game"));
    EXPECT_EQ(f.view.rows[0].state, UnlockState::Locked);
    EXPECT_FALSE(f.profile.game(0).modified);

    f.prompt.answer = true;
    f.presenter.unlockAllInGame();
    EXPECT_EQ(f.view.rows[0].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.rows[1].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.details.state, UnlockState::UnlockedOffline) << "the open details follow";
    EXPECT_EQ(f.view.summary.achievementsUnlocked, 2u);
    EXPECT_EQ(f.view.gamerscore, 30);
}

TEST(AchievementsPresenter, UnlockAllGamesReportsProgressAndTheRealTotal)
{
    Fixture f;
    QList<int> progress;
    f.presenter.unlockAllGames([&](int done) { progress.append(done); });

    EXPECT_EQ(progress, (QList<int>{ 1, 2 }));
    EXPECT_EQ(f.view.gamerscore, 80);
    EXPECT_EQ(f.profile.dashboard().achievementsUnlocked.int32, 3u);
    EXPECT_EQ(f.presenter.currentGame(), 0) << "back on the first game";
    EXPECT_TRUE(f.prompt.questions.isEmpty());
}

TEST(AchievementsPresenter, NewAchievementsAreAppended)
{
    Fixture f;
    f.presenter.selectGame(1);

    AchievementEntry entry{};
    entry.structSize = 0x1C;
    entry.gamerscore = 15;
    entry.name = L"Fresh";
    f.presenter.addAchievement(entry, QByteArray());

    ASSERT_EQ(f.view.rows.size(), 2);
    EXPECT_EQ(f.view.rows[1].name, "Fresh");
    EXPECT_EQ(f.view.rows[1].state, UnlockState::Locked);
    EXPECT_EQ(f.view.summary.achievementCount, 2u);
    EXPECT_EQ(f.view.summary.totalGamerscore, 65u);
    EXPECT_TRUE(f.prompt.errors.isEmpty());
}

TEST(AchievementsPresenter, ErrorsGoToThePromptAndLeaveTheViewAlone)
{
    Fixture f;
    f.presenter.selectGame(0);
    std::filesystem::remove(f.profile.gamePath(0));

    f.presenter.changeState(UnlockState::UnlockedOffline);
    ASSERT_EQ(f.prompt.errors.size(), 1);
    EXPECT_TRUE(f.prompt.errors[0].contains("updating the achievement"));
    EXPECT_EQ(f.view.rows[0].state, UnlockState::Locked);
    EXPECT_EQ(f.view.summary.achievementsUnlocked, 1u);

    AchievementEntry entry{};
    entry.structSize = 0x1C;
    entry.name = L"Never";
    f.presenter.addAchievement(entry, QByteArray("bad"));
    EXPECT_EQ(f.prompt.errors.size(), 2);
    EXPECT_EQ(f.view.rows.size(), 2) << "no row for an achievement that was not created";
}
