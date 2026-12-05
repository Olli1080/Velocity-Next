// StfsPackage: Block allocation: allocating, freeing and chaining blocks, the free
// block counters.

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include "StfsPackageInternal.h"

#include <functional>
#include <algorithm>
#include <unordered_set>
#include <cstring>

namespace XboxInternals
{

void StfsPackage::SetBlockStatus(u32 blockNum, BlockStatusLevelZero status)
{
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    u32 statusAddress = GetHashAddressOfBlock(blockNum) + 0x14;
    io->SetPosition(statusAddress);
    io->Write(static_cast<u8>(status));

    // RebuildHashes rewrites the top table from memory, so a status change that
    // is not mirrored here is lost at the next rehash.
    if (topLevel == Level::Zero)
    {
        if (blockNum >= 0xAA)
            throw XboxInternals::Error("STFS: Illegal top-level block index.\n");
        topTable.entries[blockNum].status = static_cast<u8>(status);
    }
}

bool StfsPackage::HasFreeCountRoom(const HashEntry &entry, u32 coverage)
{
    // Level-N entries pack status (2 bits), pending (15) and free (15) into
    // the big-endian dword at +0x14, of which the status byte is the top 8.
    const u32 word = (static_cast<u32>(entry.status) << 24) | (entry.nextBlock & 0xFFFFFF);
    return (word & 0x7FFF) + ((word >> 15) & 0x7FFF) < coverage;
}

void StfsPackage::BumpFreeCount(u32 entryAddress, HashEntry &entry)
{
    entry.nextBlock = (entry.nextBlock & 0xFF8000) | ((entry.nextBlock & 0x7FFF) + 1);
    io->SetPosition(entryAddress + 0x15);
    io->WriteInt24(entry.nextBlock);
}

void StfsPackage::FreeBlock(u32 blockNum)
{
    SetBlockStatus(blockNum, BlockStatusLevelZero::Unallocated);

    // The kernel trusts the descriptor's free count and asserts when the hash
    // tree cannot supply it, so only count a block every level can record. An
    // uncounted free block is still found by the level-0 scan.
    if (topLevel == Level::Zero)
    {
        ++metaData->stfsVolumeDescriptor.unallocatedBlockCount;
        return;
    }

    const u32 topIndex = blockNum / StfsInternal::kDataBlocksPerHashTreeLevel[ToUnderlying(topLevel)];
    if (topIndex >= topTable.entryCount ||
            !HasFreeCountRoom(topTable.entries[topIndex], StfsInternal::kDataBlocksPerHashTreeLevel[ToUnderlying(topLevel)]))
        return;

    if (topLevel == Level::Two)
    {
        HashTable level1 = GetLevelNHashTable(topIndex, Level::One);
        const u32 index = (blockNum / 0xAA) % 0xAA;
        if (index >= level1.entryCount || !HasFreeCountRoom(level1.entries[index], 0xAA))
            return;
        BumpFreeCount(level1.addressInFile + index * 0x18, level1.entries[index]);
        cached.trueBlockNumber = 0xFFFFFFFF;
    }

    BumpFreeCount(topTable.addressInFile + topIndex * 0x18, topTable.entries[topIndex]);
    ++metaData->stfsVolumeDescriptor.unallocatedBlockCount;
}

u32 StfsPackage::CountFreeBlocks()
{
    u64 total = 0;
    for (u32 i = 0; i < topTable.entryCount && i < 0xAA; i++)
    {
        const HashEntry &e = topTable.entries[i];
        if (topLevel == Level::Zero)
        {
            total += (e.status & 0x80) == 0; // 0x00 free, 0x40 pending free
            continue;
        }

        const u32 word = (static_cast<u32>(e.status) << 24) | (e.nextBlock & 0xFFFFFF);
        const u32 count = (word & 0x7FFF) + ((word >> 15) & 0x7FFF);
        if (count <= StfsInternal::kDataBlocksPerHashTreeLevel[ToUnderlying(topLevel)])
            total += count;
    }

    return total <= metaData->stfsVolumeDescriptor.allocatedBlockCount
            ? static_cast<u32>(total) : 0;
}

void StfsPackage::SetNextBlock(u32 blockNum, u32 nextBlockNum)
{
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    u32 hashLoc = GetHashAddressOfBlock(blockNum) + 0x15;
    io->SetPosition(hashLoc);
    io->WriteInt24(nextBlockNum);

    if (topLevel == Level::Zero)
    {
        if (blockNum >= 0xAA)
            throw XboxInternals::Error("STFS: Illegal top-level block index.\n");
        topTable.entries[blockNum].nextBlock = nextBlockNum;
    }

    io->Flush();
}

u32 StfsPackage::AllocateBlock()
{
    // reset the cached table; trueBlockNumber 0xFFFFFFFF is what marks it
    // empty (its level is never read, and -1 is not a Level)
    cached.addressInFile = 0;
    cached.entryCount = 0;
    cached.level = Level::Zero;
    cached.trueBlockNumber = 0xFFFFFFFF;

    u32 lengthToWrite = 0xFFF;

    // update the allocated block count
    metaData->stfsVolumeDescriptor.allocatedBlockCount++;

    // recalculate the hash table counts to see if we need to make any new tables
    u32 recalcTablesPerLevel[3];
    recalcTablesPerLevel[0] = (metaData->stfsVolumeDescriptor.allocatedBlockCount / 0xAA) + ((
        metaData->stfsVolumeDescriptor.allocatedBlockCount % 0xAA != 0) ? 1 : 0);
    recalcTablesPerLevel[1] = (recalcTablesPerLevel[0] / 0xAA) + ((recalcTablesPerLevel[0] % 0xAA != 0
        && metaData->stfsVolumeDescriptor.allocatedBlockCount > 0xAA) ? 1 : 0);
    recalcTablesPerLevel[2] = (recalcTablesPerLevel[1] / 0xAA) + ((recalcTablesPerLevel[1] % 0xAA != 0
        && metaData->stfsVolumeDescriptor.allocatedBlockCount > 0x70E4) ? 1 : 0);

    // allocate memory for hash tables if needed
    for (int i = 2; i >= 0; i--)
    {
        if (recalcTablesPerLevel[i] != tablesPerLevel[i])
        {
            lengthToWrite += (ToUnderlying(packageSex) + 1) * 0x1000;
            tablesPerLevel[i] = recalcTablesPerLevel[i];

            // update top level hash table if needed
            if ((i + 1) == ToUnderlying(topLevel) && topTable.entryCount < 0xAA)
            {
                topTable.entryCount++;
                topTable.entries[topTable.entryCount - 1].status = 0;
                topTable.entries[topTable.entryCount - 1].nextBlock = 0;

                // Write it to the file; a level entry's next-block field holds
                // free/pending counts, not a chain terminator.
                io->SetPosition(topTable.addressInFile + ((tablesPerLevel[i] - 1) * 0x18) + 0x14);
                io->Write(static_cast<u8>(0));
                io->WriteInt24(0);
            }
        }
    }

    // allocate the necessary memory
    io->SetPosition(lengthToWrite, std::ios_base::end);
    io->Write(u8{0});

    // if the top level changed, then we need to re-load the top table
    Level newTop = CalcualateTopLevel();
    if (topLevel != newTop)
    {
        // Level-Zero free blocks are counted only in the descriptor; the new
        // entry[0] must carry them or the free count at the new level is short.
        const u32 carriedFree = std::min<u32>(
                metaData->stfsVolumeDescriptor.unallocatedBlockCount, CountFreeBlocks());

        topLevel = newTop;
        topTable.level = topLevel;

        u32 blockOffset = metaData->stfsVolumeDescriptor.blockSeparation & 2;
        metaData->stfsVolumeDescriptor.blockSeparation &= 0xFD;
        topTable.addressInFile = GetHashTableAddress(0, topLevel);
        topTable.entryCount = 2;
        topTable.trueBlockNumber = ComputeLevelNBackingHashBlockNumber(0, topLevel);

        // clear the top table
        memset(topTable.entries, 0, sizeof(HashEntry) * 0xAA);

        // blockOffset is 0 or 2, so this is 0 or 0x40
        topTable.entries[0].status = static_cast<u8>(blockOffset << 5);
        topTable.entries[0].nextBlock = carriedFree & 0x7FFF;
        io->SetPosition(topTable.addressInFile + 0x14);
        io->Write(static_cast<u8>(topTable.entries[0].status));
        io->WriteInt24(topTable.entries[0].nextBlock);

        // clear the top hash offset
        metaData->stfsVolumeDescriptor.blockSeparation &= 0xFD;

    }

    // Write the block status
    io->SetPosition(GetHashAddressOfBlock(metaData->stfsVolumeDescriptor.allocatedBlockCount - 1) +
        0x14);
    io->Write(static_cast<u8>(BlockStatusLevelZero::Allocated));

    if (topLevel == Level::Zero)
    {
        const u32 lastBlock = metaData->stfsVolumeDescriptor.allocatedBlockCount - 1;
        if (lastBlock >= 0xAA)
            throw XboxInternals::Error("STFS: Illegal top-level block index.\n");

        topTable.entryCount++;
        topTable.entries[lastBlock].status = static_cast<u8>(BlockStatusLevelZero::Allocated);
        topTable.entries[lastBlock].nextBlock = kBlockChainTerminator;
    }

    // terminate the chain
    io->WriteInt24(kBlockChainTerminator);

    metaData->WriteVolumeDescriptor();
    return static_cast<u32>(metaData->stfsVolumeDescriptor.allocatedBlockCount - 1);
}

u32 StfsPackage::GetBlocksUntilNextHashTable(u32 currentBlock)
{
    return (ComputeLevel0BackingHashBlockNumber(currentBlock) + blockStep[0]) - ((BlockToAddress(
        currentBlock) - firstHashTableAddress) >> 0xC);
}

u32 StfsPackage::AllocateBlocks(u32 blockCount)
{
    u32 returnValue = static_cast<u32>(metaData->stfsVolumeDescriptor.allocatedBlockCount);

    // figure out how far away the next hash table set is
    u32 blocksUntilTable = GetBlocksUntilNextHashTable(
        metaData->stfsVolumeDescriptor.allocatedBlockCount);

    // create a hash block of all statuses set to allocated, for fast writing
    u8 allocatedHashBlock[0x1000];
    for (u32 i = 0; i < 0xAA; i++)
        allocatedHashBlock[0x14 + (i * 0x18)] = 0x80;

    // allocate the amount before the hash table

    // allocate the memory in the file
    io->SetPosition((((blockCount <= blocksUntilTable) ? blockCount : blocksUntilTable) << 0xC) - 1,
        std::ios_base::end);
    io->Write(u8{0});

    // set blocks to allocated in hash table
    io->SetPosition(BlockToAddress((metaData->stfsVolumeDescriptor.allocatedBlockCount -
        (0xAA - blocksUntilTable))) - (0x1000 << ToUnderlying(packageSex)) +
        (metaData->stfsVolumeDescriptor.allocatedBlockCount * 0x18));
    io->Write(allocatedHashBlock, blocksUntilTable * 0x18);

    // update the allocated block count
    metaData->stfsVolumeDescriptor.allocatedBlockCount += ((blockCount <= blocksUntilTable) ?
        blockCount : blocksUntilTable);

    // allocate memory the hash table
    io->SetPosition(GetHashTableSkipSize(metaData->stfsVolumeDescriptor.allocatedBlockCount) - 1,
        std::ios_base::end);
    io->Write(u8{0});

    blockCount -= blocksUntilTable;

    // allocate all of the full sets
    while (blockCount >= 0xAA)
    {
        // allocate the memory in the file
        io->SetPosition(0xAA000 + GetHashTableSkipSize(metaData->stfsVolumeDescriptor.allocatedBlockCount +
            0xAA) - 1, std::ios_base::end);
        io->Write(u8{0});

        // set all the blocks to allocated
        io->SetPosition(BlockToAddress(metaData->stfsVolumeDescriptor.allocatedBlockCount) -
            (0x1000 << ToUnderlying(packageSex)));
        io->Write(allocatedHashBlock, 0x1000);

        // update the values
        metaData->stfsVolumeDescriptor.allocatedBlockCount += 0xAA;
        blockCount -= 0xAA;
    }

    if (blockCount > 0)
    {
        // allocate the extra
        io->SetPosition(GetHashTableSkipSize(metaData->stfsVolumeDescriptor.allocatedBlockCount + 0xAA) +
            (blockCount << 0xC) - 1, std::ios_base::end);
        io->Write(u8{0});

        // set all the blocks to allocated
        io->SetPosition(BlockToAddress(metaData->stfsVolumeDescriptor.allocatedBlockCount) -
            (0x1000 << ToUnderlying(packageSex)));
        io->Write(allocatedHashBlock, blockCount * 0x18);
    }

    metaData->WriteVolumeDescriptor();

    // if the top level changed, then we need to re-load the top table
    Level newTop = CalcualateTopLevel();
    if (topLevel != newTop)
    {
        topLevel = newTop;
        topTable.level = topLevel;

        u32 blockOffset = metaData->stfsVolumeDescriptor.blockSeparation & 2;
        metaData->stfsVolumeDescriptor.blockSeparation &= 0xFD;
        topTable.addressInFile = GetHashTableAddress(0, topLevel);
        topTable.entryCount = 2;

        // clear the top table
        memset(topTable.entries, 0, sizeof(HashEntry) * 0xAA);

        // blockOffset is 0 or 2, so this is 0 or 0x40
        topTable.entries[0].status = static_cast<u8>(blockOffset << 5);
        io->SetPosition(topTable.addressInFile + 0x14);
        io->Write(static_cast<u8>(topTable.entries[0].status));

        // clear the top hash offset
        metaData->stfsVolumeDescriptor.blockSeparation &= 0xFD;

    }

    return returnValue;
}

void StfsPackage::GenerateBlockChain(StfsFileEntry *entry, bool forceRefresh)
{
    if (!entry)
        return;

    if (!forceRefresh && !entry->blockChain.empty())
        return;

    entry->blockChain.clear();

    u32 currentBlock = entry->startingBlockNum;
    if (currentBlock == kBlockChainTerminator)
        return;

    std::unordered_set<u32> visitedBlocks;
    const u32 maxBlocks = metaData->stfsVolumeDescriptor.allocatedBlockCount;

    while (currentBlock != kBlockChainTerminator)
    {
        // A cross-linked or corrupt chain cannot hold more blocks than the
        // volume allocates; stop before the vector can grow without bound.
        if (entry->blockChain.size() >= maxBlocks)
            break;

        if (!visitedBlocks.insert(currentBlock).second)
            break;

        entry->blockChain.push_back(currentBlock);

        try
        {
            currentBlock = GetBlockHashEntry(currentBlock).nextBlock;
        }
        catch (...)
        {
            break;
        }
    }
}

void StfsPackage::ClearCachedBlockChains()
{
    // Clear block chains from all file entries in the listing
    for (size_t i = 0; i < fileListing.fileEntries.size(); i++)
    {
        fileListing.fileEntries[i].blockChain.clear();
    }
    
    // Recursively clear block chains from folder entries
    std::function<void(StfsFileListing*)> clearInListing = [&](StfsFileListing* listing)
    {
        for (size_t i = 0; i < listing->fileEntries.size(); i++)
        {
            listing->fileEntries[i].blockChain.clear();
        }
        for (size_t i = 0; i < listing->folderEntries.size(); i++)
        {
            clearInListing(&listing->folderEntries[i]);
        }
    };
    
    clearInListing(&fileListing);
}

} // namespace XboxInternals
