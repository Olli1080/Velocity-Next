#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Fatx/FatxHelpers.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <limits>
#include <utility>
#include <vector>

namespace XboxInternals
{

FatxIO::FatxIO(BaseIO *device, FatxFileEntry *entry) :
    entry(entry), device(device), pos(0), maxReadConsecutive(0)
{
    // if it's a new file, then don't do any seeking yet
    if (entry->startingCluster != 0)
        SetPosition(0);
}

FatxIO::~FatxIO()
{
}

void FatxIO::SetPosition(u64 position, std::ios_base::seekdir dir)
{
    if (dir == std::ios_base::cur)
        position += pos;
    else if (dir == std::ios_base::end)
        position = (Length() + position);

    pos = position;

    // Seeking never allocates: WriteBytes() grows and re-maps, ReadBytes()
    // rejects the read. A directory's size is its record count, so its writes
    // legitimately land at and past it.
    if (pos >= entry->fileSize && !XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
        return;

    // A zero cluster size indicates a corrupt partition header.
    if (entry->partition->clusterSize == 0)
        throw XboxInternals::Error("FATX: Invalid cluster size.\n");

    // calculate the cluster index to look at
    const u64 clusterIndex = position / entry->partition->clusterSize;

    if (clusterIndex >= entry->clusterChain.size())
        throw XboxInternals::Error("FATX: Cluster chain not sufficient enough for file size.\n");

    u32 cluster = entry->clusterChain.at(static_cast<size_t>(clusterIndex));    // below size(), checked above

    // calculate the read position; the remainder is below the u32 cluster size
    u32 startInCluster = static_cast<u32>(position % entry->partition->clusterSize);
    const u64 driveOff = ClusterToOffset(entry->partition, cluster) + startInCluster;

    // this stores how many bytes we have until we reach another cluster
    maxReadConsecutive = entry->partition->clusterSize - startInCluster;

    // set the position
    device->SetPosition(driveOff);
}

void FatxIO::Flush()
{
    device->Flush();
}

void FatxIO::Close()
{
    // nothing to close since this doesn't actually have a file open
}

static void RequireIntactChain(const FatxFileEntry &entry)
{
    if (entry.chainDamaged)
        throw FatxDamagedChainError("FATX: The cluster chain of \"" + entry.name +
                "\" is damaged: it runs past the end of the file or ends in a free cluster. "
                "Repair it first.\n");
}

void FatxIO::RepairClusterChain()
{
    if (!entry->chainDamaged)
        return;
    if (entry->startingCluster == 0 || entry->clusterChain.empty())
        throw XboxInternals::Error("FATX: The cluster chain has not been read.\n");

    WriteClusterChain(entry->partition, entry->startingCluster, entry->clusterChain);
    entry->chainDamaged = false;
}

u32 FatxIO::AllocateMemory(u64 byteAmount)
{
    const u32 clusterSize = entry->partition->clusterSize;
    if (clusterSize == 0)
        throw XboxInternals::Error("FATX: Invalid cluster size.\n");

    // the new clusters are appended to the chain, so it has to be the whole chain
    if (entry->startingCluster != 0 && entry->clusterChain.empty())
        throw XboxInternals::Error("FATX: The cluster chain has not been read.\n");

    const bool isDirectory = XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory);

    // a request for nothing still gives an empty entry its first cluster
    const bool wasZero = (byteAmount == 0);
    if (wasZero)
        byteAmount = 1;

    // What the chain has to hold afterwards. A file's size is stored in 32
    // bits; a directory's fileSize is the offset of its next record.
    const u64 newSize = u64{entry->fileSize} + byteAmount;
    if (!isDirectory && !wasZero && newSize > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("FATX: A file cannot grow past 4 GiB.\n");

    // Allocate what the chain lacks for that size. This used to be worked out
    // from the room left in the last cluster, which was added to the request
    // instead of taken off it.
    const u64 clustersNeeded = (newSize + clusterSize - 1) / clusterSize;
    // newSize is below 2^33, so the difference fits 32 bits for any cluster size
    const u32 clusterCount = clustersNeeded > entry->clusterChain.size()
            ? static_cast<u32>(clustersNeeded - entry->clusterChain.size())
            : 0;
    const bool fileIsNull = (entry->fileSize == 0 || entry->startingCluster == 0);

    // New clusters are linked behind the chain, which has to be intact for
    // that. Growing inside the last cluster does not touch the chain.
    if (clusterCount != 0)
        RequireIntactChain(*entry);

    // preserve the position
    u64 savedPosition = device->GetPosition();

    // get the free clusters
    std::vector<u32> freeClusters = getFreeClusters(entry->partition, clusterCount);
    if (freeClusters.size() != clusterCount)
        throw XboxInternals::Error("FATX: Cannot find requested amount of free clusters.\n");

    if (!isDirectory && !wasZero)
        entry->fileSize = static_cast<u32>(newSize);     // checked above

    // if it's a folder, then we need to 0xFF out all of the clusters allocated so that it doesn't pick up fake entries
    if (XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
    {
        std::vector<u8> ffBuff(entry->partition->clusterSize, 0xFF);

        for (size_t i = 0; i < freeClusters.size(); i++)
        {
            device->SetPosition(ClusterToOffset(entry->partition, freeClusters.at(i)));
            device->WriteBytes(ffBuff.data(), entry->partition->clusterSize);
        }
    }

    // add the free clusters to the cluster chain
    for (size_t i = 0; i < freeClusters.size(); i++)
        entry->clusterChain.push_back(freeClusters.at(i));

    if (fileIsNull)
        entry->startingCluster = entry->clusterChain.at(0);

    // Write the cluster chain (only if it's changed)
    if (clusterCount != 0)
        WriteClusterChain(entry->partition, entry->startingCluster, entry->clusterChain);

    if (entry->address != -1)
        WriteEntryToDisk();

    // preserve the position
    device->SetPosition(savedPosition);

    return clusterCount;
}

u64 FatxIO::GetPosition()
{
    return pos;
}

u64 FatxIO::Length()
{
    return entry->fileSize;
}

u64 FatxIO::GetDrivePosition()
{
    return device->GetPosition();
}

FatxFileEntry* FatxIO::GetFatxFileEntry()
{
    return entry;
}

void FatxIO::ReadBytes(u8 *outBuffer, u32 len)
{
    if (!XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory) &&
            (pos > entry->fileSize || len > entry->fileSize - pos))
        throw XboxInternals::Error("FATX: Cannot read past the end of the file.\n");

    // get the length
    u32 origLen = len;

    u32 bytesToRead = (len <= maxReadConsecutive) ? len : maxReadConsecutive;
    device->ReadBytes(outBuffer, bytesToRead);
    len -= bytesToRead;
    SetPosition(pos + bytesToRead);

    while (len >= entry->partition->clusterSize)
    {
        // calculate how many bytes to read
        device->ReadBytes(outBuffer + (origLen - len), maxReadConsecutive);

        // update the position
        SetPosition(pos + maxReadConsecutive);

        // update the length
        len -= maxReadConsecutive;
    }

    if (len > 0)
    {
        device->ReadBytes(outBuffer + (origLen - len), len);
        SetPosition(pos + len);
    }
}

void FatxIO::WriteBytes(u8 *buffer, u32 len)
{
    if (!XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory) && pos + len > entry->fileSize)
    {
        // Grow by the gap as well: a seek past EOF no longer allocates.
        AllocateMemory(pos + len - entry->fileSize);
        SetPosition(pos);
    }

    // get the length
    u32 origLen = len;

    u32 bytesToWrite = (len <= maxReadConsecutive) ? len : maxReadConsecutive;
    device->WriteBytes(buffer, bytesToWrite);
    len -= bytesToWrite;
    SetPosition(pos + bytesToWrite);

    while (len >= entry->partition->clusterSize)
    {
        // calculate how many bytes to read
        device->WriteBytes(buffer + (origLen - len), maxReadConsecutive);

        // update the position
        SetPosition(pos + maxReadConsecutive);

        // update the length
        len -= maxReadConsecutive;
    }

    if (len > 0)
        device->WriteBytes(buffer + (origLen - len), len);
}

void FatxIO::EraseIndexRanges(std::vector<u32> &list, std::vector<Range> ranges)
{
    // Erase from the highest index down: an erase shifts every later index, so
    // the original indices are only valid in descending order.
    std::sort(ranges.begin(), ranges.end(),
            [](const Range &a, const Range &b) { return a.start > b.start; });

    for (const Range &r : ranges)
    {
        if (r.start + r.len > list.size())
            throw XboxInternals::Error("FATX: Cluster range out of bounds.\n");
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(r.start),
                list.begin() + static_cast<std::ptrdiff_t>(r.start + r.len));
    }
}

