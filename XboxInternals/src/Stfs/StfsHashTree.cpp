// StfsPackage: Block addresses and the hash tree: reading, rebuilding and swapping
// hash tables, rehashing.

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/ByteOrder.h>
#include "StfsPackageInternal.h"

#include <botan/hash.h>

#include <cstring>
#include <vector>

namespace XboxInternals
{

namespace
{
// A level's final hash table holds the remainder of the level's entries. An
// exact multiple means the final table is full, not empty: returning 0 drops
// the last table from every hash walk (e.g. 340 data blocks, 510 tables).
u32 FinalHashTableEntryCount(u32 totalEntries)
{
    if (totalEntries == 0)
        return 0;

    const u32 remainder = totalEntries % 0xAA;
    return remainder == 0 ? 0xAA : remainder;
}

// Stores, big-endian at 0xFF0 of a 0x1000-byte hash table, the number of
// blocks the table hashes.
void WriteBlocksHashed(u8 *table, u32 blocksHashed)
{
    const u32 bigEndian = ByteOrder::Swap(blocksHashed);
    std::memcpy(table + 0xFF0, &bigEndian, sizeof bigEndian);
}
}

Level StfsPackage::CalcualateTopLevel()
{
    if (metaData->stfsVolumeDescriptor.allocatedBlockCount <= 0xAA)
        return Level::Zero;
    else if (metaData->stfsVolumeDescriptor.allocatedBlockCount <= 0x70E4)
        return Level::One;
    else if (metaData->stfsVolumeDescriptor.allocatedBlockCount <= 0x4AF768)
        return Level::Two;
    else
        throw XboxInternals::Error("STFS: Invalid number of allocated blocks.\n");
}

u32 StfsPackage::ComputeBackingDataBlockNumber(u32 blockNum)
{
    u32 toReturn = (((blockNum + 0xAA) / 0xAA) << ToUnderlying(packageSex)) + blockNum;
    if (blockNum < 0xAA)
        return toReturn;
    else if (blockNum < 0x70E4)
        return toReturn + (((blockNum + 0x70E4) / 0x70E4) << ToUnderlying(packageSex));
    else
        return (1 << ToUnderlying(packageSex)) + (toReturn + (((blockNum + 0x70E4) / 0x70E4) << ToUnderlying(packageSex)));
}

u32 StfsPackage::BlockToAddress(u32 blockNum)
{
    // check for invalid block number
    if (blockNum > kBlockNumberMask)
        throw XboxInternals::Error("STFS: Block number must be less than 0xFFFFFF.\n");

    // A logical block at or past the allocated count is outside the volume. The
    // kernel rejects this on every block reference ("STFS: reference to illegal
    // block number"); the same bound applies to blocks reached through a corrupt
    // file-table chain, which would otherwise be read from outside the data area.
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    return (ComputeBackingDataBlockNumber(blockNum) << 0x0C) + firstHashTableAddress;
}

u32 StfsPackage::ComputeLevelNBackingHashBlockNumber(u32 blockNum, Level level)
{
    switch (level)
    {
    case Level::Zero:
        return ComputeLevel0BackingHashBlockNumber(blockNum);

    case Level::One:
        return ComputeLevel1BackingHashBlockNumber(blockNum);

    case Level::Two:
        return ComputeLevel2BackingHashBlockNumber(blockNum);

    default:
        throw XboxInternals::Error("STFS: Invalid level.\n");
    }
}

u32 StfsPackage::ComputeLevel0BackingHashBlockNumber(u32 blockNum)
{
    if (blockNum < 0xAA)
        return 0;

    u32 num = (blockNum / 0xAA) * blockStep[0];
    num += ((blockNum / 0x70E4) + 1) << (ToUnderlying(packageSex));

    if (blockNum / 0x70E4 == 0)
        return num;

    return num + (1 << ToUnderlying(packageSex));
}

u32 StfsPackage::ComputeLevel1BackingHashBlockNumber(u32 blockNum)
{
    if (blockNum < 0x70E4)
        return blockStep[0];
    return (1 << ToUnderlying(packageSex)) + (blockNum / 0x70E4) * blockStep[1];
}

u32 StfsPackage::ComputeLevel2BackingHashBlockNumber(u32 /*blockNum*/)
{
    return blockStep[1];
}

u32 StfsPackage::GetHashAddressOfBlock(u32 blockNum)
{
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    u32 hashAddr = (ComputeLevel0BackingHashBlockNumber(blockNum) << 0xC) + firstHashTableAddress;
    hashAddr += (blockNum % 0xAA) * 0x18;

    switch (topLevel)
    {
    case Level::Zero:
        hashAddr += ((metaData->stfsVolumeDescriptor.blockSeparation & 2) << 0xB);
        break;
    case Level::One:
    {
        const u32 tableIndex = blockNum / 0xAA;
        if (tableIndex >= 0xAA)
            throw XboxInternals::Error("STFS: Illegal level-1 table index.\n");
        hashAddr += ((topTable.entries[tableIndex].status & 0x40) << 6);
        break;
    }
    case Level::Two:
    {
        const u32 tableIndex = blockNum / 0x70E4;
        if (tableIndex >= 0xAA)
            throw XboxInternals::Error("STFS: Illegal level-2 table index.\n");

        u32 level1Off = ((topTable.entries[tableIndex].status & 0x40) << 6);
        u32 pos = ((ComputeLevel1BackingHashBlockNumber(blockNum) << 0xC) + firstHashTableAddress +
            level1Off) + ((blockNum % 0xAA) * 0x18);
        io->SetPosition(pos + 0x14);
        hashAddr += ((io->ReadByte() & 0x40) << 6);
        break;
    }
    }
    return hashAddr;
}

HashEntry StfsPackage::GetBlockHashEntry(u32 blockNum)
{
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    io->SetPosition(GetHashAddressOfBlock(blockNum));

    HashEntry he;
    io->ReadBytes(he.blockHash, 0x14);
    he.status = io->ReadByte();
    he.nextBlock = io->ReadInt24();

    return he;
}

u32 StfsPackage::GetHashTableSkipSize(u32 tableAddress)
{
    // convert the address to a true block number
    u32 trueBlockNumber = (tableAddress - firstHashTableAddress) >> 0xC;

    // check if it's the first hash table
    if (trueBlockNumber == 0)
        return (0x1000 << ToUnderlying(packageSex));

    // check if it's the level 2 table, or above
    if (trueBlockNumber == blockStep[1])
        return (0x3000 << ToUnderlying(packageSex));
    else if (trueBlockNumber > blockStep[1])
        trueBlockNumber -= (blockStep[1] + (1 << ToUnderlying(packageSex)));

    // check if it's at a level 1 table
    if (trueBlockNumber == blockStep[0] || trueBlockNumber % blockStep[1] == 0)
        return (0x2000 << ToUnderlying(packageSex));

    // otherwise, assume it's at a level 0 table
    return (0x1000 << ToUnderlying(packageSex));
}

HashTable StfsPackage::GetLevelNHashTable(u32 index, Level lvl)
{
    HashTable toReturn;
    toReturn.level = lvl;

    // compute base address of the hash table
    // Use explicit multipliers: Level0 covers 0xAA blocks, Level1 covers 0x70E4 blocks
    u32 blockMultiplier = (lvl == Level::Zero) ? 0xAA : (lvl == Level::One) ? 0x70E4 : 1;
    toReturn.trueBlockNumber = ComputeLevelNBackingHashBlockNumber(index * blockMultiplier, lvl);
    u32 baseHashAddress = ((toReturn.trueBlockNumber << 0xC) + firstHashTableAddress);

    // adjust the hash address
    if (ToUnderlying(lvl) < 0 || lvl > topLevel)
        throw XboxInternals::Error("STFS: Invalid level.\n");
    else if (lvl == topLevel)
        return topTable;
    else if (ToUnderlying(lvl) + 1 == ToUnderlying(topLevel))
    {
        // `index` selects an entry in the top-level table. Valid table
        // geometry keeps it below both bounds; corrupt metadata must not index
        // past the fixed 0xAA-entry array.
        if (index >= 0xAA || index >= topTable.entryCount)
            throw XboxInternals::Error("STFS: Hash table index out of range.\n");

        // add the hash offset to the base address so we use the correct table
        baseHashAddress += ((topTable.entries[index].status & 0x40) << 6);

        // calculate the number of entries in the requested table
        if (index + 1 == tablesPerLevel[ToUnderlying(lvl)])
            toReturn.entryCount = (lvl == Level::Zero) ?
            FinalHashTableEntryCount(metaData->stfsVolumeDescriptor.allocatedBlockCount) :
            FinalHashTableEntryCount(tablesPerLevel[ToUnderlying(lvl) - 1]);
        else
            toReturn.entryCount = 0xAA;
    }
    else
    {
        // `index` is a global table index at this level. For a level-0 table
        // its parent is the level-1 table index / 0xAA and the status lives at
        // entry index % 0xAA. The old code loaded the level-1 table at
        // `index % 0xAA`, i.e. the wrong table for volumes with more than one
        // level-1 table, and could add a bogus swap offset.
        const u32 parentIndex = index / 0xAA;
        if (cached.trueBlockNumber !=
            ComputeLevelNBackingHashBlockNumber(parentIndex * 0x70E4, Level::One))
            cached = GetLevelNHashTable(parentIndex, Level::One);
        baseHashAddress += ((cached.entries[index % 0xAA].status & 0x40) << 6);

        // calculate the number of entries in the requested table
        if (index + 1 == tablesPerLevel[ToUnderlying(lvl)])
            toReturn.entryCount =
            FinalHashTableEntryCount(metaData->stfsVolumeDescriptor.allocatedBlockCount);
        else
            toReturn.entryCount = 0xAA;
    }

    // seek to the hash table requested
    toReturn.addressInFile = baseHashAddress;
    io->SetPosition(toReturn.addressInFile);

    for (u32 i = 0; i < toReturn.entryCount; i++)
    {
        io->ReadBytes(toReturn.entries[i].blockHash, 0x14);
        toReturn.entries[i].status = io->ReadByte();
        toReturn.entries[i].nextBlock = io->ReadInt24();
    }

    return toReturn;
}

u32 StfsPackage::GetHashTableEntryCount(u32 index, Level lvl)
{
    if (ToUnderlying(lvl) < 0 || lvl > topLevel)
        throw XboxInternals::Error("STFS: Invalid level.\n");

    if (lvl == topLevel)
        return topTable.entryCount;
    else if (ToUnderlying(lvl) + 1 == ToUnderlying(topLevel))
    {
        if (index + 1 == tablesPerLevel[ToUnderlying(lvl)])
            return (lvl == Level::Zero) ?
            FinalHashTableEntryCount(metaData->stfsVolumeDescriptor.allocatedBlockCount) :
            FinalHashTableEntryCount(tablesPerLevel[ToUnderlying(lvl) - 1]);
        else
            return 0xAA;
    }
    else
    {
        if (index + 1 == tablesPerLevel[ToUnderlying(lvl)])
            return FinalHashTableEntryCount(metaData->stfsVolumeDescriptor.allocatedBlockCount);
        else
            return 0xAA;
    }
}

void StfsPackage::Rehash()
{
    // Rehash rewrites the header hash. LIVE/PIRS packages carry a 0x100-byte
    // package signature over that hash which cannot be recomputed without
    // Microsoft's key, so the operation would silently invalidate the package.
    // Packages we created ourselves (avatar assets for a JTAG/RGH console) use
    // RebuildHashes() instead, which is allowed to invalidate that signature.
    if (metaData->magic != Magic::CON && !XboxInternals::HasFlag(flags, StfsPackageFlags::PEC))
        throw XboxInternals::Error("STFS: Rehash is only supported for console-signed (CON) packages.\n");

    RebuildHashes();
}

void StfsPackage::RebuildHashes()
{
    // Invalidate the cached hash table since we're rebuilding everything
    cached.trueBlockNumber = 0xFFFFFFFF;
    
    u8 blockBuffer[0x1000];
    switch (topLevel)
    {
    case Level::Zero:
        // set the position to the first data block in the file
        io->SetPosition(BlockToAddress(0));
        // iterate through all of the data blocks
        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            // read in the current data block
            io->ReadBytes(blockBuffer, 0x1000);

            // hash the block
            HashBlock(blockBuffer, topTable.entries[i].blockHash);
        }

        break;

    case Level::One:
        // loop through all of the level1 hash blocks
        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            // get the current level0 hash table
            HashTable level0Table = GetLevelNHashTable(i, Level::Zero);

            // set the position to the first data block in this table
            io->SetPosition(BlockToAddress(i * 0xAA));

            // iterate through all of the data blocks this table hashes
            for (u32 x = 0; x < level0Table.entryCount; x++)
            {
                // read in the current data block
                io->ReadBytes(blockBuffer, 0x1000);

                // hash the block
                HashBlock(blockBuffer, level0Table.entries[x].blockHash);
            }

            // build the table for hashing and writing
            BuildTableInMemory(&level0Table, blockBuffer);

            // Write the hash table back to the file
            io->SetPosition(level0Table.addressInFile);
            io->Write(blockBuffer, 0x1000);

            // hash the table
            HashBlock(blockBuffer, topTable.entries[i].blockHash);
        }
        break;

