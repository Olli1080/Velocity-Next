#include "qthelpers.h"

#include <QFileInfo>

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include "content/ContentType.h"

#include <cctype>

QString QtHelpers::ByteArrayToString(u8 *buffer, u32 len, bool spacesBetween)
{
    if (spacesBetween)
    {
        QString builder = "";
        for (u32 i = 0; i < len; i++)
            builder += QString("%1").arg(buffer[i], 2, 16, QChar('0')).toUpper() + " ";
        return builder;
    }
    else
    {
        QString builder = "";
        for (u32 i = 0; i < len; i++)
            builder += QString("%1").arg(buffer[i], 2, 16, QChar('0')).toUpper();
        return builder;
    }
}

QString QtHelpers::ByteArrayToHexQString(u8 *buffer, u32 len)
{
    QString result = "";
    for (u32 i = 0; i < len; i++)
        result += QString("%1").arg(buffer[i], 2, 16, QChar('0')).toUpper();
    return result;
}

u32 QtHelpers::ParseHexString(QString string)
{
    const std::optional<u32> value = ParseHexAs<u32>(string);
    if (!value)
        throw XboxInternals::Error("\"" + string.toStdString() + "\" is not a 32-bit hexadecimal value.");
    return *value;
}

void QtHelpers::ParseHexStringBuffer(QString bytes, u8 *outBuffer, int len)
{
    bytes = bytes.trimmed().replace(" ", "");

    if (len != (bytes.length() / 2))
        throw XboxInternals::Error("QT: Error converting hex string to byte array, length mismatch.\n");

    for (int i = 0; i < len; i++)
    {
        QString temp = bytes.mid(i * 2, 2);
        bool ok = false;
        const uint value = temp.toUInt(&ok, 16);
        if (!ok)
            throw XboxInternals::Error("QT: Error converting hex string to byte array, \"" +
                    temp.toStdString() + "\" is not hexadecimal.\n");
        outBuffer[i] = static_cast<u8>(value);     // two hex digits
    }
}

void QtHelpers::ShowUnexpectedError(QWidget *parent, const std::exception &error)
{
    QMessageBox::critical(parent, "Unexpected Error",
            "The operation failed unexpectedly.\n\n" + QString::fromUtf8(error.what()));
}

QString QtHelpers::DefaultLocation()
{
#if QT_VERSION >= 0x050000
    QString defaultLocation = QStandardPaths::standardLocations(QStandardPaths::HomeLocation).at(0);
#else
    QString defaultLocation = QDesktopServices::storageLocation(QDesktopServices::HomeLocation);
#endif

    return defaultLocation.replace("\\", "/");
}

bool QtHelpers::VerifyHexStringBuffer(QString bytes)
{
    return VerifyHexString(bytes.replace(" ", ""));
}

bool QtHelpers::VerifyHexString(QString str)
{
    str = str.replace("0x", "");
    for (int i = 0; i < str.length(); i++)
        if (!isxdigit(str.at(i).toLatin1()))
            return false;
    return true;
}

#include <QDebug>

using namespace XboxInternals;

std::string QtHelpers::GetKVPath(ConsoleType type, QWidget *parent)
{
    std::string kvName = ExecutingDirectory().toStdString() + "KV_";
    if (type == ConsoleType::Retail)
        kvName += "R.bin";
    else
        kvName += "D.bin";

    const auto isKeyvault = [](const QString &path)
    {
        const QFileInfo info(path);
        if (!info.isFile() || !info.isReadable())
            return false;

        // Single source of truth for the accepted keyvault sizes.
        try
        {
            XContentHeader::KeyvaultOffsetShift(static_cast<u64>(info.size()));
            return true;
        }
        catch (...)
        {
            return false;
        }
    };

    const QString bundledKv = QString::fromStdString(kvName);
    if (!isKeyvault(bundledKv))
    {
        // A bundled file with the wrong size is not a keyvault; say so instead
        // of handing it to the resigner, which would fail halfway through.
        if (QFile::exists(bundledKv))
        {
            QMessageBox::warning(parent, QObject::tr("Invalid KeyVault"),
                    QObject::tr("%1 exists but is not a keyvault "
                                "(expected 0x4000 or 0x3FF0 bytes).\n\n"
                                "Select a keyvault file instead.").arg(bundledKv));
        }

        QFileDialog dialog(parent, QObject::tr("Select KeyVault"), DefaultLocation() + "/KV.bin");
        dialog.setFileMode(QFileDialog::ExistingFile);
        dialog.setViewMode(QFileDialog::Detail);
        dialog.setWindowModality(Qt::ApplicationModal);
        dialog.setNameFilter(QObject::tr("KeyVault (*.bin);;All files (*)"));

        if (dialog.exec() != QFileDialog::Accepted || dialog.selectedFiles().isEmpty())
            return std::string();

        const QString selected = dialog.selectedFiles().at(0);
        if (!isKeyvault(selected))
        {
            QMessageBox::critical(parent, QObject::tr("Invalid KeyVault"),
                    QObject::tr("%1 is not a keyvault "
                                "(expected 0x4000 or 0x3FF0 bytes).").arg(selected));
            return std::string();
        }

        return selected.toStdString();
    }

    return kvName;
}

