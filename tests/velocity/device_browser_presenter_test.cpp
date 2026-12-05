#include "fakes.h"
#include "fatx_image.h"

#include "device/DeviceBrowserPresenter.h"

#include <gtest/gtest.h>

using namespace XboxInternals;

using namespace DeviceBrowsing;
using namespace VelocityTest;

namespace
{
    class FakeDeviceView : public IDeviceBrowserView
    {
    public:
        void showDrives(const QList<DriveRow> &shown) override { drives = shown; }
        void showDriveName(FatxDrive *, const QString &name) override { driveName = name; }
        void showDriveHeader(const DriveHeader &shown) override
        {
            header = shown;
            ++headers;
        }
        void showEntries(const QList<EntryRow> &shown) override { rows = shown; }
        void appendEntry(const EntryRow &row) override { rows.append(row); }
        void removeEntry(FatxFileEntry *entry) override
        {
            for (int i = 0; i < rows.size(); i++)
                if (rows[i].entry == entry)
                    rows.removeAt(i--);
        }
        void updateEntry(const EntryRow &row) override
        {
            for (EntryRow &each : rows)
                if (each.entry == row.entry)
                    each = row;
            ++updates;
        }
        void showPath(const QString &shown) override { path = shown; }
        void setBackEnabled(bool enabled) override { backEnabled = enabled; }
        void revealLocation(const Location &location) override { revealed.append(location); }
        void setBusy(bool isBusy, bool lockInput) override
        {
            this->busy = isBusy;
            if (lockInput)
                locked = isBusy;
        }
        QString askFolderName() override { return folderName; }
        QString askEntryName(const QString &current, bool previousWasInvalid) override
        {
            askedNames.append(current + (previousWasInvalid ? " (invalid)" : ""));
            return entryNames.isEmpty() ? QString() : entryNames.takeFirst();
        }

        QStringList names() const
        {
            QStringList result;
            for (const EntryRow &row : rows)
                result.append(row.name);
            return result;
        }

        EntryRow rowNamed(const QString &name) const
        {
            for (const EntryRow &row : rows)
                if (row.name == name)
                    return row;
            ADD_FAILURE() << "no row " << name.toStdString();
            return {};
        }

        QList<DriveRow> drives;
        QString driveName;
        DriveHeader header;
        int headers = 0;
        QList<EntryRow> rows;
        int updates = 0;
        QString path;
        bool backEnabled = false;
        QList<Location> revealed;
        bool busy = false;
        bool locked = false;
        QString folderName;
        QStringList entryNames;
        QStringList askedNames;
    };

    class FakeTitleNames : public ITitleNameSource
    {
    public:
        QString cachedTitleName(const QString &titleId) override { return known.value(titleId); }
        void requestTitleName(const QString &titleId) override { requested.append(titleId); }

        QHash<QString, QString> known;
        QStringList requested;
    };

    struct Fixture
    {
        Fixture()
        {
            FatxFileEntry &root = image.contentRoot();
            FatxFileEntry *content = image.folder(root, "Content");
            FatxFileEntry *profile = image.folder(*content, "E00001234567890A");
            image.folder(*profile, "4D5307E6");
            image.addFile(*content, "notes.txt", {1, 2, 3});
            image.drive().SetDriveName(L"Test Drive");
        }

        FatxFileEntry *entry(const std::string &path) { return image.drive().GetFileEntry(path); }

        void start() { presenter.setDrives({&image.drive()}); }

        FatxImage image;
        FakeDeviceView view;
        FakePrompt prompt;
        FakeTitleNames titleNames;
        int pumps = 0;
        DeviceBrowserPresenter presenter{view, prompt, titleNames, [this] { ++pumps; }};
    };
}

TEST(DeviceBrowserPresenter, ShowsTheDrivesPartitions)
{
    Fixture f;
    f.start();

    ASSERT_EQ(f.view.drives.size(), 1);
    EXPECT_EQ(f.view.drives[0].name, "Test Drive");
    EXPECT_TRUE(f.view.drives[0].harddrive);
    ASSERT_EQ(f.view.drives[0].partitions.size(), 1);
    EXPECT_EQ(f.view.drives[0].partitions[0].name, "Content");

    EXPECT_EQ(f.view.header.name, "Test Drive");
    EXPECT_GT(f.view.header.free, 0u);
    EXPECT_EQ(f.view.names(), QStringList({"Content"}));
    ASSERT_NE(f.view.rows[0].partition, nullptr);
    EXPECT_EQ(f.view.path, "Drive:\\");
    EXPECT_FALSE(f.view.backEnabled);
    EXPECT_EQ(f.presenter.currentFolder(), nullptr);
}

