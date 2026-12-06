#include "profileeditor.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Narrow.h>
#include "ui_profileeditor.h"

#include <QFile>
#include <QSignalBlocker>

using namespace XboxInternals;

ProfileEditor::ProfileEditor(QStatusBar *statusBar, StfsPackage *profile, bool dispose,
        QWidget *parent) :
    QDialog(parent), ui(new Ui::ProfileEditor), profile(profile), uploader(nullptr),
    downloader(nullptr), dispose(dispose), ok(false), statusBar(statusBar)
{
    QSettings settings("Exetelek", "Velocity");
    bool anonDataEnabled = settings.value("AnonData").toBool();

    ui->setupUi(this);
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);
    unlockEverything = new QPushButton("Unlock Everything", this);
    unlockEverything->setIcon(QIcon(":/Images/star.png"));
    unlockEverything->setHidden(true);
    ui->tabWidget->setCornerWidget(unlockEverything);
    connect(unlockEverything, SIGNAL(clicked()), this, SLOT(onUnlockEverything()));

#ifdef __linux__
    QFont f = ui->lblAchName->font();
    f.setPointSize(13);
    ui->lblAchName->setFont(f);
    ui->lblAwName->setFont(f);

    setMinimumHeight(485);

    int btnSize = 37;

    unlockEverything->setFont(ui->btnUnlockAllAchvs->font());
#elif __APPLE__
    int btnSize = 37;
    setMinimumSize(1000, 520);
    ui->groupBox_3->setMaximumWidth(395);
#elif _WIN32
    int btnSize = 32;
    ui->lblAchName->setFont(QFont("Arial", 10));
    ui->lblAwName->setFont(QFont("Arial", 10));
#endif

    ui->btnExtractGPD->setMinimumHeight(btnSize);
    ui->btnExtractGPD_2->setMinimumHeight(btnSize);
    ui->btnCreateAch->setMinimumHeight(btnSize);
    ui->btnUnlockAllAchvs->setMinimumHeight(btnSize);
    ui->btnAwardShowAll->setMaximumHeight(btnSize);
    ui->btnUnlockAllAwards->setMaximumHeight(btnSize);

    ui->achievementsList->header()->resizeSection(0, 350);
    ui->achievementsList->header()->resizeSection(1, 125);
    ui->achievementsList->header()->resizeSection(2, 125);

    ui->avatarAwardsList->header()->resizeSection(0, 350);
    ui->avatarAwardsList->header()->resizeSection(1, 125);
    ui->avatarAwardsList->header()->resizeSection(2, 125);

    gameBoxArtManager = new QNetworkAccessManager(this);

    gameBoxArtManager->setAutoDeleteReplies(true);
    connect(gameBoxArtManager, SIGNAL(finished(QNetworkReply*)), this,
            SLOT(replyFinishedBoxArt(QNetworkReply*)));

    awardBoxArtManager = new QNetworkAccessManager(this);

    awardBoxArtManager->setAutoDeleteReplies(true);
    connect(awardBoxArtManager, SIGNAL(finished(QNetworkReply*)), this,
            SLOT(replyFinishedAwBoxArt(QNetworkReply*)));

    awardThumbnailManager = new QNetworkAccessManager(this);

    awardThumbnailManager->setAutoDeleteReplies(true);
    connect(awardThumbnailManager, SIGNAL(finished(QNetworkReply*)), this,
            SLOT(replyFinishedAwImg(QNetworkReply*)));

    // setup the ui context menu stuff
    connect(ui->imgAch, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(onSaveAchievementThumbnail(QPoint)));
    connect(ui->imgAw, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(onSaveAvatarAwardThumbnail(QPoint)));
    ui->avatarAwardsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->avatarAwardsList, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showAvatarContextMenu(QPoint)));

    for (int years = 0; years <= 20; years++)
        ui->cmbxTenure->addItem(QString::number(years));
    for (const ProfileEditing::RegionName &region : ProfileEditing::GamercardRegions())
        ui->cmbxRegion->addItem(region.name);

    // the profile: opened, shown and saved by the presenter
    profilePresenter = std::make_unique<ProfileEditing::ProfilePresenter>(
            static_cast<ProfileEditing::IProfileView &>(*this), static_cast<IUserPrompt &>(*this));
    ProfileEditing::ProfileSession::Options options;
    options.keepUploadCopies = anonDataEnabled;
    if (!profilePresenter->open(*profile, options))
        return;

    ProfileEditing::ProfileSession &session = *profilePresenter->session();
    titles = &session.titles();

    achievements = std::make_unique<ProfileEditing::AchievementsPresenter>(*titles,
            static_cast<ProfileEditing::IAchievementsView &>(*this), static_cast<IUserPrompt &>(*this));
    if (QTreeWidgetItem *firstGame = ui->gamesList->topLevelItem(0))
    {
        {
            const QSignalBlocker blocker(ui->gamesList);
            ui->gamesList->setCurrentItem(firstGame);
            firstGame->setSelected(true);
        }
        achievements->selectGame(0);
    }
    else
        ui->tabAchievements->setEnabled(false);

    avatarAwards = std::make_unique<ProfileEditing::AvatarAwardsPresenter>(*titles,
            static_cast<ProfileEditing::IAvatarAwardsView &>(*this), static_cast<IUserPrompt &>(*this));
    if (QTreeWidgetItem *firstAwardGame = ui->aaGamelist->topLevelItem(0))
    {
        {
            const QSignalBlocker blocker(ui->aaGamelist);
            ui->aaGamelist->setCurrentItem(firstAwardGame);
            firstAwardGame->setSelected(true);
        }
        avatarAwards->selectGame(0);
    }
    else
        ui->tabAvatarAwards->setEnabled(false);

    QStringList gameGpds, awardGpds, titleIDs;
    for (const ProfileEditing::UploadCopy &copy : session.uploadCopies())
    {
        titleIDs.push_back(QString::fromStdString(copy.titleId));
        gameGpds.push_back(QString::fromStdString(copy.gameGpd));
        awardGpds.push_back(QString::fromStdString(copy.awardGpd));
    }
    uploader = new GpdUploader(gameGpds, awardGpds, titleIDs, true, this);

    ok = true;
}

