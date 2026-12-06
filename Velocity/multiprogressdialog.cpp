#include "multiprogressdialog.h"
#include "ui_multiprogressdialog.h"
#include "fatxchainrepair.h"
#include <QCloseEvent>
#include <QTimer>
#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>
#include <QProgressBar>
#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>
#include <algorithm>
#include <limits>
#include <exception>
#include <type_traits>
#include <utility>

using namespace XboxInternals;

namespace
{
    // Thrown from the progress callback so a long copy stops at the next
    // progress tick instead of running to completion after a cancel request.
    struct ExtractionCancelled : std::exception
    {
        const char *what() const noexcept override { return "Extraction cancelled."; }
    };

    std::string SafeExtractTarget(const QString &outDir, const QString &relative, const char *what)
    {
        std::string target;
        if (!Utils::SafeJoin(outDir.toStdString(), relative.toStdString(), target))
            throw XboxInternals::Error(std::string(what) + ": Unsafe extraction path.\n");

        const QString parent = QFileInfo(QString::fromStdString(target)).path();
        if (!parent.isEmpty())
            QDir().mkpath(parent);
        return target;
    }

    QString FatxRelativePath(const QString &rootPath, const std::string &path,
            const std::string &name)
    {
        QString relative = QString::fromStdString(path);
        if (!rootPath.isEmpty() && relative.startsWith(rootPath))
            relative = relative.mid(rootPath.size());
        relative.replace('\\', '/');
        while (relative.startsWith('/'))
            relative.remove(0, 1);
        if (!relative.isEmpty() && !relative.endsWith('/'))
            relative += '/';
        relative += QString::fromStdString(name);
        return relative;
    }

    // A progress bar counts in int; larger totals are scaled down. The maximum
    // goes first, since setValue ignores a value above the current maximum.
    void SetProgress(QProgressBar *bar, u64 value, u64 total)
    {
        while (total > static_cast<u64>(std::numeric_limits<int>::max()))
        {
            total >>= 1;
            value >>= 1;
        }
        bar->setMaximum(static_cast<int>(total));                       // fits int
        bar->setValue(static_cast<int>(std::min(value, total)));
    }

    QString CancelledMessage()
    {
        return QStringLiteral("Extraction cancelled by user");
    }

    // Runs one file's transfer and turns its error into the message shown to
    // the user; an empty result means success. A cancel unwinds to run().
    template <typename Fn>
    QString TransferFile(const char *verb, const std::string &name, Fn &&transfer)
    {
        const QString fileName = QString::fromStdString(name);
        try
        {
            transfer();
            return QString();
        }
        catch (const ExtractionCancelled &)
        {
            throw;
        }
        catch (const std::exception &e)
        {
            return QString("Error %1 '%2': %3").arg(verb, fileName, QString::fromUtf8(e.what()));
        }
        catch (...)
        {
            return QString("Unknown error %1 '%2'").arg(verb, fileName);
        }
    }
}

// ExtractionWorker implementation
ExtractionWorker::ExtractionWorker(MultiProgressDialog *dialog)
    : QThread(dialog), dialog_(dialog)
{
}

void ExtractionWorker::run()
{
    // This runs on the worker thread, not the main GUI thread
    try
    {
        const qsizetype count = dialog_->fileCount();
        for (qsizetype i = 0; i < count; i++)
        {
            if (isInterruptionRequested())
            {
                emit extractionComplete(false, CancelledMessage());
                return;
            }

            dialog_->fileIndex = i;

            const auto index = static_cast<size_t>(i);     // 0 <= i < count
            QString error;
            if (auto *stfs = std::get_if<StfsExtractJob>(&dialog_->job))
                error = extractStfsFile(*stfs, stfs->files.at(index));
            else if (auto *svod = std::get_if<SvodExtractJob>(&dialog_->job))
                error = extractSvodFile(*svod, svod->files.at(index));
            else if (auto *fatx = std::get_if<FatxExtractJob>(&dialog_->job))
                error = copyFatxFile(*fatx, i);

            if (!error.isEmpty())
            {
                emit extractionComplete(false, error);
                return;
            }
        }

        emit extractionComplete(true, "");
    }
    catch (const ExtractionCancelled&)
    {
        emit extractionComplete(false, CancelledMessage());
    }
    catch (const std::exception& e)
    {
        emit extractionComplete(false, QString("Extraction failed: %1").arg(e.what()));
    }
    catch (...)
    {
        emit extractionComplete(false, "Unknown extraction error occurred");
    }
}