std::vector<u32> FatxIO::getFreeClusters(Partition *part, u32 count)
{
    std::vector<u32> freeClusters(count);
    std::vector<Range> consecutiveClusters;
    std::vector<Range> usedRanges;

    // check to see if we have enough free clusters left
    if (count > part->freeClusters.size())
    {
        std::stringstream ss;
        ss << "FATX: Out of memory. There are only ";
        ss << ByteSizeToString(part->freeClusters.size() * part->clusterSize).c_str();
        ss << " of free memory remaining on this partition.\n";

        throw XboxInternals::Error(ss.str());
    }

    // get the consecutive clusters
    GetConsecutive(part->freeClusters, consecutiveClusters);

    // sort the consecutive clusters so that the longest ranges are at the beginning
    std::sort(consecutiveClusters.begin(), consecutiveClusters.end(), compareRanges);

    // first get clusters that are consecutive
    u32 i = 0, currentIndex = 0;
    while (count > 0 && i < consecutiveClusters.size())
    {
        // get the amount of clusters to copy from the consecutive cluster range
        // no more than count, so it fits in a u32
        u32 clustersToCopy = static_cast<u32>(std::min<u64>(count, consecutiveClusters.at(i).len));
        std::vector<u32>::iterator rangeStart = part->freeClusters.begin() + consecutiveClusters.at(
                    i).start;

        // get that calculated amount of consecutive clusters
        std::copy(rangeStart, rangeStart + clustersToCopy, freeClusters.begin() + currentIndex);

        Range r = { consecutiveClusters.at(i).start, clustersToCopy };
        usedRanges.push_back(r);

        count -= clustersToCopy;
        currentIndex += clustersToCopy;
        i++;
    }

    // remove all of the used clusters
    EraseIndexRanges(part->freeClusters, usedRanges);

    // if we still need more clusters, then we'll just copy over non-consecutive ones that are left
    std::copy(part->freeClusters.begin(), part->freeClusters.begin() + count,
              freeClusters.begin() + currentIndex);
    part->freeClusters.erase(part->freeClusters.begin(), part->freeClusters.begin() + count);

    return freeClusters;
}