void ProfileEditor::showAvatarContextMenu(QPoint point)
{
    QPoint globalPos = ui->avatarAwardsList->mapToGlobal(point);
    QMenu contextMenu;

    contextMenu.addAction(QPixmap(":/Images/download.png"), "Download Award");
    QAction *selectedItem = contextMenu.exec(globalPos);

    if (selectedItem == nullptr)
        return;
    else if (selectedItem->text() == "Download Award")
    {
        const QMessageBox::StandardButton button = QMessageBox::question(this, "Warning",
                "You are about to download an avatar award file. Unfortunately the awards downloaded like this will only work on a JTAG/RGH/Dev.\n\nDo you want to continue?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

        if (button != QMessageBox::Yes)
            return;

        int gameRow = ui->aaGamelist->currentIndex().row();
        int awardRow = ui->avatarAwardsList->currentIndex().row();
        ProfileEditing::AwardTitle *entry = titles->awardGame(gameRow);
        if (entry == nullptr || entry->gpd == nullptr || awardRow < 0 ||
                static_cast<size_t>(awardRow) >= entry->gpd->avatarAwards.size())
            return;

        QString titleID = QString::number(entry->title->titleID, 16);
        QString guid = QString::fromStdString(AvatarAwardGpd::GetGUID(&entry->gpd->avatarAwards.at(
                static_cast<size_t>(awardRow))));

        // get a path for the new asset
        QString assetFileName = guid;
        assetFileName = assetFileName.replace("-", "").toUpper();
        assetSavePath = QFileDialog::getSaveFileName(this, "Choose a place to save the asset",
                QtHelpers::DefaultLocation() + "/" + assetFileName, "*");

        if (assetSavePath == "")
            return;

        downloader = new AvatarAssetDownloader(titleID, guid, this);
        connect(downloader, SIGNAL(FinishedDownloading()), this, SLOT(onAssetsDoneDownloading()));
        downloader->BeginDownload();
        statusBar->showMessage("Requesting asset...", 3000);
    }
}

void ProfileEditor::onAssetsDoneDownloading()
{
    // A package that fails halfway is removed, but only once it was created
    // here: before that the path may still hold a file the user chose.
    bool created = false;
    auto fail = [&](const QString &message) {
        if (created)
            QFile::remove(assetSavePath);
        QMessageBox::critical(this, "Error", message);
    };

    try
    {
        int gameRow = ui->aaGamelist->currentIndex().row();
        int awardRow = ui->avatarAwardsList->currentIndex().row();
        ProfileEditing::AwardTitle *entry = titles->awardGame(gameRow);
        if (entry == nullptr || entry->gpd == nullptr || awardRow < 0 ||
                static_cast<size_t>(awardRow) >= entry->gpd->avatarAwards.size())
            throw XboxInternals::Error("Avatar award selection is invalid.");

        AvatarAwardData *award = &entry->gpd->avatarAwards.at(static_cast<size_t>(awardRow));

        StfsPackage newAsset(assetSavePath.toStdString(), StfsPackageFlags::Create | StfsPackageFlags::Female);
        created = true;
        newAsset.metaData->magic = Magic::PIRS;
        newAsset.metaData->certificate.ownerConsoleType = profile->metaData->certificate.ownerConsoleType;

        // unlock the asset
        newAsset.metaData->licenseData[0].bits = 1;

        // set all the needed metadata
        newAsset.metaData->contentType = ContentType::AvatarItem;
        newAsset.metaData->titleID = award->titleID;
        newAsset.metaData->displayName = award->name;

        newAsset.metaData->subCategory = award->subcategory;
        newAsset.metaData->colorizable = award->colorizable;
        QtHelpers::ParseHexStringBuffer(downloader->GetGUID().replace("-", "").toUpper(),
                                        newAsset.metaData->guid, 0x10);

        // The header describes the assets actually injected: a v1 asset is NXE,
        // a v2 asset is Natal, and both at once is NxeAndNatal (3), matching
        // retail LIVE packages. The STRB keeps its own per-asset value; this
        // byte is only the package-level hint.
        const bool hasV1 = !downloader->GetV1TempPath().isEmpty();
        const bool hasV2 = !downloader->GetV2TempPath().isEmpty();
        if (!hasV1 && !hasV2)
            throw XboxInternals::Error("The avatar asset download produced no asset files.");

        newAsset.metaData->skeletonVersion =
                (hasV1 && hasV2) ? SkeletonVersion::NxeAndNatal : (hasV2 ? SkeletonVersion::Natal : SkeletonVersion::Nxe);

        // Only the versions that were downloaded. A failure is reported: the
        // header already claims the asset, so a package without it is broken.
        if (hasV1)
            newAsset.InjectFile(downloader->GetV1TempPath().toStdString(), "asset.bin");
        if (hasV2)
            newAsset.InjectFile(downloader->GetV2TempPath().toStdString(), "asset_v2.bin");

        // get the thumbnail
        QByteArray baThumb;
        QBuffer buffThumb(&baThumb);
        buffThumb.open(QIODevice::WriteOnly);
        ui->imgAw->pixmap().save(&buffThumb, "PNG");
        newAsset.InjectData(reinterpret_cast<u8*>(baThumb.data()),
                XboxInternals::Narrow<u32>(baThumb.length(), "The thumbnail"), "icon.png");

        QByteArray baScaled;
        QBuffer buffScaled(&baScaled);
        buffScaled.open(QIODevice::WriteOnly);
        QPixmap scaled = ui->imgAw->pixmap().scaled(QSize(64, 64));
        scaled.save(&buffScaled, "PNG");
        const auto *thumbStart = reinterpret_cast<const u8*>(baScaled.constData());
        newAsset.metaData->thumbnailImage.assign(thumbStart, thumbStart + baScaled.size());
        newAsset.metaData->thumbnailImageSize = static_cast<u32>(newAsset.metaData->thumbnailImage.size());

        GameGpd *gpd = entry->gameGpd;
        if (gpd != nullptr && !gpd->thumbnail.image.empty())
        {
            newAsset.metaData->titleThumbnailImage = gpd->thumbnail.image;
        }
        else
        {
            newAsset.metaData->titleThumbnailImage.clear();
        }
        newAsset.metaData->titleThumbnailImageSize = static_cast<u32>(newAsset.metaData->titleThumbnailImage.size());

        // After the thumbnails: RebuildHashes writes only the volume descriptor
        // and the header hash, so header fields set after this are not saved.
        newAsset.metaData->WriteMetaData();

        // We created this package ourselves, so rebuilding the hashes is safe
        // even though PIRS signatures cannot be recomputed; Rehash() would
        // refuse and leave the file with a stale header hash.
        newAsset.RebuildHashes();

        // This slot runs from the downloader's own FinishedDownloading signal;
        // deleting it here would destroy the sender mid-emit.
        downloader->deleteLater();
        downloader = nullptr;

        statusBar->showMessage("Asset downloaded successfully", 3000);
        QMessageBox::information(this, "Asset Downloaded", "Successfully downloaded the avatar asset.");
    }
    catch (const std::exception &error)
    {
        fail("An error occurred while creating the asset package.\n\n" + QString::fromUtf8(error.what()));
    }
    catch (...)
    {
        fail("An unknown error occurred while creating the asset package.");
    }
}


void ProfileEditor::closeEvent(QCloseEvent *event)
{
    // A form that can't be saved (a bio that is too long) keeps the editor
    // open, so the changes aren't lost.
    if (ok && profilePresenter && !profilePresenter->save())
    {
        event->ignore();
        return;
    }
    event->accept();
}

ProfileEditor::~ProfileEditor()
{
    // Note: saving happens in closeEvent(), while the window is still visible
    // for the KV file dialog.

    // Abort any pending network requests to prevent QWaitCondition hang
    if (gameBoxArtManager)
        gameBoxArtManager->clearAccessCache();
    if (awardBoxArtManager)
        awardBoxArtManager->clearAccessCache();
    if (awardThumbnailManager)
        awardThumbnailManager->clearAccessCache();

    // The tab presenters point into the session's GPDs, and the session into
    // the package; the session removes its temporary files.
    achievements.reset();
    avatarAwards.reset();
    titles = nullptr;
    profilePresenter.reset();

    if (dispose)
        delete profile;

    delete ui;
}

void ProfileEditor::onSaveAchievementThumbnail(QPoint p)
{
    saveImage(p, ui->imgAch);
}

void ProfileEditor::onSaveAvatarAwardThumbnail(QPoint p)
{
    saveImage(p, ui->imgAw);
}

void ProfileEditor::saveImage(QPoint p, QLabel *imgLabel)
{
    if (imgLabel->pixmap().isNull())
        return;

    QPoint globalPos = imgLabel->mapToGlobal(p);
    QMenu contextMenu;

    contextMenu.addAction(QPixmap(":/Images/save.png"), "Save Image");
    QAction *selectedItem = contextMenu.exec(globalPos);

    if (selectedItem == nullptr)
        return;
    else if (selectedItem->text() == "Save Image")
    {
        QString saveFileName = QFileDialog::getSaveFileName(this, "Choose a place to save the thumbnail",
                QtHelpers::DefaultLocation() + "\\thumbnail.png", "*.png");

        if (saveFileName == "")
            return;

        imgLabel->pixmap().save(saveFileName, "PNG");
        QMessageBox::information(this, "Success", "Successfully saved thumbnail image");
    }
}

void ProfileEditor::replyFinishedBoxArt(QNetworkReply *aReply)
{
    QByteArray boxArt = aReply->readAll();
    if(boxArt.size() != 0 && !boxArt.contains("File not found."))
        ui->imgBoxArt->setPixmap(QPixmap::fromImage(QImage::fromData(boxArt)));
    else
        ui->imgBoxArt->setText("<i>Unable to download image.</i>");
}

void ProfileEditor::replyFinishedAwBoxArt(QNetworkReply *aReply)
{
    QByteArray boxArt = aReply->readAll();
    if(boxArt.size() != 0 && !boxArt.contains("File not found."))
    {
        ui->imgAwBoxArt->clear();
        ui->imgAwBoxArt->setPixmap(QPixmap::fromImage(QImage::fromData(boxArt)));
    }
    else
        ui->imgAwBoxArt->setText("<i>Unable to download image.</i>");
}

void ProfileEditor::on_btnExtractGPD_clicked()
{
    profilePresenter->extractGameGpd(ui->gamesList->currentIndex().row());
}

void ProfileEditor::on_btnExtractGPD_2_clicked()
{
    profilePresenter->extractAwardGpd(ui->aaGamelist->currentIndex().row());
}

void ProfileEditor::on_btnShowAll_clicked()
{
    ui->txtGameSearch->setText("");
    showAllGames();
}

void ProfileEditor::showAllGames()
{
    // show all the items
    for (int i = 0; i < ui->gamesList->topLevelItemCount(); i++)
        ui->gamesList->topLevelItem(i)->setHidden(false);
}

void ProfileEditor::showAllAwardGames()
{
    // show all the items
    for (int i = 0; i < ui->aaGamelist->topLevelItemCount(); i++)
        ui->aaGamelist->topLevelItem(i)->setHidden(false);
}

void ProfileEditor::on_btnAwardShowAll_clicked()
{
    ui->txtAwardGameSearch->setText("");
    showAllAwardGames();
}

void ProfileEditor::on_chxPasscode_stateChanged(int arg1)
{
    ui->cmbxPass1->setEnabled(arg1 >> 1);
    ui->cmbxPass2->setEnabled(arg1 >> 1);
    ui->cmbxPass3->setEnabled(arg1 >> 1);
    ui->cmbxPass4->setEnabled(arg1 >> 1);

    if (arg1 == 0)
    {
        ui->cmbxPass1->setCurrentIndex(0);
        ui->cmbxPass2->setCurrentIndex(0);
        ui->cmbxPass3->setCurrentIndex(0);
        ui->cmbxPass4->setCurrentIndex(0);
    }
}

void ProfileEditor::on_chxLIVE_stateChanged(int arg1)
{
    ui->cmbxNetwork->setEnabled(arg1 >> 1);
    profilePresenter->setLiveEnabled(arg1 != 0);
}

void ProfileEditor::on_txtGameSearch_textChanged(const QString & /*arg1*/)
{
    QList<QTreeWidgetItem*> itemsMatched = ui->gamesList->findItems(ui->txtGameSearch->text(),
            Qt::MatchContains);

    // hide all the items
    for (int i = 0; i < ui->gamesList->topLevelItemCount(); i++)
        ui->gamesList->topLevelItem(i)->setHidden(true);

    if (itemsMatched.count() == 0)
    {
        QtHelpers::SetErrorStyle(ui->txtGameSearch);
        return;
    }

    QtHelpers::ClearErrorStyle(ui->txtGameSearch);
    // add all the matched ones to the list
    for (int i = 0; i < itemsMatched.count(); i++)
        itemsMatched.at(i)->setHidden(false);
}

void ProfileEditor::on_txtAwardGameSearch_textChanged(const QString & /* arg1 */)
{
    QList<QTreeWidgetItem*> itemsMatched = ui->aaGamelist->findItems(ui->txtAwardGameSearch->text(),
            Qt::MatchContains);

    // hide all the items
    for (int i = 0; i < ui->aaGamelist->topLevelItemCount(); i++)
        ui->aaGamelist->topLevelItem(i)->setHidden(true);

    if (itemsMatched.count() == 0)
    {
        QtHelpers::SetErrorStyle(ui->txtAwardGameSearch);
        return;
    }

    QtHelpers::ClearErrorStyle(ui->txtAwardGameSearch);
    // add all the matched ones to the list
    for (int i = 0; i < itemsMatched.count(); i++)
        itemsMatched.at(i)->setHidden(false);
}

void ProfileEditor::on_tabWidget_currentChanged(int index)
{
    unlockEverything->setHidden(index == 0);
    unlockEverything->setEnabled(((index == 1) ? (ui->gamesList->topLevelItemCount() != 0) :
            (ui->aaGamelist->topLevelItemCount() != 0)));
}

void ProfileEditor::on_cmbxConsoleType_currentIndexChanged(int index)
{
    profilePresenter->setConsoleType(index == 0);
}

bool ProfileEditor::isOk()
{
    return ok;
}

///////////////////////////////////////////////////////////////////////////////
// Achievements and avatar awards: events go to the presenters, which call back
// through the view methods below (docs/MVP.md).
///////////////////////////////////////////////////////////////////////////////

using ProfileEditing::UnlockState;

namespace
{
    QString Grey(const QString &text)
    {
        return "<span style=\"color:#4f4f4f;\">" + text + "</span>";
    }

    QString LastPlayedText(const QDateTime &lastPlayed)
    {
        if (!lastPlayed.isValid())
            return "N/A";
        return lastPlayed.toString(QLocale::system().dateFormat(QLocale::ShortFormat));
    }

    QString UnlockedText(u32 unlocked, u32 total)
    {
        return QString("%1 out of %2 unlocked").arg(unlocked).arg(total);
    }

    bool StateFromIndex(int index, UnlockState *state)
    {
        if (index < 0 || index > static_cast<int>(UnlockState::UnlockedOnline))
            return false;
        *state = static_cast<UnlockState>(index);
        return true;
    }

    // Items for the achievement and award lists; selecting the first one must
    // not report back to the presenter, which selects it itself.
    void SelectFirst(QTreeWidget *list)
    {
        if (QTreeWidgetItem *first = list->topLevelItem(0))
        {
            list->setCurrentItem(first);
            first->setSelected(true);
        }
    }
}

void ProfileEditor::showStatus(const QString &message)
{
    statusBar->showMessage(message, 3000);
}

void ProfileEditor::showError(const QString &title, const QString &message)
{
    QMessageBox::critical(this, title, message);
}

void ProfileEditor::showWarning(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void ProfileEditor::showInformation(const QString &title, const QString &message)
{
    QMessageBox::information(this, title, message);
}

bool ProfileEditor::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No) ==
            QMessageBox::Yes;
}

