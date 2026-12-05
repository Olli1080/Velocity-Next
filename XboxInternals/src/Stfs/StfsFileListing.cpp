// StfsPackage: The file listing: reading and writing it, finding, adding, renaming
// and removing entries, folders.

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/AsciiCase.h>

#include <algorithm>
#include <ranges>
#include <string_view>
#include <unordered_set>
#include <vector>
#include <string>

void StfsPackage::ReadFileListing()
{
    fileListing.fileEntries.clear();
    fileListing.folderEntries.clear();

    // setup the entry for the block chain
    StfsFileEntry entry;
    entry.startingBlockNum = metaData->stfsVolumeDescriptor.fileTableBlockNum;
    entry.fileSize = (metaData->stfsVolumeDescriptor.fileTableBlockCount * 0x1000);

    // generate a block chain for the full file listing
    u32 block = entry.startingBlockNum;

    StfsFileListing fl;
    u32 currentAddr;
    for (u32 x = 0; x < metaData->stfsVolumeDescriptor.fileTableBlockCount; x++)
    {
        currentAddr = BlockToAddress(block);
        io->SetPosition(currentAddr);

        for (u32 i = 0; i < 0x40; i++)
        {
            StfsFileEntry fe;

            // set the current position
            fe.fileEntryAddress = currentAddr + (i * 0x40);

            // calculate the entry index (in the file listing)
            fe.entryIndex = (x * 0x40) + i;

            // read the name, if the length is 0 then break
            fe.name = io->ReadString(0x28);

            // read the name length
            fe.nameLen = io->ReadByte();
            if ((fe.nameLen & 0x3F) == 0)
            {
                io->SetPosition(currentAddr + ((i + 1) * 0x40));
                continue;
            }
            else if (fe.name.length() == 0)
                break;

            // check for a mismatch in the total allocated blocks for the file
            fe.blocksForFile = io->ReadInt24(LittleEndian);
            io->SetPosition(3, std::ios_base::cur);

            // read more information
            fe.startingBlockNum = io->ReadInt24(LittleEndian);
            fe.pathIndicator = io->ReadWord();
            fe.fileSize = io->ReadDword();
            fe.createdTimeStamp = io->ReadDword();
            fe.accessTimeStamp = io->ReadDword();

            // get the flags
            fe.flags = fe.nameLen >> 6;

            // bits 6 and 7 are flags, clear them
            fe.nameLen &= 0x3F;

            fl.fileEntries.push_back(fe);
        }

        block = GetBlockHashEntry(block).nextBlock;
    }

    // sort the file listing
    AddToListing(&fl, &fileListing);
    writtenToFile = fileListing;
}

StfsFileListing StfsPackage::GetFileListing(bool forceUpdate)
{
    // update the file listing from file if requested
    if (forceUpdate)
        ReadFileListing();

    return fileListing;
}

StfsFileEntry StfsPackage::GetFileEntry(std::string pathInPackage, bool checkFolders,
    StfsFileEntry* newEntry, bool useWildcards)
{
    StfsFileEntry entry;
    
    GetFileEntry(SplitString(pathInPackage, "\\"), &fileListing, &entry, newEntry, (newEntry != NULL),
        checkFolders, useWildcards);

    if (entry.nameLen == 0)
    {
        except.str(std::string());
        except << "STFS: File entry '" << pathInPackage.c_str() << "' cannot be found in the package.\n";
        throw XboxInternals::Error(except.str());
    }

    return entry;
}

bool StfsPackage::FileExists(std::string pathInPackage, bool useWildcards)
{
    StfsFileEntry entry;
    GetFileEntry(SplitString(pathInPackage, "\\"), &fileListing, &entry, NULL, false, false,
        useWildcards);
    return (entry.nameLen != 0);
}

