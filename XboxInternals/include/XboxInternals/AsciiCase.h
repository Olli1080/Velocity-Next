#ifndef XBOXINTERNALS_ASCIICASE_H
#define XBOXINTERNALS_ASCIICASE_H

// Case folding and case-insensitive comparison of file names, IDs and
// extensions. Only a-z and A-Z fold, as in the console's own lookups, and the
// result does not depend on the locale.

#include <algorithm>
#include <string>
#include <string_view>

namespace AsciiCase
{

constexpr char Upper(char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

constexpr char Lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string ToUpper(std::string text)
{
    std::ranges::transform(text, text.begin(), Upper);
    return text;
}

inline std::string ToLower(std::string text)
{
    std::ranges::transform(text, text.begin(), Lower);
    return text;
}

constexpr bool Equal(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, {}, Upper, Upper);
}

constexpr bool StartsWith(std::string_view text, std::string_view prefix)
{
    return text.size() >= prefix.size() && Equal(text.substr(0, prefix.size()), prefix);
}

constexpr bool EndsWith(std::string_view text, std::string_view suffix)
{
    return text.size() >= suffix.size() &&
            Equal(text.substr(text.size() - suffix.size()), suffix);
}

} // namespace AsciiCase

#endif // XBOXINTERNALS_ASCIICASE_H
