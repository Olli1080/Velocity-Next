#include <device_validation.h>

#include <gtest/gtest.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <string>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace
{
    void expectPath(bool allowed, const char *path, const char *what)
    {
        std::string reason;
        const bool result = velocity::helper::ValidateDevicePath(path, reason);
        EXPECT_EQ(result, allowed) << what << ": expected " << (allowed ? "allowed" : "rejected")
                                   << ", got " << (result ? "allowed" : "rejected") << " (" << reason << ")";
    }
}

#if defined(_WIN32)
TEST(DevicePolicy, WindowsPaths)
{
    expectPath(false, "C:\\", "drive root");
    expectPath(false, "\\\\.\\C:", "volume letter");
    expectPath(false, "\\\\server\\share", "UNC path");
    expectPath(false, "\\\\.\\PhysicalDrive", "missing drive number");
    expectPath(true, "\\\\.\\PHYSICALDRIVE0", "physical drive syntax");
}
#else
TEST(DevicePolicy, PosixPaths)
{
    expectPath(false, "/etc/passwd", "regular file");
    expectPath(false, "/dev/../etc/passwd", "traversal");
#if defined(__linux__)
    // /dev/loop0 does not exist in every container; do not pass the loop case
    // merely because resolution failed.
    if (::access("/dev/loop0", F_OK) == 0)
        expectPath(false, "/dev/loop0", "loop device");
    else if (::access("/dev/loop-control", F_OK) == 0)
        expectPath(false, "/dev/loop-control", "loop control device");
#endif
    expectPath(false, "/dev/null", "character device");
    expectPath(false, "", "empty path");
}
#endif

#if defined(__linux__)
// The opened descriptor is what the helper actually reads and writes.
TEST(DevicePolicy, RejectsOpenedCharacterDevice)
{
    const int fd = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
    ASSERT_GE(fd, 0) << "could not open /dev/null";

    std::string reason;
    EXPECT_FALSE(velocity::helper::ValidateOpenedDevice(fd, reason)) << "opened character device was allowed";

    ::close(fd);
}

TEST(DevicePolicy, RejectsInvalidDescriptor)
{
    std::string reason;
    EXPECT_FALSE(velocity::helper::ValidateOpenedDevice(-1, reason)) << "invalid descriptor was allowed";
}
#endif

#if !defined(_WIN32)
TEST(DevicePolicy, ContentGate)
{
    // A regular sparse file is enough for the content gate: it only reads
    // the FATX magic and does not require a block device. This is the
    // positive counterpart to the rejection-only path tests.
    FILE *file = std::tmpfile();
    ASSERT_NE(file, nullptr) << "could not create the content-gate file";

    const int fd = fileno(file);
    const off_t offset = 0x130EB0000LL;
    if (ftruncate(fd, offset + 512) != 0 || pwrite(fd, "XTAF", 4, offset) != 4)
    {
        std::fclose(file);
        FAIL() << "could not prepare the content-gate file";
    }

    std::string reason;
    EXPECT_TRUE(velocity::helper::ValidateDeviceContent(fd, reason)) << "XTAF magic was rejected (" << reason << ")";

    const char bad = 'Y';
    EXPECT_EQ(pwrite(fd, &bad, 1, offset), 1);
    EXPECT_FALSE(velocity::helper::ValidateDeviceContent(fd, reason)) << "non-FATX content was accepted";

    std::fclose(file);
}
#endif

TEST(DevicePolicy, BootSectorClassifiers)
{
    std::array<unsigned char, 512> fatx {};
    std::memcpy(fatx.data(), "XTAF", 4);
    EXPECT_TRUE(velocity::helper::IsFatxSuperblock(fatx.data(), fatx.size())) << "XTAF superblock was not recognised";

    std::memcpy(fatx.data(), "FATX", 4);
    EXPECT_FALSE(velocity::helper::IsFatxSuperblock(fatx.data(), fatx.size())) << "reversed FATX magic was accepted";
    EXPECT_FALSE(velocity::helper::IsFatxSuperblock(fatx.data(), 3)) << "short XTAF buffer was accepted";

    std::array<unsigned char, 512> gpt {};
    gpt[510] = 0x55;
    gpt[511] = 0xAA;
    gpt[0x1BE + 4] = 0xEE; // protective MBR

    EXPECT_TRUE(velocity::helper::IsGptProtectiveMbr(gpt.data(), gpt.size()))
        << "GPT protective MBR was not recognised";
    EXPECT_FALSE(velocity::helper::IsFatBootSector(gpt.data(), gpt.size())) << "GPT protective MBR was treated as FAT";

    std::array<unsigned char, 512> fat {};
    fat[510] = 0x55;
    fat[511] = 0xAA;
    std::memcpy(fat.data() + 0x52, "FAT32", 5);

    EXPECT_TRUE(velocity::helper::IsFatBootSector(fat.data(), fat.size())) << "FAT32 boot sector was not recognised";
    EXPECT_FALSE(velocity::helper::IsGptProtectiveMbr(fat.data(), fat.size()))
        << "FAT32 boot sector was treated as GPT";
}
