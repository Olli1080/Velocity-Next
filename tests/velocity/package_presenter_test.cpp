#include "fakes.h"
#include "stfs_fixture.h"

#include "package/PackagePresenter.h"
#include <XboxInternals/Utils.h>

#include <gtest/gtest.h>

#include <fstream>

using namespace XboxInternals;

using namespace PackageEditing;
using namespace VelocityTest;

namespace
{
    class FakePackageView : public IPackageView
    {
    public:
        void showHeader(const PackageHeader &shown) override
        {
            header = shown;
            headersShown++;
        }
        void showEntries(const QList<PackageRow> &shown) override
        {
            rows = shown;
            entriesShown++;
        }
        QString keyVaultPath(ConsoleType type) override
        {
            keyVaultAskedFor.append(type);
            return keyVault;
        }
        QString askNewName(const QString &current) override
        {
            namesAskedFor.append(current);
            return newName;
        }

        PackageHeader header;
        int headersShown = 0;
        QList<PackageRow> rows;
        int entriesShown = 0;
        QString keyVault;
        QList<ConsoleType> keyVaultAskedFor;
        QString newName;
        QStringList namesAskedFor;
    };

    PackageContents Contents()
    {
        PackageContents contents;
        contents.folders = {"Saves"};
        contents.files = {
            {"Saves\\save.dat", Bytes("first slot")},
            {"FFFE07D1.gpd", Bytes("XDBF....")},
            {"readme.txt", Bytes("hello")},
            {"empty.bin", {}},
        };
        return contents;
    }

    struct Fixture
    {
        explicit Fixture(const PackageContents &contents = Contents()) :
            test(contents), presenter(view, prompt, test.package())
        {
            presenter.load();
        }

        TestPackage test;
        FakePackageView view;
        FakePrompt prompt;
        PackagePresenter presenter;
    };

    const PackageRow *Find(const QList<PackageRow> &rows, const QString &path)
    {
        for (const PackageRow &row : rows)
        {
            if (row.path == path)
                return &row;
            if (const PackageRow *child = Find(row.children, path))
                return child;
        }
        return nullptr;
    }

    QStringList Paths(const QList<PackageRow> &rows)
    {
        QStringList paths;
        for (const PackageRow &row : rows)
        {
            paths.append(row.path);
            paths.append(Paths(row.children));
        }
        return paths;
    }
}

TEST(PackagePresenter, ShowsTheHeaderAndTree)
{
    Fixture f;
    EXPECT_EQ(f.view.header.magic, "0x434F4E20 (CON)");
    EXPECT_EQ(f.view.header.displayName, "A Save");
    EXPECT_EQ(f.view.header.titleId, "4D5307E6");
    EXPECT_EQ(f.view.header.profileId, "0000000000000000");
    EXPECT_TRUE(f.view.header.idsEditable);
    EXPECT_FALSE(f.view.header.signedByMicrosoft);

    EXPECT_EQ(Paths(f.view.rows), QStringList({"Saves", "Saves\\save.dat", "FFFE07D1.gpd", "readme.txt",
            "empty.bin"}));

    const PackageRow *folder = Find(f.view.rows, "Saves");
    ASSERT_NE(folder, nullptr);
    EXPECT_TRUE(folder->folder);
    EXPECT_EQ(folder->address, "N/A");
    EXPECT_EQ(folder->block, "N/A");

    const PackageRow *gpd = Find(f.view.rows, "FFFE07D1.gpd");
    ASSERT_NE(gpd, nullptr);
    EXPECT_FALSE(gpd->folder);
    EXPECT_EQ(gpd->magic, 0x58444246u);     // "XDBF"
    EXPECT_EQ(gpd->size, 8u);
    EXPECT_TRUE(gpd->address.startsWith("0x"));
    EXPECT_TRUE(gpd->block.startsWith("0x"));

    // a file without blocks has no address
    const PackageRow *empty = Find(f.view.rows, "empty.bin");
    ASSERT_NE(empty, nullptr);
    EXPECT_EQ(empty->address, "N/A");
    EXPECT_EQ(empty->magic, 0u);
}

