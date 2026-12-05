#include "profile_package.h"

#include "profile/Achievements.h"
#include "profile/AvatarAwards.h"
#include "profile/Gamercard.h"
#include "profile/ProfileSession.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <fstream>

using namespace XboxInternals;

namespace fs = std::filesystem;
using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr u32 kAchievementsOnly = 0x41560001;
    constexpr u32 kBoth = 0x41560002;
    constexpr u32 kAwardsOnly = 0x41560003;
    constexpr u32 kNothing = 0x41560004;

    ProfileSpec MixedProfile()
    {
        ProfileSpec spec;
        spec.games = {
            { kAchievementsOnly, L"Achievements Only", { {10}, {20, UnlockState::UnlockedOffline} }, {} },
            { kBoth, L"Both", { {5} }, { {AssetGender::Male} } },
            { kAwardsOnly, L"Awards Only", {}, { {AssetGender::Female}, {AssetGender::Both} } },
            { kNothing, L"Nothing", {}, {} },
        };
        return spec;
    }

    ProfileSession::Options OptionsFor(const TestProfilePackage &profile, bool keepUploadCopies = false)
    {
        return { keepUploadCopies, profile.tempRoot() };
    }

    ProfileOpenError OpenError(TestProfilePackage &profile)
    {
        try
        {
            ProfileSession session(profile.package(), OptionsFor(profile));
        }
        catch (const ProfileOpenError &error)
        {
            return error;
        }
        ADD_FAILURE() << "the profile opened";
        return ProfileOpenError("", "");
    }

    bool IsEmptyDirectory(const fs::path &path)
    {
        return fs::is_directory(path) && fs::directory_iterator(path) == fs::directory_iterator();
    }

    std::string Hex(u32 titleId)
    {
        std::string name = TestProfilePackage::GpdName(titleId);
        return name.substr(0, name.size() - 4);
    }
}

TEST(ProfileSession, OpensGamesWithAchievementsOrAwards)
{
    TestProfilePackage profile(MixedProfile());
    ProfileSession session(profile.package(), OptionsFor(profile));

    ProfileTitles &titles = session.titles();
    ASSERT_EQ(titles.games.size(), 2u);
    EXPECT_EQ(titles.games[0].title->titleID, kAchievementsOnly);
    EXPECT_EQ(titles.games[1].title->titleID, kBoth);
    EXPECT_EQ(titles.games[0].gpd->achievements.size(), 2u);

    ASSERT_EQ(titles.awardGames.size(), 2u);
    EXPECT_EQ(titles.awardGames[0].title->titleID, kBoth);
    EXPECT_EQ(titles.awardGames[1].title->titleID, kAwardsOnly);
    ASSERT_NE(titles.awardGames[1].gpd, nullptr);
    EXPECT_EQ(titles.awardGames[1].gpd->avatarAwards.size(), 2u);
    // a game with both shares its game GPD between the two lists
    EXPECT_EQ(titles.awardGames[0].gameGpd, titles.games[1].gpd);

    EXPECT_NE(session.pec(), nullptr);
    EXPECT_EQ(session.account().GetGamertag(), L"Tester");
    EXPECT_EQ(session.dashboard().motto.str, L"Motto");
    EXPECT_EQ(session.consoleType(), ConsoleType::Retail);
}

TEST(ProfileSession, CreatesMissingGamercardSettings)
{
    TestProfilePackage profile(MixedProfile());
    ProfileSession session(profile.package(), OptionsFor(profile));

    DashboardGpd &dashboard = session.dashboard();
    EXPECT_NE(dashboard.gamerName.entry.type, EntryType::Undefined);
    EXPECT_NE(dashboard.gamercardRegion.entry.type, EntryType::Undefined);
    EXPECT_NE(dashboard.reputation.entry.type, EntryType::Undefined);
    EXPECT_NE(dashboard.gamerBio.entry.type, EntryType::Undefined);
}

TEST(ProfileSession, ListsUploadCopiesByTitleId)
{
    TestProfilePackage profile(MixedProfile());
    {
        ProfileSession session(profile.package(), OptionsFor(profile));
        const std::vector<UploadCopy> &copies = session.uploadCopies();
        ASSERT_EQ(copies.size(), 3u);
        EXPECT_EQ(copies[0].titleId, Hex(kAchievementsOnly));
        EXPECT_EQ(copies[1].titleId, Hex(kBoth));
        EXPECT_EQ(copies[2].titleId, Hex(kAwardsOnly));
        for (const UploadCopy &copy : copies)
        {
            EXPECT_TRUE(copy.gameGpd.empty());
            EXPECT_TRUE(copy.awardGpd.empty());
        }
    }
    {
        ProfileSession session(profile.package(), OptionsFor(profile, true));
        const std::vector<UploadCopy> &copies = session.uploadCopies();
        ASSERT_EQ(copies.size(), 3u);
        EXPECT_TRUE(fs::exists(copies[0].gameGpd));
        EXPECT_TRUE(copies[0].awardGpd.empty());
        EXPECT_TRUE(fs::exists(copies[1].gameGpd));
        EXPECT_TRUE(fs::exists(copies[1].awardGpd));
        EXPECT_TRUE(fs::exists(copies[2].awardGpd));
    }
}

