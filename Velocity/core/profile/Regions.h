#pragma once

#include <XboxInternals/Types.h>

#include <span>

namespace ProfileEditing
{

// A gamercard region: its name and the value stored in the dashboard GPD.
struct RegionName
{
    const char *name;
    u32 value;
};

// Every region the profile editor offers, sorted by name.
std::span<const RegionName> GamercardRegions();

// The position of `value` in GamercardRegions(), or -1.
int RegionIndex(u32 value);

} // namespace ProfileEditing
