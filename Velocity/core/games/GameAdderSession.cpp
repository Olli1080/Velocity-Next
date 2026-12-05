#include "games/GameAdderSession.h"

#include "games/GameCatalog.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/GameGpd.h>
#include <XboxInternals/Utils.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <system_error>

using namespace XboxInternals;

namespace fs = std::filesystem;

namespace GameAdding
{

namespace
{
    constexpr const char *kDashboardGpd = "FFFE07D1.gpd";
    constexpr const char *kPec = "PEC";
    constexpr u64 kTileImage = 0x8000;

    std::string Describe(std::exception_ptr error)
    {
        std::string text;
        try
        {
            std::rethrow_exception(error);
        }
        catch (const std::exception &e)
        {
            text = e.what();
        }
        catch (...)
        {
            text = "Unknown error.";
        }

        while (!text.empty() && (text.back() == '\n' || text.back() == ' '))
            text.pop_back();
        return text;
    }

    void Remove(const std::string &path)
    {
        if (path.empty())
            return;
        std::error_code error;
        fs::remove(Utils::Utf8ToPath(path), error);
    }

    void Store(StfsPackage &package, const std::string &localPath, const std::string &name)
    {
        if (package.FileExists(name, false))
            package.ReplaceFile(localPath, name);
        else
            package.InjectFile(localPath, name);
    }
}

GameAdderSession::GameAdderSession(StfsPackage &profile, const fs::path &tempRoot) :
    profile(profile), temp(tempRoot, "velocity-games")
{
    dashboardPath = temp.newFile();
    pecPath = temp.newFile();

    try
    {
        profile.ExtractFile(kDashboardGpd, dashboardPath);
        dashboard = std::make_unique<DashboardGpd>(dashboardPath);
    }
    catch (...)
    {
        throw XboxInternals::Error(Describe(std::current_exception()));
    }
}

GameAdderSession::~GameAdderSession()
{
    // closed before the temporary directory goes
    try
    {
        if (dashboard)
            dashboard->Close();
    }
    catch (...)
    {
    }
    try
    {
        if (pec)
            pec->Close();
    }
    catch (...)
    {
    }
    dashboard.reset();
    pec.reset();
}

bool GameAdderSession::hasGame(u32 titleId) const
{
    return profile.FileExists(GpdName(titleId), false);
}

ConsoleType GameAdderSession::consoleType() const
{
    return profile.metaData->certificate.ownerConsoleType;
}

bool GameAdderSession::openPec()
{
    if (pec)
        return true;

    try
    {
        StfsPackageFlags flags = StfsPackageFlags::PEC;
        bool usable = true;
        if (!profile.FileExists(kPec, false))
        {
            flags |= StfsPackageFlags::Create;
        }
        else if (profile.GetFileEntry(kPec, false, nullptr, false).blocksForFile < 3)
        {
            flags |= StfsPackageFlags::Create;
            usable = false;
        }
        else
        {
            profile.ExtractFile(kPec, pecPath);
        }

        pec = std::make_unique<StfsPackage>(pecPath, flags);
        return usable;
    }
    catch (...)
    {
        pec.reset();
        throw XboxInternals::Error(Describe(std::current_exception()));
    }
}

void GameAdderSession::ensureTitlesPlayedSetting()
{
    if (dashboard->gamePlayedCount.entry.type != EntryType::Undefined)
        return;
    dashboard->gamePlayedCount.type = SettingEntryType::Int32;
    dashboard->gamePlayedCount.int32 = 0;
    dashboard->CreateSettingEntry(&dashboard->gamePlayedCount, SettingIDs::GamercardTitlesPlayed);
}

std::string GameAdderSession::add(const DownloadedGame &game)
{
    const std::string name = GpdName(game.title.titleID);
    const std::string awardBackup = game.awardGpd.empty() ? std::string() : temp.newFile();
    bool awardInjected = false;
    bool awardReplaced = false;
    std::string failure;

    try
    {
        if (finished)
            throw XboxInternals::Error("The games have been written already.");

        // 1. the award into the temporary PEC first: undoing it touches nothing in the profile
        if (!game.awardGpd.empty())
        {
            if (!pec)
                throw XboxInternals::Error("The avatar award container (PEC) is not open.");
            if (pec->FileExists(name, false))
            {
                pec->ExtractFile(name, awardBackup);
                pec->ReplaceFile(game.awardGpd, name);
                awardReplaced = true;
            }
            else
            {
                pec->InjectFile(game.awardGpd, name);
                awardInjected = true;
            }
        }

        // 2. the game GPD, replaced in place
        Store(profile, game.gameGpd, name);

        // 3. one dashboard title entry per title; the count grows for a new title only
        ensureTitlesPlayedSetting();
        auto existing = std::find_if(dashboard->gamesPlayed.begin(), dashboard->gamesPlayed.end(),
                [&](const TitleEntry &title) { return title.titleID == game.title.titleID; });
        if (existing != dashboard->gamesPlayed.end())
        {
            TitleEntry old = *existing;
            dashboard->DeleteTitleEntry(&old);
        }
        else
        {
            dashboard->gamePlayedCount.int32++;
        }
        TitleEntry title = game.title;
        dashboard->CreateTitleEntry(&title);
        addedCount++;
    }
    catch (...)
    {
        failure = Describe(std::current_exception());
        try
        {
            if (awardInjected)
                pec->RemoveFile(name);
            else if (awardReplaced)
                pec->ReplaceFile(awardBackup, name);
        }
        catch (...)
        {
        }
    }

    Discard(game);
    Remove(awardBackup);
    return failure;
}

FinishReport GameAdderSession::finish(const std::string &kvPath)
{
    FinishReport report;
    if (finished)
    {
        report.problems.push_back("The games have been written already.");
        return report;
    }
    finished = true;

    // 1. the award container: matched to the profile, rehashed and signed
    if (pec)
    {
        try
        {
            std::memcpy(pec->metaData->profileID, profile.metaData->profileID, sizeof(pec->metaData->profileID));
            pec->metaData->enabled = true;
            pec->metaData->WriteMetaData();
            pec->Rehash();
            if (!kvPath.empty())
                pec->Resign(kvPath);
            pec->Close();
            pec.reset();
            Store(profile, pecPath, kPec);
        }
        catch (...)
        {
            report.problems.push_back("Avatar awards (PEC): " + Describe(std::current_exception()));
        }
    }

    // 2. the dashboard GPD last among the contents: it indexes the titles
    try
    {
        if (dashboard->gamePlayedCount.entry.type != EntryType::Undefined)
            dashboard->WriteSettingEntry(dashboard->gamePlayedCount);
        dashboard->Close();
        profile.ReplaceFile(dashboardPath, kDashboardGpd);
    }
    catch (...)
    {
        report.problems.push_back("Dashboard GPD: " + Describe(std::current_exception()));
    }

    // 3. the profile, which every step above changed
    try
    {
        profile.Rehash();
        if (!kvPath.empty())
        {
            profile.Resign(kvPath);
            report.resigned = true;
        }
    }
    catch (...)
    {
        report.problems.push_back("Rehash/resign: " + Describe(std::current_exception()));
    }
    return report;
}

void GameAdderSession::AddTile(const std::string &path, const QByteArray &tile)
{
    GameGpd gpd(path);
    try
    {
        const bool hasTile = std::any_of(gpd.images.begin(), gpd.images.end(),
                [](const ImageEntry &image) { return image.entry.id == kTileImage; });
        if (!hasTile)
        {
            ImageEntry image;
            image.image.assign(reinterpret_cast<const u8 *>(tile.constData()),
                    reinterpret_cast<const u8 *>(tile.constData()) + tile.size());
            image.length = static_cast<u32>(tile.size());
            gpd.StartWriting();
            gpd.CreateImageEntry(&image, kTileImage);
            gpd.StopWriting();
        }
    }
    catch (...)
    {
        gpd.Close();
        throw;
    }
    gpd.Close();
}

void GameAdderSession::Discard(const DownloadedGame &game)
{
    Remove(game.gameGpd);
    Remove(game.awardGpd);
}

} // namespace GameAdding
