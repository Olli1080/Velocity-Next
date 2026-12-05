#include "fatx_image.h"
#include "gpd_fixture.h"

#include "device/ContentLabels.h"
#include "device/DriveContent.h"
#include "device/FatxPaths.h"
#include "device/FolderHistory.h"

#include <XboxInternals/Stfs/StfsPackage.h>

#include <gtest/gtest.h>

#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using namespace DeviceBrowsing;
using namespace VelocityTest;

namespace
{
    const std::vector<std::string> kPartitions = {"Content", "Xbox 360 Dashboard"};

    struct PackageSpec
    {
        u32 titleId = 0x4D5307E6;
        std::wstring titleName = L"A Game";
        std::wstring displayName = L"Some Content";
        std::vector<u8> thumbnail;
        bool titleUpdate = false;
        u16 build = 0;
    };

    std::vector<u8> BuildPackage(const fs::path &directory, const PackageSpec &spec)
    {
        const fs::path path = directory / "package.bin";
        fs::remove(path);
        {
            // the installer fields only fit in the larger header
            StfsPackage package(path.string(), StfsPackageCreate | (spec.titleUpdate ? StfsPackageFemale : 0));
            XContentHeader &header = *package.metaData;
            header.contentType = spec.titleUpdate ? Installer : SavedGame;
            header.titleID = spec.titleId;
            header.titleName = spec.titleName;
            header.displayName = spec.displayName;
            header.thumbnailImage = spec.thumbnail;
            header.thumbnailImageSize = static_cast<u32>(spec.thumbnail.size());
            if (spec.titleUpdate)
            {
                header.installerType = TitleUpdate;
                header.installerVersion = {};
                header.installerVersion.build = spec.build;
            }
            header.WriteMetaData();
        }
        std::ifstream in(path, std::ios::binary);
        return std::vector<u8>(std::istreambuf_iterator<char>(in), {});
    }

    FatxFileEntry *Path(FatxImage &image, const std::vector<std::string> &folders)
    {
        FatxFileEntry *parent = &image.contentRoot();
        for (const std::string &name : folders)
        {
            FatxFileEntry *existing = nullptr;
            image.drive().GetChildFileEntries(parent);
            for (size_t i = 0; i < parent->cachedFiles.size(); i++)
                if (parent->cachedFiles.at(i).name == name)
                    existing = &parent->cachedFiles.at(i);
            parent = existing != nullptr ? existing : image.folder(*parent, name);
        }
        return parent;
    }

    FatxFileEntry *Child(FatxImage &image, FatxFileEntry &parent, const std::string &name)
    {
        for (FatxFileEntry *entry : ListFolder(image.drive(), parent, false))
            if (entry->name == name)
                return entry;
        return nullptr;
    }
}

// --- typed paths -----------------------------------------------------------

TEST(FatxPaths, DriveRootInAnySpelling)
{
    for (const char *text : {"Drive:", "Drive:\\", "drive:/", "  DRIVE:\\\\ "})
    {
        SCOPED_TRACE(text);
        EXPECT_EQ(ParseTypedPath(text, kPartitions).kind, TypedPath::DriveRoot);
    }
}

TEST(FatxPaths, SpellsThePartitionLikeTheDrive)
{
    TypedPath path = ParseTypedPath(" drive:/content/Content/E0000123/ ", kPartitions);
    EXPECT_EQ(path.kind, TypedPath::Location);
    EXPECT_EQ(path.path, "Drive:\\Content\\Content\\E0000123");

    path = ParseTypedPath("Drive:\\xbox 360 dashboard", kPartitions);
    EXPECT_EQ(path.kind, TypedPath::Location);
    EXPECT_EQ(path.path, "Drive:\\Xbox 360 Dashboard");

    path = ParseTypedPath("Drive:\\Content\\\\Folder", kPartitions);
    EXPECT_EQ(path.path, "Drive:\\Content\\Folder");
}

TEST(FatxPaths, RejectsOtherPaths)
{
    EXPECT_EQ(ParseTypedPath("C:\\Users", kPartitions).kind, TypedPath::NotFatx);
    EXPECT_EQ(ParseTypedPath("", kPartitions).kind, TypedPath::NotFatx);
    EXPECT_EQ(ParseTypedPath("Drive", kPartitions).kind, TypedPath::NotFatx);
    EXPECT_EQ(ParseTypedPath("Drive:\\Cache\\x", kPartitions).kind, TypedPath::UnknownPartition);
}

