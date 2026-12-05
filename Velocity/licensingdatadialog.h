#pragma once

// qt
#include <QDialog>
#include <QMessageBox>
#include <QTableWidgetItem>
#include <QComboBox>
#include <QStatusBar>
#include "qthelpers.h"

// xbox360
#include <XboxInternals/Stfs/StfsDefinitions.h>

struct LicenseTypeStruct
{
    QString name;
    XboxInternals::LicenseType value;
};

namespace Ui
{
class LicensingDataDialog;
}

class LicensingDataDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LicensingDataDialog(QStatusBar *statusBar, XboxInternals::LicenseEntry *entryTable, bool unlockable,
            QWidget *parent = 0);
    ~LicensingDataDialog();

private slots:
    void on_pushButton_clicked();

    void on_pushButton_2_clicked();

    void on_btnUnlock_clicked();

private:
    Ui::LicensingDataDialog *ui;
    XboxInternals::LicenseEntry *entryTable;
    QStatusBar *statusBar;

    QComboBox *cmbxLicenseTypes[16];
};
