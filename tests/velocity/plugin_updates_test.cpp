#include "plugins/PluginUpdates.h"

#include <QJsonDocument>

#include <gtest/gtest.h>

using namespace PluginUpdates;

namespace
{
    // What QPluginLoader::metaData() returns for a plugin whose JSON is `own`.
    QJsonObject LoaderMetaData(const char *own)
    {
        QJsonObject metaData;
        metaData.insert("IID", "com.exetelek.Veloctiy.IGameModder/0.1");
        metaData.insert("MetaData", QJsonDocument::fromJson(own).object());
        return metaData;
    }
}

TEST(PluginUpdates, ReadsAnHttpsManifestUrl)
{
    const std::optional<QUrl> url = ManifestUrl(LoaderMetaData(
            R"({"updateManifest": "https://example.org/plugin/release.json"})"));
    ASSERT_TRUE(url);
    EXPECT_EQ(url->toString(), "https://example.org/plugin/release.json");
}

TEST(PluginUpdates, IgnoresPluginsWithoutAnHttpsManifest)
{
    EXPECT_FALSE(ManifestUrl(QJsonObject()));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData("{}")));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData(R"({"updateManifest": 5})")));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData(R"({"updateManifest": "http://example.org/r.json"})")));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData(R"({"updateManifest": "file:///C:/r.json"})")));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData(R"({"updateManifest": "https:///r.json"})")));
    EXPECT_FALSE(ManifestUrl(LoaderMetaData(R"({"updateManifest": "release.json"})")));
}

TEST(PluginUpdates, ParsesAManifest)
{
    const std::optional<Release> release = ParseManifest(
            R"({"version": " 1.2.0 ", "download": "https://example.org/plugin/"})");
    ASSERT_TRUE(release);
    EXPECT_EQ(release->version, "1.2.0");
    EXPECT_EQ(release->download.toString(), "https://example.org/plugin/");
}

TEST(PluginUpdates, RejectsBadManifests)
{
    EXPECT_FALSE(ParseManifest(""));
    EXPECT_FALSE(ParseManifest("not json"));
    EXPECT_FALSE(ParseManifest(R"(["1.2", "https://example.org/"])"));
    EXPECT_FALSE(ParseManifest(R"({"download": "https://example.org/"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": "", "download": "https://example.org/"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": 2, "download": "https://example.org/"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": "1.2"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": "1.2", "download": "http://example.org/"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": "1.2", "download": "smb://server/share"})"));
    EXPECT_FALSE(ParseManifest(R"({"version": "1.2", "download": "file:///C:/Windows"})"));
}

TEST(PluginUpdates, RejectsOversizedManifests)
{
    QByteArray json = R"({"version": "1.2", "download": "https://example.org/", "pad": ")";
    json.append(QByteArray(kMaxManifestSize, 'x'));
    json.append(R"("})");
    EXPECT_FALSE(ParseManifest(json));
}

TEST(PluginUpdates, ComparesDottedVersionsNumerically)
{
    EXPECT_TRUE(IsNewer("1.9", "1.10"));
    EXPECT_TRUE(IsNewer("1.2", "1.2.1"));
    EXPECT_FALSE(IsNewer("1.10", "1.9"));
    EXPECT_FALSE(IsNewer("1.2.0", "1.2"));
    EXPECT_FALSE(IsNewer("1.2", "1.2"));
}

TEST(PluginUpdates, OtherVersionsAreNewerWhenTheyDiffer)
{
    EXPECT_TRUE(IsNewer("beta", "release"));
    EXPECT_TRUE(IsNewer("1.2", "1.3-beta"));
    EXPECT_FALSE(IsNewer("1.3-beta", " 1.3-beta "));
}
