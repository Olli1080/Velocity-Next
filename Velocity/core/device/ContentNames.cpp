#include "device/ContentNames.h"

#include <QHash>

#include <cctype>
#include <cstdlib>

#include <XboxInternals/AsciiCase.h>
#include <XboxInternals/Stfs/StfsConstants.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>

using namespace XboxInternals;

namespace
{
    bool isHex(const std::string &text)
    {
        if (text.empty())
            return false;

        for (char character : text)
            if (!std::isxdigit(static_cast<unsigned char>(character)))
                return false;

        return true;
    }

    bool isTitleIdShape(const std::string &upper)
    {
        // Matches GODspeed's game pattern [1-9A-E][0-9A-F]{7}: content-type
        // folders start with '0' and F-prefixed IDs are system data
        // (FFFE07D1 is the profile area, not a title).
        if (upper.size() != 8 || !isHex(upper))
            return false;

        const char first = upper[0];
        return first >= '1' && first <= '9' ? true : (first >= 'A' && first <= 'E');
    }

    bool isContentTypeShape(const std::string &upper)
    {
        return upper.size() == 8 && isHex(upper) && upper[0] == '0';
    }

    bool isProfileShape(const std::string &upper)
    {
        return upper.size() == 16 && upper[0] == 'E' && isHex(upper);
    }

    QString contentTypesLabel(const std::string &upper)
    {
        const u32 value = static_cast<u32>(std::strtoul(upper.c_str(), nullptr, 16));

        switch (static_cast<ContentType>(value))
        {
        case ContentType::ArcadeGame: return "Arcade Game";
        case ContentType::AvatarAssetPack: return "Avatar Asset Pack";
        case ContentType::AvatarItem: return "Avatar Item";
        case ContentType::CacheFile: return "Cache File";
        case ContentType::CommunityGame: return "Community Game";
        case ContentType::GameDemo: return "Game Demo";
        case ContentType::GameOnDemand: return "Games on Demand";
        case ContentType::GamerPicture: return "Gamer Pictures";
        case ContentType::GamerTitle: return "Gamer Title";
        case ContentType::GameTrailer: return "Game Trailer";
        case ContentType::GameVideo: return "Game Video";
        case ContentType::InstalledGame: return "Installed Game";
        case ContentType::Installer: return "Installer";
        case ContentType::IPTVPauseBuffer: return "Pause Buffer";
        case ContentType::LicenseStore: return "License Store";
        case ContentType::MarketPlaceContent: return "Marketplace Content";
        case ContentType::Movie: return "Movie";
        case ContentType::MusicVideo: return "Music Video";
        case ContentType::PodcastVideo: return "Podcast Video";
        case ContentType::Profile: return "Profiles";
        case ContentType::Publisher: return "Publisher Content";
        case ContentType::SavedGame: return "Saved Games";
        case ContentType::StorageDownload: return "Storage Download";
        case ContentType::Theme: return "Themes";
        case ContentType::Video: return "Video";
        case ContentType::ViralVideo: return "Viral Video";
        case ContentType::XboxDownload: return "Xbox Download";
        case ContentType::XboxOriginalGame: return "Xbox Originals";
        case ContentType::XboxSavedGame: return "Xbox Saved Games";
        case ContentType::Xbox360Title: return "Installed Xbox 360 Games";
        case ContentType::XNA: return "XNA / Indie Games";
        default: return {};
        }
    }

    QString systemFolderLabel(const std::string &upper, bool isDirectory)
    {
        if (upper == "0000000000000000")
            return "Games";

        if (upper == "584E07D2")
            return "XNA Indie Games";

        if (upper == "FFFE07C3")
            return "Gamer Pictures";

        if (upper == "FFFE07D1")
            return "Profiles";

        if (upper == "FFFE07DF")
            return "Avatar Editor";

        if (upper.size() == 8 && upper[0] == 'F' && isHex(upper))
            return isDirectory ? "System Data" : "System Data File";

        return {};
    }
}

bool ContentNames::IsTitleId(const std::string &name)
{
    const std::string upper = AsciiCase::ToUpper(name);

    return isTitleIdShape(upper);
}

bool ContentNames::IsTitleIdFile(const std::string &name)
{
    const std::string upper = AsciiCase::ToUpper(name);

    if (upper.size() != 12 || upper.compare(8, 4, ".GPD") != 0)
        return false;

    return isTitleIdShape(upper.substr(0, 8));
}

bool ContentNames::IsDataFile(const std::string &name)
{
    const std::string upper = AsciiCase::ToUpper(name);

    if (upper.rfind("TU", 0) == 0 && upper.size() > 2)
        return true;

    return upper.size() >= 4 && isHex(upper);
}

QString ContentNames::Recognize(const std::string &name, bool isDirectory)
{
    const std::string upper = AsciiCase::ToUpper(name);

    // .gpd files carry the title ID as their file name.
    if (!isDirectory && upper.size() > 4 &&
        upper.compare(upper.size() - 4, 4, ".GPD") == 0)
    {
        return "Game Data";
    }

    if (const QString systemLabel = systemFolderLabel(upper, isDirectory);
        !systemLabel.isEmpty())
        return systemLabel;

    if (isProfileShape(upper))
        return "Profile";

    if (isContentTypeShape(upper))
    {
        const QString label = contentTypesLabel(upper);
        return label.isEmpty() ? QString("Content") : label;
    }

    if (isTitleIdShape(upper))
        return "Unknown Game";

    return {};
}

QString ContentNames::Display(const std::string &name, bool isDirectory, bool friendly)
{
    const QString raw = QString::fromStdString(name);
    if (!friendly)
        return raw;

    const QString label = Recognize(name, isDirectory);
    if (label.isEmpty())
        return raw;

    return label + " (" + raw + ")";
}
