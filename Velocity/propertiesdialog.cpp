#include "propertiesdialog.h"
#include "ui_propertiesdialog.h"

using namespace XboxInternals;

PropertiesDialog::PropertiesDialog(StfsFileEntry *entry, QString location, bool *changed,
        QIcon icon, bool hasChildren, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::PropertiesDialog),
    changed(changed),
    entry(entry)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);
    setWindowTitle(QString::fromStdString(entry->name) + " Properties");

    bool folder = XboxInternals::HasFlag(entry->flags, FileEntryFlags::Folder);
    location = location.insert(0, '\\');
    if (folder)
        location = location.mid(0, location.lastIndexOf('\\'));

    if (location.isEmpty())
        location = "\\";

    ui->lblIcon->setPixmap(icon.pixmap(24, 24));

    // if it's a file, remove the filename
    if (!folder)
    {
        const qsizetype index = location.lastIndexOf('\\');
        if (index != -1)
            location = location.mid(0, index);
        else
            location = "";
    }

    ui->leName->setText(QString::fromStdString(entry->name));

    // get the extension
    size_t index = entry->name.rfind('.');
    QString exten;
    if (XboxInternals::HasFlag(entry->flags, FileEntryFlags::Folder))
        exten = "File folder";
    else if (index != std::string::npos)
        exten = QString::fromStdString(entry->name.substr(index)).toLower();
    else
        exten = "File";

    // get the friendly name of the extension (if any)
    QString final;
    if (exten != "File" && exten != "File folder")
    {
        QString friendlyName;
        if (exten == ".gpd")
            friendlyName = "Game Progress Data";
        else if (exten == ".png" || exten == ".jpg" || exten == ".jpeg")
            friendlyName = "Image";
        else if (exten == ".fit")
            friendlyName = "Fitness File";
        else
            friendlyName = exten.mid(1).toUpper() + " File";
        final = friendlyName + " (" + exten + ")";
    }
    else
        final = exten;

    ui->lblTypeOfFile->setText(final);
    ui->lblLocation->setText(location);
    ui->lblSize->setText(QString::fromStdString(ByteSizeToString(entry->fileSize)) + " (" +
            QString::number(entry->fileSize) + " bytes)");

    int sizeOnDisk = (entry->fileSize + 0xFFF) & 0xFFFFF000;
    ui->lblSizeOnDisk->setText(QString::fromStdString(ByteSizeToString(sizeOnDisk)) + " (" +
            QString::number(sizeOnDisk) + " bytes)");

    // get the MSTime from
    MSTime createdtime = DWORDToMSTime(entry->createdTimeStamp);
    MSTime accesstime = DWORDToMSTime(entry->accessTimeStamp);
    QDateTime dateTime;

    QDate date;
    QTime time;

    date.setDate(createdtime.year, createdtime.month, createdtime.monthDay);
    time.setHMS(createdtime.hours, createdtime.minutes, createdtime.seconds);

    dateTime.setDate(date);
    dateTime.setTime(time);

    QString dateStr = dateTime.toString("dddd, MMMM dd, yyyy, h:mm:ss AP");
    if (dateStr.isEmpty())
        dateStr = "<i>N/A</i>";
    ui->lblCreated->setText(dateStr);

    date.setDate(accesstime.year, accesstime.month, accesstime.monthDay);
    time.setHMS(accesstime.hours, accesstime.minutes, accesstime.seconds);

    dateTime.setDate(date);
    dateTime.setTime(time);

    dateStr = dateTime.toString("dddd, MMMM dd, yyyy, h:mm:ss AP");
    if (dateStr.isEmpty())
        dateStr = "<i>N/A</i>";
    ui->lblAccessed->setText(dateStr);

    ui->cbConsecutive->setChecked(XboxInternals::HasFlag(entry->flags, FileEntryFlags::ConsecutiveBlocks));
    ui->cbFolder->setChecked(folder);

    if (hasChildren)
        ui->cbFolder->setEnabled(false);

    *changed = false;
}

PropertiesDialog::~PropertiesDialog()
{
    delete ui;
}

void PropertiesDialog::on_btnCancel_clicked()
{
    close();
}

void PropertiesDialog::on_leName_textChanged(const QString &arg1)
{
    if (arg1.toStdString() != entry->name && !ui->btnApply->isEnabled())
        ui->btnApply->setEnabled(true);
}

void PropertiesDialog::on_cbConsecutive_toggled(bool checked)
{
    if (checked != XboxInternals::HasFlag(entry->flags, FileEntryFlags::ConsecutiveBlocks) && !ui->btnApply->isEnabled())
        ui->btnApply->setEnabled(true);
}

void PropertiesDialog::on_cbFolder_toggled(bool checked)
{
    if (checked != XboxInternals::HasFlag(entry->flags, FileEntryFlags::Folder) && !ui->btnApply->isEnabled())
        ui->btnApply->setEnabled(true);
}

void PropertiesDialog::updateEntry()
{
    entry->name = ui->leName->text().toStdString();

    entry->flags = (ui->cbConsecutive->isChecked() ? FileEntryFlags::ConsecutiveBlocks : FileEntryFlags{}) |
            (ui->cbFolder->isChecked() ? FileEntryFlags::Folder : FileEntryFlags{});

    *changed = true;
}

void PropertiesDialog::on_btnOK_clicked()
{
    updateEntry();
    close();
}

void PropertiesDialog::on_btnApply_clicked()
{
    updateEntry();
    ui->btnApply->setEnabled(false);
}


