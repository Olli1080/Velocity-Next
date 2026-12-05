#pragma once

// A small profile on disk for the profile editing tests: a dashboard GPD, one
// game GPD per game with achievements and one award GPD per game with avatar
// awards, all with consistent counters. The tests change it through
// velocity_core and call reopen() to read back what was actually written.

#include "profile/ProfileTitles.h"

#include <XboxInternals/AvatarAsset/AvatarAssetDefinitions.h>
#include <XboxInternals/FileTime.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace VelocityTest
{

using ProfileEditing::UnlockState;

struct AchievementSpec
{
    u32 gamerscore = 10;
    UnlockState state = UnlockState::Locked;
    std::optional<XboxInternals::FileTimePoint> unlockTime{};    // written for online unlocks only
};

struct AwardSpec
{
    XboxInternals::AssetGender gender = XboxInternals::AssetGender::Both;
    UnlockState state = UnlockState::Locked;
};

struct GameSpec
{
    u32 titleId = 0;
    std::wstring name;
    std::vector<AchievementSpec> achievements;
    std::vector<AwardSpec> awards;
};

// An empty XDBF file: header, entry table, free memory table and the sync list
// and sync data of the achievement, setting, title and avatar award groups.
void WriteEmptyGpd(const std::filesystem::path &path);

// A GPD holding nothing but one string, `title`, as the game's name.
void WriteTitleGpd(const std::filesystem::path &path, const std::wstring &title);

// A minimal PNG signature followed by padding; enough for GameGpd, which only
// checks the signature.
std::vector<u8> FakePng(size_t size = 16);

class TestProfile
{
public:
    explicit TestProfile(std::vector<GameSpec> games);
    ~TestProfile();

    TestProfile(const TestProfile &) = delete;
    TestProfile &operator=(const TestProfile &) = delete;

    // Closes every GPD and loads them again from disk. References into
    // titles() taken before are invalid afterwards.
    void reopen();

    ProfileEditing::ProfileTitles &titles() { return profileTitles; }
    XboxInternals::DashboardGpd &dashboard() { return *dashboardGpd; }

    ProfileEditing::GameTitle &game(size_t index) { return profileTitles.games.at(index); }
    ProfileEditing::AwardTitle &awardGame(size_t index) { return profileTitles.awardGames.at(index); }

    std::filesystem::path gamePath(size_t index) const;
    std::filesystem::path awardPath(size_t index) const;
    std::filesystem::path dashboardPath() const { return directory / "FFFE07D1.gpd"; }
    const std::filesystem::path &root() const { return directory; }
    const std::vector<GameSpec> &games() const { return specs; }

    // Closes every GPD, so the files can be copied; reopen() loads them again.
    void close();

    // The int32 value of setting `id` in the GPD, or -1 if it is missing.
    static long long Setting(const XboxInternals::GpdBase &gpd, u64 id);

private:
    void build();

    std::filesystem::path directory;
    std::vector<GameSpec> specs;

    std::unique_ptr<XboxInternals::DashboardGpd> dashboardGpd;
    std::vector<std::unique_ptr<XboxInternals::GameGpd>> gameGpds;           // by spec index
    std::vector<std::unique_ptr<XboxInternals::AvatarAwardGpd>> awardGpds;   // by spec index; null: no awards
    ProfileEditing::ProfileTitles profileTitles;
};

} // namespace VelocityTest
