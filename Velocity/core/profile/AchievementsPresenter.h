#ifndef VELOCITY_CORE_PROFILE_ACHIEVEMENTSPRESENTER_H
#define VELOCITY_CORE_PROFILE_ACHIEVEMENTSPRESENTER_H

#include "profile/ProfileTitles.h"

#include <XboxInternals/FileTime.h>

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

#include <functional>

class IUserPrompt;

namespace ProfileEditing
{

struct AchievementRow
{
    QString name;
    UnlockState state = UnlockState::Locked;
    u32 gamerscore = 0;
};

struct GameSummary
{
    QString name;
    QString titleId;            // upper-case hex
    QDateTime lastPlayed;       // invalid: never played
    u32 achievementsUnlocked = 0;
    u32 achievementCount = 0;
    u32 gamerscoreUnlocked = 0;
    u32 totalGamerscore = 0;
};

struct AchievementDetails
{
    QString name;
    QString lockedDescription;
    QString unlockedDescription;
    QString type;
    u32 gamerscore = 0;
    UnlockState state = UnlockState::Locked;
    QDateTime unlockTime;
    QByteArray thumbnail;       // image data from the GPD; empty: none
};

// The achievements tab of the profile editor, as the presenter sees it.
class IAchievementsView
{
public:
    virtual ~IAchievementsView() = default;

    // Replaces the achievement list and selects the first row, without
    // reporting that selection back.
    virtual void showAchievements(const QList<AchievementRow> &rows) = 0;
    virtual void appendAchievement(const AchievementRow &row) = 0;
    virtual void setAchievementState(int row, UnlockState state) = 0;

    virtual void showGameSummary(const GameSummary &summary) = 0;
    virtual void requestGameBoxArt(const QString &url) = 0;

    // Shows the details without reporting the state or time back as edits.
    virtual void showAchievementDetails(const AchievementDetails &details) = 0;
    virtual void showAchievementUnlockTime(const QDateTime &time, bool editable) = 0;

    // The gamercard's total gamerscore.
    virtual void showGamerscore(u32 gamerscore) = 0;
};

// The achievements tab: selection, state and time edits, "Unlock All" and new
// achievements. It works on the games in `titles`, which outlive it.
class AchievementsPresenter
{
public:
    using Clock = std::function<FileTimePoint()>;

    AchievementsPresenter(ProfileTitles &titles, IAchievementsView &view, IUserPrompt &prompt,
            Clock clock = {});

    int currentGame() const { return gameIndex; }
    int currentAchievement() const { return achievementIndex; }

    // View events.
    void selectGame(int index);
    void selectAchievement(int index);
    void changeState(UnlockState state);
    void changeUnlockTime(const QDateTime &time);
    void unlockAllInGame();     // asks first
    void addAchievement(const AchievementEntry &entry, const QByteArray &png);

    // "Unlock Everything": every game without asking; `progress` runs after
    // each game with the number done so far.
    void unlockAllGames(const std::function<void(int done)> &progress = {});

private:
    GameTitle *current();
    AchievementRow rowFor(const AchievementEntry &entry) const;
    void showSummary(const GameTitle &game);
    void showDetails(GameTitle &game, size_t index);
    void reportError(const QString &action, const std::string &error);

    ProfileTitles &titles;
    IAchievementsView &view;
    IUserPrompt &prompt;
    Clock clock;
    int gameIndex = -1;
    int achievementIndex = -1;
};

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_ACHIEVEMENTSPRESENTER_H