void FatxIO::ReleaseClusters(BaseIO *device, Partition *part, std::vector<u32> clusters)
{
    std::sort(clusters.begin(), clusters.end());
    clusters.erase(std::unique(clusters.begin(), clusters.end()), clusters.end());
    if (clusters.empty())
        return;

    for (const u32 cluster : clusters)
        if (std::binary_search(part->freeClusters.begin(), part->freeClusters.end(), cluster))
            throw XboxInternals::Error("FATX: Error freeing cluster, cluster already free.\n");

    SetAllClusters(device, part, clusters, FAT_CLUSTER_AVAILABLE);

    std::vector<u32> freeClusters;
    freeClusters.reserve(part->freeClusters.size() + clusters.size());
    std::merge(part->freeClusters.begin(), part->freeClusters.end(), clusters.begin(), clusters.end(),
            std::back_inserter(freeClusters));
    part->freeClusters = std::move(freeClusters);
}

void FatxIO::SetAllClusters(BaseIO *device, Partition *part, std::vector<u32> &clusters,
        u32 value)
{
    // sort the clusters numerically, order doesn't matter any more since we're just setting them all to the same value.
    // An empty file has none; the insertion sort used here dereferenced the
    // first element anyway, so removing an empty file crashed.
    std::sort(clusters.begin(), clusters.end());

    // we'll work with the clusters in 0x10000 chunks to minimize the amount of reads
    u8 buffer[0x10000];

    for (u32 i = 0; i < clusters.size(); i++)
    {
        // seek to the lowest cluster in the chainmap, but round to get a fast read
        u64 clusterEntryAddr = (part->address + 0x1000 + clusters.at(i) * part->clusterEntrySize);
        device->SetPosition(DownToNearestSector(clusterEntryAddr));

        // read in a chunk of the chainmap
        device->ReadBytes(buffer, 0x10000);

        // open a MemoryIO on the memory for easier access
        MemoryIO bufferIO(buffer, 0x10000);

        // calculate the offset of the cluster in the buffer
        u64 clusterEntryOffset = clusterEntryAddr - DownToNearestSector(clusterEntryAddr);

        // loop while still in the bounds of the buffer
        while (clusterEntryOffset < 0x10000)
        {
            // seek to the address of the cluster in the buffer
            bufferIO.SetPosition(clusterEntryOffset);

            // set the cluster chain map entry to the value requested
            if (part->clusterEntrySize == 2)
                bufferIO.Write(static_cast<u16>(value));
            else
                bufferIO.Write(static_cast<u32>(value));

            if (i + 1 == clusters.size())
            {
                ++i;
                break;
            }

            // calculate the value of the next cluster entry
            clusterEntryOffset = (part->address + 0x1000 + clusters.at(++i) * part->clusterEntrySize) -
                    DownToNearestSector(clusterEntryAddr);
        }
        --i;

        // once we're done then Write the block of memory back
        device->SetPosition(DownToNearestSector(clusterEntryAddr));
        device->WriteBytes(buffer, 0x10000);
    }

    // flush the device just to be safe
    device->Flush();
}

