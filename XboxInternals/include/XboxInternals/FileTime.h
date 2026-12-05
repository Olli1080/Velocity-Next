#pragma once

// Points in time as GPD, XContent, GDFX and YTGR files store them: a 64-bit
// Windows FILETIME, 100 ns ticks since 1601-01-01 UTC.

#include <XboxInternals/Types.h>

#include <chrono>
#include <optional>
#include <ratio>

// A FILETIME as its two 32-bit halves. The high half comes first here;
// readers fill each half explicitly, so the order is not an on-disk layout.
struct FileTime
{
    u32 highDateTime;
    u32 lowDateTime;
};
static_assert(sizeof(FileTime) == 8, "FileTime must be 8 bytes");

// The FILETIME unit: 100 ns.
using FileTimeTicks = std::chrono::duration<i64, std::ratio<1, 10'000'000>>;

// A point in time with FILETIME precision, counted from 1970 like
// system_clock. 64 bits of 100 ns ticks reach about 29,000 years either way,
// so every valid FILETIME (1601 to 30828) fits; system_clock::time_point
// itself counts nanoseconds on libstdc++ and cannot reach back to 1601.
using FileTimePoint = std::chrono::sys_time<FileTimeTicks>;

namespace XboxInternals
{

// FILETIME 0 (1601) counted in FileTimeTicks from 1970.
inline constexpr u64 FileTimeUnixEpoch = 116'444'736'000'000'000ULL;

// The time a FILETIME holds. Lossless both ways: a value with the top bit
// set (past 30828, not a valid FILETIME) comes back as a date before 1601
// and ToFileTime writes the same bits back.
constexpr FileTimePoint ToTimePoint(FileTime time)
{
    const u64 ticks = (static_cast<u64>(time.highDateTime) << 32) | time.lowDateTime;
    return FileTimePoint(FileTimeTicks(static_cast<i64>(ticks - FileTimeUnixEpoch)));
}

constexpr FileTime ToFileTime(FileTimePoint time)
{
    const u64 ticks = static_cast<u64>(time.time_since_epoch().count()) + FileTimeUnixEpoch;
    return { static_cast<u32>(ticks >> 32), static_cast<u32>(ticks) };     // the two halves
}

// GPDs store FILETIME 0 for "no time": an achievement or award unlocked
// offline, a game never played.
constexpr std::optional<FileTimePoint> ToOptionalTimePoint(FileTime time)
{
    if (time.highDateTime == 0 && time.lowDateTime == 0)
        return std::nullopt;
    return ToTimePoint(time);
}

constexpr FileTime ToFileTime(const std::optional<FileTimePoint> &time)
{
    return time ? ToFileTime(*time) : FileTime{ 0, 0 };
}

// The current time, in FILETIME precision.
inline FileTimePoint FileTimeNow()
{
    return std::chrono::floor<FileTimeTicks>(std::chrono::system_clock::now());
}

} // namespace XboxInternals
