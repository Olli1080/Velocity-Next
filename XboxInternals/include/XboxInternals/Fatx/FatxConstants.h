/* Most parts of this class were originally developed by Lander Griffith (https://github.com/landr0id/).
   Much of his code is used throughout this class or very slightly modified */

#pragma once

#include <XboxInternals/Error.h>
#include <XboxInternals/Flags.h>
#include <XboxInternals/Types.h>

#include <XboxInternals/Fatx/FatxHelpers.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include <deque>
#include <memory>
#include <vector>
#include <iostream>

namespace XboxInternals
{

// Bytes per entry in the cluster chain map.
inline constexpr int FAT32 = 4;
inline constexpr int FAT16 = 2;

inline constexpr int FATX_MAGIC = 0x58544146;    // 'FATX'

inline constexpr int FATX_ENTRY_SIZE = 0x40;
inline constexpr int FATX_ENTRY_MAX_NAME_LENGTH = 0x2A;
inline constexpr int FATX_ENTRY_DELETED = 0xE5;

inline constexpr int FATX_HEADER_SIZE = 0x1000;
inline constexpr int FATX_SECTOR_SIZE = 0x200;

inline constexpr u32 FAT_CLUSTER_AVAILABLE = 0x00000000;
inline constexpr u32 FAT_CLUSTER_RESERVED = 0xfffffff0;
inline constexpr u32 FAT_CLUSTER_LAST = 0xffffffff;

inline constexpr u16 FAT_CLUSTER16_AVAILABLE = 0x0000;
inline constexpr u16 FAT_CLUSTER16_RESERVED = 0xfff0;
inline constexpr u16 FAT_CLUSTER16_LAST = 0xffff;

class FatxDrive;
struct Partition;

enum class FatxDirentAttributes : u8
{
    ReadOnly = 0x01,
    Hidden = 0x02,
    System = 0x04,
    Directory = 0x10,
    Archive = 0x20,
    Device = 0x40,
    Normal = 0x80
};

template <>
struct EnableFlags<FatxDirentAttributes> : std::true_type {};

enum class FatxDriveType
{
    FlashDrive,
    HardDrive
};

// A hard drive's security sector (HddOffsets::SecuritySector) and the
// Microsoft logo in the sector after it. Nothing here is checked; this is
// what is known about how the console checks it (kernel
// SataDiskAuthenticateDevice, described in
// https://eaton-works.com/2023/01/24/how-the-xbox-360-knows-if-your-hard-drive-is-genuine/):
//
// - The serial number, firmware revision and model number are compared with
//   the drive's ATA IDENTIFY data (SataDiskEqualAuthenticationStrings). That
//   needs the physical drive, not an image of it.
// - msLogoHash is said to be the SHA-1 of the logo. Comparing it with msLogo
//   would show a damaged sector or a replaced logo, not whether the sector is
//   genuine; it is not done, since no drive dump has confirmed the layout.
// - rsaSignature is Microsoft's RSA-2048 signature over the sector. The
//   public key, the signed byte range and the padding are not described in
//   any public source, so it cannot be verified. FATXplorer only views,
//   edits and backs up the sector; it does not verify the signature either.
struct SecurityInfo
{
    std::string serialNumber;
    std::string firmwareRevision;
    std::string modelNumber;
    u8 msLogoHash[0x14];
    u32 userAddressableSectors;
    u8 rsaSignature[0x100];

    u32 msLogoSize;
    std::vector<u8> msLogo;
};

struct FlashDriveConfigurationData
{
    // type1
    Certificate certificate;

    // type2
    u8 deviceSignature[0x100];