    case Level::Two:
        // iterate through all of the level2 tables
        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            // get the current level1 hash table
            HashTable level1Table = GetLevelNHashTable(i, Level::One);

            // iterate through all of the level0 tables hashed in this table
            for (u32 x = 0; x < level1Table.entryCount; x++)
            {
                // get the current level0 hash table
                HashTable level0Table = GetLevelNHashTable((i * 0xAA) + x, Level::Zero);

                // set the position to the first data block in this table
                io->SetPosition(BlockToAddress((i * 0x70E4) + (x * 0xAA)));

                // iterate through all of the data blocks hashed in this table
                for (u32 y = 0; y < level0Table.entryCount; y++)
                {
                    // read the current data block
                    io->ReadBytes(blockBuffer, 0x1000);

                    // hash the data block
                    HashBlock(blockBuffer, level0Table.entries[y].blockHash);
                }

                // build the table for hashing and writing
                BuildTableInMemory(&level0Table, blockBuffer);

                // Write the hash table back to the file
                io->SetPosition(level0Table.addressInFile);
                io->Write(blockBuffer, 0x1000);

                // hash the table
                HashBlock(blockBuffer, level1Table.entries[x].blockHash);
            }

            // build the table for hashing and writing
            BuildTableInMemory(&level1Table, blockBuffer);

