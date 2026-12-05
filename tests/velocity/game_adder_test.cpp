#include "fakes.h"
#include "profile_package.h"

#include "games/GameAdderPresenter.h"
#include "games/GameAdderSession.h"
#include "games/GameCatalog.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <fstream>

using namespace XboxInternals;

namespace fs = std::filesystem;
using namespace GameAdding;
using namespace VelocityTest;

namespace
{
    constexpr u32 kHad = 0x41560001;        // in the profile, no awards
    constexpr u32 kHadAwards = 0x41560002;  // in the profile, with awards
    constexpr u32 kNew = 0x41560010;
    constexpr u32 kNewAwards = 0x41560011;

    ProfileSpec ProfileWithGames(bool awards = true)
    {
        ProfileSpec spec;
        spec.games = {{kHad, L"Had", {{10}}, {}}};
        if (awards)
            spec.games.push_back({kHadAwards, L"Had Awards", {{5}}, {{AssetGender::Male}}});
        return spec;
    }

    TitleEntry NewTitle(u32 titleId, const std::wstring &name, u8 awards = 0)
    {
        TitleEntry title{};
        title.titleID = titleId;
        title.gameName = name;
        title.achievementCount = 3;
        title.totalGamerscore = 50;
        title.avatarAwardCount = awards;
        title.lastPlayed = FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1700000000 } });
        return title;
    }

    bool IsEmptyDirectory(const fs::path &path)
    {
        return fs::is_directory(path) && fs::directory_iterator(path) == fs::directory_iterator();
    }

    // Downloaded GPDs, as GpdDownloader leaves them in its directory.
    class Downloads
    {
    public:
        explicit Downloads(const TestProfilePackage &profile) :
            directory(profile.tempRoot().parent_path() / "downloads")
        {
            fs::create_directories(directory);
        }

        DownloadedGame game(const TitleEntry &title, bool awards = false)
        {
            DownloadedGame game{title, gameGpd(title), awards ? awardGpd() : std::string()};
            return game;
        }

        std::string gameGpd(const TitleEntry &title)
        {
            const fs::path path = directory / ("game" + std::to_string(next++) + ".gpd");
            WriteTitleGpd(path, title.gameName);
            return Utils::PathToUtf8(path);
        }

        std::string awardGpd()
        {
            const fs::path path = directory / ("award" + std::to_string(next++) + ".gpd");
            WriteEmptyGpd(path);
            return Utils::PathToUtf8(path);
        }

        bool empty() const { return IsEmptyDirectory(directory); }
        fs::path path() const { return directory; }

    private:
        fs::path directory;
        int next = 0;
    };

    const TitleEntry *Played(const std::vector<TitleEntry> &played, u32 titleId)
    {
        for (const TitleEntry &title : played)
            if (title.titleID == titleId)
                return &title;
        return nullptr;
    }

    std::wstring GpdTitle(GpdBase &gpd)
    {
        for (const StringEntry &entry : gpd.strings)
            if (entry.entry.id == 0x8000)
                return entry.ws;
        return {};
    }

    QByteArray Listing()
    {
        return R"({"games": [
            {"nm": " Zeta ", "tid": "41560010", "achc": 12, "ttlgs": 200, "ttlac": 0},
            {"nm": "alpha", "tid": "0x41560011", "achc": 3, "ttlgs": 50, "ttlac": 300, "ttlmac": 2, "ttlfac": 1},
            {"nm": "Had", "tid": "41560001"},
            {"nm": "Zeta again", "tid": "41560010"},
            {"nm": "No ID", "tid": "game"},
            {"nm": "Beta", "tid": "41560012", "achc": -4}
        ]})";
    }
}

// ---------------------------------------------------------------- catalog

TEST(GameCatalog, ListsTheGamesAProfileLacks)
{
    const std::vector<TitleEntry> played = {NewTitle(kHad, L"Had")};
    const auto games = ParseGameListing(Listing(), played, FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1234 } }));
    ASSERT_TRUE(games);
    ASSERT_EQ(games->size(), 3u);

    const TitleEntry &zeta = (*games)[0];
    EXPECT_EQ(zeta.titleID, kNew);
    EXPECT_EQ(zeta.gameName, L"Zeta");
    EXPECT_EQ(zeta.achievementCount, 12u);
    EXPECT_EQ(zeta.totalGamerscore, 200u);
    EXPECT_EQ(zeta.lastPlayed, FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1234 } }));
    EXPECT_EQ(zeta.achievementsUnlocked, 0u);

    // counts are clamped to their fields
    const TitleEntry &alpha = (*games)[1];
    EXPECT_EQ(alpha.titleID, kNewAwards);
    EXPECT_EQ(alpha.avatarAwardCount, 255);
    EXPECT_EQ(alpha.maleAvatarAwardCount, 2);
    EXPECT_EQ(alpha.femaleAvatarAwardCount, 1);
    EXPECT_EQ((*games)[2].achievementCount, 0u);
}

