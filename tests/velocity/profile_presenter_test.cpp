#include "fakes.h"
#include "profile_package.h"

#include "profile/ProfilePresenter.h"
#include "profile/Regions.h"
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>

using namespace XboxInternals;

namespace fs = std::filesystem;
using namespace ProfileEditing;
using namespace VelocityTest;

namespace
{
    constexpr u32 kGame = 0x41560001;
    constexpr u32 kAwardGame = 0x41560002;
    constexpr u32 kUnitedKingdom = 0x23;     // RegionName value

    class FakeProfileView : public IProfileView
    {
    public:
        void showProfile(const ProfileInfo &shownInfo, const GamercardForm &shownForm) override
        {
            info = shownInfo;
            form = shownForm;
            ++profileShown;
        }
        void showTitleLists(const QList<TitleListEntry> &shownGames,
                const QList<TitleListEntry> &shownAwardGames) override
        {
            games = shownGames;
            awardGames = shownAwardGames;
        }
        GamercardForm gamercardForm() const override { return form; }
        void showXuid(const QString &shown) override { xuid = shown; }
        QString keyVaultPath(bool devKit) override
        {
            keyVaultAskedForDevKit = devKit;
            return keyVault;
        }
        QString askGpdSavePath(const QString &fileName) override
        {
            askedFileNames.append(fileName);
            return savePath;
        }

        ProfileInfo info;
        GamercardForm form;
        int profileShown = 0;
        QList<TitleListEntry> games;
        QList<TitleListEntry> awardGames;
        QString xuid;
        QString keyVault;
        bool keyVaultAskedForDevKit = false;
        QString savePath;
        QStringList askedFileNames;
    };

    ProfileSpec Spec()
    {
        ProfileSpec spec;
        spec.games = {
            { kGame, L"A Game", { {10, UnlockState::UnlockedOnline, FileTimePoint(std::chrono::seconds(1000))}, {20} }, {} },
            { kAwardGame, L"An Award Game", {}, { {AssetGender::Both} } },
        };
        spec.region = kUnitedKingdom;
        spec.gamerPicture = FakePng(32);
        return spec;
    }

    struct Fixture
    {
        explicit Fixture(ProfileSpec spec = Spec()) : profile(std::move(spec)), presenter(view, prompt) {}

        bool open()
        {
            return presenter.open(profile.package(), {false, profile.tempRoot()});
        }

        TestProfilePackage profile;
        FakeProfileView view;
        FakePrompt prompt;
        ProfilePresenter presenter;
    };

    int RegionIndexOf(const char *name)
    {
        const auto regions = GamercardRegions();
        for (size_t i = 0; i < regions.size(); i++)
            if (QString(regions[i].name) == name)
                return static_cast<int>(i);
        return -1;
    }
}

TEST(ProfilePresenter, ShowsTheProfile)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    EXPECT_EQ(f.prompt.statuses, QStringList({"Loading profile...", "Profile loaded successfully"}));
    EXPECT_TRUE(f.prompt.errors.isEmpty());

    EXPECT_EQ(f.view.info.xuid, "9000012345678");
    EXPECT_FALSE(f.view.info.devKit);
    EXPECT_EQ(f.view.info.gamerscore, 10u);
    EXPECT_EQ(f.view.info.gamerPicture.size(), 32);
    EXPECT_TRUE(f.view.info.avatarImage.isEmpty());

    EXPECT_EQ(f.view.form.gamertag, "Tester");
    EXPECT_TRUE(f.view.form.liveEnabled);
    EXPECT_EQ(f.view.form.network, GamercardForm::kProductionNet);
    EXPECT_EQ(f.view.form.motto, "Motto");
    EXPECT_EQ(f.view.form.region, RegionIndex(kUnitedKingdom));
    EXPECT_GE(f.view.form.region, 0);

    ASSERT_EQ(f.view.games.size(), 1);
    EXPECT_EQ(f.view.games[0].name, "A Game");
    ASSERT_EQ(f.view.awardGames.size(), 1);
    EXPECT_EQ(f.view.awardGames[0].name, "An Award Game");
}

