#include "deviceviewer.h"
#include "ui_deviceviewer.h"

#include <QDir>
#include <QSignalBlocker>

#include <cctype>
#include <cstring>
#include <functional>

namespace
{
    // Largest in-memory read allowed for the image/text/XML viewers. FATX
    // sizes are 32-bit and ReadBytes takes a u32 length.
    constexpr u32 kMaxMemoryViewerSize = 64u * 1024u * 1024u;

    QString MakeTempFile(const QString &suffix)
    {
        return QDir::tempPath() + "/velocity-" +
                QUuid::createUuid().toString(QUuid::WithoutBraces) + suffix;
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

    QIcon CoverIcon(const QPixmap &pixmap)
    {
        return QIcon(pixmap.scaled(50, 50, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}
#include <QRegularExpression>
#include <QSettings>
#include <QUuid>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProgressDialog>
#include <QStorageInfo>
#include <QTemporaryDir>

#include "device/ContentNames.h"
#include "titlenameservice.h"

#include <XboxInternals/Disc/Asf.h>
#include <XboxInternals/Stfs/StfsPackage.h>

#include "streambasedevice.h"
#include "videoplayback.h"

#include "xdbfdialog.h"
#include "strbdialog.h"
#include "ytgrdialog.h"
#include "xuizdialog.h"
#include "imagedialog.h"
#include "textdialog.h"
#include "xmldialog.h"
#include "archiveviewer.h"
#include "isodialog.h"

using namespace DeviceBrowsing;

DeviceViewer::DeviceViewer(QStatusBar *statusBar, QList<QAction *> gpdActions,
        QList<QAction *> gameActions, QWidget *parent) :
    QDialog(parent), ui(new Ui::DeviceViewer), gpdActions(gpdActions), gameActions(gameActions),
    statusBar(statusBar), backEnabled(false), headerCtrlClick(false), openingDeviceFile(false),
    refreshTreePending(false)
{
    ui->setupUi(this);

    browser = std::make_unique<DeviceBrowserPresenter>(static_cast<IDeviceBrowserView &>(*this),
            static_cast<IUserPrompt &>(*this), static_cast<ITitleNameSource &>(*this),
            [] { QApplication::processEvents(); });
    browser->setFriendlyNames(QSettings("Exetelek", "Velocity").value("FriendlyNames", false).toBool());

    ui->splitter->setStretchFactor(0, 1);
    ui->splitter->setStretchFactor(1, 3);

    ui->treeWidget->header()->setDefaultSectionSize(100);
    ui->treeWidget->header()->resizeSection(0, 250);
    ui->treeWidget->sortItems(1, Qt::AscendingOrder);

    // setup the context menus
    ui->treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeWidget, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showContextMenu(QPoint)));

    // setup treewdiget for drag and drop
    setAcceptDrops(true);
    ui->treeWidget->setAcceptDrops(true);
    connect(ui->treeWidget, SIGNAL(dragDropped(QDropEvent*)), this, SLOT(onDragDropped(QDropEvent*)));
    connect(ui->treeWidget, SIGNAL(dragEntered(QDragEnterEvent*)), this,
            SLOT(onDragEntered(QDragEnterEvent*)));
    connect(ui->treeWidget, SIGNAL(dragLeft(QDragLeaveEvent*)), this,
            SLOT(onDragLeft(QDragLeaveEvent*)));

    // Ctrl+Click on a column header toggles friendly folder names, matching
    // GODspeed's Title/Name switch. Mouse events belong to the header's
    // viewport, not to the header widget.
    ui->treeWidget->header()->viewport()->installEventFilter(this);

    connect(&TitleNameService::instance(), &TitleNameService::resolved, this,
            [this](const QString &, const QString &) { RefreshTreeNames(); });
    connect(&TitleNameService::instance(), &TitleNameService::iconResolved, this,
            [this](const QString &titleId, const QPixmap &icon) { ApplyTitleIcon(titleId, icon); });

    progressBar = new QProgressBar(this);
    progressBar->setMaximumHeight(statusBar->height() - 5);
    progressBar->setMinimumWidth(statusBar->width());
    progressBar->setTextVisible(false);
    progressBar->setVisible(false);
    statusBar->addWidget(progressBar);
}

DeviceViewer::~DeviceViewer()
{
    // The drive pointers passed to progress dialogs live in loadedDrives;
    // join any running copy before the members are released.
    cancelProgressDialogs(this);

    delete ui;
}

void DeviceViewer::showStatus(const QString &message)
{
    statusBar->showMessage(message, 3000);
}

void DeviceViewer::showError(const QString &title, const QString &message)
{
    QMessageBox::critical(this, title, message);
}

void DeviceViewer::showWarning(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void DeviceViewer::showInformation(const QString &title, const QString &message)
{
    QMessageBox::information(this, title, message);
}

bool DeviceViewer::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes, QMessageBox::No) ==
            QMessageBox::Yes;
}

QString DeviceViewer::cachedTitleName(const QString &titleId)
{
    return TitleNameService::instance().cached(titleId);
}

void DeviceViewer::requestTitleName(const QString &titleId)
{
    // optional online fallback; a no-op unless enabled in Preferences
    TitleNameService::instance().request(titleId);
}

void DeviceViewer::showDrives(const QList<DriveRow> &drives)
{
    ui->treeWidget_2->clear();

    for (const DriveRow &drive : drives)
    {
        QTreeWidgetItem *driveItem = new QTreeWidgetItem(ui->treeWidget_2);
        driveItem->setData(0, Qt::UserRole, QVariant::fromValue(drive.drive));
        driveItem->setIcon(0, QIcon(drive.harddrive ? ":/Images/harddrive.png" : ":/Images/usb drive.png"));
        driveItem->setText(0, drive.name);

        for (const PartitionRow &partition : drive.partitions)
        {
            QTreeWidgetItem *partitionItem = new QTreeWidgetItem(driveItem);
            partitionItem->setText(0, partition.name);
            partitionItem->setIcon(0, QIcon(":/Images/partition.png"));
            partitionItem->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            partitionItem->setData(0, Qt::UserRole, QVariant::fromValue(partition.partition));
            partitionItem->setData(5, Qt::UserRole, QVariant::fromValue(true));
            partitionItem->setData(4, Qt::UserRole, QVariant::fromValue(-1));
        }
    }
}

void DeviceViewer::showDriveName(FatxDrive *drive, const QString &name)
{
    if (QTreeWidgetItem *driveItem = FindNavigationDriveItem(drive))
        driveItem->setText(0, name);
    if (drive == browser->currentDrive())
        ui->txtDriveName->setText(name);
}

void DeviceViewer::showDriveHeader(const DriveHeader &header)
{
    ui->storageChart->setSpace(header.used, header.free);

    // the legend (colours match the chart)
    QPixmap freeMemClr(16, 16);
    freeMemClr.fill(StorageChart::freeColor(ui->storageChart->palette()));
    ui->imgFreeMem->setPixmap(freeMemClr);
    ui->lblFeeMemory->setText(QString::fromStdString(ByteSizeToString(header.free)) + " of Free Space");

    QPixmap usedMemClr(16, 16);
    usedMemClr.fill(StorageChart::usedColor(ui->storageChart->palette()));
    ui->imgUsedMem->setPixmap(usedMemClr);
    ui->lblUsedSpace->setText(QString::fromStdString(ByteSizeToString(header.used)) + " of Used Space");

    ui->btnSecurityBlob->setText(header.harddrive ? "Security Blob" : "Config Data");
    ui->txtDriveName->setText(header.name);
    ui->imgDrive->setPixmap(QPixmap(header.harddrive ? ":/Images/harddrive.png" : ":/Images/usb drive.png"));
}

void DeviceViewer::FillEntryItem(QTreeWidgetItem *item, const EntryRow &row)
{
    if (row.partition != nullptr)
    {
        item->setData(0, Qt::UserRole, QVariant::fromValue(row.partition));
        item->setData(5, Qt::UserRole, QVariant(true));
        item->setIcon(0, QIcon(":/Images/partition.png"));
    }
    else
    {
        item->setData(0, Qt::UserRole, QVariant::fromValue(row.entry));
        item->setData(5, Qt::UserRole, QVariant(false));

        if (row.directory)
        {
            item->setIcon(0, QIcon(":/Images/FolderFileIcon.png"));
        }
        else
        {
            // also stores the detected type in data(1) for "Open"
            QIcon fileIcon;
            QtHelpers::GetFileIcon(row.entry->magic, QString::fromStdString(row.entry->name), fileIcon,
                    *item, row.entry->fileSystem);
            item->setIcon(0, fileIcon);
        }
    }

    item->setText(0, row.name);
    item->setText(1, (row.partition != nullptr || !row.directory) ?
            QString::fromStdString(ByteSizeToString(row.size)) : QString());
    item->setText(2, row.created.isValid() ?
            row.created.toString(QLocale::system().dateFormat(QLocale::ShortFormat)) : QString());

    // a cover found on the drive, else one from the online lookup
    QPixmap cover;
    if (!row.thumbnail.isEmpty() && cover.loadFromData(row.thumbnail))
    {
        item->setIcon(0, CoverIcon(cover));
    }
    else if (row.partition == nullptr && row.directory && browser->friendlyNames() &&
            ContentNames::IsTitleId(row.entry->name))
    {
        const auto online = onlineTitleIcons.constFind(QString::fromStdString(row.entry->name).toUpper());
        if (online != onlineTitleIcons.constEnd())
            item->setIcon(0, CoverIcon(*online));
    }
}

QTreeWidgetItem *DeviceViewer::FindEntryItem(FatxFileEntry *entry)
{
    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = ui->treeWidget->topLevelItem(i);
        if (GetFatxFileEntry(item) == entry)
            return item;
    }
    return nullptr;
}

