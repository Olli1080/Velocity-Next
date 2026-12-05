#include <XboxInternals/Error.h>
#include <XboxInternals/Xex/Xex.h>
#include <XboxInternals/Utils.h>
#include <XboxInternals/Xex/XexLzxDecoder.h>
#include <XboxInternals/IO/XexZeroBasedCompressionIO.h>
#include <XboxInternals/IO/XexAesIO.h>

#include <botan/block_cipher.h>
#include <botan/hash.h>

#include <algorithm>
#include <limits>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <vector>

namespace XboxInternals
{

namespace fs = std::filesystem;

namespace
{
    // Ratings are single bytes in the file and the enums have gaps. Reading an
    // arbitrary byte into the enum and then comparing it is UB, so validate
    // against the known values and fall back to the "unrated" sentinel.
    template <typename Enum>
    Enum RatingOrUnrated(u8 value, std::initializer_list<Enum> valid, Enum unrated)
    {
        for (Enum candidate : valid)
        {
            if (static_cast<u8>(candidate) == value)
                return candidate;
        }
        return unrated;
    }

    // One AES-128-CBC block: decrypts bufferEnc into bufferDec (may alias) and
    // advances the IV. File-local so Xex.h does not need Botan's headers.
    void AesCbcDecrypt(Botan::BlockCipher *aes, u8 *initializationVector, const u8 *bufferEnc, u8 *bufferDec)
    {
        u8 encCopy[XEX_AES_BLOCK_SIZE];
        memcpy(encCopy, bufferEnc, XEX_AES_BLOCK_SIZE);

        // Copy to output buffer first, then decrypt in-place
        memcpy(bufferDec, bufferEnc, XEX_AES_BLOCK_SIZE);
        aes->decrypt(bufferDec);

        for (u32 x = 0; x < XEX_AES_BLOCK_SIZE; x++)
        {
            // xor the data with the old IV
            bufferDec[x] ^= initializationVector[x];

            // update the IV
            initializationVector[x] = encCopy[x];
        }
    }
}

Xex::Xex(BaseIO *io) :
    io(io), firstResourceFileAddr(0xFFFFFFFF),
    esrbRating(ESRBRating::RP), pegiRating(PEGIRating::Unrated), pegifiRating(PEGIFIRating::Unrated),
    pegiptRating(PEGIPTRating::Unrated), pegibbfcRating(PEGIBBFCRating::Unrated),
    oflcAURating(OFLCAURating::Unrated), oflcNZRating(OFLCNZRating::Unrated),
    imageBaseAddress(0), entryPoint(0), originalBaseAddress(0), defaultStackSize(0),
    defaultFileSystemCacheSize(0), defaultHeapSize(0), titleWorkspaceSize(0),
    encrypted(false), headerHashValid(false), encryptionState(XexEncryptionState::Decrypted), compressionState(XexCompressionState::Decompressed),
    compressedBlockSize(0), compressedBlock0Size(0), compressedBlock0Sha1()
{
    Parse();
}

Xex::Xex(std::string fileName) :
    io(nullptr), ownedIO(std::make_unique<FileIO>(fileName)), firstResourceFileAddr(0xFFFFFFFF),
    esrbRating(ESRBRating::RP), pegiRating(PEGIRating::Unrated), pegifiRating(PEGIFIRating::Unrated),
    pegiptRating(PEGIPTRating::Unrated), pegibbfcRating(PEGIBBFCRating::Unrated),
    oflcAURating(OFLCAURating::Unrated), oflcNZRating(OFLCNZRating::Unrated),
    imageBaseAddress(0), entryPoint(0), originalBaseAddress(0), defaultStackSize(0),
    defaultFileSystemCacheSize(0), defaultHeapSize(0), titleWorkspaceSize(0),
    encrypted(false), headerHashValid(false), encryptionState(XexEncryptionState::Decrypted), compressionState(XexCompressionState::Decompressed),
    compressedBlockSize(0), compressedBlock0Size(0), compressedBlock0Sha1()
{
    io = ownedIO.get();

    Parse();
}

Xex::~Xex()
{
    rawDataIO.reset();

    if (!rawDataPath.empty())
        std::remove(rawDataPath.c_str());
}

std::vector<std::string> Xex::GetSystemImportLibraries() const
{
    return systemImportLibraries;
}

std::vector<XexStaticLibraryInfo> Xex::GetStaticLibraries() const
{
    return staticLibraries;
}

std::vector<XexResourceFileEntry> Xex::GetResourceFileInfo() const
{
    return resourceFiles;
}

XexModuleFlag Xex::GetModuleFlags() const
{
    return header.moduleFlags;
}

ESRBRating Xex::GetEsrbRating() const
{
    return esrbRating;
}

std::string Xex::GetEsrbRatingText() const
{
    switch (esrbRating)
    {
        case ESRBRating::EC:
            return "EC";
        case ESRBRating::E:
            return "E";
        case ESRBRating::E10Plus:
            return "E10";
        case ESRBRating::T:
            return "T";
        case ESRBRating::M:
            return "M";
        default:
            return "RP";
    }
}

PEGIRating Xex::GetPegiRating() const
{
    return pegiRating;
}

std::string Xex::GetPegiRatingText() const
{
    switch (pegiRating)
    {
        case PEGIRating::Age3:
            return "3";
        case PEGIRating::Age7:
            return "7";
        case PEGIRating::Age12:
            return "12";
        case PEGIRating::Age16:
            return "16";
        case PEGIRating::Age18:
            return "18";
        default:
            return "Unrated";
    }
}

OFLCAURating Xex::GetOflcAURating() const
{
    return oflcAURating;
}

std::string Xex::GetOflcAURatingText() const
{
    switch (oflcAURating)
    {
        case OFLCAURating::G:
            return "G";
        case OFLCAURating::PG:
            return "PG";
        case OFLCAURating::M:
            return "M";
        case OFLCAURating::MA15Plus:
            return "MA15";
        default:
            return "Unrated";
    }
}

OFLCNZRating Xex::GetOflcNZRating() const
{
    return oflcNZRating;
}

std::string Xex::GetOflcNZRatingText() const
{
    switch (oflcNZRating)
    {
        case OFLCNZRating::G:
            return "G";
        case OFLCNZRating::PG:
            return "PG";
        case OFLCNZRating::M:
            return "M";
        case OFLCNZRating::MA15Plus:
            return "MA15";
        case OFLCNZRating::R16:
            return "R16";
        default:
            return "Unrated";
    }
}

std::string Xex::GetOriginalPEImageName() const
{
    return originalPEImageName;
}

u32 Xex::GetImageBaseAddress() const
{
    return imageBaseAddress;
}

u32 Xex::GetEntryPoint() const
{
    return entryPoint;
}

u32 Xex::GetOriginalBaseAddress() const
{
    return originalBaseAddress;
}

u32 Xex::GetDefaultStackSize() const
{
    return defaultStackSize;
}

u32 Xex::GetDefaultFileSystemCacheSize() const
{
    return defaultFileSystemCacheSize;
}

u32 Xex::GetDefaultHeapSize() const
{
    return defaultHeapSize;
}

u32 Xex::GetTitleWorkspaceSize() const
{
    return titleWorkspaceSize;
}

XexAllowedMediaType Xex::GetAllowedMediaTypes() const
{
    return securityInfo.allowedMediaTypes;
}

void Xex::ExtractBaseImageFile(std::string outPath)
{
    BaseIO *rawIO = GetRawDataIO();
    // GetRawDataIO returns the original file positioned at the header for a
    // plain image, but a temp file starting at 0 for a compressed/encrypted
    // one. Subtracting dataAddress from the temp length truncates the output.
    const u64 dataStart = (rawIO == io) ? header.dataAddress : 0;
    const u64 rawLength = rawIO->Length();
    const u64 available = rawLength > dataStart ? rawLength - dataStart : 0;

    // The logical image size is authoritative; never read past the raw data.
    u64 baseImageSize = securityInfo.imageSize;
    if (baseImageSize == 0 || baseImageSize > available)
        baseImageSize = available;

    // if there are resources then the PE file runs right up until the first resource
    if (firstResourceFileAddr != 0xFFFFFFFF)
    {
        const u64 imageBase = GetImageBaseAddress();
        if (firstResourceFileAddr < imageBase)
            throw XboxInternals::Error("XEX: Resource address is below the image base.");
        const u64 firstResourceFileDataOffset = firstResourceFileAddr - imageBase;
        if (firstResourceFileDataOffset > baseImageSize)
            throw XboxInternals::Error("XEX: Resource address is outside the image.");
        baseImageSize = firstResourceFileDataOffset;
    }

    if (baseImageSize > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("XEX: Base image is too large to extract.");

    ExtractFromRawData(outPath, 0, static_cast<u32>(baseImageSize));
}

void Xex::ExtractResource(std::string resourceName, std::string outPath)
{
    // get the resource info
    XexResourceFileEntry entry;
    bool found = false;
    for (size_t i = 0; i < resourceFiles.size(); i++)
    {
        XexResourceFileEntry curEntry = resourceFiles.at(i);
        if (curEntry.name == resourceName)
        {
            found = true;
            entry = curEntry;
        }
    }

    if (!found)
        throw XboxInternals::Error("XEX: Couldn't find resource to extract.");

    const u64 imageBase = GetImageBaseAddress();
    if (entry.address < imageBase)
        throw XboxInternals::Error("XEX: Resource address is below the image base.");
    const u64 resourceOffset = entry.address - imageBase;

    BaseIO *rawIO = GetRawDataIO();
    const u64 dataStart = (rawIO == io) ? header.dataAddress : 0;
    const u64 rawLength = rawIO->Length();
    const u64 available = rawLength > dataStart ? rawLength - dataStart : 0;
    if (resourceOffset > available || entry.size > available - resourceOffset ||
        resourceOffset > std::numeric_limits<u32>::max() || entry.size > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("XEX: Resource is outside the image.");

    ExtractFromRawData(outPath, static_cast<u32>(resourceOffset), entry.size);
}

void Xex::ExtractData(std::string path)
{
    if (compressionState == XexCompressionState::Decompressed && IsEncrypted())
        ExtractDecryptedData(path);
    else if (compressionState == XexCompressionState::Compressed)
        ExtractDecompressedData(path);
    else if (compressionState == XexCompressionState::Supercompressed)
        ExtractCompressedData(path);
    else if (compressionState == XexCompressionState::DeltaCompressed)
        throw XboxInternals::Error("XEX: Delta compression (type 3) is not supported yet.\n");
    else if (compressionState == XexCompressionState::Decompressed)
    {
        // Plain, unencrypted image: copy the raw bytes after the header. The
        // old ExtractData2 handled this case; keep it so the alias does not
        // silently return without writing a file.
        const u64 dataStart = header.dataAddress;
        const u64 fileLength = io->Length();
        if (dataStart > fileLength)
            throw XboxInternals::Error("XEX: Data starts past the end of the file.\n");

        const u64 dataSize = fileLength - dataStart;
        if (dataSize > std::numeric_limits<u32>::max())
            throw XboxInternals::Error("XEX: Extracted data is too large.\n");

        ExtractFromRawData(path, 0, static_cast<u32>(dataSize));
    }
}

void Xex::ExtractDecryptedData(std::string path) const
{
    u8 bufferEnc[XEX_AES_BLOCK_SIZE];
    u8 bufferDec[XEX_AES_BLOCK_SIZE];

    // set up the cipher
    auto aes = Botan::BlockCipher::create("AES-128");
    aes->set_key(decryptedKey, XEX_AES_BLOCK_SIZE);

    // seek to the beginning of the data
    io->SetPosition(header.dataAddress);

    // calculate how many blocks there are
    const u64 fileLength = io->Length();
    if (header.dataAddress > fileLength)
        throw XboxInternals::Error("XEX: Data starts past the end of the file.\n");
    u32 blockCount = static_cast<u32>(
            (fileLength - header.dataAddress) / XEX_AES_BLOCK_SIZE);

    // open an out file
    FileIO outFile(path, true);

    // decrypt the data (AES-128 cbc)
    u8 initializationVector[XEX_AES_BLOCK_SIZE] = {0};
    for (u32 i = 0; i < blockCount; i++)
    {
        io->ReadBytes(bufferEnc, XEX_AES_BLOCK_SIZE);
        AesCbcDecrypt(aes.get(), initializationVector, bufferEnc, bufferDec);

        outFile.Write(bufferDec, XEX_AES_BLOCK_SIZE);
    }

    outFile.Close();
}

void Xex::ExtractDecompressedData(std::string path)
{
    std::vector<u8> copyBuffer(XEX_COPY_BUFFER_SIZE);
    FileIO outFile(path, true);

    // if it's encrypted we'll have to decrypt it
    auto aes = Botan::BlockCipher::create("AES-128");
    u8 iv[XEX_AES_BLOCK_SIZE] = {0};
    aes->set_key(decryptedKey, XEX_AES_BLOCK_SIZE);

    // seek to the beginning of the data
    io->SetPosition(header.dataAddress);

    u64 produced = 0;

    // decompress the data
    for (u32 i = 0; i < compressionBlocks.size(); i++)
    {
        XexCompressionBlock block = compressionBlocks.at(i);

        // Check the whole run before writing anything. A corrupt table could
        // otherwise make us write up to 4 GiB per entry before the final size
        // check, and a u32 sum could wrap past imageSize. The kernel clamps
        // an overrunning run instead; rejecting the table is deliberate.
        const u64 blockTotal = static_cast<u64>(block.size) + block.nullSize;
        if (blockTotal > static_cast<u64>(securityInfo.imageSize) - produced)
            throw XboxInternals::Error("XEX: The compression block table exceeds the image size.\n");

        // XeCryptAesCbc decrypts only len>>4 blocks and leaves a partial tail
        // as ciphertext; the loader carries the IV across chunks and runs but
        // never carries partial blocks. We reject a non-block-aligned run
        // instead of writing ciphertext into the extracted image. Retail runs
        // are page-aligned, so this only affects hand-built files.
        if (IsEncrypted() && block.size % XEX_AES_BLOCK_SIZE != 0)
            throw XboxInternals::Error("XEX: Encrypted type-1 run is not AES-block aligned.\n");

        // determine how many copy iterations it will take
        u32 copyIterations = block.size / XEX_COPY_BUFFER_SIZE;
        if (block.size % XEX_COPY_BUFFER_SIZE != 0)
            copyIterations++;

        // copy over the data
        for (u32 x = 0; x < copyIterations; x++)
        {
            // determine the amount of bytes to copy
            u32 bytesToCopy = XEX_COPY_BUFFER_SIZE;
            if (x + 1 == copyIterations && block.size % XEX_COPY_BUFFER_SIZE != 0)
                bytesToCopy = block.size % XEX_COPY_BUFFER_SIZE;

            // read in the data
            io->ReadBytes(copyBuffer.data(), bytesToCopy);

            // decrypt it if necessary; the IV stays chained across buffers
            if (IsEncrypted())
            {
                u32 aesBlocksInBuffer = bytesToCopy / XEX_AES_BLOCK_SIZE;
                for (u32 y = 0; y < aesBlocksInBuffer; y++)
                {
                    u8 *currentAesBlock = copyBuffer.data() + y * XEX_AES_BLOCK_SIZE;
                    AesCbcDecrypt(aes.get(), iv, currentAesBlock, currentAesBlock);
                }
            }

            outFile.WriteBytes(copyBuffer.data(), bytesToCopy);
        }

        // calculate the copy iterations for the null data
        std::fill(copyBuffer.begin(), copyBuffer.end(), 0);
        copyIterations = block.nullSize / XEX_COPY_BUFFER_SIZE;
        if (block.nullSize % XEX_COPY_BUFFER_SIZE != 0)
            copyIterations++;

        // write all the null data
        for (u32 x = 0; x < copyIterations; x++)
        {
            // determine the amount of bytes to copy
            u32 bytesToCopy = XEX_COPY_BUFFER_SIZE;
            if (x + 1 == copyIterations && block.nullSize % XEX_COPY_BUFFER_SIZE != 0)
                bytesToCopy = block.nullSize % XEX_COPY_BUFFER_SIZE;

            outFile.WriteBytes(copyBuffer.data(), bytesToCopy);
        }

        produced += block.size;
        produced += block.nullSize;
    }

    // The block table only covers the initialised part of the image; the
    // kernel zeroes the rest of the destination (XexpLoadRawImage). Title
    // images can stop short of imageSize (Default.xex: 32 KiB).
    if (produced > securityInfo.imageSize)
        throw XboxInternals::Error("XEX: The compression block table exceeds the image size.\n");

    if (produced < securityInfo.imageSize)
    {
        std::fill(copyBuffer.begin(), copyBuffer.end(), 0);
        u64 remaining = securityInfo.imageSize - produced;
        while (remaining > 0)
        {
            const u32 chunk = static_cast<u32>(
                    std::min<u64>(remaining, copyBuffer.size()));
            outFile.WriteBytes(copyBuffer.data(), chunk);
            remaining -= chunk;
        }
    }

    outFile.Close();
}

void Xex::ExtractData2(std::string path)
{
    // Legacy alias. Keep one extraction path so the size/bounds checks cannot
    // diverge between ExtractData and ExtractData2.
    ExtractData(std::move(path));
}

bool Xex::HasRegion(XexRegion region)
{
    return XboxInternals::HasFlag(securityInfo.regions, region);
}

void Xex::SetRegion(XexRegion region)
{
    securityInfo.regions |= region;
}

XexImageFlag Xex::GetImageFlags() const
{
    return securityInfo.imageFlags;
}

u32 Xex::GetImageSize() const
{
    return securityInfo.imageSize;
}

u8 *Xex::GetMediaID()
{
    return securityInfo.mediaID;
}

u8 *Xex::GetKey()
{
    return securityInfo.key;
}

u8 *Xex::GetHeaderHash()
{
    return securityInfo.headerHash;
}

bool Xex::IsHeaderHashValid() const
{
    return headerHashValid;
}

u8 *Xex::GetLANKey()
{
    return lanKey;
}

u32 Xex::GetTitleID() const
{
    return executionInfo.titleID;
}

XexEncryptionState Xex::GetEncryptionState() const
{
    return encryptionState;
}

std::string Xex::GetEncryptionStateStr() const
{
    switch (encryptionState)
    {
        case XexEncryptionState::RetailEncrypted:
            return "Retail Encrypted";
        case XexEncryptionState::DevKitEncrypted:
            return "DevKit Encrypted";
        case XexEncryptionState::Decrypted:
            return "Decrypted";
        default:
            throw XboxInternals::Error("XEX: Unknown encryption state");
    }
}

bool Xex::IsEncrypted() const
{
    return encrypted;
}

XexCompressionState Xex::GetCompressionState() const
{
    return compressionState;
}

std::string Xex::GetCompressionStateStr() const
{
    switch (compressionState)
    {
        case XexCompressionState::Compressed:
            return "Compressed";
        case XexCompressionState::Supercompressed:
            return "Super compressed";
        case XexCompressionState::DeltaCompressed:
            return "Delta compressed";
        case XexCompressionState::Decompressed:
            return "Decompressed";
        default:
            throw XboxInternals::Error("XEX: Invalid compression state.");
    }
}

void Xex::Parse()
{
    io->SetPosition(0);
    io->SetEndian(EndianType::Big);

    // read the header
    header.magic = io->ReadDword();
    if (header.magic != XEX_HEADER_MAGIC)
        throw XboxInternals::Error("XEX: Invalid header magic.");
    header.moduleFlags = static_cast<XexModuleFlag>(io->ReadDword());
    header.dataAddress = io->ReadDword();
    header.reserved = io->ReadDword();
    header.headerAddress = io->ReadDword();
    header.optionalHeaderEntryCount = io->ReadDword();

    // read in all the optional header entries
    for (u32 i = 0; i < header.optionalHeaderEntryCount; i++)
        ParseOptionalHeaderEntry(i);

    // read the security info
    const u64 fileLength = io->Length();
    if (header.headerAddress >= header.dataAddress ||
        static_cast<u64>(header.headerAddress) + 0x184 > fileLength)
        throw XboxInternals::Error("XEX: Invalid security header offset.");

    io->SetPosition(header.headerAddress);
    securityInfo.size = io->ReadDword();
    securityInfo.imageSize = io->ReadDword();
    io->ReadBytes(securityInfo.pirsRsaSignature, 0x100);
    securityInfo.imageInfoSize = io->ReadDword();
    securityInfo.imageFlags = static_cast<XexImageFlag>(io->ReadDword());
    securityInfo.loadAddress = io->ReadDword();
    io->ReadBytes(securityInfo.sectionHash, 0x14);
    securityInfo.importTableSize = io->ReadDword();
    io->ReadBytes(securityInfo.importTableHash, 0x14);
    io->ReadBytes(securityInfo.mediaID, 0x10);
    io->ReadBytes(securityInfo.key, XEX_AES_BLOCK_SIZE);
    securityInfo.exportTableSize = io->ReadDword();
    io->ReadBytes(securityInfo.headerHash, 0x14);
    securityInfo.regions = static_cast<XexRegion>(io->ReadDword());
    securityInfo.allowedMediaTypes = static_cast<XexAllowedMediaType>(io->ReadDword());

    // XexpVerifyXexHeaders. The header hash does not depend on the image key,
    // so it also verifies images whose data uses an unsupported key.
    headerHashValid = VerifyHeaderHash();

    // Always try to determine which encryption key is used
    // Note: Some XEX files have encrypted=0 in BaseFileDescriptor but are still encrypted!
    const u8 *key = XEX_RETAIL_KEY;

    // preserve the position in the file, the key probes change it
    u64 position = io->GetPosition();

    if (compressionState == XexCompressionState::Supercompressed)
    {
        // A compressed image does not start with a DOS header, so the MZ probe
        // below cannot work: identify the key with the signed digest of the
        // first compressed block instead (see SelectCompressedImageKey).
        key = SelectCompressedImageKey();
    }
    else if (TryKey(XEX_RETAIL_KEY))
    {
        encryptionState = XexEncryptionState::RetailEncrypted;
        key = XEX_RETAIL_KEY;
    }
    else if (TryKey(XEX_DEVKIT_KEY))
    {
        encryptionState = XexEncryptionState::DevKitEncrypted;
        key = XEX_DEVKIT_KEY;
    }
    else
    {
        // Neither key worked - might be unencrypted or use a different encryption
        encryptionState = XexEncryptionState::Decrypted;
        // Keep key as RETAIL_KEY for the session key decryption below
    }

    io->SetPosition(position);

    // decrypt the key in the file (always done, even if data isn't encrypted)
    auto aes = Botan::BlockCipher::create("AES-128");
    aes->set_key(key, XEX_AES_BLOCK_SIZE);
    memcpy(decryptedKey, securityInfo.key, XEX_AES_BLOCK_SIZE);
    aes->decrypt(decryptedKey);

    // determine the page size
    if (XboxInternals::HasFlag(securityInfo.imageFlags, XexImageFlag::PageSize4KB))
        pageSize = 0x1000;
    else
        pageSize = 0x10000;

    // read the sections
    u32 sectionCount = io->ReadDword();
    for (u32 i = 0; i < sectionCount; i++)
    {
        XexSectionEntry entry;

        // the bottom 4 bits are the type, the rest are the size of the entry in pages
        u32 entryInfo = io->ReadDword();

        const auto sectionType = static_cast<XexSectionType>(entryInfo & 0x0F);
        const bool known = sectionType == XexSectionType::Code || sectionType == XexSectionType::Data ||
                sectionType == XexSectionType::ReadOnlyData;
        entry.type = known ? sectionType : XexSectionType::Unknown;
        entry.totalSize = (entryInfo >> 4) * pageSize;

        io->ReadBytes(entry.hash, 0x14);
        sections.push_back(entry);
    }
}

void Xex::ParseOptionalHeaderEntry(int index)
{
    // seek to the beginning of the entry
    io->SetPosition(XEX_HEADER_SIZE + index * XEX_OPTIONAL_HEADER_ENTRY_SIZE);

    // The enum's underlying type is u32, so any id read from the file is a
    // valid value of it; unknown ones go to the default branch.
    const auto headerId = static_cast<XexOptionHeaderEntryID>(io->ReadDword());
    const u32 headerData = io->ReadDword();

    switch (headerId)
    {
        case XexOptionHeaderEntryID::SystemImportLibraries:
            ParseSystemImportLibraryTable(headerData);
            break;
        case XexOptionHeaderEntryID::RatingInformation:
            ParseRatingInformation(headerData);
            break;
        case XexOptionHeaderEntryID::StaticLibraries:
            ParseStaticLibraryTable(headerData);
            break;
        case XexOptionHeaderEntryID::OriginalPEImageName:
            ParseOriginalPEImageName(headerData);
            break;
        case XexOptionHeaderEntryID::ResourceInfo:
            ParseResourceFileTable(headerData);
            break;
        case XexOptionHeaderEntryID::ChecksumInformation:
        case XexOptionHeaderEntryID::TLSData:
        case XexOptionHeaderEntryID::PageHeapData:
        case XexOptionHeaderEntryID::CallcapInformation:
        case XexOptionHeaderEntryID::FastcapInformation:
        case XexOptionHeaderEntryID::Xbox360Logo:
            // These optional headers are not currently processed
            break;
        case XexOptionHeaderEntryID::BaseFileDescriptor:
            ParseBaseFileDescriptor(headerData);
            break;
        case XexOptionHeaderEntryID::ExecutionInfo:
            ParseExecutionInfo(headerData);
            break;
        case XexOptionHeaderEntryID::LANKey:
            ParseLANKey(headerData);
            break;
        case XexOptionHeaderEntryID::ImageBaseAddress:
            imageBaseAddress = headerData;
            break;
        case XexOptionHeaderEntryID::EntryPoint:
            entryPoint = headerData;
            break;
        case XexOptionHeaderEntryID::OriginalBaseAddress:
            originalBaseAddress = headerData;
            break;
        case XexOptionHeaderEntryID::DefaultStackSize:
            defaultStackSize = headerData;
            break;
        case XexOptionHeaderEntryID::DefaultFileSystemCacheSize:
            defaultFileSystemCacheSize = headerData;
            break;
        case XexOptionHeaderEntryID::DefaultHeapSize:
            defaultHeapSize = headerData;
            break;
        case XexOptionHeaderEntryID::TitleWorkspaceSize:
            titleWorkspaceSize = headerData;
            break;
    }
}

void Xex::ParseSystemImportLibraryTable(u32 address)
{
    io->SetPosition(address);

    // unknown
    io->ReadDword();

    /*u32 totalLength = */ io->ReadDword();
    u32 importLibraryCount = io->ReadDword();

    // read the import library names
    for (u32 i = 0; i < importLibraryCount; i++)
        systemImportLibraries.push_back(io->ReadString());
}

void Xex::ParseRatingInformation(u32 address)
{
    io->SetPosition(address);

    esrbRating = RatingOrUnrated<ESRBRating>(io->ReadByte(),
            { ESRBRating::EC, ESRBRating::E, ESRBRating::E10Plus, ESRBRating::T, ESRBRating::M, ESRBRating::RP }, ESRBRating::RP);
    pegiRating = RatingOrUnrated<PEGIRating>(io->ReadByte(),
            { PEGIRating::Age3, PEGIRating::Age7, PEGIRating::Age12, PEGIRating::Age16, PEGIRating::Age18, PEGIRating::Unrated }, PEGIRating::Unrated);
    pegifiRating = RatingOrUnrated<PEGIFIRating>(io->ReadByte(),
            { PEGIFIRating::Age3, PEGIFIRating::Age7, PEGIFIRating::Age11, PEGIFIRating::Age15, PEGIFIRating::Age18, PEGIFIRating::Unrated }, PEGIFIRating::Unrated);
    pegiptRating = RatingOrUnrated<PEGIPTRating>(io->ReadByte(),
            { PEGIPTRating::Age4, PEGIPTRating::Age6, PEGIPTRating::Age12, PEGIPTRating::Age16, PEGIPTRating::Age18, PEGIPTRating::Unrated }, PEGIPTRating::Unrated);
    pegibbfcRating = RatingOrUnrated<PEGIBBFCRating>(io->ReadByte(),
            { PEGIBBFCRating::Age3, PEGIBBFCRating::Age4, PEGIBBFCRating::Age7, PEGIBBFCRating::Age8, PEGIBBFCRating::Age12, PEGIBBFCRating::Age15,
              PEGIBBFCRating::Age16, PEGIBBFCRating::Age18, PEGIBBFCRating::Unrated }, PEGIBBFCRating::Unrated);

    /*Cero*/	io->ReadByte();
    /*USK*/		io->ReadByte();

    oflcAURating = RatingOrUnrated<OFLCAURating>(io->ReadByte(),
            { OFLCAURating::G, OFLCAURating::PG, OFLCAURating::M, OFLCAURating::MA15Plus, OFLCAURating::Unrated }, OFLCAURating::Unrated);
    oflcNZRating = RatingOrUnrated<OFLCNZRating>(io->ReadByte(),
            { OFLCNZRating::G, OFLCNZRating::PG, OFLCNZRating::M, OFLCNZRating::MA15Plus, OFLCNZRating::R16, OFLCNZRating::Unrated },
            OFLCNZRating::Unrated);

    // there are more
}

void Xex::ParseStaticLibraryTable(u32 address)
{
    io->SetPosition(address);

    u32 staticLibraryStructSize = io->ReadDword();
    if (staticLibraryStructSize < 4)
        return;
    u32 libraryCount = (staticLibraryStructSize - 4) / XEX_STATIC_LIBRARY_ENTRY_SIZE;

    for (u32 i = 0; i < libraryCount; i++)
    {
        XexStaticLibraryInfo staticLibInfo;
        staticLibInfo.name = io->ReadString(8);

        staticLibInfo.version.major = io->ReadWord();
        staticLibInfo.version.minor = io->ReadWord();
        staticLibInfo.version.build = io->ReadWord();
        staticLibInfo.version.revision = io->ReadWord();

        staticLibraries.push_back(staticLibInfo);
    }
}

void Xex::ParseOriginalPEImageName(u32 address)
{
    // seek past the length at the beginning
    io->SetPosition(address + 4);

    originalPEImageName = io->ReadString();
}

void Xex::ParseResourceFileTable(u32 address)
{
    io->SetPosition(address);
    u32 tableSize = io->ReadDword();
    if (tableSize < 4)
        return;
    u32 entryCount = (tableSize - 4) / XEX_RESOURCE_FILE_ENTRY_SIZE;

    for (u32 i = 0; i < entryCount; i++)
    {
        // read the info from the file table
        XexResourceFileEntry entry;
        entry.name = io->ReadString(8);
        entry.address = io->ReadDword();
        entry.size = io->ReadDword();

        if (entry.address < firstResourceFileAddr)
            firstResourceFileAddr = entry.address;

        resourceFiles.push_back(entry);
    }
}

void Xex::ParseBaseFileDescriptor(u32 address)
{
    io->SetPosition(address);

    u32 baseFileDescriptorSize = io->ReadDword();
    if (baseFileDescriptorSize < 8)
        throw XboxInternals::Error("XEX: Invalid base file descriptor size.\n");

    encrypted = !!(io->ReadWord());
    const u16 compression = io->ReadWord();
    if (compression > XboxInternals::ToUnderlying(XexCompressionState::DeltaCompressed))
        throw XboxInternals::Error("XEX: Unknown compression state.\n");
    compressionState = static_cast<XexCompressionState>(compression);

    // Type 1 (raw/zero-based) uses 8-byte blocks. Type 2 uses a digest-chained
    // 24-byte layout whose per-block sizes/digests live in the blocks
    // themselves; only the first block is described here. Type 3 is not
    // supported and is left unparsed.
    if (compressionState == XexCompressionState::Compressed)
    {
        if (baseFileDescriptorSize < 0x10 ||
            (baseFileDescriptorSize - 8) % XEX_COMPRESSION_BLOCK_SIZE != 0)
            throw XboxInternals::Error("XEX: Invalid compression block table.\n");

        // XexpLoadRawImage requires the descriptor to end in a zero dword and
        // stops at the first block whose nullSize is zero; trailing entries are
        // not consumed.
        const u64 descriptorEnd = static_cast<u64>(address) + baseFileDescriptorSize;
        if (descriptorEnd > io->Length())
            throw XboxInternals::Error("XEX: Compression block table is outside the file.\n");

        io->SetPosition(static_cast<u32>(descriptorEnd - 4));
        if (io->ReadDword() != 0)
            throw XboxInternals::Error("XEX: Compression block table has no terminator.\n");

        io->SetPosition(address + 8);
        const u32 blockCount = (baseFileDescriptorSize - 8) / XEX_COMPRESSION_BLOCK_SIZE;
        for (u32 i = 0; i < blockCount; i++)
        {
            XexCompressionBlock block;
            block.size = io->ReadDword();
            block.nullSize = io->ReadDword();

            compressionBlocks.push_back(block);
            if (block.nullSize == 0)
                break;
        }
    }
    else if (compressionState == XexCompressionState::Supercompressed)
    {
        if (baseFileDescriptorSize < 0x24)
            throw XboxInternals::Error("XEX: Invalid LZX base file descriptor size.\n");

        compressedBlockSize = io->ReadDword();
        compressedBlock0Size = io->ReadDword();
        io->ReadBytes(compressedBlock0Sha1, sizeof(compressedBlock0Sha1));

        // the kernel requires a power of two here (XexpLoadCompressedImage)
        if (compressedBlockSize == 0 || (compressedBlockSize & (compressedBlockSize - 1)) != 0)
            throw XboxInternals::Error("XEX: Invalid LZX block size.\n");

        if (compressedBlock0Size < 0x18)
            throw XboxInternals::Error("XEX: Invalid LZX first block size.\n");
    }
}

void Xex::ParseLANKey(u32 address)
{
    io->SetPosition(address);
    io->ReadBytes(lanKey, XEX_LAN_KEY_SIZE);
}

void Xex::ParseExecutionInfo(u32 address)
{
    io->SetPosition(address);

    executionInfo.mediaID = io->ReadDword();
    executionInfo.version = io->ReadDword();
    executionInfo.baseVersion = io->ReadDword();
    executionInfo.titleID = io->ReadDword();
    executionInfo.executionTable = io->ReadByte();
    executionInfo.platform = io->ReadByte();
    executionInfo.discNumber = io->ReadByte();
    executionInfo.discCount = io->ReadByte();
    executionInfo.savegameID = io->ReadDword();
}

void Xex::ExtractFromRawData(std::string outPath, u32 address, u32 size)
{
    BaseIO *rawIO = GetRawDataIO();
    const u64 offset = rawIO->GetPosition();

    rawIO->SetPosition(offset + address);

    // extract the data
    std::vector<u8> copyBuffer(XEX_COPY_BUFFER_SIZE);

    // determine how many copy iterations it will take
    u32 copyIterations = size / XEX_COPY_BUFFER_SIZE;
    if (size % XEX_COPY_BUFFER_SIZE != 0)
        copyIterations++;

    FileIO outFile(outPath, true);
    for (u32 i = 0; i < copyIterations; i++)
    {
        // determine the amount of bytes to copy
        u32 bytesToCopy = XEX_COPY_BUFFER_SIZE;
        if (i + 1 == copyIterations && size % XEX_COPY_BUFFER_SIZE != 0)
            bytesToCopy = size % XEX_COPY_BUFFER_SIZE;

    rawIO->ReadBytes(copyBuffer.data(), bytesToCopy);
    outFile.WriteBytes(copyBuffer.data(), bytesToCopy);
    }

    outFile.Close();
}

bool Xex::TryKey(const u8 *key)
{
    auto aes = Botan::BlockCipher::create("AES-128");
    u8 decryptedKeyBuffer[XEX_AES_BLOCK_SIZE];

    // First decrypt the key from the XEX header
    aes->set_key(key, XEX_AES_BLOCK_SIZE);
    memcpy(decryptedKeyBuffer, securityInfo.key, XEX_AES_BLOCK_SIZE);
    aes->decrypt(decryptedKeyBuffer);

    // Now set up AES with the decrypted key
    aes->set_key(decryptedKeyBuffer, XEX_AES_BLOCK_SIZE);

    u8 iv[XEX_AES_BLOCK_SIZE] = {0};
    u8 encryptedBuffer[XEX_AES_BLOCK_SIZE] = {0};
    u8 decryptedBuffer[XEX_AES_BLOCK_SIZE] = {0};

    // read in the first block
    io->SetPosition(header.dataAddress);
    io->ReadBytes(encryptedBuffer, XEX_AES_BLOCK_SIZE);

    // Use CBC decrypt helper
    AesCbcDecrypt(aes.get(), iv, encryptedBuffer, decryptedBuffer);

    // check to see if the windows PE magic is there
    MemoryIO peIO(decryptedBuffer, XEX_AES_BLOCK_SIZE);
    peIO.SetEndian(EndianType::Big);

    u16 magic = peIO.ReadWord();
    return (magic == 0x4D5A); 	// 'MZ'
}

void Xex::ComputeSha1(const u8 *data, size_t length, u8 *outHash)
{
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");
    sha1->update(data, length);
    sha1->final(outHash);
}

bool Xex::VerifyHeaderHash()
{
    const u64 fileLength = io->Length();
    const u64 securityOffset = header.headerAddress;
    const u64 headerSize = header.dataAddress;

    // XexpVerifyXexHeaders hashes the part of the header after the RSA-signed
    // block and then the part before it; the signed block itself (which holds
    // the hash field) is skipped.
    if (securityOffset > headerSize || headerSize > fileLength)
        return false;
    if (securityInfo.size < 0x184 || securityInfo.size > headerSize - securityOffset)
        return false;
    if (securityInfo.imageInfoSize > headerSize - securityOffset - 0x184)
        return false;
    if (securityOffset + 0x17C > headerSize)
        return false;

    const size_t headLength = static_cast<size_t>(securityOffset + 8);
    const size_t tailLength = static_cast<size_t>(headerSize - securityOffset - 0x17C);

    const u64 resume = io->GetPosition();

    std::vector<u8> buffer(headLength + tailLength);
    io->SetPosition(securityOffset + 0x17C);
    io->ReadBytes(buffer.data(), static_cast<u32>(tailLength));
    io->SetPosition(0);
    io->ReadBytes(buffer.data() + tailLength, static_cast<u32>(headLength));
    io->SetPosition(resume);

    u8 digest[0x14];
    ComputeSha1(buffer.data(), buffer.size(), digest);
    return memcmp(digest, securityInfo.headerHash, sizeof(digest)) == 0;
}

void Xex::ComputeImageKey(const u8 *masterKey, u8 *imageKey) const
{
    auto aes = Botan::BlockCipher::create("AES-128");
    aes->set_key(masterKey, XEX_AES_BLOCK_SIZE);

    // image key = AES-128-ECB of the per-file key in the security page
    memcpy(imageKey, securityInfo.key, XEX_AES_BLOCK_SIZE);
    aes->decrypt(imageKey);
}

const u8 *Xex::SelectCompressedImageKey()
{
    const u64 fileLength = io->Length();

    if (header.dataAddress >= fileLength)
        throw XboxInternals::Error("XEX: Compressed data starts past the end of the file.\n");

    if (compressedBlock0Size > fileLength - header.dataAddress)
        throw XboxInternals::Error("XEX: The first compressed block is larger than the file.\n");

    // read the first block as it is stored in the file
    std::vector<u8> block0(compressedBlock0Size);
    io->SetPosition(header.dataAddress);
    io->ReadBytes(block0.data(), compressedBlock0Size);

    // The payload of a type 2 image does not start with "MZ", so the SHA-1 of
    // block 0 from the signed base-file descriptor is the only reliable key
    // probe. Try the plaintext first (the descriptor's encryption flag is not
    // always trustworthy) and then the two master keys.
    const u8 *masterKeys[3] = { nullptr, XEX_RETAIL_KEY, XEX_DEVKIT_KEY };
    const XexEncryptionState states[3] = { XexEncryptionState::Decrypted, XexEncryptionState::RetailEncrypted, XexEncryptionState::DevKitEncrypted };

    std::vector<u8> decrypted(compressedBlock0Size);
    u8 digest[0x14];

    for (size_t i = 0; i < 3; i++)
    {
        const u8 *plain = block0.data();

        if (masterKeys[i] != nullptr)
        {
            if ((compressedBlock0Size % XEX_AES_BLOCK_SIZE) != 0)
                throw XboxInternals::Error("XEX: Encrypted first compressed block is not AES aligned.\n");

            u8 imageKey[XEX_AES_BLOCK_SIZE];
            ComputeImageKey(masterKeys[i], imageKey);

            auto aes = Botan::BlockCipher::create("AES-128");
            aes->set_key(imageKey, XEX_AES_BLOCK_SIZE);

            u8 iv[XEX_AES_BLOCK_SIZE] = {0};
            memcpy(decrypted.data(), block0.data(), compressedBlock0Size);

            for (u32 offset = 0; offset < compressedBlock0Size; offset += XEX_AES_BLOCK_SIZE)
                AesCbcDecrypt(aes.get(), iv, decrypted.data() + offset, decrypted.data() + offset);

            plain = decrypted.data();
        }

        ComputeSha1(plain, compressedBlock0Size, digest);

        if (memcmp(digest, compressedBlock0Sha1, sizeof(compressedBlock0Sha1)) == 0)
        {
            encryptionState = states[i];
            return (masterKeys[i] != nullptr) ? masterKeys[i] : XEX_RETAIL_KEY;
        }
    }

    throw XboxInternals::Error("XEX: Could not identify the compression key (block 0 digest mismatch).\n");
}

void Xex::ExtractCompressedData(std::string path)
{
    // A type 2 image decompresses to exactly securityInfo.imageSize bytes.
    if (securityInfo.imageSize == 0 || securityInfo.imageSize > MaxDecompressedImageSize)
        throw XboxInternals::Error("XEX: Unsupported decompressed image size.\n");

    const u64 fileLength = io->Length();
    if (header.dataAddress >= fileLength)
        throw XboxInternals::Error("XEX: Compressed data starts past the end of the file.\n");

    const bool decrypt = (encryptionState == XexEncryptionState::RetailEncrypted || encryptionState == XexEncryptionState::DevKitEncrypted);

    std::unique_ptr<Botan::BlockCipher> aes;
    if (decrypt)
    {
        aes = Botan::BlockCipher::create("AES-128");
        aes->set_key(decryptedKey, XEX_AES_BLOCK_SIZE);
    }

    XexLzxDecoder decoder;
    // The base-file descriptor's blockSize is the LZX window size: dashboard
    // binaries (xam.xex, dash.xex) declare 1 MiB, which needs 42 position
    // slots instead of the 30 used by the 32 KiB XEXs.
    decoder.SetWindowSize(compressedBlockSize);

    std::vector<u8> block;
    std::vector<u8> chunkOutput(XexLzxDecoder::FrameSize);

    u8 expectedHash[0x14];
    memcpy(expectedHash, compressedBlock0Sha1, sizeof(expectedHash));

    u8 iv[XEX_AES_BLOCK_SIZE] = {0}; // CBC state, continuous across blocks
    u64 cursor = header.dataAddress;
    u32 currentBlockSize = compressedBlock0Size;
    u32 produced = 0;
    u32 blockIndex = 0;

    FileIO outFile(path, true);

    while (produced < securityInfo.imageSize)
    {
        if (currentBlockSize < 0x18)
            throw XboxInternals::Error("XEX: Compressed block is too small.\n");

        if (currentBlockSize > fileLength - cursor)
            throw XboxInternals::Error("XEX: Compressed block runs past the end of the file.\n");

        if (decrypt && (currentBlockSize % XEX_AES_BLOCK_SIZE) != 0)
            throw XboxInternals::Error("XEX: Encrypted compressed block is not AES aligned.\n");

        block.resize(currentBlockSize);
        io->SetPosition(cursor);
        io->ReadBytes(block.data(), currentBlockSize);

        // The kernel decrypts whole blocks with a CBC state that carries over
        // from one block to the next (zero IV at the start).
        if (decrypt)
        {
            for (u32 offset = 0; offset < currentBlockSize; offset += XEX_AES_BLOCK_SIZE)
                AesCbcDecrypt(aes.get(), iv, block.data() + offset, block.data() + offset);
        }

        // digest chain: the descriptor signs block 0, every block signs the next
        u8 hash[0x14];
        ComputeSha1(block.data(), currentBlockSize, hash);

        if (memcmp(hash, expectedHash, sizeof(expectedHash)) != 0)
            throw XboxInternals::Error(std::string("XEX: Compressed block ") + std::to_string(blockIndex) +
                " failed its digest check (corrupt data or wrong key).\n");

        // chunk list: { u16 compressedLength; u8 data[compressedLength]; } until u16 0
        size_t offset = 0x18;

        while (offset + 2 <= currentBlockSize && produced < securityInfo.imageSize)
        {
            const u16 chunkLength = static_cast<u16>((block[offset] << 8) | block[offset + 1]);
            offset += 2;

            if (chunkLength == 0)
                break;

            if (chunkLength > currentBlockSize - offset)
                throw XboxInternals::Error("XEX: Compressed chunk runs past the end of its block.\n");

            // each chunk decodes to one frame, the last one to the remainder
            const u32 expectedOutput = std::min<u32>(XexLzxDecoder::FrameSize,
                                                         securityInfo.imageSize - produced);

            decoder.DecodeChunk(block.data() + offset, chunkLength, chunkOutput.data(), expectedOutput);
            outFile.WriteBytes(chunkOutput.data(), expectedOutput);

            produced += expectedOutput;
            offset += chunkLength;
        }

        // the current block describes the next one
        memcpy(expectedHash, block.data() + 4, sizeof(expectedHash));
        const u32 nextBlockSize = (static_cast<u32>(block[0]) << 24) |
                                    (static_cast<u32>(block[1]) << 16) |
                                    (static_cast<u32>(block[2]) << 8) |
                                    static_cast<u32>(block[3]);

        cursor += currentBlockSize;
        currentBlockSize = nextBlockSize;
        blockIndex++;

        if (currentBlockSize == 0 && produced < securityInfo.imageSize)
            throw XboxInternals::Error("XEX: The compressed block chain ended before the image was complete.\n");
    }

    outFile.Close();
}

BaseIO *Xex::GetRawDataIO()
{
    // check if we need to decompress/decrypt anything
    if (compressionState == XexCompressionState::Decompressed && !IsEncrypted())
    {
        io->SetPosition(header.dataAddress);
        return io;
    }
    else
    {
        // check to see if a rawDataIO already exists
        if (rawDataIO)
        {
            rawDataIO->SetPosition(0);
            return rawDataIO.get();
        }

        // create a temporary file with the cleaned data
        auto tempPath = fs::temp_directory_path() / ("xex_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".tmp");
        rawDataPath = Utils::PathToUtf8(tempPath);
        try
        {
            ExtractData(rawDataPath);
        }
        catch (...)
        {
            // Do not leave a half-written temp file behind when extraction
            // fails; the next call would otherwise overwrite rawDataPath.
            std::remove(rawDataPath.c_str());
            rawDataPath.clear();
            throw;
        }

        rawDataIO = std::make_unique<FileIO>(rawDataPath);
        return rawDataIO.get();
    }
}

} // namespace XboxInternals
