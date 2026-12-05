#pragma once

// qt
#include <QDialog>
#include "qthelpers.h"

// xbox
#include <XboxInternals/Disc/Gdfx.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

namespace Ui
{
class SvodFileInfoDialog;
}

class SvodFileInfoDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SvodFileInfoDialog(XboxInternals::SVOD *svod, XboxInternals::GdfxFileEntry *entry, QString type, QWidget *parent = 0);
    ~SvodFileInfoDialog();

private slots:
    void on_pushButton_clicked();

    void on_pushButton_2_clicked();

    void on_pushButton_3_clicked();

private:
    Ui::SvodFileInfoDialog *ui;
    XboxInternals::GdfxFileEntry *entry;
    XboxInternals::SVOD *svod;
    QString type;

    QString getFileType(QString fileName);
};
