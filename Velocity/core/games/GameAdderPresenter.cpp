#include "games/GameAdderPresenter.h"

#include <XboxInternals/Error.h>

#include "UserPrompt.h"
#include "games/GameCatalog.h"

#include <algorithm>

using namespace XboxInternals;

namespace GameAdding
{

namespace
{
    QString Name(const TitleEntry &title)
    {
        return QString::fromStdWString(title.gameName);
    }

    GameRow Row(const TitleEntry &title)
    {
        return {title.titleID, Name(title), title.totalGamerscore, title.avatarAwardCount};
    }

    void SortByName(std::vector<TitleEntry> &games)
    {
        std::stable_sort(games.begin(), games.end(), [](const TitleEntry &a, const TitleEntry &b)
        {
            return Name(a).compare(Name(b), Qt::CaseInsensitive) < 0;
        });
    }

    // Moves the games in `titleIds` from `from` to the end of `to`.
    void Move(std::vector<TitleEntry> &from, std::vector<TitleEntry> &to, const QList<u32> &titleIds)
    {
        auto moved = std::stable_partition(from.begin(), from.end(),
                [&](const TitleEntry &title) { return !titleIds.contains(title.titleID); });
        to.insert(to.end(), moved, from.end());
        from.erase(moved, from.end());
    }

