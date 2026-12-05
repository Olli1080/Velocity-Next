#ifndef SINGLEPROGRESSDIALOG_H
#define SINGLEPROGRESSDIALOG_H

// qt
#include <QDialog>
#include "qthelpers.h"
#include "multiprogressdialog.h"

// xbox360
#include <XboxInternals/Stfs/StfsPackage.h>

#include <variant>

class XContentDevice;

void UpdateProgress(void *arg, u32 cur, u32 total);

namespace Ui
{
class SingleProgressDialog;
}

// What a SingleProgressDialog does. The package, SVOD or drive has to outlive
// the dialog; start() runs on the calling thread.
struct StfsReplaceJob
{
    StfsPackage *package;
    QString pathInPackage;
    QString localFile;
};

struct StfsInjectJob
{
    StfsPackage *package;
    QString pathInPackage;
    QString localFile;
};

struct SvodReplaceJob
{
    SVOD *svod;
    QString pathInSvod;
    QString localFile;
};

struct FatxBackupJob
{
    FatxDrive *drive;
    QString backupFile;
};

struct FatxRestoreJob
{
    FatxDrive *drive;
    QString backupFile;
};

// Copies a validated content package to its console path. The destination is
// derived from the package header, not from the caller.
struct DeviceCopyJob
{
    XContentDevice *device;
    QString localFile;
};

using SingleJob = std::variant<StfsReplaceJob, StfsInjectJob, SvodReplaceJob, FatxBackupJob,
        FatxRestoreJob, DeviceCopyJob>;

class SingleProgressDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SingleProgressDialog(SingleJob job, QWidget *parent = nullptr);

    void start();
    ~SingleProgressDialog();

private:
    Ui::SingleProgressDialog *ui;
    SingleJob job;

    void run();

    friend void UpdateProgress(void *arg, u32 cur, u32 total);
};

#endif // SINGLEPROGRESSDIALOG_H
