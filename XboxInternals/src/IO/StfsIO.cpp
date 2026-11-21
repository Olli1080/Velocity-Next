#include <XboxInternals/IO/StfsIO.h>

#include <algorithm>
#include <cstdint>

#include <XboxInternals/Stfs/StfsPackage.h>

StfsIO::StfsIO(BaseIO *io, StfsPackage *package, StfsFileEntry entry) :
    io(io), package(package), entry(entry), didChangeSize(false)
{
    synced = entry;
    package->GenerateBlockChain(&this->entry);

    // An empty or short entry must not adopt blocks that belong to another
    // file (older packages start empty files at block 0).
    const size_t needed = (static_cast<size_t>(this->entry.fileSize) + 0xFFF) / 0x1000;
    if (this->entry.blockChain.size() > needed)
        this->entry.blockChain.resize(needed);

    blocksAllocated = static_cast<u32>(this->entry.blockChain.size());
    SetPosition(0);
}

StfsIO::~StfsIO()
{
    Flush();
}

StfsFileEntry StfsIO::GetStfsFileEntry()
{
    return entry;
}

void StfsIO::SetPosition(u64 position, std::ios_base::seekdir dir)
{
    if (dir == std::ios_base::cur)
        position += this->entryPosition;
    else if (dir == std::ios_base::end)
        position = (Length() + position);

    this->entryPosition = position;

    // An empty file has no blocks; position 0 is its end, with nothing to seek to.
    if (entry.blockChain.empty())
        return;

    u32 blockNum = (position == Length()) ? entry.blockChain.back() : entry.blockChain.at(position / 0x1000);
    u64 packagePosition = this->package->BlockToAddress(blockNum) + (position % 0x1000);

    u32 blockNum;
    u64 offset = position % 0x1000;
    if (position == Length())
    {
        blockNum = entry.blockChain.back();
        // A block-aligned end points one byte past the last block. WriteBytes
        // allocates the next block and seeks again before writing.
        if (offset == 0)
            offset = 0x1000;
    }
    else
    {
        blockNum = entry.blockChain.at(position / 0x1000);
    }

    u64 packagePosition = this->package->BlockToAddress(blockNum) + offset;
    io->SetPosition(packagePosition);
}

u64 StfsIO::GetPosition()
{
    return this->entryPosition;
}

u64 StfsIO::Length()
{
    return this->entry.fileSize;
}

void StfsIO::ReadBytes(u8 *outBuffer, u32 len)
{
    u32 maxRead = 0x1000 - (this->entryPosition % 0x1000);
    u64 endingPosition = this->entryPosition + len;

    u32 remaining = len;
    while (remaining != 0)
    {
        // The shared package IO may have moved (Flush, Resize, other package
        // calls), and a block's logical successor is not its physical
        // neighbour: map every chunk from the logical position.
        SetPosition(this->entryPosition);
        const u32 chunk = std::min<u32>(remaining,
                static_cast<u32>(0x1000 - (this->entryPosition % 0x1000)));
        io->ReadBytes(outBuffer, chunk);
        outBuffer += chunk;
        remaining -= chunk;
        this->entryPosition += chunk;
    }
}

