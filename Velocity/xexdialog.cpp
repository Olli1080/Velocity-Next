#include "xexdialog.h"
#include "ui_xexdialog.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Utils.h>

using namespace XboxInternals;

XexDialog::XexDialog(std::unique_ptr<Xex> executable, QWidget *parent) :
    QDialog(parent), ui(new Ui::XexDialog), xex(std::move(executable))
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    try {
        setWindowTitle("XEX Dialog [" + QString::fromStdString(xex->GetOriginalPEImageName()) + "]");
    } catch (...) {
        setWindowTitle("XEX Dialog [Unknown]");
    }

    try {
        // load the system import libraries
        std::vector<std::string> systemImportLibraries = xex->GetSystemImportLibraries();
        for (size_t i = 0; i < systemImportLibraries.size(); i++)
        {
            QString systemImportLibraryName = QString::fromStdString(systemImportLibraries.at(i));
            ui->lstSystemImportLibraries->addItem(systemImportLibraryName);
        }
    } catch (...) {
        // Ignore if system import libraries fail
    }

    try {
        // load the module flags
        const XexModuleFlag moduleFlags = xex->GetModuleFlags();
        ui->chkTitleModule->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::Title));
        ui->chkDeltaPatch->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::PatchDelta));
        ui->chkDLL->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::DLL));
        ui->chkExportsToTitle->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::ExportsToTitle));
        ui->chkFullPatch->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::PatchFull));
        ui->chkSystemDebugger->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::SystemDebugger));
        ui->chkUserMode->setChecked(XboxInternals::HasFlag(moduleFlags, XexModuleFlag::UserMode));
    } catch (...) {
        // Ignore if module flags fail
    }

    // Wrap all remaining initialization in try-catch to prevent crashes
    try {
    QString esrbRatingIconPath = ":/Images/esrb_rating_" + QString::fromStdString(xex->GetEsrbRatingText()) + ".png";
    ui->imgEsrbRating->setPixmap(QPixmap(esrbRatingIconPath));

    QString pegiRatingIconPath;
    if (xex->GetPegiRating() == PEGIRating::Unrated)
        pegiRatingIconPath = ":/Images/HiddenAchievement.png";
    else
        pegiRatingIconPath = ":/Images/pegi_" + QString::fromStdString(xex->GetPegiRatingText()) + ".jpg";
    ui->imgPegiRating->setPixmap(QPixmap(pegiRatingIconPath));

    QString oflcAuRating;
    if (xex->GetOflcAURating() == OFLCAURating::Unrated)
        pegiRatingIconPath = ":/Images/HiddenAchievement.png";
    else
        oflcAuRating = ":/Images/rating_oflc_au_" + QString::fromStdString(xex->GetOflcAURatingText()) + ".png";
    ui->imgOflcAU->setPixmap(QPixmap(oflcAuRating));

    QString oflcNzRating;
    if (xex->GetOflcNZRating() == OFLCNZRating::Unrated)
        oflcNzRating = ":/Images/HiddenAchievement.png";
    else
        oflcNzRating = ":/Images/rating_oflc_nz_" + QString::fromStdString(xex->GetOflcNZRatingText()) + ".png";
    ui->imgOflcNZ->setPixmap(QPixmap(oflcNzRating));


    // load the static libraries
    std::vector<XexStaticLibraryInfo> staticLibs = xex->GetStaticLibraries();
    for (size_t i = 0; i < staticLibs.size(); i++)
    {
        XexStaticLibraryInfo staticLib = staticLibs.at(i);

        QTreeWidgetItem *staticLibItem = new QTreeWidgetItem(ui->treStaticLibraries);
        staticLibItem->setText(0, QString::fromStdString(staticLib.name));
        staticLibItem->setText(1, QString::fromStdString(Utils::VersionToString(staticLib.version)));
    }

    // load resources
    std::vector<XexResourceFileEntry> resources = xex->GetResourceFileInfo();
    for (size_t i = 0; i < resources.size(); i++)
    {
        XexResourceFileEntry resourceEntry = resources.at(i);

        QTreeWidgetItem *resourceItem = new QTreeWidgetItem(ui->treResources);
        resourceItem->setText(0, QString::fromStdString(resourceEntry.name));
        resourceItem->setText(1, QString::fromStdString(ByteSizeToString(resourceEntry.size)));
    }

    // load executable information
    AddExecutableProperty("Image Base Address", xex->GetImageBaseAddress());
    AddExecutableProperty("EntryPoint", xex->GetEntryPoint());
    AddExecutableProperty("Original Base Address", xex->GetOriginalBaseAddress());
    AddExecutableProperty("Default Stack Size", xex->GetDefaultStackSize());
    AddExecutableProperty("Default File System Cache Size", xex->GetDefaultFileSystemCacheSize());
    AddExecutableProperty("Default Heap Size", xex->GetDefaultHeapSize());
    AddExecutableProperty("Title Workspace Size", xex->GetTitleWorkspaceSize());

    // load game regions
    ui->chkNorthAmerica->setChecked(xex->HasRegion(XexRegion::NorthAmerica));
    ui->chkJapan->setChecked(xex->HasRegion(XexRegion::Japan));
    ui->chkChina->setChecked(xex->HasRegion(XexRegion::China));
    ui->chkRestOfAsia->setChecked(xex->HasRegion(XexRegion::RestOfAsia));
    ui->chkAustraliaNewZealand->setChecked(xex->HasRegion(XexRegion::AustraliaNewZealand));
    ui->chkRestOfEurope->setChecked(xex->HasRegion(XexRegion::RestOfEurope));
    ui->chkRestOfWorld->setChecked(xex->HasRegion(XexRegion::RestOfWorld));

    // load the security info
    ui->lblImageSize->setText("0x" + QString::fromStdString(Utils::ConvertToHexString(xex->GetImageSize())));
    ui->lblLoadAddress->setText("0x" + QString::fromStdString(Utils::ConvertToHexString(xex->GetImageSize())));
    ui->lblMediaID->setText(QString::fromStdString(Utils::ConvertToHexString(xex->GetMediaID(), 0x10)));
    ui->lblKey->setText(QString::fromStdString(Utils::ConvertToHexString(xex->GetKey(), XEX_AES_BLOCK_SIZE)));
    ui->lblLANKey->setText(QString::fromStdString(Utils::ConvertToHexString(xex->GetLANKey(), 0x10)));

    // load the allowed media types
    const XexAllowedMediaType allowedMediaTypes = xex->GetAllowedMediaTypes();
    ui->chkHardDisk->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::HardDisk));
    ui->chkDVDX2->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::DVDX2));
    ui->chkDVDCD->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::DVDCD));
    ui->chkDVD5->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::DVD5));
    ui->chkDVD9->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::DVD9));
    ui->chkSystemFlash->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SystemFlash));
    ui->chkMemoryUnit->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::MemoryUnit));
    ui->chkMassStorageDevice->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::MassStorageDevice));
    ui->chkSMBFileSystem->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SMBFileSystem));
    ui->chkDirectFromRAM->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::DirectFromRAM));
    ui->chkSecureOpticalDevice->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SecureVirtualOpticalDevice));
    ui->chkWirelessNStorageDevice->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::WirelessNStorageDevice));
    ui->chkSystemExtendedPartition->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SystemExtendedPartition));
    ui->chkSystemAuxillaryPartition->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SystemAuxillaryPartition));
    ui->chkInsecurePackage->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::InsecurePackage));
    ui->chkSaveGamePackage->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::SaveGamePackage));
    ui->chkLocallySignedPackage->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::LocallySignedPackage));
    ui->chkLiveSignedPackage->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::LiveSignedPackage));
    ui->chkXboxPlatformPackage->setChecked(XboxInternals::HasFlag(allowedMediaTypes, XexAllowedMediaType::XboxPlatformPackage));

    // load the image flags
    const XexImageFlag imageFlags = xex->GetImageFlags();
    ui->chkXgd2MediaOnly->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::XGD2MediaOnly));
    ui->chkCardeaKey->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::CardeaKey));
    ui->chkXeikaKey->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::XeikaKey));
    ui->chkTitleUserMode->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::TitleUserMode));
    ui->chkSystemUserMode->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::SystemUserMode));
    ui->chkOrange0->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::Orange0));
    ui->chkOrange1->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::Orange1));
    ui->chkOrange2->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::Orange2));
    ui->chkIptvSignupApplication->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::IPTVSignupApplication));
    ui->chkIptvTitleApplication->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::IPTVTitleApplication));
    ui->chkKeyvaultPrivilegesRequired->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::KeyvaultPrivilegesRequired));
    ui->chkOnlineActivationRequired->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::OnlineActivationRequired));
    ui->chkPageSize4KB->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::PageSize4KB));
    ui->chkNoGameRegion->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::NoGameRegion));
    ui->chkRevocationCheckOptional->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::RevocationCheckOptional));
    ui->chkRevocationCheckRequired->setChecked(XboxInternals::HasFlag(imageFlags, XexImageFlag::RevocationCheckRequired));

    // load the box art
    boxArtRetriever = new BoxArtRetriever(this);
    connect(boxArtRetriever, SIGNAL(largeBoxArtRetrieved(QPixmap)), this, SLOT(onLargeBoxArtRetrieved(QPixmap)));

    u32 titleID = xex->GetTitleID();
    boxArtRetriever->FetchBoxArt(titleID, BoxArtSize::Large);

    // load the state
    ui->lblEncrypted->setText(QString::fromStdString(xex->GetEncryptionStateStr()));
    ui->lblCompressed->setText(QString::fromStdString(xex->GetCompressionStateStr()));

    // set up the context menu for the resources
    ui->treResources->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treResources, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(showContextMenu(QPoint)));
    
    } catch (const std::exception& e) {
        qDebug() << "Exception in XexDialog initialization:" << e.what();
        // Continue anyway - dialog can still display partial data
    } catch (...) {
        qDebug() << "Unknown exception in XexDialog initialization";
        // Continue anyway
    }
}