TEST(PackagePresenter, LivePackagesAreRehashedOnlyIfConfirmed)
{
    PackageContents contents = Contents();
    contents.magic = Magic::LIVE;
    Fixture f(contents);
    EXPECT_EQ(f.view.header.magic, "0x4C495645 (LIVE)");
    EXPECT_FALSE(f.view.header.idsEditable);
    EXPECT_TRUE(f.view.header.signedByMicrosoft);

    // declined
    f.prompt.answer = false;
    EXPECT_FALSE(f.presenter.rehash(QString(), QString()));
    ASSERT_EQ(f.prompt.questions.size(), 1);
    EXPECT_TRUE(f.prompt.questions[0].contains("RGH"));
    EXPECT_TRUE(f.prompt.statuses.isEmpty());

    // confirmed: rehashed, never resigned
    f.prompt.answer = true;
    EXPECT_TRUE(f.presenter.rehash(QString(), QString()));
    EXPECT_TRUE(f.view.keyVaultAskedFor.isEmpty());
    EXPECT_TRUE(f.prompt.errors.isEmpty());
    EXPECT_EQ(f.prompt.statuses, QStringList({"Rehashed successfully"}));
    EXPECT_EQ(f.prompt.information, QStringList({"Success: The package has successfully been rehashed."}));

    // still a LIVE package with its files
    f.test.reopen();
    EXPECT_EQ(f.test.package().metaData->magic, Magic::LIVE);
    EXPECT_TRUE(f.test.package().FileExists("Saves\\save.dat"));
}

TEST(PackagePresenter, RejectsInvalidIds)
{
    Fixture f;
    EXPECT_FALSE(f.presenter.rehash("123", QString(40, '0')));
    EXPECT_FALSE(f.presenter.rehash(QString(16, '0'), QString(40, 'X')));
    EXPECT_EQ(f.prompt.warnings, QStringList({
            "Invalid Value: The profile ID must be 16 hexadecimal digits.",
            "Invalid Value: The device ID must be 40 hexadecimal digits."}));
    EXPECT_TRUE(f.prompt.statuses.isEmpty());
}

TEST(PackagePresenter, ConPackagesNeedAKeyVault)
{
    Fixture f;

    // none chosen
    EXPECT_FALSE(f.presenter.rehash("E000000000000000", QString(38, '0') + "CC"));
    EXPECT_EQ(f.view.keyVaultAskedFor, QList<ConsoleType>({ConsoleType::Retail}));
    ASSERT_EQ(f.prompt.warnings.size(), 1);
    EXPECT_TRUE(f.prompt.warnings[0].startsWith("No KeyVault: "));
    EXPECT_EQ(f.prompt.statuses, QStringList({"Rehashed, not resigned"}));

    // not a keyvault
    const auto keyVault = f.test.directory() / "kv.bin";
    std::ofstream(keyVault, std::ios::binary) << "not a keyvault";
    f.view.keyVault = QString::fromStdString(Utils::PathToUtf8(keyVault));
    EXPECT_FALSE(f.presenter.rehash("E000000000000000", QString(38, '0') + "CC"));
    ASSERT_EQ(f.prompt.errors.size(), 1);
    EXPECT_TRUE(f.prompt.errors[0].startsWith("Resign Failed: The package could not be resigned."));
    EXPECT_TRUE(f.prompt.information.isEmpty());

    // the IDs and the rehash are written even so; reopening leaves the
    // presenter with a closed package, so it comes last
    f.test.reopen();
    EXPECT_EQ(f.test.package().metaData->profileID[0], 0xE0);
    EXPECT_EQ(f.test.package().metaData->deviceID[19], 0xCC);
}