void FatxIO::WriteEntryToDisk(std::vector<u32> *clusterChain)
{
    bool isDeleted = (entry->nameLen == FATX_ENTRY_DELETED);
    u8 nameLen;
    if (isDeleted)
        nameLen = FATX_ENTRY_DELETED;
    else
    {
        // Check before narrowing: a 258-character name used to pass as 2.
        if (entry->name.empty() || entry->name.length() > FATX_ENTRY_MAX_NAME_LENGTH)
            throw XboxInternals::Error("FATX: Entry name must be 1 to 42 characters long.\n");
        nameLen = static_cast<u8>(entry->name.length());
    }
    bool wantsToWriteClusterChain = (clusterChain != nullptr);

    if (wantsToWriteClusterChain && entry->startingCluster != clusterChain->at(0))
        throw XboxInternals::Error("FATX: Entry starting cluster does not match with cluster chain.\n");

    device->SetPosition(entry->address);
    device->Write(nameLen);
    device->Write(XboxInternals::ToUnderlying(entry->fileAttributes));
    device->Write(entry->name, FATX_ENTRY_MAX_NAME_LENGTH, false, 0xFF);
    device->Write(entry->startingCluster);

    if (XboxInternals::HasFlag(entry->fileAttributes, FatxDirentAttributes::Directory))
        device->Write(u32{0});
    else
        device->Write(entry->fileSize);

    device->Write(entry->creationDate);
    device->Write(entry->lastWriteDate);
    device->Write(entry->lastAccessDate);

    if (wantsToWriteClusterChain)
    {
        SetAllClusters(device, entry->partition, entry->clusterChain, FAT_CLUSTER_AVAILABLE);
        WriteClusterChain(entry->partition, entry->startingCluster, *clusterChain);
    }
}