            // Write the number of blocks hashed by this table at the bottom of the table, MS why?
            u32 blocksHashed;
            if (i + 1 == topTable.entryCount)
                blocksHashed = (metaData->stfsVolumeDescriptor.allocatedBlockCount % 0x70E4 == 0) ? 0x70E4 :
                metaData->stfsVolumeDescriptor.allocatedBlockCount % 0x70E4;
            else
                blocksHashed = 0x70E4;
            WriteBlocksHashed(blockBuffer, blocksHashed);

            // Write the hash table back to the file
            io->SetPosition(level1Table.addressInFile);
            io->Write(blockBuffer, 0x1000);

            // hash the table
            HashBlock(blockBuffer, topTable.entries[i].blockHash);
        }
        break;
    }

    // build table so we can Write it to the file and hash it
    BuildTableInMemory(&topTable, blockBuffer);

    // Write the number of blocks the table hashes at the bottom of the hash table, MS why?
    if (topTable.level >= Level::One)
    {
        WriteBlocksHashed(blockBuffer, metaData->stfsVolumeDescriptor.allocatedBlockCount);
    }

    // hash the top table
    HashBlock(blockBuffer, metaData->stfsVolumeDescriptor.topHashTableHash);

    // Write new hash block to the package
    io->SetPosition(topTable.addressInFile);
    io->Write(blockBuffer, 0x1000);

    // Write new volume descriptor to the file
    metaData->WriteVolumeDescriptor();

    u32 headerStart;

    // set the headerStart
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::PEC))
        headerStart = 0x23C;
    else
        headerStart = 0x344;

    // calculate header size / first hash table address
    u32 calculated = ((metaData->headerSize + 0xFFF) & 0xF000);
    u32 headerSize = calculated - headerStart;

    // read the data to hash
    std::vector<u8> buffer(headerSize);
    io->SetPosition(headerStart);
    io->ReadBytes(buffer.data(), headerSize);

    // hash the header
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");
    sha1->update(buffer.data(), headerSize);
    sha1->final(metaData->headerHash);

    metaData->WriteMetaData();
}

