#ifndef VELOCITY_CORE_CONTENT_CONTENTTYPE_H
#define VELOCITY_CORE_CONTENT_CONTENTTYPE_H

#include <XboxInternals/Types.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include <QString>

#include <optional>

// What kind of file an entry is, decided once from its magic and name, and
// shared by every place that lists files (device, package, disc image) and
// opens them (ContentOpener in the GUI).
namespace Content
{

enum class ContentType
{
    Unknown,
    Stfs,
    Svod,
    Pec,
    Xex,
    Xuiz,
    Xdbf,
    Strb,
    Ytgr,
    Image,
    Archive,
    Text,
    Xml,
    Video,
    Iso
};

// magic is the first four bytes of the file, read big-endian. fileSystem
// tells STFS and SVOD packages apart; they share the header magic.
ContentType Detect(u32 magic, const QString &fileName, FileSystem fileSystem = FileSystemSTFS);

bool IsVideoFileName(const QString &fileName);

// The type's key as the viewers store it in their tree items ("STFS",
// "Xdbf", ...), and back. FromKey returns Unknown for anything else.
QString Key(ContentType type);
ContentType FromKey(const QString &key);

// Image, text and XML viewers read the whole file into memory.
inline constexpr u64 kMaxInMemorySize = 64ull << 20;

// A video that can't be streamed is copied to the temporary directory.
inline constexpr u64 kMaxVideoCopySize = 0x80000000ull;
inline constexpr u64 kVideoCopyReserve = 64ull << 20;

// Why a file of this type and size can't be opened, or an empty string.
QString SizeProblem(ContentType type, u64 size);

// Why a video of this size can't be copied to a temporary directory with
// freeBytes available (nullopt when the free space is unknown), or an empty
// string.
QString VideoCopyProblem(u64 size, std::optional<u64> freeBytes);

} // namespace Content

#endif // VELOCITY_CORE_CONTENT_CONTENTTYPE_H