TEST(PackagePresenter, RemovesFiles)
{
    Fixture f;
    f.presenter.removeFiles({"readme.txt", "Saves\\save.dat"});
    EXPECT_EQ(Paths(f.view.rows), QStringList({"Saves", "FFFE07D1.gpd", "empty.bin"}));
    EXPECT_EQ(f.prompt.statuses, QStringList({"Selected files removed successfully"}));

    // the listing used for "Extract All" is current too
    EXPECT_EQ(f.presenter.allFiles().size(), 2u);

    f.test.reopen();
    EXPECT_FALSE(f.test.package().FileExists("readme.txt"));
}

TEST(PackagePresenter, CountsFilesThatCouldNotBeRemoved)
{
    Fixture f;
    f.presenter.removeFiles({"readme.txt", "missing.bin"});
    ASSERT_EQ(f.prompt.errors.size(), 1);
    EXPECT_TRUE(f.prompt.errors[0].startsWith("Error: Failed to delete file."));
    EXPECT_EQ(f.prompt.warnings, QStringList({
            "Warning: Some files could not be deleted.\n\nSuccessful Deletions: 1 / 2"}));
    EXPECT_EQ(Find(f.view.rows, "readme.txt"), nullptr);
}

TEST(PackagePresenter, RenamesEntries)
{
    Fixture f;

    // cancelled, or the same name
    f.view.newName = "";
    f.presenter.renameEntry("Saves\\save.dat");
    f.view.newName = "save.dat";
    f.presenter.renameEntry("Saves\\save.dat");
    EXPECT_EQ(f.view.namesAskedFor, QStringList({"save.dat", "save.dat"}));
    EXPECT_TRUE(f.prompt.statuses.isEmpty());

    f.view.newName = "slot1.dat";
    f.presenter.renameEntry("Saves\\save.dat");
    EXPECT_NE(Find(f.view.rows, "Saves\\slot1.dat"), nullptr);
    EXPECT_EQ(Find(f.view.rows, "Saves\\save.dat"), nullptr);
    EXPECT_EQ(f.prompt.statuses, QStringList({"File renamed successfully"}));

    // a folder
    f.view.newName = "Slots";
    f.presenter.renameEntry("Saves");
    EXPECT_NE(Find(f.view.rows, "Slots\\slot1.dat"), nullptr);
}

TEST(PackagePresenter, ReportsNamesThatAreTaken)
{
    Fixture f;
    f.view.newName = "empty.bin";
    f.presenter.renameEntry("readme.txt");
    ASSERT_EQ(f.prompt.errors.size(), 1);
    EXPECT_TRUE(f.prompt.errors[0].startsWith("Error: Failed to rename file."));
    EXPECT_NE(Find(f.view.rows, "readme.txt"), nullptr);
}

TEST(PackagePresenter, ShowsInjectedFiles)
{
    Fixture f;
    EXPECT_EQ(f.presenter.injectPath("Saves", "C:/Users/me/new.dat"), "Saves\\new.dat");
    EXPECT_EQ(f.presenter.injectPath("", "/home/me/new.dat"), "new.dat");

    // the view runs the injection in its progress dialog
    std::vector<u8> data = Bytes("new");
    f.test.package().InjectData(data.data(), static_cast<u32>(data.size()), "Saves\\new.dat");
    const int before = f.view.entriesShown;
    f.presenter.injected();
    EXPECT_EQ(f.view.entriesShown, before + 1);
    EXPECT_NE(Find(f.view.rows, "Saves\\new.dat"), nullptr);
    EXPECT_EQ(f.prompt.statuses, QStringList({"File injected successfully"}));
}

TEST(PackagePresenter, ListsWhatToExtractAndTheGpds)
{
    Fixture f;
    EXPECT_EQ(f.presenter.allFiles().size(), 4u);
    const std::vector<ExtractItem> selected = f.presenter.filesToExtract({"Saves", "readme.txt"});
    ASSERT_EQ(selected.size(), 2u);
    EXPECT_EQ(f.presenter.gpdTitleIds(), std::vector<u32>({0xFFFE07D1}));
}
