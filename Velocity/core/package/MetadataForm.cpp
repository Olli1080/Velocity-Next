#include "package/MetadataForm.h"

#include "package/PackageSummary.h"
#include "DateTime.h"

#include <XboxInternals/Hex.h>

#include <functional>
#include <limits>
#include <vector>

using namespace XboxInternals;

namespace PackageEditing
{

namespace
{
    QString Hex(u32 value)
    {
        return "0x" + QString::number(value, 16).toUpper();
    }

    QString HexBytes(const u8 *bytes, size_t length)
    {
        return QString::fromStdString(HexString(bytes, length));
    }

    bool IsUpdate(InstallerType type)
    {
        return type == InstallerType::SystemUpdate || type == InstallerType::TitleUpdate;
    }

    bool IsProgressCache(InstallerType type)
    {
        return type == InstallerType::SystemUpdateProgressCache || type == InstallerType::TitleUpdateProgressCache ||
                type == InstallerType::TitleContentProgressCache;
    }

    std::optional<u64> ParseDecimal(const QString &text, u64 maximum)
    {
        return Hex::ParseDecimal(text.trimmed().toStdString(), maximum);
    }

    std::optional<u32> ParseHex32(const QString &text)
    {
        QString digits = text.trimmed();
        if (digits.startsWith("0x", Qt::CaseInsensitive))
            digits = digits.mid(2);
        const std::optional<u64> value = Hex::ParseNumber(digits.toStdString(), 8);
        if (!value)
            return std::nullopt;
        return static_cast<u32>(*value);
    }

    // Collects the new values while checking, so that nothing is set unless
    // every field is valid.
    class Changes
    {
    public:
        std::optional<MetadataProblem> problem;

        bool hex(const QString &text, const QString &name, u32 &field)
        {
            const std::optional<u32> value = ParseHex32(text);
            if (!value)
                return fail("Invalid Value", "The " + name + " must be a hexadecimal number of up to 8 digits.");
            writes.push_back([&field, v = *value] { field = v; });
            return true;
        }

        template <typename T>
        bool number(const QString &text, const QString &name, T &field)
        {
            const u64 maximum = std::numeric_limits<T>::max();
            const std::optional<u64> value = ParseDecimal(text, maximum);
            if (!value)
                return fail("Invalid Value", "The " + name + " must be a number from 0 to " +
                        QString::number(maximum) + ".");
            writes.push_back([&field, v = *value] { field = static_cast<T>(v); });
            return true;
        }

        // An image size can be lowered but not raised past the image it
        // describes, which also keeps it within the header's 0x4000-byte field.
        bool imageSize(const QString &text, const QString &name, u32 &field, size_t imageBytes)
        {
            const u64 maximum = std::min<u64>(imageBytes, XContentHeader::kMaxThumbnailSize);
            const std::optional<u64> value = ParseDecimal(text, maximum);
            if (!value)
                return fail("Invalid Value", "The " + name + " must be a number from 0 to " +
                        QString::number(maximum) + ", the size of the image.");
            writes.push_back([&field, v = *value] { field = static_cast<u32>(v); });
            return true;
        }

        bool bytes(const QString &text, const QString &name, u8 *field, size_t length)
        {
            QString digits = text;
            digits.remove(' ');
            const std::optional<std::vector<u8>> value = ParseHexString(digits.toStdString(), length);
            if (!value)
                return fail("Invalid Value", "The " + name + " must be " + QString::number(length * 2) +
                        " hexadecimal digits.");
            writes.push_back([field, v = *value] { std::copy(v.begin(), v.end(), field); });
            return true;
        }

        bool text(const QString &value, const QString &name, std::wstring &field)
        {
            if (value.size() > 0x80)
                return fail("Invalid Length", "The maximum length for the " + name + " is 128.");
            writes.push_back([&field, v = value.toStdWString()] { field = v; });
            return true;
        }

        bool version(const QString &text, const QString &name, Version &field)
        {
            const std::optional<Version> value = ParseVersion(text);
            if (!value)
                return fail("Invalid Value", "Invalid value for the " + name + ". The version should be in "
                        "the following format, at or below the values provided:\n\n15.15.65535.255");
            writes.push_back([&field, v = *value] { field = v; });
            return true;
        }

        template <typename T>
        void set(T &field, T value)
        {
            writes.push_back([&field, value] { field = value; });
        }

        void apply()
        {
            for (const std::function<void()> &write : writes)
                write();
        }

        bool fail(const QString &title, const QString &message)
        {
            problem = MetadataProblem{title, message};
            return false;
        }

    private:
        std::vector<std::function<void()>> writes;
    };