void DeviceViewer::showEntries(const QList<EntryRow> &rows)
{
    ui->treeWidget->clear();
    for (const EntryRow &row : rows)
        FillEntryItem(new QTreeWidgetItem(ui->treeWidget), row);
}

void DeviceViewer::appendEntry(const EntryRow &row)
{
    FillEntryItem(new QTreeWidgetItem(ui->treeWidget), row);
}

void DeviceViewer::removeEntry(FatxFileEntry *entry)
{
    delete FindEntryItem(entry);
}

void DeviceViewer::updateEntry(const EntryRow &row)
{
    if (QTreeWidgetItem *item = FindEntryItem(row.entry))
        FillEntryItem(item, row);
}

void DeviceViewer::showPath(const QString &path)
{
    ui->txtPath->setText(path);
}

void DeviceViewer::setBackEnabled(bool enabled)
{
    backEnabled = enabled;
    ui->btnBack->setEnabled(enabled);
}

void DeviceViewer::revealLocation(const Location &location)
{
    if (location.isPartitionList())
    {
        // purely visual: selecting a drive item must not reload the list
        QSignalBlocker blocker(ui->treeWidget_2);
        if (QTreeWidgetItem *driveItem = FindNavigationDriveItem(location.drive))
            ui->treeWidget_2->setCurrentItem(driveItem);
        return;
    }

    try
    {
        SelectNavigationItem(location.folder);
    }
    catch (const std::string &)
    {
        // Revealing the folder is best effort; the file list is already correct.
    }
    catch (const std::exception &)
    {
    }
}

void DeviceViewer::setBusy(bool busy, bool lockInput)
{
    progressBar->setVisible(busy);
    progressBar->setMaximum(busy ? 0 : 1);

    if (lockInput)
    {
        // nothing else may touch the drive while it is being changed
        SetWidgetsEnabled(!busy);
        ui->btnBack->setEnabled(!busy && backEnabled);
    }
}

QString DeviceViewer::askFolderName()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New Folder", "Folder name:", QLineEdit::Normal,
            "New Folder", &ok, windowFlags() & ~Qt::WindowContextHelpButtonHint);
    return ok ? name : QString();
}

