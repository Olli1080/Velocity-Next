#include "fatx_image.h"
#include "gpd_fixture.h"

#include "device/ContentLabels.h"
#include "device/DriveContent.h"
#include "device/FatxPaths.h"
#include "device/FolderHistory.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iterator>

using namespace XboxInternals;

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
            StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create | (spec.titleUpdate ? StfsPackageFlags::Female : StfsPackageFlags{}));
            XContentHeader &header = *package.metaData;
            header.contentType = spec.titleUpdate ? ContentType::Installer : ContentType::SavedGame;
            header.titleID = spec.titleId;
            header.titleName = spec.titleName;
            header.displayName = spec.displayName;
            header.thumbnailImage = spec.thumbnail;
            header.thumbnailImageSize = static_cast<u32>(spec.thumbnail.size());
            if (spec.titleUpdate)
            {
                header.installerType = InstallerType::TitleUpdate;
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
        EXPECT_EQ(ParseTypedPath(text, kPartitions).kind, TypedPath::Kind::DriveRoot);
    }
}

TEST(FatxPaths, SpellsThePartitionLikeTheDrive)
{
    TypedPath path = ParseTypedPath(" drive:/content/Content/E0000123/ ", kPartitions);
    EXPECT_EQ(path.kind, TypedPath::Kind::Location);
    EXPECT_EQ(path.path, "Drive:\\Content\\Content\\E0000123");

    path = ParseTypedPath("Drive:\\xbox 360 dashboard", kPartitions);
    EXPECT_EQ(path.kind, TypedPath::Kind::Location);
    EXPECT_EQ(path.path, "Drive:\\Xbox 360 Dashboard");

    path = ParseTypedPath("Drive:\\Content\\\\Folder", kPartitions);
    EXPECT_EQ(path.path, "Drive:\\Content\\Folder");
}

TEST(FatxPaths, RejectsOtherPaths)
{
    EXPECT_EQ(ParseTypedPath("C:\\Users", kPartitions).kind, TypedPath::Kind::NotFatx);
    EXPECT_EQ(ParseTypedPath("", kPartitions).kind, TypedPath::Kind::NotFatx);
    EXPECT_EQ(ParseTypedPath("Drive", kPartitions).kind, TypedPath::Kind::NotFatx);
    EXPECT_EQ(ParseTypedPath("Drive:\\Cache\\x", kPartitions).kind, TypedPath::Kind::UnknownPartition);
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

// Freeing clusters keeps the partition's free list sorted. The binary search
// injectRange used to do stopped on the last element it looked at and
// inserted before it, even when that element was smaller.
TEST(FatxClusters, FreeListStaysSorted)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    image.addFile(root, "low.bin", {1});

    // fill the rest of the partition, so freeing low.bin leaves one free cluster
    Partition &content = image.content();
    const size_t freeBytes = content.freeClusters.size() * content.clusterSize;
    image.addFile(root, "rest.bin", std::vector<u8>(freeBytes, 0x33));
    ASSERT_TRUE(content.freeClusters.empty());

    image.drive().RemoveFile(Child(image, root, "low.bin"));
    image.drive().RemoveFile(Child(image, root, "rest.bin"));

    EXPECT_TRUE(std::is_sorted(content.freeClusters.begin(), content.freeClusters.end()));
    EXPECT_EQ(std::adjacent_find(content.freeClusters.begin(), content.freeClusters.end()),
              content.freeClusters.end());
}

// An entry stores its name length in one byte. A 258-character name used to
// be narrowed to 2 before the length check, so it passed the check and the
// entry's length byte was overwritten before anything noticed the name.
TEST(FatxClusters, RejectsNamesLongerThanTheEntry)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    image.addFile(root, "short.bin", {1});
    FatxFileEntry *entry = Child(image, root, "short.bin");

    entry->name = std::string(258, 'a');
    FatxIO io = image.drive().GetFatxIO(entry);
    EXPECT_THROW(io.WriteEntryToDisk(), XboxInternals::Error);

    // nothing of the rejected entry reached the disk
    image.reopen();
    EXPECT_EQ(image.read("Drive:\\Content\\short.bin"), std::vector<u8>({1}));
}