TEST(ProfilePresenter, ReportsProfilesThatCannotBeOpened)
{
    ProfileSpec spec = Spec();
    spec.leaveOut = {"Account"};
    Fixture f(spec);
    EXPECT_FALSE(f.open());
    EXPECT_EQ(f.prompt.errors, QStringList({"File Not Found: The Account file wasn't found.\n"}));
    EXPECT_EQ(f.view.profileShown, 0);
    EXPECT_EQ(f.presenter.session(), nullptr);
    // nothing to save
    EXPECT_TRUE(f.presenter.save());
}

TEST(ProfilePresenter, KeepsServiceProvidersItCannotChoose)
{
    ProfileSpec spec = Spec();
    spec.serviceProvider = XboxLiveServiceProvider::Unknown;
    Fixture f(spec);
    ASSERT_TRUE(f.open());
    EXPECT_EQ(f.view.form.network, GamercardForm::kOtherNetwork);
    EXPECT_EQ(f.view.form.otherNetwork, "Unknown");

    // saved as it was
    ASSERT_TRUE(f.presenter.save());
    f.profile.closePackage();
    EXPECT_EQ(f.profile.account(ConsoleType::Retail)->GetServiceProvider(), XboxLiveServiceProvider::Unknown);
}

TEST(ProfilePresenter, SavesTheGamercard)
{
    Fixture f;
    ASSERT_TRUE(f.open());

    f.view.form.gamertag = "Renamed";
    f.view.form.name = "Name";
    f.view.form.motto = "New motto";
    f.view.form.location = "Somewhere";
    f.view.form.bio = "Bio";
    f.view.form.region = RegionIndexOf("Germany");
    f.view.form.yearsOnLive = 7;
    f.view.form.zone = 2;
    f.view.form.reputation = 4.5;
    f.view.form.passcodeEnabled = true;
    f.view.form.passcode = {1, 2, 3, 4};
    f.view.form.network = GamercardForm::kPartnerNet;

    EXPECT_TRUE(f.presenter.save());
    EXPECT_EQ(f.prompt.warnings.size(), 1);     // no keyvault
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("Warning: No KV supplied."));
    EXPECT_TRUE(f.prompt.errors.isEmpty());
    EXPECT_EQ(f.prompt.statuses.last(), "Saved all changes");
    f.profile.closePackage();

    std::unique_ptr<Account> account = f.profile.account(ConsoleType::Retail);
    EXPECT_EQ(account->GetGamertag(), L"Renamed");
    EXPECT_EQ(account->GetServiceProvider(), XboxLiveServiceProvider::PartnerNet);
    EXPECT_TRUE(account->IsPasscodeEnabled());
    u8 passcode[4];
    account->GetPasscode(passcode);
    EXPECT_EQ(passcode[3], 4);

    std::unique_ptr<DashboardGpd> dashboard = f.profile.dashboard();
    EXPECT_EQ(dashboard->gamerName.str, L"Name");
    EXPECT_EQ(dashboard->motto.str, L"New motto");
    EXPECT_EQ(dashboard->gamerLocation.str, L"Somewhere");
    EXPECT_EQ(dashboard->gamerBio.str, L"Bio");
    EXPECT_EQ(dashboard->gamercardRegion.int32, GamercardRegions()[RegionIndexOf("Germany")].value);
    EXPECT_EQ(dashboard->yearsOnLive.int32, 7u);
    EXPECT_EQ(dashboard->gamerzone.int32, 2u);
    EXPECT_FLOAT_EQ(dashboard->reputation.floatData, 4.5f);
    dashboard->Close();
}