QString DeviceViewer::askEntryName(const QString &current, bool previousWasInvalid)
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New File Name",
            previousWasInvalid ? "<font color=\"red\">Invalid File Name</font>" : "", QLineEdit::Normal,
            current, &ok, windowFlags() & ~Qt::WindowContextHelpButtonHint);
    return ok ? name : QString();
}

std::vector<FatxFileEntry *> DeviceViewer::SelectedEntries()
{
    std::vector<FatxFileEntry *> entries;
    for (QTreeWidgetItem *item : ui->treeWidget->selectedItems())
        entries.push_back(item->data(0, Qt::UserRole).value<FatxFileEntry*>());
    return entries;
}

void DeviceViewer::showContextMenu(QPoint point)
{
    QPoint globalPos = ui->treeWidget->mapToGlobal(point);
    QMenu contextMenu;

    QList<QTreeWidgetItem*> items = ui->treeWidget->selectedItems();

    foreach (QTreeWidgetItem *item, items)
        if (item->data(5, Qt::UserRole).toBool())
            return;

    FatxFileEntry *folder = browser->currentFolder();
    if (folder == nullptr)
        return;

    QAction *open = nullptr;
    if (items.size() >= 1)
    {
        QString detected;
        FatxFileEntry *firstEntry = GetFatxFileEntry(items.at(0));
        const bool singleFile = items.size() == 1 && firstEntry != nullptr &&
                (firstEntry->fileAttributes & FatxDirectory) == 0;

        if (singleFile)
            detected = items.at(0)->data(1, Qt::UserRole).toString();

        if (singleFile && IsOpenableType(detected))
        {
            open = contextMenu.addAction(items.at(0)->icon(0), "Open");
            contextMenu.setDefaultAction(open);
        }

        if (singleFile)
        {
            QMenu *openAs = contextMenu.addMenu("Open As");
            const auto addType = [&openAs, &detected](const char *label, const char *type)
            {
                QAction *action = openAs->addAction(QString::fromLatin1(label));
                action->setData(QString::fromLatin1(type));
                action->setCheckable(true);
                action->setChecked(QString::fromLatin1(type) == detected);
            };

            addType("Package (STFS)", "STFS");
            addType("GOD / SVOD", "SVOD");
            addType("PEC award", "PEC");
            openAs->addSeparator();
            addType("XEX executable", "XEX");
            addType("XUIZ resource", "XUIZ");
            openAs->addSeparator();
            addType("XDBF / GPD", "Xdbf");
            addType("Avatar asset (STRB)", "STRB");
            addType("Avatar texture (YTGR)", "YTGR");
            openAs->addSeparator();
            addType("Image", "Image");
            addType("Archive (ZIP, 7z, RAR, tar)", "Archive");
            addType("Text", "Text");
            addType("XML", "XML");
            addType("Video (Qt Multimedia)", "Video");
            openAs->addSeparator();
            addType("ISO image", "ISO");
        }

        if (open != nullptr || singleFile)
            contextMenu.addSeparator();

        contextMenu.addAction(QPixmap(":/Images/extract.png"), "Copy Selected to Local Disk");
        contextMenu.addAction(QPixmap(":/Images/add.png"), "Copy File(s) Here");
        contextMenu.addAction(QPixmap(":/Images/NewFolder.png"), "Copy Folder Here");
        contextMenu.addAction(QPixmap(":/Images/FolderFileIcon.png"), "Create Folder Here");

        contextMenu.addSeparator();
        contextMenu.addAction(QPixmap(":/Images/delete.png"), "Delete Selected");
        contextMenu.addSeparator();

        if (items.size() == 1)
        {
            contextMenu.addAction(QPixmap(":/Images/rename.png"), "Rename");
            contextMenu.addAction(QPixmap(":/Images/properties.png"), "View Properties");
        }
    }
    else
    {
        contextMenu.addAction(QPixmap(":/Images/add.png"), "Copy File(s) Here");
        contextMenu.addAction(QPixmap(":/Images/NewFolder.png"), "Copy Folder Here");
        contextMenu.addAction(QPixmap(":/Images/FolderFileIcon.png"), "Create Folder Here");
    }

    contextMenu.addSeparator();

    QAction *friendly = contextMenu.addAction("Friendly Folder Names");
    friendly->setCheckable(true);
    friendly->setChecked(browser->friendlyNames());

    contextMenu.addAction(QPixmap(":/Images/refresh.png"), "Refresh");

    QAction *selectedItem = contextMenu.exec(globalPos);
    if (selectedItem == nullptr)
        return;

    if (selectedItem == friendly)
    {
        ToggleFriendlyNames();
        return;
    }

    try
    {
        if (open != nullptr && selectedItem == open)
        {
            OpenFileEntry(items.at(0));
        }
        else if (!selectedItem->data().toString().isEmpty())
        {
            OpenEntryAs(items.at(0), selectedItem->data().toString());
        }
        else if (selectedItem->text() == "Copy Selected to Local Disk")
        {
            QList<void*> filesToExtract;
            for (FatxFileEntry *file : browser->filesBelow(SelectedEntries()))
                filesToExtract.push_back(file);

            // get the save path
            QString path = QFileDialog::getExistingDirectory(this, "Save Location",
                    QtHelpers::DefaultLocation());

            if (path.isEmpty())
                return;

            // save the file to the local disk
            MultiProgressDialog *dialog = new MultiProgressDialog(OpExtract, FileSystemFATX,
                    browser->currentDrive(), path + "/", filesToExtract, this,
                    QString::fromStdString(FullPath(*folder)));
            dialog->setModal(true);
            dialog->show();
            dialog->start();
        }
        else if (selectedItem->text() == "View Properties")
        {
            FatxFileEntry *entry = items.at(0)->data(0, Qt::UserRole).value<FatxFileEntry*>();
            FatxFileDialog dialog(browser->currentDrive(), entry, entry->partition->clusterSize,
                    items.at(0)->data(1, Qt::UserRole).toString(), this);
            dialog.exec();

            browser->forgetLabel(*entry);
            items.at(0)->setText(0, browser->displayName(*entry));
        }
        else if (selectedItem->text() == "Copy File(s) Here")
        {
            QStringList toInjectPaths = QFileDialog::getOpenFileNames(this, "Choose file(s) to copy...",
                    QtHelpers::DefaultLocation());
            if (toInjectPaths.size() == 0)
                return;

            QList<void*> files;
            for (int i = 0; i < toInjectPaths.size(); i++)
                files.push_back(new QString(toInjectPaths.at(i)));

            InjectFiles(files, "");
        }
        else if (selectedItem->text() == "Copy Folder Here")
        {
            QString source = QFileDialog::getExistingDirectory(this, "Choose a folder to copy...",
                    QtHelpers::DefaultLocation());
            if (source == "")
                return;

            QList<void*> files;
            GetSubFilesLocal(source, files);

            InjectFiles(files, QFileInfo(source).path());
        }
        else if (selectedItem->text() == "Delete Selected")
        {
            browser->deleteEntries(SelectedEntries());
        }
        else if (selectedItem->text() == "Create Folder Here")
        {
            browser->createFolder();
        }
        else if (selectedItem->text() == "Rename")
        {
            browser->renameEntry(GetFatxFileEntry(items.at(0)));
        }
        else if (selectedItem->text() == "Refresh")
        {
            browser->refresh();
        }
    }
    catch (std::string error)
    {
        QMessageBox::warning(this, "Problem", "The operation failed.\n\n" + QString::fromStdString(error));
    }
    catch (const std::exception &exception)
    {
        QtHelpers::ShowUnexpectedError(this, exception);
    }
}

