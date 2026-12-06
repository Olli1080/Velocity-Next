#include "deviceviewer.h"
#include "ui_deviceviewer.h"

#include <QDir>
#include <QSignalBlocker>

#include <cctype>
#include <cstring>
#include <functional>

namespace
{
    QIcon CoverIcon(const QPixmap &pixmap)
    {
        return QIcon(pixmap.scaled(50, 50, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}
#include <QSettings>
#include <QFile>
#include <QFileInfo>

#include "device/ContentNames.h"
#include "titlenameservice.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/AsciiCase.h>

#include "streambasedevice.h"
#include "contentopener.h"
#include "fatxchainrepair.h"

using namespace XboxInternals;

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
    return QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No) ==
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
    catch (const XboxInternals::Error &)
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
                !XboxInternals::HasFlag(firstEntry->fileAttributes, FatxDirentAttributes::Directory);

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
            // the job keeps copies, so a refresh cannot pull the entries away
            FatxExtractJob job{browser->currentDrive(), {}, QString::fromStdString(FullPath(*folder)), {}};
            for (FatxFileEntry *file : browser->filesBelow(SelectedEntries()))
                job.files.push_back(*file);

            // get the save path
            QString path = QFileDialog::getExistingDirectory(this, "Save Location",
                    QtHelpers::DefaultLocation());

            if (path.isEmpty())
                return;

            // save the file to the local disk
            MultiProgressDialog *dialog = new MultiProgressDialog(std::move(job), path + "/", this);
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

            InjectFiles(toInjectPaths, "");
        }
        else if (selectedItem->text() == "Copy Folder Here")
        {
            QString source = QFileDialog::getExistingDirectory(this, "Choose a folder to copy...",
                    QtHelpers::DefaultLocation());
            if (source == "")
                return;

            QStringList files;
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
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::warning(this, "Problem", "The operation failed.\n\n" + QString::fromUtf8(error.what()));
    }
    catch (const std::exception &exception)
    {
        QtHelpers::ShowUnexpectedError(this, exception);
    }
}

void DeviceViewer::InjectFiles(const QStringList &files, const QString &rootPath)
{
    MultiProgressDialog *dialog = new MultiProgressDialog(
            FatxInjectJob{browser->currentDrive(), files, browser->currentFolder(), rootPath}, "", this);
    dialog->setModal(true);
    dialog->show();
    dialog->start();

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
                        auto drive = std::make_unique<FatxDrive>(std::move(device), FatxDriveType::HardDrive);

                        if (!drive->GetPartitions().empty())
                        {
                            helperSources.insert(drive.get(),
                                    HelperDriveSource{client, handle});
                            loadedDrives.push_back(std::move(drive));
                        }
                    }
                    catch (const XboxInternals::Error &)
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
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::critical(this, "Problem Loading",
                "The drive failed to load.\n\n" + QString::fromUtf8(error.what()));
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
        // get the item; a QTreeWidget's model keeps it as the index's pointer
        QTreeWidgetItem *item = static_cast<QTreeWidgetItem*>(index.internalPointer());

        if (OpenFileEntry(item))
            return;

        FatxFileEntry *entry = GetFatxFileEntry(item);
        if (entry != nullptr && XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
            browser->openFolder(entry, true);
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::warning(this, "Problem Loading",
                "The folder failed to load.\n\n" + QString::fromUtf8(error.what()));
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
    return Content::FromKey(type) != Content::ContentType::Unknown;
}