    bool Check(const MetadataForm &form, XContentHeader &header, Changes &c)
    {
        // in the order of the table
        if (!c.bytes(form.headerHash, "ContentID/Header Hash", header.headerHash, sizeof(header.headerHash)) ||
                !c.hex(form.headerSize, "Header Size", header.headerSize) ||
                !c.hex(form.mediaId, "Media ID", header.mediaID) ||
                !c.number(form.version, "Version", header.version) ||
                !c.number(form.baseVersion, "Base Version", header.baseVersion) ||
                !c.hex(form.titleId, "Title ID", header.titleID) ||
                !c.number(form.platform, "Platform", header.platform) ||
                !c.number(form.executableType, "Executable Type", header.executableType) ||
                !c.number(form.discNumber, "Disc Number", header.discNumber) ||
                !c.number(form.discInSet, "Disc In Set", header.discInSet) ||
                !c.hex(form.savegameId, "Save Game ID", header.savegameID) ||
                !c.bytes(form.consoleId, "Console ID", header.consoleID, sizeof(header.consoleID)) ||
                !c.bytes(form.profileId, "Profile ID", header.profileID, sizeof(header.profileID)) ||
                !c.number(form.dataFileCount, "Data File Count", header.dataFileCount) ||
                !c.number(form.dataFileCombinedSize, "Data File Combined Size", header.dataFileCombinedSize))
            return false;

        if (header.contentType == ContentType::AvatarItem)
        {
            if (!c.number(form.colorizable, "Colorizable value", header.colorizable) ||
                    !c.bytes(form.guid, "GUID", header.guid, sizeof(header.guid)))
                return false;
            c.set(header.subCategory, static_cast<AssetSubcategory>(form.subcategory));
            c.set(header.skeletonVersion, static_cast<SkeletonVersion>(form.skeletonVersion));
        }
        else if (header.contentType == ContentType::Video)
        {
            if (!c.bytes(form.seriesId, "Series ID", header.seriesID, sizeof(header.seriesID)) ||
                    !c.bytes(form.seasonId, "Season ID", header.seasonID, sizeof(header.seasonID)) ||
                    !c.number(form.seasonNumber, "Season Number", header.seasonNumber) ||
                    !c.number(form.episodeNumber, "Episode Number", header.episodeNumber))
                return false;
        }

        if (!c.bytes(form.deviceId, "Device ID", header.deviceID, sizeof(header.deviceID)) ||
                !c.text(form.displayName, "Display Name", header.displayName) ||
                !c.text(form.displayDescription, "Display Description", header.displayDescription) ||
                !c.text(form.publisherName, "Publisher Name", header.publisherName) ||
                !c.text(form.titleName, "Title Name", header.titleName) ||
                !c.imageSize(form.thumbnailImageSize, "Thumbnail Image Size", header.thumbnailImageSize,
                        header.thumbnailImage.size()) ||
                !c.imageSize(form.titleThumbnailImageSize, "Title Thumbnail Image Size",
                        header.titleThumbnailImageSize, header.titleThumbnailImage.size()))
            return false;

        if (IsUpdate(header.installerType))
        {
            if (!IsUpdate(static_cast<InstallerType>(form.installerType)))
                return c.fail("Invalid Value", "The Installer Type must be a system or title update.");
            if (!c.version(form.installerBaseVersion, "installer base version", header.installerBaseVersion) ||
                    !c.version(form.installerVersion, "installer version", header.installerVersion))
                return false;
            c.set(header.installerType, static_cast<InstallerType>(form.installerType));
        }
        else if (IsProgressCache(header.installerType))
        {
            if (!c.number(form.currentFileIndex, "Current File Index", header.currentFileIndex) ||
                    !c.number(form.currentFileOffset, "Current File Offset", header.currentFileOffset) ||
                    !c.number(form.bytesProcessed, "Bytes Processed", header.bytesProcessed))
                return false;
            c.set(header.resumeState, static_cast<OnlineContentResumeState>(form.resumeState));
            // keep the stored 100 ns ticks unless the shown time was changed
            if (form.lastModified != ToQDateTime(header.lastModified))
                c.set(header.lastModified, ToFileTimePoint(form.lastModified));
        }

        c.set(header.magic, static_cast<Magic>(form.magic));
        return true;
    }