void StfsPackage::ReloadHashTable()
{
    // Recalculate top level and addressing (same logic as constructor)
    topLevel = CalcualateTopLevel();
    topTable.trueBlockNumber = ComputeLevelNBackingHashBlockNumber(0, topLevel);
    topTable.level = topLevel;

    u32 baseAddress = (topTable.trueBlockNumber << 0xC) + firstHashTableAddress;
    topTable.addressInFile = baseAddress + ((metaData->stfsVolumeDescriptor.blockSeparation & 2) << 0xB);
    
    // Seek to the top table address
    io->SetPosition(topTable.addressInFile);

    // Recalculate entry count
    topTable.entryCount = metaData->stfsVolumeDescriptor.allocatedBlockCount /
        StfsInternal::kDataBlocksPerHashTreeLevel[ToUnderlying(topLevel)];
    if (metaData->stfsVolumeDescriptor.allocatedBlockCount > 0x70E4 &&
        (metaData->stfsVolumeDescriptor.allocatedBlockCount % 0x70E4 != 0))
        topTable.entryCount++;
    else if (metaData->stfsVolumeDescriptor.allocatedBlockCount > 0xAA &&
        (metaData->stfsVolumeDescriptor.allocatedBlockCount % 0xAA != 0))
        topTable.entryCount++;

    // Re-read all hash entries from disk
    for (u32 i = 0; i < topTable.entryCount; i++)
    {
        io->ReadBytes(topTable.entries[i].blockHash, 0x14);
        topTable.entries[i].status = io->ReadByte();
        topTable.entries[i].nextBlock = io->ReadInt24();
    }

    u32 headerStart;

    // set the headerStart
    if (XboxInternals::HasFlag(flags, StfsPackageFlags::PEC))
        headerStart = 0x23C;
    else
        headerStart = 0x344;

    // calculate header size / first hash table address
    u32 calculated = ((metaData->headerSize + 0xFFF) & 0xF000);
    u32 headerSize = calculated - headerStart;

    // read the data to hash
    std::vector<u8> buffer(headerSize);
    io->SetPosition(headerStart);
    io->ReadBytes(buffer.data(), headerSize);

    // hash the header
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");
    sha1->update(buffer.data(), headerSize);
    sha1->final(metaData->headerHash);

    metaData->WriteMetaData();
}