TEST(GameCatalog, RejectsListingsItCantRead)
{
    EXPECT_FALSE(ParseGameListing("not json", {}, FileTimePoint{}));
    EXPECT_FALSE(ParseGameListing("[1, 2]", {}, FileTimePoint{}));
    EXPECT_FALSE(ParseGameListing(R"({"items": []})", {}, FileTimePoint{}));
    EXPECT_TRUE(ParseGameListing(R"({"games": []})", {}, FileTimePoint{}));
}

TEST(GameCatalog, NamesTitles)
{
    EXPECT_EQ(GpdName(0x4D5307E6), "4D5307E6.gpd");
    EXPECT_EQ(TileUrl(0x4D5307E6), "http://image.xboxlive.com/global/t.4d5307e6/icon/0/8000");
    EXPECT_TRUE(IsTile("\x89PNG"));
    EXPECT_FALSE(IsTile(""));
    EXPECT_FALSE(IsTile("<html>File not found.</html>"));
    EXPECT_TRUE(MatchesSearch(L"Halo 3", "halo"));
    EXPECT_FALSE(MatchesSearch(L"Halo 3", "Gears"));
}

// ---------------------------------------------------------------- session

TEST(GameAdderSession, AddsGamesToTheProfile)
{
    TestProfilePackage profile(ProfileWithGames());
    Downloads downloads(profile);
    {
        GameAdderSession session(profile.package(), profile.tempRoot());
        EXPECT_TRUE(session.hasGame(kHad));
        EXPECT_FALSE(session.hasGame(kNew));
        EXPECT_NE(Played(session.played(), kHadAwards), nullptr);

        EXPECT_TRUE(session.openPec());
        EXPECT_EQ(session.add(downloads.game(NewTitle(kNew, L"New"))), "");
        EXPECT_EQ(session.add(downloads.game(NewTitle(kNewAwards, L"New Awards", 2), true)), "");
        EXPECT_EQ(session.added(), 2);

        // the downloads are used up
        EXPECT_TRUE(downloads.empty());

        const FinishReport report = session.finish("");
        EXPECT_TRUE(report.problems.empty());
        EXPECT_FALSE(report.resigned);
    }
    EXPECT_TRUE(IsEmptyDirectory(profile.tempRoot()));

    EXPECT_EQ(GpdTitle(*profile.gameGpd(kNew)), L"New");
    EXPECT_EQ(GpdTitle(*profile.gameGpd(kNewAwards)), L"New Awards");
    EXPECT_NE(profile.awardGpd(kNewAwards), nullptr);
    EXPECT_NE(profile.awardGpd(kHadAwards), nullptr);     // still there

    std::unique_ptr<DashboardGpd> dashboard = profile.dashboard();
    ASSERT_NE(Played(dashboard->gamesPlayed, kNew), nullptr);
    EXPECT_EQ(Played(dashboard->gamesPlayed, kNew)->gameName, L"New");
    EXPECT_EQ(Played(dashboard->gamesPlayed, kNewAwards)->avatarAwardCount, 2);
    EXPECT_NE(Played(dashboard->gamesPlayed, kHad), nullptr);
    // the setting is created for the first added title
    EXPECT_EQ(TestProfile::Setting(*dashboard, SettingIDs::GamercardTitlesPlayed), 2);
}

TEST(GameAdderSession, ReplacesAGameTheProfileHas)
{
    TestProfilePackage profile(ProfileWithGames(false));
    Downloads downloads(profile);
    {
        GameAdderSession session(profile.package(), profile.tempRoot());
        EXPECT_EQ(session.add(downloads.game(NewTitle(kHad, L"Had Again"))), "");
        session.finish("");
    }

    EXPECT_EQ(GpdTitle(*profile.gameGpd(kHad)), L"Had Again");
    std::unique_ptr<DashboardGpd> dashboard = profile.dashboard();
    const auto entries = std::count_if(dashboard->gamesPlayed.begin(), dashboard->gamesPlayed.end(),
            [](const TitleEntry &title) { return title.titleID == kHad; });
    EXPECT_EQ(entries, 1);
    EXPECT_EQ(Played(dashboard->gamesPlayed, kHad)->gameName, L"Had Again");
    // no new title
    EXPECT_EQ(TestProfile::Setting(*dashboard, SettingIDs::GamercardTitlesPlayed), 0);
}

