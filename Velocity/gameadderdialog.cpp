#include "gameadderdialog.h"
#include "ui_gameadderdialog.h"

#include "games/GameCatalog.h"
#include "qthelpers.h"

#include <QMenu>
#include <QMessageBox>
#include <QNetworkInformation>
#include <QNetworkRequest>
#include <QTimer>

using namespace XboxInternals;

using namespace GameAdding;

namespace
{
    const char *kListingUrl = "https://raw.githubusercontent.com/Mordaur/xbox360-gpd-files/main/gameadder.json";
    constexpr int kTitleIdRole = Qt::UserRole;

    QTreeWidgetItem *Item(const GameRow &row)
    {
        auto *item = new QTreeWidgetItem;
        item->setText(0, row.name);
        item->setText(1, QString::number(row.gamerscore));
        item->setText(2, QString::number(row.awards));
        item->setData(0, kTitleIdRole, row.titleId);
        return item;
    }

    void Fill(QTreeWidget *tree, const QList<GameRow> &rows)
    {
        QList<QTreeWidgetItem *> items;
        for (const GameRow &row : rows)
            items.append(Item(row));
        tree->clear();
        tree->addTopLevelItems(items);
    }
}

GameAdderDialog::GameAdderDialog(StfsPackage *package, QWidget *parent) :
    QDialog(parent), ui(std::make_unique<Ui::GameAdderDialog>()), network(new QNetworkAccessManager(this))
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    QFont font = ui->lblGameName->font();
#ifdef _WIN32
    font.setPointSize(10);
#endif
    ui->lblGameName->setFont(font);

    ui->treeWidgetAllGames->header()->resizeSection(0, 182);
    ui->treeWidgetQueue->header()->resizeSection(0, 182);
    ui->treeWidgetAllGames->setContextMenuPolicy(Qt::CustomContextMenu);
    ui->treeWidgetQueue->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeWidgetAllGames, &QWidget::customContextMenuRequested, this,
            &GameAdderDialog::showRemoveContextMenu_AllGames);
    connect(ui->treeWidgetQueue, &QWidget::customContextMenuRequested, this,
            &GameAdderDialog::showRemoveContextMenu_QueuedGames);
    showDetails(std::nullopt);

    // the bases are private: converted here, where they are accessible
    IGameAdderView &view = *this;
    IUserPrompt &prompt = *this;
    presenter = std::make_unique<GameAdderPresenter>(view, prompt, *package);
    if (!presenter->open())
        return;

    // no backend: reachability unknown, so try anyway
    const QNetworkInformation *information = QNetworkInformation::instance();
    if (information && information->reachability() == QNetworkInformation::Reachability::Disconnected)
    {
        QMessageBox::warning(this, "Listing Error", "The listing could not be parsed. Try again later, as the "
                "servers may be down and make sure Velocity has access to the internet.");
        return;
    }

    requestListing();
    ok = true;
}

GameAdderDialog::~GameAdderDialog()
{
    // drops the downloads and their files; the profile is left as it is
    if (presenter)
        presenter->cancel();
    network->disconnect(this);
}

void GameAdderDialog::reject()
{
    if (presenter)
        presenter->cancel();
    QDialog::reject();
}

// ---------------------------------------------------------------- networking

void GameAdderDialog::requestListing()
{
    setListingEnabled(false);

    QNetworkReply *reply = network->get(QNetworkRequest(QUrl(kListingUrl)));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { listingFinished(reply); });

    QTimer::singleShot(10000, reply, [this, reply]()
    {
        if (reply->isRunning())
        {
            listingTimedOut = true;
            reply->abort();
        }
    });
}

void GameAdderDialog::listingFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError)
    {
        presenter->listingFailed(listingTimedOut ?
                QString("The network request timed out. Please check your connection.") : reply->errorString());
        return;
    }
    presenter->listingReceived(reply->readAll());

    if (ui->treeWidgetAllGames->topLevelItemCount() > 0)
        ui->treeWidgetAllGames->setCurrentItem(ui->treeWidgetAllGames->topLevelItem(0));
}

void GameAdderDialog::tileFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply != tileReply)
        return;     // a game selected before

    if (reply->error() != QNetworkReply::NoError)
    {
        ui->imgThumbnail->setText("<i>Unable to download image. Error: " + reply->errorString() + "</i>");
        return;
    }

    const QByteArray tile = reply->readAll();
    if (IsTile(tile))
        ui->imgThumbnail->setPixmap(QPixmap::fromImage(QImage::fromData(tile)));
    else
        ui->imgThumbnail->setText("<i>Unable to download image.</i>");
}

