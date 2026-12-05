// StfsPackage: Opening and parsing a package, resigning, closing.

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/IO/StfsIO.h>
#include "StfsPackageInternal.h"

#include <cstring>
#include <memory>
#include <string>

namespace XboxInternals
{

namespace
{
    // The header flags a package opened with these flags reads its header with.
    XContentFlags HeaderFlags(StfsPackageFlags flags)
    {
        return XboxInternals::HasFlag(flags, StfsPackageFlags::PEC) ? XContentFlags::IsPEC : XContentFlags{};
    }
}

StfsPackage::StfsPackage(BaseIO* io, StfsPackageFlags flags) :
    io(io), flags(flags)
{
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::DeleteIO) && io != nullptr)
    {
        ownedIO.reset(io);
        this->io = ownedIO.get();
    }

    try
    {
        Init();
    }
    catch (const XboxInternals::Error &)
    {
        Cleanup();
        throw;
    }
}

StfsPackage::StfsPackage(std::string packagePath, StfsPackageFlags flags) :
    io(nullptr), flags(flags)
{
    ownedIO = std::make_unique<FileIO>(packagePath, XboxInternals::HasFlag(flags, StfsPackageFlags::Create));
    io = ownedIO.get();
    try
    {
        Init();
    }
    catch (const XboxInternals::Error &)
    {
        Cleanup();
        throw;
    }
}

void StfsPackage::Init()
{
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::Create))
    {
        u32 headerSize = XboxInternals::HasFlag(flags, StfsPackageFlags::PEC) ? (XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 0x2000 : 0x1000) : ((
            XboxInternals::HasFlag(flags, StfsPackageFlags::Female)) ? 0xB000 : 0xA000);
        u8 zeroBuffer[0x1000] = { 0 };

        for (u32 i = 0; i < ((headerSize >> 0xC) + (XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 1 : 2) + 1); i++)
            io->Write(zeroBuffer, 0x1000);

        // Female packages store block separation in volume descriptor
        io->SetPosition(XboxInternals::HasFlag(flags, StfsPackageFlags::PEC) ? 0x246 : 0x37B);
        io->Write(static_cast<u32>(XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 1 : 0));
    }

    Parse();
}

void StfsPackage::Cleanup()
{
    if (io)
    {
        io->Close();
    }

    if (ownedIO)
    {
        ownedIO.reset();
    }

    io = nullptr;

    if (metaData)
    {
        metaDataOwner.reset();
        metaData = nullptr;
    }
}

