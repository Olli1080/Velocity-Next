// StfsPackage: Moving file data in and out: extracting, injecting and replacing files.

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Narrow.h>

#include <algorithm>
#include <limits>
#include <utility>
#include <unordered_set>
#include <vector>
#include <string>

namespace XboxInternals
{

void StfsPackage::ExtractBlock(u32 blockNum, u8* data, u32 length)
{
    if (blockNum >= metaData->stfsVolumeDescriptor.allocatedBlockCount)
        throw XboxInternals::Error("STFS: Reference to illegal block number.\n");

    if (length > 0x1000)
        throw XboxInternals::Error("STFS: length cannot be greater 0x1000.\n");

    io->SetPosition(BlockToAddress(blockNum));

    io->ReadBytes(data, length);
}

u32 StfsPackage::GetFileMagic(std::string pathInPackage)
{
    StfsFileEntry entry = GetFileEntry(pathInPackage);
    return GetFileMagic(entry);
}

u32 StfsPackage::GetFileMagic(StfsFileEntry entry)
{
    // make sure the file is at least 4 bytes
    if (entry.fileSize < 4)
        return 0;

    // seek to the beginning of the file in the package
    io->SetPosition(BlockToAddress(entry.startingBlockNum));

    // read the magic
    return io->ReadDword();
}

void StfsPackage::ExtractFile(std::string pathInPackage, std::string outPath, void (*extractProgress)(void*,
    u32, u32), void* arg)
{
    // get the given path's file entry
    StfsFileEntry entry = GetFileEntry(pathInPackage);

    // extract the file
    ExtractFile(&entry, outPath, extractProgress, arg);
}

void StfsPackage::ExtractFile(StfsFileEntry* entry, std::string outPath, void (*extractProgress)(void*,
    u32, u32), void* arg)
{
    if (!entry)
        throw XboxInternals::Error("STFS: nullptr file entry pointer");
    
    if (entry->nameLen == 0)
    {
        except.str(std::string());
        except << "STFS: File '" << entry->name.c_str() << "' doesn't exist in the package.\n";
        throw XboxInternals::Error(except.str());
    }

    if (entry->fileSize != 0 && entry->blocksForFile == 0)
    {
        except.str(std::string());
        except << "STFS: File '" << entry->name.c_str()
               << "' has data but no allocated blocks.\n";
        throw XboxInternals::Error(except.str());
    }

    // A corrupt file table can claim more bytes than the entry's block chain
    // can hold; the contiguous read path below sizes its buffer from the block
    // count, so reject the mismatch instead of overrunning it.
    if (entry->blocksForFile != 0 &&
        (static_cast<u64>(entry->blocksForFile) << 0xC) < entry->fileSize)
    {
        except.str(std::string());
        except << "STFS: File '" << entry->name.c_str()
               << "' is larger than its allocated blocks.\n";
        throw XboxInternals::Error(except.str());
    }

    // A zero-byte file has no start block (0xFFFFFF here, 0x7FFFFF in older
    // packages); extracting it must not go through the block table.
    if (entry->fileSize != 0)
        GetBlockHashEntry(entry->startingBlockNum);

    // create/truncate our out file
    FileIO outFile(outPath, true);

    // get the file size that we are extracting
    u32 fileSize = entry->fileSize;

    // make a special case for files of size 0
    if (fileSize == 0)
    {
        outFile.Close();

        // update progress if needed
        if (extractProgress != nullptr)
            extractProgress(arg, 1, 1);

        return;
    }

    // Optimize extraction for consecutive blocks when the chain is verified
    bool useOptimizedPath = XboxInternals::HasFlag(entry->flags, FileEntryFlags::ConsecutiveBlocks);
    if (useOptimizedPath)
    {
        bool contiguous = true;
        try
        {
            // Force-refresh to ensure we have an up-to-date chain before validating contiguity
            GenerateBlockChain(entry, true);

            if (entry->blockChain.size() != static_cast<size_t>(entry->blocksForFile))
                contiguous = false;
            else
            {
                for (size_t idx = 1; idx < entry->blockChain.size(); ++idx)
                {
                    const auto prev = static_cast<int>(entry->blockChain[idx - 1]);
                    const auto current = static_cast<int>(entry->blockChain[idx]);
                    if (current != prev + 1)
                    {
                        contiguous = false;
                        break;
                    }
                }
            }
        }
        catch (...)
        {
            contiguous = false;
        }

        if (!contiguous)
            useOptimizedPath = false;
    }

    if (useOptimizedPath)
    {
        // Allocate buffer for 0xAA blocks (optimal read size)
        std::vector<u8> buffer(0xAA000);

        // seek to the beginning of the file
        u32 startAddress = BlockToAddress(entry->startingBlockNum);
        io->SetPosition(startAddress);

        // calculate the number of blocks to read before we hit a table
        u32 blockCount = (ComputeLevel0BackingHashBlockNumber(entry->startingBlockNum) + blockStep[0])
            - ((startAddress - firstHashTableAddress) >> 0xC);

        // pick up the change at the beginning, until we hit a hash table
        if (entry->blocksForFile <= blockCount)
        {
            // The buffer holds exactly one hash-table group (0xAA blocks); a
            // larger size here would mean the block-count arithmetic is wrong.
            if (entry->fileSize > buffer.size())
                throw XboxInternals::Error("STFS: File size exceeds the contiguous read buffer.\n");

            io->ReadBytes(buffer.data(), entry->fileSize);
            outFile.Write(buffer.data(), entry->fileSize);

            // update progress if needed
            if (extractProgress != nullptr)
                extractProgress(arg, entry->blocksForFile, entry->blocksForFile);

            outFile.Close();
            return;
        }
        else
        {
            io->ReadBytes(buffer.data(), blockCount << 0xC);
            outFile.Write(buffer.data(), blockCount << 0xC);

            // update progress if needed
            if (extractProgress != nullptr)
                extractProgress(arg, blockCount, entry->blocksForFile);
        }

        // extract the blocks inbetween the tables
        u32 tempSize = (entry->fileSize - (blockCount << 0xC));
        while (tempSize >= 0xAA000)
        {
            // skip past the hash table(s)
            // STFS addresses are 32-bit (see BlockToAddress)
            u32 currentPos = XboxInternals::Narrow<u32>(io->GetPosition(), "STFS: The package offset");
            io->SetPosition(currentPos + GetHashTableSkipSize(currentPos));

            // read in the 0xAA blocks between the tables
            io->ReadBytes(buffer.data(), 0xAA000);

            // Write the bytes to the out file
            outFile.Write(buffer.data(), 0xAA000);

            tempSize -= 0xAA000;
            blockCount += 0xAA;

            // update progress if needed
            if (extractProgress != nullptr)
                extractProgress(arg, blockCount, entry->blocksForFile);
        }

        // pick up the change at the end
        if (tempSize != 0)
        {
            // skip past the hash table(s)
            // STFS addresses are 32-bit (see BlockToAddress)
            u32 currentPos = XboxInternals::Narrow<u32>(io->GetPosition(), "STFS: The package offset");
            io->SetPosition(currentPos + GetHashTableSkipSize(currentPos));

            // Read trailing data after hash tables
            io->ReadBytes(buffer.data(), tempSize);

            // Write it to the out file
            outFile.Write(buffer.data(), tempSize);

            // update progress if needed
            if (extractProgress != nullptr)
                extractProgress(arg, entry->blocksForFile, entry->blocksForFile);
        }
    }
    else
    {
        // generate the block chain which we have to extract
        u32 fullReadCounts = fileSize / 0x1000;

        fileSize -= (fullReadCounts * 0x1000);

        u32 block = entry->startingBlockNum;

        // allocate data for the blocks
        u8 data[0x1000];

        // read all the full blocks the file allocates
        std::unordered_set<u32> visitedBlocks;
        for (u32 i = 0; i < fullReadCounts; i++)
        {
            // Detect cycles
            if (!visitedBlocks.insert(block).second)
            {
                outFile.Close();
                except.str(std::string());
                except << "STFS: Block chain cycle detected at block " << block
                       << " while extracting '" << entry->name << "'";
                throw XboxInternals::Error(except.str());
            }

            ExtractBlock(block, data);
            outFile.Write(data, 0x1000);

            block = GetBlockHashEntry(block).nextBlock;

            // call the extract progress function if needed
            if (extractProgress != nullptr)
                extractProgress(arg, i + 1, entry->blocksForFile);
        }

        // read the remaining data
        if (fileSize != 0)
        {
            ExtractBlock(block, data, fileSize);
            outFile.Write(data, fileSize);

            // call the extract progress function if needed
            if (extractProgress != nullptr)
                extractProgress(arg, entry->blocksForFile, entry->blocksForFile);
        }
    }

    outFile.Close();
}

StfsFileEntry StfsPackage::InjectFile(std::string path, std::string pathInPackage,
    void(*injectProgress)(void*, u32, u32), void* arg)
{
    if (FileExists(pathInPackage, false))
        throw XboxInternals::Error("STFS: File already exists in the package.\n");

    // split the string and open a io
    std::vector<std::string> split = SplitString(pathInPackage, "\\");
    StfsFileListing* folder = nullptr;

    const size_t size = split.size();
    std::string fileName;
    if (size > 1)
    {
        // get the name
        fileName = split.at(size - 1);
        split.erase(split.begin() + (size - 1));

        // find the directory we'd like to inject to
        FindDirectoryListing(split, &fileListing, &folder, false);
        if (folder == nullptr)
            throw XboxInternals::Error("STFS: The given folder could not be found.\n");
    }
    else
    {
        fileName = pathInPackage;
        folder = &fileListing;
    }

    if (SiblingExists(*folder, fileName))
        throw XboxInternals::Error("STFS: A file or folder with that name already exists.\n");

    FileIO fileIn(path);

    fileIn.SetPosition(0, std::ios_base::end);
    // The entry stores the size in 32 bits; a larger file used to be cut to
    // its size modulo 4 GiB.
    if (fileIn.GetPosition() > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("STFS: File too large. Files in a package must be less than 4GB.\n");
    u32 fileSize = static_cast<u32>(fileIn.GetPosition());
    fileIn.SetPosition(0);

    // set up the entry
    StfsFileEntry entry;
    entry.name = fileName;

    if (fileName.length() > 0x28)
        throw XboxInternals::Error("STFS: File entry name length cannot be greater than 40(0x28) characters.\n");

    entry.fileSize = fileSize;
    entry.flags = FileEntryFlags::ConsecutiveBlocks;
    entry.pathIndicator = XboxInternals::Narrow<u16>(folder->folder.entryIndex, "STFS: The folder index");
    entry.startingBlockNum = kBlockChainTerminator;
    entry.blocksForFile = ((fileSize + 0xFFF) & 0xFFFFFFF000) >> 0xC;
    entry.createdTimeStamp = MSTimeToDWORD(CurrentMSTime());
    entry.accessTimeStamp = entry.createdTimeStamp;

    // update the progress if needed
    if (injectProgress != nullptr)
        injectProgress(arg, 0, entry.blocksForFile);

    u32 block = 0;
    u32 prevBlock = kBlockChainTerminator;
    u32 counter = 0;
    u8 data[0x1000];
    while (fileSize >= 0x1000)
    {
        block = AllocateBlock();

        if (entry.startingBlockNum == kBlockChainTerminator)
            entry.startingBlockNum = block;

        if (prevBlock != kBlockChainTerminator)
            SetNextBlock(prevBlock, block);

        prevBlock = block;

        // read the data;
        fileIn.ReadBytes(data, 0x1000);

        io->SetPosition(BlockToAddress(block));
        io->Write(data, 0x1000);

        fileSize -= 0x1000;

        // update the progress if needed
        if (injectProgress != nullptr)
            injectProgress(arg, ++counter, entry.blocksForFile);
    }

    if (fileSize != 0)
    {
        block = AllocateBlock();

        if (entry.startingBlockNum == kBlockChainTerminator)
            entry.startingBlockNum = block;

        if (prevBlock != kBlockChainTerminator)
            SetNextBlock(prevBlock, block);

        std::vector<u8> remainder(static_cast<size_t>(fileSize));
        fileIn.ReadBytes(remainder.data(), fileSize);
        io->SetPosition(BlockToAddress(block));
        io->Write(remainder.data(), fileSize);

        fileSize = 0;
        prevBlock = block;

        // update the progress if needed
        if (injectProgress != nullptr)
            injectProgress(arg, entry.blocksForFile, entry.blocksForFile);
    }
    fileIn.Close();

    // An empty file has no block 0 to link; writing the terminator here would
    // overwrite the first block's next-block field.
    if (prevBlock != kBlockChainTerminator)
        SetNextBlock(prevBlock, kBlockChainTerminator);

    folder->fileEntries.push_back(entry);
    WriteFileListing();

    if (topLevel == Level::Zero)
    {
        io->SetPosition(topTable.addressInFile);

        topTable.entryCount = metaData->stfsVolumeDescriptor.allocatedBlockCount;

        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            io->ReadBytes(topTable.entries[i].blockHash, 0x14);
            topTable.entries[i].status = io->ReadByte();
            topTable.entries[i].nextBlock = io->ReadInt24();
        }
    }
    return GetFileEntry(pathInPackage, false, nullptr, false);
}

StfsFileEntry StfsPackage::InjectData(u8* data, u32 length, std::string pathInPackage,
    void (*injectProgress)(void*, u32, u32), void* arg)
{
    if (FileExists(pathInPackage, false))
        throw XboxInternals::Error("STFS: File already exists in the package.\n");

    // split the string and open a io
    std::vector<std::string> split = SplitString(pathInPackage, "\\");
    StfsFileListing* folder = nullptr;

    const size_t size = split.size();
    std::string fileName;
    if (size > 1)
    {
        // get the name
        fileName = split.at(size - 1);
        split.erase(split.begin() + (size - 1));

        // find the directory we'd like to inject to
        FindDirectoryListing(split, &fileListing, &folder, false);
        if (folder == nullptr)
            throw XboxInternals::Error("STFS: The given folder could not be found.\n");
    }
    else
    {
        fileName = pathInPackage;
        folder = &fileListing;
    }

    if (SiblingExists(*folder, fileName))
        throw XboxInternals::Error("STFS: A file or folder with that name already exists.\n");

    u32 fileSize = length;

    // set up the entry
    StfsFileEntry entry;
    entry.name = fileName;
    entry.fileSize = fileSize;
    entry.flags = FileEntryFlags::ConsecutiveBlocks;
    entry.pathIndicator = XboxInternals::Narrow<u16>(folder->folder.entryIndex, "STFS: The folder index");
    entry.startingBlockNum = kBlockChainTerminator;
    entry.blocksForFile = ((fileSize + 0xFFF) & 0xFFFFFFF000) >> 0xC;

    u32 block = 0;
    u32 prevBlock = kBlockChainTerminator;
    u32 counter = 0;
    while (fileSize >= 0x1000)
    {
        block = AllocateBlock();

        if (entry.startingBlockNum == kBlockChainTerminator)
            entry.startingBlockNum = block;

        if (prevBlock != kBlockChainTerminator)
            SetNextBlock(prevBlock, block);

        prevBlock = block;

        // read the data
        u8* dataBlock = data + (counter++ * 0x1000);

        io->SetPosition(BlockToAddress(block));
        io->Write(dataBlock, 0x1000);

        fileSize -= 0x1000;

        // update the progress if needed
        if (injectProgress != nullptr)
            injectProgress(arg, counter, entry.blocksForFile);
    }

    if (fileSize != 0)
    {
        block = AllocateBlock();

        if (entry.startingBlockNum == kBlockChainTerminator)
            entry.startingBlockNum = block;

        if (prevBlock != kBlockChainTerminator)
            SetNextBlock(prevBlock, block);

        u8* blockData = data + (length - fileSize);
        io->SetPosition(BlockToAddress(block));
        io->Write(blockData, fileSize);

        fileSize = 0;
        prevBlock = block;

        // update the progress if needed
        if (injectProgress != nullptr)
            injectProgress(arg, entry.blocksForFile, entry.blocksForFile);
    }

    // Empty data has no last block; do not write the terminator into block 0.
    if (prevBlock != kBlockChainTerminator)
        SetNextBlock(prevBlock, kBlockChainTerminator);

    folder->fileEntries.push_back(entry);
    WriteFileListing();

    if (topLevel == Level::Zero)
    {
        io->SetPosition(topTable.addressInFile);

        topTable.entryCount = metaData->stfsVolumeDescriptor.allocatedBlockCount;

        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            io->ReadBytes(topTable.entries[i].blockHash, 0x14);
            topTable.entries[i].status = io->ReadByte();
            topTable.entries[i].nextBlock = io->ReadInt24();
        }
    }

