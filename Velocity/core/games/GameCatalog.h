#ifndef VELOCITY_CORE_GAMES_GAMECATALOG_H
#define VELOCITY_CORE_GAMES_GAMECATALOG_H

// The online game listing of the game adder (gameadder.json) and the names
// and addresses that go with a title.

#include <XboxInternals/Gpd/XdbfDefinitions.h>

#include <QByteArray>
#include <QString>

#include <ctime>
#include <optional>
#include <string>
#include <vector>

namespace GameAdding
{

// The games of the listing that are not in `played` yet, as title entries
// for the dashboard GPD, last played at `lastPlayed`. Entries without a valid
// title ID are left out; nullopt if the listing can't be read at all.
std::optional<std::vector<TitleEntry>> ParseGameListing(const QByteArray &json,
        const std::vector<TitleEntry> &played, std::time_t lastPlayed);

// "4D5307E6", as GPD names and the listing write title IDs.
std::string TitleIdText(u32 titleId);

// "4D5307E6.gpd": a game's GPD in a profile and its award GPD in the PEC.
std::string GpdName(u32 titleId);

// The game's tile on Xbox Live, also stored as image 0x8000 of its GPD.
std::string TileUrl(u32 titleId);

// Whether a download of TileUrl() returned an image and not the server's
// "File not found." page.
bool IsTile(const QByteArray &download);

// Whether `name` contains `search`, without regard to case.
bool MatchesSearch(const std::wstring &name, const QString &search);

} // namespace GameAdding

#endif // VELOCITY_CORE_GAMES_GAMECATALOG_H
