#include "profile/ProfileTitles.h"

using namespace XboxInternals;

namespace ProfileEditing
{

UnlockState StateFromFlags(AchievementFlags flags)
{
    if (XboxInternals::HasFlag(flags, AchievementFlags::UnlockedOnline))
        return UnlockState::UnlockedOnline;
    if (XboxInternals::HasFlag(flags, AchievementFlags::Unlocked))
        return UnlockState::UnlockedOffline;
    return UnlockState::Locked;
}

const char *StateName(UnlockState state)
{
    switch (state)
    {
        case UnlockState::UnlockedOnline:
            return "Unlocked Online";
        case UnlockState::UnlockedOffline:
            return "Unlocked Offline";
        case UnlockState::Locked:
            break;
    }
    return "Locked";
}

namespace
{
    template <typename T>
    T *At(std::vector<T> &items, int index)
    {
        if (index < 0 || static_cast<size_t>(index) >= items.size())
            return nullptr;
        return &items[static_cast<size_t>(index)];
    }
}

GameTitle *ProfileTitles::game(int index)
{
    return At(games, index);
}

AwardTitle *ProfileTitles::awardGame(int index)
{
    return At(awardGames, index);
}

GameTitle *ProfileTitles::gameByTitleId(u32 titleId)
{
    for (GameTitle &candidate : games)
        if (candidate.title != nullptr && candidate.title->titleID == titleId)
            return &candidate;
    return nullptr;
}

GameGpdWriter::GameGpdWriter(GameGpd &gpd) : gpd(gpd)
{
    gpd.StartWriting();
}

GameGpdWriter::~GameGpdWriter()
{
    try
    {
        gpd.StopWriting();
    }
    catch (...)
    {
        // Closing a file must not throw out of a destructor; the write that
        // matters has either completed or already thrown.
    }
}

} // namespace ProfileEditing
