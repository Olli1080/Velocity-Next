#include "licensingdatadialog.h"
#include "ui_licensingdatadialog.h"

using namespace XboxInternals;

LicenseTypeStruct licenseTypes[] =
{
    { "Unused", LicenseType::Unused },
    { "Unrestricted", LicenseType::Unrestricted },
    { "Console Profile", LicenseType::ConsoleProfileLicense },
    { "Windows Profile", LicenseType::WindowsProfileLicense },
    { "Console", LicenseType::ConsoleLicense },
    { "MediaFlags", LicenseType::MediaFlags },
    { "KeyVaultPrivileges", LicenseType::KeyVaultPrivileges },
    { "HyperVisorFlags", LicenseType::HyperVisorFlags },
    { "UserPrivileges", LicenseType::UserPrivileges },
};

LicensingDataDialog::LicensingDataDialog(QStatusBar *statusBar, LicenseEntry *entryTable,
        bool unlockable, QWidget *parent) :
    QDialog(parent), ui(new Ui::LicensingDataDialog), entryTable(entryTable), statusBar(statusBar)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);

    ui->tableWidget->horizontalHeader()->resizeSection(0, 125);

    ui->btnUnlock->setEnabled(unlockable);

    // load all the license entries
    for (u32 i = 0; i < 0x10; i++)
    {
        ui->tableWidget->insertRow(i);

        cmbxLicenseTypes[i] = new QComboBox(this);
        for (u32 x = 0; x < 9; x++)
        {
            cmbxLicenseTypes[i]->addItem(licenseTypes[x].name);
            if (entryTable[i].type == licenseTypes[x].value)
                cmbxLicenseTypes[i]->setCurrentIndex(x);
        }

        ui->tableWidget->setCellWidget(i, 0, cmbxLicenseTypes[i]);
        ui->tableWidget->setItem(i, 1, new QTableWidgetItem("0x" + QString::number(entryTable[i].data,
                16).toUpper()));
        ui->tableWidget->setItem(i, 2, new QTableWidgetItem("0x" + QString::number(entryTable[i].bits,
                16).toUpper()));
        ui->tableWidget->setItem(i, 3, new QTableWidgetItem("0x" + QString::number(entryTable[i].flags,
                16).toUpper()));
    }

    statusBar->showMessage("Licenses loaded successfully", 3000);
}

LicensingDataDialog::~LicensingDataDialog()
{
    delete ui;
}

void LicensingDataDialog::on_pushButton_clicked()
{
    // verify all the values; each has to fit its field in the entry
    struct Row { u64 data; u32 bits; u32 flags; };
    Row rows[0x10];
    for (int i = 0; i < 0x10; i++)
    {
        const std::optional<u64> licenseId = QtHelpers::ParseHexAs<u64>(ui->tableWidget->item(i, 1)->text());
        if (!licenseId)
        {
            QMessageBox::warning(this, "Invalid Value",
                    "The License ID in row " + QString::number(i + 1) + " must be at most 16 hexadecimal digits.\n");
            return;
        }
        const std::optional<u32> bits = QtHelpers::ParseHexAs<u32>(ui->tableWidget->item(i, 2)->text());
        if (!bits)
        {
            QMessageBox::warning(this, "Invalid Value",
                    "The Bits in row " + QString::number(i + 1) + " must be at most 8 hexadecimal digits.\n");
            return;
        }
        const std::optional<u32> flags = QtHelpers::ParseHexAs<u32>(ui->tableWidget->item(i, 3)->text());
        if (!flags)
        {
            QMessageBox::warning(this, "Invalid Value",
                    "The Flags in row " + QString::number(i + 1) + " must be at most 8 hexadecimal digits.\n");
            return;
        }
        rows[i] = {*licenseId, *bits, *flags};
    }

    // update all the license entries
    for (int i = 0; i < 0x10; i++)
    {
        entryTable[i].type = licenseTypes[cmbxLicenseTypes[i]->currentIndex()].value;
        entryTable[i].data = rows[i].data;
        entryTable[i].bits = rows[i].bits;
        entryTable[i].flags = rows[i].flags;
    }

    statusBar->showMessage("Licenses saved successfully", 3000);

    this->close();
}

void LicensingDataDialog::on_pushButton_2_clicked()
{
    this->close();
}

void LicensingDataDialog::on_btnUnlock_clicked()
{
    const QMessageBox::StandardButton btn = QMessageBox::question(this, "Continue?",
              "Content unlocked this way can only be used on a JTAG/RGH/Dev. If you try and play on a retail, it will show up as corrupt.\n\nAre you sure that you want to unlock this content?",
              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (btn != QMessageBox::Yes)
        return;

    entryTable[0].type = LicenseType::Unrestricted;
    entryTable[0].data = 0xFFFFFFFFFFFF;
    entryTable[0].bits = 1;

    cmbxLicenseTypes[0]->setCurrentIndex(1);
    ui->tableWidget->item(0, 1)->setText("0xFFFFFFFFFFFF");
    ui->tableWidget->item(0, 2)->setText("0x1");

    for (u32 i = 1; i < 0x10; i++)
    {
        entryTable[0].bits = 0;
        ui->tableWidget->item(i, 2)->setText("0x0");
    }
}



