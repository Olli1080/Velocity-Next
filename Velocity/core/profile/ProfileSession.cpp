#include "profile/ProfileSession.h"

#include "profile/Gamercard.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <random>
#include <system_error>

namespace fs = std::filesystem;

namespace ProfileEditing
{

namespace
{
    constexpr const char *kDashboardGpd = "FFFE07D1.gpd";
    constexpr const char *kAccount = "Account";
    constexpr const char *kPec = "PEC";

    // FileIO and StfsPackage take UTF-8 paths.
    std::string Utf8(const fs::path &path)
    {
        const std::u8string text = path.u8string();
        return std::string(text.begin(), text.end());
    }

    std::string HexTitleId(u32 titleId)
    {
        char text[9];
        std::snprintf(text, sizeof(text), "%X", titleId);
        return text;
    }

    std::string GpdName(u32 titleId)
    {
        return HexTitleId(titleId) + ".gpd";
    }

    fs::path CreateTempDirectory(const fs::path &root)
    {
        const fs::path base = root.empty() ? fs::temp_directory_path() : root;
        std::random_device random;
        for (int attempt = 0; attempt < 16; ++attempt)
        {
            char name[32];
            std::snprintf(name, sizeof(name), "velocity-profile-%08X%08X", random(), random());
            fs::path path = base / name;
            std::error_code error;
            if (fs::create_directory(path, error))
                return path;
        }
        throw ProfileOpenError{"Error",
                "An error has occurred while loading the profile.\n\n"
                "Couldn't create a temporary directory in \"" + Utf8(base) + "\"."};
    }

