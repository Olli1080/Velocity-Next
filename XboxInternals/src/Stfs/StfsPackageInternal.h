#pragma once

// Shared by the StfsPackage source files; not installed.

#include <XboxInternals/Types.h>

namespace XboxInternals
{

namespace StfsInternal
{
// Data blocks one hash table entry covers at each level of the hash tree.
inline constexpr u32 kDataBlocksPerHashTreeLevel[3] = {1, 0xAA, 0x70E4};
}

} // namespace XboxInternals
