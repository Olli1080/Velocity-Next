// GPD (XDBF): the same bytes opened as a game, a dashboard and an avatar award GPD.
#include "common.h"

#include <XboxInternals/Gpd/AvatarAwardGpd.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/GameGpd.h>

using namespace XboxInternals;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    // Opening may write (the free memory table is cleaned up), so each type gets fresh bytes.
    Run([&] {
        const std::string path = MemFile(data, size, "gpd");
        GameGpd gpd(path);
        for (AchievementEntry &entry : gpd.achievements)
        {
            ImageEntry image;
            (void)gpd.GetAchievementThumbnail(&entry, &image);
            (void)GameGpd::GetAchievementType(&entry);
        }
    });
    Run([&] {
        const std::string path = MemFile(data, size, "gpd");
        DashboardGpd gpd(path);
        for (TitleEntry &entry : gpd.gamesPlayed)
            (void)DashboardGpd::GetLargeBoxArtURL(&entry);
    });
    Run([&] {
        const std::string path = MemFile(data, size, "gpd");
        AvatarAwardGpd gpd(path);
    });
    return 0;
}