void GameAdderDialog::startDownloads(const std::vector<TitleEntry> &games)
{
    for (const TitleEntry &game : games)
    {
        auto *downloader = new GpdDownloader(game, 0, game.avatarAwardCount != 0, this);
        connect(downloader, &GpdDownloader::FinishedDownloading, this, &GameAdderDialog::gpdDownloaded);
        downloaders.append(downloader);
        downloader->BeginDownload();
    }
}

void GameAdderDialog::gpdDownloaded(QString gamePath, QString awardPath, TitleEntry entry, bool error,
        DownloadError details)
{
    if (auto *downloader = qobject_cast<GpdDownloader *>(sender()))
    {
        // it has reported: cancelling it now would delete the files handed over
        downloaders.removeAll(downloader);
        downloader->deleteLater();
    }

    if (error)
    {
        const QString reason = details.userFriendlyDescription.isEmpty() ? details.errorMessage :
                details.userFriendlyDescription;
        presenter->downloadFailed(entry.titleID, gamePath, awardPath, reason);
        return;
    }

    // the game's tile goes into its GPD
    QNetworkReply *reply = network->get(QNetworkRequest(QUrl(QString::fromStdString(TileUrl(entry.titleID)))));
    gameTiles.insert(reply, {entry.titleID, gamePath, awardPath});
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { gameTileFinished(reply); });
}

void GameAdderDialog::gameTileFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (!gameTiles.contains(reply))
        return;
    const PendingTile pending = gameTiles.take(reply);

    // without its tile the game is added all the same
    const QByteArray tile = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
    presenter->gameDownloaded(pending.titleId, pending.gamePath, pending.awardPath, tile);
}

void GameAdderDialog::cancelDownloads()
{
    const QList<QPointer<GpdDownloader>> running = downloaders;
    downloaders.clear();
    for (const QPointer<GpdDownloader> &downloader : running)
        if (downloader)
            downloader->Cancel();

    // abort() reports the replies at once; the presenter drops their files
    const QList<QNetworkReply *> replies = gameTiles.keys();
    for (QNetworkReply *reply : replies)
        reply->abort();
}

// ---------------------------------------------------------------- the lists

void GameAdderDialog::showGames(const QList<GameRow> &available, const QList<GameRow> &queue)
{
    Fill(ui->treeWidgetAllGames, available);
    Fill(ui->treeWidgetQueue, queue);
}

void GameAdderDialog::showSearchFailed(bool failed)
{
    if (failed)
        QtHelpers::SetErrorStyle(ui->txtSearch);
    else
        QtHelpers::ClearErrorStyle(ui->txtSearch);
}

void GameAdderDialog::showDetails(const std::optional<TitleEntry> &game)
{
    if (!game)
    {
        tileReply = nullptr;
        ui->lblGameName->setText("");
        ui->lblTitleID->setText("");
        ui->lblGamerscore->setText("N/A");
        ui->lblAvatarAwards->setText("N/A");
        ui->lblAchievements->setText("N/A");
        ui->imgThumbnail->setPixmap(QPixmap(":/Images/watermark.png"));
        return;
    }

    ui->lblGameName->setText(QString::fromStdWString(game->gameName));
    ui->lblTitleID->setText("<span style=\"color:#4f4f4f;\">" +
            QString::fromStdString(TitleIdText(game->titleID)) + "</span>");
    ui->lblGamerscore->setText(QString::number(game->totalGamerscore));
    ui->lblAvatarAwards->setText(QString::number(game->avatarAwardCount));
    ui->lblAchievements->setText(QString::number(game->achievementCount));

    tileReply = network->get(QNetworkRequest(QUrl(QString::fromStdString(TileUrl(game->titleID)))));
    QNetworkReply *reply = tileReply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { tileFinished(reply); });
}

void GameAdderDialog::setListingEnabled(bool enabled)
{
    ui->tabWidget->setEnabled(enabled);
}

QList<u32> GameAdderDialog::SelectedIds(QTreeWidget *tree)
{
    QList<u32> ids;
    for (QTreeWidgetItem *item : tree->selectedItems())
        ids.append(item->data(0, kTitleIdRole).toUInt());
    return ids;
}

