// AvatarAwardsPresenter with a recording view.

#include "fakes.h"
#include "gpd_fixture.h"

#include "profile/AvatarAwardsPresenter.h"

#include <gtest/gtest.h>

#include <chrono>

using namespace XboxInternals;

using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr FileTimePoint kNow = std::chrono::sys_seconds{ std::chrono::seconds{ 1700000000 } };
    constexpr u32 kTitleId = 0x4D5307E6;

    struct ImageRequest
    {
        QString url;
        u32 titleId;
        u32 imageId;
    };

    class FakeAwardsView : public IAvatarAwardsView
    {
    public:
        void showAwards(const QList<AwardRow> &newRows) override { rows = newRows; }
        void setAwardState(int row, UnlockState state) override
        {
            ASSERT_GE(row, 0);
            ASSERT_LT(row, rows.size());
            rows[row].state = state;
        }
        void showAwardGameSummary(const AwardGameSummary &newSummary) override { summary = newSummary; }
        void requestAwardGameBoxArt(const QString &url) override { boxArtUrls.append(url); }
        void showAwardDetails(const AwardDetails &newDetails) override { details = newDetails; }
        void showAwardUnlockTime(const QDateTime &time, bool editable) override
        {
            unlockTime = time;
            timeEditable = editable;
        }
        void requestAwardImage(const QString &url, u32 titleId, u32 imageId) override
        {
            images.append({ url, titleId, imageId });
        }

        QList<AwardRow> rows;
        AwardGameSummary summary;
        QStringList boxArtUrls;
        AwardDetails details;
        QDateTime unlockTime;
        bool timeEditable = false;
        QList<ImageRequest> images;
    };

    struct Fixture
    {
        TestProfile profile{ { { kTitleId, L"Award Game",
            { { 10, UnlockState::Locked } },
            { { AssetGender::Male, UnlockState::Locked }, { AssetGender::Female, UnlockState::UnlockedOffline } } } } };
        FakeAwardsView view;
        FakePrompt prompt;
        AvatarAwardsPresenter presenter{ profile.titles(), view, prompt, [] { return kNow; } };
    };
}

TEST(AvatarAwardsPresenter, SelectingAGameShowsItsAwards)
{
    Fixture f;
    f.presenter.selectGame(0);

    ASSERT_EQ(f.view.rows.size(), 2);
    EXPECT_EQ(f.view.rows[0].name, "Award 1");
    EXPECT_EQ(f.view.rows[0].gender, "Male");
    EXPECT_EQ(f.view.rows[1].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.summary.name, "Award Game");
    EXPECT_EQ(f.view.summary.awardsEarned, 1u);
    EXPECT_EQ(f.view.summary.awardCount, 2u);

    EXPECT_EQ(f.view.details.name, "Award 1");
    EXPECT_FALSE(f.view.details.secret);
    ASSERT_EQ(f.view.images.size(), 1);
    EXPECT_EQ(f.view.images[0].titleId, kTitleId);
    EXPECT_EQ(f.view.images[0].imageId, 0x101u);
}

TEST(AvatarAwardsPresenter, ChangingTheStateUpdatesRowAndSummary)
{
    Fixture f;
    f.presenter.selectGame(0);
    f.presenter.changeState(UnlockState::UnlockedOnline);

    EXPECT_EQ(f.view.rows[0].state, UnlockState::UnlockedOnline);
    EXPECT_EQ(f.view.summary.awardsEarned, 2u);
    EXPECT_TRUE(f.view.timeEditable);
    EXPECT_EQ(f.view.unlockTime, QDateTime::fromSecsSinceEpoch(1700000000));
    EXPECT_EQ(f.prompt.statuses.size(), 1);

    f.presenter.changeState(UnlockState::Locked);
    EXPECT_EQ(f.view.rows[0].state, UnlockState::Locked);
    EXPECT_EQ(f.view.summary.awardsEarned, 1u) << "the summary follows a lock too";
    EXPECT_FALSE(f.view.timeEditable);
}

TEST(AvatarAwardsPresenter, UnlockAllAsksFirst)
{
    Fixture f;
    f.presenter.selectGame(0);

    f.prompt.answer = false;
    f.presenter.unlockAllInGame();
    EXPECT_EQ(f.view.rows[0].state, UnlockState::Locked);

    f.prompt.answer = true;
    f.presenter.unlockAllInGame();
    EXPECT_EQ(f.view.rows[0].state, UnlockState::UnlockedOffline);
    EXPECT_EQ(f.view.summary.awardsEarned, 2u);
    EXPECT_EQ(f.prompt.questions.size(), 2);
}

TEST(AvatarAwardsPresenter, DownloadedImagesGoIntoTheGameGpd)
{
    Fixture f;
    const QByteArray png(reinterpret_cast<const char *>(FakePng(24).data()), 24);

    f.presenter.awardImageLoaded(0x12345678, 0x101, png);
    EXPECT_FALSE(f.profile.game(0).modified) << "no game with that title ID";

    f.presenter.awardImageLoaded(kTitleId, 0x101, png);
    EXPECT_TRUE(f.profile.game(0).modified);
    EXPECT_TRUE(f.prompt.errors.isEmpty());

    f.profile.reopen();
    bool found = false;
    for (const ImageEntry &image : f.profile.game(0).gpd->images)
        found = found || image.entry.id == 0x101;
    EXPECT_TRUE(found);
}
