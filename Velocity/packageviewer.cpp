#include "packageviewer.h"
#include "ui_packageviewer.h"
#include "xexdialog.h"
#include "multiprogressdialog.h"

#include <XboxInternals/Disc/Asf.h>
#include <XboxInternals/IO/StfsIO.h>

#include "package/TextDecoding.h"
#include "videoplayback.h"

#include <QSet>
#include <QTreeWidgetItemIterator>
#include <QStorageInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

using namespace PackageEditing;

namespace
{
    // Item data: the package path and whether the row is a folder.
    constexpr int kPathRole = Qt::UserRole;
    constexpr int kFolderRole = Qt::UserRole + 1;

    QString MakeTempFile()
    {
        return QDir::tempPath() + "/velocity-" + QUuid::createUuid().toString(QUuid::Id128);
    }

    struct TempFileRemoval
    {
        QString path;
        ~TempFileRemoval()
        {
            if (!path.isEmpty())
                QFile::remove(path);
        }
    };

    QByteArray ReadAll(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            throw std::string("The extracted copy could not be read.");
        return file.readAll();
    }
}

PackageViewer::PackageViewer(QStatusBar *statusBar, StfsPackage *package,
        QList<QAction *> gpdActions, QList<QAction *> gameActions, QWidget *parent, bool disposePackage) :
    QDialog(parent),ui(new Ui::PackageViewer), package(package), disposePackage(disposePackage),
    parent (parent), statusBar(statusBar), openInMenu(nullptr), gpdActions(gpdActions),
    gameActions(gameActions), profileEditor(nullptr), gameAdder(nullptr)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

    ui->treeWidget->header()->setDefaultSectionSize(75);
    ui->treeWidget->header()->resizeSection(0, 200);
    ui->treeWidget->header()->resizeSection(2, 100);

    presenter = std::make_unique<PackagePresenter>(static_cast<IPackageView &>(*this),
            static_cast<IUserPrompt &>(*this), *package);
    presenter->load();

    // the "Open In" menu: the profile editor and game adder for profiles, the
    // GPD and game save editors for the files they know
    openInMenu = new QMenu(this);
    connect(openInMenu, SIGNAL(aboutToShow()), this, SLOT(aboutToShow()));
    connect(openInMenu, SIGNAL(triggered(QAction*)), this, SLOT(onOpenInSelected(QAction*)));

    if (!package->IsPEC())
    {
        if (package->metaData->contentType == Profile)
        {
            profileEditor = new QAction("Profile Editor", this);
            gameAdder = new QAction("Game Adder", this);
            openInMenu->addAction(profileEditor);
            openInMenu->addAction(gameAdder);

            const std::vector<u32> gpds = presenter->gpdTitleIds();
            for (QAction *action : gpdActions)
            {
                const u32 titleId = action->property("titleid").toUInt();
                if (std::find(gpds.begin(), gpds.end(), titleId) != gpds.end())
                {
                    action->setProperty("package", QVariant::fromValue(package));
                    openInMenu->addAction(action);
                }
            }
        }
        else if (package->metaData->contentType == SavedGame)
        {
            for (QAction *action : gameActions)
            {
                if (action->property("titleid").toUInt() == package->metaData->titleID)
                {
                    action->setProperty("package", QVariant::fromValue(package));
                    openInMenu->addAction(action);
                }
            }
        }
    }

    if (!openInMenu->actions().isEmpty())
    {
        ui->btnOpenIn->setEnabled(true);
        ui->btnOpenIn->setMenu(openInMenu);
    }

    // setup the context menus
    ui->treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeWidget, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showRemoveContextMenu(QPoint)));

    ui->imgTile->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->imgTile, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showSaveImageContextMenu(QPoint)));
}