void StfsIO::WriteBytes(u8 *buffer, u32 len)
{
    u64 endingPosition = GetPosition() + len;
    if (endingPosition > Length())
    {
        const u64 originalBlockCount = (Length() + 0xFFF) / 0x1000;
        const u64 newBlockCount = (endingPosition + 0xFFF) / 0x1000;
        const bool wasEmpty = this->entry.blockChain.empty();
        if (newBlockCount > originalBlockCount)
        {
            if (this->entry.blockChain.empty())
                throw string("STFS: Cannot grow a file that has no blocks.\n");

            u32 amountOfBlocksToAllocate = ((endingPosition - entry.fileSize) + 0xFFF) / 0x1000;
            this->package->metaData->stfsVolumeDescriptor.allocatedBlockCount += amountOfBlocksToAllocate;
            this->package->metaData->stfsVolumeDescriptor.unallocatedBlockCount -= amountOfBlocksToAllocate;

            u32 previousBlock = this->entry.blockChain.back();
            while (amountOfBlocksToAllocate-- > 0)
            {
                u32 currentBlock = this->package->AllocateBlock();

                if (previousBlock == kBlockChainTerminator)
                {
                    this->entry.startingBlockNum = currentBlock;
                }
                else
                {
                    if (currentBlock != previousBlock + 1)
                        this->entry.flags &= static_cast<u8>(~ConsecutiveBlocks);

                    this->package->SetNextBlock(previousBlock, currentBlock);
                }

                this->entry.blockChain.push_back(currentBlock);
                previousBlock = currentBlock;
                blocksAllocated++;
            }

            this->package->SetNextBlock(previousBlock, kBlockChainTerminator);
            this->package->metaData->WriteVolumeDescriptor();
        }

        didChangeSize = true;
        entry.fileSize = static_cast<u32>(endingPosition);

        // Growth gave an empty file its first block; switch the cache key from
        // the empty slot to the block-based form before any table rewrite.
        if (wasEmpty)
            Flush();
    }

    u16 maxWrite = 0x1000 - (this->entryPosition % 0x1000);
    while (len >= maxWrite)
    {
        // The shared package IO may have moved (Flush, Resize, other package
        // calls), and a block's logical successor is not its physical
        // neighbour: map every chunk from the logical position.
        SetPosition(this->entryPosition);
        const u32 chunk = std::min<u32>(remaining,
                static_cast<u32>(0x1000 - (this->entryPosition % 0x1000)));
        io->WriteBytes(buffer, chunk);
        buffer += chunk;
        remaining -= chunk;
        this->entryPosition += chunk;
    }
}

void StfsIO::Flush()
{
    if (didChangeSize)
    {
        this->io->SetPosition(this->entry.fileEntryAddress + 0x29);
        this->io->WriteInt24(blocksAllocated, LittleEndian);
        this->io->WriteInt24(blocksAllocated, LittleEndian);

        this->io->SetPosition(this->entry.fileEntryAddress + 0x34);
        this->io->Write((u32)entry.fileSize);
    }

    this->io->Flush();
}

void StfsIO::Close()
{
    Flush();
}

void StfsIO::Resize(u64 size)
{
    if (size == this->entry.fileSize)
        return;

    // Growing from, or shrinking to, zero blocks would also need the entry's
    // starting block rewritten, which Flush() does not do.
    if (this->entry.blockChain.empty() || (size + 0xFFF) / 0x1000 == 0)
        throw string("STFS: Cannot resize a file to or from zero blocks.\n");

    u32 originalSize = this->entry.fileSize;
    this->entry.fileSize = (u32)size;
    didChangeSize = true;

    u32 newBlockCount = (size + 0xFFF) / 0x1000;
    u32 originalBlockCount = (originalSize + 0xFFF) / 0x1000;
    this->entry.blocksForFile = newBlockCount;

    if (originalBlockCount > newBlockCount)
    {
        u32 amountOfBlocksToDeallocate = originalBlockCount - newBlockCount;
        for (u32 i = 0; i < amountOfBlocksToDeallocate; i++)
        {
            u32 currentBlock = this->entry.blockChain.back();
            this->entry.blockChain.pop_back();

            io->SetPosition(this->package->GetHashAddressOfBlock(currentBlock) + 0x15);
            io->WriteInt24(PreviouslyAllocated);
        }

        this->package->SetNextBlock(this->entry.blockChain.back(), kBlockChainTerminator);
        this->package->metaData->stfsVolumeDescriptor.allocatedBlockCount -= amountOfBlocksToDeallocate;
        this->package->metaData->stfsVolumeDescriptor.unallocatedBlockCount += amountOfBlocksToDeallocate;
        this->package->metaData->WriteVolumeDescriptor();
    }
    else if (originalBlockCount < newBlockCount)
    {
        u32 amountOfBlocksToAllocate = newBlockCount - originalBlockCount;
        u32 previousBlock = this->entry.blockChain.back();
        for (u32 i = 0; i < amountOfBlocksToAllocate; i++)
        {
            u32 currentBlock = this->package->AllocateBlock();
            this->package->SetNextBlock(previousBlock, currentBlock);
            this->entry.blockChain.push_back(currentBlock);
            previousBlock = currentBlock;
        }

        this->package->SetNextBlock(previousBlock, kBlockChainTerminator);
    }

    this->entry.fileSize = static_cast<u32>(size);
    this->entry.blocksForFile = newBlockCount;
    blocksAllocated = newBlockCount;
    didChangeSize = true;
    Flush();
}