TEST(GameAdderSession, CreatesAPecForTheFirstAwards)
{
    TestProfilePackage profile(ProfileWithGames(false));
    ASSERT_FALSE(profile.contains("PEC"));
    Downloads downloads(profile);
    {
        GameAdderSession session(profile.package(), profile.tempRoot());

        // without a PEC an award can't be added; the game isn't either
        const std::string error = session.add(downloads.game(NewTitle(kNewAwards, L"Awards", 1), true));
        EXPECT_NE(error.find("PEC"), std::string::npos);
        EXPECT_EQ(session.added(), 0);

        EXPECT_TRUE(session.openPec());
        EXPECT_EQ(session.add(downloads.game(NewTitle(kNewAwards, L"Awards", 1), true)), "");
        EXPECT_TRUE(session.finish("").problems.empty());
    }
    EXPECT_NE(profile.awardGpd(kNewAwards), nullptr);
}

TEST(GameAdderSession, UndoesAFailedGameInThePec)
{
    TestProfilePackage profile(ProfileWithGames());
    Downloads downloads(profile);
    {
        GameAdderSession session(profile.package(), profile.tempRoot());
        ASSERT_TRUE(session.openPec());

        DownloadedGame broken = downloads.game(NewTitle(kNewAwards, L"Broken", 1), true);
        fs::remove(broken.gameGpd);
        EXPECT_NE(session.add(broken), "");
        EXPECT_TRUE(downloads.empty());
        session.finish("");
    }

    EXPECT_FALSE(profile.contains(GpdName(kNewAwards)));
    const fs::path pecPath = profile.extract("PEC");
    StfsPackage pec(Utils::PathToUtf8(pecPath), StfsPackageFlags::PEC);
    EXPECT_FALSE(pec.FileExists(GpdName(kNewAwards)));
    EXPECT_TRUE(pec.FileExists(GpdName(kHadAwards)));
    pec.Close();

    EXPECT_EQ(Played(profile.dashboard()->gamesPlayed, kNewAwards), nullptr);
}

TEST(GameAdderSession, ReportsAProfileWithoutDashboardGpd)
{
    ProfileSpec spec = ProfileWithGames(false);
    spec.leaveOut = {"FFFE07D1.gpd"};
    TestProfilePackage profile(spec);
    EXPECT_THROW(GameAdderSession(profile.package(), profile.tempRoot()), XboxInternals::Error);
    EXPECT_TRUE(IsEmptyDirectory(profile.tempRoot()));
}

TEST(GameAdderSession, StoresTheTileOnce)
{
    TestProfilePackage profile(ProfileWithGames(false));
    Downloads downloads(profile);
    const std::string path = downloads.gameGpd(NewTitle(kNew, L"New"));
    const std::vector<u8> png = FakePng(32);
    const QByteArray tile(reinterpret_cast<const char *>(png.data()), static_cast<qsizetype>(png.size()));

    GameAdderSession::AddTile(path, tile);
    GameAdderSession::AddTile(path, tile);

    GameGpd gpd(path);
    const auto tiles = std::count_if(gpd.images.begin(), gpd.images.end(),
            [](const ImageEntry &image) { return image.entry.id == 0x8000; });
    EXPECT_EQ(tiles, 1);
    gpd.Close();
}

// ---------------------------------------------------------------- presenter

namespace
{
    class FakeGameAdderView : public IGameAdderView
    {
    public:
        void showGames(const QList<GameRow> &shownAvailable, const QList<GameRow> &shownQueue) override
        {
            available = shownAvailable;
            queue = shownQueue;
        }
        void showSearchFailed(bool failed) override { searchFailed = failed; }
        void showDetails(const std::optional<TitleEntry> &game) override { details = game; }
        void setListingEnabled(bool enabled) override { listingEnabled = enabled; }
        ReplaceAnswer askReplace(const QString &gameName) override
        {
            replaceAskedFor.append(gameName);
            return replace;
        }
        QString keyVaultPath(ConsoleType) override { return keyVault; }
        void startDownloads(const std::vector<TitleEntry> &games) override { downloads = games; }
        void cancelDownloads() override { cancelled = true; }
        void setBusy(bool isBusy) override { busy = isBusy; }
        void showProgress(int percent) override { progress.append(percent); }
        void finish(bool changed) override { finished.append(changed); }

        QStringList names() const
        {
            QStringList result;
            for (const GameRow &row : available)
                result.append(row.name);
            return result;
        }

