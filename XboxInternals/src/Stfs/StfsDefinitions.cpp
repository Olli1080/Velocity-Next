#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <XboxInternals/Export.h>
#include <XboxInternals/Narrow.h>

#include <cmath>
#include <ctime>

void ReadStfsVolumeDescriptorEx(StfsVolumeDescriptor *descriptor, BaseIO *io, u32 address)
{
    // seek to the volume descriptor
    io->SetPosition(address);

    // read the descriptor
    descriptor->size = io->ReadByte();
    descriptor->reserved = io->ReadByte();
    descriptor->blockSeparation = io->ReadByte();

    io->SetEndian(LittleEndian);

    descriptor->fileTableBlockCount = io->ReadWord();
    descriptor->fileTableBlockNum = io->ReadInt24();
    io->ReadBytes(descriptor->topHashTableHash, 0x14);

    io->SetEndian(BigEndian);

    descriptor->allocatedBlockCount = io->ReadDword();
    descriptor->unallocatedBlockCount = io->ReadDword();
}

void ReadSvodVolumeDescriptorEx(SvodVolumeDescriptor *descriptor, BaseIO *io)
{
    // seek to the volume descriptor
    io->SetPosition(0x379);

    descriptor->size = io->ReadByte();
    descriptor->blockCacheElementCount = io->ReadByte();
    descriptor->workerThreadProcessor = io->ReadByte();
    descriptor->workerThreadPriority = io->ReadByte();

    io->ReadBytes(descriptor->rootHash, 0x14);

    descriptor->flags = io->ReadByte();
    descriptor->dataBlockCount = io->ReadInt24(BigEndian);
    // SvodCreateDevice reads the offset little-endian (low byte first),
    // unlike the big-endian dataBlockCount above.
    descriptor->dataBlockOffset = io->ReadInt24(LittleEndian);

    io->ReadBytes(descriptor->reserved, 0x05);
}

XBOXINTERNALS_EXPORT std::string LicenseTypeToString(LicenseType type)
{
    switch (type)
    {
        case Unused:
            return std::string("Unused");
        case Unrestricted:
            return std::string("Unrestricted");
        case ConsoleProfileLicense:
            return std::string("ConsoleProfileLicense");
        case WindowsProfileLicense:
            return std::string("WindowsProfileLicense");
        case ConsoleLicense:
            return std::string("ConsoleLicense");
        case MediaFlags:
            return std::string("MediaFlags");
        case KeyVaultPrivileges:
            return std::string("KeyVaultPrivileges");
        case HyperVisorFlags:
            return std::string("HyperVisorFlags");
        case UserPrivileges:
            return std::string("UserPrivileges");
        default:
            throw XboxInternals::Error("STFS: Invalid 'License Type' value.\n");
    }
}

XBOXINTERNALS_EXPORT std::string ByteSizeToString(u64 bytes)
{
    u32 B = 1; //byte
    u32 KB = 1024 * B; //kilobyte
    u32 MB = 1024 * KB; //megabyte
    u32 GB = 1024 * MB; //gigabyte

    // divide stuff
    std::stringstream result;
    result.precision(1);
    // double holds every byte count below 2^53 exactly; one decimal is shown
    const double size = static_cast<double>(bytes);
    if (bytes > GB)
        result << std::fixed << (size / GB) << " GB";
    else if (bytes > MB)
        result << std::fixed << (size / MB) << " MB";
    else if (bytes > KB)
        result << std::fixed << (std::floor((size / KB + 0.005) * 100) / 100.0) << " KB";
    else
        result << bytes << " bytes";

    return result.str();
}

XBOXINTERNALS_EXPORT u32 MSTimeToDWORD(MSTime time)
{
    u32 toReturn = 0;
    toReturn |= ((time.year - 1980) & 0x7F) << 25;
    toReturn |= (time.month & 0xF) << 21;
    toReturn |= (time.monthDay & 0x1F) << 16;
    toReturn |= (time.hours & 0x1F) << 11;
    toReturn |= (time.minutes & 0x3F) << 5;
    // FAT-style timestamps store seconds in two-second units.
    toReturn |= (time.seconds >> 1) & 0x1F;

    return toReturn;
}