// --- history ---------------------------------------------------------------

TEST(FolderHistory, GoesBackThroughDrivesAndFolders)
{
    FatxDrive *driveA = reinterpret_cast<FatxDrive *>(0x10);
    FatxDrive *driveB = reinterpret_cast<FatxDrive *>(0x20);
    FatxFileEntry folder1, folder2;

    FolderHistory history;
    EXPECT_TRUE(history.empty());
    history.visit({driveA, nullptr});
    history.visit({driveA, nullptr});      // staying put
    EXPECT_FALSE(history.canGoBack());

    history.visit({driveA, &folder1});
    history.visit({driveB, nullptr});
    history.visit({driveB, &folder2});
    ASSERT_TRUE(history.canGoBack());
    EXPECT_TRUE(history.previous() == (Location{driveB, nullptr}));

    history.back();
    history.back();
    EXPECT_TRUE(history.current() == (Location{driveA, &folder1}));

    // dropping a drive leaves the other drive's places, without repeats
    history.visit({driveB, nullptr});
    history.visit({driveA, &folder1});
    history.forgetDrive(driveB);
    EXPECT_TRUE(history.current() == (Location{driveA, &folder1}));
    history.back();
    EXPECT_TRUE(history.current() == (Location{driveA, nullptr}));
    EXPECT_FALSE(history.canGoBack());
}

// --- drive content ---------------------------------------------------------

TEST(DriveContent, NamesTheDrive)
{
    FatxImage image;
    EXPECT_EQ(ReadDriveName(image.drive()), L"Hard Drive");

    image.drive().SetDriveName(L"Living Room");
    image.reopen();
    EXPECT_EQ(ReadDriveName(image.drive()), L"Living Room");
}

TEST(DriveContent, ListsWhatIsNotDeleted)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    image.folder(root, "Folder");
    image.addFile(root, "keep.bin", {1, 2, 3});
    image.addFile(root, "gone.bin", {4});

    image.drive().RemoveFile(Child(image, root, "gone.bin"));

    std::vector<std::string> names;
    for (FatxFileEntry *entry : ListFolder(image.drive(), root, true))
        names.push_back(entry->name);
    EXPECT_EQ(names, std::vector<std::string>({"Folder", "keep.bin"}));

    const std::vector<FatxFileEntry *> folders = ListSubfolders(image.drive(), root);
    ASSERT_EQ(folders.size(), 1u);
    EXPECT_EQ(FullPath(*folders[0]), "Drive:\\Content\\Folder\\");
}

TEST(DriveContent, CollectsTheFilesBelowASelection)
{
    FatxImage image;
    FatxFileEntry *a = Path(image, {"A"});
    FatxFileEntry *b = Path(image, {"A", "B"});
    image.addFile(*a, "one", {1});
    image.addFile(*b, "two", {2});
    image.addFile(image.contentRoot(), "three", {3});

    std::vector<std::string> paths;
    for (FatxFileEntry *file : CollectFiles(image.drive(), {a, Child(image, image.contentRoot(), "three")}))
        paths.push_back(FullPath(*file));
    EXPECT_EQ(paths, std::vector<std::string>({
        "Drive:\\Content\\A\\B\\two", "Drive:\\Content\\A\\one", "Drive:\\Content\\three"}));
}

TEST(DriveContent, ReportsUsedAndFreeSpace)
{
    FatxImage image;
    const DriveSpace before = ReadDriveSpace(image.drive());
    EXPECT_GT(before.free, 0u);

    image.addFile(image.contentRoot(), "big.bin", std::vector<u8>(100 * 1024, 7));
    const DriveSpace after = ReadDriveSpace(image.drive());
    EXPECT_EQ(after.used + after.free, before.used + before.free);
    EXPECT_GE(before.free - after.free, 100u * 1024u);
}

// --- content labels --------------------------------------------------------