void DeviceViewer::InjectFiles(QList<void*> files, QString rootPath)
{
    MultiProgressDialog *dialog = new MultiProgressDialog(OpInject, FileSystemFATX, browser->currentDrive(),
            "", files, this, rootPath, browser->currentFolder());
    dialog->setModal(true);
    dialog->show();
    dialog->start();

    // The FATX inject path reads these as QString* and never owns them.
    for (void *file : files)
        delete static_cast<QString *>(file);

    browser->updateSpace();
    browser->refresh();
}

void DeviceViewer::LoadDrives()
{
    // drop the old drives' pointers before the drives go
    ui->treeWidget->clear();
    browser->setDrives({});

    loadedDrives.clear();
    helperSources.clear();

    try
    {
        std::vector<DeviceDiagnostic> diagnostics;
        loadedDrives = FatxDriveDetection::GetAllFatxDrives(&diagnostics);

        if (loadedDrives.size() < 1)
        {
            statusBar->showMessage("No drives detected", 3000);

            bool permissionDenied = false;
            for (const auto &diagnostic : diagnostics)
            {
                if (diagnostic.code == DeviceErrorCode::PermissionDenied)
                {
                    permissionDenied = true;
                    break;
                }
            }

            if (permissionDenied)
            {
                statusBar->showMessage("Requesting administrator access...", 0);

                auto client = std::make_shared<HelperClient>();
                QString helperError;

                if (!client->start(&helperError))
                {
                    statusBar->clearMessage();
                    QMessageBox::critical(this, "Privileged Helper",
                            "Could not obtain raw device access.\n\n" + helperError);
                    return;
                }

                for (const auto &path : FatxDriveDetection::GetPhysicalDiskPaths())
                {
                    try
                    {
                        const auto handle = client->openDevice(path, true);
                        auto device = std::make_unique<HelperDeviceIO>(client, handle);
                        auto drive = std::make_unique<FatxDrive>(std::move(device), FatxHarddrive);

                        if (!drive->GetPartitions().empty())
                        {
                            helperSources.insert(drive.get(),
                                    HelperDriveSource{client, handle});
                            loadedDrives.push_back(std::move(drive));
                        }
                    }
                    catch (const std::string &)
                    {
                        // Not a FATX device; try the next candidate.
                    }
                    catch (const std::exception &exception)
                    {
                        QtHelpers::ShowUnexpectedError(this, exception);
                    }
                    catch (...)
                    {
                    }
                }

                statusBar->clearMessage();

                if (loadedDrives.empty())
                {
                    QMessageBox::critical(this, "Privileged Helper",
                            "The helper started, but no accessible FATX drive was found.");
                    return;
                }

                helperClient = client;
            }
            else
            {
                return;
            }
        }

        std::vector<FatxDrive *> drives;
        for (const auto &drive : loadedDrives)
            drives.push_back(drive.get());
        browser->setDrives(drives);

        SetWidgetsEnabled(true);
        statusBar->showMessage("Drive(s) loaded successfully", 3000);
    }
    catch (std::string error)
    {
        QMessageBox::critical(this, "Problem Loading",
                "The drive failed to load.\n\n" + QString::fromStdString(error));
    }
    catch (const std::exception &exception)
    {
        QtHelpers::ShowUnexpectedError(this, exception);
    }
}

void DeviceViewer::SetWidgetsEnabled(bool enabled)
{
    ui->btnPartitions->setEnabled(enabled);
    ui->btnSecurityBlob->setEnabled(enabled);
    ui->txtDriveName->setEnabled(enabled);
    ui->txtPath->setEnabled(enabled);
    ui->treeWidget->setEnabled(enabled);
    ui->treeWidget_2->setEnabled(enabled);
    ui->lblFeeMemory->setEnabled(enabled);
    ui->lblUsedSpace->setEnabled(enabled);
    ui->imgFreeMem->setEnabled(enabled);
    ui->imgUsedMem->setEnabled(enabled);
    ui->storageChart->setEnabled(enabled);
    ui->btnBackup->setEnabled(enabled);
    ui->btnRestore->setEnabled(enabled);
    ui->btnShowAll->setEnabled(enabled);
    ui->txtSearch->setEnabled(enabled);
}