void ProfileEditor::on_gamesList_itemSelectionChanged()
{
    if (achievements)
        achievements->selectGame(ui->gamesList->currentIndex().row());
}

void ProfileEditor::on_achievementsList_itemSelectionChanged()
{
    if (achievements)
        achievements->selectAchievement(ui->achievementsList->currentIndex().row());
}

void ProfileEditor::on_cmbxAchState_currentIndexChanged(int index)
{
    UnlockState state;
    if (achievements && StateFromIndex(index, &state))
        achievements->changeState(state);
}

void ProfileEditor::on_dteAchTimestamp_dateTimeChanged(const QDateTime &date)
{
    if (achievements)
        achievements->changeUnlockTime(date);
}

void ProfileEditor::on_btnUnlockAllAchvs_clicked()
{
    if (achievements)
        achievements->unlockAllInGame();
}

void ProfileEditor::on_btnCreateAch_clicked()
{
    const ProfileEditing::GameTitle *game = titles ? titles->game(ui->gamesList->currentIndex().row()) :
            nullptr;
    if (!achievements || game == nullptr || game->gpd == nullptr)
        return;

    AchievementEntry entry{};
    QImage thumbnail;
    AchievementCreationWizard wizard(game->gpd->gameName.ws, &thumbnail, &entry, this);
    wizard.exec();

    // The wizard fills in the entry only when it was finished.
    if (entry.structSize != 0x1C)
        return;

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QPixmap::fromImage(thumbnail).save(&buffer, "PNG");

    achievements->addAchievement(entry, png);
}

