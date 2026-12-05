#include "singleprogressdialog.h"
#include "ui_singleprogressdialog.h"

#include <QFileInfo>
#include <QEventLoop>

#include <algorithm>
#include <limits>
#include <exception>
#include <type_traits>

#include <XboxInternals/Error.h>
#include <XboxInternals/Fatx/XContentDevice.h>

using namespace XboxInternals;

namespace
{
    template <typename... Ts>
    struct Overloaded : Ts...
    {
        using Ts::operator()...;
    };
    template <typename... Ts>
    Overloaded(Ts...) -> Overloaded<Ts...>;

    void SvodRehashProgress(u32 cur, u32 total, void *arg)
    {
        UpdateProgress(arg, cur, total);
    }
}

SingleProgressDialog::SingleProgressDialog(SingleJob job, QWidget *parent) :
    QDialog(parent), ui(new Ui::SingleProgressDialog), job(std::move(job))
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

    std::visit(Overloaded{
        [this](const StfsReplaceJob &) {
            setWindowTitle("Replacing File");
            ui->lblIcon->setPixmap(QPixmap(":/Images/replace.png"));
        },
        [this](const SvodReplaceJob &) {
            setWindowTitle("Replacing File");
            ui->lblIcon->setPixmap(QPixmap(":/Images/replace.png"));
        },
        [this](const StfsInjectJob &) {
            setWindowTitle("Injecting File");
            ui->lblIcon->setPixmap(QPixmap(":/Images/add.png"));
        },
        [this](const FatxBackupJob &) {
            setWindowTitle("Creating Backup");
            ui->lblIcon->setPixmap(QPixmap(":/Images/save.png"));
        },
        [this](const FatxRestoreJob &) {
            setWindowTitle("Restoring from Backup");
            ui->lblIcon->setPixmap(QPixmap(":/Images/restore.png"));
        },
        [this](const DeviceCopyJob &copy) {
            setWindowTitle("Copying " + QFileInfo(copy.localFile).fileName());
            ui->lblIcon->setPixmap(QPixmap(":/Images/add.png"));
        },
    }, this->job);
}

void SingleProgressDialog::run()
{
    std::visit(Overloaded{
        [this](const StfsReplaceJob &replace) {
            replace.package->ReplaceFile(replace.localFile.toStdString(), replace.pathInPackage.toStdString(),
                    UpdateProgress, this);
        },
        [this](const StfsInjectJob &inject) {
            inject.package->InjectFile(inject.localFile.toStdString(), inject.pathInPackage.toStdString(),
                    UpdateProgress, this);
        },
        [this](const SvodReplaceJob &replace) {
            SvodIO io = replace.svod->GetSvodIO(replace.pathInSvod.toStdString());
            io.OverWriteFile(replace.localFile.toStdString(), UpdateProgress, this);

            // The new data invalidates the level-0, master and root hashes.
            replace.svod->Rehash(SvodRehashProgress, this);
        },
        [this](const FatxBackupJob &backup) {
            backup.drive->CreateBackup(backup.backupFile.toStdString(), UpdateProgress, this);
        },
        [this](const FatxRestoreJob &restore) {
            restore.drive->RestoreFromBackup(restore.backupFile.toStdString(), UpdateProgress, this);
        },
        [this](const DeviceCopyJob &copy) {
            copy.device->CopyFileToDevice(copy.localFile.toStdString(), UpdateProgress, this);
        },
    }, job);
}

void SingleProgressDialog::start()
{
    try
    {
        run();
    }
    catch (const std::exception &error)
    {
        QMessageBox::critical(this, "Error",
                "An error occurred during the operation.\n\n" + QString::fromUtf8(error.what()));
        close();
    }
    catch (...)
    {
        QMessageBox::critical(this, "Error",
                "An unexpected error occurred during the operation.");
        close();
    }
}

SingleProgressDialog::~SingleProgressDialog()
{
    delete ui;
}

void UpdateProgress(void *arg, u32 cur, u32 total)
{
    // every job above passes the dialog as the argument
    SingleProgressDialog *dialog = static_cast<SingleProgressDialog*>(arg);

    // a progress bar counts in int; larger totals are scaled down
    u64 value = cur;
    u64 maximum = total;
    while (maximum > static_cast<u64>(std::numeric_limits<int>::max()))
    {
        maximum >>= 1;
        value >>= 1;
    }
    dialog->ui->progressBar->setMaximum(static_cast<int>(maximum));     // fits int
    dialog->ui->progressBar->setValue(static_cast<int>(std::min(value, maximum)));

    if (cur == total)
        dialog->close();

    // Keep the dialog painting without letting a click re-enter the write that
    // is currently using the package/device.
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}
