#ifndef PROFILEEDITOR_H
#define PROFILEEDITOR_H

#include <QDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>
#include <QDir>
#include <QUuid>
#include <QFileDialog>
#include <QBuffer>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QMap>
#include "qthelpers.h"

#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/GameGpd.h>
#include <XboxInternals/Gpd/AvatarAwardGpd.h>
#include <XboxInternals/AvatarAsset/AvatarAssetDefinitions.h>
#include <XboxInternals/Account/Account.h>
#include <XboxInternals/Account/AccountHelpers.h>

#include <iostream>
#include <vector>
#include <stdio.h>
#include "gpduploader.h"
#include "achievementcreationwizard.h"
#include "AvatarAssetDownloader.h"

#include "UserPrompt.h"
#include "profile/AchievementsPresenter.h"
#include "profile/AvatarAwardsPresenter.h"
#include "profile/ProfilePresenter.h"
#include "profile/Regions.h"

#include <memory>

using namespace std;

namespace Ui
{
class ProfileEditor;
}

// A view for the presenters in Velocity/core/profile (docs/MVP.md):
// ProfilePresenter opens, shows and saves the profile, AchievementsPresenter
// and AvatarAwardsPresenter drive the two tabs. The avatar asset download and
// saving thumbnails stay here.
class ProfileEditor : public QDialog,
    private IUserPrompt,
    private ProfileEditing::IProfileView,
    private ProfileEditing::IAchievementsView,
    private ProfileEditing::IAvatarAwardsView
{
    Q_OBJECT

public:
    explicit ProfileEditor(QStatusBar *statusBar, StfsPackage *profile, bool dispose,
            QWidget *parent = 0);
    ~ProfileEditor();

    bool isOk();

private slots:
    void on_gamesList_itemSelectionChanged();

    void on_achievementsList_itemSelectionChanged();

    void replyFinishedBoxArt(QNetworkReply* aReply);

    void replyFinishedAwBoxArt(QNetworkReply* aReply);

    void replyFinishedAwImg(QNetworkReply* aReply);

    void on_aaGamelist_itemSelectionChanged();

    void on_avatarAwardsList_itemSelectionChanged();

    void on_btnUnlockAllAchvs_clicked();

    void on_btnExtractGPD_clicked();

    void on_btnExtractGPD_2_clicked();

    void on_btnUnlockAllAwards_clicked();

    void on_btnCreateAch_clicked();

    void on_cmbxAchState_currentIndexChanged(int index);

    void on_cmbxAwState_currentIndexChanged(int index);

    void on_btnShowAll_clicked();

    void on_btnAwardShowAll_clicked();

    void on_chxPasscode_stateChanged(int arg1);

    void on_chxLIVE_stateChanged(int arg1);

    void onSaveAchievementThumbnail(QPoint p);

    void onSaveAvatarAwardThumbnail(QPoint p);

    void on_dteAchTimestamp_dateTimeChanged(const QDateTime &date);

    void on_dteAwTimestamp_dateTimeChanged(const QDateTime &date);

    void on_txtGameSearch_textChanged(const QString &arg1);

    void on_txtAwardGameSearch_textChanged(const QString &arg1);

    void showAvatarContextMenu(QPoint point);

    void onAssetsDoneDownloading();

    void on_tabWidget_currentChanged(int index);

    void onUnlockEverything();

    void on_cmbxConsoleType_currentIndexChanged(int index);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    Ui::ProfileEditor *ui;
    StfsPackage *profile;
    QPushButton *unlockEverything;
    QNetworkAccessManager *gameBoxArtManager;
    QNetworkAccessManager *awardBoxArtManager;
    QNetworkAccessManager *awardThumbnailManager;

    GpdUploader *uploader;
    AvatarAssetDownloader *downloader;

    std::unique_ptr<ProfileEditing::ProfilePresenter> profilePresenter;
    ProfileEditing::ProfileTitles *titles = nullptr;    // the open session's
    std::unique_ptr<ProfileEditing::AchievementsPresenter> achievements;
    std::unique_ptr<ProfileEditing::AvatarAwardsPresenter> avatarAwards;
    QString pendingAwardImageUrl;

    bool dispose;
    bool ok;
    bool v1Downloaded;
    bool v2Downloaded;

    QStatusBar *statusBar;

    QString v1TempPath, v2TempPath;
    QString assetSavePath;

    void showAllGames();
    void showAllAwardGames();
    void saveImage(QPoint p, QLabel *imgLabel);

    // IUserPrompt
    void showStatus(const QString &message) override;
    void showError(const QString &title, const QString &message) override;
    void showWarning(const QString &title, const QString &message) override;
    void showInformation(const QString &title, const QString &message) override;
    bool confirm(const QString &title, const QString &question) override;

    // IProfileView
    void showProfile(const ProfileEditing::ProfileInfo &info,
            const ProfileEditing::GamercardForm &form) override;
    void showTitleLists(const QList<ProfileEditing::TitleListEntry> &games,
            const QList<ProfileEditing::TitleListEntry> &awardGames) override;
    ProfileEditing::GamercardForm gamercardForm() const override;
    void showXuid(const QString &xuid) override;
    QString keyVaultPath(bool devKit) override;
    QString askGpdSavePath(const QString &fileName) override;

    // IAchievementsView
    void showAchievements(const QList<ProfileEditing::AchievementRow> &rows) override;
    void appendAchievement(const ProfileEditing::AchievementRow &row) override;
    void setAchievementState(int row, ProfileEditing::UnlockState state) override;
    void showGameSummary(const ProfileEditing::GameSummary &summary) override;
    void requestGameBoxArt(const QString &url) override;
    void showAchievementDetails(const ProfileEditing::AchievementDetails &details) override;
    void showAchievementUnlockTime(const QDateTime &time, bool editable) override;
    void showGamerscore(u32 gamerscore) override;

    // IAvatarAwardsView
    void showAwards(const QList<ProfileEditing::AwardRow> &rows) override;
    void setAwardState(int row, ProfileEditing::UnlockState state) override;
    void showAwardGameSummary(const ProfileEditing::AwardGameSummary &summary) override;
    void requestAwardGameBoxArt(const QString &url) override;
    void showAwardDetails(const ProfileEditing::AwardDetails &details) override;
    void showAwardUnlockTime(const QDateTime &time, bool editable) override;
    void requestAwardImage(const QString &url, u32 titleId, u32 imageId) override;
};

#endif // PROFILEEDITOR_H


