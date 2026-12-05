#pragma once

#include <iostream>
#include <vector>
#include <map>
#include <memory>

// qt
#include "ui_mainwindow.h"
#include <QMainWindow>
#include <QFileDialog>
#include <QDebug>
#include <QDir>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QJsonObject>
#include <QPluginLoader>
#include <QSet>
#include <QNetworkRequest>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QMimeData>

// forms
#include "profileeditor.h"
#include "about.h"
#include "packageviewer.h"
#include "xdbfdialog.h"
#include "strbdialog.h"
#include "profileeditor.h"
#include "creationwizard.h"
#include "profilecreatorwizard.h"
#include "themecreationwizard.h"
#include "gameadderdialog.h"
#include "xeniasaveexportwizard.h"
#include "discextractwizard.h"
#include "titleidfinderdialog.h"
#include "gamerpicturepackdialog.h"
#include "preferencesdialog.h"
#include "githubcommitsdialog.h"
#include "fatxpathgendialog.h"
#include "profilecleanerwizard.h"
#include "svoddialog.h"
#include "ytgrdialog.h"
#include "deviceviewer.h"
#include "devicecontentviewer.h"
#include "isodialog.h"
#include "xexdialog.h"
#include "xuizdialog.h"

// theme manager
#include "thememanager.h"

// other
#include "PluginInterfaces/igamemodder.h"
#include "PluginInterfaces/igpdmodder.h"
#include "qthelpers.h"
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/IO/SvodMultiFileIO.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/AvatarAsset/Ytgr.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/Xex/Xex.h>
#include <XboxInternals/Xex/Xuiz.h>
#include <XboxInternals/IO/DeviceIO.h>

Q_DECLARE_METATYPE( XboxInternals::StfsPackage* )

namespace Ui
{
class MainWindow;
}

struct Arguments
{
    std::shared_ptr<XboxInternals::StfsPackage> package;
    QString tempFilePath;
    bool fromPackageViewer;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QList<QUrl> arguments, QWidget *parent = 0);
    void LoadPlugin(QString filename, bool addToMenu, XboxInternals::StfsPackage *package = nullptr);
    void LoadAllPlugins();
    ~MainWindow();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void on_actionAbout_triggered();

    void on_actionPackage_triggered();

    void on_actionXDBF_File_triggered();

    void on_actionSTRB_File_triggered();

    void on_actionCreate_Package_triggered();

    void on_actionTitle_ID_Finder_triggered();

    void on_actionProfile_Creator_triggered();

    void on_actionProfile_Editor_triggered();

    void on_actionTheme_Creator_triggered();

    void on_actionGame_Adder_triggered();

    void on_actionXenia_Save_Exporter_triggered();

    void on_actionDisc_Extractor_triggered();

    void on_actionGamer_Picture_Pack_Creator_triggered();

    void on_actionModder_triggered();

    void on_actionDonate_triggered();

    void on_actionView_Wiki_triggered();

    void PluginFinished();

    void on_actionPreferences_triggered();

    void on_actionFATX_File_Path_triggered();

    void versionReplyFinished(QNetworkReply *aReply);

    void pluginVersionReplyFinished(QNetworkReply *aReply);

    void on_actionProfile_Cleaner_triggered();

    void on_actionCheck_For_Updates_triggered();

    void on_actionSVOD_System_triggered();

    void on_actionYTGR_triggered();

    void on_actionDevice_Viewer_triggered();

    void on_actionDevice_Content_Viewer_triggered();

    void on_actionISO_triggered();

    void on_actionXEX_triggered();

    void on_actionXUIZ_triggered();

    void on_actionThemeAuto_triggered();

    void on_actionThemeDark_triggered();

    void on_actionThemeLight_triggered();

private:
    Ui::MainWindow *ui;
    QSettings *settings;
    QNetworkAccessManager *manager, *pluginManager;

    // The update manifests already fetched this session; each plugin's
    // manifest is checked the first time it is run.
    QSet<QUrl> checkedPluginManifests;

    // Fetches the plugin's update manifest if it declares one.
    void CheckPluginUpdate(const QJsonObject &metaData, const QString &name, const QString &version);
    QList<QAction*> gpdActions, gameActions;

    // The arguments handed to each open modder, keyed by its dialog. A modder
    // can report PluginFinished more than once, so they live until the dialog
    // is destroyed.
    std::map<QObject *, std::unique_ptr<Arguments>> pluginArguments;
    void keepPluginArguments(QObject *dialog, std::unique_ptr<Arguments> args);
    bool firstUpdateCheck;

    void LoadFiles(QList<QUrl> &filePaths);
    void updateThemeActions();
};