bool QtHelpers::VerifyDecimalString(QString str)
{
    for (int i = 0; i< str.length(); i++)
        if (!str.at(i).isDigit())
            return false;
    return true;
}

bool QtHelpers::ParseVersionString(QString version, Version *out)
{
    QStringList segs = version.split('.');

    if (segs.length() != 4)
        return false;

    bool ok;
    out->major = segs.at(0).toUShort(&ok);
    if (!ok)
        return false;

    out->minor = segs.at(1).toUShort(&ok);
    if (!ok)
        return false;

    out->build = segs.at(2).toUShort(&ok);
    if (!ok)
        return false;

    out->revision = segs.at(3).toUShort(&ok);
    if (!ok)
        return false;

    if (out->major > 15)
        return false;
    if (out->minor > 15)
        return false;
    /*
        if (out->build > 0xFFFF)
            return false;
    */
    if (out->revision > 0xFF)
        return false;

    return true;
}

QString QtHelpers::ExecutingDirectory()
{
    return QCoreApplication::applicationDirPath() + "/";
}

void QtHelpers::GenAdjustWidgetAppearanceToOS(QWidget *rootWidget)
{
    if (rootWidget == nullptr)
        return;

    QObject *child = nullptr;
    QObjectList Containers;
    QObject *container  = nullptr;
    QStringList DoNotAffect;

    // Make an exception list (Objects not to be affected)
    DoNotAffect.append("aboutTitleLabel");     // about Dialog
    DoNotAffect.append("aboutVersionLabel");   // about Dialog
    DoNotAffect.append("aboutCopyrightLabel"); // about Dialog
    DoNotAffect.append("aboutUrlLabel");       // about Dialog
    DoNotAffect.append("aboutLicenseLabel");   // about Dialog

    // Set sizes according to OS:
#ifdef __APPLE__
    int ButtonHeight = 35;
    int cmbxHeight = 30;
    QFont cntrlFont("Myriad Pro", 14);
    QFont txtFont("Myriad Pro", 14);
#elif _WIN32
    int ButtonHeight = 24;
    int cmbxHeight = 20;
    QFont cntrlFont("MS Shell Dlg 2", 8);
    QFont txtFont("MS Shell Dlg 2", 8);
#else
    int ButtonHeight = 24;
    int cmbxHeight = 24;
    QFont cntrlFont("Ubuntu Condensed", 10);
    QFont txtFont("Ubuntu", 10);
#endif

    // Append root to containers
    Containers.append(rootWidget);
    while (!Containers.isEmpty())
    {
        container = Containers.takeFirst();
        if (container != nullptr)
        {
            for (int ChIdx=0; ChIdx < container->children().size(); ChIdx++)
            {
                child = container->children()[ChIdx];
                if (!child->isWidgetType() || DoNotAffect.contains(child->objectName()))
                    continue;
                // Append containers to Stack for recursion
                if (child->children().size() > 0)
                    Containers.append(child);
                else
                {
                    // Cast child object to button and label
                    // (if the object is not of the correct type, it will be nullptr)
                    QPushButton *button = qobject_cast<QPushButton *>(child);
                    QLabel *label = qobject_cast<QLabel *>(child);
                    QComboBox *cmbx = qobject_cast<QComboBox *>(child);
                    QLineEdit *ln = qobject_cast<QLineEdit *>(child);
                    QTreeWidget *tree = qobject_cast<QTreeWidget *>(child);
                    QPlainTextEdit *plain = qobject_cast<QPlainTextEdit *>(child);
                    QCheckBox *check = qobject_cast<QCheckBox *>(child);
                    QProgressBar *progress = qobject_cast<QProgressBar *>(child);
                    if (button != nullptr)
                    {
                        button->setMinimumHeight(ButtonHeight); // Win
                        button->setMaximumHeight(ButtonHeight); // Win
                        button->setFont(cntrlFont);
                    }
                    else if (cmbx != nullptr)
                    {
                        cmbx->setFont(cntrlFont);
                        cmbx->setMaximumHeight(cmbxHeight);
                    }
                    else if (label != nullptr)
                        label->setFont(txtFont);
                    else if (ln != nullptr)
                        ln->setFont(txtFont);
                    else if (tree != nullptr)
                    {
                        tree->header()->setFont(txtFont);
                    }
                    else if (plain != nullptr)
                        plain->setFont(txtFont);
                    else if (check != nullptr)
                        check->setFont(txtFont);
                    else if (progress != nullptr)
                        progress->setMinimumHeight(20);
                }
            }
        }
    }
}