void StfsPackage::SwapTable(u32 index, Level lvl)
{
    // only one table per set in female packages
    if (packageSex == Sex::Female)
        return;
    else if (index >= tablesPerLevel[ToUnderlying(lvl)] || lvl > Level::Two)
        throw XboxInternals::Error("STFS: Invaid parameters for swapping table.\n");

    // read in all the status's so that when we swap tables, the package isn't messed up
    u32 entryCount = GetHashTableEntryCount(index, lvl);
    std::vector<u32> tableStatuses(entryCount);

    // set the io to the beginning of the table
    u32 tablePos = GetHashTableAddress(index, lvl) + 0x14;
    io->SetPosition(tablePos);

    for (u32 i = 0; i < entryCount; i++)
    {
        tableStatuses[i] = io->ReadDword();
        io->SetPosition(tablePos + (i * 0x18));
    }

    // if the level requested to be swapped is the top level, we need to invert the '2' bit of the block seperation
    if (lvl == topTable.level)
    {
        metaData->stfsVolumeDescriptor.blockSeparation ^= 2;
        metaData->WriteVolumeDescriptor();
    }
    else
    {
        u32 statusPosition = GetTableHashAddress(index, lvl) + 0x14;

        // read the status of the requested hash table
        io->SetPosition(statusPosition);
        u8 status = io->ReadByte();

        // invert the table used
        status ^= 0x40;

        // Write it back to the table
        io->SetPosition(statusPosition);
        io->Write(status);
    }

    // retrieve the table address again since we swapped it
    tablePos = GetHashTableAddress(index, lvl) + 0x14;
    io->SetPosition(tablePos);

    // Write all the statuses to the other table
    for (u32 i = 0; i < entryCount; i++)
    {
        io->Write(tableStatuses[i]);
        io->SetPosition(tablePos + (i * 0x18));
    }

}

