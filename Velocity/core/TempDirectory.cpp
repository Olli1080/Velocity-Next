#include "TempDirectory.h"

#include <cstdio>
#include <random>
#include <system_error>

namespace fs = std::filesystem;

TempDirectory::TempDirectory(const fs::path &root, const std::string &prefix)
{
    std::error_code error;
    const fs::path base = root.empty() ? fs::temp_directory_path(error) : root;

    std::random_device random;
    for (int attempt = 0; attempt < 16 && !base.empty(); ++attempt)
    {
        char suffix[24];
        std::snprintf(suffix, sizeof(suffix), "-%08X%08X", random(), random());
        const fs::path path = base / (prefix + suffix);
        if (fs::create_directory(path, error))
        {
            directory = path;
            return;
        }
    }
    throw std::string("Couldn't create a temporary directory in \"" + Utf8Path(base) + "\".");
}

TempDirectory::~TempDirectory()
{
    std::error_code error;
    fs::remove_all(directory, error);
}

std::string TempDirectory::newFile()
{
    return Utf8Path(directory / std::to_string(nextName++));
}

std::string Utf8Path(const fs::path &path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

fs::path PathFromUtf8(const std::string &path)
{
    return fs::path(std::u8string(path.begin(), path.end()));
}