PackageViewer::~PackageViewer()
{
    // Stop any extraction that still holds `package` before it is released.
    cancelProgressDialogs(this);

    // Child XexDialogs own an StfsIO whose destructor flushes through `package`.
    const auto xexDialogs = findChildren<XexDialog*>();
    for (XexDialog *dialog : xexDialogs)
        delete dialog;

    for (int i = 0; i < gpdActions.size(); i++)
        if (gpdActions.at(i)->property("package").isValid())
            gpdActions.at(i)->setProperty("package", QVariant());

    for (int i = 0; i < gameActions.size(); i++)
        if (gameActions.at(i)->property("package").isValid())
            gameActions.at(i)->setProperty("package", QVariant());

    presenter.reset();
    if (disposePackage)
    {
        package->Close();
        delete package;
    }
    delete ui;
}

void PackageViewer::showStatus(const QString &message)
{
    if (statusBar)
        statusBar->showMessage(message, 3000);
}

void PackageViewer::showError(const QString &title, const QString &message)
{
    QMessageBox::critical(this, title, message);
}

void PackageViewer::showWarning(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void PackageViewer::showInformation(const QString &title, const QString &message)
{
    QMessageBox::information(this, title, message);
}

bool PackageViewer::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes, QMessageBox::No) ==
            QMessageBox::Yes;
}

void PackageViewer::showHeader(const PackageHeader &header)
{
    if (header.pec)
    {
        ui->lblMagic->setText("Magic: <i>N/A</i>");
        ui->lblDisplayName->setText("Display Name: <i>N/A</i>");
        ui->lblTitleName->setText("Title ID: <i>N/A</i>");
        ui->lblType->setText("Type: PEC");
    }
    else
    {
        ui->lblMagic->setText("Magic: " + header.magic);
        ui->lblDisplayName->setText("Display Name: " + header.displayName);
        ui->lblType->setText("Package Type: " + (header.type.isEmpty() ? "<i>Unknown</i>" : header.type));
        ui->lblTitleName->setText("Title ID: " + header.titleId);
        ui->txtProfileID->setText(header.profileId);
        ui->txtDeviceID->setText(header.deviceId);
    }

    QPixmap thumbnail;
    if (!header.thumbnail.isEmpty())
        thumbnail.loadFromData(header.thumbnail);
    ui->imgTile->setPixmap(thumbnail);

    ui->txtProfileID->setEnabled(header.idsEditable);
    ui->txtDeviceID->setEnabled(header.idsEditable);

    // LIVE and PIRS packages are only rehashed, which voids Microsoft's signature
    ui->btnFix->setText(header.signedByMicrosoft ? "Rehash" : "Rehash/Resign");
    ui->btnFix->setToolTip(header.signedByMicrosoft ?
            "Invalidates Microsoft's signature: the package then only loads on RGH/JTAG consoles." :
            QString());
}

void PackageViewer::AddRows(const QList<PackageRow> &rows, QTreeWidgetItem *parent)
{
    for (const PackageRow &row : rows)
    {
        QTreeWidgetItem *item = parent != nullptr ? new QTreeWidgetItem(parent) :
                new QTreeWidgetItem(ui->treeWidget);
        item->setData(0, kPathRole, row.path);
        item->setData(0, kFolderRole, row.folder);
        item->setText(0, row.name);
        item->setText(1, row.sizeText);
        item->setText(2, row.address);
        item->setText(3, row.block);

        if (row.folder)
        {
            item->setIcon(0, QIcon(":/Images/FolderFileIcon.png"));
            AddRows(row.children, item);
        }
        else
        {
            // also stores the detected type in data(1) for opening the file
            QIcon icon;
            QtHelpers::GetFileIcon(row.magic, row.name, icon, *item);
            item->setIcon(0, icon);
        }
    }
}

void PackageViewer::showEntries(const QList<PackageRow> &rows)
{
    // keep what was open and selected
    QSet<QString> expanded;
    QSet<QString> selected;
    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it)
    {
        if ((*it)->isExpanded())
            expanded.insert(ItemPath(*it).toUpper());
        if ((*it)->isSelected())
            selected.insert(ItemPath(*it).toUpper());
    }

    ui->treeWidget->clear();
    AddRows(rows, nullptr);

    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it)
    {
        const QString path = ItemPath(*it).toUpper();
        if (expanded.contains(path))
            (*it)->setExpanded(true);
        if (selected.contains(path))
            (*it)->setSelected(true);
    }

    if (!ui->txtSearch->text().isEmpty())
        QtHelpers::SearchTreeWidget(ui->treeWidget, ui->txtSearch, ui->txtSearch->text());
}