void StfsPackage::GetFileEntry(std::vector<std::string> locationOfFile, StfsFileListing* start,
    StfsFileEntry* out, StfsFileEntry* newEntry, bool updateEntry, bool checkFolders,
    bool useWildcards)
{
    bool found = false;

    // check to see if this is our last call
    if (locationOfFile.size() == 1)
    {
        // find the file
        for (u32 i = 0; i < start->fileEntries.size(); i++)
            if (MatchesFileName(locationOfFile.at(0), start->fileEntries.at(i).name, useWildcards))
            {
                // update the entry
                if (updateEntry)
                {
                    start->fileEntries.at(i) = *newEntry;
                    io->SetPosition(start->fileEntries.at(i).fileEntryAddress);
                    WriteFileEntry(&start->fileEntries.at(i));
                }

                // set the out value, and break
                if (out != NULL)
                    *out = start->fileEntries.at(i);

                found = true;
                break;
            }

        if (!found && checkFolders)
        {
            // find the file
            for (u32 i = 0; i < start->folderEntries.size(); i++)
                if (MatchesFileName(locationOfFile.at(0), start->folderEntries.at(i).folder.name, useWildcards))
                {
                    // update the entry
                    if (updateEntry)
                    {
                        start->folderEntries.at(i).folder = *newEntry;
                        io->SetPosition(start->folderEntries.at(i).folder.fileEntryAddress);
                        WriteFileEntry(&start->folderEntries.at(i).folder);
                    }

                    // set the out value, and break
                    if (out != NULL)
                        *out = start->folderEntries.at(i).folder;
                    found = true;
                    break;
                }
        }
    }
    else
    {
        // find the next folder
        for (u32 i = 0; i < start->folderEntries.size(); i++)
            if (MatchesFileName(locationOfFile.at(0), start->folderEntries.at(i).folder.name, useWildcards))
            {
                // erase the found folder from the vector
                locationOfFile.erase(locationOfFile.begin());

                // recursively call GetFileEntry again with the updated vector, and break
                GetFileEntry(locationOfFile, &start->folderEntries.at(i), out, newEntry, updateEntry, checkFolders, useWildcards);
                found = true;
                break;
            }
    }

    // set the out to null if the file doesn't exist
    if (!found && out != nullptr)
        out->nameLen = 0;
}

std::vector<std::string> StfsPackage::SplitString(std::string str, std::string delimeter)
{
    // Empty parts are dropped, except the last one: "a\\" gives {"a", ""}
    // and "" gives {""}.
    std::vector<std::string> splits;
    for (const auto part : std::views::split(std::string_view(str), std::string_view(delimeter)))
        splits.emplace_back(part.begin(), part.end());
    if (splits.empty())
        return {std::string()};

    splits.erase(std::remove_if(splits.begin(), splits.end() - 1,
            [](const std::string &part) { return part.empty(); }), splits.end() - 1);
    return splits;
}

void StfsPackage::AddToListing(StfsFileListing* fullListing, StfsFileListing* out)
{
    for (u32 i = 0; i < fullListing->fileEntries.size(); i++)
    {
        // check if the file is a directory
        bool isDirectory = (fullListing->fileEntries.at(i).flags & 2);

        // make sure the file belongs to the current folder
        if (fullListing->fileEntries.at(i).pathIndicator == out->folder.entryIndex)
        {
            // add it if it's a file
            if (!isDirectory)
                out->fileEntries.push_back(fullListing->fileEntries.at(i));
            // if it's a directory and not the current directory, then add it
            else if (isDirectory && fullListing->fileEntries.at(i).entryIndex != out->folder.entryIndex)
            {
                StfsFileListing fl;
                fl.folder = fullListing->fileEntries.at(i);
                out->folderEntries.push_back(fl);
            }
        }
    }

    // for every folder added, add the files to them
    for (u32 i = 0; i < out->folderEntries.size(); i++)
        AddToListing(fullListing, &out->folderEntries.at(i));
}

void StfsPackage::RemoveFile(StfsFileEntry entry)
{
    bool found = false;

    std::vector<StfsFileEntry> files, folders;
    GenerateRawFileListing(&fileListing, &files, &folders);

    // remove the file from the listing
    for (u32 i = 0; i < files.size(); i++)
        if (files.at(i).name == entry.name && files.at(i).pathIndicator == entry.pathIndicator)
        {
            files.erase(files.begin() + i);
            found = true;
            break;
        }

    // make sure the file was found in the package
    if (!found)
        throw XboxInternals::Error("STFS: File could not be deleted because it doesn't exist in the package.\n");

    // Free only the blocks the entry owns: a zero-block entry's start is the
    // terminator, 0x7FFFFF (older Velocity) or 0 (another file's block).
    if (entry.blocksForFile != 0)
    {
        GenerateBlockChain(&entry, true);
        const size_t owned = std::min<size_t>(entry.blockChain.size(), entry.blocksForFile);
        for (size_t i = 0; i < owned; ++i)
            FreeBlock(entry.blockChain[i]);
    }

    // update the file listing
    WriteFileListing(true, &files, &folders);
}

