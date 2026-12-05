#ifndef VELOCITY_CORE_PACKAGE_METADATAFORM_H
#define VELOCITY_CORE_PACKAGE_METADATAFORM_H

// The metadata dialog's fields: an XContentHeader as text to edit, checked and
// written back as a whole.

#include <XboxInternals/Stfs/StfsPackage.h>

#include <QList>
#include <QString>

#include <optional>

namespace PackageEditing
{

// An entry of a combo box: what it shows and the header value it stands for.
struct Choice
{
    QString name;
    u32 value = 0;

    bool operator==(const Choice &other) const { return name == other.name && value == other.value; }
};

QList<Choice> MagicChoices();
QList<Choice> AvatarSubcategoryChoices();
QList<Choice> SkeletonVersionChoices();
QList<Choice> InstallerTypeChoices();
QList<Choice> ResumeStateChoices();

// `choices`, plus "Unknown (0x...)" for `current` if none of them stands for it,
// so a value the list doesn't know survives an unchanged save.
QList<Choice> WithCurrent(QList<Choice> choices, u32 current);

// Which of the optional fields a header has.
enum class MetadataExtra
{
    None,
    AvatarItem,     // subcategory, colorizable, GUID, skeleton version
    Video           // series and season IDs and numbers
};

enum class InstallerFields
{
    None,
    Update,         // installer type and versions
    ProgressCache   // resume state, file index and offset, bytes, last modified
};

struct MetadataForm
{
    bool pec = false;   // a PEC header: nothing but the certificate and volume descriptor

    u32 magic = 0;
    QString headerHash;
    QString headerSize;
    QString mediaId;
    QString version;
    QString baseVersion;
    QString titleId;
    QString platform;
    QString executableType;
    QString discNumber;
    QString discInSet;
    QString savegameId;
    QString consoleId;
    QString profileId;
    QString dataFileCount;
    QString dataFileCombinedSize;

    MetadataExtra extra = MetadataExtra::None;
    u32 subcategory = 0;
    QString colorizable;
    QString guid;
    u32 skeletonVersion = 0;
    QString seriesId;
    QString seasonId;
    QString seasonNumber;
    QString episodeNumber;

    QString deviceId;
    QString displayName;
    QString displayDescription;
    QString publisherName;
    QString titleName;
    QString thumbnailImageSize;
    QString titleThumbnailImageSize;

    InstallerFields installer = InstallerFields::None;
    u32 installerType = 0;
    QString installerBaseVersion;
    QString installerVersion;
    u32 resumeState = 0;
    QString currentFileIndex;
    QString currentFileOffset;
    QString bytesProcessed;
    qint64 lastModified = 0;    // seconds since the epoch
};

// Why a form can't be saved, worded for a message box.
struct MetadataProblem
{
    QString title;
    QString message;
};

MetadataForm ReadMetadata(const XContentHeader &header, bool pec);

// Checks every field and, only if all of them are valid, sets them in
// `header` (which isn't written). Nothing to check in a PEC form.
std::optional<MetadataProblem> ApplyMetadata(const MetadataForm &form, XContentHeader &header);

// "1.2.300.4": major and minor up to 15, build up to 65535, revision up to 255.
std::optional<Version> ParseVersion(const QString &text);
QString VersionText(const Version &version);

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_METADATAFORM_H
