#include "fatxfiledialog.h"
#include "ui_fatxfiledialog.h"

using namespace XboxInternals;

FatxFileDialog::FatxFileDialog(FatxDrive *drive, FatxFileEntry *entry, u32 clusterSize,
        QString type, QWidget *parent) :
    QDialog(parent), ui(new Ui::FatxFileDialog), entry(entry), type(type), drive(drive)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    ui->txtName->setText(QString::fromStdString(entry->name));
    ui->lblCluster->setText("0x" + QString::number(entry->startingCluster, 16).toUpper());
    ui->lblCreated->setText(msTimeToString(entry->creationDate));
    ui->lblModified->setText(msTimeToString(entry->lastWriteDate));
    ui->lblAccessed->setText(msTimeToString(entry->lastAccessDate));
    ui->lblTypeOfFile->setText(getFileType(QString::fromStdString(entry->name)));
    ui->lblLocation->setText(QString::fromStdString(entry->path));

    if (!XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
    {
        ui->lblSize->setText(QString::fromStdString(ByteSizeToString(entry->fileSize)));

        u64 sizeOnDisk = (entry->fileSize + (clusterSize - 1)) & ~(clusterSize - 1);
        ui->lblSizeOnDisk->setText(QString::fromStdString(ByteSizeToString(sizeOnDisk)));
    }
    else
    {
        // Calculate the size of the directory and all its contents
        u64 totalSize = calculateDirectorySize(entry, clusterSize);
        ui->lblSize->setText(QString::fromStdString(ByteSizeToString(totalSize)));
        
        u64 sizeOnDisk = (totalSize + (clusterSize - 1)) & ~static_cast<u64>(clusterSize - 1);
        ui->lblSizeOnDisk->setText(QString::fromStdString(ByteSizeToString(sizeOnDisk)));
    }

    ui->chArchive->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Archive));
    ui->chDevice->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Device));
    ui->chDirectory->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory));
    ui->chHidden->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Hidden));
    ui->chNormal->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Normal));
    ui->chReadOnly->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::ReadOnly));
    ui->chSystem->setChecked(XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::System));

    setWindowTitle(QString::fromStdString(entry->name) + " Properties");
}

FatxFileDialog::~FatxFileDialog()
{
    delete ui;
}

QString FatxFileDialog::msTimeToString([[maybe_unused]] u32 time)
{
    MSTime msTime = DWORDToMSTime(entry->creationDate);

    QDateTime dateTime;
    dateTime.setDate(QDate(msTime.year, msTime.month, msTime.monthDay));
    dateTime.setTime(QTime(msTime.hours, msTime.minutes, msTime.seconds));

    return dateTime.toString();
}

QString FatxFileDialog::getFileType(QString fileName)
{
    QString extension = fileName.mid(fileName.lastIndexOf(".") + 1);
    if (XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/FolderFileIcon.png"));
        return "Directory";
    }
    else if (extension == fileName && (type == ""))
    {
        ui->imgIcon->setPixmap(QPixmap(":/Images/DefaultFileIcon.png"));
        return "FILE";
    }
    else if (type == "Image")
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

void FatxFileDialog::WriteEntryBack()
{
    entry->name = ui->txtName->text().toStdString();
    entry->fileAttributes = FatxDirentAttributes{};

    if (ui->chArchive->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::Archive;
    if (ui->chDevice->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::Device;
    if (ui->chDirectory->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::Directory;
    if (ui->chHidden->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::Hidden;
    if (ui->chNormal->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::Normal;
    if (ui->chReadOnly->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::ReadOnly;
    if (ui->chSystem->checkState() == Qt::Checked)
        entry->fileAttributes |= FatxDirentAttributes::System;

    FatxIO io = drive->GetFatxIO(entry);

    io.entry = entry;
    io.WriteEntryToDisk();

    io.Close();
}

void FatxFileDialog::on_btnOK_clicked()
{
    WriteEntryBack();
    close();
}

void FatxFileDialog::on_btnCancel_clicked()
{
    close();
}

u64 FatxFileDialog::calculateDirectorySize(FatxFileEntry *directory, u32 clusterSize)
{
    u64 totalSize = 0;
    
    // Ensure the directory's child entries are loaded
    if (directory->cachedFiles.empty())
    {
        drive->GetChildFileEntries(directory);
    }
    
    // Iterate through all children
    for (size_t i = 0; i < directory->cachedFiles.size(); i++)
    {
        FatxFileEntry *child = &directory->cachedFiles[i];
        
        if (XboxInternals::HasFlag(child->fileAttributes, FatxDirentAttributes::Directory))
        {
            // Recursively calculate subdirectory size
            totalSize += calculateDirectorySize(child, clusterSize);
        }
        else
        {
            // Add file size (actual size, not size on disk)
            totalSize += child->fileSize;
        }
    }
    
    return totalSize;
}