void StfsPackage::WriteFileListing(bool usePassed, std::vector<StfsFileEntry>* outFis,
    std::vector<StfsFileEntry>* outFos)
{
    // get the raw file listing
    std::vector<StfsFileEntry> outFiles, outFolders;

    if (!usePassed)
        GenerateRawFileListing(&fileListing, &outFiles, &outFolders);
    else
    {
        outFiles = *outFis;
        outFolders = *outFos;
    }

    // take out the 'Root' directory
    outFolders.erase(outFolders.begin());

    // initialize the folders map (used in new path indicators)
    std::map<u32, int> folders;
    folders[0xFFFF] = 0xFFFF;

    bool alwaysAllocate = false, firstCheck = true;

    // go to the block where the file listing begins (for overwriting)
    u32 block = metaData->stfsVolumeDescriptor.fileTableBlockNum;
    io->SetPosition(BlockToAddress(block));

    u32 outFileSize = outFolders.size();

    // add all folders to the folders map
    for (u32 i = 0; i < outFileSize; i++)
        folders[outFolders.at(i).entryIndex] = i;

    // Write the folders to the listing
    for (u32 i = 0; i < outFolders.size(); i++)
    {
        // check to see if we need to go to the next block
        if (firstCheck)
            firstCheck = false;
        else if ((i + 1) % 0x40 == 0)
        {
            // check if we need to allocate a new block
            u32 nextBlock;
            if (alwaysAllocate)
            {
                nextBlock = AllocateBlock();

                // if so, set the current block pointing to the next one
                SetNextBlock(block, nextBlock);
            }
            else
            {
                // see if a block was already allocated with the previous table
                nextBlock = GetBlockHashEntry(block).nextBlock;

                // if not, allocate one and make it so it always allocates
                if (nextBlock == kBlockChainTerminator)
                {
                    nextBlock = AllocateBlock();
                    SetNextBlock(block, nextBlock);
                    alwaysAllocate = true;
                }
            }

            // go to the next block position
            block = nextBlock;
            io->SetPosition(BlockToAddress(block));
        }

        // set the correct path indicator
        outFolders.at(i).pathIndicator = folders[outFolders.at(i).pathIndicator];

        // Write the file (folder) entry to file
        WriteFileEntry(&outFolders.at(i));
    }

    // same as above
    int outFoldersAndFilesSize = outFileSize + outFiles.size();
    for (int i = outFileSize; i < outFoldersAndFilesSize; i++)
    {
        if (firstCheck)
            firstCheck = false;
        else if (i % 0x40 == 0)
        {
            u32 nextBlock;
            if (alwaysAllocate)
            {
                nextBlock = AllocateBlock();
                SetNextBlock(block, nextBlock);
            }
            else
            {
                nextBlock = GetBlockHashEntry(block).nextBlock;
                if (nextBlock == kBlockChainTerminator)
                {
                    nextBlock = AllocateBlock();
                    SetNextBlock(block, nextBlock);
                    alwaysAllocate = true;
                }
            }

            block = nextBlock;
            io->SetPosition(BlockToAddress(block));
        }

        outFiles.at(i - outFileSize).pathIndicator = folders[outFiles.at(i - outFileSize).pathIndicator];
        WriteFileEntry(&outFiles.at(i - outFileSize));
    }

    // Write remaining null bytes
    u32 remainingEntries = (outFoldersAndFilesSize % 0x40);
    int remainer = 0;
    if (remainingEntries > 0)
        remainer = (0x40 - remainingEntries) * 0x40;
    std::vector<u8> nullBytes(static_cast<size_t>(remainer));
    memset(nullBytes.data(), 0, remainer);
    io->Write(nullBytes.data(), remainer);

    // update the file table block count and Write it to file
    metaData->stfsVolumeDescriptor.fileTableBlockCount = (outFoldersAndFilesSize / 0x40) + 1;
    if (outFoldersAndFilesSize % 0x40 == 0 && outFoldersAndFilesSize != 0)
        metaData->stfsVolumeDescriptor.fileTableBlockCount--;
    metaData->WriteVolumeDescriptor();

    ReadFileListing();
}