void ProfileEditor::on_aaGamelist_itemSelectionChanged()
{
    if (avatarAwards)
        avatarAwards->selectGame(ui->aaGamelist->currentIndex().row());
}

void ProfileEditor::on_avatarAwardsList_itemSelectionChanged()
{
    if (avatarAwards)
        avatarAwards->selectAward(ui->avatarAwardsList->currentIndex().row());
}

void ProfileEditor::on_cmbxAwState_currentIndexChanged(int index)
{
    UnlockState state;
    if (avatarAwards && StateFromIndex(index, &state))
        avatarAwards->changeState(state);
}

void ProfileEditor::on_dteAwTimestamp_dateTimeChanged(const QDateTime &date)
{
    if (avatarAwards)
        avatarAwards->changeUnlockTime(date);
}

void ProfileEditor::on_btnUnlockAllAwards_clicked()
{
    if (avatarAwards)
        avatarAwards->unlockAllInGame();
}

void ProfileEditor::onUnlockEverything()
{
    if (!confirm("Continue?",
            "Are you sure that you want to unlock all achievements and avatar awards offline?"))
        return;

    const int achievementGames = static_cast<int>(titles->games.size());
    const QString total = QString::number(achievementGames + static_cast<int>(titles->awardGames.size()));
    auto progress = [&](int done) {
        statusBar->showMessage("Unlocking... " + QString::number(done) + "/" + total);
        QApplication::processEvents();
    };

    progress(0);
    ui->tabWidget->setEnabled(false);
    if (achievements)
        achievements->unlockAllGames(progress);
    if (avatarAwards)
        avatarAwards->unlockAllGames([&](int done) { progress(achievementGames + done); });
    ui->tabWidget->setEnabled(true);

    // Both presenters end on their first game; the lists follow.
    for (QTreeWidget *list : { ui->gamesList, ui->aaGamelist })
    {
        const QSignalBlocker blocker(list);
        SelectFirst(list);
    }

    statusBar->showMessage("Successfully unlocked everything", 3000);
}

