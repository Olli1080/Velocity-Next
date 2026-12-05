#pragma once

#include <QDialog>
#include "qthelpers.h"

#include <XboxInternals/Gpd/Xdbf.h>

namespace Ui
{
class AddressConverterDialog;
}

class AddressConverterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AddressConverterDialog(XboxInternals::Xdbf *xdbf, QWidget *parent = 0);
    ~AddressConverterDialog();

private slots:
    void on_spnSpecifier_editingFinished();

    void on_spnRealAddr_editingFinished();

private:
    Ui::AddressConverterDialog *ui;
    XboxInternals::Xdbf *xdbf;
};
