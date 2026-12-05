#ifndef METADATA_H
#define METADATA_H

// forms
#include "certificatedialog.h"
#include "stfsvolumedescriptordialog.h"
#include "licensingdatadialog.h"
#include "transferflagsdialog.h"
#include "svodvolumedescriptordialog.h"

// qt
#include <QDialog>
#include <QComboBox>
#include <QPushButton>
#include <QDateTimeEdit>
#include <QStatusBar>
#include "qthelpers.h"

#include "UserPrompt.h"
#include "package/MetadataPresenter.h"

// xbox360
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Stfs/StfsConstants.h>

namespace Ui
{
class Metadata;
}

// The header fields of a package in a table. MetadataPresenter checks and
// writes them.
class Metadata : public QDialog, private IUserPrompt, private PackageEditing::IMetadataView
{
    Q_OBJECT

public:
    explicit Metadata(QStatusBar *statusBar, XContentHeader *header, bool pec, QWidget *parent = 0);
    ~Metadata();

private:
    // IUserPrompt
    void showStatus(const QString &message) override;
    void showError(const QString &title, const QString &message) override;
    void showWarning(const QString &title, const QString &message) override;
    void showInformation(const QString &title, const QString &message) override;
    bool confirm(const QString &title, const QString &question) override;

    // IMetadataView
    void showMetadata(const PackageEditing::MetadataForm &form) override;

    PackageEditing::MetadataForm readForm() const;
    void setText(int row, const QString &text);
    QString text(int row) const;
    void insertRow(int row, const QString &header);
    QComboBox *addChoices(int row, const QList<PackageEditing::Choice> &choices, u32 current);
    QPushButton *addButton(int row, const QString &text, const QString &icon);
    static u32 ChosenValue(const QComboBox *combo);

    Ui::Metadata *ui;
    XContentHeader *header;
    QStatusBar *statusBar;
    PackageEditing::MetadataPresenter presenter;
    PackageEditing::MetadataForm shown;

    QComboBox *cmbxMagic = nullptr;
    QComboBox *cmbxSubcategory = nullptr;
    QComboBox *cmbxSkeletonVersion = nullptr;
    QComboBox *cmbxInstallerType = nullptr;
    QComboBox *cmbxResumeState = nullptr;
    QDateTimeEdit *lastModified = nullptr;
    int offset = 0;     // rows inserted for avatar items and videos

private slots:
    void btnCertificateClicked();
    void btnVolDescClicked();
    void btnLicenseClicked();
    void btnTransFlagsClicked();
    void on_pushButton_clicked();
    void on_pushButton_2_clicked();
};

#endif // METADATA_H
