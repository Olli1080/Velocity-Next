#include "gpd_fixture.h"

#include "profile/GpdCounters.h"
#include <XboxInternals/Utils.h>

#include <fstream>
#include <random>
#include <stdexcept>

using namespace XboxInternals;

namespace VelocityTest
{

namespace fs = std::filesystem;
using namespace ProfileEditing;

namespace
{
    constexpr u32 kEntryTableLength = 256;
    constexpr u32 kFreeMemTableLength = 128;
    constexpr u32 kSyncDataSize = 0x18;

    void Put16(std::vector<u8> &out, u16 value)
    {
        out.push_back(static_cast<u8>(value >> 8));
        out.push_back(static_cast<u8>(value));
    }

    void Put32(std::vector<u8> &out, u32 value)
    {
        Put16(out, static_cast<u16>(value >> 16));
        Put16(out, static_cast<u16>(value));
    }

    void Put64(std::vector<u8> &out, u64 value)
    {
        Put32(out, static_cast<u32>(value >> 32));
        Put32(out, static_cast<u32>(value));
    }

    void PutEntry(std::vector<u8> &out, EntryType type, u64 id, u32 specifier, u32 length)
    {
        Put16(out, static_cast<u16>(type));
        Put64(out, id);
        Put32(out, specifier);
        Put32(out, length);
    }

    AchievementFlags StateFlags(UnlockState state)
    {
        switch (state)
        {
            case UnlockState::UnlockedOnline:
                return AchievementFlags::Unlocked | AchievementFlags::UnlockedOnline | AchievementFlags::UnlockedMarker;
            case UnlockState::UnlockedOffline:
                return AchievementFlags::Unlocked | AchievementFlags::UnlockedMarker;
            case UnlockState::Locked:
                break;
        }
        return {};
    }