void GameAdderDialog::on_treeWidgetAllGames_itemSelectionChanged()
{
    presenter->select(SelectedIds(ui->treeWidgetAllGames));
}

void GameAdderDialog::addSelectedToQueue()
{
    presenter->addToQueue(SelectedIds(ui->treeWidgetAllGames));
}

void GameAdderDialog::on_treeWidgetAllGames_itemDoubleClicked(QTreeWidgetItem *item, int)
{
    if (item)
        presenter->addToQueue({item->data(0, kTitleIdRole).toUInt()});
}

void GameAdderDialog::showRemoveContextMenu_AllGames(QPoint point)
{
    if (ui->treeWidgetAllGames->selectedItems().isEmpty())
        return;

    QMenu contextMenu;
    contextMenu.addAction(QPixmap(":/Images/add.png"), "Add to Queue");
    if (contextMenu.exec(ui->treeWidgetAllGames->mapToGlobal(point)))
        addSelectedToQueue();
}

void GameAdderDialog::showRemoveContextMenu_QueuedGames(QPoint point)
{
    if (ui->treeWidgetQueue->selectedItems().isEmpty())
        return;

    QMenu contextMenu;
    contextMenu.addAction(QPixmap(":/Images/delete.png"), "Remove from Queue");
    if (contextMenu.exec(ui->treeWidgetQueue->mapToGlobal(point)))
        presenter->removeFromQueue(SelectedIds(ui->treeWidgetQueue));
}

void GameAdderDialog::on_btnAddToQueue_clicked()
{
    if (ui->treeWidgetAllGames->selectedItems().isEmpty())
    {
        QMessageBox::information(this, "No Selection", "Please select one or more games to add to the queue.");
        return;
    }
    addSelectedToQueue();
}

void GameAdderDialog::on_btnRemoveFromQueue_clicked()
{
    if (ui->treeWidgetQueue->selectedItems().isEmpty())
    {
        QMessageBox::information(this, "No Selection", "Please select one or more games to remove from the queue.");
        return;
    }
    presenter->removeFromQueue(SelectedIds(ui->treeWidgetQueue));
}

void GameAdderDialog::on_btnShowAll_clicked()
{
    // both send their new state to the presenter
    ui->btnShowAll_2->setChecked(false);
    presenter->setAwardsOnly(false);
    ui->txtSearch->clear();
}

void GameAdderDialog::on_txtSearch_textChanged(const QString &text)
{
    presenter->setSearch(text);
}

void GameAdderDialog::on_btnShowAll_2_clicked(bool checked)
{
    presenter->setAwardsOnly(checked);
}

// ---------------------------------------------------------------- adding

void GameAdderDialog::on_pushButton_2_clicked()
{
    presenter->start();
}

void GameAdderDialog::on_pushButton_clicked()
{
    reject();
}

GameAdding::ReplaceAnswer GameAdderDialog::askReplace(const QString &gameName)
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle("Game Already Exists");
    box.setText(QString("The game '%1' already exists in this profile.").arg(gameName));
    box.setInformativeText("Do you want to replace it with a fresh download?");
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::No);

    switch (box.exec())
    {
        case QMessageBox::Yes:
            return ReplaceAnswer::Replace;
        case QMessageBox::No:
            return ReplaceAnswer::Keep;
        default:
            return ReplaceAnswer::Cancel;
    }
}

QString GameAdderDialog::keyVaultPath(ConsoleType type)
{
    return QString::fromStdString(QtHelpers::GetKVPath(type, this));
}

void GameAdderDialog::setBusy(bool busy)
{
    ui->pushButton_2->setEnabled(!busy);
    ui->tabWidget->setEnabled(!busy);
}

void GameAdderDialog::showProgress(int percent)
{
    ui->progressBar->setValue(percent);
}

void GameAdderDialog::finish(bool changed)
{
    if (changed)
        emit operationsComplete();
    done(changed ? QDialog::Accepted : QDialog::Rejected);
}

// ---------------------------------------------------------------- IUserPrompt

void GameAdderDialog::showStatus(const QString &)
{
}

void GameAdderDialog::showError(const QString &title, const QString &message)
{
    QMessageBox::critical(this, title, message);
}

void GameAdderDialog::showWarning(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void GameAdderDialog::showInformation(const QString &title, const QString &message)
{
    QMessageBox::information(this, title, message);
}

bool GameAdderDialog::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
}
