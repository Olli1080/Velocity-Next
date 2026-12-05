#ifndef YtgrDIALOG_H
#define YtgrDIALOG_H

// qt
#include <QDialog>
#include <QDateTime>
#include <QStatusBar>
#include "qthelpers.h"

// xbox360
#include <XboxInternals/AvatarAsset/Ytgr.h>

#include <memory>

namespace Ui
{
class YtgrDialog;
}

class YtgrDialog : public QDialog
{
    Q_OBJECT

public:
    YtgrDialog(std::unique_ptr<Ytgr> ytgr, QStatusBar *statusBar, QWidget *parent = nullptr);
    ~YtgrDialog();

private:
    Ui::YtgrDialog *ui;
    std::unique_ptr<Ytgr> ytgr;
};

#endif // YtgrDIALOG_H


