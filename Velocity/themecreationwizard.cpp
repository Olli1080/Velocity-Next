#include "themecreationwizard.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Narrow.h>
#include "ui_themecreationwizard.h"

using namespace XboxInternals;

ThemeCreationWizard::ThemeCreationWizard(QStatusBar *statusBar, QWidget *parent) :
    QWizard(parent), ui(new Ui::ThemeCreationWizard), statusBar(statusBar), imagesLoaded(0),
    consoleType(ConsoleType::Retail)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

#ifdef __APPLE__
    ui->label_3->setText("<font size=3>" + ui->label_3->text() + "</font>");
    ui->label_5->setText("<font size=3>" + ui->label_5->text() + "</font>");
    ui->label_7->setText("<font size=3>" + ui->label_7->text() + "</font>");
    ui->lblSavePath->setText("<font size=3>" + ui->lblSavePath->text() + "</font>");
#elif _WIN32
    ui->label_3->setFont(QFont("MS Shell Dlg 2", 10));
#endif

    // populate the sphere color combobox
    for (u32 i = 0; i < 16; i++)
    {
        ui->cmbxSphereColor->insertItem(i, colorNames[i]);
        ui->cmbxSphereColor->setItemData(i, colors[i], Qt::DecorationRole);
    }

    connect(this, SIGNAL(currentIdChanged(int)), this, SLOT(onCurrentIdChanged(int)));
    connect(this, SIGNAL(finished(int)), this, SLOT(onFinished(int)));
}

ThemeCreationWizard::~ThemeCreationWizard()
{
    delete ui;
}

void ThemeCreationWizard::onFinished(int status)
{
    if (status == 0)
        return;
    try
    {
        const auto package = std::make_unique<StfsPackage>(ui->lblSavePath->text().toStdString(),
                StfsPackageFlags::Create);
        StfsPackage *theme = package.get();

        // create a new file
        theme->metaData->magic = Magic::CON;
        theme->metaData->certificate.ownerConsoleType = consoleType;
        theme->metaData->certificate.consoleTypeFlags = ConsoleTypeFlags{};

        theme->metaData->contentType = ContentType::Theme;
        theme->metaData->metaDataVersion = 2;
        theme->metaData->titleID = 0xFFFE07D1;
        theme->metaData->displayName = ui->txtName->text().toStdWString();

        theme->metaData->transferFlags = 0x40;

        // set gamerpicture
        QByteArray ba1;
        QBuffer buffer1(&ba1);
        buffer1.open(QIODevice::WriteOnly);
        ui->imgThumbnail->pixmap().save(&buffer1, "PNG");
    const auto *thumbStart = reinterpret_cast<const u8*>(ba1.constData());
    theme->metaData->thumbnailImage.assign(thumbStart, thumbStart + ba1.size());
    theme->metaData->thumbnailImageSize = static_cast<u32>(theme->metaData->thumbnailImage.size());

        // set title thumbnail image
        QByteArray ba2;
        QBuffer buffer2(&ba2);
        buffer2.open(QIODevice::WriteOnly);
        QPixmap(":/Images/defaultTitleImage.png").save(&buffer2, "PNG");
    const auto *titleThumbStart = reinterpret_cast<const u8*>(ba2.constData());
    theme->metaData->titleThumbnailImage.assign(titleThumbStart, titleThumbStart + ba2.size());
    theme->metaData->titleThumbnailImageSize = static_cast<u32>(theme->metaData->titleThumbnailImage.size());

        theme->metaData->WriteMetaData();
        theme->RebuildHashes();

        // inject the wallpapers
        injectImage(theme, &wallpaper1, "Wallpaper1");
        injectImage(theme, &wallpaper2, "Wallpaper2");
        injectImage(theme, &wallpaper3, "Wallpaper3");
        injectImage(theme, &wallpaper4, "Wallpaper4");

        // create the parameters.ini file
        QString paramsFilePath = QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
                "").replace("}", "").replace("-", "");
        QFile params(paramsFilePath);
        if (!params.open(QIODevice::Truncate | QIODevice::WriteOnly))
            throw XboxInternals::Error("Could not create the temporary parameters file: " +
                    paramsFilePath.toStdString());

        // Write the correct information to it
        QTextStream txtStream(&params);
        txtStream << "SphereColor=" << ui->cmbxSphereColor->currentIndex() <<
                  "\r\nAvatarLightingDirectional=0,0,0,0\r\nAvatarLightingAmbient=0\r\n";

        // close the file
        txtStream.flush();
        params.close();

        // inject the params file to the theme package
        theme->InjectFile(paramsFilePath.toStdString(), "parameters.ini");

        // create the dash style file
        QString dashStyleFilePath = QDir::tempPath() + "/" + QUuid::createUuid().toString().replace("{",
                "").replace("}", "").replace("-", "");
        FileIO ioD(dashStyleFilePath.toStdString(), true);
        ioD.Write(u32{0});
        ioD.Close();

        // inject the file
        theme->InjectFile(dashStyleFilePath.toStdString(), "DashStyle");

        // fix the package
        theme->RebuildHashes();
        QtHelpers::ResignWithKV(theme->metaData->certificate.ownerConsoleType, this,
                [theme](const std::string &kv) { theme->Resign(kv); });

        // delete the temp files
        QFile::remove(paramsFilePath);
        QFile::remove(dashStyleFilePath);

        statusBar->showMessage("Theme created successfully", 3000);
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::critical(this, "Error",
                "An error occurred while creating the theme.\n\n" + QString::fromUtf8(error.what()));
    }
}

