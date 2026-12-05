#include "svodfileinfodialog.h"

#include <XboxInternals/Error.h>
#include "ui_svodfileinfodialog.h"

#include <QMessageBox>

using namespace XboxInternals;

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
    ui->chArchive->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::Archive));
    ui->chDevice->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::Device));
    ui->chDirectory->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::Directory));
    ui->chHidden->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::Hidden));
    ui->chNormal->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::Normal));
    ui->chReadOnly->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::ReadOnly));
    ui->chSystem->setChecked(XboxInternals::HasFlag(entry->attributes, GdfxDirentAttributes::System));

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
    using Attribute = GdfxDirentAttributes;
    const auto attribute = [](bool on, Attribute flag) { return on ? flag : Attribute{}; };
    entry->attributes = attribute(ui->chReadOnly->isChecked(), Attribute::ReadOnly) |
            attribute(ui->chHidden->isChecked(), Attribute::Hidden) |
            attribute(ui->chSystem->isChecked(), Attribute::System) |
            attribute(ui->chDirectory->isChecked(), Attribute::Directory) |
            attribute(ui->chArchive->isChecked(), Attribute::Archive) |
            attribute(ui->chDevice->isChecked(), Attribute::Device) |
            attribute(ui->chNormal->isChecked(), Attribute::Normal);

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


