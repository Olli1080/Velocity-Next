#pragma once

#include <XboxInternals/Error.h>

#include <string>
#include <utility>

namespace XboxInternals
{

// Converts value to the narrower integer type To, or throws
// XboxInternals::Error ("<what> is out of range.") if it does not fit. Use it
// where a value meets a fixed-width field of a file format: a silent
// truncation there writes a corrupt entry or reads the wrong data.
template <typename To, typename From>
constexpr To Narrow(From value, const char *what)
{
    if (!std::in_range<To>(value))
        throw Error(std::string(what) + " is out of range.");
    return static_cast<To>(value);
}

} // namespace XboxInternals