void ProfileEditor::showAchievements(const QList<ProfileEditing::AchievementRow> &rows)
{
    const QSignalBlocker blocker(ui->achievementsList);
    ui->achievementsList->clear();
    for (const ProfileEditing::AchievementRow &row : rows)
        appendAchievement(row);
    SelectFirst(ui->achievementsList);
}

void ProfileEditor::appendAchievement(const ProfileEditing::AchievementRow &row)
{
    QTreeWidgetItem *item = new QTreeWidgetItem(ui->achievementsList);
    item->setText(0, row.name);
    item->setText(1, ProfileEditing::StateName(row.state));
    item->setText(2, QString::number(row.gamerscore));
}

void ProfileEditor::setAchievementState(int row, UnlockState state)
{
    if (QTreeWidgetItem *item = ui->achievementsList->topLevelItem(row))
        item->setText(1, ProfileEditing::StateName(state));
}

void ProfileEditor::showGameSummary(const ProfileEditing::GameSummary &summary)
{
    ui->lblGameName->setText(Grey(summary.name));
    ui->lblGameTitleID->setText(Grey(summary.titleId));
    ui->lblGameLastPlayed->setText(Grey(LastPlayedText(summary.lastPlayed)));
    ui->lblGameAchvs->setText(Grey(UnlockedText(summary.achievementsUnlocked, summary.achievementCount)));
    ui->lblGameGamerscore->setText(Grey(UnlockedText(summary.gamerscoreUnlocked, summary.totalGamerscore)));
}

