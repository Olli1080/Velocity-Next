#include "archiveviewer.h"
#include "ui_archiveviewer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <XboxInternals/Utils.h>

// archive_entry.h includes <windows.h> on Windows. The full header pulls in
// winioctl.h, whose enumerators clash with XboxInternals' unscoped enums
// (Unknown in StfsConstants.h), so keep it lean.
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <archive.h>
#include <archive_entry.h>

#include <memory>

using namespace XboxInternals;

namespace
{
    constexpr qint64 kMaxTotalSize = 16LL * 1024 * 1024 * 1024; // 16 GiB

    using ArchivePtr = std::unique_ptr<archive, int (*)(archive *)>;

    QString EntryPath(archive_entry *entry)
    {
        if (const char *utf8 = archive_entry_pathname_utf8(entry))
            return QString::fromUtf8(utf8);
        if (const char *local = archive_entry_pathname(entry))
            return QString::fromLocal8Bit(local);
        return QString();
    }

    bool IsRegularFile(archive_entry *entry)
    {
        return archive_entry_filetype(entry) == AE_IFREG && archive_entry_hardlink(entry) == nullptr;
    }

    QString ArchiveError(archive *a, const QString &fallback)
    {
        const char *message = archive_error_string(a);
        return message != nullptr ? QString::fromLocal8Bit(message) : fallback;
    }

    QString FormatSize(qint64 size)
    {
        if (size > 1024 * 1024)
            return QString::number(static_cast<double>(size) / 1024.0 / 1024.0, 'f', 2) + " MB";
        if (size > 1024)
            return QString::number(static_cast<double>(size) / 1024.0, 'f', 2) + " KB";
        return QString::number(size) + " bytes";
    }

    // Streams the current entry's data into out. budget is the number of bytes
    // still allowed to be written across the whole extraction; it counts what
    // is actually decompressed, not the size the archive claims.
    bool WriteEntryData(archive *a, QFile &out, qint64 &budget, QString &error)
    {
        for (;;)
        {
            const void *block = nullptr;
            size_t size = 0;
            la_int64_t offset = 0;
            const int r = archive_read_data_block(a, &block, &size, &offset);
            if (r == ARCHIVE_EOF)
                return true;
            if (r < ARCHIVE_WARN)
            {
                error = ArchiveError(a, "Could not decompress the entry.");
                return false;
            }

            budget -= static_cast<qint64>(size);
            if (budget < 0)
            {
                error = "Archive would expand to more than 16 GiB; extraction aborted.";
                return false;
            }

            // Sparse entries (tar) report holes through the offset.
            if (offset != out.pos() && !out.seek(offset))
            {
                error = "Could not write:\n" + out.fileName();
                return false;
            }
            if (out.write(static_cast<const char *>(block), static_cast<qint64>(size)) != static_cast<qint64>(size))
            {
                error = "Could not write:\n" + out.fileName();
                return false;
            }
        }
    }
}

ArchiveViewer::ArchiveViewer(const QString &archivePath, const QString &fileName, QWidget *parent)
    : QDialog(parent), ui(new Ui::ArchiveViewer), archivePath(archivePath)
{
    ui->setupUi(this);
    setWindowTitle("Archive Viewer - " + fileName);

    // Set up table
    ui->tableWidget->setColumnCount(3);
    ui->tableWidget->setHorizontalHeaderLabels({"File Path", "Size", "Modified"});
    ui->tableWidget->horizontalHeader()->setStretchLastSection(false);
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->tableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableWidget->setSortingEnabled(true);

    // Connect buttons
    connect(ui->btnExtractSelected, &QPushButton::clicked, this, &ArchiveViewer::onExtractSelected);
    connect(ui->btnExtractAll, &QPushButton::clicked, this, &ArchiveViewer::onExtractAll);
    connect(ui->btnClose, &QPushButton::clicked, this, &QDialog::close);

    loadArchiveContents();
}

