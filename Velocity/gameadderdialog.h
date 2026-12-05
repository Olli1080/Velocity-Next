#pragma once

#include <QDialog>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTreeWidget>

#include <memory>

#include "UserPrompt.h"
#include "games/GameAdderPresenter.h"
#include "gpddownloader.h"

namespace Ui {
class GameAdderDialog;
}

// Adds games from the online listing to a profile. GameAdderPresenter decides
// what happens; the dialog shows it and does the networking.
class GameAdderDialog : public QDialog, private IUserPrompt, private GameAdding::IGameAdderView {
    Q_OBJECT

signals:
    void operationsComplete();  // games were written; the package changed

public:
    // `package` is the profile and must outlive the dialog.
    explicit GameAdderDialog(XboxInternals::StfsPackage *package, QWidget *parent = nullptr);
    ~GameAdderDialog();

    // false: the profile can't be read or there is no network; don't show it
    bool isOk() const { return ok; }

    void reject() override;

private slots:
    void on_treeWidgetAllGames_itemSelectionChanged();
    void on_treeWidgetAllGames_itemDoubleClicked(QTreeWidgetItem* item, int column);
    void showRemoveContextMenu_QueuedGames(QPoint point);
    void showRemoveContextMenu_AllGames(QPoint point);
    void on_pushButton_2_clicked();
    void on_pushButton_clicked();
    void on_btnShowAll_clicked();
    void on_txtSearch_textChanged(const QString& text);
    void on_btnShowAll_2_clicked(bool checked);
    void on_btnAddToQueue_clicked();
    void on_btnRemoveFromQueue_clicked();

private:
    // IUserPrompt
    void showStatus(const QString &message) override;
    void showError(const QString &title, const QString &message) override;
    void showWarning(const QString &title, const QString &message) override;
    void showInformation(const QString &title, const QString &message) override;
    bool confirm(const QString &title, const QString &question) override;

    // IGameAdderView
    void showGames(const QList<GameAdding::GameRow> &available, const QList<GameAdding::GameRow> &queue) override;
    void showSearchFailed(bool failed) override;
    void showDetails(const std::optional<XboxInternals::TitleEntry> &game) override;
    void setListingEnabled(bool enabled) override;
    GameAdding::ReplaceAnswer askReplace(const QString &gameName) override;
    QString keyVaultPath(XboxInternals::ConsoleType type) override;
    void startDownloads(const std::vector<XboxInternals::TitleEntry> &games) override;
    void cancelDownloads() override;
    void setBusy(bool busy) override;
    void showProgress(int percent) override;
    void finish(bool changed) override;

    void requestListing();
    void listingFinished(QNetworkReply *reply);
    void tileFinished(QNetworkReply *reply);
    void gpdDownloaded(QString gamePath, QString awardPath, XboxInternals::TitleEntry entry, bool error, DownloadError details);
    void gameTileFinished(QNetworkReply *reply);
    void addSelectedToQueue();
    static QList<u32> SelectedIds(QTreeWidget *tree);

    struct PendingTile
    {
        u32 titleId;
        QString gamePath;
        QString awardPath;
    };

    std::unique_ptr<Ui::GameAdderDialog> ui;
    std::unique_ptr<GameAdding::GameAdderPresenter> presenter;
    QNetworkAccessManager *network;
    QPointer<QNetworkReply> tileReply;              // the tile of the selected game
    QMap<QNetworkReply *, PendingTile> gameTiles;   // the tiles of downloaded games
    QList<QPointer<GpdDownloader>> downloaders;
    bool listingTimedOut = false;
    bool ok = false;
};