QString ExtractionWorker::extractStfsFile(StfsExtractJob &job, StfsExtractEntry &entry)
{
    emit windowTitleUpdate("Extracting " + QString::fromStdString(entry.entry.name));

    return TransferFile("extracting", entry.entry.name, [&]() {
        std::string target;
        if (job.files.size() != 1)
        {
            target = SafeExtractTarget(dialog_->outDir,
                    entry.path + QString::fromStdString(entry.entry.name), "STFS");
        }
        else if (QFileInfo(dialog_->outDir).isDir())
        {
            // The file dialog can return an existing directory
            // for a single-file extraction; write the file
            // inside it instead of failing with "is a directory".
            target = SafeExtractTarget(dialog_->outDir,
                    QString::fromStdString(entry.entry.name), "STFS");
        }
        else
        {
            // The user chose the full file path in the dialog.
            target = dialog_->outDir.toStdString();
        }

        job.package->ExtractFile(&entry.entry, target, updateProgress, dialog_);
    });
}

QString ExtractionWorker::extractSvodFile(SvodExtractJob &job, GdfxFileEntry &entry)
{
    emit windowTitleUpdate("Extracting " + QString::fromStdString(entry.name));

    return TransferFile("extracting", entry.name, [&]() {
        SvodIO io = job.svod->GetSvodIO(entry);

        const std::string target = SafeExtractTarget(dialog_->outDir,
            QString::fromStdString(entry.name), "SVOD");
        io.SaveFile(target, updateProgress, dialog_);
        io.Close();
    });
}

QString ExtractionWorker::copyFatxFile(FatxExtractJob &job, qsizetype index)
{
    emit groupBoxTitleUpdate("Overall Progress - " + QString::number(index + 1) + " of " +
                             QString::number(job.files.size()));

    FatxFileEntry *entry = &job.files.at(static_cast<size_t>(index));     // 0 <= index < size
    if (XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
        return QString();

    emit windowTitleUpdate("Copying " + QString::fromStdString(entry->name));

    const QString error = TransferFile("copying", entry->name, [&]() {
        FatxIO io = job.drive->GetFatxIO(entry);

        std::string target;
        if (index < job.relativePaths.size())
        {
            // The caller already chose the local layout.
            QString relative = job.relativePaths.at(index);
            relative.replace('\\', '/');
            target = SafeExtractTarget(dialog_->outDir, relative, "FATX");
        }
        else
        {
            target = SafeExtractTarget(dialog_->outDir,
                    FatxRelativePath(job.rootPath, entry->path, entry->name),
                    "FATX");
        }

        io.SaveFile(target, updateProgress, dialog_);
    });

    return error;
}

MultiProgressDialog::MultiProgressDialog(ProgressJob job, QString outDir, QWidget *parent) :
    QDialog(parent), ui(new Ui::MultiProgressDialog), job(std::move(job)), outDir(outDir),
    fileIndex(0), overallProgress(0), overallProgressTotal(0), prevProgress(0), worker_(nullptr)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

    if (std::holds_alternative<FatxInjectJob>(this->job))
        ui->lblIcon->setPixmap(QPixmap(":/Images/inject.png"));
    else
        ui->lblIcon->setPixmap(QPixmap(":/Images/extract.png"));
}

qsizetype MultiProgressDialog::fileCount() const
{
    return std::visit([](const auto &current) -> qsizetype {
        if constexpr (std::is_same_v<std::decay_t<decltype(current)>, FatxInjectJob>)
            return current.localFiles.size();
        else
            return static_cast<qsizetype>(current.files.size());     // a vector's size fits qsizetype
    }, job);
}

bool MultiProgressDialog::isFatx() const
{
    return std::holds_alternative<FatxExtractJob>(job) || std::holds_alternative<FatxInjectJob>(job);
}

MultiProgressDialog::~MultiProgressDialog()
{
    // Never delete a QThread that is still running. cancelAndWait() asks the
    // worker to stop at its next progress tick; without that request a single
    // large file could keep it busy past any fixed timeout.
    cancelAndWait();
    delete worker_;
    worker_ = nullptr;
    delete ui;
}

void MultiProgressDialog::cancelAndWait()
{
    if (worker_ == nullptr || !worker_->isRunning())
        return;

    worker_->requestInterruption();
    worker_->wait();
}

