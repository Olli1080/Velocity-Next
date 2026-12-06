#include "isodialog.h"
#include "isosectordialog.h"
#include "qthelpers.h"
#include "contentopener.h"
#include <XboxInternals/Error.h>
#include "XboxInternals/IO/IsoIO.h"
#include "XboxInternals/Stfs/StfsConstants.h"

#include <algorithm>

#include <QPushButton>
#include <QTreeWidget>
#include <QLineEdit>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMessageBox>
#include <QMenu>
#include <QHeaderView>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTextStream>
#include <QStatusBar>

#include <exception>
#include <string>

#include <QPixmap>
#include <QBuffer>
#include <QStringDecoder>
#include <QStringConverter>
#include <QProgressDialog>
#include <QTimer>
#include <QRegularExpression>
#include <QApplication>

#include <QtConcurrent/QtConcurrent>
#include <fstream>
#include <memory>
#include "XboxInternals/Iso/IsoImage.h"
#include "XboxInternals/Disc/Gdfx.h"

using namespace XboxInternals;

namespace
{
    // the item data roles of the tree's entries
    constexpr int kPathInIsoRole = Qt::UserRole;
    constexpr int kMagicRole = Qt::UserRole + 1;
    constexpr int kIsDirectoryRole = Qt::UserRole + 2;
    // The path's bytes as stored in the image. kPathInIsoRole decodes them as
    // UTF-8, so a Latin-1 name no longer matches once encoded back.
    constexpr int kRawPathRole = Qt::UserRole + 3;

    std::string RawPath(const QTreeWidgetItem *item)
    {
        return item->data(0, kRawPathRole).toByteArray().toStdString();
    }
}

namespace
{
    // Thrown from the per-file progress callback so the destructor can join a
    // running extractAll() instead of freeing `iso_` underneath it.
    struct IsoExtractionCancelled : std::exception
    {
        const char *what() const noexcept override { return "Extraction cancelled."; }
    };
}

// Helper function to format file sizes
static QString formatSize(quint64 size) {
    const quint64 KB = 1024;
    const quint64 MB = KB * 1024;
    const quint64 GB = MB * 1024;
    
    if (size >= GB) {
        return QString::number(static_cast<double>(size) / static_cast<double>(GB), 'f', 2) + " GB";
    } else if (size >= MB) {
        return QString::number(static_cast<double>(size) / static_cast<double>(MB), 'f', 2) + " MB";
    } else if (size >= KB) {
        return QString::number(static_cast<double>(size) / static_cast<double>(KB), 'f', 2) + " KB";
    } else {
        return QString::number(size) + " bytes";
    }
}

IsoDialog::IsoDialog(QStatusBar* statusBar, QWidget* parent)
    : QDialog(parent), statusBar_(statusBar)
{
    setWindowTitle(tr("Xbox 360 ISO Browser"));
    setAcceptDrops(true);
    resize(900, 600);

    // Top button row
    extractSelectedButton_ = new QPushButton(tr("Extract Selected"), this);
    extractAllButton_ = new QPushButton(tr("Extract All Files"), this);
    expandAllButton_ = new QPushButton(tr("Expand All"), this);
    collapseAllButton_ = new QPushButton(tr("Collapse All"), this);
    sectorToolButton_ = new QPushButton(tr("Sector Tool"), this);
    
    extractSelectedButton_->setEnabled(false);
    extractAllButton_->setEnabled(false);
    expandAllButton_->setEnabled(false);
    collapseAllButton_->setEnabled(false);
    sectorToolButton_->setEnabled(false);

    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->addWidget(extractSelectedButton_);
    buttonLayout->addWidget(extractAllButton_);
    buttonLayout->addStretch();
    buttonLayout->addWidget(sectorToolButton_);
    buttonLayout->addWidget(expandAllButton_);
    buttonLayout->addWidget(collapseAllButton_);

    // Search box
    auto* searchLayout = new QHBoxLayout();
    auto* searchLabel = new QLabel(tr("Search:"), this);
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText(tr("Filter files by name..."));
    searchBox_->setClearButtonEnabled(true);
    searchLayout->addWidget(searchLabel);
    searchLayout->addWidget(searchBox_);

    // Tree widget for ISO contents (collapsible hierarchy)
    tree_ = new QTreeWidget(this);
    tree_->setHeaderLabels({tr("Name"), tr("Size"), tr("Sector"), tr("Address")});
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->header()->setStretchLastSection(true);  // Last column stretches to fill space
    tree_->header()->setSectionResizeMode(QHeaderView::Interactive);  // All columns manually resizable
    tree_->setColumnWidth(0, 300);  // Name column default width
    tree_->setColumnWidth(1, 100);  // Size column
    tree_->setColumnWidth(2, 100);  // Sector column
    tree_->setIndentation(20); // Proper indentation for folders

    // Setup context menu like Gualdimar does
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->addLayout(buttonLayout);
    mainLayout->addLayout(searchLayout);
    mainLayout->addWidget(tree_);

    connect(extractSelectedButton_, &QPushButton::clicked, this, &IsoDialog::onExtractSelected);
    connect(extractAllButton_, &QPushButton::clicked, this, &IsoDialog::onExtractAll);
    connect(expandAllButton_, &QPushButton::clicked, this, &IsoDialog::onExpandAll);
    connect(collapseAllButton_, &QPushButton::clicked, this, &IsoDialog::onCollapseAll);
    connect(sectorToolButton_, &QPushButton::clicked, this, &IsoDialog::onSectorToolClicked);
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, &IsoDialog::onItemDoubleClicked);
    connect(searchBox_, &QLineEdit::textChanged, this, &IsoDialog::onSearchTextChanged);
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, &IsoDialog::showContextMenu);
}

