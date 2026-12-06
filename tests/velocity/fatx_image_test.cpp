// Checks that the FATX test image is a drive XboxInternals accepts, so the
// device viewer tests can rely on it.

#include "fatx_image.h"

#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace VelocityTest;

TEST(FatxImage, OpensWithOneContentPartition)
{
    FatxImage image;
    const std::vector<Partition *> partitions = image.drive().GetPartitions();
    ASSERT_EQ(partitions.size(), 1u);
    EXPECT_EQ(partitions[0]->name, "Content");
    EXPECT_GT(partitions[0]->freeClusters.size(), 0u);
}

TEST(FatxImage, KeepsFoldersAndFiles)
{
    FatxImage image;
    FatxFileEntry *content = image.folder(image.contentRoot(), "Content");
    ASSERT_NE(content, nullptr);
    image.addFile(*content, "data.bin", {1, 2, 3, 4, 5});

    image.reopen();
    EXPECT_EQ(image.read("Drive:\\Content\\Content\\data.bin"), std::vector<u8>({1, 2, 3, 4, 5}));

    FatxFileEntry &root = image.contentRoot();
    image.drive().GetChildFileEntries(&root);
    ASSERT_EQ(root.cachedFiles.size(), 1u);
    EXPECT_EQ(root.cachedFiles[0].name, "Content");
}

namespace
{
    // The names of the live entries in a folder, as the drive has them now.
    std::vector<std::string> LiveNames(FatxImage &image, FatxFileEntry &folder)
    {
        image.drive().GetChildFileEntries(&folder);
        std::vector<std::string> names;
        for (size_t i = 0; i < folder.cachedFiles.size(); i++)
            if (folder.cachedFiles[i].nameLen != FATX_ENTRY_DELETED)
                names.push_back(folder.cachedFiles[i].name);
        return names;
    }

    FatxFileEntry *Child(FatxFileEntry &folder, const std::string &name)
    {
        for (size_t i = 0; i < folder.cachedFiles.size(); i++)
            if (folder.cachedFiles[i].nameLen != FATX_ENTRY_DELETED && folder.cachedFiles[i].name == name)
                return &folder.cachedFiles[i];
        return nullptr;
    }
}

// An empty file has no clusters; removing one sorted an empty cluster list and
// read past it.
TEST(FatxImage, RemovesAnEmptyFile)
{
    FatxImage image;
    image.drive().CreateFileX(&image.contentRoot(), "empty");
    ASSERT_EQ(LiveNames(image, image.contentRoot()), std::vector<std::string>({"empty"}));

    image.drive().RemoveFile(Child(image.contentRoot(), "empty"));
    image.reopen();
    EXPECT_TRUE(LiveNames(image, image.contentRoot()).empty());
}

// Creating a file over a deleted one of the same name reuses its slot. The
// slot was also counted again, so the next new entry went one slot too far,
// behind the end marker, and was gone after reopening.
TEST(FatxImage, ReusedSlotKeepsLaterEntries)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    image.drive().CreateFileX(&root, "b");
    image.drive().GetChildFileEntries(&root);
    image.drive().RemoveFile(Child(root, "b"));
    image.drive().CreateFileX(&root, "b");
    ASSERT_NE(image.drive().CreateFolder(&root, "f1"), nullptr);

    image.reopen();
    std::vector<std::string> names = LiveNames(image, image.contentRoot());
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names, std::vector<std::string>({"b", "f1"}));
}