void QtHelpers::SearchTreeWidget(QTreeWidget *widget, QLineEdit *searchWidget, QString searchString)
{
    QList<QTreeWidgetItem*> itemsMatched = widget->findItems(searchWidget->text(),
            Qt::MatchContains | Qt::MatchRecursive);

    for (int i = 0; i < widget->topLevelItemCount(); i++)
        QtHelpers::HideAllItems(widget->topLevelItem(i));

    if (itemsMatched.count() == 0 || searchString == "")
    {
        QtHelpers::SetErrorStyle(searchWidget);
        for (int i = 0; i < widget->topLevelItemCount(); i++)
        {
            QtHelpers::ShowAllItems(widget->topLevelItem(i));
            QtHelpers::CollapseAllChildren(widget->topLevelItem(i));
        }
        return;
    }

    QtHelpers::ClearErrorStyle(searchWidget);
    // add all the matched ones to the list
    for (int i = 0; i < itemsMatched.count(); i++)
    {
        // show all the item's parents
        QTreeWidgetItem *parent = itemsMatched.at(i)->parent();
        while (parent != nullptr)
        {
            parent->setHidden(false);
            parent->setExpanded(true);
            parent = parent->parent();
        }

        // show the item itself
        itemsMatched.at(i)->setHidden(false);
    }
}

void QtHelpers::HideAllItems(QTreeWidgetItem *parent)
{
    for (int i = 0; i < parent->childCount(); i++)
    {
        if (parent->child(i)->childCount() != 0)
            QtHelpers::HideAllItems(parent->child(i));
        parent->child(i)->setHidden(true);
    }
    parent->setHidden(true);
}

void QtHelpers::ShowAllItems(QTreeWidgetItem *parent)
{
    for (int i = 0; i < parent->childCount(); i++)
    {
        if (parent->child(i)->childCount() != 0)
            QtHelpers::HideAllItems(parent->child(i));
        parent->child(i)->setHidden(false);
    }
    parent->setHidden(false);
}

void QtHelpers::CollapseAllChildren(QTreeWidgetItem *item)
{
    item->setExpanded(false);

    // collapse all children
    for (int i = 0; i < item->childCount(); i++)
        QtHelpers::CollapseAllChildren(item->child(i));
}

void QtHelpers::GetFileIcon(u32 magic, QString fileName, QIcon &icon, QTreeWidgetItem &item,
                            FileSystem fileSystem)
{
    using Content::ContentType;

    const ContentType type = Content::Detect(magic, fileName, fileSystem);
    item.setData(1, Qt::UserRole, Content::Key(type));

    switch (type)
    {
        case ContentType::Stfs:
        case ContentType::Svod:
            icon = QIcon(":/Images/PackageFileIcon.png");
            break;
        case ContentType::Pec:
            icon = QIcon(":/Images/PecFileIcon.png");
            break;
        case ContentType::Xdbf:
            icon = QIcon(":/Images/GpdFileIcon.png");
            break;
        case ContentType::Strb:
            icon = QIcon(":/Images/StrbFileIcon.png");
            break;
        case ContentType::Xex:
            icon = QIcon(":/Images/XEXFileIcon.png");
            break;
        case ContentType::Image:
            icon = QIcon(":/Images/ImageFileIcon.png");
            break;
        default:
            icon = QIcon(fileName == "Account" ? ":/Images/AccountFileIcon.png"
                                               : ":/Images/DefaultFileIcon.png");
            break;
    }
}

void QtHelpers::AddSubWindow(QMdiArea *mdiArea, QWidget *widget)
{
    widget->installEventFilter(new SubWindowEvents(widget));
    mdiArea->addSubWindow(widget);
}

QtHelpers::SubWindowEvents::SubWindowEvents([[maybe_unused]] QObject *parent)
{
}

bool QtHelpers::SubWindowEvents::eventFilter(QObject *obj, QEvent *event)
{
    QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);

    if (event->type() == QEvent::KeyPress && keyEvent->key() == Qt::Key_Escape)
    {
        return true;
    }

    return QObject::eventFilter(obj, event);
}

void QtHelpers::SetErrorStyle(QWidget *widget)
{
    // Use theme-aware error styling
    // Instead of hardcoded red, use a stylesheet that works in both light and dark modes
    QPalette palette = widget->palette();
    bool isDark = (palette.color(QPalette::Window).lightness() < 128);
    
    if (isDark) {
        // Dark mode: use light red
        widget->setStyleSheet("color: rgb(255, 120, 120);");
    } else {
        // Light mode: use darker red for better contrast
        widget->setStyleSheet("color: rgb(200, 0, 0);");
    }
}

void QtHelpers::ClearErrorStyle(QWidget *widget)
{
    // Clear the stylesheet to revert to theme colors
    widget->setStyleSheet("");
}

QStringList QtHelpers::StdStringArrayToQStringList(std::vector<std::string> strings)
{
    QStringList list;
    for (const auto &value : strings)
        list.push_back(QString::fromStdString(value));
    return list;
}