void ProfileEditor::requestGameBoxArt(const QString &url)
{
    gameBoxArtManager->get(QNetworkRequest(QUrl(url)));
}

void ProfileEditor::showAchievementDetails(const ProfileEditing::AchievementDetails &details)
{
    ui->lblAchName->setText(details.name);
    ui->lblAchLockDesc->setText("Locked: " + Grey(details.lockedDescription));
    ui->lblAchUnlDesc->setText("Unlocked: " + Grey(details.unlockedDescription));
    ui->lblAchType->setText("Type: " + Grey(details.type));
    ui->lblAchGamescore->setText(QString::number(details.gamerscore));

    {
        const QSignalBlocker blocker(ui->cmbxAchState);
        ui->cmbxAchState->setCurrentIndex(static_cast<int>(details.state));
    }

    if (!details.thumbnail.isEmpty())
        ui->imgAch->setPixmap(QPixmap::fromImage(QImage::fromData(details.thumbnail)));
    else
        ui->imgAch->setPixmap(QPixmap::fromImage(QImage(":/Images/HiddenAchievement.png")));
}

void ProfileEditor::showAchievementUnlockTime(const QDateTime &time, bool editable)
{
    const QSignalBlocker blocker(ui->dteAchTimestamp);
    ui->dteAchTimestamp->setDateTime(time);
    ui->dteAchTimestamp->setEnabled(editable);
}

