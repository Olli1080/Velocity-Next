#ifndef PACKAGEVIEWER_H
#define PACKAGEVIEWER_H

// forms
#include "mainwindow.h"
#include "metadata.h"
#include "xdbfdialog.h"
#include "strbdialog.h"
#include "profileeditor.h"
#include "renamedialog.h"
#include "certificatedialog.h"
#include "imagedialog.h"
#include "xmldialog.h"
#include "textdialog.h"
#include "archiveviewer.h"
#include "propertiesdialog.h"
#include "stfstoolsdialog.h"
#include "singleprogressdialog.h"

// qt
#include <QDialog>
#include <QTreeWidgetItem>
#include <QPixmap>
#include <QMessageBox>
#include <QFileDialog>
#include <QDir>
#include <QUuid>
#include <QWidgetAction>
#include <QDebug>
#include <QStringDecoder>

// xbox libs
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/AvatarAsset/AvatarAsset.h>

// other
#include <stdio.h>
#include <XboxInternals/IO/FileIO.h>

// presenters
#include "UserPrompt.h"
#include "package/PackagePresenter.h"

#include <memory>

Q_DECLARE_METATYPE( StfsFileEntry* )

namespace Ui
{
class PackageViewer;
}

// A view for PackageEditing::PackagePresenter (docs/MVP.md): the presenter
// shows the header and the file tree and rehashes, removes and renames.
// Extracting, injecting and replacing (progress dialogs), opening files, the
// "Open In" menu and the metadata and properties dialogs stay here.
class PackageViewer : public QDialog,
    private IUserPrompt,
    private PackageEditing::IPackageView
{
    Q_OBJECT

public:
    explicit PackageViewer(QStatusBar *statusBar, StfsPackage *package, QList<QAction*> gpdActions,
            QList<QAction*> gameActions, QWidget *parent = nullptr, bool disposePackage = true);
    ~PackageViewer();

private slots:
    void on_btnFix_clicked();

    void on_btnViewAll_clicked();

    void showRemoveContextMenu(QPoint point);

    void on_treeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);

    void on_btnStfsTools_clicked();

    void on_btnShowAll_clicked();

    void showSaveImageContextMenu(QPoint point);

    void on_txtSearch_textChanged(const QString &);

    void onOpenInSelected(QAction *action);

    void aboutToShow();

private:
    Ui::PackageViewer *ui;

    // IUserPrompt
    void showStatus(const QString &message) override;
    void showError(const QString &title, const QString &message) override;
    void showWarning(const QString &title, const QString &message) override;
    void showInformation(const QString &title, const QString &message) override;
    bool confirm(const QString &title, const QString &question) override;

    // IPackageView
    void showHeader(const PackageEditing::PackageHeader &header) override;
    void showEntries(const QList<PackageEditing::PackageRow> &rows) override;
    QString keyVaultPath(ConsoleType type) override;
    QString askNewName(const QString &current) override;

    void AddRows(const QList<PackageEditing::PackageRow> &rows, QTreeWidgetItem *parent);
    static QString ItemPath(const QTreeWidgetItem *item);
    static bool IsFolder(const QTreeWidgetItem *item);
    QStringList SelectedPaths() const;
    void Extract(const std::vector<PackageEditing::ExtractItem> &files, const QString &destination);
    void OpenItem(QTreeWidgetItem *item);
    bool PlayVideo(const QString &pathInPackage);

    StfsPackage *package;
    bool disposePackage;
    std::unique_ptr<PackageEditing::PackagePresenter> presenter;
    QWidget *parent;
    QStatusBar *statusBar;
    QMenu *openInMenu;
    QList <QAction*> gpdActions, gameActions;
    QAction *profileEditor, *gameAdder;
};

#endif // PACKAGEVIEWER_H


