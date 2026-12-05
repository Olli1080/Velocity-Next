#include "xdbfdialog.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Narrow.h>
#include "ui_xdbfdialog.h"
#include "DateTime.h"

#include <utility>
#include <vector>

using namespace XboxInternals;

XdbfDialog::XdbfDialog(QStatusBar *statusBar, std::unique_ptr<GpdBase> gpdIn, bool *modified, QWidget *parent) :
    QDialog(parent), ui(new Ui::XdbfDialog), gpd(std::move(gpdIn)), modified(modified), statusBar(statusBar)
{
    ui->setupUi(this);
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->treeWidget->header()->resizeSection(0, 260);

    loadEntries();

    // display the gpd name
    for (u32 i = 0; i < gpd->strings.size(); i++)
        if (gpd->strings.at(i).entry.id == SettingIDs::TitleInformation)
        {
            if (gpd->strings.at(i).ws != L"")
                setWindowTitle("Xdbf Viewer - " + QString::fromStdWString(gpd->strings.at(i).ws));
            break;
        }

    ui->treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeWidget, SIGNAL(customContextMenuRequested(QPoint)), this,
            SLOT(showContextMenu(QPoint)));
}

void XdbfDialog::addEntriesToTable(std::vector<XdbfEntry> entries, QString type)
{
    for (u32 i = 0; i < entries.size(); i++)
    {
        // create an item
        QTreeWidgetItem *item = new QTreeWidgetItem(ui->treeWidget);
        item->setText(0, QString::fromStdString(XdbfHelpers::IDtoString(entries.at(i).id)));
        item->setText(1, "0x" + QString::number(gpd->xdbf->GetRealAddress(entries.at(i).addressSpecifier),
                16).toUpper());
        item->setText(2, "0x" + QString::number(entries.at(i).length, 16).toUpper());
        item->setText(3, type);

        // add it to the table
        ui->treeWidget->insertTopLevelItem(ui->treeWidget->topLevelItemCount(), item);
    }
}

void XdbfDialog::loadEntries()
{
    // dispay all the entries
    addEntriesToTable(gpd->xdbf->achievements.entries, "Achievement");
    addEntriesToTable(gpd->xdbf->images, "Image");
    addEntriesToTable(gpd->xdbf->settings.entries, "Setting");
    addEntriesToTable(gpd->xdbf->titlesPlayed.entries, "Title");
    addEntriesToTable(gpd->xdbf->strings, "String");
    addEntriesToTable(gpd->xdbf->avatarAwards.entries, "Avatar Award");
}

