#include "metadata.h"
#include "ui_metadata.h"

#include <QMessageBox>

using namespace XboxInternals;

using namespace PackageEditing;

namespace
{
    // the fixed rows of the table (metadata.ui)
    enum Row
    {
        RowMagic = 0,
        RowCertificate = 1,
        RowLicense = 2,
        RowHeaderHash = 3,
        RowHeaderSize = 4,
        RowMediaId = 5,
        RowVersion = 6,
        RowBaseVersion = 7,
        RowTitleId = 8,
        RowPlatform = 9,
        RowExecutableType = 10,
        RowDiscNumber = 11,
        RowDiscInSet = 12,
        RowSavegameId = 13,
        RowConsoleId = 14,
        RowProfileId = 15,
        RowVolumeDescriptor = 16,
        RowDataFileCount = 17,
        RowDataFileCombinedSize = 18,
        // avatar item and video rows are inserted here; the rows below move down
        RowExtra = 19,
        RowDeviceId = 19,
        RowDisplayName = 20,
        RowDisplayDescription = 21,
        RowPublisherName = 22,
        RowTitleName = 23,
        RowTransferFlags = 24,
        RowThumbnailImageSize = 25,
        RowTitleThumbnailImageSize = 26,
        RowInstaller = 27
    };
}

Metadata::Metadata(QStatusBar *statusBar, XContentHeader *header, bool pec, QWidget *parent) :
    QDialog(parent), ui(new Ui::Metadata), header(header), statusBar(statusBar),
    presenter(*this, *this, *header, pec)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    presenter.load();
}

Metadata::~Metadata()
{
    delete ui;
}

void Metadata::setText(int row, const QString &text)
{
    ui->tableWidget->setItem(row, 0, new QTableWidgetItem(text));
}

QString Metadata::text(int row) const
{
    const QTableWidgetItem *item = ui->tableWidget->item(row, 0);
    return item ? item->text() : QString();
}

void Metadata::insertRow(int row, const QString &label)
{
    ui->tableWidget->insertRow(row);
    ui->tableWidget->setVerticalHeaderItem(row, new QTableWidgetItem(label));
}

QComboBox *Metadata::addChoices(int row, const QList<Choice> &choices, u32 current)
{
    auto *combo = new QComboBox(this);
    for (const Choice &choice : WithCurrent(choices, current))
    {
        combo->addItem(choice.name, choice.value);
        if (choice.value == current)
            combo->setCurrentIndex(combo->count() - 1);
    }
    ui->tableWidget->setCellWidget(row, 0, combo);
    return combo;
}

QPushButton *Metadata::addButton(int row, const QString &text, const QString &icon)
{
    auto *button = new QPushButton(QIcon(icon), text, this);
    ui->tableWidget->setCellWidget(row, 0, button);
    return button;
}

u32 Metadata::ChosenValue(const QComboBox *combo)
{
    return combo->currentData().toUInt();
}