    fs::path UniqueDirectory()
    {
        std::random_device random;
        for (int attempt = 0; attempt < 16; attempt++)
        {
            const fs::path candidate = fs::temp_directory_path() /
                    ("velocity_tests_" + std::to_string(random()) + std::to_string(random()));
            if (fs::create_directory(candidate))
                return candidate;
        }
        throw std::runtime_error("could not create a temporary directory");
    }
}

void WriteEmptyGpd(const fs::path &path)
{
    struct Group
    {
        EntryType type;
        u64 syncListId;
        u64 syncDataId;
    };
    const Group groups[] = {
        { EntryType::Achievement, 0x100000000, 0x200000000 },
        { EntryType::Setting, 0x100000000, 0x200000000 },
        { EntryType::Title, 0x100000000, 0x200000000 },
        { EntryType::AvatarAward, 1, 2 },
    };
    const u32 entryCount = static_cast<u32>(std::size(groups)) * 2;

    std::vector<u8> file;
    Put32(file, 0x58444246);            // "XDBF"
    Put32(file, 0x10000);               // version
    Put32(file, kEntryTableLength);
    Put32(file, entryCount);
    Put32(file, kFreeMemTableLength);
    Put32(file, 1);                     // free memory entries

    // Each group: sync data (0x18 bytes), then an empty sync list right after.
    std::vector<u8> data;
    for (const Group &group : groups)
    {
        const u32 specifier = static_cast<u32>(data.size());
        PutEntry(file, group.type, group.syncListId, specifier + kSyncDataSize, 0);
        PutEntry(file, group.type, group.syncDataId, specifier, kSyncDataSize);

        Put64(data, 1);                 // next sync ID
        Put64(data, 0);                 // last sync ID
        Put64(data, 0);                 // last synced time
    }
    file.resize(0x18 + kEntryTableLength * 0x12, 0);

    // The free memory table: one entry for everything past the end.
    const u32 end = static_cast<u32>(data.size());
    Put32(file, end);
    Put32(file, 0xFFFFFFFF - end);
    file.resize(0x18 + kEntryTableLength * 0x12 + kFreeMemTableLength * 8, 0);

    file.insert(file.end(), data.begin(), data.end());

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
    if (!out)
        throw std::runtime_error("could not write " + Utils::PathToUtf8(path));
}

void WriteTitleGpd(const fs::path &path, const std::wstring &title)
{
    constexpr u32 kTableLength = 16;

    std::vector<u8> data;
    for (wchar_t c : title)
        Put16(data, static_cast<u16>(c));
    Put16(data, 0);

    std::vector<u8> file;
    Put32(file, 0x58444246);            // "XDBF"
    Put32(file, 0x10000);
    Put32(file, kTableLength);
    Put32(file, 1);                     // entries
    Put32(file, kTableLength);
    Put32(file, 1);                     // free memory entries
    PutEntry(file, EntryType::String, 0x8000, 0, static_cast<u32>(data.size()));
    file.resize(0x18 + kTableLength * 0x12, 0);

    const u32 end = static_cast<u32>(data.size());
    Put32(file, end);
    Put32(file, 0xFFFFFFFF - end);
    file.resize(0x18 + kTableLength * 0x12 + kTableLength * 8, 0);
    file.insert(file.end(), data.begin(), data.end());

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
    if (!out)
        throw std::runtime_error("could not write " + Utils::PathToUtf8(path));
}

std::vector<u8> FakePng(size_t size)
{
    std::vector<u8> png = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    png.resize(std::max<size_t>(size, png.size()), 0);
    return png;
}

TestProfile::TestProfile(std::vector<GameSpec> games) :
    directory(UniqueDirectory()), specs(std::move(games))
{
    build();
    reopen();
}

TestProfile::~TestProfile()
{
    close();
    std::error_code ignored;
    fs::remove_all(directory, ignored);
}

fs::path TestProfile::gamePath(size_t index) const
{
    return directory / ("game" + std::to_string(index) + ".gpd");
}

fs::path TestProfile::awardPath(size_t index) const
{
    return directory / ("award" + std::to_string(index) + ".gpd");
}

long long TestProfile::Setting(const GpdBase &gpd, u64 id)
{
    for (const SettingEntry &setting : gpd.settings)
        if (setting.entry.id == id)
            return setting.int32;
    return -1;
}

void TestProfile::build()
{
    WriteEmptyGpd(dashboardPath());

    DashboardGpd dashboard(Utils::PathToUtf8(dashboardPath()));
    u32 profileAchievements = 0;
    u32 profileGamerscore = 0;

    for (size_t i = 0; i < specs.size(); i++)
    {
        const GameSpec &spec = specs[i];

        TitleEntry title{};
        title.titleID = spec.titleId;
        title.gameName = spec.name;
        title.achievementCount = static_cast<u32>(spec.achievements.size());
        for (const AchievementSpec &achievement : spec.achievements)
        {
            title.totalGamerscore += achievement.gamerscore;
            if (achievement.state != UnlockState::Locked)
            {
                title.achievementsUnlocked++;
                title.gamerscoreUnlocked += achievement.gamerscore;
            }
            if (achievement.state == UnlockState::UnlockedOnline)
                title.achievementsUnlockedOnline++;
        }
        for (const AwardSpec &award : spec.awards)
        {
            const u8 earned = award.state != UnlockState::Locked ? 1 : 0;
            title.avatarAwardCount++;
            title.avatarAwardsEarned += earned;
            if (award.gender == AssetGender::Male)
            {
                title.maleAvatarAwardCount++;
                title.maleAvatarAwardsEarned += earned;
            }
            else if (award.gender == AssetGender::Female)
            {
                title.femaleAvatarAwardCount++;
                title.femaleAvatarAwardsEarned += earned;
            }
        }
        dashboard.CreateTitleEntry(&title);
        profileAchievements += title.achievementsUnlocked;
        profileGamerscore += title.gamerscoreUnlocked;

        // The game GPD.
        WriteEmptyGpd(gamePath(i));
        {
            GameGpd gpd(Utils::PathToUtf8(gamePath(i)));
            GameGpdWriter writer(gpd);
            u32 index = 0;
            for (const AchievementSpec &achievement : spec.achievements)
            {
                AchievementEntry entry{};
                entry.structSize = 0x1C;
                entry.imageID = ++index;
                entry.gamerscore = achievement.gamerscore;
                entry.flags = AchievementFlags::Other | StateFlags(achievement.state);
                entry.unlockTime = achievement.unlockTime;
                entry.name = L"Achievement " + std::to_wstring(index);
                entry.lockedDescription = L"Locked";
                entry.unlockedDescription = L"Unlocked";
                gpd.CreateAchievement(&entry, nullptr, 0);
            }
            SetTitleSettings(gpd, title.achievementsUnlocked, title.gamerscoreUnlocked);
        }

        // The award GPD, as it would sit in the PEC.
        if (!spec.awards.empty())
        {
            WriteEmptyGpd(awardPath(i));
            AvatarAwardGpd gpd(Utils::PathToUtf8(awardPath(i)));
            u32 index = 0;
            for (const AwardSpec &award : spec.awards)
            {
                AvatarAwardData data{};
                data.structSize = 0x2C;
                data.awardFlags = static_cast<u64>(award.gender) << 32;
                data.titleID = spec.titleId;
                data.imageID = 0x100 + ++index;
                data.flags = AchievementFlags::Completion | StateFlags(award.state);
                data.name = L"Award " + std::to_wstring(index);
                data.lockedDescription = L"Locked";
                data.unlockedDescription = L"Unlocked";
                gpd.CreateAvatarAward(&data);
            }
            gpd.Close();
        }
    }

    EnsureInt32Setting(dashboard, dashboard.achievementsUnlocked, SettingIDs::GamercardAchievementsEarned);
    dashboard.achievementsUnlocked.int32 = profileAchievements;
    dashboard.WriteSettingEntry(dashboard.achievementsUnlocked);
    EnsureInt32Setting(dashboard, dashboard.gamerscoreUnlocked, SettingIDs::GamercardCred);
    dashboard.gamerscoreUnlocked.int32 = profileGamerscore;
    dashboard.WriteSettingEntry(dashboard.gamerscoreUnlocked);
    dashboard.Close();
}

void TestProfile::close()
{
    profileTitles = ProfileTitles{};
    if (dashboardGpd)
        dashboardGpd->Close();
    dashboardGpd.reset();
    for (std::unique_ptr<AvatarAwardGpd> &gpd : awardGpds)
        if (gpd)
            gpd->Close();
    awardGpds.clear();
    gameGpds.clear();   // game GPDs keep their file closed between writes
}

void TestProfile::reopen()
{
    close();

    dashboardGpd = std::make_unique<DashboardGpd>(Utils::PathToUtf8(dashboardPath()));
    profileTitles.dashboard = dashboardGpd.get();

    gameGpds.resize(specs.size());
    awardGpds.resize(specs.size());
    for (size_t i = 0; i < specs.size(); i++)
    {
        TitleEntry *title = nullptr;
        for (TitleEntry &candidate : dashboardGpd->gamesPlayed)
            if (candidate.titleID == specs[i].titleId)
                title = &candidate;
        if (title == nullptr)
            throw std::runtime_error("title entry missing after reopening");

        gameGpds[i] = std::make_unique<GameGpd>(Utils::PathToUtf8(gamePath(i)));
        if (!specs[i].achievements.empty())
            profileTitles.games.push_back({ gameGpds[i].get(), title, false, Utils::PathToUtf8(gamePath(i)),
                                            "game.gpd" });

        if (!specs[i].awards.empty())
        {
            awardGpds[i] = std::make_unique<AvatarAwardGpd>(Utils::PathToUtf8(awardPath(i)));
            profileTitles.awardGames.push_back({ gameGpds[i].get(), title, awardGpds[i].get(), false,
                                                 Utils::PathToUtf8(awardPath(i)), "award.gpd" });
        }
    }
}

} // namespace VelocityTest
