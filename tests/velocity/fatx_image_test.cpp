// Checks that the FATX test image is a drive XboxInternals accepts, so the
// device viewer tests can rely on it.

#include "fatx_image.h"

#include <gtest/gtest.h>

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