QString PackageViewer::keyVaultPath(ConsoleType type)
{
    return QString::fromStdString(QtHelpers::GetKVPath(type, this));
}

QString PackageViewer::askNewName(const QString &current)
{
    std::string name = current.toStdString();
    RenameDialog dialog(this, &name);
    dialog.exec();
    return QString::fromStdString(name);
}

QString PackageViewer::ItemPath(const QTreeWidgetItem *item)
{
    return item->data(0, kPathRole).toString();
}

bool PackageViewer::IsFolder(const QTreeWidgetItem *item)
{
    return item->data(0, kFolderRole).toBool();
}

QStringList PackageViewer::SelectedPaths() const
{
    QStringList paths;
    for (QTreeWidgetItem *item : ui->treeWidget->selectedItems())
        paths.append(ItemPath(item));
    return paths;
}

void PackageViewer::on_btnFix_clicked()
{
    presenter->rehash(ui->txtProfileID->text(), ui->txtDeviceID->text());
}

void PackageViewer::on_btnViewAll_clicked()
{
    Metadata meta(statusBar, package->metaData, package->IsPEC(), this);
    meta.exec();

    presenter->refreshHeader();
}

void PackageViewer::showSaveImageContextMenu(QPoint point)
{
    if (ui->imgTile->pixmap().isNull())
        return;

    QPoint globalPos = ui->imgTile->mapToGlobal(point);
    QMenu contextMenu;

    contextMenu.addAction(QPixmap(":/Images/save.png"), "Save Image");
    QAction *selectedItem = contextMenu.exec(globalPos);

    if (selectedItem == nullptr)
        return;
    else if (selectedItem->text() == "Save Image")
    {
        QString imageSavePath = QFileDialog::getSaveFileName(this,
                "Choose a location to save the thumbnail", QtHelpers::DefaultLocation() + "/thumbnail.png",
                "*.png");
        if (imageSavePath == "")
            return;

        ui->imgTile->pixmap().save(imageSavePath, "PNG");

        statusBar->showMessage("Thumbnail image saved successfully", 3000);
    }
}

void PackageViewer::on_txtSearch_textChanged(const QString &arg1)
{
    QtHelpers::SearchTreeWidget(ui->treeWidget, ui->txtSearch, arg1);
}

void PackageViewer::onOpenInSelected(QAction *action)
{
    if (action == nullptr)
        return;

    if (action == gameAdder)
    {
        bool ok;
        GameAdderDialog *dialog = new GameAdderDialog(package, this, false, &ok);
        if (!ok)
        {
            delete dialog;
            return;
        }

        dialog->setAttribute(Qt::WA_DeleteOnClose);

        // after its rehash and resign, and when it closes: the game adder
        // writes into the package
        connect(dialog, &GameAdderDialog::operationsComplete, this, [this]() {
            // deferred: the signal comes from inside the dialog's own handler
            QTimer::singleShot(0, this, [this]() { presenter->reload(); });
        });
        connect(dialog, &QDialog::finished, this, [this](int) { presenter->reload(); });
        dialog->show();
    }
    else if (action == profileEditor)
    {
        {
            ProfileEditor editor(statusBar, package, false, this);
            if (editor.isOk())
                editor.exec();
        }
        presenter->reload();
    }
}

void PackageViewer::aboutToShow()
{
    for (int i = 0; i < gpdActions.size(); i++)
        gpdActions.at(i)->setProperty("fromPackageViewer", QVariant(true));
    for (int i = 0; i < gameActions.size(); i++)
        gameActions.at(i)->setProperty("fromPackageViewer", QVariant(true));
}