XBOXINTERNALS_EXPORT MSTime DWORDToMSTime(u32 winTime)
{
    MSTime time;

    // Each field is masked to at most seven bits, so the casts keep every value.
    time.year = static_cast<u16>(((winTime & 0xFE000000) >> 25) + 1980);
    time.month = static_cast<u8>((winTime & 0x1E00000) >> 21);
    time.monthDay = static_cast<u8>((winTime & 0x1F0000) >> 16);
    time.hours = static_cast<u8>((winTime & 0xF800) >> 11);
    time.minutes = static_cast<u8>((winTime & 0x7E0) >> 5);
    time.seconds = static_cast<u8>((winTime & 0x1F) * 2);

    return time;
}

XBOXINTERNALS_EXPORT MSTime TimetToMSTime(std::time_t time)
{
    // std::localtime returns a buffer shared by all threads; the _s/_r
    // variants fill our own.
    std::tm timeInfo {};
#ifdef _WIN32
    localtime_s(&timeInfo, &time);
#else
    localtime_r(&time, &timeInfo);
#endif

    // std::tm keeps its fields in range (seconds up to 60, months 0 to 11);
    // only the year needs a check.
    MSTime toReturn;
    toReturn.year = XboxInternals::Narrow<u16>(timeInfo.tm_year + 1900, "STFS: The year");
    toReturn.month = static_cast<u8>(timeInfo.tm_mon + 1);
    toReturn.monthDay = static_cast<u8>(timeInfo.tm_mday);
    toReturn.hours = static_cast<u8>(timeInfo.tm_hour);
    toReturn.minutes = static_cast<u8>(timeInfo.tm_min);
    toReturn.seconds = static_cast<u8>(timeInfo.tm_sec);

    return toReturn;
}

void WriteStfsVolumeDescriptorEx(StfsVolumeDescriptor *descriptor, BaseIO *io, u32 address)
{
    // volume descriptor position
    io->SetPosition(address);

    // Write size, padding and block separation
    u32 start = 0x240000;
    start |= descriptor->blockSeparation;
    io->WriteInt24(start);

    // Write the rest of the descriptor
    io->SwapEndian();
    io->Write(descriptor->fileTableBlockCount);
    io->SwapEndian();

    io->WriteInt24(descriptor->fileTableBlockNum, LittleEndian);
    io->Write(descriptor->topHashTableHash, 0x14);
    io->Write(descriptor->allocatedBlockCount);
    io->Write(descriptor->unallocatedBlockCount);
}

void WriteSvodVolumeDescriptorEx(SvodVolumeDescriptor *descriptor, BaseIO *io)
{
    // volume descriptor position
    io->SetPosition(0x379);
    io->SetEndian(LittleEndian);

    io->Write(descriptor->size);
    io->Write(descriptor->blockCacheElementCount);
    io->Write(descriptor->workerThreadProcessor);
    io->Write(descriptor->workerThreadPriority);

    io->Write(descriptor->rootHash, 0x14);

    io->Write(descriptor->flags);
    io->WriteInt24(descriptor->dataBlockCount, BigEndian);
    io->WriteInt24(descriptor->dataBlockOffset, LittleEndian);

    io->Write(descriptor->reserved, 5);

    io->SetEndian(BigEndian);
}

void ReadCertificateEx(Certificate *cert, BaseIO *io, u32 address)
{
    // seek to the address of the certificate
    io->SetPosition(address);

    cert->publicKeyCertificateSize = io->ReadWord();
    io->ReadBytes(cert->ownerConsoleID, 5);

    char tempPartNum[0x15] = {0};
    io->ReadBytes(reinterpret_cast<u8*>(tempPartNum), 0x11);
    // Keep all 17 bytes: part number (0xB) + reserved (4) + privileges (2).
    cert->ownerConsolePartNumber.assign(tempPartNum, 0x11);

    u32 temp = io->ReadDword();
    cert->ownerConsoleType = static_cast<ConsoleType>(temp & 3);
    cert->consoleTypeFlags = static_cast<ConsoleTypeFlags>(temp & 0xFFFFFFFC);
    if (cert->ownerConsoleType != DevKit && cert->ownerConsoleType != Retail)
        throw XboxInternals::Error("STFS: Invalid console type.\n");

    char tempGenDate[9] = {0};
    io->ReadBytes(reinterpret_cast<u8*>(tempGenDate), 8);
    cert->dateGeneration = std::string(tempGenDate);

    cert->publicExponent = io->ReadDword();
    io->ReadBytes(cert->publicModulus, 0x80);
    io->ReadBytes(cert->certificateSignature, 0x100);
    io->ReadBytes(cert->signature, 0x80);
}

