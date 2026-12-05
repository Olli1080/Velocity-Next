#pragma once

// A profile package on disk, as the profile editor opens it: an STFS package
// holding the dashboard GPD, an encrypted Account, one GPD per game and, when
// a game has avatar awards, a PEC with the award GPDs. Built from the GPDs of
// a TestProfile.

#include "gpd_fixture.h"

#include <XboxInternals/Account/Account.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace VelocityTest
{

struct ProfileSpec
{
    std::vector<GameSpec> games;
    XboxInternals::ConsoleType consoleType = XboxInternals::ConsoleType::Retail;
    XboxInternals::ContentType contentType = XboxInternals::ContentType::Profile;

    std::wstring gamertag = L"Tester";
    bool liveEnabled = true;
    XboxInternals::XboxLiveServiceProvider serviceProvider = XboxInternals::XboxLiveServiceProvider::ProductionNet;
    u64 xuid = 0x0009000012345678;
    std::wstring motto = L"Motto";
    u32 region = 0;             // 0: no region setting
    std::vector<u8> gamerPicture;

    // Files left out of the profile ("Account", "FFFE07D1.gpd", "PEC" or a
    // game's "<title ID>.gpd") or of the PEC.
    std::set<std::string> leaveOut;
    std::set<std::string> leaveOutOfPec;
};

class TestProfilePackage
{
public:
    explicit TestProfilePackage(ProfileSpec spec);
    ~TestProfilePackage();

    TestProfilePackage(const TestProfilePackage &) = delete;
    TestProfilePackage &operator=(const TestProfilePackage &) = delete;

    // The profile, opened on first use; closePackage() writes it out.
    XboxInternals::StfsPackage &package();
    void closePackage();

    const std::filesystem::path &path() const { return profilePath; }
    // An empty directory for the session's temporary files.
    const std::filesystem::path &tempRoot() const { return sessionRoot; }

    // Reading back what is in the package (closes it first).
    bool contains(const std::string &name);
    std::filesystem::path extract(const std::string &name);
    std::filesystem::path extractFromPec(const std::string &name);
    std::unique_ptr<XboxInternals::Account> account(XboxInternals::ConsoleType type);
    std::unique_ptr<XboxInternals::DashboardGpd> dashboard();
    std::unique_ptr<XboxInternals::GameGpd> gameGpd(u32 titleId);
    std::unique_ptr<XboxInternals::AvatarAwardGpd> awardGpd(u32 titleId);

    static std::string GpdName(u32 titleId);

private:
    void build();

    ProfileSpec spec;
    TestProfile gpds;
    std::filesystem::path profilePath;
    std::filesystem::path sessionRoot;
    std::unique_ptr<XboxInternals::StfsPackage> open;
    int extracted = 0;
};

} // namespace VelocityTest
