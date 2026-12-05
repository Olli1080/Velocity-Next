#include "partitiondialog.h"
#include "ui_partitiondialog.h"

#include <algorithm>

using namespace XboxInternals;

PartitionDialog::PartitionDialog(std::vector<PartitionInfo> infos, QWidget *parent) :
    QDialog(parent), ui(new Ui::PartitionDialog), partitions(std::move(infos))
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    ui->storageChart->setLegendVisible(true);

    for (const PartitionInfo &info : partitions)
        ui->comboBox->addItem(QString::fromStdString(info.name));

    if (!partitions.empty())
        on_comboBox_currentIndexChanged(0);
}

PartitionDialog::~PartitionDialog()
{
    delete ui;
}

void PartitionDialog::on_comboBox_currentIndexChanged(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= partitions.size())
        return;

    const PartitionInfo &part = partitions.at(static_cast<size_t>(index));
    ui->lblPartID->setText("0x" + QString::number(part.partitionId, 16).toUpper());
    ui->lblPartSize->setText(QString::fromStdString(ByteSizeToString(part.size)));
    ui->lblPartClusterSize->setText("0x" + QString::number(part.clusterSize, 16).toUpper());
    ui->lblPartFirstClusterAddr->setText("0x" + QString::number(part.clusterStartingAddress,
            16).toUpper());
    ui->lblPartSectorsPerCluster->setText(QString::number(part.sectorsPerCluster));
    ui->lblPartRootDirCluster->setText("0x" + QString::number(part.rootDirectoryCluster,
            16).toUpper());

    const u64 totalBytes = static_cast<u64>(part.clusterCount) * part.clusterSize;
    const u64 freeBytes = std::min<u64>(part.freeMemory, totalBytes);
    ui->storageChart->setSpace(totalBytes - freeBytes, freeBytes);
}

void PartitionDialog::on_btnClusterTool_clicked()
{
    const int index = ui->comboBox->currentIndex();
    if (index < 0 || static_cast<size_t>(index) >= partitions.size())
        return;

    ClusterToolDialog *dialog = new ClusterToolDialog(partitions.at(static_cast<size_t>(index)),
                                                      this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}


