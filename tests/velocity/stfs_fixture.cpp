#include "stfs_fixture.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>

#include <random>
#include <stdexcept>

using namespace XboxInternals;

namespace fs = std::filesystem;

namespace VelocityTest
{

namespace
{
    fs::path UniqueDirectory()
    {
        std::random_device random;
        for (int attempt = 0; attempt < 16; attempt++)
        {
            const fs::path candidate = fs::temp_directory_path() /
                    ("velocity_tests_" + std::to_string(random()) + std::to_string(random()));
            if (fs::create_directory(candidate))
                return candidate;
        }
        throw std::runtime_error("could not create a temporary directory");
    }
}

std::vector<u8> Bytes(const std::string &text)
{
    return std::vector<u8>(text.begin(), text.end());
}

TestPackage::TestPackage(const PackageContents &contents) :
    root(UniqueDirectory()), packagePath(root / "package.bin")
{
    try
    {
        StfsPackage created(Utils::PathToUtf8(packagePath), StfsPackageFlags::Create);
        XContentHeader &header = *created.metaData;
        header.magic = contents.magic;
        header.contentType = contents.contentType;
        header.titleID = contents.titleId;
        header.displayName = contents.displayName;
        header.thumbnailImage = contents.thumbnail;
        header.thumbnailImageSize = static_cast<u32>(contents.thumbnail.size());
        header.WriteMetaData();

        for (const std::string &folder : contents.folders)
            created.CreateFolder(folder);
        for (const auto &file : contents.files)
        {
            std::vector<u8> data = file.second;
            created.InjectData(data.data(), static_cast<u32>(data.size()), file.first);
        }
        created.Close();
    }
    catch (const XboxInternals::Error &error)
    {
        // XboxInternals throws strings, which GoogleTest cannot print
        throw std::runtime_error("building the test package failed: " + std::string(error.what()));
    }
}

TestPackage::~TestPackage()
{
    open.reset();
    std::error_code ignored;
    fs::remove_all(root, ignored);
}

StfsPackage &TestPackage::package()
{
    if (!open)
    {
        try
        {
            open = std::make_unique<StfsPackage>(Utils::PathToUtf8(packagePath));
        }
        catch (const XboxInternals::Error &error)
        {
            throw std::runtime_error("opening the test package failed: " + std::string(error.what()));
        }
    }
    return *open;
}

void TestPackage::reopen()
{
    if (open)
        open->Close();
    open.reset();
}

} // namespace VelocityTest
