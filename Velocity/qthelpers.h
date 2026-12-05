#pragma once

// qt
#include <QString>
#include <QFile>
#include <QFileDialog>
#include <QDesktopServices>
#include <QCoreApplication>
#include <QLabel>
#include <QPushButton>
#include <QFont>
#include <QComboBox>
#include <QLineEdit>
#include <QTreeWidget>
#include <QPlainTextEdit>
#include <QHeaderView>
#include <QCheckBox>
#include <QProgressBar>
#include <QMdiArea>
#include <QMessageBox>

#include <exception>
#include <optional>
#include <utility>

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/XContentHeader.h>
#include <QStandardPaths>
#include <QStringList>

#include <vector>

// other
#include <XboxInternals/Types.h>
#include <XboxInternals/Stfs/StfsConstants.h>

enum class VelocityDropAction
{
    OpenInPackageViewer,
    RehashAndResign,
    OpenInProfileEditor
};

class QtHelpers
{
public:
    static QString ByteArrayToString(u8 *buffer, u32 len, bool spacesBetween);

    static QString ByteArrayToHexQString(u8 *buffer, u32 len);

    // The value of hex digits (a "0x" is dropped). Throws XboxInternals::Error
    // when the text is no hex number or does not fit 32 bits.
    static u32 ParseHexString(QString string);

    // The value of the hex digits in text (a "0x" is dropped), or nullopt when
    // text is no hex number or its value does not fit T. Use this for fields
    // the user edits, so a value too large for the field is reported instead
    // of being cut to its low bits.
    template <typename T>
    static std::optional<T> ParseHexAs(QString text)
    {
        text.replace("0x", "");
        return ParseAs<T>(text, 16);
    }

    // The same for decimal digits.
    template <typename T>
    static std::optional<T> ParseDecimalAs(const QString &text)
    {
        return ParseAs<T>(text, 10);
    }

    static void ParseHexStringBuffer(QString bytes, u8 *outBuffer, int len);

    static QString DefaultLocation();

    // Report an exception that escaped C++ code into a UI handler: an
    // XboxInternals::Error from the backend or a std::exception from a
    // container (std::out_of_range and friends).
    static void ShowUnexpectedError(QWidget *parent, const std::exception &error);

    static bool VerifyHexString(QString str);

    static bool VerifyDecimalString(QString str);

    static bool VerifyHexStringBuffer(QString bytes);

    static std::string GetKVPath(XboxInternals::ConsoleType type, QWidget *parent = 0);

    // Asks for a keyvault and runs `resign` with it. Warns when nothing is
    // selected and shows an error when resigning fails, so a backend
    // exception can never escape into the Qt event loop.
    template <typename ResignFn>
    static bool ResignWithKV(XboxInternals::ConsoleType type, QWidget *parent, ResignFn &&resign)
    {
        const std::string kvPath = GetKVPath(type, parent);
        if (kvPath.empty())
        {
            QMessageBox::warning(parent, QObject::tr("No KeyVault"),
                    QObject::tr("No keyvault was selected, so the package was not resigned.\n\n"
                                "A console may refuse to load it."));
            return false;
        }

        try
        {
            resign(kvPath);
            return true;
        }
        catch (const XboxInternals::Error &error)
        {
            QMessageBox::critical(parent, QObject::tr("Resign Failed"),
                    QObject::tr("The package could not be resigned.\n\n%1")
                            .arg(QString::fromUtf8(error.what())));
        }
        catch (const std::exception &error)
        {
            QMessageBox::critical(parent, QObject::tr("Resign Failed"),
                    QObject::tr("The package could not be resigned.\n\n%1")
                            .arg(QString::fromUtf8(error.what())));
        }

        return false;
    }

    static bool ParseVersionString(QString version, XboxInternals::Version *out);

    static QString ExecutingDirectory();

    static QStringList StdStringArrayToQStringList(std::vector<std::string> strings);

    static void GenAdjustWidgetAppearanceToOS(QWidget *rootWidget);

    static void SearchTreeWidget(QTreeWidget *widget, QLineEdit *searchWidget, QString searchString);

    static void HideAllItems(QTreeWidgetItem *parent);

    static void ShowAllItems(QTreeWidgetItem *parent);

    static void CollapseAllChildren(QTreeWidgetItem *item);

    static void GetFileIcon(u32 magic, QString fileName, QIcon &icon, QTreeWidgetItem &item,
                            XboxInternals::FileSystem fileSystem = XboxInternals::FileSystem::STFS);

    static void AddSubWindow(QMdiArea *mdiArea, QWidget *widget);

    static void SetErrorStyle(QWidget *widget);

    static void ClearErrorStyle(QWidget *widget);

private:
    template <typename T>
    static std::optional<T> ParseAs(const QString &text, int base)
    {
        bool ok = false;
        const qulonglong value = text.trimmed().toULongLong(&ok, base);
        if (!ok || !std::in_range<T>(value))
            return std::nullopt;
        return static_cast<T>(value);
    }

    class SubWindowEvents : public QObject
    {
    public:
        SubWindowEvents(QObject* parent);

    protected:
        bool eventFilter(QObject *obj, QEvent *event) override;
    };
};
