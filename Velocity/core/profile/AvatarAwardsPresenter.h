#ifndef VELOCITY_CORE_PROFILE_AVATARAWARDSPRESENTER_H
#define VELOCITY_CORE_PROFILE_AVATARAWARDSPRESENTER_H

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

struct AwardRow
{
    QString name;
    QString gender;
    UnlockState state = UnlockState::Locked;
};

struct AwardGameSummary
{
    QString name;
    QString titleId;            // upper-case hex
    QDateTime lastPlayed;       // invalid: never played
    u32 awardsEarned = 0;
    u32 awardCount = 0;
};

struct AwardDetails
{
    QString name;
    QString lockedDescription;
    QString unlockedDescription;
    QString type;               // empty: unknown subcategory
    QString gender;
    bool secret = false;
    UnlockState state = UnlockState::Locked;
    QDateTime unlockTime;
};

// The avatar awards tab of the profile editor, as the presenter sees it.
class IAvatarAwardsView
{
public:
    virtual ~IAvatarAwardsView() = default;

    // Replaces the award list and selects the first row, without reporting that
    // selection back.
    virtual void showAwards(const QList<AwardRow> &rows) = 0;
    virtual void setAwardState(int row, UnlockState state) = 0;

    virtual void showAwardGameSummary(const AwardGameSummary &summary) = 0;
    virtual void requestAwardGameBoxArt(const QString &url) = 0;

    // Shows the details without reporting the state or time back as edits.
    virtual void showAwardDetails(const AwardDetails &details) = 0;
    virtual void showAwardUnlockTime(const QDateTime &time, bool editable) = 0;

    // Downloads the award image; the view passes it back to awardImageLoaded()
    // with the same title and image ID.
    virtual void requestAwardImage(const QString &url, u32 titleId, u32 imageId) = 0;
};

// The avatar awards tab: selection, state and time edits and "Unlock All".
// It works on the games in `titles`, which outlive it.
class AvatarAwardsPresenter
{
public:
    using Clock = std::function<FileTimePoint()>;

    AvatarAwardsPresenter(ProfileTitles &titles, IAvatarAwardsView &view, IUserPrompt &prompt,
            Clock clock = {});

    int currentGame() const { return gameIndex; }
    int currentAward() const { return awardIndex; }

    // View events.
    void selectGame(int index);
    void selectAward(int index);
    void changeState(UnlockState state);
    void changeUnlockTime(const QDateTime &time);
    void unlockAllInGame();     // asks first

    // A downloaded award image as PNG, ready to store. The game GPD keeps a
    // copy so the dashboard can show the award offline.
    void awardImageLoaded(u32 titleId, u32 imageId, const QByteArray &png);

    // "Unlock Everything": every game without asking; `progress` runs after
    // each game with the number done so far.
    void unlockAllGames(const std::function<void(int done)> &progress = {});

private:
    AwardTitle *current();
    void showSummary(const AwardTitle &game);
    void showDetails(AwardTitle &game, size_t index);
    void reportError(const QString &action, const std::string &error);

    ProfileTitles &titles;
    IAvatarAwardsView &view;
    IUserPrompt &prompt;
    Clock clock;
    int gameIndex = -1;
    int awardIndex = -1;
};

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_AVATARAWARDSPRESENTER_H
