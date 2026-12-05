#ifndef VELOCITY_CORE_GAMES_GAMEADDERSESSION_H
#define VELOCITY_CORE_GAMES_GAMEADDERSESSION_H

// Adding downloaded games to a profile: each game's GPD goes into the profile,
// its award GPD into the PEC and its title entry into the dashboard GPD. The
// dashboard GPD and the PEC are worked on as temporary copies, which finish()
// writes back before it rehashes and resigns the profile.

#include "TempDirectory.h"

#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include <QByteArray>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace GameAdding
{

// A downloaded game: its GPD and, for a game with avatar awards, its award
// GPD. The session removes both files once it has used them.
struct DownloadedGame
{
    TitleEntry title;
    std::string gameGpd;
    std::string awardGpd;       // empty: no awards
};

struct FinishReport
{
    bool resigned = false;
    std::vector<std::string> problems;  // steps that failed; the rest was written
};

class GameAdderSession
{
public:
    // Reads the dashboard GPD of `profile`, which must outlive the session.
    // Throws std::string.
    explicit GameAdderSession(StfsPackage &profile, const std::filesystem::path &tempRoot = {});
    ~GameAdderSession();

    GameAdderSession(const GameAdderSession &) = delete;
    GameAdderSession &operator=(const GameAdderSession &) = delete;

    const std::vector<TitleEntry> &played() const { return dashboard->gamesPlayed; }
    // Whether the profile holds the game's GPD already.
    bool hasGame(u32 titleId) const;
    ConsoleType consoleType() const;

    // Opens a copy of the profile's PEC for the award GPDs, or a new one.
    // Returns false if the PEC was unusable (fewer than 3 blocks) and is
    // started over. Throws std::string.
    bool openPec();
    bool pecOpen() const { return pec != nullptr; }

    // Adds a game to the profile, the PEC and the dashboard GPD, replacing a
    // GPD and title entry the profile has already. A failed game is undone in
    // the PEC; returns what went wrong, empty on success.
    std::string add(const DownloadedGame &game);
    int added() const { return addedCount; }

    // Writes the PEC and the dashboard GPD into the profile, then rehashes it
    // and resigns it with the keyvault at `kvPath` (empty: not resigned).
    FinishReport finish(const std::string &kvPath);

    // Stores `tile` as image 0x8000 of the game GPD at `path`, unless the GPD
    // has one. Throws what XboxInternals throws.
    static void AddTile(const std::string &path, const QByteArray &tile);

    // Removes a downloaded game's files.
    static void Discard(const DownloadedGame &game);

private:
    void ensureTitlesPlayedSetting();

    StfsPackage &profile;
    TempDirectory temp;     // before the files in it, so it goes after them
    std::string dashboardPath;
    std::string pecPath;
    std::unique_ptr<DashboardGpd> dashboard;
    std::unique_ptr<StfsPackage> pec;
    int addedCount = 0;
    bool finished = false;
};

} // namespace GameAdding

#endif // VELOCITY_CORE_GAMES_GAMEADDERSESSION_H