TEST(DeviceBrowserPresenter, OpensFoldersAndGoesBack)
{
    Fixture f;
    f.start();

    ASSERT_TRUE(f.presenter.openFolder(f.view.rows[0].entry, false));
    EXPECT_EQ(f.view.names(), QStringList({"Content", "name.txt"}));
    EXPECT_EQ(f.view.path, "Drive:\\Content\\");
    EXPECT_TRUE(f.view.backEnabled);
    EXPECT_FALSE(f.view.busy);

    ASSERT_TRUE(f.presenter.openFolder(f.view.rowNamed("Content").entry, true));
    EXPECT_EQ(f.view.names(), QStringList({"E00001234567890A", "notes.txt"}));
    EXPECT_EQ(f.view.path, "Drive:\\Content\\Content\\");
    ASSERT_EQ(f.view.revealed.size(), 1);
    EXPECT_EQ(f.view.revealed[0].folder, f.presenter.currentFolder());
    const EntryRow notes = f.view.rowNamed("notes.txt");
    EXPECT_EQ(notes.size, 3u);
    EXPECT_FALSE(notes.directory);

    // files don't open as folders
    EXPECT_FALSE(f.presenter.openFolder(notes.entry, false));

    f.presenter.goBack();
    EXPECT_EQ(f.view.path, "Drive:\\Content\\");
    f.presenter.goBack();
    EXPECT_EQ(f.view.path, "Drive:\\");
    EXPECT_EQ(f.view.names(), QStringList({"Content"}));
    EXPECT_FALSE(f.view.backEnabled);
    EXPECT_TRUE(f.view.revealed.last().isPartitionList());
}

TEST(DeviceBrowserPresenter, OpensTypedPaths)
{
    Fixture f;
    f.start();

    f.presenter.openTypedPath(" drive:/content/content/e00001234567890a ");
    EXPECT_EQ(f.view.path, "Drive:\\Content\\Content\\E00001234567890A\\");
    EXPECT_EQ(f.view.names(), QStringList({"4D5307E6"}));
    EXPECT_TRUE(f.prompt.errors.isEmpty());

    const struct
    {
        const char *typed;
        const char *error;
    } failures[] = {
        { "C:\\Windows", "Error: Velocity needs a FATX path such as Drive:\\Content\\..." },
        { "Drive:\\Cache", "Error: Velocity can't find Drive:\\Cache. Check the spelling and try again." },
        { "Drive:\\Content\\Missing", "Error: Velocity can't find Drive:\\Content\\Missing. Check the spelling and try again." },
        { "Drive:\\Content\\Content\\notes.txt", "Error: Drive:\\Content\\Content\\notes.txt is not a folder." },
    };
    for (const auto &failure : failures)
    {
        SCOPED_TRACE(failure.typed);
        f.prompt.errors.clear();
        f.view.path = "typed";
        f.presenter.openTypedPath(failure.typed);
        EXPECT_EQ(f.prompt.errors, QStringList({failure.error}));
        // the path box shows where we still are
        EXPECT_EQ(f.view.path, "Drive:\\Content\\Content\\E00001234567890A\\");
    }

    f.presenter.openTypedPath("Drive:");
    EXPECT_EQ(f.view.path, "Drive:\\");
    EXPECT_EQ(f.view.names(), QStringList({"Content"}));
}

TEST(DeviceBrowserPresenter, CreatesFolders)
{
    Fixture f;
    f.start();

    // not on the partition list
    f.view.folderName = "New Folder";
    f.presenter.createFolder();
    EXPECT_EQ(f.view.names(), QStringList({"Content"}));

    f.presenter.openTypedPath("Drive:\\Content\\Content");
    f.view.folderName = "Bad*Name";
    f.presenter.createFolder();
    EXPECT_EQ(f.prompt.errors, QStringList({"Invalid Filename: The inputted name is invalid."}));

    f.view.folderName = "";     // cancelled
    f.presenter.createFolder();

    f.view.folderName = "New Folder";
    f.presenter.createFolder();
    EXPECT_EQ(f.view.names(), QStringList({"E00001234567890A", "notes.txt", "New Folder"}));
    EXPECT_TRUE(f.view.rowNamed("New Folder").directory);

    // it is on the drive
    f.image.reopen();
    EXPECT_NE(f.image.drive().GetFileEntry("Drive:\\Content\\Content\\New Folder"), nullptr);
}