void PackageViewer::Extract(const std::vector<ExtractItem> &files, const QString &destination)
{
    if (files.empty())
        return;

    // the dialog owns the entries
    QList<void*> entries;
    for (const ExtractItem &file : files)
    {
        StfsExtractEntry *entry = new StfsExtractEntry;
        entry->entry = file.entry;
        entry->path = QString::fromStdString(file.folder);
        entries.append(entry);
    }

    QString target = destination;
    MultiProgressDialog *dialog = new MultiProgressDialog(OpExtract, FileSystemSTFS, package,
            target.replace("\\", "/"), entries, this);
    dialog->setModal(true);
    dialog->show();
    dialog->start();
}

void PackageViewer::showRemoveContextMenu(QPoint point)
{
    const QList<QTreeWidgetItem*> items = ui->treeWidget->selectedItems();

    bool anyFolder = false;
    for (QTreeWidgetItem *item : items)
        anyFolder = anyFolder || IsFolder(item);
    QTreeWidgetItem *single = items.size() == 1 ? items.at(0) : nullptr;

    QMenu contextMenu;
    contextMenu.addAction(QPixmap(":/Images/extract.png"), "Extract All");
    contextMenu.addSeparator();

    if (items.isEmpty())
    {
        contextMenu.addAction(QPixmap(":/Images/add.png"), "Inject Here");
    }
    else
    {
        if (single != nullptr && !anyFolder && single->data(1, Qt::UserRole).toString() == "Video")
            contextMenu.addAction("Play");

        contextMenu.addAction(QPixmap(":/Images/extract.png"), "Extract Selected");
        if (!anyFolder)
            contextMenu.addAction(QPixmap(":/Images/delete.png"), "Remove Selected");

        if (single != nullptr)
        {
            contextMenu.addSeparator();
            contextMenu.addAction(QPixmap(":/Images/rename.png"), "Rename Selected");

            if (!anyFolder)
            {
                contextMenu.addAction(QPixmap(":/Images/replace.png"), "Replace File");
            }
            else
            {
                contextMenu.addSeparator();
                contextMenu.addAction(QPixmap(":/Images/add.png"), "Inject Here");
            }
        }

        contextMenu.addSeparator();
        contextMenu.addAction(QPixmap(":/Images/properties.png"), "View Properties");
    }

    QAction *selectedItem = contextMenu.exec(ui->treeWidget->mapToGlobal(point));
    if (selectedItem == nullptr)
        return;

    const QString choice = selectedItem->text();
    try
    {
        if (choice == "Play")
        {
            PlayVideo(ItemPath(single));
        }
        else if (choice == "Extract Selected")
        {
            // a single file is saved under a name of the user's choice
            const bool oneFile = single != nullptr && !anyFolder;
            const QString path = oneFile ?
                    QFileDialog::getSaveFileName(this, "Save Location",
                            QtHelpers::DefaultLocation() + "/" + single->text(0)) :
                    QFileDialog::getExistingDirectory(this, "Save Location", QtHelpers::DefaultLocation());
            if (path.isEmpty())
                return;

            Extract(presenter->filesToExtract(SelectedPaths()), oneFile ? path : path + "/");
            statusBar->showMessage("Selected files extracted successfully", 3000);
        }
        else if (choice == "Extract All")
        {
            const QString path = QFileDialog::getExistingDirectory(this, "Save Location",
                    QtHelpers::DefaultLocation());
            if (path.isEmpty())
                return;

            Extract(presenter->allFiles(), path + "/");
            statusBar->showMessage("All files extracted successfully", 3000);
        }
        else if (choice == "Remove Selected")
        {
            presenter->removeFiles(SelectedPaths());
        }
        else if (choice == "Rename Selected")
        {
            presenter->renameEntry(ItemPath(single));
        }
        else if (choice == "Replace File")
        {
            const QString path = QFileDialog::getOpenFileName(this, "New File",
                    QtHelpers::DefaultLocation() + "/" + single->text(0));
            if (path.isEmpty())
                return;

            {
                SingleProgressDialog dialog(FileSystemSTFS, package, OpReplace, ItemPath(single), path,
                        nullptr, this);
                dialog.setModal(true);
                dialog.show();
                dialog.start();
            }
            presenter->replaced();
        }
        else if (choice == "Inject Here")
        {
            const QString path = QFileDialog::getOpenFileName(this, "New File", QtHelpers::DefaultLocation());
            if (path.isEmpty())
                return;

            const QString folder = single != nullptr ? ItemPath(single) : QString();
            {
                StfsFileEntry injectedEntry;
                SingleProgressDialog dialog(FileSystemSTFS, package, OpInject,
                        presenter->injectPath(folder, path), path, &injectedEntry, this);
                dialog.setModal(true);
                dialog.show();
                dialog.start();
            }
            presenter->injected();
        }
        else if (choice == "View Properties")
        {
            const QString packagePath = ItemPath(single != nullptr ? single : items.at(0));
            QTreeWidgetItem *item = single != nullptr ? single : items.at(0);

            StfsFileEntry entry = package->GetFileEntry(packagePath.toStdString(), true);
            bool changed = false;
            PropertiesDialog dialog(&entry, packagePath, &changed, item->icon(0), item->childCount() != 0,
                    this);
            dialog.exec();

            if (changed)
            {
                package->GetFileEntry(packagePath.toStdString(), true, &entry, false);
                presenter->reload();
            }
        }
    }
    catch (const std::string &error)
    {
        QMessageBox::critical(this, "Error", "The operation failed.\n\n" + QString::fromStdString(error));
        presenter->reload();
    }
    catch (const std::exception &error)
    {
        QtHelpers::ShowUnexpectedError(this, error);
        presenter->reload();
    }
}