u32 StfsPackage::GetHashTableAddress(u32 index, Level lvl)
{
    // get the base address of the hash table requested
    u32 baseAddress = GetBaseHashTableAddress(index, lvl);

    // only one table per index in female packages
    if (packageSex == Sex::Female)
        return baseAddress;

    // if the level requested is the top, then we need to reference the '2' bit of the block seperation
    else if (lvl == topTable.level)
        return baseAddress + ((metaData->stfsVolumeDescriptor.blockSeparation & 2) << 0xB);
    // otherwise, go to the table's hash to figure out which table to use
    else
    {
        io->SetPosition(GetTableHashAddress(index, lvl) + 0x14);
        return baseAddress + ((io->ReadByte() & 0x40) << 6);
    }
}

u32 StfsPackage::GetBaseHashTableAddress(u32 index, Level lvl)
{
    if (lvl > Level::Two)
        throw XboxInternals::Error("STFS: Invalid hash table level.\n");

    return ((ComputeLevelNBackingHashBlockNumber(index * StfsInternal::kDataBlocksPerHashTreeLevel[ToUnderlying(lvl)],
        lvl) << 0xC) + firstHashTableAddress);
}

u32 StfsPackage::GetTableHashAddress(u32 index, Level lvl)
{
    if (lvl >= topTable.level || lvl < Level::Zero)
        throw XboxInternals::Error("STFS: Level is invalid. No parent hash address accessible.\n");

    // compute base address of the hash table
    u32 baseHashAddress = GetBaseHashTableAddress(index / 0xAA, static_cast<Level>(ToUnderlying(lvl) + 1));

    // add the hash offset to the base address so we use the correct table
    if (ToUnderlying(lvl) + 1 == ToUnderlying(topLevel))
        baseHashAddress += ((metaData->stfsVolumeDescriptor.blockSeparation & 2) << 0xB);
    else
    {
        if (index >= 0xAA || index >= topTable.entryCount)
            throw XboxInternals::Error("STFS: Hash table index out of range.\n");

        baseHashAddress += ((topTable.entries[index].status & 0x40) << 6);
    }

    return baseHashAddress + (index * 0x18);
}

void StfsPackage::HashBlock(u8* block, u8* outBuffer)
{
    // hash the block
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");
    sha1->update(block, 0x1000);
    sha1->final(outBuffer);
}

void StfsPackage::BuildTableInMemory(HashTable* table, u8* outBuffer)
{
    if (table->entryCount > 0x1000 / 0x18)
        throw XboxInternals::Error("STFS: Hash table entry count exceeds buffer size.\n");

    memset(outBuffer, 0, 0x1000);
    for (u32 i = 0; i < table->entryCount; i++)
    {
        // copy the hash over (0x14 bytes; status is at +0x14)
        memcpy(outBuffer + (i * 0x18), table->entries[i].blockHash, 0x14);
        outBuffer[(i * 0x18) + 0x14] = table->entries[i].status;

        // copy over the next block
        const u32 swappedValue = ByteOrder::Swap(table->entries[i].nextBlock) >> 8;
        memcpy((outBuffer + i * 0x18) + 0x15, &swappedValue, 3);
    }
}

u32 StfsPackage::ComputeNumberOfDataBlocks(u64 blocks)
{
    // Kernel StfsComputeNumberOfDataBlocks (xboxkrnl 16547, 0x800DFA40). The
    // 0xAC/0x723A steps are the male volume geometry; the kernel does not run
    // this conversion for female volumes.
    if (blocks >= 0x4BDA85ULL)
        return 0x4AF768;

    u32 n = static_cast<u32>(blocks);

    if (n >= 0x723A)
    {
        n = (n <= 0x7240) ? 0x723A : n - 2;

        u32 remainder = n % 0x723A;
        if (remainder <= 4)
            n -= remainder;

        n -= 2 * ((n + 0x7239) / 0x723A);
    }
    else if (n >= 0xAC)
    {
        n = (n <= 0xB0) ? 0xAC : n - 2;
    }

    u32 remainder = n % 0xAC;
    if (remainder <= 2)
        n -= remainder;

    return n - 2 * ((n + 0xAB) / 0xAC);
}

u32 StfsPackage::ComputeAllocatedBlocksForSize(u64 sizeBytes)
{
    return ComputeNumberOfDataBlocks((sizeBytes + 0xFFF) / 0x1000);
}

} // namespace XboxInternals
