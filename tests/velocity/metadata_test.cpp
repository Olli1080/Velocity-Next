#include "fakes.h"
#include "stfs_fixture.h"

#include "package/MetadataForm.h"
#include "package/MetadataPresenter.h"

#include <gtest/gtest.h>

#include <chrono>

using namespace XboxInternals;

using namespace PackageEditing;
using namespace VelocityTest;

namespace
{
    class FakeMetadataView : public IMetadataView
    {
    public:
        void showMetadata(const MetadataForm &shown) override
        {
            form = shown;
            shownCount++;
        }

        MetadataForm form;
        int shownCount = 0;
    };

    struct Fixture
    {
        explicit Fixture(const PackageContents &contents = {}) :
            test(contents), presenter(view, prompt, *test.package().metaData, test.package().IsPEC())
        {
            presenter.load();
        }

        XContentHeader &header() { return *test.package().metaData; }

        TestPackage test;
        FakeMetadataView view;
        FakePrompt prompt;
        MetadataPresenter presenter;
    };
}

TEST(MetadataForm, ReadsTheHeader)
{
    Fixture f;
    const MetadataForm &form = f.view.form;
    EXPECT_FALSE(form.pec);
    EXPECT_EQ(form.magic, static_cast<u32>(Magic::CON));
    EXPECT_EQ(form.titleId, "0x4D5307E6");
    EXPECT_EQ(form.displayName, "A Save");
    EXPECT_EQ(form.profileId, QString(16, '0'));
    EXPECT_EQ(form.deviceId.size(), 40);
    EXPECT_EQ(form.headerHash.size(), 40);
    EXPECT_EQ(form.extra, MetadataExtra::None);
    EXPECT_EQ(form.installer, InstallerFields::None);
    EXPECT_EQ(f.prompt.statuses, QStringList({"Loaded metadata successfully"}));
}

TEST(MetadataForm, SavesTheFields)
{
    Fixture f;
    MetadataForm form = f.view.form;
    form.magic = XboxInternals::ToUnderlying(Magic::LIVE);
    form.titleId = "584111f7";
    form.version = "7";
    form.platform = "2";
    form.profileId = "E0 00 00 00 00 00 00 01";
    form.displayName = QString::fromUtf8("Spielstand \xC3\xBC");
    form.dataFileCombinedSize = "12345678901";

    EXPECT_TRUE(f.presenter.save(form));
    EXPECT_EQ(f.prompt.statuses.last(), "Saved metadata successfully");

    f.test.reopen();
    const XContentHeader &header = *f.test.package().metaData;
    EXPECT_EQ(header.magic, Magic::LIVE);
    EXPECT_EQ(header.titleID, 0x584111F7u);
    EXPECT_EQ(header.version, 7u);
    EXPECT_EQ(header.platform, 2);
    EXPECT_EQ(header.profileID[0], 0xE0);
    EXPECT_EQ(header.profileID[7], 0x01);
    EXPECT_EQ(header.displayName, L"Spielstand ü");
    EXPECT_EQ(header.dataFileCombinedSize, 12345678901ull);
}

TEST(MetadataForm, ChangesNothingUnlessEveryFieldIsValid)
{
    Fixture f;
    MetadataForm form = f.view.form;
    form.titleId = "12345678";
    form.platform = "256";      // a byte
    EXPECT_FALSE(f.presenter.save(form));
    EXPECT_EQ(f.prompt.warnings, QStringList({"Invalid Value: The Platform must be a number from 0 to 255."}));
    EXPECT_EQ(f.header().titleID, 0x4D5307E6u);
    EXPECT_EQ(f.prompt.statuses, QStringList({"Loaded metadata successfully"}));
}

TEST(MetadataForm, ChecksEachKindOfField)
{
    Fixture f;
    const MetadataForm valid = f.view.form;
    auto problem = [&](auto change)
    {
        MetadataForm form = valid;
        change(form);
        const std::optional<MetadataProblem> found = ApplyMetadata(form, f.header());
        return found ? found->title + ": " + found->message : QString();
    };

    EXPECT_EQ(problem([](MetadataForm &) {}), "");
    EXPECT_EQ(problem([](MetadataForm &form) { form.mediaId = "123456789"; }),
            "Invalid Value: The Media ID must be a hexadecimal number of up to 8 digits.");
    EXPECT_EQ(problem([](MetadataForm &form) { form.mediaId = "0x"; }),
            "Invalid Value: The Media ID must be a hexadecimal number of up to 8 digits.");
    EXPECT_EQ(problem([](MetadataForm &form) { form.version = "-1"; }),
            "Invalid Value: The Version must be a number from 0 to 4294967295.");
    EXPECT_EQ(problem([](MetadataForm &form) { form.consoleId = "0102030405AA"; }),
            "Invalid Value: The Console ID must be 10 hexadecimal digits.");
    EXPECT_EQ(problem([](MetadataForm &form) { form.displayName = QString(129, 'x'); }),
            "Invalid Length: The maximum length for the Display Name is 128.");
}

