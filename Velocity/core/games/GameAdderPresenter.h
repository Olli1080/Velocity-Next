#pragma once

// The game adder: the games of the online listing a profile doesn't have, a
// queue of games to add, and adding them once every download has reported.
// The view does the networking: it downloads the listing, the tiles shown and
// each queued game's GPDs and tile, and passes the results on.

#include "games/GameAdderSession.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class IUserPrompt;

namespace GameAdding
{

struct GameRow
{
    u32 titleId = 0;
    QString name;
    u32 gamerscore = 0;
    u32 awards = 0;
};

enum class ReplaceAnswer
{
    Replace,    // download the game again
    Keep,       // leave the profile's GPD, skip the game
    Cancel
};

class IGameAdderView
{
public:
    virtual ~IGameAdderView() = default;

    // The games that can be added, filtered, and the queue.
    virtual void showGames(const QList<GameRow> &available, const QList<GameRow> &queue) = 0;
    // Nothing matches the search, so every game is shown.
    virtual void showSearchFailed(bool failed) = 0;
    // The selected game; nullopt for none or several.
    virtual void showDetails(const std::optional<XboxInternals::TitleEntry> &game) = 0;
    virtual void setListingEnabled(bool enabled) = 0;

    virtual ReplaceAnswer askReplace(const QString &gameName) = 0;
    virtual QString keyVaultPath(XboxInternals::ConsoleType type) = 0;

    // Downloads each game's GPD, its award GPD if it has avatar awards, and
    // its tile; reports every game once, through gameDownloaded() or
    // downloadFailed().
    virtual void startDownloads(const std::vector<XboxInternals::TitleEntry> &games) = 0;
    virtual void cancelDownloads() = 0;
    virtual void setBusy(bool busy) = 0;
    virtual void showProgress(int percent) = 0;

    // The game adder is done; `changed`: games were written to the profile.
    virtual void finish(bool changed) = 0;
};

class GameAdderPresenter
{
public:
    GameAdderPresenter(IGameAdderView &view, IUserPrompt &prompt, XboxInternals::StfsPackage &profile,
            std::filesystem::path tempRoot = {});
    ~GameAdderPresenter();

    // Reads the profile's dashboard GPD; false (and an error shown) if it can't.
    bool open();

    void listingReceived(const QByteArray &json);
    void listingFailed(const QString &error);

    void select(const QList<u32> &titleIds);
    void addToQueue(const QList<u32> &titleIds);
    void removeFromQueue(const QList<u32> &titleIds);
    void setSearch(const QString &text);
    void setAwardsOnly(bool awardsOnly);

    // Asks about games the profile has, then has the view download the rest.
    void start();
    bool busy() const { return !pending.empty() || finalizing; }

    // A download's files belong to the presenter from here on.
    void gameDownloaded(u32 titleId, const QString &gameGpd, const QString &awardGpd, const QByteArray &tile);
    void downloadFailed(u32 titleId, const QString &gameGpd, const QString &awardGpd, const QString &reason);

    // Stops the downloads; the profile is left as it was. Does nothing once
    // the games are being written.
    void cancel();

    const std::vector<XboxInternals::TitleEntry> &queued() const { return queue; }

private:
    void show();
    void reported(u32 titleId);
    void finalize();
    void discardStaged();
    const XboxInternals::TitleEntry *find(const std::vector<XboxInternals::TitleEntry> &games, u32 titleId) const;

    IGameAdderView &view;
    IUserPrompt &prompt;
    XboxInternals::StfsPackage &profile;
    std::filesystem::path tempRoot;
    std::unique_ptr<GameAdderSession> session;

    std::vector<XboxInternals::TitleEntry> available;      // by name
    std::vector<XboxInternals::TitleEntry> queue;          // in the order added, each batch by name
    QString search;
    bool awardsOnly = false;

    std::string kvPath;
    std::set<u32> pending;                  // downloads that haven't reported
    std::vector<DownloadedGame> staged;
    QStringList failures;
    int total = 0;
    bool cancelled = false;
    bool finalizing = false;
};

} // namespace GameAdding