void MultiProgressDialog::closeEvent(QCloseEvent *event)
{
    if (!workerFinished_ && worker_ != nullptr && worker_->isRunning())
    {
        // The caller's device must outlive the worker; finish first, then let
        // the finished() handler close and delete this dialog.
        worker_->requestInterruption();
        event->ignore();
        return;
    }

    QDialog::closeEvent(event);
}

void cancelProgressDialogs(QWidget *owner)
{
    const QList<MultiProgressDialog *> dialogs = owner->findChildren<MultiProgressDialog *>();
    for (MultiProgressDialog *dialog : dialogs)
        dialog->cancelAndWait();
}

void MultiProgressDialog::start()
{
    // calculate the total overall progress
    if (const auto *stfs = std::get_if<StfsExtractJob>(&job))
    {
        for (const StfsExtractEntry &entry : stfs->files)
            overallProgressTotal += entry.entry.blocksForFile == 0 ? 1 : entry.entry.blocksForFile;
    }
    else if (const auto *svod = std::get_if<SvodExtractJob>(&job))
    {
        for (const GdfxFileEntry &entry : svod->files)
            overallProgressTotal += (entry.size + 0xFFFF) / 0x10000;
    }
    else
    {
        overallProgressTotal = 0;
        ui->progressBar_2->setTextVisible(false);
    }

    SetProgress(ui->progressBar_2, 0, overallProgressTotal);

    // Extraction runs on a worker thread; injecting can ask before replacing a
    // file, so it runs on the GUI thread.
    if (!std::holds_alternative<FatxInjectJob>(job))
    {
        worker_ = new ExtractionWorker(this);
        
        // Connect signals from worker to UI update slots
        connect(worker_, &ExtractionWorker::progressUpdate, this, &MultiProgressDialog::onProgressUpdate);
        connect(worker_, &ExtractionWorker::fileComplete, this, &MultiProgressDialog::onFileComplete);
        connect(worker_, &ExtractionWorker::extractionComplete, this, &MultiProgressDialog::onExtractionComplete);
        connect(worker_, &ExtractionWorker::windowTitleUpdate, this, &MultiProgressDialog::onWindowTitleUpdate);
        connect(worker_, &ExtractionWorker::groupBoxTitleUpdate, this, &MultiProgressDialog::onGroupBoxTitleUpdate);

        // extractionComplete() is emitted from inside run(), so the thread may
        // still be alive when it arrives. finished() is the only safe point to
        // close and free the dialog, and it also covers cancel-on-close.
        connect(worker_, &QThread::finished, this, [this]() {
            workerFinished_ = true;
            close();
            deleteLater();
        });

        worker_->start();
    }
    else
    {
        injectFatxFiles();
    }
}

void MultiProgressDialog::onProgressUpdate(qsizetype index, u32 curProgress, u32 total)
{
    QMutexLocker locker(&progressMutex_);

    SetProgress(ui->progressBar, curProgress, total);

    if (!isFatx())
    {
        // prevProgress belongs to the GUI thread. The worker used to reset it
        // when it started a file, while updates for the previous file were
        // still queued here; those then counted twice. The updates arrive in
        // order, so a new index is where the next file starts.
        if (index != progressFileIndex_)
        {
            progressFileIndex_ = index;
            prevProgress = 0;
        }
        if (curProgress < prevProgress)
            prevProgress = curProgress;
        overallProgress += (curProgress - prevProgress);
        SetProgress(ui->progressBar_2, overallProgress, overallProgressTotal);
        prevProgress = curProgress;
    }
}

void MultiProgressDialog::onFileComplete(qsizetype)
{
    // File completed, progress update already handled
}

void MultiProgressDialog::onExtractionComplete(bool success, QString errorMessage)
{
    if (!success && errorMessage == CancelledMessage())
        return;  // finished() closes the dialog; a cancel is not an error

    if (success)
    {
        close();
    }
    else
    {
        QMessageBox::critical(this, "Extraction Error", 
            "An error occurred while extracting files.\n\n" + errorMessage);
        close();
    }
}

void MultiProgressDialog::onWindowTitleUpdate(QString title)
{
    setWindowTitle(title);
}

void MultiProgressDialog::onGroupBoxTitleUpdate(QString title)
{
    ui->groupBox_2->setTitle(title);
}

