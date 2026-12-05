#pragma once

#include <QDialog>
#include <QTreeWidgetItem>

#include <vector>

#include <XboxInternals/Fatx/XContentDeviceProfile.h>

namespace Ui {
class ProfileSelectionDialog;
}

class ProfileSelectionDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ProfileSelectionDialog(std::vector<XboxInternals::XContentDeviceProfile> *profiles,
                                    const QString &fileName, QWidget *parent = nullptr);
    ~ProfileSelectionDialog();

    XboxInternals::XContentDeviceProfile GetSelectedProfile();
    bool HasSelectedProfile();

private slots:
    void on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    void on_pushButton_clicked();
    void on_pushButton_2_clicked();
    void on_treeWidget_itemDoubleClicked(QTreeWidgetItem *item, int column);

private:
    Ui::ProfileSelectionDialog *ui;
    std::vector<XboxInternals::XContentDeviceProfile> *profiles;
    XboxInternals::XContentDeviceProfile selectedProfile;
    bool hasSelectedProfile;
};