TEST(DeviceBrowserPresenter, RenamesEntries)
{
    Fixture f;
    f.start();
    f.presenter.openTypedPath("Drive:\\Content\\Content");
    FatxFileEntry *notes = f.view.rowNamed("notes.txt").entry;

    // cancelling ends the loop
    f.presenter.renameEntry(notes);
    EXPECT_EQ(f.view.askedNames, QStringList({"notes.txt"}));

    // invalid names and names already taken are asked again
    f.view.askedNames.clear();
    f.view.entryNames = {"bad|name", "e00001234567890a", "readme.txt"};
    f.presenter.renameEntry(notes);
    EXPECT_EQ(f.view.askedNames, QStringList({"notes.txt", "notes.txt (invalid)", "notes.txt (invalid)"}));
    EXPECT_EQ(f.view.names(), QStringList({"E00001234567890A", "readme.txt"}));

    f.image.reopen();
    EXPECT_EQ(f.image.read("Drive:\\Content\\Content\\readme.txt"), std::vector<u8>({1, 2, 3}));
}

TEST(DeviceBrowserPresenter, DeletesEntries)
{
    Fixture f;
    f.start();
    f.presenter.openTypedPath("Drive:\\Content\\Content");
    const u64 freeBefore = f.view.header.free;

    f.presenter.deleteEntries({f.view.rowNamed("notes.txt").entry, f.view.rowNamed("E00001234567890A").entry});
    EXPECT_TRUE(f.view.rows.isEmpty());
    EXPECT_FALSE(f.view.busy);
    EXPECT_FALSE(f.view.locked);
    EXPECT_GT(f.view.header.free, freeBefore);

    f.image.reopen();
    EXPECT_EQ(f.image.drive().GetFileEntry("Drive:\\Content\\Content\\notes.txt"), nullptr);
}

TEST(DeviceBrowserPresenter, RenamesTheDrive)
{
    Fixture f;
    f.start();

    f.presenter.renameDrive("Test Drive");      // unchanged: nothing written
    EXPECT_TRUE(f.view.driveName.isEmpty());

    f.presenter.renameDrive("Living Room");
    EXPECT_EQ(f.view.driveName, "Living Room");

    // too long: the header gets the old name back
    f.presenter.renameDrive(QString(27, 'x'));
    ASSERT_EQ(f.prompt.warnings.size(), 1);
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("Problem Renaming: The drive could not be renamed."));
    EXPECT_EQ(f.view.header.name, "Living Room");

    f.image.reopen();
    EXPECT_EQ(ReadDriveName(f.image.drive()), L"Living Room");
}

TEST(DeviceBrowserPresenter, FriendlyNames)
{
    Fixture f;
    f.start();
    f.presenter.openTypedPath("Drive:\\Content\\Content\\E00001234567890A");
    EXPECT_EQ(f.view.names(), QStringList({"4D5307E6"}));

    // no package on the drive: the online source is asked
    f.presenter.setFriendlyNames(true);
    EXPECT_EQ(f.titleNames.requested, QStringList({"4D5307E6"}));
    EXPECT_EQ(f.view.rows.size(), 1);

    // a name arrives
    f.titleNames.known.insert("4D5307E6", "Halo 3");
    f.presenter.refreshNames();
    EXPECT_EQ(f.view.names(), QStringList({"Halo 3 (4D5307E6)"}));

    f.presenter.setFriendlyNames(false);
    EXPECT_EQ(f.view.names(), QStringList({"4D5307E6"}));
}

TEST(DeviceBrowserPresenter, ListsSubfoldersForTheNavigationTree)
{
    Fixture f;
    f.start();
    FatxFileEntry *content = f.entry("Drive:\\Content\\Content");
    const QList<EntryRow> rows = f.presenter.subfolders(*content);
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].name, "E00001234567890A");
    EXPECT_TRUE(rows[0].directory);
}

TEST(DeviceBrowserPresenter, CollectsFilesToCopy)
{
    Fixture f;
    f.start();
    const std::vector<FatxFileEntry *> files = f.presenter.filesBelow({f.entry("Drive:\\Content\\Content")});
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0]->name, "notes.txt");
}
