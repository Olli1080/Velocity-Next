#ifndef XEXDIALOG_H
#define XEXDIALOG_H

#include <QDialog>
#include <QFileDialog>
#include <QMessageBox>
#include <QMenu>
#include <QAction>
#include "qthelpers.h"
#include "boxartretriever.h"

#include <XboxInternals/Xex/Xex.h>
#include <XboxInternals/IO/BaseIO.h>

#include <memory>

namespace Ui {
class XexDialog;
}

class XexDialog : public QDialog
{
    Q_OBJECT

public:
    explicit XexDialog(std::unique_ptr<Xex> xex, QWidget *parent = nullptr);
    ~XexDialog();

private slots:
    void on_pushButton_clicked();

    void onLargeBoxArtRetrieved(QPixmap boxArt);

    void showContextMenu(QPoint point);

private:
    Ui::XexDialog *ui;
    std::unique_ptr<Xex> xex;
    BoxArtRetriever *boxArtRetriever;

    void AddExecutableProperty(QString name, u32 value);

    void AddExecutableProperty(QString name, QString value);
};

#endif // XEXDIALOG_H
