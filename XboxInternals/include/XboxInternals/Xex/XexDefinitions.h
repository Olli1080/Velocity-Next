#pragma once

#include <XboxInternals/Flags.h>
#include <XboxInternals/Types.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <string>
#include <vector>

namespace XboxInternals
{

inline constexpr int XEX_HEADER_MAGIC = 0x58455832;    // 'XEX2'
inline constexpr int XEX_HEADER_SIZE = 0x18;
inline constexpr int XEX_OPTIONAL_HEADER_ENTRY_SIZE = 0x8;
inline constexpr int XEX_STATIC_LIBRARY_ENTRY_SIZE = 0x10;
inline constexpr int XEX_RESOURCE_FILE_ENTRY_SIZE = 0x10;
inline constexpr int XEX_AES_BLOCK_SIZE = 0x10;
inline constexpr int XEX_LAN_KEY_SIZE = 0x10;
inline constexpr int XEX_COMPRESSION_BLOCK_SIZE = 0x8;
inline constexpr int XEX_COPY_BUFFER_SIZE = 0x100000;

const u8 XEX_RETAIL_KEY[XEX_AES_BLOCK_SIZE] = { 0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3,
                                              0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91 };

// the correct dev key is NULL
const u8 XEX_DEVKIT_KEY[XEX_AES_BLOCK_SIZE] = { 0 };


enum class XexOptionHeaderEntryID : u32
{
    ResourceInfo = 0x2FF,					// out
    BaseFileDescriptor = 0x3FF,				// out
    SystemImportLibraries = 0x103FF,		// out
    StaticLibraries = 0x200FF,				// out
    ImageBaseAddress = 0x10201,				// in
    OriginalBaseAddress = 0x10001,			// in
    EntryPoint = 0x10100,					// in
    ChecksumInformation = 0x18002,			// out
    TLSData = 0x20104,						// out
    DefaultStackSize = 0x20200,				// in
    DefaultFileSystemCacheSize = 0x20301,	// in
    DefaultHeapSize = 0x20401,				// in
    PageHeapData = 0x28002,					// out
    TitleWorkspaceSize = 0x40201,			// in
    CallcapInformation = 0x18102,			// out, not sure how long this is but if the entry exists then the "Image is enabled for callcap"
    FastcapInformation = 0x18200,			// out, not sure how long this is but if the entry exists then the "Image is enabled for fastcap"
    OriginalPEImageName = 0x183FF,			// out
    Xbox360Logo = 0x405FF,					// out, not sure on the format of this, most likely a variation of a bitmap
    ExecutionInfo = 0x40006,
    RatingInformation = 0x40310,
    LANKey = 0x40404
};

enum class XexModuleFlag : u32
{
    Title = 1,
    ExportsToTitle = 2,
    SystemDebugger = 4,
    DLL = 8,
    Patch = 16,
    PatchFull = 32,
    PatchDelta = 64,
    UserMode = 128
};

template <>
struct EnableFlags<XexModuleFlag> : std::true_type {};

enum class XexAllowedMediaType : u32
{
    HardDisk = 1,
    DVDX2 = 2,
    DVDCD = 4,
    DVD5 = 8,
    DVD9 = 0x10,
    SystemFlash = 0x20,
    MemoryUnit = 0x80,
    MassStorageDevice = 0x100,
    SMBFileSystem = 0x200,
    DirectFromRAM = 0x400,
    SecureVirtualOpticalDevice = 0x1000,
    WirelessNStorageDevice = 0x2000,
    SystemExtendedPartition = 0x4000,
    SystemAuxillaryPartition = 0x8000,
    InsecurePackage = 0x10000,
    SaveGamePackage = 0x20000,
    LocallySignedPackage = 0x40000,
    LiveSignedPackage = 0x80000,
    XboxPlatformPackage = 0x100000
};

template <>
struct EnableFlags<XexAllowedMediaType> : std::true_type {};

enum class XexImageFlag : u32
{
    ManufacturingType = 6,					// 0 is nothing, 2 is ManufacturingUtility, 4 is ManufacturingSupportTool, 6 is ManufacturingAwareModule
    XGD2MediaOnly = 8,
    CardeaKey = 0x100,
    XeikaKey = 0x200,
    TitleUserMode = 0x400,
    SystemUserMode = 0x800,
    Orange0 = 0x1000,
    Orange1 = 0x2000,
    Orange2 = 0x4000,
    IPTVSignupApplication = 0x10000,
    IPTVTitleApplication = 0x20000,
    KeyvaultPrivilegesRequired = 0x4000000,
    OnlineActivationRequired = 0x8000000,
    PageSize4KB = 0x10000000,				// if not then the page size is 64KB
    NoGameRegion = 0x20000000,
    RevocationCheckOptional = 0x40000000,
    RevocationCheckRequired = 0x80000000
};

template <>
struct EnableFlags<XexImageFlag> : std::true_type {};

enum class XexRegion : u32
{
    NorthAmerica = 0xFF,
    Japan = 0x100,
    China = 0x200,
    RestOfAsia = 0xFC00,
    AustraliaNewZealand = 0x10000,
    RestOfEurope = 0xFE0000,
    RestOfWorld = 0xFF000000
};

template <>
struct EnableFlags<XexRegion> : std::true_type {};

enum class ESRBRating
{
    EC = 0,
    E = 2,
    E10Plus = 4,
    T = 6,
    M = 8,
    RP = 0xFF
};

enum class PEGIRating
{
    Age3 = 0,
    Age7 = 4,
    Age12 = 9,
    Age16 = 0xD,
    Age18 = 0xE,
    Unrated = 0xFF
};

enum class PEGIFIRating
{
    Age3 = 0,
    Age7 = 4,
    Age11 = 8,
    Age15 = 0xC,
    Age18 = 0xE,
    Unrated = 0xFF
};

enum class PEGIPTRating
{
    Age4 = 1,
    Age6 = 3,
    Age12 = 9,
    Age16 = 0xD,
    Age18 = 0xE,
    Unrated = 0xFF
};

enum class PEGIBBFCRating
{
    Age3 = 0,
    Age4 = 1,
    Age7 = 4,
    Age8 = 5,
    Age12 = 9,
    Age15 = 0xC,
    Age16 = 0xD,
    Age18 = 0xE,
    Unrated = 0xFF
};

enum class OFLCAURating
{
    G = 0,
    PG = 3,
    M = 4,
    MA15Plus = 6,
    Unrated = 0xFF
};

enum class OFLCNZRating
{
    G = 0,
    PG = 2,
    M = 4,
    MA15Plus = 6,
    R16 = 0x20,
    Unrated = 0xFF
};

enum class XexCompressionState : u16
{
    Decompressed = 0,
    Compressed,
    Supercompressed,
    DeltaCompressed
};

struct XexHeader
{
    u32 magic;
    XexModuleFlag moduleFlags;
    u32 dataAddress;
    u32 reserved;
    u32 headerAddress;
    u32 optionalHeaderEntryCount;
};

struct XexOptionalHeaderEntry
{
    XexOptionHeaderEntryID id;
    u32 data;
};

struct XexStaticLibraryInfo
{
    std::string name;
    Version version;
};

struct XexRatingBlock
{
    ESRBRating ESRB;
    PEGIRating PEGI;
    PEGIFIRating PEGIFI;
    PEGIPTRating PEGIPT;
    PEGIBBFCRating PEGIBBFC;
};

struct XexExecutionInfo
{
    u32 mediaID;
    u32 version;
    u32 baseVersion;
    u32 titleID;
    u8 executionTable;
    u8 platform;
    u8 discNumber;
    u8 discCount;
    u32 savegameID;
};

struct XexResourceFileEntry
{
    std::string name; 	// max length is 8 characters
    u32 address;
    u32 size;
};

struct XexSecurityInfo
{
    u32 size;
    u32 imageSize;
    u8 pirsRsaSignature[0x100];
    u32 imageInfoSize;
    XexImageFlag imageFlags;
    u32 loadAddress;
    u8 sectionHash[0x14];
    u32 importTableSize;
    u8 importTableHash[0x14];
    u8 mediaID[0x10];
    u8 key[XEX_AES_BLOCK_SIZE];
    u32 exportTableSize;
    u8 headerHash[0x14];
    XexRegion regions;
    XexAllowedMediaType allowedMediaTypes;
};

enum class XexSectionType : u32
{
    Unknown = 0,
    Code = 1,
    Data = 2,
    ReadOnlyData = 3
};

enum class XexEncryptionState
{
    RetailEncrypted,
    DevKitEncrypted,
    Decrypted
};

struct XexSectionEntry
{
    XexSectionType type;
    u32 totalSize;
    u8 hash[0x14];
};

struct XexCompressionBlock
{
    u32 size;
    u32 nullSize;
};

} // namespace XboxInternals