void ProfileEditor::showGamerscore(u32 gamerscore)
{
    ui->lblGamerscore->setText(QString::number(gamerscore) + "G");
}

void ProfileEditor::showAwards(const QList<ProfileEditing::AwardRow> &rows)
{
    const QSignalBlocker blocker(ui->avatarAwardsList);
    ui->avatarAwardsList->clear();
    for (const ProfileEditing::AwardRow &row : rows)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(ui->avatarAwardsList);
        item->setText(0, row.name);
        item->setText(1, row.gender);
        item->setText(2, ProfileEditing::StateName(row.state));
    }
    SelectFirst(ui->avatarAwardsList);
}

void ProfileEditor::setAwardState(int row, UnlockState state)
{
    if (QTreeWidgetItem *item = ui->avatarAwardsList->topLevelItem(row))
        item->setText(2, ProfileEditing::StateName(state));
}

void ProfileEditor::showAwardGameSummary(const ProfileEditing::AwardGameSummary &summary)
{
    ui->lblAwGameName->setText(Grey(summary.name));
    ui->lblAwGameTitleID->setText(Grey(summary.titleId));
    ui->lblAwGameLastPlayed->setText(Grey(LastPlayedText(summary.lastPlayed)));
    ui->lblAwGameAwards->setText(Grey(UnlockedText(summary.awardsEarned, summary.awardCount)));
}

void ProfileEditor::requestAwardGameBoxArt(const QString &url)
{
    awardBoxArtManager->get(QNetworkRequest(QUrl(url)));
}

void ProfileEditor::showAwardDetails(const ProfileEditing::AwardDetails &details)
{
    ui->lblAwName->setText(details.name);
    ui->lblAwLockDesc->setText("Locked: " + Grey(details.lockedDescription));
    ui->lblAwUnlDesc->setText("Unlocked: " + Grey(details.unlockedDescription));
    ui->lblAwType->setText("Type: " + Grey(details.type.isEmpty() ? "<i>Unknown</i>" : details.type));
    ui->lblAwGender->setText("Gender: " + Grey(details.gender));
    ui->lblAwSecret->setText("Secret: " + Grey(details.secret ? "Yes" : "No"));

    const QSignalBlocker blocker(ui->cmbxAwState);
    ui->cmbxAwState->setCurrentIndex(static_cast<int>(details.state));
}

void ProfileEditor::showAwardUnlockTime(const QDateTime &time, bool editable)
{
    const QSignalBlocker blocker(ui->dteAwTimestamp);
    ui->dteAwTimestamp->setDateTime(time);
    ui->dteAwTimestamp->setEnabled(editable);
}

namespace
{
    // Where requestAwardImage() keeps the award's IDs on the network request.
    const auto kAwardTitleIdAttribute = static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User + 1);
    const auto kAwardImageIdAttribute = static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User + 2);
}

void ProfileEditor::requestAwardImage(const QString &url, u32 titleId, u32 imageId)
{
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(kAwardTitleIdAttribute, titleId);
    request.setAttribute(kAwardImageIdAttribute, imageId);
    pendingAwardImageUrl = url;
    awardThumbnailManager->get(request);
}

void ProfileEditor::replyFinishedAwImg(QNetworkReply *aReply)
{
    const QByteArray imageData = aReply->readAll();
    const QImage image = (imageData.isEmpty() || imageData.contains("File not found.")) ? QImage() :
            QImage::fromData(imageData);

    // Only the award still on screen gets to show its image.
    if (aReply->request().url().toString() == pendingAwardImageUrl)
    {
        ui->imgAw->clear();
        if (image.isNull())
            ui->imgAw->setText("<i>Unable to download image.</i>");
        else
            ui->imgAw->setPixmap(QPixmap::fromImage(image));
    }

    if (image.isNull() || !ok || !avatarAwards)
        return;

    // The game GPD keeps a 64x64 copy so the dashboard can show the award.
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QPixmap::fromImage(image).scaled(64, 64).save(&buffer, "PNG");

    avatarAwards->awardImageLoaded(aReply->request().attribute(kAwardTitleIdAttribute).toUInt(),
            aReply->request().attribute(kAwardImageIdAttribute).toUInt(), png);
}

///////////////////////////////////////////////////////////////////////////////
// The front page: ProfilePresenter fills it, reads it back on save and follows
// the LIVE and console type boxes.
///////////////////////////////////////////////////////////////////////////////

namespace
{
    QPixmap Picture(const QByteArray &data, const QString &fallback)
    {
        QPixmap picture;
        if (!data.isEmpty())
            picture = QPixmap::fromImage(QImage::fromData(data));
        if (picture.isNull() && !fallback.isEmpty())
            picture = QPixmap(fallback);
        return picture;
    }

