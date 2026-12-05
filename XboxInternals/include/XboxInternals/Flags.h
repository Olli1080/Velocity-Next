#pragma once

// Bit operators for enum class types that hold flags. An enum opts in with
//
//     template <> struct EnableFlags<XexImageFlag> : std::true_type {};
//
// next to its definition. The operators keep the enum type, so a set of flags
// read from a file is stored as the enum, unknown bits included.

#include <XboxInternals/EnumTraits.h>

#include <type_traits>

namespace XboxInternals
{

template <typename E>
struct EnableFlags : std::false_type {};

template <typename E>
concept FlagEnum = std::is_enum_v<E> && EnableFlags<E>::value;

// True if any of the bits in flags is set in value.
template <FlagEnum E>
constexpr bool HasFlag(E value, E flags)
{
    return (ToUnderlying(value) & ToUnderlying(flags)) != 0;
}

template <FlagEnum E>
constexpr E operator|(E a, E b)
{
    return static_cast<E>(XboxInternals::ToUnderlying(a) | XboxInternals::ToUnderlying(b));
}

template <FlagEnum E>
constexpr E operator&(E a, E b)
{
    return static_cast<E>(XboxInternals::ToUnderlying(a) & XboxInternals::ToUnderlying(b));
}

template <FlagEnum E>
constexpr E operator^(E a, E b)
{
    return static_cast<E>(XboxInternals::ToUnderlying(a) ^ XboxInternals::ToUnderlying(b));
}

template <FlagEnum E>
constexpr E operator~(E a)
{
    return static_cast<E>(~XboxInternals::ToUnderlying(a));
}

template <FlagEnum E>
constexpr E &operator|=(E &a, E b)
{
    return a = a | b;
}

template <FlagEnum E>
constexpr E &operator&=(E &a, E b)
{
    return a = a & b;
}

template <FlagEnum E>
constexpr E &operator^=(E &a, E b)
{
    return a = a ^ b;
}

} // namespace XboxInternals