void DeviceViewer::on_treeWidget_doubleClicked(const QModelIndex &index)
{
    try
    {
        // get the item
        QTreeWidgetItem *item = (QTreeWidgetItem*)index.internalPointer();

        if (OpenFileEntry(item))
            return;

        FatxFileEntry *entry = GetFatxFileEntry(item);
        if (entry != nullptr && (entry->fileAttributes & FatxDirectory) != 0)
            browser->openFolder(entry, true);
    }
    catch (std::string error)
    {
        QMessageBox::warning(this, "Problem Loading",
                "The folder failed to load.\n\n" + QString::fromStdString(error));
    }
    catch (const std::exception &exception)
    {
        QtHelpers::ShowUnexpectedError(this, exception);
    }
}

FatxFileEntry* DeviceViewer::GetFatxFileEntry(QTreeWidgetItem *item)
{
    FatxFileEntry *currentParent;
    if (item->data(5, Qt::UserRole).toBool())
    {
        Partition *part = item->data(0, Qt::UserRole).value<Partition*>();
        currentParent = &part->root;
    }
    else
        currentParent = item->data(0, Qt::UserRole).value<FatxFileEntry*>();

    return currentParent;
}

bool DeviceViewer::IsOpenableType(const QString &type)
{
    static const QSet<QString> types = {
        "STFS", "SVOD", "PEC", "XEX", "XUIZ", "Xdbf", "STRB", "YTGR",
        "Image", "Text", "XML", "Archive", "ISO", "Video"
    };
    return types.contains(type);
}

bool DeviceViewer::OpenFileEntry(QTreeWidgetItem *item)
{
    if (item == nullptr)
        return false;

    FatxFileEntry *entry = GetFatxFileEntry(item);
    if (entry == nullptr || (entry->fileAttributes & FatxDirectory))
        return false;

    const QString type = item->data(1, Qt::UserRole).toString();
    if (!IsOpenableType(type))
        return false;

    return OpenEntryAs(item, type);
}