    QList<Choice> Named(std::initializer_list<std::pair<const char *, u32>> entries)
    {
        QList<Choice> choices;
        for (const auto &entry : entries)
            choices.append({QString::fromLatin1(entry.first), entry.second});
        return choices;
    }
}

QList<Choice> MagicChoices()
{
    using XboxInternals::ToUnderlying;
    return Named({{"CON ", ToUnderlying(Magic::CON)}, {"LIVE", ToUnderlying(Magic::LIVE)}, {"PIRS", ToUnderlying(Magic::PIRS)}});
}

QList<Choice> AvatarSubcategoryChoices()
{
    return Named({
        {"Carryable, Carryable", 0x44c},
        {"Costume, Casual Suit", 0x68},
        {"Costume, Costume", 0x69},
        {"Costume, Formal Suit", 0x67},
        {"Costume, Long Dress", 0x65},
        {"Costume, Short Dress", 100},
        {"Earrings, Danglers", 0x387},
        {"Earrings, Largehoops", 0x38b},
        {"Earrings, Single Dangler", 0x386},
        {"Earrings, Single Large Hoop", 0x38a},
        {"Earrings, Single Small Hoop", 0x388},
        {"Earrings, Single Stud", 900},
        {"Earrings, Small Hoops", 0x389},
        {"Earrings, Studs", 0x385},
        {"Glasses, Costume", 0x2be},
        {"Glasses, Glasses", 700},
        {"Glasses, Sunglasses", 0x2bd},
        {"Gloves, Fingerless", 600},
        {"Gloves, Full Fingered", 0x259},
        {"Hat, Baseball Cap", 0x1f6},
        {"Hat, Beanie", 500},
        {"Hat, Bearskin", 0x1fc},
        {"Hat, Brimmed", 0x1f8},
        {"Hat, Costume", 0x1fb},
        {"Hat, Fez", 0x1f9},
        {"Hat, FlatCap", 0x1f5},
        {"Hat, Headwrap", 0x1fa},
        {"Hat, Helmet", 0x1fd},
        {"Hat, PeakCap", 0x1f7},
        {"Ring, Left", 0x3e9},
        {"Ring, Right", 0x3e8},
        {"Shirt, Coat", 210},
        {"Shirt, Hoodie", 0xd0},
        {"Shirt, Jacket", 0xd1},
        {"Shirt, Long Sleeve Shirt", 0xce},
        {"Shirt, Long Sleeve Tee", 0xcc},
        {"Shirt, Polo", 0xcb},
        {"Shirt, Short Sleeve Shirt", 0xcd},
        {"Shirt, Sports Tee", 200},
        {"Shirt, Sweater", 0xcf},
        {"Shirt, Tee", 0xc9},
        {"Shirt, Vest", 0xca},
        {"Shoes, Costume", 0x197},
        {"Shoes, Formal", 0x193},
        {"Shoes, Heels", 0x191},
        {"Shoes, High Boots", 0x196},
        {"Shoes, Pumps", 0x192},
        {"Shoes, Sandals", 400},
        {"Shoes, Short Boots", 0x195},
        {"Shoes, Trainers", 0x194},
        {"Trousers, Cargo", 0x131},
        {"Trousers, Hotpants", 300},
        {"Trousers, Jeans", 0x132},
        {"Trousers, Kilt", 0x134},
        {"Trousers, Leggings", 0x12f},
        {"Trousers, Long Shorts", 0x12e},
        {"Trousers, Long Skirt", 0x135},
        {"Trousers, Shorts", 0x12d},
        {"Trousers, Short Skirt", 0x133},
        {"Trousers, Trousers", 0x130},
        {"Wristwear, Bands", 0x322},
        {"Wristwear, Bracelet", 800},
        {"Wristwear, Sweatbands", 0x323},
        {"Wristwear, Watch", 0x321},
    });
}

QList<Choice> SkeletonVersionChoices()
{
    // retail PIRS avatar items exist with 0
    using XboxInternals::ToUnderlying;
    return Named({{"Unknown (0)", 0}, {"Nxe", ToUnderlying(SkeletonVersion::Nxe)},
            {"Natal", ToUnderlying(SkeletonVersion::Natal)}, {"Both", ToUnderlying(SkeletonVersion::NxeAndNatal)}});
}

QList<Choice> InstallerTypeChoices()
{
    using XboxInternals::ToUnderlying;
    return Named({{"System Update", ToUnderlying(InstallerType::SystemUpdate)},
            {"Title Update", ToUnderlying(InstallerType::TitleUpdate)}});
}

QList<Choice> ResumeStateChoices()
{
    return Named({
        {"File Headers Not Ready", XboxInternals::ToUnderlying(OnlineContentResumeState::FileHeadersNotReady)},
        {"New Folder", XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolder)},
        {"New Folder Resume Attempt1", XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolderResumeAttempt1)},
        {"New Folder Resume Attempt2", XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolderResumeAttempt2)},
        {"New Folder Resume Attempt Unknown", XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolderResumeAttemptUnknown)},
        {"New Folder Resume Attempt Specific", XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolderResumeAttemptSpecific)},
    });
}

