#include "stfsvolumedescriptordialog.h"
#include "ui_stfsvolumedescriptordialog.h"

using namespace XboxInternals;

StfsVolumeDescriptorDialog::StfsVolumeDescriptorDialog(QStatusBar *statusBar,
        StfsVolumeDescriptor *desc, QWidget *parent) :
    QDialog(parent), ui(new Ui::StfsVolumeDescriptorDialog), desc(desc), statusBar(statusBar)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    // load struct size
    ui->tableWidget->setItem(0, 0, new QTableWidgetItem("0x" + QString::number(desc->size,
            16).toUpper()));

    // load top table
    cmbxHashTable = new QComboBox(this);
    cmbxHashTable->addItem("Top Table");
    cmbxHashTable->addItem("Bottom Table");
    ui->tableWidget->setCellWidget(1, 0, cmbxHashTable);
    cmbxHashTable->setCurrentIndex((desc->blockSeparation >> 1) & 1);

    // load package type
    cmbxPackageType = new QComboBox(this);
    cmbxPackageType->addItem("Female");
    cmbxPackageType->addItem("Male");
    ui->tableWidget->setCellWidget(2, 0, cmbxPackageType);
    cmbxPackageType->setCurrentIndex((~desc->blockSeparation) & 1);
    connect(cmbxPackageType, SIGNAL(currentIndexChanged(int)), this, SLOT(packageTypeChanged(int)));

    if (cmbxPackageType->currentIndex() == 0)
    {
        cmbxHashTable->setCurrentIndex(0);
        cmbxHashTable->setEnabled(false);
    }

    // load the file block stuff
    ui->tableWidget->setItem(3, 0, new QTableWidgetItem(QString::number(desc->fileTableBlockCount)));
    ui->tableWidget->setItem(4, 0, new QTableWidgetItem(QString::number(desc->fileTableBlockNum)));

    // load the top hash table hash
    ui->tableWidget->setItem(5, 0,
            new QTableWidgetItem(QtHelpers::ByteArrayToString(desc->topHashTableHash, 20, false)));

    // load block counts
    ui->tableWidget->setItem(6, 0, new QTableWidgetItem(QString::number(desc->allocatedBlockCount)));
    ui->tableWidget->setItem(7, 0, new QTableWidgetItem(QString::number(desc->unallocatedBlockCount)));

    statusBar->showMessage("Volume Descriptor loaded successfully", 3000);
}

StfsVolumeDescriptorDialog::~StfsVolumeDescriptorDialog()
{
    delete ui;     // the combo boxes are children of this dialog
}

void StfsVolumeDescriptorDialog::on_pushButton_2_clicked()
{
    this->close();
}

void StfsVolumeDescriptorDialog::packageTypeChanged(int index)
{
    if (index == 0)
    {
        cmbxHashTable->setCurrentIndex(0);
        cmbxHashTable->setEnabled(false);
    }
    else
        cmbxHashTable->setEnabled(true);
}

void StfsVolumeDescriptorDialog::on_pushButton_clicked()
{
    // verify everything; each value has to fit its field in the descriptor
    const std::optional<u8> size = QtHelpers::ParseHexAs<u8>(ui->tableWidget->item(0, 0)->text());
    if (!size)
    {
        QMessageBox::warning(this, "Invalid Value", "The Struct Size must be a hexadecimal value up to 0xFF.\n");
        return;
    }
    const std::optional<u16> fileTableBlockCount =
            QtHelpers::ParseDecimalAs<u16>(ui->tableWidget->item(3, 0)->text());
    if (!fileTableBlockCount)
    {
        QMessageBox::warning(this, "Invalid Value", "The File Table Block Count must be a number up to 65535.\n");
        return;
    }
    const std::optional<u32> fileTableBlockNum =
            QtHelpers::ParseDecimalAs<u32>(ui->tableWidget->item(4, 0)->text());
    if (!fileTableBlockNum || *fileTableBlockNum > 0xFFFFFF)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The File Table Block Number must be a number up to 16777215.\n");
        return;
    }
    if (ui->tableWidget->item(5, 0)->text().length() != 40 ||
            !QtHelpers::VerifyHexStringBuffer(ui->tableWidget->item(5, 0)->text()))
    {
        QMessageBox::warning(this, "Invalid Value",
                "The Top Hash Table Hash must be 40 hexadecimal digits.\n");
        return;
    }
    const std::optional<u32> allocatedBlockCount =
            QtHelpers::ParseDecimalAs<u32>(ui->tableWidget->item(6, 0)->text());
    if (!allocatedBlockCount)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The Total Allocated Block Count must be a number up to 4294967295.\n");
        return;
    }
    const std::optional<u32> unallocatedBlockCount =
            QtHelpers::ParseDecimalAs<u32>(ui->tableWidget->item(7, 0)->text());
    if (!unallocatedBlockCount)
    {
        QMessageBox::warning(this, "Invalid Value",
                "The Total Unallocated Block Count must be a number up to 4294967295.\n");
        return;
    }

    // update the struct size
    desc->size = *size;

    // update the block separation: bit 1 is the hash table, bit 0 is set for female
    // packages (index 0); both combo boxes have two entries
    desc->blockSeparation = static_cast<u8>(((cmbxHashTable->currentIndex() & 1) << 1) |
            (cmbxPackageType->currentIndex() == 0 ? 1 : 0));

    // update the file block stuff
    desc->fileTableBlockCount = *fileTableBlockCount;
    desc->fileTableBlockNum = *fileTableBlockNum;

    // update the top hash table hash
    QtHelpers::ParseHexStringBuffer(ui->tableWidget->item(5, 0)->text(), desc->topHashTableHash, 20);

    // update the block counts
    desc->allocatedBlockCount = *allocatedBlockCount;
    desc->unallocatedBlockCount = *unallocatedBlockCount;

    statusBar->showMessage("Volume Descriptor saved successfully", 3000);

    this->close();
}