TEST(ProfileSession, RemovesItsTemporaryFiles)
{
    TestProfilePackage profile(MixedProfile());
    {
        ProfileSession session(profile.package(), OptionsFor(profile, true));
        EXPECT_FALSE(IsEmptyDirectory(profile.tempRoot()));
    }
    EXPECT_TRUE(IsEmptyDirectory(profile.tempRoot()));

    ProfileSpec broken = MixedProfile();
    broken.leaveOutOfPec = { TestProfilePackage::GpdName(kAwardsOnly) };
    TestProfilePackage brokenProfile(broken);
    OpenError(brokenProfile);
    EXPECT_TRUE(IsEmptyDirectory(brokenProfile.tempRoot()));
}

TEST(ProfileSession, RejectsPackagesThatAreNotProfiles)
{
    ProfileSpec spec;
    spec.contentType = ContentType::SavedGame;
    TestProfilePackage profile(spec);
    const ProfileOpenError error = OpenError(profile);
    EXPECT_EQ(error.title, "Invalid Package");
}

TEST(ProfileSession, ReportsMissingFiles)
{
    struct Case
    {
        std::string leftOut;
        bool fromPec;
        std::string expected;
    };
    const Case cases[] = {
        { "FFFE07D1.gpd", false, "Dashboard Gpd, FFFE07D1.gpd, wasn't found.\n" },
        { "Account", false, "The Account file wasn't found.\n" },
        { TestProfilePackage::GpdName(kBoth), false, "Couldn't find file \"41560002.gpd\"." },
        { "PEC", false, "Games have been found with avatar awards, but no PEC file exists.\n" },
        { TestProfilePackage::GpdName(kAwardsOnly), true,
          "Avatar Award Gpd '41560003.gpd' was not found in the PEC.\n" },
    };

    for (const Case &c : cases)
    {
        SCOPED_TRACE(c.leftOut);
        ProfileSpec spec = MixedProfile();
        (c.fromPec ? spec.leaveOutOfPec : spec.leaveOut).insert(c.leftOut);
        TestProfilePackage profile(spec);
        const ProfileOpenError error = OpenError(profile);
        EXPECT_EQ(error.title, "File Not Found");
        EXPECT_EQ(error.what(), c.expected);
    }
}

TEST(ProfileSession, ProfileWithoutAwardsNeedsNoPec)
{
    ProfileSpec spec;
    spec.games = { { kAchievementsOnly, L"Achievements Only", { {10} }, {} } };
    TestProfilePackage profile(spec);
    ASSERT_FALSE(profile.contains("PEC"));

    ProfileSession session(profile.package(), OptionsFor(profile));
    EXPECT_EQ(session.pec(), nullptr);
    EXPECT_EQ(session.titles().games.size(), 1u);
    EXPECT_TRUE(session.titles().awardGames.empty());

    const SaveReport report = session.save("");
    EXPECT_TRUE(report.errors.empty());
}

TEST(ProfileSession, SaveWritesEveryChangeBack)
{
    TestProfilePackage profile(MixedProfile());
    {
        ProfileSession session(profile.package(), OptionsFor(profile));
        ProfileTitles &titles = session.titles();
        SetAchievementState(session.dashboard(), titles.games[0], 0, UnlockState::UnlockedOffline, FileTimePoint{});
        SetAvatarAwardState(session.dashboard(), titles.awardGames[1], 1, UnlockState::UnlockedOffline, FileTimePoint{});

        Gamercard card = ReadGamercard(session.account(), session.dashboard());
        card.gamertag = L"Renamed";
        card.motto = L"New motto";
        card.bio = L"A bio";
        card.region = 103;
        WriteGamercard(session.account(), session.dashboard(), card);

        const SaveReport report = session.save("");
        EXPECT_FALSE(report.resigned);
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(session.isSaved());
    }
    profile.closePackage();

    EXPECT_EQ(profile.account(ConsoleType::Retail)->GetGamertag(), L"Renamed");

    std::unique_ptr<DashboardGpd> dashboard = profile.dashboard();
    EXPECT_EQ(dashboard->motto.str, L"New motto");
    EXPECT_EQ(dashboard->gamerBio.str, L"A bio");
    EXPECT_EQ(dashboard->gamercardRegion.int32, 103u);
    EXPECT_EQ(dashboard->achievementsUnlocked.int32, 2u);
    EXPECT_EQ(dashboard->gamerscoreUnlocked.int32, 30u);
    dashboard->Close();

    std::unique_ptr<GameGpd> game = profile.gameGpd(kAchievementsOnly);
    EXPECT_TRUE(XboxInternals::HasFlag(game->achievements[0].flags, AchievementFlags::Unlocked));

    std::unique_ptr<AvatarAwardGpd> awards = profile.awardGpd(kAwardsOnly);
    EXPECT_TRUE(XboxInternals::HasFlag(awards->avatarAwards[1].flags, AchievementFlags::Unlocked));
    EXPECT_FALSE(XboxInternals::HasFlag(awards->avatarAwards[0].flags, AchievementFlags::Unlocked));
    awards->Close();
}

