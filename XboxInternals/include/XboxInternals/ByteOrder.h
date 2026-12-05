#ifndef XBOXINTERNALS_BYTEORDER_H
#define XBOXINTERNALS_BYTEORDER_H

// Byte order of integers. The console stores them big-endian; BaseIO and the
// package code swap them for a little-endian host and do not run on any other.

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>

static_assert(std::endian::native == std::endian::little,
        "XboxInternals converts between big-endian files and a little-endian host");

namespace ByteOrder
{

// The value with its bytes in reverse order (std::byteswap from C++23).
template <std::integral T>
constexpr T Swap(T value)
{
    auto bytes = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    std::ranges::reverse(bytes);
    return std::bit_cast<T>(bytes);
}

} // namespace ByteOrder

#endif // XBOXINTERNALS_BYTEORDER_H