void MultiProgressDialog::injectFatxFiles()
{
    const FatxInjectJob &inject = std::get<FatxInjectJob>(job);
    FatxDrive *drive = inject.drive;
    const QString rootPath = QString(inject.rootPath).replace("/", "\\");

    try
    {
        for (qsizetype i = 0; i < inject.localFiles.size(); i++)
        {
            // update groupbox text
            ui->groupBox_2->setTitle("Overall Progress - " + QString::number(i + 1) + " of " + QString::number(
                        inject.localFiles.size()));

            const QString cleanName = inject.localFiles.at(i);
            QFileInfo fileInfo(cleanName);

            setWindowTitle("Copying " + fileInfo.fileName());

            // set up the parent entry
            FatxFileEntry *pEntry = inject.parentEntry;
            if (!rootPath.isEmpty())
            {
                // the file's folder below rootPath, with FATX separators
                const QString relative = QString(cleanName).replace("/", "\\").replace(rootPath, "");
                const QString fatxPath = QString::fromStdString(inject.parentEntry->path + inject.parentEntry->name) +
                        relative.mid(0, relative.lastIndexOf("\\"));
                pEntry = drive->CreatePath(fatxPath.toStdString());
            }

            // check if the file already exists
            if (drive->FileExists(pEntry, fileInfo.fileName().toStdString()))
            {
                const QMessageBox::StandardButton button = QMessageBox::question(this, "File Already Exists", "The file " + fileInfo.fileName() +
                        " already exists in this directory. Would you like to replace the current one?",
                        QMessageBox::Yes | QMessageBox::No);

                if (button == QMessageBox::Yes)
                {
                    FatxFileEntry *existing = drive->GetFileEntry(pEntry->path + pEntry->name + "\\" +
                            fileInfo.fileName().toStdString());
                    try
                    {
                        FatxIO file = drive->GetFatxIO(existing);
                        file.ReplaceFile(cleanName.toStdString(), updateProgress, this);
                    }
                    catch (const FatxDamagedChainError &)
                    {
                        // repaired only if the user agrees; otherwise this file is skipped
                        if (ConfirmFatxChainRepair(this, *drive, *existing))
                        {
                            FatxIO file = drive->GetFatxIO(existing);
                            file.ReplaceFile(cleanName.toStdString(), updateProgress, this);
                        }
                    }
                }
            }
            else
            {
                drive->InjectFile(pEntry, fileInfo.fileName().toStdString(), cleanName.toStdString(),
                        updateProgress, this);
            }


            // reset the progress
            prevProgress = 0;
        }
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::critical(this, "",
                "An error occurred while copying files to the drive.\n\n" + QString::fromUtf8(error.what()));
    }
    catch (const std::exception &error)
    {
        QMessageBox::critical(this, "",
                "An error occurred while copying files to the drive.\n\n" +
                QString::fromUtf8(error.what()));
    }
    catch (...)
    {
        QMessageBox::critical(this, "",
                "An unexpected error occurred while copying files to the drive.");
    }

    closeLater();
}

void MultiProgressDialog::closeLater()
{
    // Close and free the dialog after returning to the event loop; deleting it
    // inline would invalidate the caller's frame.
    QTimer::singleShot(0, this, [this]() {
        close();
        deleteLater();
    });
}

void updateProgress(void *form, u32 curProgress, u32 total)
{
    // get the dialog back
    // the extraction and injection calls above pass the dialog as their argument
    MultiProgressDialog *dialog = static_cast<MultiProgressDialog*>(form);

    // If worker thread exists, emit signals for thread-safe UI updates
    if (dialog->worker_ && QThread::currentThread() == dialog->worker_)
    {
        // A cancel request must not wait for the current file to finish; unwind
        // the extraction and let ExtractionWorker::run() report the cancel.
        if (dialog->worker_->isInterruptionRequested())
            throw ExtractionCancelled();

        // We're on the worker thread - use signals
        emit dialog->worker_->progressUpdate(dialog->fileIndex, curProgress, total);
        
        if (curProgress == total && !dialog->isFatx())
        {
            emit dialog->worker_->fileComplete(dialog->fileIndex);
        }
    }
    else
    {
        // We're on the main thread: injectFatxFiles() copies one file after
        // the other and only shows the current file's progress.
        SetProgress(dialog->ui->progressBar, curProgress, total);

        // Process events for non-threaded operations
        if (curProgress == total)
        {
            QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    }
}