bool DeviceViewer::OpenFileEntry(QTreeWidgetItem *item)
{
    if (item == nullptr)
        return false;

    FatxFileEntry *entry = GetFatxFileEntry(item);
    if (entry == nullptr || XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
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
    if (entry == nullptr || XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
        return false;

    FatxDrive *drive = (entry->partition != nullptr) ? entry->partition->drive : browser->currentDrive();
    if (drive == nullptr)
        return false;

    // The file is edited in place, which may grow it; a damaged chain has to be
    // repaired before that, and only if the user agrees. Declining leaves the
    // file readable; an edit that needs more clusters then fails with a message.
    try
    {
        drive->ReadClusterChain(entry);
        if (entry->chainDamaged)
            ConfirmFatxChainRepair(this, *drive, *entry);
    }
    catch (const std::exception &error)
    {
        QMessageBox::critical(this, "Problem", QString::fromUtf8(error.what()));
        return false;
    }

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

    ContentOpener::Source source;
    source.name = QString::fromStdString(entry->name);
    source.size = entry->fileSize;
    source.openIO = [drive, entry]() -> std::unique_ptr<BaseIO>
    {
        return std::make_unique<FatxIO>(drive->GetFatxIO(entry));
    };
    // FatxIO writes and grows the file on the drive, so packages are edited
    // in place; the drive is only safe to use while this call runs.
    source.openInPlace = true;
    source.readersEndWithCall = true;
    source.openSvod = [drive, entry]() { return new SVOD(entry->path + entry->name, drive); };
    source.writeBack = [this, drive, entry, item](const QString &editedCopy)
    {
        FatxIO io = drive->GetFatxIO(entry);
        try
        {
            io.ReplaceFile(editedCopy.toStdString());
        }
        catch (const FatxDamagedChainError &)
        {
            // not repaired when the file was opened (or damaged since)
            if (!ConfirmFatxChainRepair(this, *drive, *entry))
                throw XboxInternals::Error("The file on the drive was not changed: its cluster chain is damaged "
                        "and was not repaired.");
            FatxIO repaired = drive->GetFatxIO(entry);
            repaired.ReplaceFile(editedCopy.toStdString());
        }
        io.Close();

        entry->fileSize = static_cast<u32>(QFileInfo(editedCopy).size());
        item->setText(1, QString::fromStdString(ByteSizeToString(entry->fileSize)));
        browser->forgetLabel(*entry);
        RefreshTreeNames();
    };

    // Stream videos straight from the drive when the helper gives an
    // independent positional reader; a direct drive needs a temporary copy.
    const auto helperSource = helperSources.constFind(drive);
    if (helperSource != helperSources.constEnd())
    {
        auto client = helperSource->client;
        const u32 handle = helperSource->handle.handle;
        source.openVideoStream = [drive, entry, client, handle]() -> std::unique_ptr<QIODevice>
        {
            std::vector<FileExtent> extents;
            if (!drive->GetFileExtents(entry, extents))
                return nullptr;

            auto stream = std::make_unique<StreamBaseDevice>(extents, entry->fileSize,
                    [client, handle](u64 offset, u8 *buffer, u32 length) {
                const QByteArray chunk = client->readAt(handle, offset, length);
                if (static_cast<u32>(chunk.size()) != length)
                    throw XboxInternals::Error("helper: short read while streaming video");
                std::memcpy(buffer, chunk.constData(), length);
            });
            if (!stream->open(QIODevice::ReadOnly))
                throw XboxInternals::Error("Could not open the video stream.");
            return stream;
        };
    }

    ContentOpener::Context context;
    context.parent = this;
    context.statusBar = statusBar;
    context.gpdActions = gpdActions;
    context.gameActions = gameActions;
    ContentOpener::OpenContent(Content::FromKey(type), source, context);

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
        if (!XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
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
    if (folder == nullptr || !XboxInternals::HasFlag(folder->fileAttributes, FatxDirentAttributes::Directory))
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

        if (AsciiCase::StartsWith(fullPath, prefix))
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

void DeviceViewer::GetSubFilesLocal(QString parent, QStringList &files)
{
    QDir dir(parent);
    for (const QFileInfo &file : dir.entryInfoList(QDir::Files))
        files.push_back(file.filePath());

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

    if (drive->GetFatxDriveType() == FatxDriveType::HardDrive)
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

    QStringList files;
    for (const QString &rawPath : localPaths)
    {
        if (QFileInfo(rawPath).isDir())
            GetSubFilesLocal(rawPath, files);
        else
            files.push_back(rawPath);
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

    SingleProgressDialog dialog(FatxBackupJob{drive, savePath}, this);
    dialog.setModal(true);
    dialog.show();
    dialog.start();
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

    {
        SingleProgressDialog dialog(FatxRestoreJob{drive, openPath}, this);
        dialog.setModal(true);
        dialog.show();
        dialog.start();
    }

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
