#include "TempDirectory.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>

#include <format>
#include <random>
#include <system_error>

using namespace XboxInternals;

namespace fs = std::filesystem;

TempDirectory::TempDirectory(const fs::path &root, const std::string &prefix)
{
    std::error_code error;
    const fs::path base = root.empty() ? fs::temp_directory_path(error) : root;

    std::random_device random;
    for (int attempt = 0; attempt < 16 && !base.empty(); ++attempt)
    {
        const fs::path path = base / std::format("{}-{:08X}{:08X}", prefix, random(), random());
        if (fs::create_directory(path, error))
        {
            directory = path;
            return;
        }
    }
    throw XboxInternals::Error("Couldn't create a temporary directory in \"" + Utils::PathToUtf8(base) + "\".");
}

TempDirectory::~TempDirectory()
{
    std::error_code error;
    fs::remove_all(directory, error);
}

std::string TempDirectory::newFile()
{
    return Utils::PathToUtf8(directory / std::to_string(nextName++));
}
