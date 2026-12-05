#ifndef VELOCITY_CORE_PACKAGE_PACKAGEPRESENTER_H
#define VELOCITY_CORE_PACKAGE_PACKAGEPRESENTER_H

#include "package/PackageContent.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <vector>

class IUserPrompt;

namespace PackageEditing
{

// A row of the package viewer's tree.
struct PackageRow
{
    QString path;                   // in the package, "Folder\file"
    QString name;
    bool folder = false;
    u32 size = 0;
    QString sizeText;
    QString address;                // of the first block; "N/A" for folders and empty files
    QString block;                  // the first block; "N/A" for folders
    u32 magic = 0;                  // files: the first four bytes, 0 if unreadable
    QList<PackageRow> children;
};

// The viewer's header.
struct PackageHeader
{
    bool pec = false;
    QString magic;                  // empty for a PEC
    QString displayName;
    QString type;                   // empty: unknown
    QString titleId;
    QString profileId;
    QString deviceId;
    QByteArray thumbnail;
    bool idsEditable = false;
    // LIVE and PIRS: rehashing invalidates the signature and nothing is resigned
    bool signedByMicrosoft = false;
};

class IPackageView
{
public:
    virtual ~IPackageView() = default;

    virtual void showHeader(const PackageHeader &header) = 0;
    // The whole tree; the view keeps what was expanded and selected.
    virtual void showEntries(const QList<PackageRow> &rows) = 0;

    // Empty: none chosen.
    virtual QString keyVaultPath(ConsoleType type) = 0;
    // The name as given; the current one or empty: cancelled.
    virtual QString askNewName(const QString &current) = 0;
};

// The package viewer: the header, the file tree and the changes that need no
// dialog of their own (rehash and resign, remove, rename). Extracting,
// injecting and replacing run in progress dialogs the view owns; it calls
// reload() or the matching notification afterwards.
class PackagePresenter
{
public:
    PackagePresenter(IPackageView &view, IUserPrompt &prompt, StfsPackage &package);

    void load();
    // Reads the listing from the package again.
    void reload();
    // After the metadata dialog.
    void refreshHeader();

    const StfsFileListing &listing() const { return files; }
    std::vector<u32> gpdTitleIds() const;
    std::vector<ExtractItem> allFiles() const;
    std::vector<ExtractItem> filesToExtract(const QStringList &paths) const;
    // Where a local file injected into `folder` ("" for the root) goes.
    QString injectPath(const QString &folder, const QString &localFile) const;

    // `profileId` and `deviceId` are only used for CON packages. LIVE and PIRS
    // packages are only rehashed, after the user agreed to lose Microsoft's
    // signature. True if the package was rehashed (and resigned where it
    // needs to be).
    bool rehash(const QString &profileId, const QString &deviceId);
    void removeFiles(const QStringList &paths);
    void renameEntry(const QString &path);

    void injected();
    void replaced();

private:
    PackageRow row(const PackageItem &item);
    QList<PackageRow> rows(const std::vector<PackageItem> &items);
    bool resign();
    bool rehashMicrosoftSigned();

    IPackageView &view;
    IUserPrompt &prompt;
    StfsPackage &package;
    StfsFileListing files;
};

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_PACKAGEPRESENTER_H
