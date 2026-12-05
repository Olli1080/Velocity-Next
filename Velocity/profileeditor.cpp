#include "profileeditor.h"
#include "ui_profileeditor.h"

#include <QSignalBlocker>

ProfileEditor::ProfileEditor(QStatusBar *statusBar, StfsPackage *profile, bool dispose,
        QWidget *parent) :
    QDialog(parent), ui(new Ui::ProfileEditor), profile(profile), PEC(nullptr), dashGpd(nullptr),
    account(nullptr), downloader(nullptr), dispose(dispose), statusBar(statusBar)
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

    // verify that the package is a profile
    if (profile->metaData->contentType != Profile)
    {
        ok = false;
        QMessageBox::critical(this, "Invalid Package", "Package opened isn't a profile.\n");
        return;
    }

    // make sure the dashboard gpd exists
    if (!profile->FileExists("FFFE07D1.gpd"))
    {
        ok = false;
        QMessageBox::critical(this, "File Not Found", "Dashboard Gpd, FFFE07D1.gpd, wasn't found.\n");
        return;
    }

    // make sure the account file exists
    if (!profile->FileExists("Account"))
    {
        ok = false;
        QMessageBox::critical(this, "File Not Found", "The Account file wasn't found.\n");
        return;
    }

    // setup the ui context menu stuff
    connect(ui->imgAch, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(onSaveAchievementThumbnail(QPoint)));
    connect(ui->imgAw, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(onSaveAvatarAwardThumbnail(QPoint)));

    ///////////////////////////////////
    // LOAD FRONT PAGE
    ///////////////////////////////////

    try
    {
        statusBar->showMessage("Loading profile...");

        // extract the account file
    accountTempPath = (QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
        "").replace("}", "").replace("-", "")).toStdString();
    profile->ExtractFile("Account", accountTempPath);
    if (!accountTempPath.empty())
    {
        tempFiles.push_back(accountTempPath);
    }

        // parse the account file
        account = new Account(accountTempPath, true, profile->metaData->certificate.ownerConsoleType);

        // load all of the account information
        ui->txtGamertag->setText(QString::fromStdWString(account->GetGamertag()));
        ui->lblLanguage->setText(QString::fromStdString(AccountHelpers::ConsoleLanguageToString(
                    account->GetLanguage())));
        ui->lblSubscriptionTier->setText(QString::fromStdString(AccountHelpers::SubscriptionTierToString(
                    account->GetSubscriptionTier())));
        ui->lblParentalControlled->setText(((account->IsParentalControlled()) ? "Yes" : "No"));
        ui->lblCreditCard->setText(((account->IsPaymentInstrumentCreditCard()) ? "Yes" : "No"));
        ui->lblXUID->setText(QString::number(account->GetXUID(), 16).toUpper());
        ui->chxLIVE->setCheckState((Qt::CheckState)(account->IsLiveEnabled() << 1));
        ui->chxRecovering->setCheckState((Qt::CheckState)(account->IsRecovering() << 1));
        ui->chxPasscode->setCheckState((Qt::CheckState)(account->IsPasscodeEnabled() << 1));
        ui->cmbxConsoleType->setCurrentIndex((profile->metaData->certificate.ownerConsoleType == DevKit) ?
                0 : 1);

        // load passcode
        u8 passCode[4];
        account->GetPasscode(passCode);
        ui->cmbxPass1->setCurrentIndex(passCode[0]);
        ui->cmbxPass2->setCurrentIndex(passCode[1]);
        ui->cmbxPass3->setCurrentIndex(passCode[2]);
        ui->cmbxPass4->setCurrentIndex(passCode[3]);

        switch (account->GetServiceProvider())
        {
            case ProductionNet:
                ui->cmbxNetwork->setCurrentIndex(0);
                break;
            case PartnerNet:
                ui->cmbxNetwork->setCurrentIndex(1);
                break;
            case LiveDisabled:
                ui->cmbxNetwork->setEnabled(false);
                break;
            default:
                ui->cmbxNetwork->addItem(QString::fromStdString(AccountHelpers::XboxLiveServiceProviderToString(
                            account->GetServiceProvider())));
                break;
        }

        // disable the controls that won't be used
        ui->cmbxPass1->setEnabled(account->IsPasscodeEnabled());
        ui->cmbxPass2->setEnabled(account->IsPasscodeEnabled());
        ui->cmbxPass3->setEnabled(account->IsPasscodeEnabled());
        ui->cmbxPass4->setEnabled(account->IsPasscodeEnabled());
        ui->cmbxNetwork->setEnabled(account->IsLiveEnabled());

        // populate the years on live combo box
        for (u32 i = 0; i <= 20; i++)
            ui->cmbxTenure->addItem(QString::number(i));

        // populate the regions combo box
        for (u32 i = 0; i < 109; i++)
            ui->cmbxRegion->addItem(regions[i].name);

    // load the gamerpicture
    if (!profile->metaData->thumbnailImage.empty())
    {
        QByteArray imageBuff(reinterpret_cast<const char*>(profile->metaData->thumbnailImage.data()),
            static_cast<int>(profile->metaData->thumbnailImage.size()));
        ui->imgGamerpicture->setPixmap(QPixmap::fromImage(QImage::fromData(imageBuff)));
    }
    else
    {
        ui->imgGamerpicture->setPixmap(QPixmap());
    }

        // extract the dashboard gpd
    dashGpdTempPath = (QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
        "").replace("}", "").replace("-", "")).toStdString();
    profile->ExtractFile("FFFE07D1.gpd", dashGpdTempPath);
    if (!dashGpdTempPath.empty())
    {
        tempFiles.push_back(dashGpdTempPath);
    }

        // parse the dashboard gpd
        dashGpd = new DashboardGpd(dashGpdTempPath);

        // load all the goodies
        if (dashGpd->gamerName.entry.type == 0)
            addToDashGpd(&dashGpd->gamerName, UnicodeString, GamercardUserName);
        else
            ui->txtName->setText(QString::fromStdWString(dashGpd->gamerName.str));

        if (dashGpd->gamerscoreUnlocked.entry.type == 0)
        {
            addToDashGpd(&dashGpd->gamerscoreUnlocked, Int32, GamercardCred);
            ui->lblGamerscore->setText("0G");
        }
        else
            ui->lblGamerscore->setText(QString::number(dashGpd->gamerscoreUnlocked.int32) + "G");

        if (dashGpd->achievementsUnlocked.entry.type == 0)
            addToDashGpd(&dashGpd->achievementsUnlocked, Int32, GamercardAchievementsEarned);

        if (dashGpd->motto.entry.type == 0)
            addToDashGpd(&dashGpd->motto, UnicodeString, GamercardMotto);
        else
            ui->txtMotto->setText(QString::fromStdWString(dashGpd->motto.str));

        if (dashGpd->gamerLocation.entry.type == 0)
            addToDashGpd(&dashGpd->gamerLocation, UnicodeString, GamercardUserLocation);
        else
            ui->txtLocation->setText(QString::fromStdWString(dashGpd->gamerLocation.str));

        if (dashGpd->gamerzone.entry.type == 0)
            addToDashGpd(&dashGpd->gamerzone, Int32, GamercardZone);
        else
            ui->cmbxGamerzone->setCurrentIndex(dashGpd->gamerzone.int32);

        if (dashGpd->gamercardRegion.entry.type == 0)
            addToDashGpd(&dashGpd->gamercardRegion, Int32, GamercardRegion);
        else
        {
            // find the index of the gamer's region
            for (int i = 0; i < 109; i++)
                if (regions[i].value == dashGpd->gamercardRegion.int32)
                    ui->cmbxRegion->setCurrentIndex(i);
        }

        if (dashGpd->yearsOnLive.entry.type == 0)
            addToDashGpd(&dashGpd->yearsOnLive, Int32, YearsOnLive);
        else
            ui->cmbxTenure->setCurrentIndex(dashGpd->yearsOnLive.int32);

        if (dashGpd->reputation.entry.type == 0)
            addToDashGpd(&dashGpd->reputation, Float, GamercardRep);
        else
            ui->spnRep->setValue(dashGpd->reputation.floatData);

        if (dashGpd->gamerBio.entry.type == 0)
            addToDashGpd(&dashGpd->gamerBio, UnicodeString, GamercardUserBio);
        else
            ui->txtBio->setPlainText(QString::fromStdWString(dashGpd->gamerBio.str));

        // load the avatar image
        if (dashGpd->avatarImage.entry.type != 0)
        {
            QByteArray imageBuff(reinterpret_cast<const char*>(dashGpd->avatarImage.image.data()),
                    static_cast<int>(dashGpd->avatarImage.image.size()));
            ui->imgAvatar->setPixmap(QPixmap::fromImage(QImage::fromData(imageBuff)));
        }
        else
            ui->imgAvatar->setPixmap(QPixmap::fromImage(QImage(":/Images/avatar-body.png")));
    }
    catch (string error)
    {
        QMessageBox::critical(this, "Error",
                "An error has occurred while loading the profile.\n\n" + QString::fromStdString(error));
        ok = false;
        return;
    }
    catch (...)
    {
        QMessageBox::critical(this, "Error", "An unknown error has occurred while loading the profile.");
        ok = false;
        return;
    }

    QApplication::processEvents();


    ////////////////////////////
    // LOAD ACHIEVEMENTS
    ////////////////////////////

    QMap<QString, GpdPaths> paths;

    // load all the games played
    for (u32 i = 0; i < dashGpd->gamesPlayed.size(); i++)
    {
        // if the game doesn't have any achievements, no need to load it
        if (dashGpd->gamesPlayed.at(i).achievementCount == 0 &&
                dashGpd->gamesPlayed.at(i).avatarAwardCount == 0)
            continue;

        QString titleIDStr = QString::number(dashGpd->gamesPlayed.at(i).titleID, 16).toUpper();
        // make sure the corresponding gpd exists
        QString gpdName = titleIDStr + ".gpd";
        if (!profile->FileExists(gpdName.toStdString()))
        {
            ok = false;
            QMessageBox::critical(this, "File Not Found", "Couldn't find file \"" + gpdName + "\".");
            return;
        }

        // extract the gpd
        string tempPath = (QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
                "").replace("}", "").replace("-", "")).toStdString();
        profile->ExtractFile(gpdName.toStdString(), tempPath);
        if (!tempPath.empty())
            tempFiles.push_back(tempPath);

        // Only create cached copy if anonymous data sharing is enabled
        if (anonDataEnabled)
        {
            QString newPath = QString::fromStdString(tempPath + "_C");
            QFile::copy(QString::fromStdString(tempPath), newPath);
            paths[titleIDStr].gameGpd = newPath;
        }
        else
        {
            paths[titleIDStr].gameGpd = "";
        }
        paths[titleIDStr].awardGpd = "";

        // parse the gpd
        GameGpd *gpd;
        try
        {
            gpd = new GameGpd(tempPath);
        }
        catch (string error)
        {
            ok = false;
            QMessageBox::critical(this, "File Load Error",
                    "Error loading game Gpd, '" + gpdName + "'.\n\n" + QString::fromStdString(error));
            return;
        }

        // if there aren't any achievements for it, then don't add it to the game list
        if (dashGpd->gamesPlayed.at(i).achievementCount != 0)
        {
            titles.games.push_back({ gpd, &dashGpd->gamesPlayed.at(i), false, tempPath,
                                     gpdName.toStdString() });
        }

        // if there are avatar awards then add it to the vector
        if (dashGpd->gamesPlayed.at(i).avatarAwardCount != 0)
        {
            titles.awardGames.push_back({ gpd, &dashGpd->gamesPlayed.at(i), nullptr, false, "", "" });
        }

        // create the tree widget item
        QTreeWidgetItem *item = new QTreeWidgetItem;
        item->setText(0, QString::fromStdWString(gpd->gameName.ws));

        // set the thumbnail
        if (!gpd->thumbnail.image.empty())
        {
            QByteArray imageBuff(reinterpret_cast<const char*>(gpd->thumbnail.image.data()),
                    static_cast<int>(gpd->thumbnail.image.size()));
            item->setIcon(0, QIcon(QPixmap::fromImage(QImage::fromData(imageBuff))));
        }
        else
            item->setIcon(0, QIcon(QPixmap(":/Images/HiddenAchievement.png")));

        // add the item to the list
        if (dashGpd->gamesPlayed.at(i).achievementCount != 0)
            ui->gamesList->insertTopLevelItem(ui->gamesList->topLevelItemCount(), item);

        // add it to the avatar award game list if needed
        if (dashGpd->gamesPlayed.at(i).avatarAwardCount != 0)
            ui->aaGamelist->insertTopLevelItem(ui->aaGamelist->topLevelItemCount(), new QTreeWidgetItem(*item));

        QApplication::processEvents();
    }

    titles.dashboard = dashGpd;
    achievements = std::make_unique<ProfileEditing::AchievementsPresenter>(titles,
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

    /////////////////////////
    // LOAD AVATAR AWARDS
    /////////////////////////

    // make sure the PEC file exists
    bool pecExists = profile->FileExists("PEC");
    if (!pecExists && !titles.awardGames.empty())
    {
        ok = false;
        QMessageBox::critical(this, "File Not Found",
                "Games have been found with avatar awards, but no PEC file exists.\n");
        ui->tabAvatarAwards->setEnabled(false);
        return;
    }
    else if (!pecExists)
    {
        ui->tabAvatarAwards->setEnabled(false);
        statusBar->showMessage("Profile loaded successfully", 3000);
        return;
    }

    try
    {
        // extract the PEC file
    pecTempPath = (QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{", "").replace("}",
        "").replace("-", "")).toStdString();
    profile->ExtractFile("PEC", pecTempPath);
    if (!pecTempPath.empty())
        tempFiles.push_back(pecTempPath);
    }
    catch (string error)
    {
        QMessageBox::critical(this, "Error",
                "An error has occurred while extracting the PEC.\n\n" + QString::fromStdString(error));
        ok = false;
        return;
    }

    // parse the PEC STFS package
    try
    {
        PEC = new StfsPackage(pecTempPath, StfsPackagePEC);
    }
    catch (string error)
    {
        ok = false;
        QMessageBox::critical(this, "File Load Error",
                "Error loading PEC file.\n\n" + QString::fromStdString(error));
        return;
    }

    // extract and parse all of the Gpds in the PEC
    for (ProfileEditing::AwardTitle &awardGame : titles.awardGames)
    {
        QString titleIDStr = QString::number(awardGame.title->titleID, 16).toUpper();

        // get the name of the Gpd in the PEC
        QString gpdName = titleIDStr + ".gpd";

        // make sure the Gpd exists
        if (!PEC->FileExists(gpdName.toStdString()))
        {
            ok = false;
            QMessageBox::critical(this, "File Not Error",
                    "Avatar Award Gpd '" + gpdName + "' was not found in the PEC.\n");
            return;
        }

        // extract the avatar award Gpd
    string tempGpdName = (QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
        "").replace("}", "").replace("-", "")).toStdString();
    PEC->ExtractFile(gpdName.toStdString(), tempGpdName);
    if (!tempGpdName.empty())
    {
        tempFiles.push_back(tempGpdName);
    }

        // Only create cached copy if anonymous data sharing is enabled
        if (anonDataEnabled)
        {
            QString newPath = QString::fromStdString(tempGpdName + "_C");
            QFile::copy(QString::fromStdString(tempGpdName), newPath);
            paths[titleIDStr].awardGpd = newPath;
        }
        else
        {
            paths[titleIDStr].awardGpd = "";
        }

        // parse the avatar award gpd
        AvatarAwardGpd *gpd;
        try
        {
            gpd = new AvatarAwardGpd(tempGpdName);
        }
        catch (string error)
        {
            ok = false;
            QMessageBox::critical(this, "File Load Error",
                    "Error loading the Avatar Award Gpd '" + gpdName + "'.\n\n" + QString::fromStdString(error));
            return;
        }
        awardGame.gpd = gpd;
        awardGame.tempPath = tempGpdName;
        awardGame.gpdName = gpdName.toStdString();

        QApplication::processEvents();
    }

    avatarAwards = std::make_unique<ProfileEditing::AvatarAwardsPresenter>(titles,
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

    // setup the context menu
    ui->avatarAwardsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->avatarAwardsList, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showAvatarContextMenu(QPoint)));

    statusBar->showMessage("Profile loaded successfully", 3000);

    QStringList gameGpds, awardGpds, titleIDs;
    foreach (QString key, paths.keys())
    {
        titleIDs.push_back(key);
        gameGpds.push_back(paths[key].gameGpd);
        awardGpds.push_back(paths[key].awardGpd);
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
        int button = QMessageBox::question(this, "Warning",
                "You are about to download an avatar award file. Unfortunately the awards downloaded like this will only work on a JTAG/RGH/Dev.\n\nDo you want to continue?",
                QMessageBox::Yes, QMessageBox::No);

        if (button != QMessageBox::Yes)
            return;

        int gameRow = ui->aaGamelist->currentIndex().row();
        int awardRow = ui->avatarAwardsList->currentIndex().row();
        ProfileEditing::AwardTitle *entry = titles.awardGame(gameRow);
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
    try
    {
        int gameRow = ui->aaGamelist->currentIndex().row();
        int awardRow = ui->avatarAwardsList->currentIndex().row();
        ProfileEditing::AwardTitle *entry = titles.awardGame(gameRow);
        if (entry == nullptr || entry->gpd == nullptr || awardRow < 0 ||
                static_cast<size_t>(awardRow) >= entry->gpd->avatarAwards.size())
            throw string("Avatar award selection is invalid.");

        AvatarAwardData *award = &entry->gpd->avatarAwards.at(static_cast<size_t>(awardRow));

        StfsPackage newAsset(assetSavePath.toStdString(), StfsPackageCreate | StfsPackageFemale);
        newAsset.metaData->magic = PIRS;
        newAsset.metaData->certificate.ownerConsoleType = profile->metaData->certificate.ownerConsoleType;

        // unlock the asset
        newAsset.metaData->licenseData[0].bits = 1;

        // set all the needed metadata
        newAsset.metaData->contentType = AvatarItem;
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
            throw string("The avatar asset download produced no asset files.");

        newAsset.metaData->skeletonVersion =
                (hasV1 && hasV2) ? NxeAndNatal : (hasV2 ? Natal : Nxe);
        newAsset.metaData->WriteMetaData();

        try
        {
            newAsset.InjectFile(downloader->GetV1TempPath().toStdString(), "asset.bin");
        }
        catch (...) { }

        try
        {
            newAsset.InjectFile(downloader->GetV2TempPath().toStdString(), "asset_v2.bin");
        }
        catch (...) { }

        // get the thumbnail
        QByteArray baThumb;
        QBuffer buffThumb(&baThumb);
        buffThumb.open(QIODevice::WriteOnly);
        ui->imgAw->pixmap().save(&buffThumb, "PNG");
        newAsset.InjectData((u8*)baThumb.data(), baThumb.length(), "icon.png");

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
    catch (string error)
    {
        QMessageBox::critical(this, "Error",
                              "An error occurred while creating the asset package.\n\n" + QString::fromStdString(error));
    }
    catch (...)
    {
        QMessageBox::critical(this, "Error", "An unknown error occurred while creating the asset package.");
    }
}


void ProfileEditor::addToDashGpd(SettingEntry *entry, SettingEntryType type, u64 id)
{
    entry->type = type;

    switch (type)
    {
        default: break;
        case Context:
            break;
        case Int32:
        case Int64:
        case Float:
        case Double:
        case TimeStamp:
            entry->int32 = 0;
            break;
        case Binary:
            entry->binaryData.clear();
            break;
        case UnicodeString:
            entry->str.clear();
            break;
    }

    dashGpd->CreateSettingEntry(entry, id);
}

void ProfileEditor::closeEvent(QCloseEvent *event)
{
    if (ok)
    {
        try
        {
            saveAll();
            statusBar->showMessage("Saved all changes", 3000);
            event->accept();
        }
        catch (string error)
        {
            QMessageBox::critical(this, "Error",
                    "An error occurred while saving the profile.\n\n" + QString::fromStdString(error));
            event->accept(); // Accept even on error to allow closing
        }
    }
    else
    {
        event->accept();
    }
}

ProfileEditor::~ProfileEditor()
{
    // Note: saveAll() is now called in closeEvent(), not here
    // This ensures the KV file dialog appears while the window is still visible

    // Abort any pending network requests to prevent QWaitCondition hang
    if (gameBoxArtManager)
        gameBoxArtManager->clearAccessCache();
    if (awardBoxArtManager)
        awardBoxArtManager->clearAccessCache();
    if (awardThumbnailManager)
        awardThumbnailManager->clearAccessCache();

    // The presenters only point into the GPDs freed below.
    achievements.reset();
    avatarAwards.reset();

    // free all the game gpd memory
    for (const ProfileEditing::GameTitle &game : titles.games)
        delete game.gpd;

    // free all of the avatar award gpds; a game without achievements owns its
    // game GPD here, since it is not in titles.games
    for (const ProfileEditing::AwardTitle &awardGame : titles.awardGames)
    {
        if (awardGame.title->achievementCount == 0)
            delete awardGame.gameGpd;
        delete awardGame.gpd;
    }

    if (dashGpd != nullptr)
    {
        dashGpd->Close();
        delete dashGpd;
    }

    if (account != nullptr)
        delete account;

    if (dispose)
        delete profile;

    // delete all of the temp files
    for (u32 i = 0; i < tempFiles.size(); i++)
    {
        const std::string &tempPath = tempFiles.at(i);
        if (tempPath.empty())
        {
            qWarning() << "ProfileEditor: Skipping empty temp file entry" << i;
            continue;
        }

        const QString primaryPath = QString::fromStdString(tempPath);
        if (!primaryPath.isEmpty() && QFile::exists(primaryPath) && !QFile::remove(primaryPath))
            qWarning() << "ProfileEditor: Failed to remove temp file" << primaryPath;

        // Also remove the cached _C copy used by GpdUploader
        const QString cachedPath = primaryPath + "_C";
        if (!cachedPath.isEmpty() && QFile::exists(cachedPath) && !QFile::remove(cachedPath))
            qWarning() << "ProfileEditor: Failed to remove cached file" << cachedPath;
    }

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
    const ProfileEditing::GameTitle *game = titles.game(ui->gamesList->currentIndex().row());
    if (game == nullptr)
        return;

    QString gpdName = QString::number(game->title->titleID, 16).toUpper() + ".gpd";
    QString filePath = QFileDialog::getSaveFileName(this, "Choose a place to save the Gpd",
            QtHelpers::DefaultLocation() + "/" + gpdName, "Gpd File (*.gpd *.fit);;All Files (*.*)");

    if (filePath == "")
        return;

    try
    {
        profile->ExtractFile(gpdName.toStdString(), filePath.toStdString());
        statusBar->showMessage("Extracted Gpd successfully", 3000);
        QMessageBox::information(this, "Success",
                "Successfully extracted " + gpdName + " from your profile.\n");
    }
    catch (string error)
    {
        QMessageBox::critical(this, "Error",
                "Failed to extract " + gpdName + ".\n\n" + QString::fromStdString(error));
    }
}

void ProfileEditor::on_btnExtractGPD_2_clicked()
{
    const ProfileEditing::AwardTitle *awardGame = titles.awardGame(ui->aaGamelist->currentIndex().row());
    if (awardGame == nullptr)
        return;

    QString gpdName = QString::number(awardGame->title->titleID, 16).toUpper() + ".gpd";
    QString filePath = QFileDialog::getSaveFileName(this, "Choose a place to save the Gpd",
            QtHelpers::DefaultLocation() + "/" + gpdName, "Gpd File (*.gpd *.fit);;All Files (*.*)");

    if (filePath == "")
        return;

    try
    {
        PEC->ExtractFile(gpdName.toStdString(), filePath.toStdString());
        statusBar->showMessage("Extracted Gpd successfully", 3000);
        QMessageBox::information(this, "Success",
                "Successfully extracted " + gpdName + " from your profile.\n");
    }
    catch (string error)
    {
        QMessageBox::critical(this, "Error",
                "Failed to extract " + gpdName + ".\n\n" + QString::fromStdString(error));
    }
}

void ProfileEditor::saveAll()
{
    // validate the bio length
    if (ui->txtBio->toPlainText().length() > 499)
    {
        QMessageBox::warning(this, "Invalid Length",
                "The length of a gamer's bio must be less than or equal to 499 characters.\n");
        return;
    }

    string path = QtHelpers::GetKVPath(profile->metaData->certificate.ownerConsoleType, this);
    
    // Warn user if no KV was provided
    if (path == "")
    {
        QMessageBox::warning(this, "Warning",
                "No KV supplied. Profile not resigned.\n\nTo resign, close and reopen the profile with a KV file.");
    }

    // save the avatar awards
    if (PEC != nullptr)
    {
        // put all the avatar award gpds back in the PEC
        for (const ProfileEditing::AwardTitle &awardGame : titles.awardGames)
            if (awardGame.modified)
                PEC->ReplaceFile(awardGame.tempPath, awardGame.gpdName);

        PEC->metaData->WriteMetaData();

        bool pecResigned = true;
        if (path != "")
        {
            try
            {
                PEC->Resign(path);
            }
            catch (const std::string &error)
            {
                QMessageBox::critical(this, "Resign Failed",
                        "The avatar award package could not be resigned.\n\n" +
                                QString::fromStdString(error));
                pecResigned = false;
            }
            catch (const std::exception &error)
            {
                QMessageBox::critical(this, "Resign Failed",
                        "The avatar award package could not be resigned.\n\n" + QString(error.what()));
                pecResigned = false;
            }
        }

        delete PEC;

        if (pecResigned)
            profile->ReplaceFile(pecTempPath, "PEC");
    }

    // save the achievements
    for (const ProfileEditing::GameTitle &game : titles.games)
        if (game.modified)
            profile->ReplaceFile(game.tempPath, game.gpdName);


    // save all of the stuff on the front page

    // gamertag
    account->SetGamertag(ui->txtGamertag->text().toStdWString());
    account->SetPasscodeEnabled(ui->chxPasscode->checkState() >> 1);
    account->SetLiveEnabled(ui->chxLIVE->checkState() >> 1);
    account->SetRecovering(ui->chxRecovering->checkState() >> 1);

    u8 passcode[4] = { (u8)ui->cmbxPass1->currentIndex(), (u8)ui->cmbxPass2->currentIndex(), (u8)ui->cmbxPass3->currentIndex(), (u8)ui->cmbxPass4->currentIndex() };
    account->SetPasscode(passcode);

    switch (ui->cmbxNetwork->currentIndex())
    {
        case 0:
            account->SetOnlineServiceProvider(ProductionNet);
            break;
        case 1:
            account->SetOnlineServiceProvider(PartnerNet);
            break;
    }

    account->Save(profile->metaData->certificate.ownerConsoleType);
    profile->ReplaceFile(accountTempPath, "Account");

    // gamer name
    wstring temp = ui->txtName->text().toStdWString();
    dashGpd->gamerName.str = temp;
    dashGpd->WriteSettingEntry(dashGpd->gamerName);

    // motto
    temp = ui->txtMotto->text().toStdWString();
    dashGpd->motto.str = temp;
    dashGpd->WriteSettingEntry(dashGpd->motto);

    // location
    temp = ui->txtLocation->text().toStdWString();
    dashGpd->gamerLocation.str = temp;
    dashGpd->WriteSettingEntry(dashGpd->gamerLocation);

    // gamerzone
    dashGpd->gamerzone.int32 = ui->cmbxGamerzone->currentIndex();
    dashGpd->WriteSettingEntry(dashGpd->gamerzone);

    // region
    dashGpd->gamercardRegion.int32 = regions[ui->cmbxRegion->currentIndex()].value;
    dashGpd->WriteSettingEntry(dashGpd->gamercardRegion);

    // years on LIVE
    dashGpd->yearsOnLive.int32 = ui->cmbxTenure->currentIndex();
    dashGpd->WriteSettingEntry(dashGpd->yearsOnLive);

    // reputation
    dashGpd->reputation.floatData = (float)ui->spnRep->value();
    dashGpd->WriteSettingEntry(dashGpd->reputation);

    // bio
    temp = ui->txtBio->toPlainText().toStdWString();
    dashGpd->gamerBio.str = temp;
    dashGpd->WriteSettingEntry(dashGpd->gamerBio);

    // put the dash gpd back in the profile
    profile->ReplaceFile(dashGpdTempPath, "FFFE07D1.gpd");

    // fix the package
    // NOTE: Do NOT call Rehash() - ReplaceFile maintains hash consistency via SetNextBlock
    profile->metaData->WriteMetaData();
    if (path != "")
    {
        try
        {
            profile->Resign(path);
        }
        catch (const std::string &error)
        {
            QMessageBox::critical(this, "Resign Failed",
                    "The profile could not be resigned.\n\n" + QString::fromStdString(error));
        }
        catch (const std::exception &error)
        {
            QMessageBox::critical(this, "Resign Failed",
                    "The profile could not be resigned.\n\n" + QString(error.what()));
        }
    }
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

    if (arg1 == 0)
        account->SetXUIDOffline();
    else
        account->SetXUIDOnline();
    ui->lblXUID->setText(QString::number(account->GetXUID(), 16).toUpper());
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
    if (index == 0)
    {
        profile->metaData->certificate.ownerConsoleType = DevKit;
        if (PEC)
            PEC->metaData->certificate.ownerConsoleType = DevKit;
    }
    else
    {
        profile->metaData->certificate.ownerConsoleType = Retail;
        profile->metaData->certificate.consoleTypeFlags = (ConsoleTypeFlags)0;
        if (PEC)
        {
            PEC->metaData->certificate.ownerConsoleType = Retail;
            PEC->metaData->certificate.consoleTypeFlags = (ConsoleTypeFlags)0;
        }

    }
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

bool ProfileEditor::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes, QMessageBox::No) ==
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
    const ProfileEditing::GameTitle *game = titles.game(ui->gamesList->currentIndex().row());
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

    const int achievementGames = static_cast<int>(titles.games.size());
    const QString total = QString::number(achievementGames + static_cast<int>(titles.awardGames.size()));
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
    const QByteArray data = aReply->readAll();
    const QImage image = (data.isEmpty() || data.contains("File not found.")) ? QImage() :
            QImage::fromData(data);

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
