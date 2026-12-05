#include "profile/AchievementsPresenter.h"

#include <XboxInternals/Error.h>

#include "profile/Achievements.h"
#include "UserPrompt.h"

#include <ctime>
#include <exception>

namespace ProfileEditing
{

namespace
{
    time_t SystemClock()
    {
        return static_cast<time_t>(QDateTime::currentSecsSinceEpoch());
    }

    QDateTime UnlockTime(unsigned int seconds, unsigned int milliseconds)
    {
        return QDateTime::fromSecsSinceEpoch(seconds).addMSecs(milliseconds);
    }
}

AchievementsPresenter::AchievementsPresenter(ProfileTitles &titles, IAchievementsView &view,
        IUserPrompt &prompt, Clock clock) :
    titles(titles), view(view), prompt(prompt), clock(clock ? std::move(clock) : Clock(SystemClock))
{
}

GameTitle *AchievementsPresenter::current()
{
    GameTitle *game = titles.game(gameIndex);
    return (game != nullptr && game->gpd != nullptr && game->title != nullptr) ? game : nullptr;
}

AchievementRow AchievementsPresenter::rowFor(const AchievementEntry &entry) const
{
    return { QString::fromStdWString(entry.name).remove('\n'), StateFromFlags(entry.flags),
             entry.gamerscore };
}

void AchievementsPresenter::selectGame(int index)
{
    gameIndex = index;
    achievementIndex = -1;

    GameTitle *game = current();
    if (game == nullptr)
        return;

    QList<AchievementRow> rows;
    for (const AchievementEntry &entry : game->gpd->achievements)
        rows.append(rowFor(entry));
    view.showAchievements(rows);

    showSummary(*game);
    view.requestGameBoxArt(QString::fromStdString(DashboardGpd::GetSmallBoxArtURL(game->title)));

    if (!rows.isEmpty())
        selectAchievement(0);
}

void AchievementsPresenter::selectAchievement(int index)
{
    GameTitle *game = current();
    if (game == nullptr || index < 0 || static_cast<size_t>(index) >= game->gpd->achievements.size())
        return;

    achievementIndex = index;
    showDetails(*game, static_cast<size_t>(index));
}

void AchievementsPresenter::showSummary(const GameTitle &game)
{
    const TitleEntry &title = *game.title;
    GameSummary summary;
    summary.name = QString::fromStdWString(title.gameName);
    summary.titleId = QString::number(title.titleID, 16).toUpper();
    if (title.lastPlayed != 0)
        summary.lastPlayed = QDateTime::fromSecsSinceEpoch(title.lastPlayed);
    summary.achievementsUnlocked = title.achievementsUnlocked;
    summary.achievementCount = title.achievementCount;
    summary.gamerscoreUnlocked = title.gamerscoreUnlocked;
    summary.totalGamerscore = title.totalGamerscore;
    view.showGameSummary(summary);
}

void AchievementsPresenter::showDetails(GameTitle &game, size_t index)
{
    AchievementEntry &entry = game.gpd->achievements[index];

    AchievementDetails details;
    details.name = QString::fromStdWString(entry.name).trimmed();
    details.lockedDescription = QString::fromStdWString(entry.lockedDescription);
    details.unlockedDescription = QString::fromStdWString(entry.unlockedDescription);
    details.type = QString::fromStdString(GameGpd::GetAchievementType(&entry));
    details.gamerscore = entry.gamerscore;
    details.state = StateFromFlags(entry.flags);
    details.unlockTime = UnlockTime(entry.unlockTime, entry.unlockTimeMilliseconds);

    ImageEntry image;
    if (game.gpd->GetAchievementThumbnail(&entry, &image) && !image.image.empty())
        details.thumbnail = QByteArray(reinterpret_cast<const char *>(image.image.data()),
                static_cast<qsizetype>(image.image.size()));

    view.showAchievementDetails(details);
    view.showAchievementUnlockTime(details.unlockTime,
            details.state == UnlockState::UnlockedOnline);
}

void AchievementsPresenter::changeState(UnlockState state)
{
    GameTitle *game = current();
    if (game == nullptr || achievementIndex < 0)
        return;

    const size_t index = static_cast<size_t>(achievementIndex);
    AchievementEntry &entry = game->gpd->achievements[index];
    if (StateFromFlags(entry.flags) == state)
        return;

    try
    {
        SetAchievementState(*titles.dashboard, *game, index, state, clock());
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("updating the achievement", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("updating the achievement", error.what());
        return;
    }

    view.setAchievementState(achievementIndex, StateFromFlags(entry.flags));
    view.showAchievementUnlockTime(UnlockTime(entry.unlockTime, entry.unlockTimeMilliseconds),
            state == UnlockState::UnlockedOnline);
    showSummary(*game);
    view.showGamerscore(titles.dashboard->gamerscoreUnlocked.int32);
    prompt.showStatus("Updated " + QString::fromStdWString(entry.name));
}

void AchievementsPresenter::changeUnlockTime(const QDateTime &time)
{
    GameTitle *game = current();
    if (game == nullptr || achievementIndex < 0 || !time.isValid())
        return;

    const size_t index = static_cast<size_t>(achievementIndex);
    try
    {
        if (!SetAchievementUnlockTime(*game, index, static_cast<time_t>(time.toSecsSinceEpoch()),
                static_cast<unsigned int>(time.time().msec())))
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

    prompt.showStatus("Updated " + QString::fromStdWString(game->gpd->achievements[index].name));
}

void AchievementsPresenter::unlockAllInGame()
{
    GameTitle *game = current();
    if (game == nullptr)
        return;

    if (!prompt.confirm("Are you sure?",
            "Are you sure that you want to unlock all of the achievements for " +
            QString::fromStdWString(game->title->gameName) + " offline?"))
        return;

    try
    {
        UnlockAllAchievements(*titles.dashboard, *game);
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("unlocking the achievements", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("unlocking the achievements", error.what());
        return;
    }

    const std::vector<AchievementEntry> &achievements = game->gpd->achievements;
    for (size_t i = 0; i < achievements.size(); i++)
        view.setAchievementState(static_cast<int>(i), StateFromFlags(achievements[i].flags));
    showSummary(*game);
    if (achievementIndex >= 0)
        showDetails(*game, static_cast<size_t>(achievementIndex));
    view.showGamerscore(titles.dashboard->gamerscoreUnlocked.int32);
    prompt.showStatus("All achievements unlocked for " + QString::fromStdWString(game->title->gameName));
}

void AchievementsPresenter::unlockAllGames(const std::function<void(int done)> &progress)
{
    for (size_t i = 0; i < titles.games.size(); i++)
    {
        GameTitle &game = titles.games[i];
        try
        {
            if (game.gpd != nullptr && game.title != nullptr)
                UnlockAllAchievements(*titles.dashboard, game);
        }
        catch (const XboxInternals::Error &error)
        {
            reportError("unlocking the achievements of " +
                    QString::fromStdWString(game.title->gameName), error.what());
            break;
        }
        catch (const std::exception &error)
        {
            reportError("unlocking the achievements", error.what());
            break;
        }

        if (progress)
            progress(static_cast<int>(i) + 1);
    }

    view.showGamerscore(titles.dashboard->gamerscoreUnlocked.int32);
    selectGame(titles.games.empty() ? -1 : 0);
}

void AchievementsPresenter::addAchievement(const AchievementEntry &entry, const QByteArray &png)
{
    GameTitle *game = current();
    if (game == nullptr)
        return;

    const std::vector<u8> image(png.cbegin(), png.cend());
    size_t index = 0;
    try
    {
        index = AddAchievement(*titles.dashboard, *game, entry, image);
    }
    catch (const XboxInternals::Error &error)
    {
        reportError("creating the achievement", error.what());
        return;
    }
    catch (const std::exception &error)
    {
        reportError("creating the achievement", error.what());
        return;
    }

    view.appendAchievement(rowFor(game->gpd->achievements[index]));
    showSummary(*game);
    prompt.showStatus("Created " + QString::fromStdWString(game->gpd->achievements[index].name));
}

void AchievementsPresenter::reportError(const QString &action, const std::string &error)
{
    prompt.showError("Error", "An error occurred while " + action + ".\n\n" +
            QString::fromStdString(error));
}

} // namespace ProfileEditing