TEST(MetadataForm, AvatarItemsKeepUnknownValues)
{
    PackageContents contents;
    contents.contentType = ContentType::AvatarItem;
    Fixture f(contents);
    f.header().subCategory = static_cast<AssetSubcategory>(0x7777);
    f.header().skeletonVersion = SkeletonVersion::Unknown;
    f.header().colorizable = 1;

    const MetadataForm form = ReadMetadata(f.header(), false);
    EXPECT_EQ(form.extra, MetadataExtra::AvatarItem);
    EXPECT_EQ(form.colorizable, "1");
    EXPECT_EQ(form.guid.size(), 32);

    const QList<Choice> subcategories = WithCurrent(AvatarSubcategoryChoices(), form.subcategory);
    EXPECT_EQ(subcategories.size(), 65);
    EXPECT_EQ(subcategories.last(), (Choice{"Unknown (0x7777)", 0x7777}));
    EXPECT_EQ(WithCurrent(SkeletonVersionChoices(), form.skeletonVersion).last().value, 0xFFu);
    EXPECT_EQ(WithCurrent(SkeletonVersionChoices(), 2).size(), 4);

    MetadataForm changed = form;
    changed.guid = QString(31, 'A');
    const std::optional<MetadataProblem> problem = ApplyMetadata(changed, f.header());
    ASSERT_TRUE(problem);
    EXPECT_EQ(problem->message, "The GUID must be 32 hexadecimal digits.");

    EXPECT_FALSE(ApplyMetadata(form, f.header()));
    EXPECT_EQ(f.header().subCategory, static_cast<AssetSubcategory>(0x7777));
    EXPECT_EQ(f.header().skeletonVersion, SkeletonVersion::Unknown);
}

TEST(MetadataForm, VideosNeedFullIds)
{
    PackageContents contents;
    contents.contentType = ContentType::Video;
    Fixture f(contents);
    MetadataForm form = f.view.form;
    EXPECT_EQ(form.extra, MetadataExtra::Video);

    // the old check accepted any number of hex digits
    form.seriesId = "ABCD";
    const std::optional<MetadataProblem> problem = ApplyMetadata(form, f.header());
    ASSERT_TRUE(problem);
    EXPECT_EQ(problem->message, "The Series ID must be 32 hexadecimal digits.");

    form.seriesId = QString(32, 'A');
    form.seasonNumber = "3";
    form.episodeNumber = "65536";
    EXPECT_EQ(ApplyMetadata(form, f.header())->message, "The Episode Number must be a number from 0 to 65535.");
    form.episodeNumber = "12";
    EXPECT_FALSE(ApplyMetadata(form, f.header()));
    EXPECT_EQ(f.header().seriesID[15], 0xAA);
    EXPECT_EQ(f.header().episodeNumber, 12);
}

TEST(MetadataForm, ProgressCachesKeepTheChosenTime)
{
    Fixture f;
    f.header().installerType = InstallerType::TitleContentProgressCache;
    f.header().resumeState = OnlineContentResumeState::NewFolder;
    f.header().lastModified = FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1000 } });

    MetadataForm form = ReadMetadata(f.header(), false);
    EXPECT_EQ(form.installer, InstallerFields::ProgressCache);
    EXPECT_EQ(form.lastModified, QDateTime::fromSecsSinceEpoch(1000));
    EXPECT_EQ(WithCurrent(ResumeStateChoices(), form.resumeState).size(), 6);

    // it used to store the current time instead
    form.lastModified = QDateTime::fromSecsSinceEpoch(1600000000);
    form.resumeState = XboxInternals::ToUnderlying(OnlineContentResumeState::NewFolderResumeAttempt2);
    form.bytesProcessed = "4096";
    EXPECT_FALSE(ApplyMetadata(form, f.header()));
    EXPECT_EQ(f.header().lastModified, FileTimePoint(std::chrono::sys_seconds{ std::chrono::seconds{ 1600000000 } }));
    EXPECT_EQ(f.header().resumeState, OnlineContentResumeState::NewFolderResumeAttempt2);
    EXPECT_EQ(f.header().bytesProcessed, 4096u);
}