bool DeviceViewer::OpenEntryAs(QTreeWidgetItem *item, const QString &type)
{
    if (item == nullptr)
        return false;

    FatxFileEntry *entry = GetFatxFileEntry(item);
    if (entry == nullptr || (entry->fileAttributes & FatxDirectory))
        return false;

    FatxDrive *drive = (entry->partition != nullptr) ? entry->partition->drive : browser->currentDrive();
    if (drive == nullptr)
        return false;

    openingDeviceFile = true;
    struct ResetOpening
    {
        DeviceViewer *viewer;
        ~ResetOpening()
        {
            viewer->openingDeviceFile = false;

            if (viewer->refreshTreePending)
            {
                viewer->refreshTreePending = false;
                viewer->RefreshTreeNames();
            }
        }
    } resetOpening{this};

    try
    {
        if (type == "STFS" || type == "PEC")
        {
            FatxIO io = drive->GetFatxIO(entry);
            StfsPackage package(&io, (type == "PEC") ? StfsPackagePEC : 0);

            PackageViewer viewer(statusBar, &package, gpdActions, gameActions, this, false);
            viewer.exec();

            package.Close();
            io.Close();
            return true;
        }

        if (type == "SVOD")
        {
            const std::string rootFilePath = entry->path + entry->name;
            SVOD *svod = new SVOD(rootFilePath, drive);

            // the dialog takes ownership of the SVOD
            SvodDialog dialog(svod, statusBar, this);
            dialog.exec();
            return true;
        }

        if (type == "XEX")
        {
            // the dialog owns the Xex, the stack FatxIO stays alive for exec()
            FatxIO io = drive->GetFatxIO(entry);
            Xex *xex = new Xex(&io);

            XexDialog dialog(xex, this);
            dialog.exec();
            return true;
        }

        if (type == "XUIZ")
        {
            // the dialog owns the Xuiz; the stack FatxIO must outlive it
            FatxIO io = drive->GetFatxIO(entry);
            Xuiz *xuiz = new Xuiz(&io);

            XuizDialog dialog(statusBar, xuiz, this);
            dialog.exec();
            return true;
        }

        if (type == "Xdbf")
        {
            const QString tempPath = MakeTempFile(".gpd");
            TempFileRemoval remover{tempPath};

            FatxIO io = drive->GetFatxIO(entry);
            io.SaveFile(tempPath.toStdString());
            io.Close();

            auto gpd = std::make_unique<GpdBase>(tempPath.toStdString());
            bool changed = false;
            {
                XdbfDialog dialog(statusBar, std::move(gpd), &changed, this);
                dialog.exec();
            }

            if (changed)
            {
                FatxIO replaceIo = drive->GetFatxIO(entry);
                replaceIo.ReplaceFile(tempPath.toStdString());
                replaceIo.Close();

                entry->fileSize = static_cast<u32>(QFileInfo(tempPath).size());
                item->setText(1, QString::fromStdString(ByteSizeToString(entry->fileSize)));
                browser->forgetLabel(*entry);
                RefreshTreeNames();
            }
            return true;
        }

        if (type == "STRB")
        {
            const QString tempPath = MakeTempFile(".strb");
            TempFileRemoval remover{tempPath};

            FatxIO io = drive->GetFatxIO(entry);
            io.SaveFile(tempPath.toStdString());
            io.Close();

            // the dialog owns the asset and the file it keeps open
            AvatarAsset *asset = new AvatarAsset(tempPath.toStdString());
            StrbDialog dialog(asset, this);
            dialog.exec();
            return true;
        }

        if (type == "YTGR")
        {
            const QString tempPath = MakeTempFile(".ytgr");
            TempFileRemoval remover{tempPath};

            FatxIO io = drive->GetFatxIO(entry);
            io.SaveFile(tempPath.toStdString());
            io.Close();

            Ytgr *ytgr = new Ytgr(tempPath.toStdString());
            YtgrDialog dialog(ytgr, statusBar, this);
            dialog.exec();
            return true;
        }

        if (type == "Image" || type == "Text" || type == "XML" || type == "Archive")
        {
            if (type != "Archive")
            {
                if (entry->fileSize == 0)
                    throw string("The file is empty.");
                if (entry->fileSize > kMaxMemoryViewerSize)
                    throw string("The file is too large to open in memory (limit 64 MiB).");
            }

            if (type == "Archive")
            {
                const QString tempPath = MakeTempFile(".archive");
                TempFileRemoval remover{tempPath};

                FatxIO io = drive->GetFatxIO(entry);
                io.SaveFile(tempPath.toStdString());
                io.Close();

                // ArchiveViewer keeps no handle open, but delete the temp copy when
                // the non-modal viewer closes.
                ArchiveViewer *dialog = new ArchiveViewer(tempPath, item->text(0), this);
                dialog->setAttribute(Qt::WA_DeleteOnClose);
                QObject::connect(dialog, &QObject::destroyed, dialog,
                        [tempPath]() { QFile::remove(tempPath); });
                remover.path.clear();
                dialog->show();
                return true;
            }

            std::vector<u8> buffer(entry->fileSize);
            FatxIO io = drive->GetFatxIO(entry);
            io.SetPosition(0);
            io.ReadBytes(buffer.data(), static_cast<u32>(buffer.size()));
            io.Close();

            if (type == "Image")
            {
                QImage image;
                if (!image.loadFromData(buffer.data(), static_cast<int>(buffer.size())))
                    throw string("The file is not a supported image.");

                ImageDialog dialog(image, item->text(0), this);
                dialog.exec();
                return true;
            }

            if (type == "Text")
            {
                const QByteArray text(reinterpret_cast<const char *>(buffer.data()),
                        static_cast<int>(buffer.size()));
                TextDialog dialog(text, item->text(0), this);
                dialog.exec();
                return true;
            }

            const QString xml = QString::fromUtf8(
                    reinterpret_cast<const char *>(buffer.data()), static_cast<int>(buffer.size()));
            XmlDialog dialog(xml, item->text(0), this);
            dialog.exec();
            return true;
        }

        if (type == "Video")
        {
            if (entry->fileSize > 0x80000000ull)
                throw string("The video is larger than 2 GiB and cannot be copied "
                             "to the temporary directory.");

            const QString tempRoot = QDir::tempPath();
            const QStorageInfo storage(tempRoot);
            if (storage.isValid() &&
                    static_cast<quint64>(storage.bytesAvailable()) < entry->fileSize + (64ull << 20))
                throw string("There is not enough free space in the temporary "
                             "directory for this video.");

            {
                // ASF/PlayReady files would only fail inside the media backend
                // with an opaque format error.
                FatxIO probe = drive->GetFatxIO(entry);
                const bool drm = XboxInternals::Asf::IsDrmProtected(&probe);
                probe.Close();

                if (drm)
                    throw string("This video is DRM-protected (Windows Media DRM / "
                                 "PlayReady) and cannot be played.");
            }

            // Prefer streaming straight from the drive when the helper gives
            // us an independent positional reader.
            const auto helperSource = helperSources.constFind(drive);
            if (helperSource != helperSources.constEnd())
            {
                std::vector<FileExtent> extents;
                if (drive->GetFileExtents(entry, extents))
                {
                    auto client = helperSource->client;
                    const u32 handle = helperSource->handle.handle;

                    auto stream = std::make_unique<StreamBaseDevice>(extents, entry->fileSize,
                            [client, handle](u64 offset, u8 *data, u32 length) {
                        const QByteArray chunk = client->readAt(handle, offset, length);
                        if (static_cast<u32>(chunk.size()) != length)
                            throw string("helper: short read while streaming video");
                        std::memcpy(data, chunk.constData(), length);
                    });

                    if (!stream->open(QIODevice::ReadOnly))
                        throw string("Could not open the video stream.");

                    VideoPlayback::Open(this, std::move(stream),
                            QString::fromStdString(entry->name),
                            QString::fromStdString(entry->name));
                    return true;
                }
            }

            // No independent reader (direct drive): fall back to a temp copy.
            auto tempDir = std::make_unique<QTemporaryDir>(tempRoot + "/velocity-video-XXXXXX");
            if (!tempDir->isValid())
                throw string("Could not create a temporary directory for the video.");

            const QString fileName = QFileInfo(QString::fromStdString(entry->name)).fileName();
            const QString destination = tempDir->filePath(fileName);

            FatxIO io = drive->GetFatxIO(entry);
            QProgressDialog progress(tr("Copying video..."), tr("Cancel"), 0, 100, this);
            progress.setWindowModality(Qt::WindowModal);
            progress.setMinimumDuration(0);

            struct CopyContext
            {
                QProgressDialog *dialog;
                bool cancelled;
            } context{&progress, false};

            auto copyProgress = [](void *arg, u32 current, u32 total)
            {
                auto *ctx = static_cast<CopyContext *>(arg);
                if (ctx->dialog->wasCanceled())
                {
                    ctx->cancelled = true;
                    throw string("Video copy cancelled.");
                }

                if (total > 0)
                    ctx->dialog->setMaximum(static_cast<int>(total));
                ctx->dialog->setValue(static_cast<int>(current));
                QApplication::processEvents();
            };

            try
            {
                io.SaveFile(destination.toStdString(), copyProgress, &context);
            }
            catch (const std::string &error)
            {
                if (context.cancelled)
                {
                    statusBar->showMessage(tr("Video copy cancelled"), 3000);
                    return true;
                }

                throw;
            }

            io.Close();
            progress.close();

            VideoPlayback::Open(this, destination, QString::fromStdString(entry->name),
                    std::move(tempDir));
            return true;
        }

        if (type == "ISO")
        {
            // The dialog takes ownership of the IO; the drive stays alive
            // because exec() blocks until the viewer is closed.
            auto imageIo = std::make_unique<FatxIO>(drive->GetFatxIO(entry));
            IsoDialog dialog(statusBar, this);
            if (dialog.loadIsoContents(std::move(imageIo), QString::fromStdString(entry->name)))
                dialog.exec();
            return true;
        }
    }
    catch (const std::string &error)
    {
        QMessageBox::warning(this, "Problem Opening",
                "The file could not be opened.\n\n" + QString::fromStdString(error));
    }
    catch (const std::exception &error)
    {
        QtHelpers::ShowUnexpectedError(this, error);
    }

    // The type is routable, so never fall through to folder navigation.
    return true;
}

