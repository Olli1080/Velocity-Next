#include "svodvolumedescriptordialog.h"
#include "ui_svodvolumedescriptordialog.h"

using namespace XboxInternals;

SvodVolumeDescriptorDialog::SvodVolumeDescriptorDialog(QStatusBar *statusBar,
        SvodVolumeDescriptor *descriptor, QWidget *parent) :
    QDialog(parent), ui(new Ui::SvodVolumeDescriptorDialog), descriptor(descriptor),
    statusBar(statusBar)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    ui->tableWidget->setItem(0, 0, new QTableWidgetItem("0x" + QString::number(descriptor->size,
            16).toUpper()));
    ui->tableWidget->setItem(1, 0,
            new QTableWidgetItem(QString::number(descriptor->blockCacheElementCount)));
    ui->tableWidget->setItem(2, 0,
            new QTableWidgetItem(QString::number(descriptor->workerThreadProcessor)));
    ui->tableWidget->setItem(3, 0,
            new QTableWidgetItem(QString::number(descriptor->workerThreadPriority)));
    ui->tableWidget->setItem(4, 0,
            new QTableWidgetItem(QtHelpers::ByteArrayToString(descriptor->rootHash, 0x14, false)));
    ui->tableWidget->setItem(5, 0, new QTableWidgetItem("0x" + QString::number(descriptor->flags, 16)));
    ui->tableWidget->setItem(6, 0, new QTableWidgetItem(QString::number(descriptor->dataBlockCount)));
    ui->tableWidget->setItem(7, 0, new QTableWidgetItem(QString::number(descriptor->dataBlockOffset)));

    statusBar->showMessage("Successfully loaded volume descriptor", 3000);
}

SvodVolumeDescriptorDialog::~SvodVolumeDescriptorDialog()
{
    delete ui;
}

void SvodVolumeDescriptorDialog::on_pushButton_2_clicked()
{
    close();
}

void SvodVolumeDescriptorDialog::on_pushButton_clicked()
{
    // verify all of the values; each has to fit its field in the descriptor
    const std::optional<u8> size = QtHelpers::ParseHexAs<u8>(ui->tableWidget->item(0, 0)->text());
    const std::optional<u8> blockCacheElementCount =
            QtHelpers::ParseDecimalAs<u8>(ui->tableWidget->item(1, 0)->text());
    const std::optional<u8> workerThreadProcessor =
            QtHelpers::ParseDecimalAs<u8>(ui->tableWidget->item(2, 0)->text());
    const std::optional<u8> workerThreadPriority =
            QtHelpers::ParseDecimalAs<u8>(ui->tableWidget->item(3, 0)->text());
    const QString rootHash = ui->tableWidget->item(4, 0)->text().trimmed().replace(" ", "");
    const std::optional<u8> flags = QtHelpers::ParseHexAs<u8>(ui->tableWidget->item(5, 0)->text());
    const std::optional<u32> dataBlockCount = QtHelpers::ParseDecimalAs<u32>(ui->tableWidget->item(6, 0)->text());
    const std::optional<u32> dataBlockOffset = QtHelpers::ParseDecimalAs<u32>(ui->tableWidget->item(7, 0)->text());

    if (!size)
    {
        QMessageBox::warning(this, "Invalid Value", "The struct size must be a hexadecimal value up to 0xFF.\n");
        return;
    }
    else if (!blockCacheElementCount)
    {
        QMessageBox::warning(this, "Invalid Value", "The block cache element count must be a number up to 255.\n");
        return;
    }
    else if (!workerThreadProcessor)
    {
        QMessageBox::warning(this, "Invalid Value", "The worker thread processor must be a number up to 255.\n");
        return;
    }
    else if (!workerThreadPriority)
    {
        QMessageBox::warning(this, "Invalid Value", "The worker thread priority must be a number up to 255.\n");
        return;
    }
    else if (rootHash.length() != 0x28 || !QtHelpers::VerifyHexStringBuffer(rootHash))
    {
        QMessageBox::warning(this, "Invalid Value", "The root hash must be 40 hexadecimal digits.\n");
        return;
    }
    else if (!flags)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The device features must be a hexadecimal value up to 0xFF.\n");
        return;
    }
    else if (!dataBlockCount || *dataBlockCount > 0xFFFFFF)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The data block count must be a number up to 16777215.\n");
        return;
    }
    else if (!dataBlockOffset || *dataBlockOffset > 0xFFFFFF)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The data block offset must be a number up to 16777215.\n");
        return;
    }

    // update the struct
    descriptor->size = *size;
    descriptor->blockCacheElementCount = *blockCacheElementCount;
    descriptor->workerThreadProcessor = *workerThreadProcessor;
    descriptor->workerThreadPriority = *workerThreadPriority;

    QtHelpers::ParseHexStringBuffer(rootHash, descriptor->rootHash, 0x14);

    descriptor->flags = *flags;
    descriptor->dataBlockCount = *dataBlockCount;
    descriptor->dataBlockOffset = *dataBlockOffset;

    statusBar->showMessage("Volume Descriptor updated successfully", 3000);

    close();
}


