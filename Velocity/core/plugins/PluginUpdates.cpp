#include "plugins/PluginUpdates.h"

#include <QJsonDocument>
#include <QJsonValue>
#include <QVersionNumber>

namespace PluginUpdates
{

namespace
{
    // An absolute https URL with a host: the only kind ever fetched or opened.
    std::optional<QUrl> HttpsUrl(const QJsonValue &value)
    {
        if (!value.isString())
            return std::nullopt;

        const QUrl url(value.toString(), QUrl::StrictMode);
        if (!url.isValid() || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0 ||
                url.host().isEmpty())
            return std::nullopt;
        return url;
    }

    // The version as dotted numbers, if it is only that ("1.2", "v1.2" is not).
    std::optional<QVersionNumber> Numeric(const QString &text)
    {
        qsizetype suffix = 0;
        const QVersionNumber version = QVersionNumber::fromString(text.trimmed(), &suffix);
        if (version.isNull() || suffix != text.trimmed().size())
            return std::nullopt;
        return version;
    }
}

std::optional<QUrl> ManifestUrl(const QJsonObject &loaderMetaData)
{
    // QPluginLoader puts the plugin's own JSON under "MetaData"
    return HttpsUrl(loaderMetaData.value(QStringLiteral("MetaData")).toObject()
            .value(QStringLiteral("updateManifest")));
}

std::optional<Release> ParseManifest(const QByteArray &json)
{
    if (json.size() > kMaxManifestSize)
        return std::nullopt;

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::nullopt;

    const QJsonObject manifest = document.object();
    const QJsonValue version = manifest.value(QStringLiteral("version"));
    if (!version.isString() || version.toString().trimmed().isEmpty())
        return std::nullopt;

    const std::optional<QUrl> download = HttpsUrl(manifest.value(QStringLiteral("download")));
    if (!download)
        return std::nullopt;

    return Release{ version.toString().trimmed(), *download };
}

bool IsNewer(const QString &installed, const QString &available)
{
    const std::optional<QVersionNumber> have = Numeric(installed);
    const std::optional<QVersionNumber> offered = Numeric(available);
    if (have && offered)
        return QVersionNumber::compare(*offered, *have) > 0;
    return available.trimmed() != installed.trimmed();
}

} // namespace PluginUpdates
