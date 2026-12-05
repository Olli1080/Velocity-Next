// Garbage input for every image opener, and safe extraction paths.

#include <XboxInternals/Disc/ISO.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Utils.h>

#include "test_helpers.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace XboxInternals;

using namespace XbiTest;

TEST(Robustness, SafeExtractionPaths)
{
    namespace fs = std::filesystem;

    CHECK(Utils::IsSafeRelativePath("a/b.txt"), "safe path accepts nested relative names");
    CHECK(!Utils::IsSafeRelativePath("../x"), "safe path rejects leading '..'");
    CHECK(!Utils::IsSafeRelativePath("a/../b"), "safe path rejects an inner '..'");
    CHECK(!Utils::IsSafeRelativePath("a/./b"), "safe path rejects an inner '.'");
    CHECK(!Utils::IsSafeRelativePath("/abs"), "safe path rejects absolute paths");
    CHECK(!Utils::IsSafeRelativePath("C:/x"), "safe path rejects drive/ADS separators");
    CHECK(!Utils::IsSafeRelativePath("a:b"), "safe path rejects ADS separators");
    CHECK(!Utils::IsSafeRelativePath(""), "safe path rejects empty names");

    std::string joined;
    CHECK(Utils::SafeJoin("/tmp/out", "a/b.txt", joined),
          "safe join accepts a relative path");
    CHECK(fs::path(joined) == (fs::path("/tmp/out") / "a" / "b.txt"),
          "safe join keeps the root prefix");
    CHECK(!Utils::SafeJoin("/tmp/out", "../x", joined),
          "safe join rejects traversal");
}

TEST(Robustness, GarbageImages)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("garbage.bin");

    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        for (int i = 0; i < 128; ++i)
            file.put(static_cast<char>(0xA5));
    }

    {
        XboxInternals::Iso::IsoImage image;
        CHECK(!image.open(Utils::PathToUtf8(path)), "garbage ISO is rejected");
        CHECK(!image.open(Utils::PathToUtf8(TempPath("missing.iso"))), "missing ISO is rejected");
    }

    {
        // StfsPackage takes a path and parses in its constructor; either it
        // rejects the header or it throws. Both are fine, a crash is not.
        (void)throws([&] {
            StfsPackage package(Utils::PathToUtf8(path));
            (void)package;
        });
    }

    std::error_code ignored;
    fs::remove(path, ignored);
}