    u8 deviceID[0x14];
    u32 securityLength; // must be 0x228 or 0x100
    u64 deviceLength;
    u16 readSpeed;
    u16 WriteSpeed;
};

// One contiguous run of a file on the device. fileOffset is relative to the
// start of the file, deviceOffset is absolute in the drive.
struct FileExtent
{
    u64 fileOffset = 0;
    u64 deviceOffset = 0;
    u64 length = 0;
};

struct FatxFileEntry;

// Thrown, before anything is written, by an operation that would rewrite the
// cluster chain of a file whose chain is damaged (FatxFileEntry::chainDamaged).
// Repairing the chain (FatxDrive::RepairClusterChain) changes the drive, so a
// caller asks the user first and retries after the repair.
class XBOXINTERNALS_EXPORT FatxDamagedChainError : public Error
{
public:
    using Error::Error;
};

// Stable-address list of child entries. A plain std::deque<FatxFileEntry>
// member of FatxFileEntry is rejected by libc++ (incomplete value type), so
// the deque lives behind a pointer. The pointer is never invalidated by
// push_back and the container is deep-copied when the entry is copied.
class FatxFileEntryList
{
public:
    FatxFileEntryList();
    FatxFileEntryList(const FatxFileEntryList &other);
    FatxFileEntryList &operator=(const FatxFileEntryList &other);
    FatxFileEntryList(FatxFileEntryList &&other) noexcept;
    FatxFileEntryList &operator=(FatxFileEntryList &&other) noexcept;
    ~FatxFileEntryList();

    size_t size() const;
    bool empty() const;
    void clear();

    void push_back(const FatxFileEntry &entry);
    void push_back(FatxFileEntry &&entry);

    FatxFileEntry &operator[](size_t index);
    const FatxFileEntry &operator[](size_t index) const;
    FatxFileEntry &at(size_t index);
    const FatxFileEntry &at(size_t index) const;

private:
    std::unique_ptr<std::deque<FatxFileEntry>> entries;
    void ensure();
};

struct FatxFileEntry
{
    Partition *partition = nullptr;

    u8 nameLen = 0;
    FatxDirentAttributes fileAttributes{};

    std::string name;
    u32 startingCluster = 0;
    u32 fileSize = 0;

    // times
    u32 creationDate = 0;
    u32 lastWriteDate = 0;
    u32 lastAccessDate = 0;

    bool readDirectories = false;
    i64 address = 0;
    u32 magic = 0;
    FileSystem fileSystem = FileSystem::STFS;
    // std::deque, not std::vector: callers (and the GUI tree) hold raw
    // FatxFileEntry* for children. push_back on a deque never invalidates
    // references to existing elements, while a vector reallocation freed every
    // sibling pointer handed out earlier.
    FatxFileEntryList cachedFiles;
    std::vector<u32> clusterChain;
    std::string path;

    // Set by FatxDrive::ReadClusterChain for a file whose chain on the drive
    // does not match its size: it runs on past the clusters the size needs, or
    // ends in a cluster that is marked free. Older versions left such chains
    // behind when a file was replaced with a smaller one. clusterChain then
    // holds only the clusters the size needs, so reading and removing the file
    // work; writing the chain waits for FatxDrive::RepairClusterChain.
    bool chainDamaged = false;
};

inline FatxFileEntryList::FatxFileEntryList() = default;
inline FatxFileEntryList::~FatxFileEntryList() = default;
inline FatxFileEntryList::FatxFileEntryList(FatxFileEntryList &&other) noexcept = default;
inline FatxFileEntryList &FatxFileEntryList::operator=(FatxFileEntryList &&other) noexcept = default;

inline FatxFileEntryList::FatxFileEntryList(const FatxFileEntryList &other)
{
    if (other.entries)
        entries = std::make_unique<std::deque<FatxFileEntry>>(*other.entries);
}

inline FatxFileEntryList &FatxFileEntryList::operator=(const FatxFileEntryList &other)
{
    if (this == &other)
        return *this;

    if (other.entries)
        entries = std::make_unique<std::deque<FatxFileEntry>>(*other.entries);
    else
        entries.reset();

    return *this;
}

inline size_t FatxFileEntryList::size() const
{
    return entries ? entries->size() : 0;
}

inline bool FatxFileEntryList::empty() const
{
    return !entries || entries->empty();
}

inline void FatxFileEntryList::clear()
{
    if (entries)
        entries->clear();
}

inline void FatxFileEntryList::ensure()
{
    if (!entries)
        entries = std::make_unique<std::deque<FatxFileEntry>>();
}

inline void FatxFileEntryList::push_back(const FatxFileEntry &entry)
{
    ensure();
    entries->push_back(entry);
}

inline void FatxFileEntryList::push_back(FatxFileEntry &&entry)
{
    ensure();
    entries->push_back(std::move(entry));
}

inline FatxFileEntry &FatxFileEntryList::operator[](size_t index)
{
    ensure();
    return (*entries)[index];
}

inline const FatxFileEntry &FatxFileEntryList::operator[](size_t index) const
{
    return (*entries)[index];
}

inline FatxFileEntry &FatxFileEntryList::at(size_t index)
{
    ensure();
    return entries->at(index);
}

inline const FatxFileEntry &FatxFileEntryList::at(size_t index) const
{
    return entries->at(index);
}

struct Partition
{
    std::string name;
    i64 address;
    u64 size;
    FatxDrive *drive;

