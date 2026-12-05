#include "profile/AvatarAwards.h"

#include <XboxInternals/Error.h>

#include "profile/GpdCounters.h"

#include <ctime>

namespace ProfileEditing
{

namespace
{
    constexpr u32 kUnlockBits = Unlocked | UnlockedOnline;
    constexpr u32 kUnlockedMarker = 0x100000;

    AvatarAwardData &AwardAt(AwardTitle &game, size_t index)
    {
        if (game.gpd == nullptr || game.title == nullptr)
            throw XboxInternals::Error("Profile: The game has no avatar award GPD loaded.\n");
        if (index >= game.gpd->avatarAwards.size())
            throw XboxInternals::Error("Profile: Avatar award index out of range.\n");
        return game.gpd->avatarAwards[index];
    }

    void AddToEarned(TitleEntry &title, AssetGender gender, int delta)
    {
        title.avatarAwardsEarned = AddClamped(title.avatarAwardsEarned, delta);
        if (gender == Male)
            title.maleAvatarAwardsEarned = AddClamped(title.maleAvatarAwardsEarned, delta);
        else if (gender == Female)
            title.femaleAvatarAwardsEarned = AddClamped(title.femaleAvatarAwardsEarned, delta);
    }
}

void SetAvatarAwardState(DashboardGpd &dashboard, AwardTitle &game, size_t index,
        UnlockState state, time_t now)
{
    AvatarAwardData &award = AwardAt(game, index);
    const UnlockState current = StateFromFlags(award.flags);
    if (current == state)
        return;

    TitleEntry &title = *game.title;
    const bool wasUnlocked = current != UnlockState::Locked;
    const bool isUnlocked = state != UnlockState::Locked;
    const AssetGender gender = AvatarAwardGpd::GetAssetGender(&award);

    if (!wasUnlocked && isUnlocked)
        AddToEarned(title, gender, 1);
    else if (wasUnlocked && !isUnlocked)
        AddToEarned(title, gender, -1);

    award.flags &= ~kUnlockBits;
    if (isUnlocked)
    {
        award.flags |= Unlocked | kUnlockedMarker;
        // The dashboard writes these for every unlocked award.
        if (award.subcategory == 0)
            award.subcategory = static_cast<AssetSubcategory>(0xFFFFFFFF);
        award.colorizable = 0;
    }
    if (state == UnlockState::UnlockedOnline)
    {
        award.flags |= UnlockedOnline;
        award.unlockTime = static_cast<unsigned int>(now);
        award.unlockTimeMilliseconds = 0;
        title.lastPlayed = now;
    }

    game.gpd->WriteAvatarAward(&award);

    title.flags |= DownloadAvatarAward | SyncAvatarAward;
    dashboard.WriteTitleEntry(&title);
    game.modified = true;
}

bool SetAvatarAwardUnlockTime(AwardTitle &game, size_t index, time_t seconds,
        unsigned int milliseconds)
{
    AvatarAwardData &award = AwardAt(game, index);
    if (award.unlockTime == static_cast<unsigned int>(seconds) &&
            award.unlockTimeMilliseconds == milliseconds)
        return false;

    award.unlockTime = static_cast<unsigned int>(seconds);
    award.unlockTimeMilliseconds = milliseconds;
    game.gpd->WriteAvatarAward(&award);
    game.modified = true;
    return true;
}

void UnlockAllAvatarAwards(DashboardGpd &dashboard, AwardTitle &game)
{
    if (game.gpd == nullptr || game.title == nullptr)
        throw XboxInternals::Error("Profile: The game has no avatar award GPD loaded.\n");

    game.gpd->UnlockAllAwards();

    TitleEntry &title = *game.title;
    title.avatarAwardsEarned = title.avatarAwardCount;
    title.maleAvatarAwardsEarned = title.maleAvatarAwardCount;
    title.femaleAvatarAwardsEarned = title.femaleAvatarAwardCount;
    title.flags |= DownloadAvatarAward | SyncAvatarAward;
    dashboard.WriteTitleEntry(&title);
    game.modified = true;
}

bool AddAwardImage(GameTitle &game, u32 imageId, const std::vector<u8> &png)
{
    if (game.gpd == nullptr || png.empty())
        return false;

    for (const ImageEntry &image : game.gpd->images)
        if (image.entry.id == imageId)
            return false;

    ImageEntry image;
    image.image = png;
    image.length = static_cast<u32>(png.size());
    image.initialLength = image.length;

    GameGpdWriter writer(*game.gpd);
    game.gpd->CreateImageEntry(&image, imageId);
    game.modified = true;
    return true;
}

} // namespace ProfileEditing
