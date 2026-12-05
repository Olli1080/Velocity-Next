#ifndef VELOCITY_CORE_PROFILE_AVATARAWARDS_H
#define VELOCITY_CORE_PROFILE_AVATARAWARDS_H

// Avatar award edits on an opened profile: the award in its GPD (inside the
// PEC) and the award counters of the game's title entry in the dashboard GPD.
// Errors from XboxInternals are thrown as XboxInternals::Error.

#include "profile/ProfileTitles.h"

#include <XboxInternals/FileTime.h>

#include <vector>

namespace ProfileEditing
{

// Locks or unlocks award `index` of `game`. Unlocking online also sets the
// unlock time and the game's last-played time to `now`. Setting the state an
// award already has changes nothing.
void SetAvatarAwardState(DashboardGpd &dashboard, AwardTitle &game, size_t index,
        UnlockState state, FileTimePoint now);

// Sets the unlock time of award `index`. Returns false when the time is already
// the stored one.
bool SetAvatarAwardUnlockTime(AwardTitle &game, size_t index, FileTimePoint time);

// Unlocks every award of `game` offline.
void UnlockAllAvatarAwards(DashboardGpd &dashboard, AwardTitle &game);

// Stores `png` as image `imageId` in the game GPD, unless an image with that ID
// is already there. Returns true when it added the image.
bool AddAwardImage(GameTitle &game, u32 imageId, const std::vector<u8> &png);

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_AVATARAWARDS_H