IsoDialog::~IsoDialog()
{
    // The extraction lambda captures `this` and reaches `iso_`; both die with
    // this object. Join it first - the flag makes the worker stop at the next
    // file boundary.
    if (extractionWatcher_ != nullptr && !extractionWatcher_->isFinished())
    {
        cancelExtraction_ = true;
        extractionWatcher_->waitForFinished();
    }

    // Child viewers hold IsoIO objects that point into iso_ (the image IO plus
    // GdfxFileEntry entries). Destroy them before the image is released.
    ContentOpener::CloseViewers(this);
}

void IsoDialog::prepareForNewImage()
{
    // Non-modal child viewers hold IsoIO objects that point into the current
    // IsoImage (the image IO plus GdfxFileEntry into `root`). Opening another
    // image calls IsoImage::close(), which frees both while those viewers are
    // still alive. Destroy them first so no IsoIO outlives the image it reads.
    ContentOpener::CloseViewers(this);

    tree_->clear();
    folderItems_.clear();

    if (!iso_) iso_.reset(new XboxInternals::Iso::IsoImage());
}

void IsoDialog::finishLoading(const QString &displayName)
{
    populateTree();

    extractSelectedButton_->setEnabled(true);
    extractAllButton_->setEnabled(true);
    expandAllButton_->setEnabled(true);
    collapseAllButton_->setEnabled(true);
    sectorToolButton_->setEnabled(true);

    const auto& info = iso_->info();
    const QString fileName = QFileInfo(displayName).fileName();
    QString xgdVersion = QString::fromStdString(iso_->GetXGDVersion());

    // XGD2/XGD3 are verified on retail images; XGD1 and 2352-byte dumps have
    // only synthetic coverage so far.
    if (xgdVersion == "XGD1" || info.sectorStride == 2352)
        xgdVersion += " (experimental)";
    const QString sizeStr = formatSize(info.imageSize);
    const QString titleName = QString::fromStdWString(iso_->GetTitleName());

    if (titleName.isEmpty())
    {
        setWindowTitle(tr("Xbox 360 ISO Browser - %1 (%2) - %3")
                       .arg(fileName, xgdVersion, sizeStr));
    }
    else
    {
        setWindowTitle(tr("Xbox 360 ISO Browser - %1 [%2] (%3) - %4")
                       .arg(fileName, titleName, xgdVersion, sizeStr));
    }

    if (statusBar_) {
        statusBar_->showMessage(tr("ISO parsed successfully"), 5000);
    }
}

void IsoDialog::setExtractionBusy(bool busy)
{
    tree_->setEnabled(!busy);
    searchBox_->setEnabled(!busy);
    extractSelectedButton_->setEnabled(!busy);
    extractAllButton_->setEnabled(!busy);
    expandAllButton_->setEnabled(!busy);
    collapseAllButton_->setEnabled(!busy);
    sectorToolButton_->setEnabled(!busy);
}

void IsoDialog::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void IsoDialog::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    for (const QUrl& u : urls) {
        const QString path = u.toLocalFile();
        if (!path.isEmpty() && path.endsWith(".iso", Qt::CaseInsensitive)) {
            loadIsoContents(path);
            break;  // Only load first ISO
        }
    }
}

