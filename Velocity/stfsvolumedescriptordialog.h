#pragma once

// qt
#include <QDialog>
#include <QComboBox>
#include <QMessageBox>
#include <QStatusBar>
#include "qthelpers.h"

// xbox360
#include <XboxInternals/Stfs/StfsDefinitions.h>

namespace Ui
{
class StfsVolumeDescriptorDialog;
}

class StfsVolumeDescriptorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit StfsVolumeDescriptorDialog(QStatusBar *statusBar, XboxInternals::StfsVolumeDescriptor *desc,
            QWidget *parent = 0);
    ~StfsVolumeDescriptorDialog();

private slots:
    void on_pushButton_2_clicked();

    void on_pushButton_clicked();

    void packageTypeChanged(int index);

private:
    Ui::StfsVolumeDescriptorDialog *ui;
    XboxInternals::StfsVolumeDescriptor *desc;
    QStatusBar *statusBar;

    QComboBox *cmbxHashTable;
    QComboBox *cmbxPackageType;
};