void StfsPackage::WriteFileEntry(StfsFileEntry* entry)
{
    // update the name length so it matches the string
    entry->nameLen = entry->name.length();

    if (entry->nameLen > 0x28)
        throw XboxInternals::Error("STFS: File entry name length cannot be greater than 40(0x28) characters.\n");

    // put the flags and name length into one byte
    u8 nameLengthAndFlags = entry->nameLen | (entry->flags << 6);

    // Write the entry
    io->Write(entry->name, 0x28, false);
    io->Write(nameLengthAndFlags);
    io->WriteInt24(entry->blocksForFile, LittleEndian);
    io->WriteInt24(entry->blocksForFile, LittleEndian);
    io->WriteInt24(entry->startingBlockNum, LittleEndian);
    io->Write(entry->pathIndicator);
    io->Write(entry->fileSize);
    io->Write(entry->createdTimeStamp);
    io->Write(entry->accessTimeStamp);
}

void StfsPackage::RemoveFile(std::string pathInPackage)
{
    RemoveFile(GetFileEntry(pathInPackage, false, NULL, false));
}

void StfsPackage::FindDirectoryListing(std::vector<std::string> locationOfDirectory, StfsFileListing* start,
    StfsFileListing** out, bool useWildcards)
{
    if (out == nullptr || start == nullptr || *out != nullptr)
        return;

    if (locationOfDirectory.empty())
    {
        *out = start;
        return;
    }

    const bool finalLoop = (locationOfDirectory.size() == 1);
    const std::string &childName = locationOfDirectory.front();

    for (u32 i = 0; i < start->folderEntries.size(); i++)
    {
        StfsFileListing &child = start->folderEntries.at(i);
        if (!MatchesFileName(childName, child.folder.name, useWildcards))
            continue;

        if (finalLoop)
        {
            *out = &child;
            return;
        }

        // Descend into the matching folder only. Searching every sibling here
        // made "A\Q" resolve to "Z\Q" whenever A had no Q.
        std::vector<std::string> remaining(locationOfDirectory.begin() + 1, locationOfDirectory.end());
        FindDirectoryListing(remaining, &child, out, useWildcards);
        if (*out != nullptr)
            return;
    }
}

void StfsPackage::UpdateEntry(std::string pathInPackage, StfsFileEntry entry)
{
    GetFileEntry(SplitString(pathInPackage, "\\"), &fileListing, NULL, &entry, true, false, false);
}

StfsFileEntry* StfsPackage::FindCachedFileEntry(StfsFileListing *listing, const StfsFileEntry &entry)
{
    for (StfsFileEntry &file : listing->fileEntries)
    {
        if (file.name != entry.name)
            continue;

        if (entry.blocksForFile != 0)
        {
            // A file's first block belongs to no other file; its table slot
            // moves whenever WriteFileListing rewrites the table.
            if (file.blocksForFile != 0 && file.startingBlockNum == entry.startingBlockNum)
                return &file;
        }
        // An entry without blocks has no unique block; match its exact slot.
        else if (file.blocksForFile == 0 && file.fileEntryAddress == entry.fileEntryAddress &&
                 file.pathIndicator == entry.pathIndicator)
        {
            return &file;
        }
    }

    for (StfsFileListing &folder : listing->folderEntries)
        if (StfsFileEntry *found = FindCachedFileEntry(&folder, entry))
            return found;

    return nullptr;
}

bool StfsPackage::SiblingExists(const StfsFileListing &parent, const std::string &name)
{
    // Kernel lookups are case-insensitive, so collisions are too.
    for (const StfsFileEntry &file : parent.fileEntries)
        if (MatchesFileName(name, file.name, false))
            return true;

    for (const StfsFileListing &folder : parent.folderEntries)
        if (MatchesFileName(name, folder.folder.name, false))
            return true;

    return false;
}

void StfsPackage::RenameFile(std::string newName, std::string pathInPackage)
{
    if (newName.empty() || newName.length() > 0x28)
        throw XboxInternals::Error("STFS: File entry name length must be 1 to 40(0x28) characters.\n");

    StfsFileEntry entry = GetFileEntry(pathInPackage, true, NULL, false);

    // A case-only rename keeps the same entry; anything else must not collide
    // with a sibling in the same folder.
    if (!MatchesFileName(newName, entry.name, false))
    {
        std::vector<std::string> parentPath = SplitString(pathInPackage, "\\");
        parentPath.pop_back();

        StfsFileListing *parent = NULL;
        FindDirectoryListing(parentPath, &fileListing, &parent, false);
        if (parent == NULL)
            throw XboxInternals::Error("STFS: The given folder could not be found.\n");

        if (SiblingExists(*parent, newName))
            throw XboxInternals::Error("STFS: A file or folder with that name already exists.\n");
    }

    entry.name = newName;

    // update the entry in memory
    GetFileEntry(pathInPackage, true, &entry, false);

    io->SetPosition(entry.fileEntryAddress);
    WriteFileEntry(&entry);
}