TEST(MetadataForm, UpdatesHaveVersions)
{
    Fixture f;
    f.header().installerType = InstallerType::TitleUpdate;
    f.header().installerVersion = {2, 0, 17559, 0};

    MetadataForm form = ReadMetadata(f.header(), false);
    EXPECT_EQ(form.installer, InstallerFields::Update);
    EXPECT_EQ(form.installerVersion, "2.0.17559.0");

    form.installerType = static_cast<u32>(XboxInternals::ToUnderlying(InstallerType::SystemUpdate));
    form.installerBaseVersion = "16.0.0.0";
    ASSERT_TRUE(ApplyMetadata(form, f.header()));
    EXPECT_TRUE(ApplyMetadata(form, f.header())->message.startsWith("Invalid value for the installer base version."));

    form.installerBaseVersion = "1.2.3.4";
    EXPECT_FALSE(ApplyMetadata(form, f.header()));
    EXPECT_EQ(f.header().installerType, InstallerType::SystemUpdate);
    EXPECT_EQ(f.header().installerBaseVersion.build, 3);
}

TEST(MetadataForm, ParsesVersions)
{
    const std::optional<Version> version = ParseVersion(" 15.15.65535.255 ");
    ASSERT_TRUE(version);
    EXPECT_EQ(VersionText(*version), "15.15.65535.255");
    EXPECT_FALSE(ParseVersion("1.2.3"));
    EXPECT_FALSE(ParseVersion("1.2.65536.0"));
    EXPECT_FALSE(ParseVersion("1.2.3.256"));
    EXPECT_FALSE(ParseVersion("1.2.x.4"));
    EXPECT_FALSE(ParseVersion("1.2..4"));
}

TEST(MetadataForm, PecHeadersHaveNothingToCheck)
{
    MetadataForm form;
    form.pec = true;
    TestPackage test;
    const u32 before = test.package().metaData->titleID;
    EXPECT_FALSE(ApplyMetadata(form, *test.package().metaData));
    EXPECT_EQ(test.package().metaData->titleID, before);
    EXPECT_TRUE(ReadMetadata(*test.package().metaData, true).titleId.isEmpty());
}

// Any number was accepted for the image sizes, and saving then read past the
// image into the header's next field.
TEST(MetadataForm, ThumbnailSizesStayWithinTheImage)
{
    Fixture f;
    f.header().thumbnailImage.assign(100, 0x55);
    f.header().thumbnailImageSize = 100;
    MetadataForm form = f.view.form;

    form.thumbnailImageSize = "101";
    const std::optional<MetadataProblem> problem = ApplyMetadata(form, f.header());
    ASSERT_TRUE(problem);
    EXPECT_EQ(problem->message, "The Thumbnail Image Size must be a number from 0 to 100, the size of the image.");
    EXPECT_EQ(f.header().thumbnailImageSize, 100u);

    form.thumbnailImageSize = "60";
    form.titleThumbnailImageSize = "1";
    EXPECT_EQ(ApplyMetadata(form, f.header())->message,
            "The Title Thumbnail Image Size must be a number from 0 to 0, the size of the image.");

    form.titleThumbnailImageSize = "0";
    EXPECT_FALSE(ApplyMetadata(form, f.header()));
    EXPECT_EQ(f.header().thumbnailImageSize, 60u);
}

// Saving a video's metadata read the Season ID back from the file instead of
// writing it, so a changed one was lost.
TEST(MetadataForm, VideosSaveTheSeasonId)
{
    PackageContents contents;
    contents.contentType = ContentType::Video;
    Fixture f(contents);
    MetadataForm form = f.view.form;
    form.seriesId = QString(32, 'A');
    form.seasonId = QString(32, 'B');

    EXPECT_TRUE(f.presenter.save(form));
    f.test.reopen();
    const XContentHeader &header = *f.test.package().metaData;
    EXPECT_EQ(header.seriesID[0], 0xAA);
    EXPECT_EQ(header.seasonID[0], 0xBB);
    EXPECT_EQ(header.seasonID[15], 0xBB);
}
