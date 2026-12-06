#include "fatxchainrepair.h"

#include <QMessageBox>

#include <exception>

using namespace XboxInternals;

bool ConfirmFatxChainRepair(QWidget *parent, FatxDrive &drive, FatxFileEntry &entry)
{
    const QString name = QString::fromStdString(entry.name);

    const QMessageBox::StandardButton answer = QMessageBox::question(parent, "Damaged File",
            "The cluster chain of \"" + name + "\" on the drive is damaged: it continues past the end of "
            "the file. Older versions of Velocity left this behind when a file was replaced with a "
            "smaller one.\n\n"
            "The file's data is intact. To change the file, its chain has to be cut at the end of the "
            "file. This changes the drive: only the link from the file's last cluster is rewritten, "
            "and no other file is touched.\n\n"
            "Repair the chain now?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return false;

    try
    {
        drive.RepairClusterChain(&entry);
        return true;
    }
    catch (const std::exception &error)
    {
        QMessageBox::critical(parent, "Damaged File",
                "The chain of \"" + name + "\" could not be repaired.\n\n" + QString::fromUtf8(error.what()));
    }
    catch (...)
    {
        QMessageBox::critical(parent, "Damaged File",
                "The chain of \"" + name + "\" could not be repaired.");
    }
    return false;
}
