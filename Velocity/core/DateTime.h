#pragma once

// Between the FILETIME points in time XboxInternals reads and the QDateTime
// the views show, in local time and to the millisecond (QDateTime's unit).

#include <XboxInternals/FileTime.h>

#include <QDateTime>

#include <chrono>
#include <optional>

inline QDateTime ToQDateTime(XboxInternals::FileTimePoint time)
{
    const auto milliseconds = std::chrono::floor<std::chrono::milliseconds>(time.time_since_epoch());
    return QDateTime::fromMSecsSinceEpoch(milliseconds.count());
}

// No time is an invalid QDateTime.
inline QDateTime ToQDateTime(const std::optional<XboxInternals::FileTimePoint> &time)
{
    return time ? ToQDateTime(*time) : QDateTime();
}

inline XboxInternals::FileTimePoint ToFileTimePoint(const QDateTime &time)
{
    return XboxInternals::FileTimePoint(std::chrono::milliseconds(time.toMSecsSinceEpoch()));
}