void Metadata::showMetadata(const MetadataForm &form)
{
    shown = form;

    QPushButton *certificate = addButton(RowCertificate, "View Certificate", ":/Images/certificate.png");
    connect(certificate, &QPushButton::clicked, this, &Metadata::btnCertificateClicked);
    QPushButton *volumeDescriptor = addButton(RowVolumeDescriptor, "View Volume Descriptor",
            ":/Images/descriptor.png");
    connect(volumeDescriptor, &QPushButton::clicked, this, &Metadata::btnVolDescClicked);

    if (form.pec)
    {
        ui->tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
        return;
    }

    cmbxMagic = addChoices(RowMagic, MagicChoices(), form.magic);
    // the certificate is Microsoft's in LIVE and PIRS packages
    certificate->setEnabled(form.magic != XboxInternals::ToUnderlying(Magic::LIVE) && form.magic != XboxInternals::ToUnderlying(Magic::PIRS));

    QPushButton *license = addButton(RowLicense, "View License Table", ":/Images/license.png");
    connect(license, &QPushButton::clicked, this, &Metadata::btnLicenseClicked);

    setText(RowHeaderHash, form.headerHash);
    setText(RowHeaderSize, form.headerSize);
    setText(RowMediaId, form.mediaId);
    setText(RowVersion, form.version);
    setText(RowBaseVersion, form.baseVersion);
    setText(RowTitleId, form.titleId);
    setText(RowPlatform, form.platform);
    setText(RowExecutableType, form.executableType);
    setText(RowDiscNumber, form.discNumber);
    setText(RowDiscInSet, form.discInSet);
    setText(RowSavegameId, form.savegameId);
    setText(RowConsoleId, form.consoleId);
    setText(RowProfileId, form.profileId);
    setText(RowDataFileCount, form.dataFileCount);
    setText(RowDataFileCombinedSize, form.dataFileCombinedSize);

    if (form.extra == MetadataExtra::AvatarItem)
    {
        insertRow(RowExtra, "Asset Subcategory");
        cmbxSubcategory = addChoices(RowExtra, AvatarSubcategoryChoices(), form.subcategory);
        insertRow(RowExtra + 1, "Colorizable");
        setText(RowExtra + 1, form.colorizable);
        insertRow(RowExtra + 2, "GUID");
        setText(RowExtra + 2, form.guid);
        insertRow(RowExtra + 3, "Skeleton Version");
        cmbxSkeletonVersion = addChoices(RowExtra + 3, SkeletonVersionChoices(), form.skeletonVersion);
        offset = 4;
    }
    else if (form.extra == MetadataExtra::Video)
    {
        insertRow(RowExtra, "Series ID");
        setText(RowExtra, form.seriesId);
        insertRow(RowExtra + 1, "Season ID");
        setText(RowExtra + 1, form.seasonId);
        insertRow(RowExtra + 2, "Season Number");
        setText(RowExtra + 2, form.seasonNumber);
        insertRow(RowExtra + 3, "Episode Number");
        setText(RowExtra + 3, form.episodeNumber);
        offset = 4;
    }

    setText(RowDeviceId + offset, form.deviceId);
    setText(RowDisplayName + offset, form.displayName);
    setText(RowDisplayDescription + offset, form.displayDescription);
    setText(RowPublisherName + offset, form.publisherName);
    setText(RowTitleName + offset, form.titleName);

    QPushButton *transferFlags = addButton(RowTransferFlags + offset, "View Transfer Flags", ":/Images/flag.png");
    connect(transferFlags, &QPushButton::clicked, this, &Metadata::btnTransFlagsClicked);

    setText(RowThumbnailImageSize + offset, form.thumbnailImageSize);
    setText(RowTitleThumbnailImageSize + offset, form.titleThumbnailImageSize);

    const int installer = RowInstaller + offset;
    if (form.installer == InstallerFields::Update)
    {
        insertRow(installer, "Installer Type");
        cmbxInstallerType = addChoices(installer, InstallerTypeChoices(), form.installerType);
        insertRow(installer + 1, "Installer Base Version");
        setText(installer + 1, form.installerBaseVersion);
        insertRow(installer + 2, "Installer Version");
        setText(installer + 2, form.installerVersion);
    }
    else if (form.installer == InstallerFields::ProgressCache)
    {
        insertRow(installer, "Online Resume State");
        cmbxResumeState = addChoices(installer, ResumeStateChoices(), form.resumeState);
        insertRow(installer + 1, "Current File Index");
        setText(installer + 1, form.currentFileIndex);
        insertRow(installer + 2, "Current File Offset");
        setText(installer + 2, form.currentFileOffset);
        insertRow(installer + 3, "Bytes Processed");
        setText(installer + 3, form.bytesProcessed);

        insertRow(installer + 4, "Last Modified");
        lastModified = new QDateTimeEdit(form.lastModified, this);
        ui->tableWidget->setCellWidget(installer + 4, 0, lastModified);
    }
}

