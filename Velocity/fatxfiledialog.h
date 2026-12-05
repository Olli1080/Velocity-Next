#pragma once

//qt
#include <QDialog>
#include <QDateTime>

#include <XboxInternals/Fatx/FatxConstants.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

namespace Ui
{
class FatxFileDialog;
}

class FatxFileDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FatxFileDialog(XboxInternals::FatxDrive *drive, XboxInternals::FatxFileEntry *entry, u32 clusterSize, QString type,
            QWidget *parent);
    ~FatxFileDialog();

private slots:
    void on_btnOK_clicked();
    void on_btnCancel_clicked();

private:
    Ui::FatxFileDialog *ui;
    XboxInternals::FatxFileEntry *entry;
    QString type;
    XboxInternals::FatxDrive *drive;

    QString msTimeToString(u32 time);
    QString getFileType(QString fileName);
    void WriteEntryBack();
    u64 calculateDirectorySize(XboxInternals::FatxFileEntry *directory, u32 clusterSize);
};