// A cluster holds 256 directory entries. Past that the directory needs a
// second one, which the write fuzzer reaches by filling a folder.
TEST(FatxImage, DirectoryGrowsPastItsFirstCluster)
{
    FatxImage image;
    constexpr size_t kFiles = 300;
    for (size_t i = 0; i < kFiles; i++)
        image.drive().CreateFileX(&image.contentRoot(), "n" + std::to_string(i));

    image.reopen();
    std::vector<std::string> names = LiveNames(image, image.contentRoot());
    ASSERT_EQ(names.size(), kFiles);
    std::sort(names.begin(), names.end());
    for (size_t i = 1; i < names.size(); i++)
        EXPECT_NE(names[i], names[i - 1]);

    // and the directory still takes new entries and removals
    image.drive().RemoveFile(Child(image.contentRoot(), "n17"));
    image.drive().CreateFileX(&image.contentRoot(), "late");
    image.reopen();
    names = LiveNames(image, image.contentRoot());
    EXPECT_EQ(names.size(), kFiles);
    EXPECT_NE(std::find(names.begin(), names.end(), "late"), names.end());
    EXPECT_EQ(std::find(names.begin(), names.end(), "n17"), names.end());
}

namespace
{
    constexpr const char *kDamagedPath = "Drive:\\Content\\a";
    constexpr const char *kOtherPath = "Drive:\\Content\\b";

    // The file as the drive has it now, with its cluster chain read.
    FatxFileEntry *Opened(FatxImage &image, const std::string &path)
    {
        FatxFileEntry *entry = image.drive().GetFileEntry(path);
        image.drive().ReadClusterChain(entry);
        return entry;
    }

    // Points `cluster` at `target` in the chain map, behind the drive's back (the drive is closed
    // meanwhile). This is what older versions left behind when a file was replaced with a smaller
    // one: the last cluster of the file still linked to a cluster they had freed.
    void LinkCluster(FatxImage &image, u32 cluster, u32 target)
    {
        const u64 entrySize = image.content().clusterEntrySize;
        const u64 offset = image.content().address + 0x1000 + u64{cluster} * entrySize;
        image.reopen();

        std::fstream file(image.path(), std::ios::binary | std::ios::in | std::ios::out);
        ASSERT_TRUE(file.is_open());
        file.seekp(static_cast<std::streamoff>(offset));
        for (u64 i = entrySize; i > 0; i--)     // big endian
            file.put(static_cast<char>(target >> (8 * (i - 1))));
    }

    // "a" holds cluster size + 1 bytes (two clusters) and its last cluster links on to a free one.
    std::vector<u8> DamagedFile(FatxImage &image)
    {
        const std::vector<u8> data(image.content().clusterSize + 1, 0x33);
        image.addFile(image.contentRoot(), "a", data);
        const u32 last = Opened(image, kDamagedPath)->clusterChain.back();
        const u32 stale = image.content().freeClusters.front();
        LinkCluster(image, last, stale);
        return data;
    }
}

// The chain runs on past the size: the file reads as before, but is marked.
TEST(FatxImage, ADamagedChainStillReads)
{
    FatxImage image;
    const std::vector<u8> data = DamagedFile(image);

    FatxFileEntry *entry = Opened(image, kDamagedPath);
    EXPECT_TRUE(entry->chainDamaged);
    EXPECT_EQ(entry->clusterChain.size(), 2u);
    EXPECT_EQ(image.read(kDamagedPath), data);
}

// Rewriting the chain waits for the repair; nothing is written before that.
TEST(FatxImage, ADamagedChainIsNotWrittenWithoutARepair)
{
    FatxImage image;
    const std::vector<u8> data = DamagedFile(image);
    const u32 clusterSize = image.content().clusterSize;

    FatxFileEntry *entry = Opened(image, kDamagedPath);
    const std::filesystem::path source = image.directory() / "bigger.bin";
    {
        const std::vector<u8> bigger(clusterSize * 3, 0x44);
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(bigger.data()), static_cast<std::streamsize>(bigger.size()));
    }
    EXPECT_THROW(image.drive().GetFatxIO(entry).ReplaceFile(Utils::PathToUtf8(source)), FatxDamagedChainError);

    // growing past the last cluster links new clusters behind the chain
    std::vector<u8> more(clusterSize * 2, 0x55);
    {
        FatxIO io = image.drive().GetFatxIO(entry);
        io.SetPosition(data.size());
        EXPECT_THROW(io.WriteBytes(more.data(), static_cast<u32>(more.size())), FatxDamagedChainError);
    }

    // inside the last cluster the chain is not touched
    {
        FatxIO io = image.drive().GetFatxIO(entry);
        io.SetPosition(data.size());
        EXPECT_NO_THROW(io.WriteBytes(more.data(), 16));
    }

    EXPECT_EQ(image.read(kDamagedPath).size(), data.size() + 16);
}

