#pragma once

#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/IO/MemoryIO.h>
#include "../Fatx/FatxConstants.h"
#include "../Cryptography/XeCrypt.h"

#include <iostream>
#include <vector>
#include <algorithm>

namespace XboxInternals
{

struct Range
{
    u64 start;
    u64 len;
};

class XBOXINTERNALS_EXPORT FatxIO : public BaseIO
{
public:
    FatxFileEntry *entry;

    FatxIO(BaseIO *device, FatxFileEntry *entry);
    ~FatxIO() override;

    // get the current file entry
    FatxFileEntry *GetFatxFileEntry();

    // set the position
    void SetPosition(u64 position, std::ios_base::seekdir dir = std::ios_base::beg) override;

    // get the current position
    u64 GetPosition() override;

    // returns the length
    u64 Length() override;

    // get the drive's current position
    u64 GetDrivePosition();

    // read bytes at the current position
    void ReadBytes(u8 *outBuffer, u32 len) override;

    // Write bytes at the current position
    void WriteBytes(u8 *buffer, u32 len) override;

    // save the file to disk
    void SaveFile(std::string savePath, void(*progress)(void*, u32, u32) = nullptr, void *arg = nullptr);

    // does nothing, required implementation
    void Flush() override;

    // does nothing, required implementation
    void Close() override;

    // Grows a file by byteAmount bytes, or makes room for byteAmount more
    // bytes of directory records, and extends the cluster chain to match.
    // Returns how many clusters were added. Throws XboxInternals::Error when a
    // file would reach 4 GiB or the partition has too few free clusters.
    u32 AllocateMemory(u64 byteAmount);

    // Write the entry to disk
    void WriteEntryToDisk(std::vector<u32> *clusterChain = nullptr);

    // Rewrites the chain of an entry with chainDamaged from its (trimmed)
    // cluster list, so it ends after the last cluster the size needs. Use
    // FatxDrive::RepairClusterChain.
    void RepairClusterChain();

    // replace the file with one from a local disk
    void ReplaceFile(std::string sourcePath, void(*progress)(void*, u32, u32) = nullptr,
            void *arg = nullptr);

    // convert a cluster to an offset
    static u64 ClusterToOffset(Partition *part, u32 cluster);

    // sets all the clusters equal to value
    static void SetAllClusters(BaseIO *device, Partition *part, std::vector<u32> &clusters,
            u32 value);

    // Marks the clusters free in the chain map and puts them back into the
    // partition's sorted free list. Throws XboxInternals::Error, before
    // anything is written, when one of them is free already.
    static void ReleaseClusters(BaseIO *device, Partition *part, std::vector<u32> clusters);

    // get the ranges of consecutive numbers in list where it's sorted
    static void GetConsecutive(std::vector<u32> &list, std::vector<Range> &outRanges,
            bool includeNonConsec = false);

    // erase index ranges from a list, highest start first so indices stay valid
    static void EraseIndexRanges(std::vector<u32> &list, std::vector<Range> ranges);

private:
    // find count amount of free custers
    std::vector<u32> getFreeClusters(Partition *part, u32 count);

    // Writes the cluster chain (and links them correctly) starting from startingCluster
    void WriteClusterChain(Partition *part, u32 startingCluster, std::vector<u32> clusterChain);

    BaseIO *device;
    u64 pos;
    u32 maxReadConsecutive;
};

bool compareRanges(Range a, Range b);

} // namespace XboxInternals