ArchiveViewer::~ArchiveViewer()
{
    delete ui;
}

bool ArchiveViewer::forEachEntry(const std::function<bool(archive *, archive_entry *)> &visit,
        QString &error) const
{
    ArchivePtr a(archive_read_new(), archive_read_free);
    if (!a)
    {
        error = "Out of memory.";
        return false;
    }

    archive_read_support_format_zip(a.get());
    archive_read_support_format_7zip(a.get());
    archive_read_support_format_rar(a.get());
    archive_read_support_format_rar5(a.get());
    archive_read_support_format_tar(a.get());
    archive_read_support_filter_gzip(a.get());
    archive_read_support_filter_bzip2(a.get());
    archive_read_support_filter_xz(a.get());

    constexpr size_t kBlockSize = 64 * 1024;
#ifdef _WIN32
    const std::wstring widePath = archivePath.toStdWString();
    int r = archive_read_open_filename_w(a.get(), widePath.c_str(), kBlockSize);
#else
    int r = archive_read_open_filename(a.get(), QFile::encodeName(archivePath).constData(), kBlockSize);
#endif
    if (r != ARCHIVE_OK)
    {
        error = ArchiveError(a.get(), "Unable to open the archive.");
        return false;
    }

    archive_entry *entry = nullptr;
    while ((r = archive_read_next_header(a.get(), &entry)) != ARCHIVE_EOF)
    {
        if (r < ARCHIVE_WARN)
        {
            error = ArchiveError(a.get(), "The archive is damaged or uses an unsupported format.");
            return false;
        }
        if (!visit(a.get(), entry))
            return true;
    }
    return true;
}

void ArchiveViewer::loadArchiveContents()
{
    // Disable sorting while populating
    ui->tableWidget->setSortingEnabled(false);
    ui->tableWidget->setRowCount(0);

    QString format;
    QString error;
    const bool ok = forEachEntry([&](archive *a, archive_entry *entry)
    {
        if (format.isEmpty())
            format = QString::fromLatin1(archive_format_name(a));

        // Skip directories and links
        if (!IsRegularFile(entry))
            return true;

        const int row = ui->tableWidget->rowCount();
        ui->tableWidget->insertRow(row);

        // File path
        ui->tableWidget->setItem(row, 0, new QTableWidgetItem(EntryPath(entry)));

        // Uncompressed size, if the format records it up front
        const bool sizeKnown = archive_entry_size_is_set(entry) != 0;
        const qint64 size = sizeKnown ? archive_entry_size(entry) : 0;
        NumericSizeItem *sizeItem = new NumericSizeItem(sizeKnown ? FormatSize(size) : QString("?"),
                static_cast<qulonglong>(size));
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        sizeItem->setData(Qt::UserRole, static_cast<qulonglong>(size)); // Store numeric value for sorting
        ui->tableWidget->setItem(row, 1, sizeItem);

        // Modification time
        QTableWidgetItem *timeItem = new QTableWidgetItem;
        if (archive_entry_mtime_is_set(entry))
        {
            const QDateTime modified = QDateTime::fromSecsSinceEpoch(archive_entry_mtime(entry));
            timeItem->setText(modified.toString("yyyy-MM-dd HH:mm"));
        }
        ui->tableWidget->setItem(row, 2, timeItem);

        return true;
    }, error);

    const int count = ui->tableWidget->rowCount();
    ui->labelInfo->setText(format.isEmpty() ? QString("Total files: %1").arg(count)
            : QString("Total files: %1 (%2)").arg(count).arg(format));

    // Re-enable sorting after populating
    ui->tableWidget->setSortingEnabled(true);

    if (!ok)
        QMessageBox::warning(this, "Error", "Unable to read the archive:\n" + error);
}

