#ifndef VELOCITY_CORE_PROFILE_GAMERCARD_H
#define VELOCITY_CORE_PROFILE_GAMERCARD_H

// The editable part of a profile's front page: account settings from the
// Account file and gamercard settings from the dashboard GPD.

#include <XboxInternals/Account/Account.h>
#include <XboxInternals/Gpd/DashboardGpd.h>

#include <array>
#include <string>

namespace ProfileEditing
{

// The dashboard accepts at most this many characters in a gamer's bio.
constexpr size_t kMaxBioLength = 499;

struct Gamercard
{
    // Account
    std::wstring gamertag;
    bool liveEnabled = false;
    bool recovering = false;
    bool passcodeEnabled = false;
    std::array<u8, 4> passcode{};
    XboxLiveServiceProvider serviceProvider = LiveDisabled;

    // Dashboard GPD
    std::wstring name;
    std::wstring motto;
    std::wstring location;
    std::wstring bio;
    u32 zone = 0;
    u32 region = 0;
    u32 yearsOnLive = 0;
    float reputation = 0.0f;
};

// Creates the gamercard settings the dashboard GPD lacks, with empty values,
// so they can be written later.
void EnsureGamercardSettings(DashboardGpd &dashboard);

Gamercard ReadGamercard(Account &account, const DashboardGpd &dashboard);

// Writes `card` into the account (in memory until Account::Save) and the
// dashboard GPD. The service provider is only changed to production or
// PartnerNet; any other value leaves the account's provider as it is.
void WriteGamercard(Account &account, DashboardGpd &dashboard, const Gamercard &card);

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_GAMERCARD_H