    // What an exception from XboxInternals says.
    std::string Describe(std::exception_ptr error)
    {
        try
        {
            std::rethrow_exception(error);
        }
        catch (const std::string &message)
        {
            return message;
        }
        catch (const std::exception &e)
        {
            return e.what();
        }
        catch (...)
        {
            return "Unknown error.";
        }
    }
}

ProfileSession::TempDirectory::~TempDirectory()
{
    std::error_code error;
    if (!path.empty())
        fs::remove_all(path, error);
}

ProfileSession::ProfileSession(StfsPackage &profile, Options options) :
    package(profile), options(std::move(options))
{
    if (package.metaData->contentType != Profile)
        throw ProfileOpenError{"Invalid Package", "Package opened isn't a profile.\n"};
    if (!package.FileExists(kDashboardGpd))
        throw ProfileOpenError{"File Not Found", "Dashboard Gpd, FFFE07D1.gpd, wasn't found.\n"};
    if (!package.FileExists(kAccount))
        throw ProfileOpenError{"File Not Found", "The Account file wasn't found.\n"};

    temp.path = CreateTempDirectory(this->options.tempRoot);

    try
    {
        open();
        openGames();
        openPec();
    }
    catch (const ProfileOpenError &)
    {
        throw;
    }
    catch (...)
    {
        throw ProfileOpenError{"Error",
                "An error has occurred while loading the profile.\n\n" + Describe(std::current_exception())};
    }

    // in the order the upload has always used (by title ID text)
    std::sort(copies.begin(), copies.end(), [](const UploadCopy &a, const UploadCopy &b)
    {
        return a.titleId < b.titleId;
    });
}

ProfileSession::~ProfileSession()
{
    if (dashboardGpd)
        dashboardGpd->Close();
}

std::string ProfileSession::extract(StfsPackage &from, const std::string &name)
{
    const std::string path = Utf8(temp.path / std::to_string(nextTempName++));
    from.ExtractFile(name, path);
    return path;
}

std::string ProfileSession::keepCopy(const std::string &path)
{
    if (!options.keepUploadCopies)
        return {};

    const std::string copy = path + "_C";
    std::error_code error;
    fs::copy_file(fs::path(std::u8string(path.begin(), path.end())),
                  fs::path(std::u8string(copy.begin(), copy.end())),
                  fs::copy_options::overwrite_existing, error);
    return error ? std::string() : copy;
}

void ProfileSession::open()
{
    accountPath = extract(package, kAccount);
    accountFile = std::make_unique<Account>(accountPath, true,
            package.metaData->certificate.ownerConsoleType);

    dashboardPath = extract(package, kDashboardGpd);
    dashboardGpd = std::make_unique<DashboardGpd>(dashboardPath);
    EnsureGamercardSettings(*dashboardGpd);
    profileTitles.dashboard = dashboardGpd.get();
}

void ProfileSession::openGames()
{
    for (TitleEntry &title : dashboardGpd->gamesPlayed)
    {
        // a game without achievements or awards has nothing to edit
        if (title.achievementCount == 0 && title.avatarAwardCount == 0)
            continue;

        const std::string gpdName = GpdName(title.titleID);
        if (!package.FileExists(gpdName))
            throw ProfileOpenError{"File Not Found", "Couldn't find file \"" + gpdName + "\"."};

        std::string tempPath;
        try
        {
            tempPath = extract(package, gpdName);
        }
        catch (...)
        {
            throw ProfileOpenError{"Error", "An error has occurred while loading the profile.\n\n" +
                    Describe(std::current_exception())};
        }

        UploadCopy copy{HexTitleId(title.titleID), keepCopy(tempPath), {}};

        GameGpd *gpd = nullptr;
        try
        {
            gameGpds.push_back(std::make_unique<GameGpd>(tempPath));
            gpd = gameGpds.back().get();
        }
        catch (...)
        {
            throw ProfileOpenError{"File Load Error", "Error loading game Gpd, '" + gpdName + "'.\n\n" +
                    Describe(std::current_exception())};
        }

        if (title.achievementCount != 0)
            profileTitles.games.push_back({gpd, &title, false, tempPath, gpdName});
        if (title.avatarAwardCount != 0)
            profileTitles.awardGames.push_back({gpd, &title, nullptr, false, {}, {}});

        copies.push_back(std::move(copy));
    }
}

void ProfileSession::openPec()
{
    if (!package.FileExists(kPec))
    {
        if (!profileTitles.awardGames.empty())
            throw ProfileOpenError{"File Not Found",
                    "Games have been found with avatar awards, but no PEC file exists.\n"};
        return;
    }

    try
    {
        pecPath = extract(package, kPec);
    }
    catch (...)
    {
        throw ProfileOpenError{"Error", "An error has occurred while extracting the PEC.\n\n" +
                Describe(std::current_exception())};
    }

    try
    {
        pecPackage = std::make_unique<StfsPackage>(pecPath, StfsPackagePEC);
    }
    catch (...)
    {
        throw ProfileOpenError{"File Load Error", "Error loading PEC file.\n\n" +
                Describe(std::current_exception())};
    }

    for (AwardTitle &awardGame : profileTitles.awardGames)
    {
        const std::string gpdName = GpdName(awardGame.title->titleID);
        if (!pecPackage->FileExists(gpdName))
            throw ProfileOpenError{"File Not Found",
                    "Avatar Award Gpd '" + gpdName + "' was not found in the PEC.\n"};

        std::string tempPath;
        try
        {
            tempPath = extract(*pecPackage, gpdName);
        }
        catch (...)
        {
            throw ProfileOpenError{"Error", "An error has occurred while extracting the PEC.\n\n" +
                    Describe(std::current_exception())};
        }

        const std::string titleId = HexTitleId(awardGame.title->titleID);
        for (UploadCopy &copy : copies)
            if (copy.titleId == titleId)
                copy.awardGpd = keepCopy(tempPath);

        try
        {
            awardGpds.push_back(std::make_unique<AvatarAwardGpd>(tempPath));
        }
        catch (...)
        {
            throw ProfileOpenError{"File Load Error", "Error loading the Avatar Award Gpd '" + gpdName +
                    "'.\n\n" + Describe(std::current_exception())};
        }

        awardGame.gpd = awardGpds.back().get();
        awardGame.tempPath = tempPath;
        awardGame.gpdName = gpdName;
    }
}

ConsoleType ProfileSession::consoleType() const
{
    return package.metaData->certificate.ownerConsoleType;
}

void ProfileSession::setConsoleType(ConsoleType type)
{
    auto apply = [type](StfsPackage &target)
    {
        target.metaData->certificate.ownerConsoleType = type;
        if (type == Retail)
            target.metaData->certificate.consoleTypeFlags = static_cast<ConsoleTypeFlags>(0);
    };

    apply(package);
    if (pecPackage)
        apply(*pecPackage);
}

void ProfileSession::extractGameGpd(u32 titleId, const std::string &path)
{
    package.ExtractFile(GpdName(titleId), path);
}

void ProfileSession::extractAwardGpd(u32 titleId, const std::string &path)
{
    if (!pecPackage)
        throw std::string("The profile has no PEC.\n");
    pecPackage->ExtractFile(GpdName(titleId), path);
}

SaveReport ProfileSession::save(const std::string &kvPath)
{
    if (saved)
        throw std::string("The profile has already been saved.\n");
    saved = true;

    SaveReport report;
    const bool resign = !kvPath.empty();

    // the avatar award GPDs go into the PEC, which goes into the profile once
    // it is signed again (or there is no keyvault to sign it with)
    if (pecPackage)
    {
        for (const AwardTitle &awardGame : profileTitles.awardGames)
            if (awardGame.modified)
                pecPackage->ReplaceFile(awardGame.tempPath, awardGame.gpdName);

        pecPackage->metaData->WriteMetaData();

        bool pecResigned = true;
        if (resign)
        {
            try
            {
                pecPackage->Resign(kvPath);
            }
            catch (...)
            {
                report.errors.push_back("The avatar award package could not be resigned.\n\n" +
                        Describe(std::current_exception()));
                pecResigned = false;
            }
        }

        // closes the file, so it can be read back into the profile
        pecPackage.reset();

        if (pecResigned)
            package.ReplaceFile(pecPath, kPec);
    }

    for (const GameTitle &game : profileTitles.games)
        if (game.modified)
            package.ReplaceFile(game.tempPath, game.gpdName);

    accountFile->Save(consoleType());
    package.ReplaceFile(accountPath, kAccount);

    package.ReplaceFile(dashboardPath, kDashboardGpd);

    // ReplaceFile keeps the hash tables in step; no Rehash needed
    package.metaData->WriteMetaData();
    if (resign)
    {
        try
        {
            package.Resign(kvPath);
        }
        catch (...)
        {
            report.errors.push_back("The profile could not be resigned.\n\n" +
                    Describe(std::current_exception()));
        }
    }

    report.resigned = resign && report.errors.empty();
    return report;
}

} // namespace ProfileEditing