void ThemeCreationWizard::injectImage(StfsPackage *theme, QImage *image, QString fileName)
{
    QByteArray ba;
    QBuffer buffer(&ba);
    buffer.open(QIODevice::WriteOnly);
    image->scaled(1280, 720).save(&buffer, "JPG");

    theme->InjectData(reinterpret_cast<u8*>(ba.data()), XboxInternals::Narrow<u32>(ba.length(), "The image"),
            fileName.toStdString());
}

void ThemeCreationWizard::onCurrentIdChanged(int index)
{
    switch (index)
    {
        case 2:
            button(QWizard::NextButton)->setEnabled(ui->txtName->text() != "");
            break;
        case 4:
            button(QWizard::NextButton)->setEnabled(imagesLoaded & 1);
            break;
        case 5:
            button(QWizard::NextButton)->setEnabled(imagesLoaded & 2);
            break;
        case 6:
            button(QWizard::NextButton)->setEnabled(imagesLoaded & 4);
            break;
        case 7:
            button(QWizard::NextButton)->setEnabled(imagesLoaded & 8);
            break;
        case 8:
            ui->lblSavePath->setText(QtHelpers::DefaultLocation().replace("\\",
                    "/") + "/" + ui->txtName->text());
            break;
    }
}

void ThemeCreationWizard::on_pushButton_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Choose a thumbnail image",
            QtHelpers::DefaultLocation(), "PNG File (*.png)");

    if (fileName == "")
        return;

    QPixmap thumbnail(fileName);

    if (thumbnail.isNull() || thumbnail.width() != 64 || thumbnail.height() != 64)
    {
        QMessageBox::warning(this, "Invalid Image", "Thumbnail must be a 64x64 PNG image.");
        return;
    }

    ui->imgThumbnail->setPixmap(thumbnail);
}

void ThemeCreationWizard::openWallpaper(QLabel *imageViewer, QImage *saveImage)
{
    QString fileName = QFileDialog::getOpenFileName(this, "Choose a wallpaper image",
            QtHelpers::DefaultLocation(), "Image Files (*.jpg *.jpeg *.png)");

    if (fileName == "")
        return;

    const QPixmap thumbnail(fileName);
    if (thumbnail.isNull())
    {
        QMessageBox::warning(this, "Invalid Image",
                "The requested image could not be loaded successfully.");
        return;
    }

    *saveImage = QImage(fileName);

    imageViewer->setPixmap(thumbnail);
    imageViewer->setScaledContents(true);
    // the image pages are 4 to 7, one bit each
    imagesLoaded = static_cast<u8>(imagesLoaded | (1 << (this->currentId() - 4)));
    button(QWizard::NextButton)->setEnabled(true);
}

void ThemeCreationWizard::on_pushButton_2_clicked()
{
    openWallpaper(ui->imgWallpaper1, &wallpaper1);
}

void ThemeCreationWizard::on_pushButton_3_clicked()
{
    openWallpaper(ui->imgWallpaper2, &wallpaper2);
}

void ThemeCreationWizard::on_pushButton_4_clicked()
{
    openWallpaper(ui->imgWallpaper3, &wallpaper3);
}

void ThemeCreationWizard::on_pushButton_5_clicked()
{
    openWallpaper(ui->imgWallpaper4, &wallpaper4);
}

void ThemeCreationWizard::on_txtName_textChanged(const QString & /* arg1 */)
{
    button(QWizard::NextButton)->setEnabled(ui->txtName->text() != "");
}

void ThemeCreationWizard::on_pushButton_6_clicked()
{
    QString filePath = QFileDialog::getOpenFileName(this, "Choose a place to save your theme",
            QtHelpers::DefaultLocation().replace("\\", "/") + "/" + ui->txtName->text());

    if (filePath == "")
        return;

    ui->lblSavePath->setText(filePath);
}

void ThemeCreationWizard::on_radioButton_clicked(bool checked)
{
    if (checked)
        consoleType = ConsoleType::Retail;
}

void ThemeCreationWizard::on_radioButton_2_clicked(bool checked)
{
    if (checked)
        consoleType = ConsoleType::DevKit;
}


