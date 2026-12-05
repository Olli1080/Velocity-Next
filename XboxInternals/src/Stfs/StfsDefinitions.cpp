#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <XboxInternals/Export.h>
#include <XboxInternals/Narrow.h>

#include <algorithm>
#include <cmath>
#include <ctime>

namespace XboxInternals
{

void ReadStfsVolumeDescriptorEx(StfsVolumeDescriptor *descriptor, BaseIO *io, u32 address)
{
    // seek to the volume descriptor
    io->SetPosition(address);

    // read the descriptor
    descriptor->size = io->ReadByte();
    descriptor->reserved = io->ReadByte();
    descriptor->blockSeparation = io->ReadByte();

    io->SetEndian(EndianType::Little);

    descriptor->fileTableBlockCount = io->ReadWord();
    descriptor->fileTableBlockNum = io->ReadInt24();
    io->ReadBytes(descriptor->topHashTableHash, 0x14);

    io->SetEndian(EndianType::Big);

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
    descriptor->dataBlockCount = io->ReadInt24(EndianType::Big);
    // SvodCreateDevice reads the offset little-endian (low byte first),
    // unlike the big-endian dataBlockCount above.
    descriptor->dataBlockOffset = io->ReadInt24(EndianType::Little);

    io->ReadBytes(descriptor->reserved, 0x05);
}

XBOXINTERNALS_EXPORT std::string LicenseTypeToString(LicenseType type)
{
    switch (type)
    {
        case LicenseType::Unused:
            return std::string("Unused");
        case LicenseType::Unrestricted:
            return std::string("Unrestricted");
        case LicenseType::ConsoleProfileLicense:
            return std::string("ConsoleProfileLicense");
        case LicenseType::WindowsProfileLicense:
            return std::string("WindowsProfileLicense");
        case LicenseType::ConsoleLicense:
            return std::string("ConsoleLicense");
        case LicenseType::MediaFlags:
            return std::string("MediaFlags");
        case LicenseType::KeyVaultPrivileges:
            return std::string("KeyVaultPrivileges");
        case LicenseType::HyperVisorFlags:
            return std::string("HyperVisorFlags");
        case LicenseType::UserPrivileges:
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

XBOXINTERNALS_EXPORT MSTime LocalTimeToMSTime(std::chrono::local_seconds time)
{
    const std::chrono::local_days day = std::chrono::floor<std::chrono::days>(time);
    const std::chrono::year_month_day date(day);
    const std::chrono::hh_mm_ss<std::chrono::seconds> clock(time - day);

    // a valid date keeps month and day in range, and the clock below 24 hours
    MSTime toReturn;
    toReturn.year = XboxInternals::Narrow<u16>(static_cast<int>(date.year()), "STFS: The year");
    toReturn.month = static_cast<u8>(static_cast<unsigned>(date.month()));
    toReturn.monthDay = static_cast<u8>(static_cast<unsigned>(date.day()));
    toReturn.hours = static_cast<u8>(clock.hours().count());
    toReturn.minutes = static_cast<u8>(clock.minutes().count());
    toReturn.seconds = static_cast<u8>(clock.seconds().count());
    return toReturn;
}

XBOXINTERNALS_EXPORT MSTime CurrentMSTime()
{
    // The local time zone. std::chrono::current_zone() would do this, but
    // libstdc++ has it only from GCC 14 on; localtime_s/_r fill our own
    // std::tm, where std::localtime would return one shared by all threads.
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local {};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif

    using namespace std::chrono;
    const local_days day(year(local.tm_year + 1900) / month(static_cast<unsigned>(local.tm_mon + 1)) /
            static_cast<unsigned>(local.tm_mday));
    // tm_sec is 60 during a leap second; MSTime stores two-second units anyway
    return LocalTimeToMSTime(day + hours(local.tm_hour) + minutes(local.tm_min) +
            seconds(std::min(local.tm_sec, 59)));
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

    io->WriteInt24(descriptor->fileTableBlockNum, EndianType::Little);
    io->Write(descriptor->topHashTableHash, 0x14);
    io->Write(descriptor->allocatedBlockCount);
    io->Write(descriptor->unallocatedBlockCount);
}

void WriteSvodVolumeDescriptorEx(SvodVolumeDescriptor *descriptor, BaseIO *io)
{
    // volume descriptor position
    io->SetPosition(0x379);
    io->SetEndian(EndianType::Little);

    io->Write(descriptor->size);
    io->Write(descriptor->blockCacheElementCount);
    io->Write(descriptor->workerThreadProcessor);
    io->Write(descriptor->workerThreadPriority);

    io->Write(descriptor->rootHash, 0x14);

    io->Write(descriptor->flags);
    io->WriteInt24(descriptor->dataBlockCount, EndianType::Big);
    io->WriteInt24(descriptor->dataBlockOffset, EndianType::Little);

    io->Write(descriptor->reserved, 5);

    io->SetEndian(EndianType::Big);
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
    if (cert->ownerConsoleType != ConsoleType::DevKit && cert->ownerConsoleType != ConsoleType::Retail)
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
        case Magic::CON:
            return std::string("CON ");
        case Magic::LIVE:
            return std::string("LIVE");
        case Magic::PIRS:
            return std::string("PIRS");
        default:
            return std::string("N/A");
    }
}

XBOXINTERNALS_EXPORT std::string ConsoleTypeToString(ConsoleType type)
{
    switch (type)
    {
        case ConsoleType::DevKit:
            return std::string("DevKit");
        case ConsoleType::Retail:
            return std::string("Retail");
        default:
            throw XboxInternals::Error("STFS: Invalid console type.\n");
    }
}

XBOXINTERNALS_EXPORT std::string ContentTypeToString(ContentType type)
{
    switch (type)
    {
        case ContentType::ArcadeGame:
            return std::string("Arcade Game");
        case ContentType::AvatarAssetPack:
            return std::string("Avatar Asset Pack");
        case ContentType::AvatarItem:
            return std::string("AvatarItem");
        case ContentType::CacheFile:
            return std::string("Cache File");
        case ContentType::CommunityGame:
            return std::string("Community Game");
        case ContentType::GameDemo:
            return std::string("Game Demo");
        case ContentType::GameOnDemand:
            return std::string("Game On Demand");
        case ContentType::GamerPicture:
            return std::string("Gamer Picture");
        case ContentType::GamerTitle:
            return std::string("Gamer Title");
        case ContentType::GameTrailer:
            return std::string("Game Trailer");
        case ContentType::GameVideo:
            return std::string("Game Video");
        case ContentType::InstalledGame:
            return std::string("Installed Game");
        case ContentType::Installer:
            return std::string("Installer");
        case ContentType::IPTVPauseBuffer:
            return std::string("IPTV Pause Buffer");
        case ContentType::LicenseStore:
            return std::string("License Store");
        case ContentType::MarketPlaceContent:
            return std::string("Market Place Content");
        case ContentType::Movie:
            return std::string("Movie");
        case ContentType::MusicVideo:
            return std::string("Music Video");
        case ContentType::PodcastVideo:
            return std::string("Podcast Video");
        case ContentType::Profile:
            return std::string("Profile");
        case ContentType::Publisher:
            return std::string("Publisher");
        case ContentType::SavedGame:
            return std::string("Saved Game");
        case ContentType::StorageDownload:
            return std::string("Storage Download");
        case ContentType::Theme:
            return std::string("Theme");
        case ContentType::Video:
            return std::string("Video");
        case ContentType::ViralVideo:
            return std::string("Viral Video");
        case ContentType::XboxDownload:
            return std::string("Xbox Download");
        case ContentType::XboxOriginalGame:
            return std::string("Xbox Original Game");
        case ContentType::XboxSavedGame:
            return std::string("Xbox Saved Game");
        case ContentType::Xbox360Title:
            return std::string("Xbox360 Title");
        case ContentType::XNA:
            return std::string("XNA");
        case ContentType::Unknown:
        default:
            return std::string("Unknown");
    }
}

} // namespace XboxInternals
