#pragma once

// qt
#include <QDialog>
#include <QMessageBox>
#include <QDir>
#include <QThread>
#include <QMutex>
#include "qthelpers.h"

// xbox
#include <XboxInternals/Stfs/XContentHeader.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/IO/SvodIO.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Fatx/FatxConstants.h>
#include <XboxInternals/Fatx/FatxDrive.h>

#include <variant>
#include <vector>

struct StfsExtractEntry
{
    XboxInternals::StfsFileEntry entry;
    // the folder below the output directory, with a trailing separator
    QString path;
};

// What a MultiProgressDialog works on. A job holds its own copies of the
// entries, because extraction runs on a worker thread and may outlive the
// caller's lists; the package, SVOD or drive has to outlive the dialog (see
// cancelProgressDialogs).
struct StfsExtractJob
{
    XboxInternals::StfsPackage *package;
    std::vector<StfsExtractEntry> files;
};

struct SvodExtractJob
{
    XboxInternals::SVOD *svod;
    std::vector<XboxInternals::GdfxFileEntry> files;
};

struct FatxExtractJob
{
    XboxInternals::FatxDrive *drive;
    std::vector<XboxInternals::FatxFileEntry> files;
    // File i goes to relativePaths[i] below the output directory when that is
    // given, otherwise to its FATX path below rootPath.
    QString rootPath;
    QStringList relativePaths;
};

struct FatxInjectJob
{
    XboxInternals::FatxDrive *drive;
    QStringList localFiles;
    XboxInternals::FatxFileEntry *parentEntry;
    // A local file below rootPath keeps its folders below parentEntry; with an
    // empty rootPath every file goes straight into parentEntry.
    QString rootPath;
};

using ProgressJob = std::variant<StfsExtractJob, SvodExtractJob, FatxExtractJob, FatxInjectJob>;

namespace Ui
{
class MultiProgressDialog;
}

class QCloseEvent;

void updateProgress(void *form, u32 curProgress, u32 total);

// Stops and joins every extraction started from `owner`'s child progress
// dialogs. An owner must call this before it releases the device it handed to
// the dialog: ~MultiProgressDialog runs after the owner's members are gone.
void cancelProgressDialogs(QWidget *owner);

// Forward declaration
class MultiProgressDialog;

// Worker thread for extraction operations
class ExtractionWorker : public QThread
{
    Q_OBJECT

public:
    ExtractionWorker(MultiProgressDialog *dialog);
    void run() override;

signals:
    void progressUpdate(qsizetype fileIndex, u32 curProgress, u32 total);
    void fileComplete(qsizetype fileIndex);
    void extractionComplete(bool success, QString errorMessage);
    void windowTitleUpdate(QString title);
    void groupBoxTitleUpdate(QString title);

private:
    // Each returns the message to show the user, or an empty string on success.
    QString extractStfsFile(StfsExtractJob &job, StfsExtractEntry &entry);
    QString extractSvodFile(SvodExtractJob &job, XboxInternals::GdfxFileEntry &entry);
    QString copyFatxFile(FatxExtractJob &job, qsizetype index);

    MultiProgressDialog *dialog_;
};

class MultiProgressDialog : public QDialog
{
    Q_OBJECT

public:
    // outDir is where extracted files go; an inject job ignores it.
    MultiProgressDialog(ProgressJob job, QString outDir, QWidget *parent = nullptr);
    ~MultiProgressDialog();

    void start();

    // Requests cancellation of the running worker and waits for it to leave
    // run(). Safe to call more than once.
    void cancelAndWait();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onProgressUpdate(qsizetype fileIndex, u32 curProgress, u32 total);
    void onFileComplete(qsizetype fileIndex);
    void onExtractionComplete(bool success, QString errorMessage);
    void onWindowTitleUpdate(QString title);
    void onGroupBoxTitleUpdate(QString title);

private:
    Ui::MultiProgressDialog *ui;
    ProgressJob job;
    QString outDir;
    qsizetype fileIndex;
    u32 overallProgress;
    u32 overallProgressTotal;
    u32 prevProgress;
    // The file the last progress update was for (GUI thread only).
    qsizetype progressFileIndex_ = -1;
    QMutex progressMutex_;  // Protect progress updates from multiple threads
    ExtractionWorker *worker_;
    // QThread::finished() is emitted before the thread clears its running flag,
    // so closeEvent cannot rely on isRunning() alone for the final close.
    bool workerFinished_ = false;

    // Copies the local files of the inject job to the drive, then closes.
    void injectFatxFiles();
    void closeLater();

    qsizetype fileCount() const;
    // FATX jobs show only the current file's progress, not an overall one.
    bool isFatx() const;

    friend void updateProgress(void *form, u32 curProgress, u32 total);
    friend class ExtractionWorker;
};