bool IsoDialog::loadIsoContents(const QString& path) {
    prepareForNewImage();
    currentIsoPath_ = path;

    if (!iso_->open(path.toStdString())) {
        QMessageBox::warning(this, tr("Error"),
            tr("Failed to open ISO file:\n%1\n\nThis could be due to:\n"
               "- File is not a valid Xbox 360 ISO\n"
               "- Magic string not found at expected offsets\n"
               "- File access permissions\n"
               "- Corrupted file\n"
               "- The image is 4 GiB or larger and cannot be stored on FATX").arg(path));
        return false;
    }

    finishLoading(path);
    return true;
}

bool IsoDialog::loadIsoContents(std::unique_ptr<BaseIO> io, const QString &displayName) {
    prepareForNewImage();
    currentIsoPath_ = displayName;

    if (!iso_->open(std::move(io))) {
        QMessageBox::warning(this, tr("Error"),
            tr("Failed to open ISO image:\n%1\n\nThis could be due to:\n"
               "- File is not a valid Xbox 360 ISO\n"
               "- Magic string not found at expected offsets\n"
               "- Corrupted file\n"
               "- The image is 4 GiB or larger and cannot be stored on FATX").arg(displayName));
        return false;
    }

    finishLoading(displayName);
    return true;
}

QTreeWidgetItem* IsoDialog::findOrCreateFolder(const QString& path) {
    if (path.isEmpty()) return nullptr;
    
    // Check cache first
    if (folderItems_.contains(path)) {
        return folderItems_[path];
    }
    
    // Split path and create hierarchy
    QStringList parts = path.split('/', Qt::SkipEmptyParts);
    QTreeWidgetItem* parent = nullptr;
    QString currentPath;
    
    for (const QString& part : parts) {
        currentPath += (currentPath.isEmpty() ? "" : "/") + part;
        
        if (folderItems_.contains(currentPath)) {
            parent = folderItems_[currentPath];
        } else {
            QTreeWidgetItem* item;
            if (parent) {
                item = new QTreeWidgetItem(parent);
            } else {
                item = new QTreeWidgetItem(tree_);
            }
            
            item->setText(0, part);
            item->setText(1, tr("Folder"));
            item->setText(2, "");
            item->setData(0, Qt::UserRole, currentPath);
            item->setData(0, Qt::UserRole + 1, true); // Mark as folder
            
            folderItems_[currentPath] = item;
            parent = item;
        }
    }
    
    return parent;
}



void IsoDialog::populateTree() {
    // Get the GDFX root entries directly (already sorted with directories first)
    iso_->GetFileListing();
    
    // Build tree - icons created directly in buildTreeItem like PackageViewer does
    for (const auto& entry : iso_->root) {
        buildTreeItem(tree_, nullptr, entry);
    }
}

void IsoDialog::buildTreeItem(QTreeWidget* tree, QTreeWidgetItem* parent, 
                              const GdfxFileEntry& entry) {
    QTreeWidgetItem* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
    
    item->setText(0, QString::fromStdString(entry.name));
    
    // Store metadata using custom data roles like Gualdimar does
    QString fullPath = QString::fromStdString(entry.filePath + entry.name);
    item->setData(0, kPathInIsoRole, fullPath);
    item->setData(0, kRawPathRole, QByteArray::fromStdString(entry.filePath + entry.name));
    item->setData(0, kMagicRole, entry.magic);
    
    bool isDirectory = XboxInternals::HasFlag(entry.attributes, GdfxDirentAttributes::Directory);
    item->setData(0, kIsDirectoryRole, isDirectory);
    
    if (isDirectory) {
        item->setIcon(0, QIcon(":/Images/FolderFileIcon.png"));
        item->setText(1, "");
        item->setText(2, QString("0x%1").arg(entry.sector, 0, 16).toUpper());
        quint64 address = iso_->SectorToAddress(entry.sector);
        item->setText(3, QString("0x%1").arg(address, 0, 16).toUpper());
        
        // Recursively add children
        for (const auto& child : entry.files) {
            buildTreeItem(tree, item, child);
        }
    } else {
        // File icon using QtHelpers pattern
        QIcon fileIcon;
        
        QtHelpers::GetFileIcon(entry.magic, QString::fromStdString(entry.name), fileIcon, *item);
        item->setIcon(0, fileIcon);
        item->setText(1, formatSize(entry.size));
        item->setText(2, QString("0x%1").arg(entry.sector, 0, 16).toUpper());
        quint64 address = iso_->SectorToAddress(entry.sector);
        item->setText(3, QString("0x%1").arg(address, 0, 16).toUpper());
    }
}

