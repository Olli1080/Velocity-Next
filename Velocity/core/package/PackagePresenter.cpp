#include "package/PackagePresenter.h"

#include "UserPrompt.h"
#include "package/PackageSummary.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <algorithm>
#include <exception>

using namespace XboxInternals;

namespace PackageEditing
{

namespace
{
    QString Describe(std::exception_ptr error)
    {
        try
        {
            std::rethrow_exception(error);
        }
        catch (const XboxInternals::Error &message)
        {
            return QString::fromUtf8(message.what());
        }
        catch (const std::exception &e)
        {
            return QString::fromUtf8(e.what());
        }
        catch (...)
        {
            return "Unknown error.";
        }
    }

    QString Hex(u32 value)
    {
        return "0x" + QString::number(value, 16).toUpper();
    }
}

PackagePresenter::PackagePresenter(IPackageView &view, IUserPrompt &prompt, StfsPackage &package) :
    view(view), prompt(prompt), package(package)
{
}

void PackagePresenter::load()
{
    refreshHeader();
    files = package.GetFileListing();
    view.showEntries(rows(ReadTree(files)));
}

void PackagePresenter::reload()
{
    try
    {
        files = package.GetFileListing(true);
    }
    catch (...)
    {
        prompt.showWarning("Refresh Error", "Failed to refresh package view.\n\n" + Describe(std::current_exception()));
        return;
    }
    view.showEntries(rows(ReadTree(files)));
}

void PackagePresenter::refreshHeader()
{
    const PackageSummary summary = ReadSummary(package);

    PackageHeader header;
    header.pec = summary.pec;
    if (!summary.pec)
    {
        header.magic = Hex(summary.magic) + " (" + QString::fromStdString(summary.magicName) + ")";
        header.displayName = QString::fromStdWString(summary.displayName);
        header.type = QString::fromStdString(summary.contentType);
        header.titleId = QString::number(summary.titleId, 16).toUpper();
        header.profileId = QString::fromStdString(summary.profileId);
        header.deviceId = QString::fromStdString(summary.deviceId);
        header.thumbnail = QByteArray(reinterpret_cast<const char *>(summary.thumbnail.data()),
                static_cast<qsizetype>(summary.thumbnail.size()));
    }
    header.idsEditable = summary.idsEditable;
    header.signedByMicrosoft = summary.signedByMicrosoft;
    view.showHeader(header);
}

PackageRow PackagePresenter::row(const PackageItem &item)
{
    PackageRow result;
    result.path = QString::fromStdString(item.path);
    result.name = QString::fromStdString(item.name);
    result.folder = item.folder;

    if (item.folder)
    {
        result.sizeText = "0 bytes";
        result.address = "N/A";
        result.block = "N/A";
        result.children = rows(item.children);
        return result;
    }

    result.size = item.size;
    result.sizeText = QString::fromStdString(ByteSizeToString(item.size));
    result.block = Hex(item.startingBlock);

    // a file without blocks has no start block (0xFFFFFF, or 0x7FFFFF from
    // older versions of Velocity)
    if (item.blocks == 0)
    {
        result.address = "N/A";
    }
    else
    {
        try
        {
            result.address = Hex(package.BlockToAddress(item.startingBlock));
        }
        catch (...)
        {
            result.address = "Invalid";
        }
    }

    try
    {
        result.magic = item.size >= 4 ? package.GetFileMagic(item.entry) : 0;
    }
    catch (...)
    {
        result.magic = 0;     // shown with the icon its name suggests
    }
    return result;
}

QList<PackageRow> PackagePresenter::rows(const std::vector<PackageItem> &items)
{
    QList<PackageRow> result;
    for (const PackageItem &item : items)
        result.append(row(item));
    return result;
}

std::vector<u32> PackagePresenter::gpdTitleIds() const
{
    return GpdTitleIds(files);
}

std::vector<ExtractItem> PackagePresenter::allFiles() const
{
    return AllFiles(files);
}

std::vector<ExtractItem> PackagePresenter::filesToExtract(const QStringList &paths) const
{
    std::vector<std::string> selection;
    for (const QString &path : paths)
        selection.push_back(path.toStdString());
    return FilesToExtract(files, selection);
}

QString PackagePresenter::injectPath(const QString &folder, const QString &localFile) const
{
    QString name = localFile;
    name.replace('\\', '/');
    name = name.mid(name.lastIndexOf('/') + 1);
    return QString::fromStdString(JoinPackagePath(folder.toStdString(), name.toStdString()));
}

bool PackagePresenter::resign()
{
    const ConsoleType type = package.metaData->certificate.ownerConsoleType;
    const QString keyVault = view.keyVaultPath(type);
    if (keyVault.isEmpty())
    {
        prompt.showWarning("No KeyVault",
                "No keyvault was selected, so the package was not resigned.\n\n"
                "A console may refuse to load it.");
        return false;
    }

    try
    {
        package.Resign(keyVault.toStdString());
        return true;
    }
    catch (...)
    {
        prompt.showError("Resign Failed",
                "The package could not be resigned.\n\n" + Describe(std::current_exception()));
        return false;
    }
}

bool PackagePresenter::rehash(const QString &profileId, const QString &deviceId)
{
    const bool pec = package.IsPEC();
    if (!pec && package.metaData->magic != Magic::CON)
        return rehashMicrosoftSigned();

    if (!pec)
    {
        const auto profile = ParseHexString(profileId.toStdString(), sizeof(package.metaData->profileID));
        if (!profile)
        {
            prompt.showWarning("Invalid Value", "The profile ID must be 16 hexadecimal digits.");
            return false;
        }
        const auto device = ParseHexString(deviceId.toStdString(), sizeof(package.metaData->deviceID));
        if (!device)
        {
            prompt.showWarning("Invalid Value", "The device ID must be 40 hexadecimal digits.");
            return false;
        }

        std::copy(profile->begin(), profile->end(), package.metaData->profileID);
        std::copy(device->begin(), device->end(), package.metaData->deviceID);
    }

    try
    {
        package.Rehash();
    }
    catch (...)
    {
        prompt.showError("Error", "Failed to rehash the package.\n\n" + Describe(std::current_exception()));
        return false;
    }

    if (!resign())
    {
        // the rehash itself was applied
        prompt.showStatus("Rehashed, not resigned");
        return false;
    }

    prompt.showStatus("Rehashed and resigned successfully");
    prompt.showInformation("Success", "The package has successfully been rehashed and resigned.");
    return true;
}

bool PackagePresenter::rehashMicrosoftSigned()
{
    // Consoles with patched signature checks (RGH, JTAG) still check the hash
    // chain, so an edited package has to be rehashed to load there.
    if (!prompt.confirm("Rehash",
            "Rehashing invalidates Microsoft's signature of this package. Afterwards it only "
            "loads on consoles that don't check signatures (RGH, JTAG).\n\nRehash anyway?"))
        return false;

    try
    {
        // Rehash() refuses these packages, so they can't lose the signature by accident
        package.RebuildHashes();
    }
    catch (...)
    {
        prompt.showError("Error", "Failed to rehash the package.\n\n" + Describe(std::current_exception()));
        return false;
    }

    prompt.showStatus("Rehashed successfully");
    prompt.showInformation("Success", "The package has successfully been rehashed.");
    return true;
}

void PackagePresenter::removeFiles(const QStringList &paths)
{
    if (paths.isEmpty())
        return;

    int removed = 0;
    for (const QString &path : paths)
    {
        try
        {
            package.RemoveFile(path.toStdString());
            removed++;
        }
        catch (...)
        {
            prompt.showError("Error", "Failed to delete file.\n\n" + Describe(std::current_exception()));
        }
    }

    reload();

    if (removed == paths.size())
        prompt.showStatus("Selected files removed successfully");
    else
        prompt.showWarning("Warning", "Some files could not be deleted.\n\nSuccessful Deletions: " +
                QString::number(removed) + " / " + QString::number(paths.size()));
}

void PackagePresenter::renameEntry(const QString &path)
{
    const QString current = QString::fromStdString(PackageFileName(path.toStdString()));
    const QString name = view.askNewName(current);
    if (name.isEmpty() || name == current)
        return;

    try
    {
        package.RenameFile(name.toStdString(), path.toStdString());
    }
    catch (...)
    {
        prompt.showError("Error", "Failed to rename file.\n\n" + Describe(std::current_exception()));
        return;
    }

    reload();
    prompt.showStatus("File renamed successfully");
}

void PackagePresenter::injected()
{
    reload();
    prompt.showStatus("File injected successfully");
}

void PackagePresenter::replaced()
{
    reload();
    prompt.showStatus("File replaced successfully");
}

} // namespace PackageEditing