        QList<GameRow> available;
        QList<GameRow> queue;
        bool searchFailed = false;
        std::optional<TitleEntry> details;
        bool listingEnabled = false;
        ReplaceAnswer replace = ReplaceAnswer::Replace;
        QStringList replaceAskedFor;
        QString keyVault;
        std::vector<TitleEntry> downloads;
        bool cancelled = false;
        bool busy = false;
        QList<int> progress;
        QList<bool> finished;
    };

    struct Fixture
    {
        explicit Fixture(ProfileSpec spec = ProfileWithGames()) :
            profile(std::move(spec)), downloads(profile),
            presenter(view, prompt, profile.package(), profile.tempRoot())
        {
            // a file that isn't a keyvault: everything is written, resigning fails
            const fs::path kv = profile.tempRoot().parent_path() / "kv.bin";
            std::ofstream(kv, std::ios::binary) << "not a keyvault";
            view.keyVault = QString::fromStdString(Utils::PathToUtf8(kv));

            EXPECT_TRUE(presenter.open());
            presenter.listingReceived(Listing());
        }

        void report(u32 titleId, bool awards = false)
        {
            const TitleEntry title = NewTitle(titleId, L"Downloaded");
            const std::string award = awards ? downloads.awardGpd() : std::string();
            presenter.gameDownloaded(titleId, QString::fromStdString(downloads.gameGpd(title)),
                    QString::fromStdString(award), QByteArray());
        }

        TestProfilePackage profile;
        Downloads downloads;
        FakeGameAdderView view;
        FakePrompt prompt;
        GameAdderPresenter presenter;
    };
}

TEST(GameAdderPresenter, ShowsTheListingByName)
{
    Fixture f;
    EXPECT_TRUE(f.view.listingEnabled);
    EXPECT_EQ(f.view.names(), QStringList({"alpha", "Beta", "Zeta"}));
    EXPECT_TRUE(f.view.queue.isEmpty());

    f.presenter.select({kNew});
    ASSERT_TRUE(f.view.details);
    EXPECT_EQ(f.view.details->gameName, L"Zeta");
    f.presenter.select({kNew, kNewAwards});
    EXPECT_FALSE(f.view.details);
}

TEST(GameAdderPresenter, ReportsListingErrors)
{
    Fixture f;
    f.presenter.listingReceived("<html>rate limited</html>");
    EXPECT_FALSE(f.view.listingEnabled);
    ASSERT_EQ(f.prompt.warnings.size(), 1);
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("Listing Error: "));

    f.presenter.listingFailed("Host not found");
    EXPECT_EQ(f.prompt.errors, QStringList({"Network Error: Failed to fetch game data. Error: Host not found"}));
}

TEST(GameAdderPresenter, FiltersTheListing)
{
    Fixture f;
    f.presenter.setSearch("ZET");
    EXPECT_EQ(f.view.names(), QStringList({"Zeta"}));
    EXPECT_FALSE(f.view.searchFailed);

    // no match: everything, and the search box shows it
    f.presenter.setSearch("Halo");
    EXPECT_EQ(f.view.names(), QStringList({"alpha", "Beta", "Zeta"}));
    EXPECT_TRUE(f.view.searchFailed);

    f.presenter.setAwardsOnly(true);
    EXPECT_EQ(f.view.names(), QStringList({"alpha"}));
    f.presenter.setSearch("");
    f.presenter.setAwardsOnly(false);
    EXPECT_EQ(f.view.names().size(), 3);
    EXPECT_FALSE(f.view.searchFailed);
}

TEST(GameAdderPresenter, MovesGamesBetweenListingAndQueue)
{
    Fixture f;
    f.presenter.addToQueue({kNew, kNewAwards});
    EXPECT_EQ(f.view.names(), QStringList({"Beta"}));
    ASSERT_EQ(f.view.queue.size(), 2);
    EXPECT_EQ(f.view.queue[0].name, "alpha");   // in the listing's order

    f.presenter.removeFromQueue({kNew});
    EXPECT_EQ(f.view.names(), QStringList({"Beta", "Zeta"}));
    EXPECT_EQ(f.view.queue.size(), 1);
}

TEST(GameAdderPresenter, NeedsGamesAndAKeyVault)
{
    Fixture f;
    f.presenter.start();
    EXPECT_EQ(f.prompt.warnings, QStringList({"No Games: You have selected no games to add."}));

    f.presenter.addToQueue({kNew});
    f.view.keyVault.clear();
    f.presenter.start();
    EXPECT_EQ(f.prompt.warnings.last(), "No KeyVault: No keyvault was selected, so nothing was changed.");
    EXPECT_TRUE(f.view.downloads.empty());
    EXPECT_FALSE(f.presenter.busy());
}