    QString Bullets(const QStringList &lines)
    {
        const QString bullet = QString(QChar(0x2022)) + ' ';
        return bullet + lines.join(QChar('\n') + bullet);
    }
}

GameAdderPresenter::GameAdderPresenter(IGameAdderView &view, IUserPrompt &prompt, StfsPackage &profile,
        std::filesystem::path tempRoot) :
    view(view), prompt(prompt), profile(profile), tempRoot(std::move(tempRoot))
{
}

GameAdderPresenter::~GameAdderPresenter()
{
    discardStaged();
}

bool GameAdderPresenter::open()
{
    try
    {
        session = std::make_unique<GameAdderSession>(profile, tempRoot);
        return true;
    }
    catch (const XboxInternals::Error &error)
    {
        prompt.showError("File Error",
                "The dashboard Gpd could not be extracted/opened.\n\n" + QString::fromUtf8(error.what()));
        return false;
    }
}

void GameAdderPresenter::listingReceived(const QByteArray &json)
{
    std::optional<std::vector<TitleEntry>> games =
            ParseGameListing(json, session->played(), XboxInternals::FileTimeNow());
    if (!games)
    {
        view.setListingEnabled(false);
        prompt.showWarning("Listing Error",
                "The listing could not be parsed. Try again later, as the servers may be down and make "
                "sure Velocity has access to the internet.");
        return;
    }

    available = std::move(*games);
    SortByName(available);
    queue.clear();
    show();
    view.setListingEnabled(true);
}

void GameAdderPresenter::listingFailed(const QString &error)
{
    view.setListingEnabled(false);
    prompt.showError("Network Error", "Failed to fetch game data. Error: " + error);
}

const TitleEntry *GameAdderPresenter::find(const std::vector<TitleEntry> &games, u32 titleId) const
{
    auto found = std::find_if(games.begin(), games.end(),
            [&](const TitleEntry &title) { return title.titleID == titleId; });
    return found == games.end() ? nullptr : &*found;
}

void GameAdderPresenter::show()
{
    const QString text = search.trimmed();
    const bool anyMatch = text.isEmpty() || std::any_of(available.begin(), available.end(),
            [&](const TitleEntry &title) { return MatchesSearch(title.gameName, text); });

    QList<GameRow> shown;
    for (const TitleEntry &title : available)
    {
        // a search without a match shows everything, as the box turns red
        const bool matches = !anyMatch || MatchesSearch(title.gameName, text);
        if (matches && (!awardsOnly || title.avatarAwardCount != 0))
            shown.append(Row(title));
    }

    QList<GameRow> queued;
    for (const TitleEntry &title : queue)
        queued.append(Row(title));

    view.showGames(shown, queued);
    view.showSearchFailed(!anyMatch);
}

void GameAdderPresenter::select(const QList<u32> &titleIds)
{
    const TitleEntry *title = titleIds.size() == 1 ? find(available, titleIds.front()) : nullptr;
    view.showDetails(title ? std::optional<TitleEntry>(*title) : std::nullopt);
}

void GameAdderPresenter::addToQueue(const QList<u32> &titleIds)
{
    if (busy() || titleIds.isEmpty())
        return;
    Move(available, queue, titleIds);
    show();
    view.showDetails(std::nullopt);
}

void GameAdderPresenter::removeFromQueue(const QList<u32> &titleIds)
{
    if (busy() || titleIds.isEmpty())
        return;
    Move(queue, available, titleIds);
    SortByName(available);
    show();
}

void GameAdderPresenter::setSearch(const QString &text)
{
    search = text;
    show();
}

void GameAdderPresenter::setAwardsOnly(bool only)
{
    awardsOnly = only;
    show();
}

void GameAdderPresenter::start()
{
    if (busy() || !session)
        return;
    if (queue.empty())
    {
        prompt.showWarning("No Games", "You have selected no games to add.");
        return;
    }

    std::vector<TitleEntry> downloads;
    for (const TitleEntry &title : queue)
    {
        if (session->hasGame(title.titleID))
        {
            const ReplaceAnswer answer = view.askReplace(Name(title));
            if (answer == ReplaceAnswer::Cancel)
                return;
            if (answer == ReplaceAnswer::Keep)
                continue;
        }
        downloads.push_back(title);
    }

    if (downloads.empty())
    {
        view.finish(false);
        return;
    }

    kvPath = view.keyVaultPath(session->consoleType()).toStdString();
    if (kvPath.empty())
    {
        prompt.showWarning("No KeyVault", "No keyvault was selected, so nothing was changed.");
        return;
    }

    const bool awards = std::any_of(downloads.begin(), downloads.end(),
            [](const TitleEntry &title) { return title.avatarAwardCount != 0; });
    if (awards)
    {
        try
        {
            if (!session->openPec())
                prompt.showWarning("Invalid PEC File",
                        "The PEC file has an invalid block count and will be recreated.");
        }
        catch (const XboxInternals::Error &error)
        {
            prompt.showError("PEC Error",
                    "The avatar award container (PEC) could not be opened.\n\n" + QString::fromUtf8(error.what()));
            return;
        }
    }

    failures.clear();
    total = static_cast<int>(downloads.size());
    for (const TitleEntry &title : downloads)
        pending.insert(title.titleID);

    view.setBusy(true);
    view.showProgress(0);
    view.startDownloads(downloads);
}

void GameAdderPresenter::gameDownloaded(u32 titleId, const QString &gameGpd, const QString &awardGpd,
        const QByteArray &tile)
{
    const TitleEntry *title = find(queue, titleId);
    DownloadedGame game{title ? *title : TitleEntry{}, gameGpd.toStdString(), awardGpd.toStdString()};

    if (cancelled || finalizing || !title || !pending.count(titleId))
    {
        GameAdderSession::Discard(game);
        return;
    }

    if (IsTile(tile))
    {
        try
        {
            GameAdderSession::AddTile(game.gameGpd, tile);
        }
        catch (...)
        {
            // the game goes in without its tile
        }
    }

    // nothing touches the profile before every download has reported
    staged.push_back(std::move(game));
    reported(titleId);
}

void GameAdderPresenter::downloadFailed(u32 titleId, const QString &gameGpd, const QString &awardGpd,
        const QString &reason)
{
    const TitleEntry *title = find(queue, titleId);
    GameAdderSession::Discard({TitleEntry{}, gameGpd.toStdString(), awardGpd.toStdString()});

    if (cancelled || finalizing || !title || !pending.count(titleId))
        return;

    failures.append(Name(*title) + ": download failed (" + reason + ")");
    reported(titleId);
}

void GameAdderPresenter::reported(u32 titleId)
{
    pending.erase(titleId);
    const int done = total - static_cast<int>(pending.size());
    view.showProgress(total == 0 ? 100 : done * 100 / total);

    if (pending.empty())
        finalize();
}

void GameAdderPresenter::finalize()
{
    finalizing = true;

    QStringList problems;
    for (const DownloadedGame &game : staged)
    {
        const std::string error = session->add(game);
        if (!error.empty())
            problems.append(Name(game.title) + ": " + QString::fromStdString(error));
    }
    const bool anyStaged = !staged.empty();
    staged.clear();
    problems.append(failures);

    if (!anyStaged)
    {
        // every download failed: the profile was not changed
        prompt.showWarning("No Games Added", "Nothing was changed:\n\n" + Bullets(problems));
        view.finish(false);
        return;
    }

    // written even if every game failed: a failed game may have changed the profile
    const FinishReport report = session->finish(kvPath);
    for (const std::string &problem : report.problems)
        problems.append(QString::fromStdString(problem));

    if (!problems.isEmpty())
        prompt.showWarning("Games Added With Problems", "Some steps did not complete:\n\n" + Bullets(problems) +
                (report.resigned ? QString() :
                 QString("\n\nThe profile was NOT resigned; a console may refuse to load it.")));
    else
        prompt.showInformation("Success", "Games have been added. The profile was rehashed and resigned.");

    view.finish(true);
}

void GameAdderPresenter::cancel()
{
    if (cancelled || finalizing)
        return;
    cancelled = true;
    pending.clear();
    view.cancelDownloads();
    discardStaged();
}

void GameAdderPresenter::discardStaged()
{
    for (const DownloadedGame &game : staged)
        GameAdderSession::Discard(game);
    staged.clear();
}

} // namespace GameAdding