void IsoDialog::onExtractSelected() {
    auto selected = tree_->selectedItems();
    if (selected.isEmpty()) {
        QMessageBox::information(this, tr("Info"), tr("No files or folders selected"));
        return;
    }

    const QString outDir = QFileDialog::getExistingDirectory(this, tr("Select Output Directory"));
    if (outDir.isEmpty()) return;

    int extracted = 0;
    auto entries = iso_->listEntries();
    
    for (auto* item : selected) {
        // Compared as the image's bytes: decoded, two names that are not
        // UTF-8 can look alike, and the relative path would lose their bytes.
        const std::string itemPath = RawPath(item);
        bool isFolder = item->data(0, kIsDirectoryRole).toBool();

        if (isFolder) {
            // Extract all files within this folder, preserving structure from parent
            const std::string folderPrefix = itemPath + "/";

            // Get the parent path to strip (everything before the selected folder)
            const size_t lastSlash = itemPath.rfind('/');
            const size_t parentLength = (lastSlash != std::string::npos) ? lastSlash + 1 : 0;

            for (const auto& entry : entries) {
                if (entry.type == XboxInternals::Iso::IsoEntryType::File &&
                    entry.path.starts_with(folderPrefix)) {

                    // Create a modified entry with the path relative to the parent
                    XboxInternals::Iso::IsoEntry modEntry = entry;
                    modEntry.path = entry.path.substr(parentLength);

                    if (iso_->extractFile(modEntry, outDir.toStdString())) {
                        extracted++;
                    }
                }
            }
        } else {
            // Extract single file with just its filename
            for (const auto& entry : entries) {
                if (entry.path == itemPath &&
                    entry.type == XboxInternals::Iso::IsoEntryType::File) {
                    
                    // Create a modified entry with just the filename
                    XboxInternals::Iso::IsoEntry modEntry = entry;
                    modEntry.path = entry.name;  // Use just the filename
                    
                    if (iso_->extractFile(modEntry, outDir.toStdString())) {
                        extracted++;
                    }
                    break;
                }
            }
        }
    }

    QMessageBox::information(this, tr("Success"), tr("Extracted %1 file(s)").arg(extracted));
}

void IsoDialog::onExtractAll() {
    if (extractionWatcher_ != nullptr && !extractionWatcher_->isFinished())
    {
        QMessageBox::information(this, tr("Extraction in progress"),
                tr("Wait for the current extraction to finish before starting another."));
        return;
    }

    const QString outDir = QFileDialog::getExistingDirectory(this, tr("Select Output Directory for Batch Export"));
    if (outDir.isEmpty()) return;

    cancelExtraction_ = false;
    setExtractionBusy(true);

    // Derive a default folder name using any Title ID embedded in the ISO filename
    const QString isoBaseName = QFileInfo(currentIsoPath_).baseName();
    QString folderName;
    QRegularExpression titleIdRegex(QStringLiteral("([0-9A-Fa-f]{8})"));
    const QRegularExpressionMatch titleIdMatch = titleIdRegex.match(isoBaseName);
    if (titleIdMatch.hasMatch()) {
        folderName = titleIdMatch.captured(1).toUpper();
    } else {
        folderName = isoBaseName;
    }

    QString fullOutDir = outDir + "/" + folderName;
    
    // Create progress dialog
    extractionProgress_ = new QProgressDialog(tr("Extracting ISO..."), QString(), 0, 100, this);
    extractionProgress_->setWindowModality(Qt::WindowModal);
    extractionProgress_->setMinimumDuration(0);
    extractionProgress_->setValue(0);
    extractionProgress_->setAutoClose(false);  // Don't auto-close when reaching 100%
    extractionProgress_->setAutoReset(false);  // Don't auto-reset
    
    // Setup watcher for extraction (only once)
    if (!extractionWatcher_) {
        extractionWatcher_ = new QFutureWatcher<ExtractionResult>(this);
        connect(extractionWatcher_, &QFutureWatcher<ExtractionResult>::finished,
                this, &IsoDialog::onExtractionFinished);
        // Connect progress signal (only once)
        connect(this, &IsoDialog::extractionProgressUpdate, this, &IsoDialog::onProgressUpdate);
    }
    
    // Run extraction in background
    auto future = QtConcurrent::run([this, fullOutDir]() -> ExtractionResult {
        // Progress callback that emits signal
        auto progressCallback = [](void* arg, uint32_t current, uint32_t total) {
            IsoDialog* dialog = static_cast<IsoDialog*>(arg);
            if (dialog->cancelExtraction_.load())
                throw IsoExtractionCancelled();
            emit dialog->extractionProgressUpdate(static_cast<int>(current), static_cast<int>(total));
        };
        
        bool success = false;
        try
        {
            success = iso_->extractAll(fullOutDir.toStdString(), progressCallback, this);
        }
        catch (const IsoExtractionCancelled&)
        {
            return ExtractionResult{false, 0, QStringLiteral("Extraction cancelled."), fullOutDir};
        }
        catch (const XboxInternals::Error &error)
        {
            // Backend parsers throw std::string; do not let it escape into the
            // event loop through QFutureWatcher::result().
            return ExtractionResult{false, 0, QString::fromUtf8(error.what()), fullOutDir};
        }
        catch (const std::exception& error)
        {
            return ExtractionResult{false, 0, QString::fromUtf8(error.what()), fullOutDir};
        }
        
        // Count actual extracted files by scanning the output directory
        int fileCount = 0;
        QDirIterator it(fullOutDir, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (it.fileInfo().isFile()) {
                fileCount++;
            }
        }
        
        return ExtractionResult{success, fileCount, "", fullOutDir};
    });
    
    extractionWatcher_->setFuture(future);
}

