#pragma once

// A small Xbox 360 hard drive image for the device viewer tests: the header of
// a drive formatted by a newer dashboard (which carries its own partition
// table) and one empty, FATX-formatted "Content" partition. Filled and read
// through the real FatxDrive API.

#include <XboxInternals/Fatx/FatxDrive.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace VelocityTest
{

class FatxImage
{
public:
    // `contentSize`: bytes in the Content partition (a multiple of 16 KiB).
    explicit FatxImage(u64 contentSize = 4 * 1024 * 1024);
    ~FatxImage();

    FatxImage(const FatxImage &) = delete;
    FatxImage &operator=(const FatxImage &) = delete;

    // The drive on the image, opened on first use.
    XboxInternals::FatxDrive &drive();
    // Closes the drive; drive() opens the image again, so a test can check
    // what was written rather than what is cached.
    void reopen();

    const std::filesystem::path &path() const { return imagePath; }
    const std::filesystem::path &directory() const { return root; }

    // Helpers that work on drive().
    XboxInternals::Partition &content();
    XboxInternals::FatxFileEntry &contentRoot() { return content().root; }
    XboxInternals::FatxFileEntry *folder(XboxInternals::FatxFileEntry &parent, const std::string &name);
    void addFile(XboxInternals::FatxFileEntry &parent, const std::string &name, const std::vector<u8> &data);
    std::vector<u8> read(const std::string &path);

private:
    std::filesystem::path root;
    std::filesystem::path imagePath;
    std::unique_ptr<XboxInternals::FatxDrive> open;
    int scratch = 0;
};

} // namespace VelocityTest