TEST(ContentLabels, LooksForTitlesInTheSharedFolderToo)
{
    const std::vector<std::string> candidates =
            TitleFolderCandidates("Drive:\\Content\\Content\\E00001234567890A\\", "4D5307E6");
    EXPECT_EQ(candidates, std::vector<std::string>({
        "Drive:\\Content\\Content\\E00001234567890A\\4D5307E6\\00007000",
        "Drive:\\Content\\Content\\E00001234567890A\\4D5307E6\\00080000",
        "Drive:\\Content\\Content\\E00001234567890A\\4D5307E6\\000D0000",
        "Drive:\\Content\\Content\\0000000000000000\\4D5307E6\\00007000",
        "Drive:\\Content\\Content\\0000000000000000\\4D5307E6\\00080000",
        "Drive:\\Content\\Content\\0000000000000000\\4D5307E6\\000D0000",
    }));

    // Xbox LIVE Arcade titles look in 000D0000 first
    EXPECT_EQ(TitleFolderCandidates("Drive:\\Content\\Content\\0000000000000000\\", "584109B6").front(),
              "Drive:\\Content\\Content\\0000000000000000\\584109B6\\000D0000");
}

TEST(ContentLabels, NamesTitleFoldersAfterTheirPackages)
{
    FatxImage image;
    PackageSpec other;
    other.titleId = 0x4D530001;     // a package of another title is skipped
    other.titleName = L"Wrong";
    PackageSpec right;
    right.thumbnail = FakePng(20);

    FatxFileEntry *shared = Path(image, {"Content", "0000000000000000", "4D5307E6", "00007000"});
    image.addFile(*shared, "AAAA", BuildPackage(image.directory(), other));
    image.addFile(*shared, "BBBB", BuildPackage(image.directory(), right));
    FatxFileEntry *profileTitle = Path(image, {"Content", "E00001234567890A", "4D5307E6"});
    FatxFileEntry *unknown = Path(image, {"Content", "E00001234567890A", "4D530002"});

    ContentLabels labels;
    const ContentLabel *label = labels.titleFolder(image.drive(), *profileTitle);
    ASSERT_NE(label, nullptr);
    EXPECT_EQ(label->name, L"A Game");
    EXPECT_EQ(label->thumbnail.size(), 20u);
    EXPECT_EQ(labels.cachedTitle("4d5307e6"), label);

    EXPECT_EQ(labels.titleFolder(image.drive(), *unknown), nullptr);
}

TEST(ContentLabels, NamesDataFilesAndTitleUpdates)
{
    FatxImage image;
    PackageSpec update;
    update.displayName = L"Title Update";
    update.titleUpdate = true;
    update.build = 12;
    FatxFileEntry *folder = Path(image, {"Content", "0000000000000000", "4D5307E6", "000B0000"});
    image.addFile(*folder, "TU_12345", BuildPackage(image.directory(), update));
    image.addFile(*folder, "ABCDEF01", {1, 2, 3});      // not a package

    ContentLabels labels;
    const ContentLabel *label = labels.dataFile(image.drive(), *Child(image, *folder, "TU_12345"));
    ASSERT_NE(label, nullptr);
    EXPECT_EQ(label->name, L"Title Update (TU12)");
    EXPECT_EQ(labels.dataFile(image.drive(), *Child(image, *folder, "ABCDEF01")), nullptr);
}

TEST(ContentLabels, NamesGpdsAfterTheirFirstString)
{
    FatxImage image;
    const fs::path gpdPath = image.directory() / "title.gpd";
    WriteTitleGpd(gpdPath, L"Halo 3");
    std::ifstream in(gpdPath, std::ios::binary);
    const std::vector<u8> gpd((std::istreambuf_iterator<char>(in)), {});
    in.close();

    FatxFileEntry *folder = Path(image, {"Content", "E00001234567890A", "FFFE07D1", "00010000"});
    image.addFile(*folder, "4D5307E6.gpd", gpd);
    FatxFileEntry *file = Child(image, *folder, "4D5307E6.gpd");

    ContentLabels labels;
    const ContentLabel *label = labels.gpd(image.drive(), *file);
    ASSERT_NE(label, nullptr);
    EXPECT_EQ(label->name, L"Halo 3");

    // an edited GPD is read again
    labels.forget(*file);
    EXPECT_NE(labels.gpd(image.drive(), *file), nullptr);
}