void DeviceViewer::RefreshTreeNames()
{
    if (openingDeviceFile)
    {
        refreshTreePending = true;
        return;
    }

    browser->refreshNames();
}

void DeviceViewer::ApplyTitleIcon(const QString &titleId, const QPixmap &icon)
{
    onlineTitleIcons.insert(titleId.toUpper(), icon);
    if (!browser->friendlyNames())
        return;

    // only the icon changes: nothing is read from the drive
    std::function<void(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *item) {
        for (int i = 0; i < item->childCount(); ++i)
            visit(item->child(i));

        if (item->data(5, Qt::UserRole).toBool())
            return;
        auto *entry = item->data(0, Qt::UserRole).value<FatxFileEntry *>();
        if (entry == nullptr)
            return;
        if ((entry->fileAttributes & FatxDirectory) == 0)
            return;
        if (QString::fromStdString(entry->name).compare(titleId, Qt::CaseInsensitive) != 0)
            return;

        item->setIcon(0, CoverIcon(icon));
    };

    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); ++i)
        visit(ui->treeWidget->topLevelItem(i));
}

void DeviceViewer::ToggleFriendlyNames()
{
    const bool enabled = !browser->friendlyNames();
    QSettings("Exetelek", "Velocity").setValue("FriendlyNames", enabled);

    // rebuilds the current listing so the new mode applies immediately
    browser->setFriendlyNames(enabled);
}

bool DeviceViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->treeWidget->header()->viewport())
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        {
            // Swallow the press too: filtering only the release would leave the
            // header mid-gesture (pressed section drawn sunken, or a section
            // drag that never finishes).
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton &&
                    mouseEvent->modifiers().testFlag(Qt::ControlModifier))
            {
                headerCtrlClick = true;
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease:
        {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (headerCtrlClick && mouseEvent->button() == Qt::LeftButton)
            {
                headerCtrlClick = false;
                ToggleFriendlyNames();
                return true;
            }
            break;
        }
        default:
            break;
        }
    }

    return QDialog::eventFilter(watched, event);
}

void DeviceViewer::LoadFolderTree(QTreeWidgetItem *item)
{
    // a listing pumps the event loop; don't read the drive in between
    if (browser->isLoading())
        return;

    FatxFileEntry *folder = GetFatxFileEntry(item);
    if (folder == nullptr || (folder->fileAttributes & FatxDirectory) == 0)
        return;

    for (const EntryRow &row : browser->subfolders(*folder))
    {
        QTreeWidgetItem *subFolder = new QTreeWidgetItem(item);
        subFolder->setIcon(0, QIcon(":/Images/FolderFileIcon.png"));
        subFolder->setText(0, row.name);

        QPixmap cover;
        if (!row.thumbnail.isEmpty() && cover.loadFromData(row.thumbnail))
            subFolder->setIcon(0, CoverIcon(cover));

        subFolder->setData(0, Qt::UserRole, QVariant::fromValue(row.entry));
        subFolder->setData(4, Qt::UserRole, QVariant(item->data(4, Qt::UserRole).toInt() + 1));
        subFolder->setData(5, Qt::UserRole, QVariant::fromValue(false));

        subFolder->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    }

    if (item->childCount() == 0)
        item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
}

QTreeWidgetItem *DeviceViewer::FindNavigationDriveItem(FatxDrive *drive)
{
    if (drive == nullptr)
        return nullptr;

    for (int i = 0; i < ui->treeWidget_2->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = ui->treeWidget_2->topLevelItem(i);
        if (item->data(0, Qt::UserRole).value<FatxDrive*>() == drive)
            return item;
    }

    return nullptr;
}

QTreeWidgetItem *DeviceViewer::FindNavigationChild(QTreeWidgetItem *parent, FatxFileEntry *entry,
        const std::string &name)
{
    if (parent == nullptr)
        return nullptr;

    if (parent->childCount() == 0)
        LoadFolderTree(parent);

    // Prefer the exact entry: deletion only marks an entry in the cached
    // listing, so a deleted folder and a re-created one can share a name.
    for (int i = 0; i < parent->childCount(); ++i)
        if (GetFatxFileEntry(parent->child(i)) == entry)
            return parent->child(i);

    for (int i = 0; i < parent->childCount(); ++i)
    {
        FatxFileEntry *child = GetFatxFileEntry(parent->child(i));
        if (child == nullptr || child->nameLen == FATX_ENTRY_DELETED)
            continue;
        if (FatxDrive::NamesEqual(child->name, name))
            return parent->child(i);
    }

    return nullptr;
}

void DeviceViewer::SelectNavigationItem(FatxFileEntry *entry)
{
    if (entry == nullptr || entry->partition == nullptr || entry->partition->drive == nullptr)
        return;

    QTreeWidgetItem *driveItem = FindNavigationDriveItem(entry->partition->drive);
    if (driveItem == nullptr)
        return;

    QTreeWidgetItem *partitionItem = nullptr;
    for (int i = 0; i < driveItem->childCount(); ++i)
    {
        QTreeWidgetItem *item = driveItem->child(i);
        if (item->data(5, Qt::UserRole).toBool() &&
                item->data(0, Qt::UserRole).value<Partition*>() == entry->partition)
        {
            partitionItem = item;
            break;
        }
    }

    if (partitionItem == nullptr)
        return;

    // Walk one path component at a time. A recursive search would lazily read
    // unrelated folders; on a miss this keeps the deepest item reached.
    QTreeWidgetItem *target = partitionItem;
    if (entry != &entry->partition->root)
    {
        const std::string prefix = "Drive:\\" + entry->partition->name + "\\";
        const std::string fullPath = entry->path + entry->name;

        bool matchesPrefix = fullPath.size() >= prefix.size();
        for (size_t i = 0; matchesPrefix && i < prefix.size(); ++i)
            if (std::tolower(static_cast<unsigned char>(fullPath[i])) !=
                    std::tolower(static_cast<unsigned char>(prefix[i])))
                matchesPrefix = false;

        if (matchesPrefix)
        {
            const std::string relative = fullPath.substr(prefix.size());
            size_t start = 0;
            while (start < relative.size())
            {
                size_t end = relative.find('\\', start);
                if (end == std::string::npos)
                    end = relative.size();

                const std::string component = relative.substr(start, end - start);
                if (!component.empty())
                {
                    QTreeWidgetItem *child = FindNavigationChild(target, entry, component);
                    if (child == nullptr)
                        break;
                    target = child;
                }

                start = end + 1;
            }
        }
    }

    // Purely visual: the presenter has already updated the drive state and
    // header, and expanding a top-level item must not reload the partition list.
    QSignalBlocker blocker(ui->treeWidget_2);
    for (QTreeWidgetItem *parent = target->parent(); parent != nullptr; parent = parent->parent())
        parent->setExpanded(true);
    ui->treeWidget_2->setCurrentItem(target);
    ui->treeWidget_2->scrollToItem(target);
}

