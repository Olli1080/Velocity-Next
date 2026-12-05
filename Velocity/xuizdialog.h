#ifndef XUIZDIALOG_H
#define XUIZDIALOG_H

#include <QDialog>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QStatusBar>

#include "qthelpers.h"
#include <XboxInternals/Xex/Xuiz.h>

#include <memory>

namespace Ui {
class XuizDialog;
}

class XuizDialog : public QDialog
{
    Q_OBJECT

public:
    XuizDialog(QStatusBar *statusBar, std::unique_ptr<Xuiz> xuiz, QWidget *parent = nullptr);
    ~XuizDialog();

private slots:
    void showContextMenu(QPoint point);

private:
    Ui::XuizDialog *ui;
    QStatusBar *statusBar;
    std::unique_ptr<Xuiz> xuiz;
};

#endif // XUIZDIALOG_H