bool PackageViewer::PlayVideo(const QString &pathInPackage)
{
    if (!VideoPlayback::IsAvailable())
    {
        VideoPlayback::Open(this, pathInPackage, pathInPackage, nullptr);
        return false;
    }

    const StfsFileEntry entry = package->GetFileEntry(pathInPackage.toStdString());
    if (entry.nameLen == 0)
    {
        QMessageBox::warning(this, "Video", "The file could not be found in the package.");
        return false;
    }

    if (entry.fileSize > 0x80000000ull)
    {
        QMessageBox::warning(this, "Video",
                "The video is larger than 2 GiB and cannot be copied to the temporary directory.");
        return false;
    }

    const QStorageInfo storage(QDir::tempPath());
    if (storage.isValid() && entry.fileSize > 0 &&
            static_cast<quint64>(storage.bytesAvailable()) < entry.fileSize + (64ull << 20))
    {
        QMessageBox::warning(this, "Video",
                "There is not enough free space in the temporary directory for this video.");
        return false;
    }

    try
    {
        // Probe the package stream before extracting: DRM-protected files can
        // only fail inside the media backend with an opaque format error.
        std::unique_ptr<StfsIO> io(package->GetStfsIO(pathInPackage.toStdString()));
        if (io && XboxInternals::Asf::IsDrmProtected(io.get()))
        {
            QMessageBox::warning(this, "Video",
                    "This video is DRM-protected (Windows Media DRM / PlayReady) and "
                    "cannot be played.");
            return false;
        }
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "Video", QString::fromStdString(error));
        return false;
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "Video", QString(error.what()));
        return false;
    }

    auto tempDir = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/velocity-video-XXXXXX");
    if (!tempDir->isValid())
    {
        QMessageBox::warning(this, "Video",
                "Could not create a temporary directory for the video.");
        return false;
    }

    const QString fileName = QFileInfo(pathInPackage).fileName();
    const QString destination = tempDir->filePath(fileName);
    package->ExtractFile(pathInPackage.toStdString(), destination.toStdString());

    return VideoPlayback::Open(this, destination, fileName, std::move(tempDir));
}

void PackageViewer::on_treeWidget_itemDoubleClicked(QTreeWidgetItem *item, int /*column*/)
{
    if (item == nullptr || IsFolder(item))
        return;

    const QString type = item->data(1, Qt::UserRole).toString();
    try
    {
        OpenItem(item);
    }
    catch (const std::string &error)
    {
        QMessageBox::critical(this, "Error", "Failed to open the " + (type.isEmpty() ? "file" : type) +
                ".\n\n" + QString::fromStdString(error));
    }
    catch (const std::exception &error)
    {
        QMessageBox::critical(this, "Error", "Failed to open the " + (type.isEmpty() ? "file" : type) +
                ".\n\n" + QString::fromUtf8(error.what()));
    }
}