void StfsPackage::Parse()
{
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::Create))
        metaDataOwner = std::make_unique<XContentHeader>(io,
            HeaderFlags(flags) | XContentFlags::SkipRead | XContentFlags::DontFreeThumbnails);
    else
        metaDataOwner = std::make_unique<XContentHeader>(io, HeaderFlags(flags));

    metaData = metaDataOwner.get();

    // Initialize metadata with default values for new packages
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::Create))
    {
        metaData->magic = Magic::CON;
        metaData->certificate.publicKeyCertificateSize = 0x1A8;
        metaData->certificate.ownerConsoleType = ConsoleType::Retail;
        metaData->certificate.consoleTypeFlags = ConsoleTypeFlags{};

        memset(metaData->licenseData, 0, sizeof(LicenseEntry) * 0x10);
        metaData->licenseData[0].type = LicenseType::Unrestricted;
        metaData->licenseData[0].data = 0xFFFFFFFFFFFF;

        u32 headerSize;
        if (XboxInternals::HasFlag(flags, StfsPackageFlags::PEC))
            headerSize = XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 0x2000 : 0x1000;
        else
            headerSize = XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 0xAD0E : 0x971A;

        metaData->headerSize = headerSize;
        metaData->contentType = ContentType::Unknown;
        metaData->metaDataVersion = 2;
        metaData->contentSize = 0;
        metaData->mediaID = 0;
        metaData->version = 0;
        metaData->baseVersion = 0;
        metaData->titleID = 0;
        metaData->platform = 0;
        metaData->executableType = 0;
        metaData->discNumber = 0;
        metaData->discInSet = 0;
        metaData->savegameID = 0;
        memset(metaData->consoleID, 0, 5);
        memset(metaData->profileID, 0, 8);

        metaData->stfsVolumeDescriptor.size = 0x24;
        metaData->stfsVolumeDescriptor.blockSeparation = XboxInternals::HasFlag(flags, StfsPackageFlags::Female) ? 1 : 0;
        metaData->stfsVolumeDescriptor.fileTableBlockCount = 1;
        metaData->stfsVolumeDescriptor.fileTableBlockNum = 0;
        metaData->stfsVolumeDescriptor.allocatedBlockCount = 1;
        metaData->stfsVolumeDescriptor.unallocatedBlockCount = 0;

        metaData->fileSystem = FileSystem::STFS;
        metaData->dataFileCount = 0;
        metaData->dataFileCombinedSize = 0;
        metaData->seasonNumber = 0;
        metaData->episodeNumber = 0;
        memset(metaData->seasonID, 0, 0x10);
        memset(metaData->seriesID, 0, 0x10);
        memset(metaData->deviceID, 0, 0x14);
        metaData->displayName = L"";
        metaData->displayDescription = L"";
        metaData->publisherName = L"";
        metaData->titleName = L"";
        metaData->transferFlags = 0;
    metaData->thumbnailImage.clear();
        metaData->thumbnailImageSize = 0;
    metaData->titleThumbnailImage.clear();
        metaData->titleThumbnailImageSize = 0;

        metaData->WriteMetaData();

        io->SetPosition(((headerSize + 0xFFF) & 0xFFFFF000) + 0x14);
        io->Write(u32{0x80FFFFFF});
    }

    if (metaData->fileSystem != FileSystem::STFS && !XboxInternals::HasFlag(flags, StfsPackageFlags::PEC))
        throw XboxInternals::Error("STFS: Invalid file system header.\n");

    packageSex = static_cast<Sex>((~metaData->stfsVolumeDescriptor.blockSeparation) & 1);

    if (packageSex == Sex::Female)
    {
        blockStep[0] = 0xAB;
        blockStep[1] = 0x718F;
    }
    else
    {
        blockStep[0] = 0xAC;
        blockStep[1] = 0x723A;
    }

    // Address of the first hash table in the package, comes right after the header
    firstHashTableAddress = (metaData->headerSize + 0x0FFF) & 0xFFFFF000;

    tablesPerLevel[0] = (metaData->stfsVolumeDescriptor.allocatedBlockCount / 0xAA) + ((
        metaData->stfsVolumeDescriptor.allocatedBlockCount % 0xAA != 0) ? 1 : 0);
    tablesPerLevel[1] = (tablesPerLevel[0] / 0xAA) + ((tablesPerLevel[0] % 0xAA != 0 &&
        metaData->stfsVolumeDescriptor.allocatedBlockCount > 0xAA) ? 1 : 0);
    tablesPerLevel[2] = (tablesPerLevel[1] / 0xAA) + ((tablesPerLevel[1] % 0xAA != 0 &&
        metaData->stfsVolumeDescriptor.allocatedBlockCount > 0x70E4) ? 1 : 0);

    topLevel = CalcualateTopLevel();

    topTable.trueBlockNumber = ComputeLevelNBackingHashBlockNumber(0, topLevel);
    topTable.level = topLevel;

    u32 baseAddress = (topTable.trueBlockNumber << 0xC) + firstHashTableAddress;
    topTable.addressInFile = baseAddress + ((metaData->stfsVolumeDescriptor.blockSeparation & 2) <<
        0xB);
    io->SetPosition(topTable.addressInFile);

    // load the information
    topTable.entryCount = metaData->stfsVolumeDescriptor.allocatedBlockCount /
        StfsInternal::kDataBlocksPerHashTreeLevel[XboxInternals::ToUnderlying(topLevel)];
    if (metaData->stfsVolumeDescriptor.allocatedBlockCount > 0x70E4 &&
        (metaData->stfsVolumeDescriptor.allocatedBlockCount % 0x70E4 != 0))
        topTable.entryCount++;
    else if (metaData->stfsVolumeDescriptor.allocatedBlockCount > 0xAA &&
        (metaData->stfsVolumeDescriptor.allocatedBlockCount % 0xAA != 0))
        topTable.entryCount++;

    for (u32 i = 0; i < topTable.entryCount; i++)
    {
        io->ReadBytes(topTable.entries[i].blockHash, 0x14);
        topTable.entries[i].status = io->ReadByte();
        topTable.entries[i].nextBlock = io->ReadInt24();
    }

    // Older builds wrapped the free count. The kernel trusts it at mount and
    // asserts when the hash tree cannot supply it, so rebuild it from the tree.
    // In memory only: opening must not write; the next descriptor write saves it.
    if (!XboxInternals::HasFlag(flags, StfsPackageFlags::Create) &&
            metaData->stfsVolumeDescriptor.unallocatedBlockCount >
            metaData->stfsVolumeDescriptor.allocatedBlockCount)
        metaData->stfsVolumeDescriptor.unallocatedBlockCount = CountFreeBlocks();

    // set default values for the root of the file listing
    StfsFileEntry fe;
    fe.pathIndicator = 0xFFFF;
    fe.name = "Root";
    fe.entryIndex = 0xFFFF;
    fileListing.folder = fe;

    if (!XboxInternals::HasFlag(flags, StfsPackageFlags::DontReadFileListing))
        ReadFileListing();
}

bool StfsPackage::IsPEC()
{
    return XboxInternals::HasFlag(flags, StfsPackageFlags::PEC);
}

std::unique_ptr<StfsIO> StfsPackage::GetStfsIO(std::string pathInPackage)
{
    StfsFileEntry entry = this->GetFileEntry(pathInPackage);
    return GetStfsIO(entry);
}

std::unique_ptr<StfsIO> StfsPackage::GetStfsIO(StfsFileEntry entry)
{
    return std::make_unique<StfsIO>(this->io, this, entry);
}

void StfsPackage::Resign(std::string kvPath)
{
    metaData->ResignHeader(kvPath);
}

void StfsPackage::Resign(u8* kvData, size_t length)
{
    metaData->ResignHeader(kvData, length);
}

void StfsPackage::Close()
{
    io->Close();
}

StfsPackage::~StfsPackage(void)
{
    Cleanup();
}

} // namespace XboxInternals
