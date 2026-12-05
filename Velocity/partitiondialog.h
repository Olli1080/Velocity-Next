#pragma once

// qt
#include <QDialog>

// dialogs
#include "clustertooldialog.h"

// xbox
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Fatx/FatxConstants.h>

// other
#include "storagechart.h"

namespace Ui
{
class PartitionDialog;
}

class PartitionDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PartitionDialog(std::vector<XboxInternals::PartitionInfo> infos, QWidget *parent = 0);
    ~PartitionDialog();

private slots:
    void on_comboBox_currentIndexChanged(int index);

    void on_btnClusterTool_clicked();

private:
    Ui::PartitionDialog *ui;
    std::vector<XboxInternals::PartitionInfo> partitions;

};