void StfsPackage::CreateFolder(std::string pathInPackage)
{
    // split the string and open a io
    std::vector<std::string> split = SplitString(pathInPackage, "\\");

    StfsFileListing* folder = NULL;
    FindDirectoryListing(split, &fileListing, &folder, false);
    if (folder != NULL)
        throw XboxInternals::Error("STFS: Directory already exists in the package.\n");

    int size = split.size();
    std::string fileName;
    if (size > 1)
    {
        // get the name
        fileName = split.at(size - 1);
        split.erase(split.begin() + (size - 1));

        // find the directory we'd like to inject to
        FindDirectoryListing(split, &fileListing, &folder, false);
        if (folder == NULL)
            throw XboxInternals::Error("STFS: The given folder could not be found.\n");
    }
    else
    {
        fileName = pathInPackage;
        folder = &fileListing;
    }

    if (SiblingExists(*folder, fileName))
        throw XboxInternals::Error("STFS: A file or folder with that name already exists.\n");

    // set up the entry
    StfsFileEntry entry;
    entry.name = fileName;

    if (fileName.length() > 0x28)
        throw XboxInternals::Error("STFS: File entry name length cannot be greater than 40(0x28) characters.\n");

    entry.nameLen = fileName.length();
    entry.fileSize = 0;
    entry.flags = Folder;
    entry.pathIndicator = folder->folder.entryIndex;
    entry.startingBlockNum = 0;
    entry.blocksForFile = 0;
    entry.createdTimeStamp = MSTimeToDWORD(TimetToMSTime(time(NULL)));
    entry.accessTimeStamp = entry.createdTimeStamp;

    // WriteFileListing keys its path-indicator remap on the pre-write entry
    // indices. A new folder has no slot yet, so give it an index that no
    // existing folder uses; the default 0 collides with the first folder and
    // makes siblings resolve to the wrong parent (or to themselves).
    {
        std::unordered_set<u32> usedIndices;
        std::vector<StfsFileEntry> allFiles, allFolders;
        GenerateRawFileListing(&fileListing, &allFiles, &allFolders);
        for (const StfsFileEntry &existing : allFolders)
            if (existing.entryIndex != 0xFFFF)
                usedIndices.insert(existing.entryIndex);

        u32 newIndex = 0;
        while (newIndex < 0xFFFF && usedIndices.count(newIndex) != 0)
            ++newIndex;

        if (newIndex == 0xFFFF)
            throw XboxInternals::Error("STFS: Too many folders in the package.\n");

        entry.entryIndex = newIndex;
    }

    StfsFileListing newFolder;
    newFolder.folder = entry;

    // add the entry to the listing
    folder->folderEntries.push_back(newFolder);
    WriteFileListing();
}

void StfsPackage::GenerateRawFileListing(StfsFileListing* in, std::vector<StfsFileEntry>* outFiles,
    std::vector<StfsFileEntry>* outFolders)
{
    int fiEntries = in->fileEntries.size();
    int foEntries = in->folderEntries.size();

    for (int i = 0; i < fiEntries; i++)
        outFiles->push_back(in->fileEntries.at(i));

    outFolders->push_back(in->folder);

    for (int i = 0; i < foEntries; i++)
        GenerateRawFileListing(&in->folderEntries.at(i), outFiles, outFolders);
}

bool StfsPackage::MatchesFileName(const std::string &pattern, const std::string &name,
    bool useWildcards)
{
    // Kernel StfsLookupElementNameInDirectory compares with
    // IoIsNameInExpression(..., TRUE): case-insensitive, '*' and '?'.
    if (!useWildcards)
        return AsciiCase::Equal(pattern, name);

    size_t p = 0, n = 0;
    size_t star = std::string::npos;
    size_t mark = 0;

    while (n < name.size())
    {
        if (p < pattern.size() && (pattern[p] == '?' ||
                AsciiCase::Upper(pattern[p]) == AsciiCase::Upper(name[n])))
        {
            ++p;
            ++n;
        }
        else if (p < pattern.size() && pattern[p] == '*')
        {
            star = p++;
            mark = n;
        }
        else if (star != std::string::npos)
        {
            p = star + 1;
            n = ++mark;
        }
        else
            return false;
    }

    while (p < pattern.size() && pattern[p] == '*')
        ++p;

    return p == pattern.size();
}