    void FillTitleList(QTreeWidget *list, const QList<ProfileEditing::TitleListEntry> &entries)
    {
        const QSignalBlocker blocker(list);
        list->clear();
        for (const ProfileEditing::TitleListEntry &entry : entries)
        {
            QTreeWidgetItem *item = new QTreeWidgetItem(list);
            item->setText(0, entry.name);
            item->setIcon(0, QIcon(Picture(entry.thumbnail, ":/Images/HiddenAchievement.png")));
        }
    }
}

void ProfileEditor::showProfile(const ProfileEditing::ProfileInfo &info,
        const ProfileEditing::GamercardForm &form)
{
    ui->lblLanguage->setText(info.language);
    ui->lblSubscriptionTier->setText(info.subscriptionTier);
    ui->lblParentalControlled->setText(info.parentalControlled ? "Yes" : "No");
    ui->lblCreditCard->setText(info.creditCard ? "Yes" : "No");
    ui->lblXUID->setText(info.xuid);
    showGamerscore(info.gamerscore);
    ui->imgGamerpicture->setPixmap(Picture(info.gamerPicture, QString()));
    ui->imgAvatar->setPixmap(Picture(info.avatarImage, ":/Images/avatar-body.png"));

    // Filling the boxes isn't an edit: no new XUID, no console type change.
    {
        const QSignalBlocker console(ui->cmbxConsoleType), live(ui->chxLIVE), passcode(ui->chxPasscode);
        ui->cmbxConsoleType->setCurrentIndex(info.devKit ? 0 : 1);
        ui->chxLIVE->setChecked(form.liveEnabled);
        ui->chxPasscode->setChecked(form.passcodeEnabled);
    }

    ui->txtGamertag->setText(form.gamertag);
    ui->chxRecovering->setChecked(form.recovering);
    QComboBox *const passcode[] = { ui->cmbxPass1, ui->cmbxPass2, ui->cmbxPass3, ui->cmbxPass4 };
    for (size_t i = 0; i < std::size(passcode); i++)
    {
        passcode[i]->setCurrentIndex(form.passcode[i]);
        passcode[i]->setEnabled(form.passcodeEnabled);
    }

    if (form.network == ProfileEditing::GamercardForm::kOtherNetwork)
        ui->cmbxNetwork->addItem(form.otherNetwork);
    ui->cmbxNetwork->setCurrentIndex(form.network);
    ui->cmbxNetwork->setEnabled(form.liveEnabled);

    ui->txtName->setText(form.name);
    ui->txtMotto->setText(form.motto);
    ui->txtLocation->setText(form.location);
    ui->txtBio->setPlainText(form.bio);
    ui->cmbxGamerzone->setCurrentIndex(form.zone);
    ui->cmbxRegion->setCurrentIndex(form.region);
    ui->cmbxTenure->setCurrentIndex(form.yearsOnLive);
    ui->spnRep->setValue(form.reputation);
}

void ProfileEditor::showTitleLists(const QList<ProfileEditing::TitleListEntry> &games,
        const QList<ProfileEditing::TitleListEntry> &awardGames)
{
    FillTitleList(ui->gamesList, games);
    FillTitleList(ui->aaGamelist, awardGames);
}

ProfileEditing::GamercardForm ProfileEditor::gamercardForm() const
{
    ProfileEditing::GamercardForm form;
    form.gamertag = ui->txtGamertag->text();
    form.liveEnabled = ui->chxLIVE->isChecked();
    form.recovering = ui->chxRecovering->isChecked();
    form.passcodeEnabled = ui->chxPasscode->isChecked();
    form.passcode = { ui->cmbxPass1->currentIndex(), ui->cmbxPass2->currentIndex(),
                      ui->cmbxPass3->currentIndex(), ui->cmbxPass4->currentIndex() };
    form.network = ui->cmbxNetwork->currentIndex();

    form.name = ui->txtName->text();
    form.motto = ui->txtMotto->text();
    form.location = ui->txtLocation->text();
    form.bio = ui->txtBio->toPlainText();
    form.zone = ui->cmbxGamerzone->currentIndex();
    form.region = ui->cmbxRegion->currentIndex();
    form.yearsOnLive = ui->cmbxTenure->currentIndex();
    form.reputation = ui->spnRep->value();
    return form;
}

void ProfileEditor::showXuid(const QString &xuid)
{
    ui->lblXUID->setText(xuid);
}

QString ProfileEditor::keyVaultPath(bool devKit)
{
    return QString::fromStdString(QtHelpers::GetKVPath(devKit ? ConsoleType::DevKit : ConsoleType::Retail, this));
}

QString ProfileEditor::askGpdSavePath(const QString &fileName)
{
    return QFileDialog::getSaveFileName(this, "Choose a place to save the Gpd",
            QtHelpers::DefaultLocation() + "/" + fileName, "Gpd File (*.gpd *.fit);;All Files (*.*)");
}