void WriteCertificateEx(Certificate *cert, BaseIO *io, u32 address)
{
    // seek to the position of the certificate
    io->SetPosition(address);

    // Write the certificate
    io->Write(static_cast<u16>(cert->publicKeyCertificateSize));
    io->Write(cert->ownerConsoleID, 5);
    io->Write(cert->ownerConsolePartNumber, 0x11, false);
    u32 temp = static_cast<u32>(cert->consoleTypeFlags) | static_cast<u32>(cert->ownerConsoleType);
    io->Write(temp);
    io->Write(cert->dateGeneration, 0x8, false);
    io->Write(cert->publicExponent);
    io->Write(cert->publicModulus, 0x80);
    io->Write(cert->certificateSignature, 0x100);
    io->Write(cert->signature, 0x80);
}

XBOXINTERNALS_EXPORT std::string MagicToString(Magic magic)
{
    switch (magic)
    {
        case CON:
            return std::string("CON ");
        case LIVE:
            return std::string("LIVE");
        case PIRS:
            return std::string("PIRS");
        default:
            return std::string("N/A");
    }
}

XBOXINTERNALS_EXPORT std::string ConsoleTypeToString(ConsoleType type)
{
    switch (type)
    {
        case DevKit:
            return std::string("DevKit");
        case Retail:
            return std::string("Retail");
        default:
            throw XboxInternals::Error("STFS: Invalid console type.\n");
    }
}

XBOXINTERNALS_EXPORT std::string ContentTypeToString(ContentType type)
{
    switch (type)
    {
        case ArcadeGame:
            return std::string("Arcade Game");
        case AvatarAssetPack:
            return std::string("Avatar Asset Pack");
        case AvatarItem:
            return std::string("AvatarItem");
        case CacheFile:
            return std::string("Cache File");
        case CommunityGame:
            return std::string("Community Game");
        case GameDemo:
            return std::string("Game Demo");
        case GameOnDemand:
            return std::string("Game On Demand");
        case GamerPicture:
            return std::string("Gamer Picture");
        case GamerTitle:
            return std::string("Gamer Title");
        case GameTrailer:
            return std::string("Game Trailer");
        case GameVideo:
            return std::string("Game Video");
        case InstalledGame:
            return std::string("Installed Game");
        case Installer:
            return std::string("Installer");
        case IPTVPauseBuffer:
            return std::string("IPTV Pause Buffer");
        case LicenseStore:
            return std::string("License Store");
        case MarketPlaceContent:
            return std::string("Market Place Content");
        case Movie:
            return std::string("Movie");
        case MusicVideo:
            return std::string("Music Video");
        case PodcastVideo:
            return std::string("Podcast Video");
        case Profile:
            return std::string("Profile");
        case Publisher:
            return std::string("Publisher");
        case SavedGame:
            return std::string("Saved Game");
        case StorageDownload:
            return std::string("Storage Download");
        case Theme:
            return std::string("Theme");
        case Video:
            return std::string("Video");
        case ViralVideo:
            return std::string("Viral Video");
        case XboxDownload:
            return std::string("Xbox Download");
        case XboxOriginalGame:
            return std::string("Xbox Original Game");
        case XboxSavedGame:
            return std::string("Xbox Saved Game");
        case Xbox360Title:
            return std::string("Xbox360 Title");
        case XNA:
            return std::string("XNA");
        case ContentTypeUnknown:
        default:
            return std::string("Unknown");
    }
}


