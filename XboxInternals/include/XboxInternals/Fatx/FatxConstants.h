/* Most parts of this class were originally developed by Lander Griffith (https://github.com/landr0id/).
   Much of his code is used throughout this class or very slightly modified */

#ifndef FATXCONSTANTS_H
#define FATXCONSTANTS_H

#include <XboxInternals/TypeDefinitions.h>

#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include <deque>
#include <memory>
#include <vector>
#include <iostream>

#define FAT32 4
#define FAT16 2

#define FATX_MAGIC 0x58544146

#define FATX_ENTRY_SIZE 0x40
#define FATX_ENTRY_MAX_NAME_LENGTH 0x2A
#define FATX_ENTRY_DELETED 0xE5

#define FAT_SECTOR_SIZE 0x200

#define FATX_HEADER_SIZE 0x1000
#define FATX_SECTOR_SIZE 0x200

#define FAT_CLUSTER_AVAILABLE (DWORD)0x00000000
#define FAT_CLUSTER_RESERVED (DWORD)0xfffffff0
#define FAT_CLUSTER_LAST (DWORD)0xffffffff

#define FAT_CLUSTER16_AVAILABLE (WORD)0x0000
#define FAT_CLUSTER16_RESERVED (WORD)0xfff0
#define FAT_CLUSTER16_LAST (WORD)0xffff

class FatxDrive;
struct Partition;

enum FatxDriveType
{
    FatxFlashDrive,
    FatxHarddrive
};

struct SecurityInfo
{
    std::string serialNumber;
    std::string firmwareRevision;
    std::string modelNumber;
    BYTE msLogoHash[0x14];
    DWORD userAddressableSectors;
    BYTE rsaSignature[0x100];
    bool validSignature;

    DWORD msLogoSize;
    std::vector<BYTE> msLogo;
};

struct FlashDriveConfigurationData
{
    // type1
    Certificate certificate;

    // type2
    BYTE deviceSignature[0x100];

    BYTE deviceID[0x14];
    DWORD securityLength; // must be 0x228 or 0x100
    UINT64 deviceLength;
    WORD readSpeed;
    WORD WriteSpeed;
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

    BYTE nameLen = 0;
    BYTE fileAttributes = 0;

    std::string name;
    DWORD startingCluster = 0;
    DWORD fileSize = 0;

    // times
    DWORD creationDate = 0;
    DWORD lastWriteDate = 0;
    DWORD lastAccessDate = 0;

    bool readDirectories = false;
    INT64 address = 0;
    DWORD magic = 0;
    FileSystem fileSystem = FileSystemSTFS;
    // std::deque, not std::vector: callers (and the GUI tree) hold raw
    // FatxFileEntry* for children. push_back on a deque never invalidates
    // references to existing elements, while a vector reallocation freed every
    // sibling pointer handed out earlier.
    FatxFileEntryList cachedFiles;
    std::vector<u32> clusterChain;
    std::string path;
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
    INT64 address;
    UINT64 size;
    FatxDrive *drive;

    // header
    DWORD magic;
    DWORD partitionId;
    DWORD sectorsPerCluster;
    DWORD rootDirectoryCluster;

    // partition entries
    FatxFileEntry root;

    // calculated information
    DWORD lastFreeClusterFound;
    BYTE clusterEntrySize;
    DWORD clusterCount;
    DWORD clusterSize;
    UINT64 clusterStartingAddress;
    UINT64 chainmapSize;
    UINT64 freeMemory;
    std::vector<DWORD> freeClusters;
};

// Copyable snapshot of a partition's metadata. Consumers such as dialogs and
// tools own this by value, so no raw Partition pointers leave the IO layer and
// nothing can dangle when a drive is reloaded or a temporary vector dies.
struct PartitionInfo
{
    std::string name;
    DWORD partitionId = 0;
    DWORD sectorsPerCluster = 0;
    DWORD rootDirectoryCluster = 0;
    DWORD clusterCount = 0;
    DWORD clusterSize = 0;
    INT64 address = 0;
    UINT64 size = 0;
    UINT64 clusterStartingAddress = 0;
    UINT64 freeMemory = 0;

    // Byte offset of a cluster inside the partition; FATX clusters start at 1.
    UINT64 ClusterToOffset(DWORD cluster) const
    {
        return clusterStartingAddress + static_cast<UINT64>(clusterSize) * (cluster - 1);
    }
};

enum FatxDirentAttributes
{
    FatxReadOnly = 0x01,
    FatxHidden = 0x02,
    FatxSystem = 0x04,
    FatxDirectory = 0x10,
    FatxArchive = 0x20,
    FatxDevice = 0x40,
    FatxNormal = 0x80
};

struct HddSizes
{
    static const INT64 SystemCache = 0x80000000;
    static const INT64 GameCache = 0xA0E30000;
    static const INT64 SystemPartition = 0x10000000;
    static const INT64 SystemAuxiliary = 0xCE30000;
    static const INT64 SystemExtended = 0x8000000;
};

struct HddOffsets
{
    static const INT64 Data = 0x130EB0000;
    static const INT64 Josh = 0x800;
    static const INT64 SecuritySector = 0x2000;
    static const INT64 SystemCache = 0x80000;
    static const INT64 GameCache = 0x80080000;
    static const INT64 SystemAuxiliary = 0x10C080000;
    static const INT64 SystemExtended = 0x118EB0000;
    static const INT64 SystemPartition = 0x120EB0000;
};

struct UsbOffsets
{
    static const INT64 SystemAuxiliary = 0x8115200;
    static const INT64 SystemExtended = 0x12000400;
    static const INT64 SystemCache = 0x8000400;
    static const INT64 Data = 0x20000000;
};

struct UsbSizes
{
    static const INT64 CacheNoSystem = 0x4000000;
    static const INT64 SystemCache = 0x47FF000;
    static const INT64 SystemAuxiliary = 0x8000000;
    static const INT64 SystemExtended = 0xDFFFC00;
};

#endif // FATXCONSTANTS_H