// The repair ends the chain at the file's size, and the file takes writes again.
TEST(FatxImage, RepairingADamagedChain)
{
    FatxImage image;
    const std::vector<u8> data = DamagedFile(image);

    EXPECT_TRUE(image.drive().RepairClusterChain(Opened(image, kDamagedPath)));
    image.reopen();

    FatxFileEntry *entry = Opened(image, kDamagedPath);
    EXPECT_FALSE(entry->chainDamaged);
    EXPECT_EQ(entry->clusterChain.size(), 2u);
    EXPECT_EQ(image.read(kDamagedPath), data);
    EXPECT_FALSE(image.drive().RepairClusterChain(entry));

    const std::filesystem::path source = image.directory() / "bigger.bin";
    const std::vector<u8> bigger(image.content().clusterSize * 3, 0x44);
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(bigger.data()), static_cast<std::streamsize>(bigger.size()));
    }
    image.drive().GetFatxIO(entry).ReplaceFile(Utils::PathToUtf8(source));
    image.reopen();
    EXPECT_EQ(image.read(kDamagedPath), bigger);
}

// The cluster past the file's size can belong to another file: removing the first file
// frees its own clusters only.
TEST(FatxImage, RemovingADamagedFileLeavesAnotherFilesClusters)
{
    FatxImage image;
    const u32 clusterSize = image.content().clusterSize;
    const std::vector<u8> a(clusterSize + 1, 0x11);
    const std::vector<u8> b(clusterSize + 1, 0x22);
    image.addFile(image.contentRoot(), "a", a);
    image.addFile(image.contentRoot(), "b", b);

    const u32 lastOfA = Opened(image, kDamagedPath)->clusterChain.back();
    const std::vector<u32> chainOfB = Opened(image, kOtherPath)->clusterChain;
    LinkCluster(image, lastOfA, chainOfB.front());

    FatxFileEntry *entry = Opened(image, kDamagedPath);
    ASSERT_TRUE(entry->chainDamaged);
    image.drive().RemoveFile(entry);

    image.reopen();
    EXPECT_EQ(image.read(kOtherPath), b);
    EXPECT_FALSE(Opened(image, kOtherPath)->chainDamaged);
    const std::vector<u32> &free = image.content().freeClusters;
    for (const u32 cluster : chainOfB)
        EXPECT_FALSE(std::binary_search(free.begin(), free.end(), cluster)) << "cluster " << cluster;
}

// Replacing a file with a smaller one freed the clusters at its end, but the
// chain still ran into them, so removing the file afterwards failed.
TEST(FatxImage, ShrinkingReplaceEndsTheChain)
{
    FatxImage image;
    const u32 clusterSize = image.content().clusterSize;
    const size_t freeBefore = image.content().freeClusters.size();
    image.addFile(image.contentRoot(), "a", std::vector<u8>(clusterSize * 2 + 0x20, 0x11));

    const std::vector<u8> smaller(clusterSize + 1, 0x22);
    const std::filesystem::path source = image.directory() / "smaller.bin";
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(smaller.data()), static_cast<std::streamsize>(smaller.size()));
    }
    {
        FatxIO io = image.drive().GetFatxIO(image.drive().GetFileEntry("Drive:\\Content\\a"));
        io.ReplaceFile(Utils::PathToUtf8(source));
    }

    image.reopen();
    EXPECT_EQ(image.read("Drive:\\Content\\a"), smaller);
    image.drive().RemoveFile(image.drive().GetFileEntry("Drive:\\Content\\a"));

    image.reopen();
    EXPECT_EQ(image.content().freeClusters.size(), freeBefore);
}