void IsoDialog::onProgressUpdate(int current, int total) {
    if (extractionProgress_) {
        extractionProgress_->setMaximum(total);
        extractionProgress_->setValue(current);
    }
}

void IsoDialog::onItemDoubleClicked(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column);

    if (item->data(0, kIsDirectoryRole).toBool())
        return;

    const QString type = item->data(1, Qt::UserRole).toString();
    if (Content::FromKey(type) == Content::ContentType::Unknown) {
        const u32 magic = item->data(0, kMagicRole).toUInt();
        QMessageBox::information(this, tr("File Info"),
            tr("File: %1\nMagic: 0x%2\n\n(Binary file - no preview available)")
            .arg(item->text(0))
            .arg(magic, 8, 16, QChar('0')).toUpper());
        return;
    }

    openEntry(item, type);
}

void IsoDialog::openEntry(QTreeWidgetItem* item, const QString& type) {
    // The extraction runs on another thread and reads the image through iso_.
    if (extractionWatcher_ != nullptr && !extractionWatcher_->isFinished()) {
        QMessageBox::information(this, tr("Open"), tr("Wait for the current extraction to finish."));
        return;
    }
    if (!iso_)
        return;

    // GetFileEntry throws for a missing name; an exception must not leave
    // this slot, Qt's event loop does not handle it.
    GdfxFileEntry* entry = nullptr;
    try {
        entry = iso_->GetFileEntry(RawPath(item));
    } catch (const std::exception &) {
    }
    if (entry == nullptr) {
        QMessageBox::warning(this, tr("Error"), tr("The file could not be found in the image."));
        return;
    }

    ContentOpener::Source source;
    source.name = item->text(0);
    source.size = entry->size;
    source.openIO = [this, entry]() -> std::unique_ptr<BaseIO> {
        std::unique_ptr<IsoIO> io = iso_->GetIO(entry);
        if (!io)
            throw XboxInternals::Error("The file could not be opened in the image.");
        return io;
    };
    // The image is read-only and a copy would only cost time.
    source.openInPlace = true;

    ContentOpener::Context context;
    context.parent = this;
    context.statusBar = statusBar_;
    ContentOpener::OpenContent(Content::FromKey(type), source, context);
}

void IsoDialog::onSearchTextChanged(const QString& text) {
    // Simple search: hide items that don't match
    QString searchLower = text.toLower();
    
    QTreeWidgetItemIterator it(tree_);
    while (*it) {
        QTreeWidgetItem* item = *it;
        QString itemName = item->text(0).toLower();
        
        if (searchLower.isEmpty() || itemName.contains(searchLower)) {
            item->setHidden(false);
        } else {
            // Only hide files, not folders (folders might contain matching files)
            bool isFolder = item->data(0, Qt::UserRole + 1).toBool();
            if (!isFolder) {
                item->setHidden(true);
            }
        }
        ++it;
    }
}