    // header
    u32 magic;
    u32 partitionId;
    u32 sectorsPerCluster;
    u32 rootDirectoryCluster;

    // partition entries
    FatxFileEntry root;

    // calculated information
    u32 lastFreeClusterFound;
    u8 clusterEntrySize;
    u32 clusterCount;
    u32 clusterSize;
    u64 clusterStartingAddress;
    u64 chainmapSize;
    u64 freeMemory;
    std::vector<u32> freeClusters;
};

// Copyable snapshot of a partition's metadata. Consumers such as dialogs and
// tools own this by value, so no raw Partition pointers leave the IO layer and
// nothing can dangle when a drive is reloaded or a temporary vector dies.
struct PartitionInfo
{
    std::string name;
    u32 partitionId = 0;
    u32 sectorsPerCluster = 0;
    u32 rootDirectoryCluster = 0;
    u32 clusterCount = 0;
    u32 clusterSize = 0;
    i64 address = 0;
    u64 size = 0;
    u64 clusterStartingAddress = 0;
    u64 freeMemory = 0;

    // Byte offset of a cluster inside the partition; FATX clusters start at 1.
    u64 ClusterToOffset(u32 cluster) const
    {
        return clusterStartingAddress + static_cast<u64>(clusterSize) * (cluster - 1);
    }
};

struct HddSizes
{
    static const i64 SystemCache = 0x80000000;
    static const i64 GameCache = 0xA0E30000;
    static const i64 SystemPartition = 0x10000000;
    static const i64 SystemAuxiliary = 0xCE30000;
    static const i64 SystemExtended = 0x8000000;
};

struct HddOffsets
{
    static const i64 Data = 0x130EB0000;
    static const i64 Josh = 0x800;
    static const i64 SecuritySector = 0x2000;
    static const i64 SystemCache = 0x80000;
    static const i64 GameCache = 0x80080000;
    static const i64 SystemAuxiliary = 0x10C080000;
    static const i64 SystemExtended = 0x118EB0000;
    static const i64 SystemPartition = 0x120EB0000;
};

struct UsbOffsets
{
    static const i64 SystemAuxiliary = 0x8115200;
    static const i64 SystemExtended = 0x12000400;
    static const i64 SystemCache = 0x8000400;
    static const i64 Data = 0x20000000;
};

struct UsbSizes
{
    static const i64 CacheNoSystem = 0x4000000;
    static const i64 SystemCache = 0x47FF000;
    static const i64 SystemAuxiliary = 0x8000000;
    static const i64 SystemExtended = 0xDFFFC00;
};

} // namespace XboxInternals