// Growing a file allocates the clusters its new size needs. AllocateMemory
// added the unused tail of the last cluster to the request instead of taking
// it off, so growth that fit the tail took one cluster too many, and growth
// past a tail longer than the growth itself took none.
TEST(FatxClusters, GrowingAFileAllocatesWhatTheNewSizeNeeds)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    const u32 clusterSize = image.content().clusterSize;
    std::vector<u8> expected(clusterSize / 4, 0x11);
    image.addFile(root, "grow.bin", expected);
    FatxFileEntry *entry = Child(image, root, "grow.bin");
    FatxIO io = image.drive().GetFatxIO(entry);
    ASSERT_EQ(entry->clusterChain.size(), 1u);

    // fits the rest of the first cluster
    std::vector<u8> tail(clusterSize / 2, 0x22);
    io.SetPosition(entry->fileSize);
    io.WriteBytes(tail.data(), static_cast<u32>(tail.size()));
    expected.insert(expected.end(), tail.begin(), tail.end());
    EXPECT_EQ(entry->clusterChain.size(), 1u);

    // ends half way into the second cluster
    std::vector<u8> next(clusterSize / 2, 0x33);
    io.SetPosition(entry->fileSize);
    io.WriteBytes(next.data(), static_cast<u32>(next.size()));
    expected.insert(expected.end(), next.begin(), next.end());
    EXPECT_EQ(entry->clusterChain.size(), 2u);

    image.reopen();
    EXPECT_EQ(image.read("Drive:\\Content\\grow.bin"), expected);
}

// A file cannot grow past the 32-bit size its entry stores; the size used to
// wrap around instead.
TEST(FatxClusters, RejectsGrowingPast4GiB)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    image.addFile(root, "big.bin", {1});
    FatxFileEntry *entry = Child(image, root, "big.bin");
    FatxIO io = image.drive().GetFatxIO(entry);

    EXPECT_THROW(io.AllocateMemory(0xFFFFFFFFull), XboxInternals::Error);
    EXPECT_EQ(entry->fileSize, 1u);
    EXPECT_EQ(entry->clusterChain.size(), 1u);
}

namespace
{
    fs::path WriteLocalFile(const FatxImage &image, const std::string &name, const std::vector<u8> &data)
    {
        const fs::path path = image.directory() / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
        return path;
    }
}

// Replacing a file with an empty one empties it. ReplaceFile returned early
// for an empty source and left the old content and clusters in place.
TEST(FatxClusters, ReplacingWithAnEmptyFileEmptiesIt)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    Partition &content = image.content();
    const size_t freeBefore = content.freeClusters.size();
    image.addFile(root, "old.bin", std::vector<u8>(content.clusterSize * 2, 0x44));
    ASSERT_EQ(content.freeClusters.size(), freeBefore - 2);

    FatxFileEntry *entry = Child(image, root, "old.bin");
    FatxIO io = image.drive().GetFatxIO(entry);
    io.ReplaceFile(Utils::PathToUtf8(WriteLocalFile(image, "empty.bin", {})), nullptr, nullptr);

    EXPECT_EQ(entry->fileSize, 0u);
    EXPECT_EQ(entry->startingCluster, 0u);
    EXPECT_EQ(content.freeClusters.size(), freeBefore);
    EXPECT_TRUE(std::is_sorted(content.freeClusters.begin(), content.freeClusters.end()));

    image.reopen();
    EXPECT_TRUE(image.read("Drive:\\Content\\old.bin").empty());
}

// The clusters a smaller replacement no longer needs go back into the
// partition's free list. They were only marked free on disk, so the space
// stayed lost until the drive was opened again.
TEST(FatxClusters, ShrinkingAFileReturnsItsClusters)
{
    FatxImage image;
    FatxFileEntry &root = image.contentRoot();
    Partition &content = image.content();
    const size_t freeBefore = content.freeClusters.size();
    image.addFile(root, "big.bin", std::vector<u8>(content.clusterSize * 3, 0x55));

    FatxFileEntry *entry = Child(image, root, "big.bin");
    FatxIO io = image.drive().GetFatxIO(entry);
    io.ReplaceFile(Utils::PathToUtf8(WriteLocalFile(image, "small.bin", {7})), nullptr, nullptr);

    EXPECT_EQ(entry->clusterChain.size(), 1u);
    EXPECT_EQ(content.freeClusters.size(), freeBefore - 1);
    EXPECT_TRUE(std::is_sorted(content.freeClusters.begin(), content.freeClusters.end()));
    EXPECT_EQ(std::adjacent_find(content.freeClusters.begin(), content.freeClusters.end()),
              content.freeClusters.end());

    image.reopen();
    EXPECT_EQ(image.read("Drive:\\Content\\big.bin"), std::vector<u8>({7}));
}
