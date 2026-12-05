#pragma once

// An opened profile package: its Account, dashboard GPD, game GPDs and, when
// the profile has avatar awards, the PEC with its award GPDs. Everything is
// extracted to a temporary directory on open and written back by save().

#include "TempDirectory.h"
#include "profile/ProfileTitles.h"

#include <XboxInternals/Account/Account.h>
#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ProfileEditing
{

// Why a profile could not be opened, worded for a message box: what() is the
// message, `title` the box's title.
struct ProfileOpenError : XboxInternals::Error
{
    ProfileOpenError(std::string title, const std::string &message) :
        XboxInternals::Error(message), title(std::move(title))
    {
    }

    std::string title;
};

// Copies of a game's GPDs for the anonymous GPD upload; empty paths when the
// copies are not kept.
struct UploadCopy
{
    std::string titleId;        // upper-case hex
    std::string gameGpd;
    std::string awardGpd;
};

struct SaveReport
{
    bool resigned = false;
    std::vector<std::string> errors;    // resigning failed; the rest was saved
};

class ProfileSession
{
public:
    struct Options
    {
        // Keep a copy of every GPD as it was before editing (for GpdUploader).
        bool keepUploadCopies = false;
        // Where the temporary directory goes; empty: the system's.
        std::filesystem::path tempRoot;
    };

    // Opens `profile`, which must outlive the session. Throws ProfileOpenError.
    ProfileSession(XboxInternals::StfsPackage &profile, Options options);
    ~ProfileSession();

    ProfileSession(const ProfileSession &) = delete;
    ProfileSession &operator=(const ProfileSession &) = delete;

    XboxInternals::StfsPackage &profile() { return package; }
    XboxInternals::StfsPackage *pec() { return pecPackage.get(); }
    XboxInternals::Account &account() { return *accountFile; }
    XboxInternals::DashboardGpd &dashboard() { return *dashboardGpd; }
    ProfileTitles &titles() { return profileTitles; }
    const std::vector<UploadCopy> &uploadCopies() const { return copies; }

    XboxInternals::ConsoleType consoleType() const;
    // The console type the profile (and PEC) are signed and the account is
    // encrypted for on save.
    void setConsoleType(XboxInternals::ConsoleType type);

    // Copies a game's GPD (from the profile) or award GPD (from the PEC), as
    // stored in the package, to `path`.
    void extractGameGpd(u32 titleId, const std::string &path);
    void extractAwardGpd(u32 titleId, const std::string &path);

    // Writes every changed GPD, the PEC, the account and the dashboard GPD
    // back into the profile and resigns it with the keyvault at `kvPath`
    // (empty: not resigned). A session can be saved once; errors other than
    // failed resigning are thrown as std::string.
    SaveReport save(const std::string &kvPath);
    bool isSaved() const { return saved; }

private:
    std::string extract(XboxInternals::StfsPackage &from, const std::string &name);
    void open();
    void openGames();
    void openPec();
    std::string keepCopy(const std::string &path);

    // first, so it is removed after every file in it is closed
    std::optional<TempDirectory> temp;
    XboxInternals::StfsPackage &package;
    Options options;
    std::unique_ptr<XboxInternals::Account> accountFile;
    std::unique_ptr<XboxInternals::DashboardGpd> dashboardGpd;
    std::vector<std::unique_ptr<XboxInternals::GameGpd>> gameGpds;
    std::vector<std::unique_ptr<XboxInternals::AvatarAwardGpd>> awardGpds;
    std::unique_ptr<XboxInternals::StfsPackage> pecPackage;
    ProfileTitles profileTitles;
    std::vector<UploadCopy> copies;
    std::string accountPath;
    std::string dashboardPath;
    std::string pecPath;
    bool saved = false;
};

} // namespace ProfileEditing
