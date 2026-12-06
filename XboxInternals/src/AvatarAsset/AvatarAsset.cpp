#include <XboxInternals/Error.h>
#include <XboxInternals/AvatarAsset/AvatarAsset.h>
#include <XboxInternals/Narrow.h>

#include <cmath>
#include <limits>

namespace XboxInternals
{

AvatarAsset::AvatarAsset(std::string assetPath)
{
    metadata.gender = AssetGender::Unknown;
    customColors.count = 0;
    animation.frameCount = 0;

    ioOwned = std::make_unique<FileIO>(assetPath);
    io = ioOwned.get();
    readHeader();
    readBlocks();
}

AvatarAsset::AvatarAsset(FileIO *io) : io(io)
{
    metadata.gender = AssetGender::Unknown;
    customColors.count = 0;

    readHeader();
    readBlocks();
}

void AvatarAsset::readHeader()
{
    // seek to the beginning of the file
    io->SetPosition(0);

    // read in the magic to verify the file
    header.magic = io->ReadDword();
    if (header.magic != 0x53545242)
        throw XboxInternals::Error("STRB: Invalid magic.\n");

    // read in the rest of the header
    header.blockAlignmentStored = io->ReadByte() != 0;
    header.littleEndian = io->ReadByte() != 0;
    io->SetEndian(static_cast<EndianType>(header.littleEndian));

    io->ReadBytes(header.guid, 16);

    // read the rest of the header
    header.blockIDSize = io->ReadByte();
    header.blockSpanSize = io->ReadByte();
    header.unused = io->ReadWord();
    header.blockAlignment = (header.blockAlignmentStored) ? io->ReadByte() : 1;

    // calculate the stuff that needs to be calculated
    header.blockStartAddress = roundUpToBlockAlignment((header.blockAlignmentStored) ? 30 : 0x1A);
    header.blockHeaderSize = roundUpToBlockAlignment((header.blockIDSize + header.blockSpanSize) +
            header.blockSpanSize);
}

void AvatarAsset::readBlocks()
{
    u32 prevAddress = header.blockStartAddress, prevDataLen = 0;
    io->SetPosition(0, std::ios_base::end);
    // block addresses in the asset are 32-bit
    u32 fileSize = XboxInternals::Narrow<u32>(io->GetPosition(), "Avatar asset: The file length");

    for (;;)
    {
        // if the next block header would end past the file, then break out; in
        // 64 bits, so that a huge block length cannot wrap back into the file
        const u64 nextBlockAddress = u64{prevAddress} + roundUpToBlockAlignment(prevDataLen);
        if (nextBlockAddress + static_cast<u64>(header.blockHeaderSize) > fileSize)
            break;

        // seek to the position of the next block
        const u32 curBlockAddress = static_cast<u32>(nextBlockAddress);     // <= fileSize
        io->SetPosition(curBlockAddress);

        // create a new block
        STRBBlock block;

        // read the block header; both lengths have to fit the int fields
        block.id = io->ReadEnum<STRRBBlockId>(static_cast<int>(header.blockIDSize));
        const u64 dataLength = io->ReadMultiByte(header.blockSpanSize);
        const u64 fieldSize = io->ReadMultiByte(header.blockSpanSize);
        constexpr u64 maxLength = static_cast<u64>(std::numeric_limits<int>::max());
        if (dataLength > maxLength || fieldSize > maxLength)
            throw XboxInternals::Error("STRB: Invalid block header value(s).\n");
        block.dataLength = static_cast<int>(dataLength);
        block.fieldSize = static_cast<int>(fieldSize);
        prevDataLen = static_cast<u32>(dataLength);

        if (block.id == STRRBBlockId::AssetMetadata)
            parseMetadataLegacyV1(curBlockAddress + header.blockHeaderSize);
        else if (block.id == STRRBBlockId::AssetMetadataVersioned)
            parseMetadata(curBlockAddress + header.blockHeaderSize);
        else if (block.id == STRRBBlockId::CustomColorTable)
            parseColorTable(curBlockAddress + header.blockHeaderSize);
        else if (block.id == STRRBBlockId::Animation)
            readAnimationInfo(curBlockAddress + header.blockHeaderSize);

        // check the values read in
        if (block.fieldSize == 0 || (block.dataLength % block.fieldSize) != 0)
            throw XboxInternals::Error("STRB: Invalid block header value(s).\n");

        prevAddress = curBlockAddress + header.blockHeaderSize;
        block.dataAddress = prevAddress;

        blocks.push_back(block);
    }
}

void AvatarAsset::parseMetadataLegacyV1(u32 pos)
{
    // seek to the position of the metadata
    io->SetPosition(pos);

    // preserve the endian
    EndianType byteOrder = io->GetEndian();
    io->SetEndian(EndianType::Little);

    // read in the metadata
    metadata.metadataVersion = 1;
    metadata.gender = io->ReadEnum<AssetGender>(1);
    metadata.type = io->ReadEnum<BinaryAssetType>(4);
    metadata.assetTypeDetails = io->ReadDword();
    metadata.category = io->ReadEnum<AssetSubcategory>(4);
    metadata.skeletonVersion = SkeletonVersion::Nxe;

    // set the endian back
    io->SetEndian(byteOrder);
}

void AvatarAsset::parseMetadata(u32 pos)
{
    // seek to the position of the metadata
    io->SetPosition(pos);

    switch (io->ReadByte())
    {
        case 1:
            parseMetadataLegacyV1(pos + 1);
            return;
        case 2:
            // preserve the endian
            EndianType byteOrder = io->GetEndian();
            io->SetEndian(EndianType::Little);

            // read in the metadata
            metadata.gender = io->ReadEnum<AssetGender>(1);
            metadata.type = io->ReadEnum<BinaryAssetType>(4);
            metadata.assetTypeDetails = io->ReadDword();
            metadata.category = io->ReadEnum<AssetSubcategory>(4);
            metadata.skeletonVersion = io->ReadEnum<SkeletonVersion>(1);

            // set the endian back
            io->SetEndian(byteOrder);
            return;
    }
}

void AvatarAsset::parseColorTable(u32 pos)
{
    // seek to the color table position
    io->SetPosition(pos);

    // preserve the endian
    EndianType byteOrder = io->GetEndian();
    io->SetEndian(EndianType::Little);

    // read the entry count
    customColors.count = io->ReadDword();

    // Each entry takes 0x18 bytes; a count the file cannot hold would
    // allocate up to 96 GiB before the reads fail.
    constexpr u64 kColorTableEntrySize = 0x18;
    const u64 entriesStart = u64{pos} + 4;
    const u64 fileLength = io->Length();
    if (entriesStart > fileLength || customColors.count > (fileLength - entriesStart) / kColorTableEntrySize)
        throw XboxInternals::Error("STRB: The color table is larger than the file.\n");

    // allocate enough memory for all the entries
    customColors.entries.resize(customColors.count);

    // read the entries
    for (u32 i = 0; i < customColors.count; i++)
    {
        customColors.entries[i].color1.color.blue = io->ReadByte();
        customColors.entries[i].color1.color.green = io->ReadByte();
        customColors.entries[i].color1.color.red = io->ReadByte();
        customColors.entries[i].color1.color.alpha = io->ReadByte();
        customColors.entries[i].color1.unknown = io->ReadDword();

        customColors.entries[i].color2.color.blue = io->ReadByte();
        customColors.entries[i].color2.color.green = io->ReadByte();
        customColors.entries[i].color2.color.red = io->ReadByte();
        customColors.entries[i].color2.color.alpha = io->ReadByte();
        customColors.entries[i].color2.unknown = io->ReadDword();

        customColors.entries[i].color3.color.blue = io->ReadByte();
        customColors.entries[i].color3.color.green = io->ReadByte();
        customColors.entries[i].color3.color.red = io->ReadByte();
        customColors.entries[i].color3.color.alpha = io->ReadByte();
        customColors.entries[i].color3.unknown = io->ReadDword();
    }

    // set the endian back
    io->SetEndian(byteOrder);
}

void AvatarAsset::ReadBlockData(STRBBlock *block)
{
    const u64 fileLength = io->Length();
    if (block->dataAddress > fileLength ||
            static_cast<u64>(block->dataLength) > fileLength - block->dataAddress)
        throw XboxInternals::Error("STRB: A block extends past the end of the file.\n");

    // allocated enough memory for the data
    block->data.resize(block->dataLength);

    // seek to the position of the data
    io->SetPosition(block->dataAddress);

    // read in the block data
    io->ReadBytes(block->data.data(), block->dataLength);
}

void AvatarAsset::readAnimationInfo(u32 pos)
{
    // seek to the position of the animation information
    io->SetPosition(pos);

    // preserve the endian
    EndianType byteOrder = io->GetEndian();
    io->SetEndian(EndianType::Little);

    // read the frame count
    animation.frameCount = io->ReadDword();

    // read the fps
    animation.framesPerSecond =  io->ReadFloat();

    // round to two decimal places without float -> int overflow
    animation.framesPerSecond =
            std::round(animation.framesPerSecond * 100.0f) / 100.0f;

    // calculate the duration of the animation
    animation.duration = animation.framesPerSecond > 0.0f
            ? static_cast<float>(animation.frameCount) / animation.framesPerSecond
            : 0.0f;

    io->SetEndian(byteOrder);
}

u32 AvatarAsset::roundUpToBlockAlignment(u32 valueToRound)
{
    if (((header.blockAlignment & (header.blockAlignment - 1)) != 0) || (header.blockAlignment == 0))
        throw XboxInternals::Error("STRB: Error when rounding.\n");
    int blockAlignment = header.blockAlignment;
    return (((valueToRound + blockAlignment) - 1) & ~(blockAlignment - 1));
}

ColorTable AvatarAsset::GetCustomColorTable()
{
    if (customColors.entries.empty())
        throw XboxInternals::Error("Asset: No color table found for asset.\n");

    return customColors;
}

struct Animation AvatarAsset::GetAnimation()
{
    if (animation.frameCount == 0)
        throw XboxInternals::Error("Asset: No animation found for asset.\n");

    return animation;
}

AssetMetadata AvatarAsset::GetAssetMetadata()
{
    // if the metadata doesn't exist then we need to throw an error
    if (metadata.gender == AssetGender::Unknown)
        throw XboxInternals::Error("Asset: No metadata available for asset.\n");

    return metadata;
}

AvatarAsset::~AvatarAsset(void)
{
    // cleanup the io
    if (ioOwned)
    {
        ioOwned->Close();
    }
}

} // namespace XboxInternals