void XdbfDialog::showContextMenu(QPoint p)
{
    if (ui->treeWidget->selectedItems().count() < 1)
        return;

    QPoint globalPos = ui->treeWidget->mapToGlobal(p);
    QMenu contextMenu;

    contextMenu.addAction(QPixmap(":/Images/extract.png"), "Extract Selected");
    if (ui->treeWidget->selectedItems().count() == 1)
        contextMenu.addAction(QPixmap(":/Images/replace.png"), "Replace Entry");
    contextMenu.addSeparator();
    contextMenu.addAction(QPixmap(":/Images/convert.png"), "Address Converter");
    contextMenu.addSeparator();
    contextMenu.addAction(QPixmap(":/Images/clean.png"), "Clean");

    QAction *selectedItem = contextMenu.exec(globalPos);

    if (selectedItem == nullptr)
        return;
    else if (selectedItem->text() == "Extract Selected")
    {
        QList<QTreeWidgetItem*> items = ui->treeWidget->selectedItems();

        // get the out path
        QString path;
        if (items.count() > 1)
            path = QFileDialog::getExistingDirectory(this, "Extract Directory",
                    QtHelpers::DefaultLocation()) + "/";
        else
            path = QFileDialog::getSaveFileName(this, "Choose a place to extract the entry",
                    QtHelpers::DefaultLocation() + "/" + ui->treeWidget->currentItem()->text(0));

        if (path == "" || path == "\\")
            return;

        try
        {
            for (int i = 0; i < items.count(); i++)
            {
                int index = -1;
                for (int x = 0; x < ui->treeWidget->topLevelItemCount(); x++)
                    if (ui->treeWidget->topLevelItem(x) == items.at(i))
                    {
                        index = x;
                        break;
                    }

                const std::optional<Entry> mapped = indexToEntry(index);
                if (!mapped)
                    continue;

                const Entry &e = *mapped;
                XdbfEntry xentry;

                // get the xdbf entry
                if (e.type == EntryType::Achievement)
                    xentry = gpd->xdbf->achievements.entries.at(e.index);
                else if (e.type == EntryType::Image)
                    xentry = gpd->xdbf->images.at(e.index);
                else if (e.type == EntryType::Setting)
                    xentry = gpd->xdbf->settings.entries.at(e.index);
                else if (e.type == EntryType::Title)
                    xentry = gpd->xdbf->titlesPlayed.entries.at(e.index);
                else if (e.type == EntryType::String)
                    xentry = gpd->xdbf->strings.at(e.index);
                else if (e.type == EntryType::AvatarAward)
                    xentry = gpd->xdbf->avatarAwards.entries.at(e.index);

                // extract the entry into memory
                std::vector<u8> entryBuff(xentry.length);
                gpd->xdbf->ExtractEntry(xentry, entryBuff.empty() ? nullptr : entryBuff.data());

                QString outPath = path;
                if (items.count() > 1)
                    outPath += items.at(i)->text(0);

                // Write the data to a file
                FileIO io(outPath.toStdString(), true);
                io.Write(entryBuff.empty() ? nullptr : entryBuff.data(), static_cast<u32>(entryBuff.size()));
                io.Close();
            }

            statusBar->showMessage("Selected entries extracted successfully", 3000);
        }
        catch (const XboxInternals::Error &error)
        {
            QMessageBox::critical(this, "Error",
                    "An error occurred while extracting.\n\n" + QString::fromUtf8(error.what()));
        }
    }
    else if (selectedItem->text() == "Replace Entry")
    {
        QString entryPath = QFileDialog::getOpenFileName(this, "Open the entry to replace the current with",
                QtHelpers::DefaultLocation() + "/" + ui->treeWidget->currentItem()->text(0));

        if (entryPath == "")
            return;

        try
        {
            const std::optional<Entry> mapped =
                    indexToEntry(ui->treeWidget->currentIndex().row());
            if (!mapped)
            {
                QMessageBox::warning(this, "Replace Entry",
                        "This row does not map to an entry in the GPD.");
                return;
            }

            const Entry &e = *mapped;
            XdbfEntry xentry;

            // get the xdbf entry
            if (e.type == EntryType::Achievement)
                xentry = gpd->xdbf->achievements.entries.at(e.index);
            else if (e.type == EntryType::Image)
                xentry = gpd->xdbf->images.at(e.index);
            else if (e.type == EntryType::Setting)
                xentry = gpd->xdbf->settings.entries.at(e.index);
            else if (e.type == EntryType::Title)
                xentry = gpd->xdbf->titlesPlayed.entries.at(e.index);
            else if (e.type == EntryType::String)
                xentry = gpd->xdbf->strings.at(e.index);
            else if (e.type == EntryType::AvatarAward)
                xentry = gpd->xdbf->avatarAwards.entries.at(e.index);

            // open the file and get the length
            FileIO io(entryPath.toStdString());
            // an entry's length is 32 bits
            const u32 fileLen = XboxInternals::Narrow<u32>(io.Length(), "The entry file");

            // allocate enough memory for the buffer
            std::vector<u8> entryBuff(fileLen);

            // read in the file
            io.SetPosition(0);
            io.ReadBytes(entryBuff.empty() ? nullptr : entryBuff.data(), fileLen);

            xentry.length = fileLen;
            gpd->xdbf->ReWriteEntry(xentry, entryBuff.empty() ? nullptr : entryBuff.data());

            io.Close();
            if (modified != nullptr)
                *modified = true;

            // get the xdbf entry again so we can update the UI
            if (e.type == EntryType::Achievement)
                xentry = gpd->xdbf->achievements.entries.at(e.index);
            else if (e.type == EntryType::Image)
                xentry = gpd->xdbf->images.at(e.index);
            else if (e.type == EntryType::Setting)
                xentry = gpd->xdbf->settings.entries.at(e.index);
            else if (e.type == EntryType::Title)
                xentry = gpd->xdbf->titlesPlayed.entries.at(e.index);
            else if (e.type == EntryType::String)
                xentry = gpd->xdbf->strings.at(e.index);
            else if (e.type == EntryType::AvatarAward)
                xentry = gpd->xdbf->avatarAwards.entries.at(e.index);

            // update the entry in the UI
            QTreeWidgetItem *item = ui->treeWidget->selectedItems().at(0);
            item->setText(1, "0x" + QString::number(gpd->xdbf->GetRealAddress(xentry.addressSpecifier),
                    16).toUpper());
            item->setText(2, "0x" + QString::number(xentry.length, 16).toUpper());

            statusBar->showMessage("Entry replaced successfully", 3000);
        }
        catch (const XboxInternals::Error &error)
        {
            QMessageBox::critical(this, "Error",
                    "An error occurred while replacing.\n\n" + QString::fromUtf8(error.what()));
        }
    }
    else if (selectedItem->text() == "Address Converter")
    {
        AddressConverterDialog *dialog = new AddressConverterDialog(gpd->xdbf.get(), this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
    else if (selectedItem->text() == "Clean")
    {
        const QMessageBox::StandardButton btn = QMessageBox::question(this, "Continue?",
                  "Cleaning the Gpd will remove all of the unused memory that is in the file. This could potentially reduce the size of the Gpd.\n\nDo you want to continue?",
                  QMessageBox::Yes | QMessageBox::No);

        if (btn != QMessageBox::Yes)
            return;

        // clean the Gpd
        try
        {
            gpd->xdbf->Clean();
        }
        catch (const XboxInternals::Error &error)
        {
            QMessageBox::critical(this, "Clean Error",
                    "An error occurred while cleaning the Gpd.\n\n" + QString::fromUtf8(error.what()));
            return;
        }
        catch (const std::exception &exception)
        {
            QtHelpers::ShowUnexpectedError(this, exception);
        }
        // reload the listing
        ui->treeWidget->clear();
        loadEntries();
        if (modified != nullptr)
            *modified = true;

        statusBar->showMessage("Cleaned Gpd successfully", 3000);
    }

}

XdbfDialog::~XdbfDialog()
{
    if (gpd)
        gpd->Close();
    delete ui;
}

std::optional<Entry> XdbfDialog::indexToEntry(u32 index)
{
    // The tree lists the entry tables in this order; walk them until the row
    // falls inside one.
    const std::pair<size_t, EntryType> tables[] = {
        {gpd->xdbf->achievements.entries.size(), EntryType::Achievement},
        {gpd->xdbf->images.size(), EntryType::Image},
        {gpd->xdbf->settings.entries.size(), EntryType::Setting},
        {gpd->xdbf->titlesPlayed.entries.size(), EntryType::Title},
        {gpd->xdbf->strings.size(), EntryType::String},
        {gpd->xdbf->avatarAwards.entries.size(), EntryType::AvatarAward},
    };

    u32 offset = index;
    for (const auto &[size, type] : tables)
    {
        if (offset < size)
        {
            Entry toReturn;
            toReturn.index = offset;
            toReturn.type = type;
            return toReturn;
        }
        offset -= static_cast<u32>(size);    // size <= offset, so it fits a u32
    }

    // The row does not map onto any backend entry (stale tree, header row,
    // or an invalid index), so do not hand callers a default-constructed
    // entry that they would index vectors with.
    return std::nullopt;
}

void XdbfDialog::on_treeWidget_doubleClicked(const QModelIndex &index)
{
    const std::optional<Entry> mapped = indexToEntry(index.row());
    if (!mapped)
    {
        statusBar->showMessage("Cannot view this type of entry", 3000);
        return;
    }

    const Entry &e = *mapped;
    switch (e.type)
    {
        case EntryType::String:
        {
            QString str = QString::fromStdWString(gpd->strings.at(e.index).ws);
            if (str.trimmed() != "")
                QMessageBox::about(this, "Setting",
                        "<html><center><h3>Unicode String</h3><br />" + str + "</center></html>");
            else
                QMessageBox::about(this, "Setting",
                        "<html><center><h3>Unicode String</h3><br /><i>Empty</i></center></html>");
            break;
        }
        case EntryType::Setting:
        {
            SettingEntry setting = gpd->settings.at(e.index);

            switch (setting.type)
            {
                case SettingEntryType::Int32:
                    QMessageBox::about(this, "Setting",
                            "<html><center><h3>Int32 Setting</h3><br />" + QString::number(setting.int32) + "</center></html>");
                    break;
                case SettingEntryType::Int64:
                    QMessageBox::about(this, "Setting",
                            "<html><center><h3>Int64 Setting</h3><br />" + QString::number(setting.int64) + "</center></html>");
                    break;
                case SettingEntryType::Float:
                    QMessageBox::about(this, "Setting",
                            "<html><center><h3>Float Setting</h3><br />" + QString::number(setting.floatData) +
                            "</center></html>");
                    break;
                case SettingEntryType::Double:
                    QMessageBox::about(this, "Setting",
                            "<html><center><h3>Double Setting</h3><br />" + QString::number(setting.doubleData) +
                            "</center></html>");
                    break;
                case SettingEntryType::UnicodeString:
                {
                    QString str = QString::fromStdWString(setting.str);
                    if (str.trimmed() != "")
                        QMessageBox::about(this, "Setting",
                                "<html><center><h3>String Setting</h3><br />" + str + "</center></html>");
                    else
                        QMessageBox::about(this, "Setting",
                                "<html><center><h3>String Setting</h3><br /><i>Empty</i></center></html>");
                    break;
                }
                case SettingEntryType::TimeStamp:
                    QMessageBox::about(this, "Setting",
                            "<html><center><h3>Timestamp Setting</h3><br />" + ToQDateTime(setting.timeStamp).toString() + "</center></html>");
                    break;
                default:
                    statusBar->showMessage("Cannot view this type of entry", 3000);
                    break;
            }
            break;
        }
        case EntryType::Image:
        {
            const auto &imageEntry = gpd->images.at(e.index);
            QByteArray imageBuff(reinterpret_cast<const char*>(imageEntry.image.data()),
                                 static_cast<int>(imageEntry.length));

            ImageDialog *dialog = new ImageDialog(QImage::fromData(imageBuff), "", this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->show();
            break;
        }
        default:
            statusBar->showMessage("Cannot view this type of entry", 3000);
            break;
    }
}


