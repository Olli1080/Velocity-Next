#include "games/GameCatalog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <algorithm>
#include <cstdio>
#include <set>

namespace GameAdding
{

namespace
{
    u32 Count(const QJsonObject &game, const char *key, u32 maximum)
    {
        const double value = game.value(key).toDouble();
        if (!(value > 0))
            return 0;
        return value >= maximum ? maximum : static_cast<u32>(value);
    }

    std::optional<u32> TitleId(const QJsonValue &value)
    {
        bool ok = false;
        QString text = value.toString().trimmed();
        if (text.startsWith("0x", Qt::CaseInsensitive))
            text = text.mid(2);
        if (text.isEmpty() || text.size() > 8)
            return std::nullopt;
        const u32 id = text.toUInt(&ok, 16);
        if (!ok || id == 0)
            return std::nullopt;
        return id;
    }
}

std::optional<std::vector<TitleEntry>> ParseGameListing(const QByteArray &json,
        const std::vector<TitleEntry> &played, std::time_t lastPlayed)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject() || !document.object().value("games").isArray())
        return std::nullopt;

    std::set<u32> known;
    for (const TitleEntry &title : played)
        known.insert(title.titleID);

    std::vector<TitleEntry> games;
    for (const QJsonValue &value : document.object().value("games").toArray())
    {
        const QJsonObject game = value.toObject();
        const std::optional<u32> titleId = TitleId(game.value("tid"));
        // a title listed twice is offered once
        if (!titleId || !known.insert(*titleId).second)
            continue;

        TitleEntry title{};
        title.entry.type = Undefined;
        title.titleID = *titleId;
        title.achievementCount = Count(game, "achc", 0xFFFFFFFF);
        title.totalGamerscore = Count(game, "ttlgs", 0xFFFFFFFF);
        title.avatarAwardCount = static_cast<u8>(Count(game, "ttlac", 0xFF));
        title.maleAvatarAwardCount = static_cast<u8>(Count(game, "ttlmac", 0xFF));
        title.femaleAvatarAwardCount = static_cast<u8>(Count(game, "ttlfac", 0xFF));
        title.lastPlayed = lastPlayed;
        title.gameName = game.value("nm").toString().trimmed().toStdWString();
        games.push_back(std::move(title));
    }
    return games;
}

std::string TitleIdText(u32 titleId)
{
    char text[9];
    std::snprintf(text, sizeof(text), "%X", titleId);
    return text;
}

std::string GpdName(u32 titleId)
{
    return TitleIdText(titleId) + ".gpd";
}

std::string TileUrl(u32 titleId)
{
    char url[64];
    std::snprintf(url, sizeof(url), "http://image.xboxlive.com/global/t.%x/icon/0/8000", titleId);
    return url;
}

bool IsTile(const QByteArray &download)
{
    return !download.isEmpty() && !download.contains("File not found.");
}

bool MatchesSearch(const std::wstring &name, const QString &search)
{
    return QString::fromStdWString(name).contains(search.trimmed(), Qt::CaseInsensitive);
}

} // namespace GameAdding