void ArchiveViewer::onExtractSelected()
{
    QList<QTableWidgetItem*> selected = ui->tableWidget->selectedItems();
    if (selected.isEmpty())
    {
        QMessageBox::information(this, "No Selection", "Please select files to extract.");
        return;
    }

    QString outputDir = QFileDialog::getExistingDirectory(this, "Select Output Directory");
    if (outputDir.isEmpty())
        return;

    // Get unique paths
    QSet<QString> wanted;
    for (auto *item : selected)
        wanted.insert(ui->tableWidget->item(item->row(), 0)->text());

    int extractedCount = 0;
    int encryptedCount = 0;
    qint64 budget = kMaxTotalSize;
    QString writeError;
    QString error;
    const bool ok = forEachEntry([&](archive *a, archive_entry *entry)
    {
        if (!IsRegularFile(entry))
            return true;
        const QString filePath = EntryPath(entry);
        if (!wanted.contains(filePath))
            return true;

        if (archive_entry_is_encrypted(entry))
        {
            encryptedCount++;
            return true;
        }

        // Selected files land directly in the output directory.
        const QString name = QFileInfo(filePath).fileName();
        if (name.isEmpty() || name == "." || name == "..")
            return true;

        QFile outFile(outputDir + "/" + name);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            writeError = "Could not write:\n" + outFile.fileName();
            return false;
        }
        if (!WriteEntryData(a, outFile, budget, writeError))
            return false;
        extractedCount++;
        return true;
    }, error);

    if (!ok || !writeError.isEmpty())
    {
        QMessageBox::warning(this, "Error", !writeError.isEmpty() ? writeError : error);
        return;
    }

    QString message = QString("Extracted %1 file(s) to:\n%2").arg(extractedCount).arg(outputDir);
    if (encryptedCount > 0)
        message += QString("\n\nSkipped %1 encrypted file(s).").arg(encryptedCount);
    QMessageBox::information(this, "Extraction Complete", message);
}

void ArchiveViewer::onExtractAll()
{
    QString outputDir = QFileDialog::getExistingDirectory(this, "Select Output Directory");
    if (outputDir.isEmpty())
        return;

    // Validate every entry path ourselves and never create links, so a crafted
    // entry cannot escape the target directory.
    qint64 budget = kMaxTotalSize;
    int encryptedCount = 0;
    QString writeError;
    QString error;
    const bool ok = forEachEntry([&](archive *a, archive_entry *entry)
    {
        const auto type = archive_entry_filetype(entry);
        if (type != AE_IFDIR && !IsRegularFile(entry))
            return true;

        const QString filePath = EntryPath(entry);
        std::string target;
        if (!Utils::SafeJoin(outputDir.toStdString(), filePath.toStdString(), target))
        {
            writeError = "Refusing to extract an unsafe path:\n" + filePath;
            return false;
        }

        const QString targetPath = QString::fromStdString(target);
        if (type == AE_IFDIR)
        {
            if (!QDir().mkpath(targetPath))
            {
                writeError = "Could not create:\n" + targetPath;
                return false;
            }
            return true;
        }

        if (archive_entry_is_encrypted(entry))
        {
            encryptedCount++;
            return true;
        }

        const QString parent = QFileInfo(targetPath).path();
        if (!parent.isEmpty() && !QDir().mkpath(parent))
        {
            writeError = "Could not create:\n" + parent;
            return false;
        }

        QFile outFile(targetPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            writeError = "Could not write:\n" + targetPath;
            return false;
        }
        return WriteEntryData(a, outFile, budget, writeError);
    }, error);

    if (!ok || !writeError.isEmpty())
    {
        QMessageBox::warning(this, "Error", !writeError.isEmpty() ? writeError : error);
        return;
    }

    QString message = QString("All files extracted to:\n%1").arg(outputDir);
    if (encryptedCount > 0)
        message += QString("\n\nSkipped %1 encrypted file(s).").arg(encryptedCount);
    QMessageBox::information(this, "Extraction Complete", message);
}