TEST(ProfilePresenter, KeepsValuesTheFormCannotShow)
{
    ProfileSpec spec = Spec();
    spec.region = 0xFFFF;       // not a region the editor offers
    Fixture f(spec);
    ASSERT_TRUE(f.open());
    EXPECT_EQ(f.view.form.region, -1);

    ASSERT_TRUE(f.presenter.save());
    f.profile.closePackage();
    std::unique_ptr<DashboardGpd> dashboard = f.profile.dashboard();
    EXPECT_EQ(dashboard->gamercardRegion.int32, 0xFFFFu);
    dashboard->Close();
}

TEST(ProfilePresenter, DisablingLiveClearsTheServiceProvider)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    f.view.form.liveEnabled = false;     // the network box still says production
    ASSERT_TRUE(f.presenter.save());
    f.profile.closePackage();

    std::unique_ptr<Account> account = f.profile.account(ConsoleType::Retail);
    EXPECT_FALSE(account->IsLiveEnabled());
    EXPECT_EQ(account->GetServiceProvider(), XboxLiveServiceProvider::Disabled);
}

TEST(ProfilePresenter, LongBiosAreNotSaved)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    f.view.form.gamertag = "Renamed";
    f.view.form.bio = QString(500, 'x');

    EXPECT_FALSE(f.presenter.save());
    ASSERT_EQ(f.prompt.warnings.size(), 1);
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("Invalid Length: "));
    EXPECT_FALSE(f.presenter.session()->isSaved());

    // fixed, it saves
    f.view.form.bio = QString(499, 'x');
    EXPECT_TRUE(f.presenter.save());
    EXPECT_TRUE(f.presenter.session()->isSaved());
}

TEST(ProfilePresenter, ReportsFailedResigning)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    const fs::path keyVault = f.profile.tempRoot().parent_path() / "kv.bin";
    {
        std::ofstream out(keyVault, std::ios::binary);
        out << "not a keyvault";
    }
    f.view.keyVault = QString::fromStdString(Utils::PathToUtf8(keyVault));

    EXPECT_TRUE(f.presenter.save());
    EXPECT_FALSE(f.view.keyVaultAskedForDevKit);
    EXPECT_TRUE(f.prompt.warnings.isEmpty());
    ASSERT_EQ(f.prompt.errors.size(), 2);
    EXPECT_TRUE(f.prompt.errors[0].startsWith("Resign Failed: The avatar award package"));
    EXPECT_TRUE(f.prompt.errors[1].startsWith("Resign Failed: The profile"));
}

TEST(ProfilePresenter, TogglingLiveChangesTheXuid)
{
    Fixture f;
    ASSERT_TRUE(f.open());

    f.presenter.setLiveEnabled(false);
    EXPECT_EQ(f.view.xuid, "0");
    f.presenter.setLiveEnabled(true);
    EXPECT_EQ(f.view.xuid, "9000000000000");
}

TEST(ProfilePresenter, ConsoleTypeChoosesTheKeyVault)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    f.presenter.setConsoleType(true);
    EXPECT_EQ(f.presenter.session()->consoleType(), ConsoleType::DevKit);
    ASSERT_TRUE(f.presenter.save());
    EXPECT_TRUE(f.view.keyVaultAskedForDevKit);
}

TEST(ProfilePresenter, ExtractsGpds)
{
    Fixture f;
    ASSERT_TRUE(f.open());
    const fs::path out = f.profile.tempRoot().parent_path() / "out.gpd";

    // cancelled
    f.presenter.extractGameGpd(0);
    EXPECT_EQ(f.view.askedFileNames, QStringList({"41560001.gpd"}));
    EXPECT_TRUE(f.prompt.information.isEmpty());

    f.view.savePath = QString::fromStdString(Utils::PathToUtf8(out));
    f.presenter.extractAwardGpd(0);
    EXPECT_EQ(f.view.askedFileNames.last(), "41560002.gpd");
    EXPECT_EQ(f.prompt.information,
              QStringList({"Success: Successfully extracted 41560002.gpd from your profile.\n"}));
    EXPECT_TRUE(fs::exists(out));

    // no such row
    f.presenter.extractGameGpd(5);
    EXPECT_EQ(f.view.askedFileNames.size(), 2);
}
