#include "svodfileinfodialog.h"

#include <XboxInternals/Error.h>
#include "ui_svodfileinfodialog.h"

#include <QMessageBox>

SvodFileInfoDialog::SvodFileInfoDialog(SVOD *svod, GdfxFileEntry *entry, QString type,
        QWidget *parent) :
    QDialog(parent), ui(new Ui::SvodFileInfoDialog), entry(entry), svod(svod), type(type)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

    // load the information
    ui->lblLocation->setText(QString::fromStdString(entry->filePath));
    ui->txtName->setText(QString::fromStdString(entry->name));
    ui->lblSize->setText(QString::fromStdString(ByteSizeToString(entry->size)) + " (" + QString::number(
                entry->size) + ")");
    ui->lblSector->setText("0x" + QString::number(entry->sector, 16).toUpper());

    u32 sizeOnDisk = (entry->size + 0x7FF) & 0xFFFFF800;
    ui->lblSizeOnDisk->setText(QString::fromStdString(ByteSizeToString(sizeOnDisk)) + " (" +
            QString::number(sizeOnDisk) + " + bytes)");
    ui->lblTypeOfFile->setText(getFileType(QString::fromStdString(entry->name)));

    // load flags
    ui->chArchive->setChecked(entry->attributes & GdfxArchive);
    ui->chDevice->setChecked(entry->attributes & GdfxDevice);
    ui->chDirectory->setChecked(entry->attributes & GdfxDirectory);
    ui->chHidden->setChecked(entry->attributes & GdfxHidden);
    ui->chNormal->setChecked(entry->attributes & GdfxNormal);
    ui->chReadOnly->setChecked(entry->attributes & GdfxReadOnly);
    ui->chSystem->setChecked(entry->attributes & GdfxSystem);

    setWindowTitle(QString::fromStdString(entry->name) + " Properties");
}

SvodFileInfoDialog::~SvodFileInfoDialog()
{
    delete ui;
}

QString SvodFileInfoDialog::getFileType(QString fileName)
{
    QString extension = fileName.mid(fileName.lastIndexOf(".") + 1);
    if (extension == fileName && (type == ""))
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/DefaultFileIcon.png"));
        return "FILE";
    }

    if (type == "Image")
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/ImageFileIcon.png"));
        return "Image (." + extension + ")";
    }
    else if (type == "XEX")
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/XEXFileIcon.png"));
        return "Xenon Executable (." + extension + ")";
    }
    else if (type == "STFS")
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/PackageFileIcon.png"));
        return "STFS Package";
    }
    else if (type == "Xdbf")
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/XdbfFileIcon.png"));
        return "Xbox Database File";
    }
    else if (type == "STRB")
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/StrbFileIcon.png"));
        return "Structured Binary";
    }
    else
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/DefaultFileIcon.png"));
        return extension.toUpper() + " (." + extension + ")";
    }
}

void SvodFileInfoDialog::on_pushButton_clicked()
{
    close();
}

void SvodFileInfoDialog::on_pushButton_2_clicked()
{
    close();
}

void SvodFileInfoDialog::on_pushButton_3_clicked()
{
    entry->name = ui->txtName->text().toStdString();
    // bit 3 has no check box and is cleared, as before
    entry->attributes = static_cast<u8>(
            (ui->chReadOnly->isChecked() ? 0x01 : 0) |
            (ui->chHidden->isChecked() ? 0x02 : 0) |
            (ui->chSystem->isChecked() ? 0x04 : 0) |
            (ui->chDirectory->isChecked() ? 0x10 : 0) |
            (ui->chArchive->isChecked() ? 0x20 : 0) |
            (ui->chDevice->isChecked() ? 0x40 : 0) |
            (ui->chNormal->isChecked() ? 0x80 : 0));

    try
    {
        svod->WriteFileEntry(entry);
        svod->Rehash();
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::critical(this, "Error", "Failed to save the entry.\n\n" +
                QString::fromUtf8(error.what()));
        return;
    }

    close();
}


