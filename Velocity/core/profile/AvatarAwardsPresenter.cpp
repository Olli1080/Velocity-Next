#include "profile/AvatarAwardsPresenter.h"

#include <XboxInternals/Error.h>

#include "profile/AvatarAwards.h"
#include "UserPrompt.h"
#include "DateTime.h"

#include <exception>

using namespace XboxInternals;

namespace ProfileEditing
{

namespace
{
    // The avatar award tab has always shown this last-played time as "N/A"
    // (the achievement tab uses 0); where the value comes from is unknown.
    constexpr std::chrono::sys_seconds kAwardNeverPlayed{ std::chrono::seconds(0x67D6CA80) };

    // The edit box shows 1970 for no time, as it always has.
    QDateTime UnlockTime(const std::optional<FileTimePoint> &time)
    {
        return ToQDateTime(time.value_or(FileTimePoint{}));
    }

    QString GenderName(AvatarAwardData &award)
    {
        try
        {
            return QString::fromStdString(XdbfHelpers::AssetGenderToString(
                    AvatarAwardGpd::GetAssetGender(&award)));
        }
        catch (const XboxInternals::Error &)
        {
            return QStringLiteral("Unknown");     // gender bits 0: not a valid award
        }
    }
}

AvatarAwardsPresenter::AvatarAwardsPresenter(ProfileTitles &titles, IAvatarAwardsView &view,
        IUserPrompt &prompt, Clock clock) :
    titles(titles), view(view), prompt(prompt), clock(clock ? std::move(clock) : Clock(XboxInternals::FileTimeNow))
{
}

AwardTitle *AvatarAwardsPresenter::current()
{
    AwardTitle *game = titles.awardGame(gameIndex);
    return (game != nullptr && game->gpd != nullptr && game->title != nullptr) ? game : nullptr;
}

void AvatarAwardsPresenter::selectGame(int index)
{
    gameIndex = index;
    awardIndex = -1;

    AwardTitle *game = current();
    if (game == nullptr)
        return;

    QList<AwardRow> rows;
    for (AvatarAwardData &award : game->gpd->avatarAwards)
        rows.append({ QString::fromStdWString(award.name).remove('\n'), GenderName(award),
                      StateFromFlags(award.flags) });
    view.showAwards(rows);

    showSummary(*game);
    view.requestAwardGameBoxArt(QString::fromStdString(DashboardGpd::GetSmallBoxArtURL(game->title)));

    if (!rows.isEmpty())
        selectAward(0);
}

void AvatarAwardsPresenter::selectAward(int index)
{
    AwardTitle *game = current();
    if (game == nullptr || index < 0 || static_cast<size_t>(index) >= game->gpd->avatarAwards.size())
        return;

    awardIndex = index;
    showDetails(*game, static_cast<size_t>(index));
}

void AvatarAwardsPresenter::showSummary(const AwardTitle &game)
{
    const TitleEntry &title = *game.title;
    AwardGameSummary summary;
    summary.name = QString::fromStdWString(title.gameName);
    summary.titleId = QString::number(title.titleID, 16).toUpper();
    if (title.lastPlayed != kAwardNeverPlayed)
        summary.lastPlayed = ToQDateTime(title.lastPlayed);
    summary.awardsEarned = title.avatarAwardsEarned;
    summary.awardCount = title.avatarAwardCount;
    view.showAwardGameSummary(summary);
}

void AvatarAwardsPresenter::showDetails(AwardTitle &game, size_t index)
{
    AvatarAwardData &award = game.gpd->avatarAwards[index];

    AwardDetails details;
    details.name = QString::fromStdWString(award.name);
    details.lockedDescription = QString::fromStdWString(award.lockedDescription);
    details.unlockedDescription = QString::fromStdWString(award.unlockedDescription);
    try
    {
        details.type = QString::fromStdString(XdbfHelpers::AssetSubcategoryToString(award.subcategory));
    }
    catch (...)
    {
        // Unknown subcategory: the view shows "Unknown".
    }
    details.gender = GenderName(award);
    details.secret = (XboxInternals::ToUnderlying(award.flags) & 0xFFFF) == 0;
    details.state = StateFromFlags(award.flags);
    details.unlockTime = UnlockTime(award.unlockTime);

    view.showAwardDetails(details);
    view.showAwardUnlockTime(details.unlockTime, details.state == UnlockState::UnlockedOnline);
    view.requestAwardImage(QString::fromStdString(AvatarAwardGpd::GetLargeAwardImageURL(&award)),
            award.titleID, award.imageID);
}

void AvatarAwardsPresenter::changeState(UnlockState state)
{
    AwardTitle *game = current();
    if (game == nullptr || awardIndex < 0)
        return;

    const size_t index = static_cast<size_t>(awardIndex);
    AvatarAwardData &award = game->gpd->avatarAwards[index];
    if (StateFromFlags(award.flags) == state)
        return;

    try
    {
        SetAvatarAwardState(*titles.dashboard, *game, index, state, clock());
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("updating the avatar award", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("updating the avatar award", error.what());
        return;
    }

    view.setAwardState(awardIndex, StateFromFlags(award.flags));
    view.showAwardUnlockTime(UnlockTime(award.unlockTime),
            state == UnlockState::UnlockedOnline);
    showSummary(*game);
    prompt.showStatus("Updated " + QString::fromStdWString(award.name));
}

void AvatarAwardsPresenter::changeUnlockTime(const QDateTime &time)
{
    AwardTitle *game = current();
    if (game == nullptr || awardIndex < 0 || !time.isValid())
        return;

    const size_t index = static_cast<size_t>(awardIndex);
    // The view shows times to the millisecond, and 1970 for none: a time it
    // only echoes back is not an edit.
    if (time == UnlockTime(game->gpd->avatarAwards[index].unlockTime))
        return;
    try
    {
        if (!SetAvatarAwardUnlockTime(*game, index, ToFileTimePoint(time)))
            return;
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("updating the unlock time", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("updating the unlock time", error.what());
        return;
    }

    prompt.showStatus("Updated " + QString::fromStdWString(game->gpd->avatarAwards[index].name));
}

void AvatarAwardsPresenter::unlockAllInGame()
{
    AwardTitle *game = current();
    if (game == nullptr)
        return;

    if (!prompt.confirm("Are you sure?",
            "Are you sure that you want to unlock all of the avatar awards for " +
            QString::fromStdWString(game->title->gameName) + " offline?"))
        return;

    try
    {
        UnlockAllAvatarAwards(*titles.dashboard, *game);
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("unlocking the avatar awards", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("unlocking the avatar awards", error.what());
        return;
    }

    const std::vector<AvatarAwardData> &awards = game->gpd->avatarAwards;
    for (size_t i = 0; i < awards.size(); i++)
        view.setAwardState(static_cast<int>(i), StateFromFlags(awards[i].flags));
    showSummary(*game);
    if (awardIndex >= 0)
        showDetails(*game, static_cast<size_t>(awardIndex));
    prompt.showStatus("All awards unlocked for " + QString::fromStdWString(game->title->gameName));
}

void AvatarAwardsPresenter::unlockAllGames(const std::function<void(int done)> &progress)
{
    for (size_t i = 0; i < titles.awardGames.size(); i++)
    {
        AwardTitle &game = titles.awardGames[i];
        try
        {
            if (game.gpd != nullptr && game.title != nullptr)
                UnlockAllAvatarAwards(*titles.dashboard, game);
        }
        catch (const XboxInternals::Error &error)
        {
            reportError("unlocking the avatar awards of " +
                    QString::fromStdWString(game.title->gameName), error.what());
            break;
        }
        catch (const std::exception &error)
        {
            reportError("unlocking the avatar awards", error.what());
            break;
        }

        if (progress)
            progress(static_cast<int>(i) + 1);
    }

    selectGame(titles.awardGames.empty() ? -1 : 0);
}

void AvatarAwardsPresenter::awardImageLoaded(u32 titleId, u32 imageId, const QByteArray &png)
{
    GameTitle *game = titles.gameByTitleId(titleId);
    if (game == nullptr || png.isEmpty())
        return;

    try
    {
        AddAwardImage(*game, imageId, std::vector<u8>(png.cbegin(), png.cend()));
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("adding the avatar image to your profile", error.what());
    }
    catch (const std::exception &error)
    {
        reportError("adding the avatar image to your profile", error.what());
    }
}

void AvatarAwardsPresenter::reportError(const QString &action, const std::string &error)
{
    prompt.showError("Error", "An error occurred while " + action + ".\n\n" +
            QString::fromStdString(error));
}

} // namespace ProfileEditing
