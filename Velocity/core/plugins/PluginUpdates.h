#pragma once

// Update checks for modder plugins. A plugin opts in with a key in the JSON
// file of its Q_PLUGIN_METADATA:
//
//     { "updateManifest": "https://example.org/my-plugin/release.json" }
//
// The manifest is a small JSON object served over HTTPS:
//
//     { "version": "1.2.0", "download": "https://example.org/my-plugin/" }
//
// No widgets, no network: MainWindow fetches, this decides.

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>

#include <optional>

namespace PluginUpdates
{

// Manifests larger than this are not read; a release manifest is a few lines.
inline constexpr qint64 kMaxManifestSize = 64 * 1024;

// The manifest URL from QPluginLoader::metaData(), if the plugin declares an
// HTTPS one. Anything else (no key, not a string, http, file, ...) is none.
std::optional<QUrl> ManifestUrl(const QJsonObject &loaderMetaData);

struct Release
{
    QString version;
    QUrl download;     // always https
};

// The release a manifest describes, or none if it is not a JSON object with a
// non-empty "version" and an HTTPS "download" URL.
std::optional<Release> ParseManifest(const QByteArray &json);

// True if `available` is a newer version than `installed`. Dotted numbers
// ("1.10" > "1.9") compare numerically; versions that are not dotted numbers
// count as newer whenever they differ.
bool IsNewer(const QString &installed, const QString &available);

} // namespace PluginUpdates