QList<Choice> WithCurrent(QList<Choice> choices, u32 current)
{
    for (const Choice &choice : choices)
        if (choice.value == current)
            return choices;
    choices.append({"Unknown (" + Hex(current) + ")", current});
    return choices;
}

MetadataForm ReadMetadata(const XContentHeader &header, bool pec)
{
    MetadataForm form;
    form.pec = pec;
    if (pec)
        return form;

    form.magic = XboxInternals::ToUnderlying(header.magic);
    form.headerHash = HexBytes(header.headerHash, sizeof(header.headerHash));
    form.headerSize = Hex(header.headerSize);
    form.mediaId = Hex(header.mediaID);
    form.version = QString::number(header.version);
    form.baseVersion = QString::number(header.baseVersion);
    form.titleId = Hex(header.titleID);
    form.platform = QString::number(header.platform);
    form.executableType = QString::number(header.executableType);
    form.discNumber = QString::number(header.discNumber);
    form.discInSet = QString::number(header.discInSet);
    form.savegameId = Hex(header.savegameID);
    form.consoleId = HexBytes(header.consoleID, sizeof(header.consoleID));
    form.profileId = HexBytes(header.profileID, sizeof(header.profileID));
    form.dataFileCount = QString::number(header.dataFileCount);
    form.dataFileCombinedSize = QString::number(header.dataFileCombinedSize);

    if (header.contentType == ContentType::AvatarItem)
    {
        form.extra = MetadataExtra::AvatarItem;
        form.subcategory = XboxInternals::ToUnderlying(header.subCategory);
        form.colorizable = QString::number(header.colorizable);
        form.guid = HexBytes(header.guid, sizeof(header.guid));
        form.skeletonVersion = XboxInternals::ToUnderlying(header.skeletonVersion);
    }
    else if (header.contentType == ContentType::Video)
    {
        form.extra = MetadataExtra::Video;
        form.seriesId = HexBytes(header.seriesID, sizeof(header.seriesID));
        form.seasonId = HexBytes(header.seasonID, sizeof(header.seasonID));
        form.seasonNumber = QString::number(header.seasonNumber);
        form.episodeNumber = QString::number(header.episodeNumber);
    }

    form.deviceId = HexBytes(header.deviceID, sizeof(header.deviceID));
    form.displayName = QString::fromStdWString(header.displayName);
    form.displayDescription = QString::fromStdWString(header.displayDescription);
    form.publisherName = QString::fromStdWString(header.publisherName);
    form.titleName = QString::fromStdWString(header.titleName);
    form.thumbnailImageSize = QString::number(header.thumbnailImageSize);
    form.titleThumbnailImageSize = QString::number(header.titleThumbnailImageSize);

    form.installerType = static_cast<u32>(XboxInternals::ToUnderlying(header.installerType));
    if (IsUpdate(header.installerType))
    {
        form.installer = InstallerFields::Update;
        form.installerBaseVersion = VersionText(header.installerBaseVersion);
        form.installerVersion = VersionText(header.installerVersion);
    }
    else if (IsProgressCache(header.installerType))
    {
        form.installer = InstallerFields::ProgressCache;
        form.resumeState = XboxInternals::ToUnderlying(header.resumeState);
        form.currentFileIndex = QString::number(header.currentFileIndex);
        form.currentFileOffset = QString::number(header.currentFileOffset);
        form.bytesProcessed = QString::number(header.bytesProcessed);
        form.lastModified = ToQDateTime(header.lastModified);
    }
    return form;
}

std::optional<MetadataProblem> ApplyMetadata(const MetadataForm &form, XContentHeader &header)
{
    if (form.pec)
        return std::nullopt;

    Changes changes;
    if (!Check(form, header, changes))
        return changes.problem;
    changes.apply();
    return std::nullopt;
}

std::optional<Version> ParseVersion(const QString &text)
{
    const QStringList parts = text.trimmed().split('.');
    if (parts.size() != 4)
        return std::nullopt;

    const u64 maximums[4] = {15, 15, 0xFFFF, 0xFF};
    u16 values[4] = {};
    for (int i = 0; i < 4; i++)
    {
        const std::optional<u64> value = ParseDecimal(parts[i], maximums[i]);
        if (!value)
            return std::nullopt;
        values[i] = static_cast<u16>(*value);
    }
    return Version{values[0], values[1], values[2], values[3]};
}

QString VersionText(const Version &version)
{
    return QString("%1.%2.%3.%4").arg(version.major).arg(version.minor).arg(version.build).arg(version.revision);
}

} // namespace PackageEditing