MetadataForm Metadata::readForm() const
{
    MetadataForm form = shown;
    if (form.pec)
        return form;

    form.magic = ChosenValue(cmbxMagic);
    form.headerHash = text(RowHeaderHash);
    form.headerSize = text(RowHeaderSize);
    form.mediaId = text(RowMediaId);
    form.version = text(RowVersion);
    form.baseVersion = text(RowBaseVersion);
    form.titleId = text(RowTitleId);
    form.platform = text(RowPlatform);
    form.executableType = text(RowExecutableType);
    form.discNumber = text(RowDiscNumber);
    form.discInSet = text(RowDiscInSet);
    form.savegameId = text(RowSavegameId);
    form.consoleId = text(RowConsoleId);
    form.profileId = text(RowProfileId);
    form.dataFileCount = text(RowDataFileCount);
    form.dataFileCombinedSize = text(RowDataFileCombinedSize);

    if (form.extra == MetadataExtra::AvatarItem)
    {
        form.subcategory = ChosenValue(cmbxSubcategory);
        form.colorizable = text(RowExtra + 1);
        form.guid = text(RowExtra + 2);
        form.skeletonVersion = ChosenValue(cmbxSkeletonVersion);
    }
    else if (form.extra == MetadataExtra::Video)
    {
        form.seriesId = text(RowExtra);
        form.seasonId = text(RowExtra + 1);
        form.seasonNumber = text(RowExtra + 2);
        form.episodeNumber = text(RowExtra + 3);
    }

    form.deviceId = text(RowDeviceId + offset);
    form.displayName = text(RowDisplayName + offset);
    form.displayDescription = text(RowDisplayDescription + offset);
    form.publisherName = text(RowPublisherName + offset);
    form.titleName = text(RowTitleName + offset);
    form.thumbnailImageSize = text(RowThumbnailImageSize + offset);
    form.titleThumbnailImageSize = text(RowTitleThumbnailImageSize + offset);

    const int installer = RowInstaller + offset;
    if (form.installer == InstallerFields::Update)
    {
        form.installerType = ChosenValue(cmbxInstallerType);
        form.installerBaseVersion = text(installer + 1);
        form.installerVersion = text(installer + 2);
    }
    else if (form.installer == InstallerFields::ProgressCache)
    {
        form.resumeState = ChosenValue(cmbxResumeState);
        form.currentFileIndex = text(installer + 1);
        form.currentFileOffset = text(installer + 2);
        form.bytesProcessed = text(installer + 3);
        form.lastModified = lastModified->dateTime();
    }
    return form;
}

void Metadata::btnCertificateClicked()
{
    CertificateDialog cert(statusBar, &header->certificate, this);
    cert.exec();
}

void Metadata::btnVolDescClicked()
{
    if (header->fileSystem == FileSystem::STFS)
    {
        StfsVolumeDescriptorDialog dialog(statusBar, &header->stfsVolumeDescriptor, this);
        dialog.exec();
    }
    else if (header->fileSystem == FileSystem::SVOD)
    {
        SvodVolumeDescriptorDialog dialog(statusBar, &header->svodVolumeDescriptor, this);
        dialog.exec();
    }
}

void Metadata::btnTransFlagsClicked()
{
    TransferFlagsDialog dialog(statusBar, &header->transferFlags, this);
    dialog.exec();
}

void Metadata::btnLicenseClicked()
{
    bool unlockable = (header->contentType == ContentType::AvatarItem || header->contentType == ContentType::ArcadeGame ||
            header->contentType == ContentType::MarketPlaceContent);
    LicensingDataDialog dialog(statusBar, header->licenseData, unlockable, this);
    dialog.exec();
}

void Metadata::on_pushButton_clicked()
{
    if (presenter.save(readForm()))
        close();
}

void Metadata::on_pushButton_2_clicked()
{
    close();
}

void Metadata::showStatus(const QString &message)
{
    statusBar->showMessage(message, 3000);
}

void Metadata::showError(const QString &title, const QString &message)
{
    QMessageBox::critical(this, title, message);
}

void Metadata::showWarning(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void Metadata::showInformation(const QString &title, const QString &message)
{
    QMessageBox::information(this, title, message);
}

bool Metadata::confirm(const QString &title, const QString &question)
{
    return QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
}