void FatxIO::ReplaceFile(std::string sourcePath, void (*progress)(void *, u32, u32), void *arg)
{
    // open the file to replace the current one with
    FileIO inFile(sourcePath);

    // get the size of the file
    inFile.SetPosition(0, std::ios_base::end);
    u64 fileSize = inFile.GetPosition();

    // the entry stores the size in 32 bits
    if (fileSize > std::numeric_limits<u32>::max())
        throw XboxInternals::Error("FATX: File too large. All files in this file system must be less than 4GB.\n");

    if (fileSize == 0)
    {
        inFile.Close();

        // An empty file owns no clusters. Write the entry first, so it never
        // points at clusters that are already free.
        if (entry->startingCluster != 0 && entry->clusterChain.empty())
            throw XboxInternals::Error("FATX: The cluster chain has not been read.\n");
        std::vector<u32> clustersToFree = std::move(entry->clusterChain);
        entry->clusterChain.clear();
        entry->startingCluster = 0;
        entry->fileSize = 0;
        WriteEntryToDisk();
        ReleaseClusters(device, entry->partition, std::move(clustersToFree));

        pos = 0;
        if (progress)
            progress(arg, 1, 1);
        return;
    }

    // The chain is rewritten below; not before it is repaired.
    RequireIntactChain(*entry);

    // reset the position
    inFile.SetPosition(0);

    // calculate the amount of clusters for the file
    // at most fileSize, which is below 4 GiB (checked above)
    u32 clusterCount = static_cast<u32>((fileSize / entry->partition->clusterSize) + ((fileSize %
            entry->partition->clusterSize == 0) ? 0 : 1));

    // if the file is smaller, then we can free up some clusters at the end
    if (clusterCount < entry->clusterChain.size())
    {
        std::vector<u32> clustersToFree(entry->clusterChain.begin() + clusterCount, entry->clusterChain.end());
        entry->clusterChain.erase(entry->clusterChain.begin() + clusterCount, entry->clusterChain.end());

        // End the chain at its new last cluster before freeing the rest. That
        // cluster still pointed into the freed ones, so the chain read back ran
        // into free clusters, possibly reused by another file by then.
        WriteClusterChain(entry->partition, entry->startingCluster, entry->clusterChain);

        // set all of those clusters to free, also in the partition's free
        // list, which only a rescan of the drive refilled before
        ReleaseClusters(device, entry->partition, clustersToFree);
    }
    // if the file is bigger then we need to allocate clustes
    else if (clusterCount > entry->clusterChain.size())
    {
        // grows the chain to clusterCount clusters (the size is set below); a
        // chain shorter than the old size is a damaged entry, and growing by
        // nothing still fills it up to that size
        AllocateMemory(fileSize > entry->fileSize ? fileSize - entry->fileSize : 0);
    }

    entry->fileSize = static_cast<u32>(fileSize);
    WriteEntryToDisk();

    ///////////////////
    // START WRITING //
    ///////////////////

    // calculate stuff
    u32 bufferSize = (entry->fileSize / 0x10);
    if (bufferSize < 0x10000)
        bufferSize = 0x10000;
    else if (bufferSize > 0x100000)
        bufferSize = 0x100000;

    std::vector<Range> WriteRanges;
    std::vector<u8> buffer(bufferSize);
    u64 clusterAddress;

    // generate the read ranges
    for (u32 i = 0; i < entry->clusterChain.size() - 1; i++)
    {
        // calculate cluster's address
        clusterAddress = FatxIO::ClusterToOffset(entry->partition, entry->clusterChain.at(i));

        Range range = { clusterAddress, 0 };
        do
        {
            range.len += entry->partition->clusterSize;

            i++;
        }
        while ((entry->clusterChain.at(i - 1) + 1) == entry->clusterChain.at(i) &&
                i < (entry->clusterChain.size() - 2) && (range.len + entry->partition->clusterSize) <= bufferSize);
        i--;

        WriteRanges.push_back(range);
    }

    u32 finalClusterSize = entry->fileSize % entry->partition->clusterSize;
    u64 finalClusterOffset = FatxIO::ClusterToOffset(entry->partition,
            entry->clusterChain.at(entry->clusterChain.size() - 1));
    Range lastRange = { finalClusterOffset , (finalClusterSize == 0) ? entry->partition->clusterSize : finalClusterSize };
    WriteRanges.push_back(lastRange);

    // At most one range per cluster, and cluster numbers are u32.
    const u32 rangeCount = static_cast<u32>(WriteRanges.size());
    const u32 modulus = std::clamp<u32>(rangeCount / 100, 1, 3);

    // read all the data in
    for (u32 i = 0; i < rangeCount; i++)
    {
        // seek to the beginning of the range
        device->SetPosition(WriteRanges.at(i).start);

        // A range is at most bufferSize long: clusters are at most 0x10000
        // bytes and bufferSize is at least that.
        const u32 rangeLength = static_cast<u32>(WriteRanges.at(i).len);
        inFile.ReadBytes(buffer.data(), rangeLength);
        device->WriteBytes(buffer.data(), rangeLength);

        // update progress if needed
        if (progress && i % modulus == 0)
            progress(arg, i, rangeCount);
    }

    // clean up
    inFile.Close();

    // make sure it hits the end
    if (progress)
        progress(arg, rangeCount, rangeCount);
}