    return GetFileEntry(pathInPackage, false, nullptr, false);
}

void StfsPackage::ReplaceFile(std::string path, StfsFileEntry* entry, std::string pathInPackage,
    void (*replaceProgress)(void*, u32, u32), void* arg)
{
    if (entry->nameLen == 0)
        throw XboxInternals::Error("STFS: File doesn't exists in the package.\n");

    FileIO fileIn(path);

    if (fileIn.Length() > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("STFS: File size exceeds the 32-bit on-disk limit.\n");
    const u32 fileSize = static_cast<u32>(fileIn.Length());

    // The blocks the old entry owns, in chain order. GenerateBlockChain stops on
    // cycles; the cap keeps a chain that runs into another file from being
    // reused or freed.
    std::vector<u32> owned;
    if (entry->blocksForFile != 0)
    {
        StfsFileEntry old = *entry;
        GenerateBlockChain(&old, true);
        old.blockChain.resize(std::min<size_t>(old.blockChain.size(), old.blocksForFile));
        owned = std::move(old.blockChain);
    }

    entry->fileSize = fileSize;
    entry->blocksForFile = static_cast<u32>((static_cast<u64>(fileSize) + 0xFFF) / 0x1000);

    u8 buffer[0x1000];
    u32 previous = kBlockChainTerminator;
    for (u32 i = 0; i < entry->blocksForFile; i++)
    {
        // Reuse the old blocks in order (already linked), then append.
        const u32 block = (i < owned.size()) ? owned[i] : AllocateBlock();
        if (i == 0)
            entry->startingBlockNum = block;
        else if (i >= owned.size())
            SetNextBlock(previous, block);

        const u32 length = (i + 1 == entry->blocksForFile && fileSize % 0x1000 != 0)
                ? fileSize % 0x1000 : 0x1000;
        fileIn.ReadBytes(buffer, length);
        io->SetPosition(BlockToAddress(block));
        io->Write(buffer, length);
        previous = block;

        if (replaceProgress != nullptr)
            replaceProgress(arg, i, entry->blocksForFile);
    }

    if (replaceProgress != nullptr)
        replaceProgress(arg, entry->blocksForFile, entry->blocksForFile);

    if (previous != kBlockChainTerminator)
        SetNextBlock(previous, kBlockChainTerminator);
    else
        entry->startingBlockNum = kBlockChainTerminator;

    if (owned.size() > entry->blocksForFile)
    {
        for (size_t i = entry->blocksForFile; i < owned.size(); i++)
            FreeBlock(owned[i]);
        metaData->WriteVolumeDescriptor();
    }

    entry->flags &= FileEntryFlags::Folder;

    io->SetPosition(entry->fileEntryAddress + 0x28);
    io->Write(static_cast<u8>(entry->nameLen | (XboxInternals::ToUnderlying(entry->flags) << 6)));
    io->WriteInt24(entry->blocksForFile, EndianType::Little);
    io->WriteInt24(entry->blocksForFile, EndianType::Little);

    io->SetPosition(entry->fileEntryAddress + 0x34);
    io->Write(entry->fileSize);
    UpdateEntry(pathInPackage, *entry);

    if (topLevel == Level::Zero)
    {
        io->SetPosition(topTable.addressInFile);

        for (u32 i = 0; i < topTable.entryCount; i++)
        {
            io->ReadBytes(topTable.entries[i].blockHash, 0x14);
            topTable.entries[i].status = io->ReadByte();
            topTable.entries[i].nextBlock = io->ReadInt24();
        }
    }

    // Clear cached block chains since we just modified this file's chain
    ClearCachedBlockChains();
}

void StfsPackage::ReplaceFile(std::string path, std::string pathInPackage, void (*replaceProgress)(void*,
    u32, u32), void* arg)
{
    StfsFileEntry entry = GetFileEntry(pathInPackage, false, nullptr, false);
    ReplaceFile(path, &entry, pathInPackage, replaceProgress, arg);
}

} // namespace XboxInternals
