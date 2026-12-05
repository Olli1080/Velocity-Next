#pragma once

// The games of an opened profile as the achievement and avatar award editors see
// them. ProfileEditor loads the GPDs and owns them; the model functions in
// Achievements.h and AvatarAwards.h change them and keep every counter in step.

#include <XboxInternals/Gpd/AvatarAwardGpd.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/GameGpd.h>

#include <string>
#include <vector>

namespace ProfileEditing
{

// The order matches the state combo boxes in the profile editor.
enum class UnlockState
{
    Locked,
    UnlockedOffline,
    UnlockedOnline
};

UnlockState StateFromFlags(XboxInternals::AchievementFlags flags);

// "Locked", "Unlocked Offline" or "Unlocked Online".
const char *StateName(UnlockState state);

// A game with achievements: its GPD in the profile and its title entry in the
// dashboard GPD.
struct GameTitle
{
    XboxInternals::GameGpd *gpd = nullptr;
    XboxInternals::TitleEntry *title = nullptr;
    bool modified = false;      // the GPD has to go back into the profile on save
    std::string tempPath;       // the extracted copy gpd works on
    std::string gpdName;        // the file name inside the profile
};

// A game with avatar awards: its award GPD in the PEC, plus the game GPD that
// holds the award images.
struct AwardTitle
{
    XboxInternals::GameGpd *gameGpd = nullptr;
    XboxInternals::TitleEntry *title = nullptr;
    XboxInternals::AvatarAwardGpd *gpd = nullptr;
    bool modified = false;      // the award GPD has to go back into the PEC on save
    std::string tempPath;
    std::string gpdName;
};

struct ProfileTitles
{
    XboxInternals::DashboardGpd *dashboard = nullptr;
    std::vector<GameTitle> games;
    std::vector<AwardTitle> awardGames;

    GameTitle *game(int index);
    AwardTitle *awardGame(int index);

    // The achievement game with this title ID, or nullptr.
    GameTitle *gameByTitleId(u32 titleId);
};

// A game GPD keeps its file closed between edits; this opens it for the
// lifetime of the object and closes it again even when a write throws.
class GameGpdWriter
{
public:
    explicit GameGpdWriter(XboxInternals::GameGpd &gpd);
    ~GameGpdWriter();

    GameGpdWriter(const GameGpdWriter &) = delete;
    GameGpdWriter &operator=(const GameGpdWriter &) = delete;

private:
    XboxInternals::GameGpd &gpd;
};

} // namespace ProfileEditing