void FatxIO::WriteClusterChain(Partition *part, u32 startingCluster,
        std::vector<u32> clusterChain)
{
    if (startingCluster == 0 || clusterChain.size() == 0)
        return;
    else if (startingCluster > part->clusterCount)
        throw XboxInternals::Error("FATX: Cluster is greater than cluster count.\n");

    bool clusterSizeIs16 = part->clusterEntrySize == FAT16;

    clusterChain.push_back(FAT_CLUSTER_LAST);

    // we'll work with the clusters in 0x10000 chunks to minimize the amount of reads
    u8 buffer[0x10000];

    for (u32 i = 1; i < clusterChain.size(); i++)
    {
        // seek to the lowest cluster in the chainmap, but round to get a fast read
        u64 clusterEntryAddr = (part->address + 0x1000 + clusterChain.at(i - 1) *
                part->clusterEntrySize);
        device->SetPosition(DownToNearestSector(clusterEntryAddr));

        // read in a chunk of the chainmap
        device->ReadBytes(buffer, 0x10000);

        // open a MemoryIO on the memory for easier access
        MemoryIO bufferIO(buffer, 0x10000);

        // calculate the offset of the cluster in the buffer
        u64 clusterEntryOffset = clusterEntryAddr - DownToNearestSector(clusterEntryAddr);

        // loop while still in the bounds of the buffer
        while (clusterEntryOffset < 0x10000)
        {
            // seek to the address of the cluster in the buffer
            bufferIO.SetPosition(clusterEntryOffset);

            // set the cluster chain map entry to the value requested
            if (clusterSizeIs16)
                bufferIO.Write(static_cast<u16>(clusterChain.at(i)));
            else
                bufferIO.Write(static_cast<u32>(clusterChain.at(i)));

            if (i + 1 == clusterChain.size())
            {
                ++i;
                break;
            }

            // calculate the value of the next cluster entry
            clusterEntryOffset = (part->address + 0x1000 + clusterChain.at(i++) * part->clusterEntrySize) -
                    DownToNearestSector(clusterEntryAddr);
        }
        --i;

        // once we're done then Write the block of memory back
        device->SetPosition(DownToNearestSector(clusterEntryAddr));
        device->WriteBytes(buffer, 0x10000);
    }

    // flush the device just to be safe
    device->Flush();

    /*for (int i = 0; i < clusterChain.size(); i++)
    {
        device->SetPosition(part->address + 0x1000 + (previousCluster * part->clusterEntrySize));

        if (clusterSizeIs16)
            device->Write((u16)clusterChain.at(i));
        else
            device->Write((u32)clusterChain.at(i));

        previousCluster = clusterChain.at(i);
    }*/
}

