#pragma once

// A small STFS package for the package viewer tests, built with the real
// StfsPackage API in a temporary directory of its own.

#include <XboxInternals/Stfs/StfsPackage.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace VelocityTest
{

struct PackageContents
{
    XboxInternals::Magic magic = XboxInternals::Magic::CON;
    XboxInternals::ContentType contentType = XboxInternals::ContentType::SavedGame;
    u32 titleId = 0x4D5307E6;
    std::wstring displayName = L"A Save";
    std::vector<u8> thumbnail;
    // Created in this order, so parents come first.
    std::vector<std::string> folders;
    std::vector<std::pair<std::string, std::vector<u8>>> files;
};

class TestPackage
{
public:
    explicit TestPackage(const PackageContents &contents = {});
    ~TestPackage();

    TestPackage(const TestPackage &) = delete;
    TestPackage &operator=(const TestPackage &) = delete;

    XboxInternals::StfsPackage &package();
    // Closes the package; package() opens the file again, so a test can check
    // what was written rather than what is cached.
    void reopen();

    const std::filesystem::path &directory() const { return root; }
    const std::filesystem::path &path() const { return packagePath; }

private:
    std::filesystem::path root;
    std::filesystem::path packagePath;
    std::unique_ptr<XboxInternals::StfsPackage> open;
};

std::vector<u8> Bytes(const std::string &text);

} // namespace VelocityTest
