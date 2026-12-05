/* Most parts of this class were originally developed by Lander Griffith (https://github.com/landr0id/).
   Much of his code is used throughout this class or very slightly modified */

#pragma once

#include <XboxInternals/Types.h>
#include <XboxInternals/Export.h>

namespace XboxInternals
{

inline constexpr int FAT_SECTOR_SIZE = 0x200;

// The start of the 512-byte sector an offset lies in, and the next sector
// boundary at or after it.
constexpr u64 DownToNearestSector(u64 offset)
{
    return offset & ~static_cast<u64>(0x1FF);
}

constexpr u64 UpToNearestSector(u64 offset)
{
    return (offset + 0x1FF) & ~static_cast<u64>(0x1FF);
}

class XBOXINTERNALSSHARED_EXPORT FATXHelpers
{
};

} // namespace XboxInternals