void FatxIO::GetConsecutive(std::vector<u32> &list, std::vector<Range> &outRanges,
        bool includeNonConsec)
{
    for (size_t i = 0; i < list.size(); i++)
    {
        u64 start = i++;
        u64 streak = 1;

        while (i < list.size() && list[i] - list[start] == i - start)
        {
            streak++;
            i++;
        }
        i--;

        if (includeNonConsec || streak > 1)
        {
            Range range = { start, streak };
            outRanges.push_back(range);
        }
    }
}

void FatxIO::SaveFile(std::string savePath, void(*progress)(void*, u32, u32), void *arg)
{
    // A zero-length file has no cluster chain. Handle it before the chain is
    // indexed below, which would otherwise read clusterChain.at(size() - 1) out
    // of bounds.
    if (entry->fileSize == 0)
    {
        FileIO outFile(savePath, true);
        outFile.Close();

        if (progress)
            progress(arg, 1, 1);
        return;
    }

    // get the current position
    u64 clusterAddress;
    u64 originalPos = device->GetPosition();

    // seek to the beggining of the file
    SetPosition(0);

    // calculate stuff
    u32 bufferSize = (entry->fileSize / 0x10);
    if (bufferSize < 0x10000)
        bufferSize = 0x10000;
    else if (bufferSize > 0x100000)
        bufferSize = 0x100000;

    std::vector<Range> readRanges;
    std::vector<u8> buffer(bufferSize);

    // generate the read ranges
    for (u32 i = 0; i < entry->clusterChain.size() - 1; i++)
    {
        // calculate cluster's address
        clusterAddress = ClusterToOffset(entry->partition, entry->clusterChain.at(i));

        Range range = { clusterAddress, 0 };
        do
        {
            range.len += entry->partition->clusterSize;

            i++;
        }
        while ((entry->clusterChain.at(i - 1) + 1) == entry->clusterChain.at(i) &&
                i < (entry->clusterChain.size() - 2) && (range.len + entry->partition->clusterSize) <= bufferSize);
        i--;

        readRanges.push_back(range);
    }

    u32 finalClusterSize = entry->fileSize % entry->partition->clusterSize;
    u64 finalClusterOffset = ClusterToOffset(entry->partition,
            entry->clusterChain.at(entry->clusterChain.size() - 1));
    Range lastRange = { finalClusterOffset , (finalClusterSize == 0) ? entry->partition->clusterSize : finalClusterSize};
    readRanges.push_back(lastRange);

    // At most one range per cluster, and cluster numbers are u32.
    const u32 rangeCount = static_cast<u32>(readRanges.size());
    const u32 modulus = std::clamp<u32>(rangeCount / 100, 1, 3);

    // open the new file
    FileIO outFile(savePath, true);

    // read all the data in
    for (u32 i = 0; i < rangeCount; i++)
    {
        // seek to the beginning of the range
        device->SetPosition(readRanges.at(i).start);

        // A range is at most bufferSize long: clusters are at most 0x10000
        // bytes and bufferSize is at least that.
        const u32 rangeLength = static_cast<u32>(readRanges.at(i).len);
        device->ReadBytes(buffer.data(), rangeLength);
        outFile.WriteBytes(buffer.data(), rangeLength);

        // update progress if needed
        if (progress && i % modulus == 0)
            progress(arg, i + 1, rangeCount);
    }

    // make sure it hits the end
    if (progress)
        progress(arg, rangeCount, rangeCount);

    outFile.Flush();
    outFile.Close();

    device->SetPosition(originalPos);
}

u64 FatxIO::ClusterToOffset(Partition *part, u32 cluster)
{
    // data clusters are numbered from 1
    return part->clusterStartingAddress + u64{part->clusterSize} * (cluster - 1);
}

bool compareRanges(Range a, Range b)
{
    return a.len > b.len;
}

} // namespace XboxInternals