XexDialog::~XexDialog()
{
    delete ui;
}

void XexDialog::AddExecutableProperty(QString name, u32 value)
{
    if (value != 0)
        AddExecutableProperty(name, "0x" + QString::fromStdString(Utils::ConvertToHexString(value)));
}

void XexDialog::AddExecutableProperty(QString name, QString value)
{
    QTreeWidgetItem *property = new QTreeWidgetItem(ui->treExecutableInfo);
    property->setText(0, name);
    property->setText(1, value);
}

void XexDialog::on_pushButton_clicked()
{
    QString suggestedBaseFilePath = QtHelpers::DefaultLocation() + "/" + QString::fromStdString(xex->GetOriginalPEImageName());
    QString outBaseFilePath = QFileDialog::getSaveFileName(this, "Save the base file", suggestedBaseFilePath);

    if (outBaseFilePath.isEmpty())
        return;

    try
    {
        xex->ExtractBaseImageFile(outBaseFilePath.toStdString());
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::critical(this, "Error Extracting Base File", "An error occurred while extracting the base file.\n\n" +
                              QString::fromUtf8(error.what()));
    }
}

void XexDialog::onLargeBoxArtRetrieved(QPixmap boxArt)
{
    if (!boxArt.isNull())
        ui->imgBoxArt->setPixmap(boxArt);
}

void XexDialog::showContextMenu(QPoint point)
{
    QPoint globalPos = ui->treResources->mapToGlobal(point);
    QMenu contextMenu;

    if (ui->treResources->selectedItems().size() == 1)
        contextMenu.addAction(QPixmap(":/Images/extract.png"), "Extract");

    QAction *selectedItem = contextMenu.exec(globalPos);
    if (selectedItem == nullptr)
        return;

    if (selectedItem->text() == "Extract")
    {
        QString fileName = ui->treResources->selectedItems().at(0)->text(0);
        QString outPath = QFileDialog::getSaveFileName(this, "Choose a place to extract the file to", QtHelpers::DefaultLocation() + "/" + fileName);
        if (!outPath.isEmpty())
        {
            try
            {
                xex->ExtractResource(fileName.toStdString(), outPath.toStdString());
            }
            catch (const XboxInternals::Error &error)
            {
                QMessageBox::critical(this, "Extracting Error", "An error occurred while extracted a file.\n\n" +
                                      QString::fromUtf8(error.what()));
            }
        }
    }
}
