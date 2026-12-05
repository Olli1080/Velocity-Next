#include "profile_package.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>

#include <cstdio>
#include <fstream>
#include <stdexcept>

using namespace XboxInternals;

namespace VelocityTest
{

namespace fs = std::filesystem;

namespace
{
    constexpr u32 kAccountSize = 0x17C;     // decrypted

    void WriteZeros(const fs::path &path, size_t size)
    {
        std::vector<char> zeros(size, 0);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
        if (!out)
            throw std::runtime_error("could not write " + Utils::PathToUtf8(path));
    }

    void AddStringSetting(DashboardGpd &dashboard, SettingEntry &setting, u64 id, const std::wstring &value)
    {
        setting.type = SettingEntryType::UnicodeString;
        setting.str = value;
        dashboard.CreateSettingEntry(&setting, id);
    }

    void AddInt32Setting(DashboardGpd &dashboard, SettingEntry &setting, u64 id, u32 value)
    {
        setting.type = SettingEntryType::Int32;
        setting.int32 = value;
        dashboard.CreateSettingEntry(&setting, id);
    }
}

std::string TestProfilePackage::GpdName(u32 titleId)
{
    char name[16];
    std::snprintf(name, sizeof(name), "%X.gpd", titleId);
    return name;
}

TestProfilePackage::TestProfilePackage(ProfileSpec profileSpec) :
    spec(std::move(profileSpec)), gpds(spec.games),
    profilePath(gpds.root() / "profile.bin"), sessionRoot(gpds.root() / "session")
{
    gpds.close();
    fs::create_directory(sessionRoot);
    try
    {
        build();
    }
    catch (const XboxInternals::Error &error)
    {
        // XboxInternals throws strings, which GoogleTest cannot print
        throw std::runtime_error("building the test profile failed: " + std::string(error.what()));
    }
}

TestProfilePackage::~TestProfilePackage()
{
    open.reset();
}

void TestProfilePackage::build()
{
    // the gamercard settings the fixture's dashboard GPD lacks
    {
        DashboardGpd dashboard(Utils::PathToUtf8(gpds.dashboardPath()));
        AddStringSetting(dashboard, dashboard.motto, SettingIDs::GamercardMotto, spec.motto);
        if (spec.region != 0)
            AddInt32Setting(dashboard, dashboard.gamercardRegion, SettingIDs::GamercardRegion, spec.region);
        dashboard.Close();
    }

    // Account deletes the file it works on when it is destroyed, so the
    // encrypted result is copied out first.
    const fs::path accountPath = gpds.root() / "Account";
    const fs::path workPath = gpds.root() / "Account.work";
    WriteZeros(workPath, kAccountSize);
    {
        Account account(Utils::PathToUtf8(workPath), false);
        account.SetGamertag(spec.gamertag);
        account.SetLiveEnabled(spec.liveEnabled);
        if (spec.liveEnabled)
            account.SetOnlineServiceProvider(spec.serviceProvider);
        account.SetXUID(spec.xuid);
        account.Save(spec.consoleType);
        fs::copy_file(workPath, accountPath, fs::copy_options::overwrite_existing);
    }

    bool hasAwards = false;
    for (const GameSpec &game : spec.games)
        hasAwards = hasAwards || !game.awards.empty();

    const fs::path pecPath = gpds.root() / "PEC";
    if (hasAwards)
    {
        StfsPackage pec(Utils::PathToUtf8(pecPath), StfsPackageFlags::Create | StfsPackageFlags::PEC);
        pec.metaData->certificate.ownerConsoleType = spec.consoleType;
        for (size_t i = 0; i < spec.games.size(); i++)
        {
            const std::string name = GpdName(spec.games[i].titleId);
            if (!spec.games[i].awards.empty() && !spec.leaveOutOfPec.count(name))
                pec.InjectFile(Utils::PathToUtf8(gpds.awardPath(i)), name);
        }
        pec.metaData->WriteMetaData();
    }

    StfsPackage profile(Utils::PathToUtf8(profilePath), StfsPackageFlags::Create);
    profile.metaData->contentType = spec.contentType;
    profile.metaData->certificate.ownerConsoleType = spec.consoleType;
    profile.metaData->thumbnailImage = spec.gamerPicture;
    profile.metaData->thumbnailImageSize = static_cast<u32>(spec.gamerPicture.size());

    auto inject = [&](const fs::path &file, const std::string &name)
    {
        if (!spec.leaveOut.count(name))
            profile.InjectFile(Utils::PathToUtf8(file), name);
    };
    inject(accountPath, "Account");
    inject(gpds.dashboardPath(), "FFFE07D1.gpd");
    for (size_t i = 0; i < spec.games.size(); i++)
        inject(gpds.gamePath(i), GpdName(spec.games[i].titleId));
    if (hasAwards)
        inject(pecPath, "PEC");
    profile.metaData->WriteMetaData();
}

StfsPackage &TestProfilePackage::package()
{
    if (!open)
        open = std::make_unique<StfsPackage>(Utils::PathToUtf8(profilePath));
    return *open;
}

void TestProfilePackage::closePackage()
{
    open.reset();
}

bool TestProfilePackage::contains(const std::string &name)
{
    closePackage();
    StfsPackage profile(Utils::PathToUtf8(profilePath));
    return profile.FileExists(name);
}

fs::path TestProfilePackage::extract(const std::string &name)
{
    closePackage();
    const fs::path out = gpds.root() / ("extracted" + std::to_string(extracted++));
    StfsPackage profile(Utils::PathToUtf8(profilePath));
    profile.ExtractFile(name, Utils::PathToUtf8(out));
    return out;
}

fs::path TestProfilePackage::extractFromPec(const std::string &name)
{
    const fs::path pecPath = extract("PEC");
    const fs::path out = gpds.root() / ("extracted" + std::to_string(extracted++));
    StfsPackage pec(Utils::PathToUtf8(pecPath), StfsPackageFlags::PEC);
    pec.ExtractFile(name, Utils::PathToUtf8(out));
    return out;
}

std::unique_ptr<Account> TestProfilePackage::account(ConsoleType type)
{
    return std::make_unique<Account>(Utils::PathToUtf8(extract("Account")), true, type);
}

std::unique_ptr<DashboardGpd> TestProfilePackage::dashboard()
{
    return std::make_unique<DashboardGpd>(Utils::PathToUtf8(extract("FFFE07D1.gpd")));
}

std::unique_ptr<GameGpd> TestProfilePackage::gameGpd(u32 titleId)
{
    return std::make_unique<GameGpd>(Utils::PathToUtf8(extract(GpdName(titleId))));
}

std::unique_ptr<AvatarAwardGpd> TestProfilePackage::awardGpd(u32 titleId)
{
    return std::make_unique<AvatarAwardGpd>(Utils::PathToUtf8(extractFromPec(GpdName(titleId))));
}

} // namespace VelocityTest