TEST(ProfileSession, SavesOnce)
{
    TestProfilePackage profile(MixedProfile());
    ProfileSession session(profile.package(), OptionsFor(profile));
    session.save("");
    EXPECT_THROW(session.save(""), XboxInternals::Error);
}

TEST(ProfileSession, FailedResigningKeepsTheOldPec)
{
    TestProfilePackage profile(MixedProfile());
    const fs::path badKeyVault = profile.tempRoot().parent_path() / "kv.bin";
    {
        std::ofstream out(badKeyVault, std::ios::binary);
        out << "not a keyvault";
    }

    {
        ProfileSession session(profile.package(), OptionsFor(profile));
        ProfileTitles &titles = session.titles();
        SetAchievementState(session.dashboard(), titles.games[0], 0, UnlockState::UnlockedOffline, FileTimePoint{});
        SetAvatarAwardState(session.dashboard(), titles.awardGames[1], 0, UnlockState::UnlockedOffline, FileTimePoint{});

        const SaveReport report = session.save(Utils::PathToUtf8(badKeyVault));
        EXPECT_FALSE(report.resigned);
        ASSERT_EQ(report.errors.size(), 2u);
        EXPECT_EQ(report.errors[0].rfind("The avatar award package could not be resigned.", 0), 0u);
        EXPECT_EQ(report.errors[1].rfind("The profile could not be resigned.", 0), 0u);
    }
    profile.closePackage();

    // the game GPD is saved; the PEC, which could not be signed, is not
    std::unique_ptr<GameGpd> game = profile.gameGpd(kAchievementsOnly);
    EXPECT_TRUE(XboxInternals::HasFlag(game->achievements[0].flags, AchievementFlags::Unlocked));
    std::unique_ptr<AvatarAwardGpd> awards = profile.awardGpd(kAwardsOnly);
    EXPECT_FALSE(XboxInternals::HasFlag(awards->avatarAwards[0].flags, AchievementFlags::Unlocked));
    awards->Close();
}

TEST(ProfileSession, SavesForTheChosenConsoleType)
{
    TestProfilePackage profile(MixedProfile());
    {
        ProfileSession session(profile.package(), OptionsFor(profile));
        session.setConsoleType(ConsoleType::DevKit);
        EXPECT_EQ(session.consoleType(), ConsoleType::DevKit);
        EXPECT_EQ(session.pec()->metaData->certificate.ownerConsoleType, ConsoleType::DevKit);
        session.save("");
    }
    profile.closePackage();

    EXPECT_EQ(profile.package().metaData->certificate.ownerConsoleType, ConsoleType::DevKit);
    profile.closePackage();
    // the account is encrypted with the devkit key now
    EXPECT_EQ(profile.account(ConsoleType::DevKit)->GetGamertag(), L"Tester");
    EXPECT_ANY_THROW(profile.account(ConsoleType::Retail));
}

TEST(ProfileSession, ExtractsGpds)
{
    TestProfilePackage profile(MixedProfile());
    ProfileSession session(profile.package(), OptionsFor(profile));
    const fs::path out = profile.tempRoot().parent_path();

    session.extractGameGpd(kBoth, Utils::PathToUtf8(out / "game.gpd"));
    session.extractAwardGpd(kAwardsOnly, Utils::PathToUtf8(out / "award.gpd"));
    EXPECT_GT(fs::file_size(out / "game.gpd"), 0u);
    EXPECT_GT(fs::file_size(out / "award.gpd"), 0u);

    EXPECT_THROW(session.extractGameGpd(kNothing + 1, Utils::PathToUtf8(out / "missing.gpd")),
            XboxInternals::Error);
}