void DeviceViewer::on_btnBack_clicked()
{
    browser->goBack();
}

void DeviceViewer::GetSubFilesLocal(QString parent, QList<void*> &files)
{
    QDir dir(parent);
    foreach (QFileInfo file, dir.entryInfoList(QDir::Files))
        files.push_back(new QString(file.filePath()));

    QFileInfoList dirs = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::Dirs);
    for (int i = 0; i < dirs.size(); i++)
        GetSubFilesLocal(dirs.at(i).filePath(), files);
}

void DeviceViewer::on_treeWidget_2_itemExpanded(QTreeWidgetItem *item)
{
    if (!item->parent())
    {
        browser->showPartitions(item->data(0, Qt::UserRole).value<FatxDrive*>());
        return;
    }

    if (item->childCount() > 0)
        return;

    LoadFolderTree(item);
}

void DeviceViewer::on_treeWidget_2_itemClicked(QTreeWidgetItem *item, [[maybe_unused]] int column)
{
    if (!item->parent())
    {
        browser->showPartitions(item->data(0, Qt::UserRole).value<FatxDrive*>());
        return;
    }

    browser->openFolder(GetFatxFileEntry(item), false);
}

void DeviceViewer::on_btnSecurityBlob_clicked()
{
    FatxDrive *drive = browser->currentDrive();
    if (drive == nullptr)
        return;

    if (drive->GetFatxDriveType() == FatxHarddrive)
    {
        SecuritySectorDialog *dialog = new SecuritySectorDialog(drive, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
    else
    {
        FlashDriveConfigDataDialog *dialog = new FlashDriveConfigDataDialog(&drive->configurationData,
                statusBar, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
}

void DeviceViewer::on_btnPartitions_clicked()
{
    FatxDrive *drive = browser->currentDrive();
    if (drive == nullptr)
        return;

    PartitionDialog *dialog = new PartitionDialog(drive->GetPartitionInfo(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

void DeviceViewer::onDragEntered(QDragEnterEvent *event)
{
    if (browser->currentFolder() != nullptr && event->mimeData()->hasFormat("text/uri-list"))
    {
        event->acceptProposedAction();
        statusBar->showMessage("Copy file(s) here");
    }
}

void DeviceViewer::onDragDropped(QDropEvent *event)
{
    statusBar->showMessage("");

    const QList<QUrl> filePaths = event->mimeData()->urls();
    if (filePaths.isEmpty())
        return;

    QStringList localPaths;
    for (const QUrl &url : filePaths)
    {
        if (!url.isLocalFile())
            continue;
        localPaths.append(url.toLocalFile());
    }

    if (localPaths.isEmpty())
        return;

    const QString rootPath = QFileInfo(localPaths.first()).absolutePath();

    QList<void*> files;
    for (const QString &rawPath : localPaths)
    {
        if (QFileInfo(rawPath).isDir())
            GetSubFilesLocal(rawPath, files);
        else
            files.push_back(new QString(rawPath));
    }

    InjectFiles(files, rootPath);
}

void DeviceViewer::onDragLeft([[maybe_unused]] QDragLeaveEvent *event)
{
    statusBar->showMessage("");
}

void DeviceViewer::on_txtPath_returnPressed()
{
    browser->openTypedPath(ui->txtPath->text());
}

void DeviceViewer::on_btnBackup_clicked()
{
    FatxDrive *drive = browser->currentDrive();
    if (drive == nullptr)
        return;

    QString savePath = QFileDialog::getSaveFileName(this, "Create a backup for your device",
            QtHelpers::DefaultLocation() + "/Drive Backup.bin");

    if (savePath == "")
        return;

    SingleProgressDialog *dialog = new SingleProgressDialog(FileSystemFATX, drive, OpBackup, "",
            savePath, nullptr, this);
    dialog->setModal(true);
    dialog->show();
    dialog->start();
}

void DeviceViewer::on_btnRestore_clicked()
{
    FatxDrive *drive = browser->currentDrive();
    if (drive == nullptr)
        return;

    QString openPath = QFileDialog::getOpenFileName(this, "Choose a backup to restore from",
            QtHelpers::DefaultLocation() + "/Drive Backup.bin");

    if (openPath == "")
        return;

    SingleProgressDialog *dialog = new SingleProgressDialog(FileSystemFATX, drive, OpRestore, "",
            openPath, nullptr, this);
    dialog->setModal(true);
    dialog->show();
    dialog->start();

    // the drive's name and folders may all have changed
    browser->reloadDrive();
}

void DeviceViewer::on_txtSearch_textChanged(const QString &arg1)
{
    QtHelpers::SearchTreeWidget(ui->treeWidget, ui->txtSearch, arg1);
}

void DeviceViewer::on_btnShowAll_clicked()
{
    ui->txtSearch->setText("");
    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); i++)
        ui->treeWidget->topLevelItem(i)->setHidden(false);
    QtHelpers::ClearErrorStyle(ui->txtSearch);
}

void DeviceViewer::on_txtDriveName_editingFinished()
{
    browser->renameDrive(ui->txtDriveName->text());
}
