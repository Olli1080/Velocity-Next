#ifndef FATXPATHGENDIALOG_H
#define FATXPATHGENDIALOG_H

// qt
#include <QDialog>
#include <QMessageBox>
#include <QMdiSubWindow>
#include "qthelpers.h"

// xbox360
#include <XboxInternals/Stfs/StfsPackage.h>

#include <memory>

namespace Ui
{
class FATXPathGenDialog;
}

class FATXPathGenDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FATXPathGenDialog(std::unique_ptr<StfsPackage> package, QWidget *parent = nullptr);
    ~FATXPathGenDialog();

private slots:
    void on_pushButton_clicked();

private:
    Ui::FATXPathGenDialog *ui;

    std::unique_ptr<StfsPackage> package;
};

#endif // FATXPATHGENDIALOG_H


