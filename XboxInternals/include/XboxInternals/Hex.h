#ifndef XBOXINTERNALS_HEX_H
#define XBOXINTERNALS_HEX_H

// Hex and decimal text for IDs, hashes and numbers, on std::format and
// std::from_chars: strict (no prefix, sign, white space or trailing text),
// range-checked and independent of the locale.

#include <XboxInternals/Types.h>

#include <charconv>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Hex
{

// "4D5307E6"; `digits` pads with zeros.
inline std::string Number(u64 value, int digits = 0)
{
    return std::format("{:0{}X}", value, digits);
}

// "4d5307e6"
inline std::string LowerNumber(u64 value, int digits = 0)
{
    return std::format("{:0{}x}", value, digits);
}

// Two upper-case digits per byte.
inline std::string Bytes(const u8 *bytes, size_t length)
{
    std::string text;
    text.reserve(length * 2);
    for (size_t i = 0; i < length; i++)
        std::format_to(std::back_inserter(text), "{:02X}", bytes[i]);
    return text;
}

// A hex number of 1 to `maxDigits` digits; nothing for anything else.
inline std::optional<u64> ParseNumber(std::string_view text, size_t maxDigits = 16)
{
    if (text.empty() || text.size() > maxDigits)
        return std::nullopt;
    u64 value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if (error != std::errc() || end != text.data() + text.size())
        return std::nullopt;
    return value;
}

// `length` bytes from exactly 2 * length hex digits; nothing for anything else.
inline std::optional<std::vector<u8>> ParseBytes(std::string_view text, size_t length)
{
    if (text.size() != length * 2)
        return std::nullopt;
    std::vector<u8> bytes(length);
    for (size_t i = 0; i < length; i++)
    {
        const std::optional<u64> byte = ParseNumber(text.substr(i * 2, 2), 2);
        if (!byte)
            return std::nullopt;
        bytes[i] = static_cast<u8>(*byte);
    }
    return bytes;
}

// A decimal number up to `maximum`; nothing for anything else.
inline std::optional<u64> ParseDecimal(std::string_view text, u64 maximum = ~0ull)
{
    if (text.empty())
        return std::nullopt;
    u64 value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 10);
    if (error != std::errc() || end != text.data() + text.size() || value > maximum)
        return std::nullopt;
    return value;
}

} // namespace Hex

#endif // XBOXINTERNALS_HEX_H