TEST(GameAdderPresenter, AsksBeforeReplacingAGame)
{
    // the listing leaves out played games, but a profile can hold a GPD
    // without a title entry
    Fixture f(ProfileWithGames(false));
    f.presenter.listingReceived(R"({"games": [{"nm": "Had", "tid": "41560001"}]})");
    // not offered: the dashboard has it
    EXPECT_TRUE(f.view.available.isEmpty());

    f.presenter.listingReceived(R"({"games": [{"nm": "Zeta", "tid": "41560010"}]})");
    f.presenter.addToQueue({kNew});
    f.profile.package().InjectFile(f.downloads.gameGpd(NewTitle(kNew, L"Old")), GpdName(kNew));

    f.view.replace = ReplaceAnswer::Cancel;
    f.presenter.start();
    EXPECT_EQ(f.view.replaceAskedFor, QStringList({"Zeta"}));
    EXPECT_TRUE(f.view.finished.isEmpty());

    f.view.replace = ReplaceAnswer::Keep;
    f.presenter.start();
    EXPECT_EQ(f.view.finished, QList<bool>({false}));
    EXPECT_TRUE(f.view.downloads.empty());
}

TEST(GameAdderPresenter, AddsTheGamesOnceEveryDownloadHasReported)
{
    Fixture f;
    f.presenter.addToQueue({kNew, kNewAwards});
    f.presenter.start();
    ASSERT_EQ(f.view.downloads.size(), 2u);
    EXPECT_TRUE(f.view.busy);
    EXPECT_TRUE(f.presenter.busy());

    f.report(kNewAwards, true);
    // one of two: nothing written yet
    EXPECT_EQ(f.view.progress, QList<int>({0, 50}));
    EXPECT_TRUE(f.view.finished.isEmpty());
    EXPECT_FALSE(f.profile.package().FileExists(GpdName(kNewAwards)));

    // a second report for the same game doesn't count
    f.report(kNewAwards, true);
    EXPECT_EQ(f.view.progress, QList<int>({0, 50}));

    f.report(kNew);
    EXPECT_EQ(f.view.progress, QList<int>({0, 50, 100}));
    EXPECT_EQ(f.view.finished, QList<bool>({true}));
    EXPECT_TRUE(f.downloads.empty());

    // written, but the keyvault isn't one
    ASSERT_EQ(f.prompt.warnings.size(), 1);
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("Games Added With Problems: "));
    EXPECT_TRUE(f.prompt.warnings[0].contains("Rehash/resign: "));
    EXPECT_TRUE(f.prompt.warnings[0].contains("NOT resigned"));
    EXPECT_TRUE(f.prompt.information.isEmpty());

    EXPECT_TRUE(f.profile.contains(GpdName(kNew)));
    EXPECT_TRUE(f.profile.contains(GpdName(kNewAwards)));
    std::unique_ptr<DashboardGpd> dashboard = f.profile.dashboard();
    ASSERT_NE(Played(dashboard->gamesPlayed, kNew), nullptr);
    EXPECT_EQ(Played(dashboard->gamesPlayed, kNew)->gameName, L"Zeta");
}

TEST(GameAdderPresenter, ChangesNothingIfEveryDownloadFails)
{
    Fixture f;
    f.presenter.addToQueue({kNew});
    f.presenter.start();

    const std::string partial = f.downloads.gameGpd(NewTitle(kNew, L"Partial"));
    f.presenter.downloadFailed(kNew, QString::fromStdString(partial), QString(), "HTTP 404");
    EXPECT_TRUE(f.downloads.empty());
    EXPECT_EQ(f.prompt.warnings, QStringList({
            QString("No Games Added: Nothing was changed:\n\n") + QChar(0x2022) +
            " Zeta: download failed (HTTP 404)"}));
    EXPECT_EQ(f.view.finished, QList<bool>({false}));
    EXPECT_FALSE(f.profile.contains(GpdName(kNew)));
}

TEST(GameAdderPresenter, CancellingDropsTheDownloads)
{
    Fixture f;
    f.presenter.addToQueue({kNew, kNewAwards});
    f.presenter.start();
    f.report(kNew);

    f.presenter.cancel();
    EXPECT_TRUE(f.view.cancelled);
    EXPECT_TRUE(f.downloads.empty());

    // a download that reports afterwards is dropped too
    f.report(kNewAwards, true);
    EXPECT_TRUE(f.downloads.empty());
    EXPECT_TRUE(f.view.finished.isEmpty());
    EXPECT_FALSE(f.profile.contains(GpdName(kNew)));
}