void IsoDialog::showContextMenu(const QPoint& point) {
    // Get the item at the click position
    QTreeWidgetItem* item = tree_->itemAt(point);
    if (!item) return;
    
    // Create context menu
    QMenu contextMenu(this);
    
    // Only show Extract for single selection and non-directories
    if (tree_->selectedItems().size() == 1) {
        bool isDirectory = item->data(0, kIsDirectoryRole).toBool();
        if (!isDirectory) {
            QAction* playAction = nullptr;
            if (item->data(1, Qt::UserRole).toString() == Content::Key(Content::ContentType::Video))
                playAction = contextMenu.addAction(tr("Play"));

            QAction* extractAction = contextMenu.addAction(QIcon(":/Images/extract.png"), tr("Extract"));

            // Show menu and handle result
            QPoint globalPos = tree_->mapToGlobal(point);
            QAction* selectedAction = contextMenu.exec(globalPos);

            if (playAction != nullptr && selectedAction == playAction) {
                openEntry(item, Content::Key(Content::ContentType::Video));
            } else if (selectedAction == extractAction) {
                // Extract single file
                QString pathInISO = item->data(0, kPathInIsoRole).toString();
                
                QString defaultName = QFileInfo(pathInISO).fileName();
                QString savePath = QFileDialog::getSaveFileName(this, tr("Extract File"), defaultName);
                if (savePath.isEmpty()) return;
                
                try {
                    // Get IO for reading the file
                    std::unique_ptr<IsoIO> io = iso_->GetIO(RawPath(item));
                    if (!io) {
                        QMessageBox::warning(this, tr("Error"), tr("Failed to open file in ISO"));
                        return;
                    }
                    
                    QFile outFile(savePath);
                    if (!outFile.open(QIODevice::WriteOnly)) {
                        QMessageBox::warning(this, tr("Error"), tr("Failed to create output file"));
                        return;
                    }

                    // Copy in 1 MiB pieces. Reading the file in one go cut a
                    // file of 4 GiB or more to its size modulo 4 GiB, since
                    // ReadBytes takes a 32-bit length.
                    const u64 fileSize = io->Length();
                    std::vector<u8> buffer(0x100000);
                    io->SetPosition(0);
                    for (u64 copied = 0; copied < fileSize;) {
                        // at most the buffer size
                        const u32 chunk = static_cast<u32>(std::min<u64>(fileSize - copied, buffer.size()));
                        io->ReadBytes(buffer.data(), chunk);
                        if (outFile.write(reinterpret_cast<const char*>(buffer.data()), chunk) != chunk) {
                            QMessageBox::warning(this, tr("Error"), tr("Failed to write the output file"));
                            return;
                        }
                        copied += chunk;
                    }
                    outFile.close();
                    
                    if (statusBar_) {
                        statusBar_->showMessage(tr("File extracted successfully"), 5000);
                    }
                } catch (const std::exception& e) {
                    QMessageBox::warning(this, tr("Error"), 
                                       tr("Failed to extract file: %1").arg(e.what()));
                }
            }
        }
    }
}

void IsoDialog::onExpandAll() {
    tree_->expandAll();
}

void IsoDialog::onCollapseAll() {
    tree_->collapseAll();
}

void IsoDialog::onExtractionFinished() {
    setExtractionBusy(false);

    // Close and cleanup progress dialog first
    if (extractionProgress_) {
        extractionProgress_->reset();  // Reset before deleting to avoid issues
        extractionProgress_->deleteLater();  // Use deleteLater instead of immediate delete
        extractionProgress_ = nullptr;
    }
    
    // Get result before showing message box
    if (extractionWatcher_) {
        auto result = extractionWatcher_->result();
        
        // Use QTimer::singleShot to show message box after event loop processes deletion
        QTimer::singleShot(100, this, [this, result]() {
            if (result.success) {
                QString message = tr("Successfully extracted %n file(s) to:\n%1", "", result.filesExtracted)
                                  .arg(result.outputPath);
                QMessageBox::information(this, tr("Extraction Complete"), message);
                
                if (statusBar_) {
                    QString statusMsg = result.filesExtracted == 1 
                        ? tr("File extracted successfully")
                        : tr("Files extracted successfully");
                    statusBar_->showMessage(statusMsg, 5000);
                }
            } else {
                QString message = tr("Extraction failed");
                if (!result.errorMessage.isEmpty()) {
                    message += tr(":\n%1").arg(result.errorMessage);
                }
                QMessageBox::warning(this, tr("Error"), message);
            }
        });
    }
}

void IsoDialog::onSectorToolClicked() {
    if (!iso_) return;
    
    IsoSectorDialog dialog(iso_.get(), this);
    dialog.exec();
}

