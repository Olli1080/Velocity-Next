#ifndef STRBDIALOG_H
#define STRBDIALOG_H

// qt
#include <QDialog>
#include "qthelpers.h"

// xbox360
#include <XboxInternals/AvatarAsset/AvatarAsset.h>
#include <XboxInternals/AvatarAsset/AssetHelpers.h>
#include <XboxInternals/AvatarAsset/AvatarAssetDefinitions.h>

#include <memory>

namespace Ui
{
class StrbDialog;
}

class StrbDialog : public QDialog
{
    Q_OBJECT

public:
    explicit StrbDialog(std::unique_ptr<AvatarAsset> asset, QWidget *parent = nullptr);
    ~StrbDialog();

private:
    Ui::StrbDialog *ui;
    std::unique_ptr<AvatarAsset> asset;
};

#endif // STRBDIALOG_H


