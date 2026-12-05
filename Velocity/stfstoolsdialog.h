#pragma once

#include <QDialog>
#include "qthelpers.h"

#include <XboxInternals/Stfs/StfsPackage.h>

namespace Ui
{
class StfsToolsDialog;
}

class StfsToolsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit StfsToolsDialog(XboxInternals::StfsPackage *packge, QWidget *parent = 0);
    ~StfsToolsDialog();

private slots:

    void on_spnBlock_valueChanged(int arg1);

private:
    Ui::StfsToolsDialog *ui;
    XboxInternals::StfsPackage *package;
};
