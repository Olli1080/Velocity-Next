#pragma once

#include <XboxInternals/Types.h>

#include <initializer_list>
#include <type_traits>
#include <utility>

namespace XboxInternals
{

// Enums read from files specialize this next to their definition. ReadEnum()
// uses it, so a raw value can never be turned into an unchecked enumerator.
template <typename E>
struct EnumTraits;

// The value of an enumerator as a number (std::to_underlying from C++23).
template <typename E>
    requires std::is_enum_v<E>
constexpr std::underlying_type_t<E> ToUnderlying(E value)
{
    return static_cast<std::underlying_type_t<E>>(value);
}

// True if a raw value read from a file lies between two enumerators
// (inclusive), compared as numbers whatever the enum's underlying type.
template <typename E>
    requires std::is_enum_v<E>
constexpr bool RawInRange(u64 raw, E first, E last)
{
    using U = std::underlying_type_t<E>;
    return std::cmp_greater_equal(raw, static_cast<U>(first)) && std::cmp_less_equal(raw, static_cast<U>(last));
}

// The enumerator a raw value read from a file stands for if it is one of
// known, fallback otherwise.
template <typename E>
    requires std::is_enum_v<E>
constexpr E RawOneOf(u64 raw, std::initializer_list<E> known, E fallback)
{
    for (const E value : known)
    {
        if (std::cmp_equal(raw, static_cast<std::underlying_type_t<E>>(value)))
            return value;
    }
    return fallback;
}

} // namespace XboxInternals