void PackageViewer::OpenItem(QTreeWidgetItem *item)
{
    const QString type = item->data(1, Qt::UserRole).toString();
    const QString packagePath = ItemPath(item);
    const std::string path = packagePath.toStdString();

    if (type == "Video")
    {
        PlayVideo(packagePath);
        return;
    }

    if (type == "XEX")
    {
        std::unique_ptr<StfsIO> io(package->GetStfsIO(path));
        if (!io)
            throw std::runtime_error("Failed to create streaming IO for XEX file.");

        auto *xex = new Xex(io.get());
        XexDialog *dialog = new XexDialog(xex, this, io.release());
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
        showStatus("XEX opened successfully");
        return;
    }

    const bool known = type == "Xdbf" || type == "STRB" || type == "Image" || type == "XML" ||
            type == "Text" || type == "Archive" || type == "PEC" || type == "STFS";
    if (!known)
        return;

    // everything else is read from a temporary copy
    TempFileRemoval temp{MakeTempFile()};
    const std::string tempName = temp.path.toStdString();

    if (type == "Xdbf")
    {
        if (package->GetFileMagic(path) != 0x58444246)
        {
            showStatus("Invalid Gpd");
            return;
        }

        package->ExtractFile(path, tempName);
        auto gpd = std::make_unique<GpdBase>(tempName);
        showStatus("Gpd parsed successfully");

        bool changed = false;
        {
            XdbfDialog dialog(statusBar, std::move(gpd), &changed, this);
            dialog.exec();
        }

        if (changed)
        {
            package->ReplaceFile(tempName, path);
            presenter->reload();
        }
    }
    else if (type == "STRB")
    {
        if (package->GetFileMagic(path) != 0x53545242)
            return;

        package->ExtractFile(path, tempName);

        // the dialog owns the asset and the file it keeps open
        AvatarAsset *asset = new AvatarAsset(tempName);
        showStatus("STRB file parsed successfully");

        StrbDialog dialog(asset, this);
        dialog.exec();
    }
    else if (type == "Image")
    {
        package->ExtractFile(path, tempName);

        QImage image(temp.path);
        if (image.isNull())
            throw std::string("The file is not a supported image.");

        ImageDialog *dialog = new ImageDialog(image, item->text(0), this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
    else if (type == "XML" || type == "Text")
    {
        package->ExtractFile(path, tempName);
        const QString text = DecodeText(ReadAll(temp.path));

        QDialog *dialog = type == "XML" ?
                static_cast<QDialog *>(new XmlDialog(text, item->text(0), this)) :
                static_cast<QDialog *>(new TextDialog(text, item->text(0), this));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
    else if (type == "Archive")
    {
        package->ExtractFile(path, tempName);

        // ArchiveViewer keeps no handle open; delete the temp copy when the
        // non-modal viewer closes.
        const QString tempPath = temp.path;
        ArchiveViewer *dialog = new ArchiveViewer(tempPath, item->text(0), this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(dialog, &QObject::destroyed, dialog, [tempPath]() { QFile::remove(tempPath); });
        temp.path.clear();
        dialog->show();
    }
    else if (type == "PEC" || type == "STFS")
    {
        package->ExtractFile(path, tempName);

        {
            StfsPackage inner(tempName, type == "PEC" ? StfsPackagePEC : 0);
            {
                PackageViewer dialog(statusBar, &inner, gpdActions, gameActions, this, false);
                dialog.exec();
            }
            inner.Close();
        }

        // put back what was changed inside
        package->ReplaceFile(tempName, path);
        presenter->reload();
    }
}

void PackageViewer::on_btnStfsTools_clicked()
{
    {
        StfsToolsDialog dialog(package, this);
        dialog.exec();
    }
    presenter->reload();
}

void PackageViewer::on_btnShowAll_clicked()
{
    ui->txtSearch->setText("");
    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); i++)
        QtHelpers::ShowAllItems(ui->treeWidget->topLevelItem(i));
}
