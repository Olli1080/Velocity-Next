#pragma once

#include <QByteArray>
#include <QString>

namespace Velocity::TextEncoding {

// The double-byte Windows code pages Xbox 360 text files use.
enum class CodePage {
    Cp932,  // Shift-JIS (Japanese)
    Cp936,  // GBK (Simplified Chinese)
    Cp949,  // Unified Hangul Code (Korean)
    Cp950,  // Big5 (Traditional Chinese)
};

// Decodes text in one of the code pages. Bytes below 0x80 are ASCII; a lead
// byte takes the next byte as its trail byte, and the pair is looked up in the
// code page's grid (core/text/codepages, built by tools/codepage_grid.py).
// An unmapped pair, a stray byte or a lead byte at the end becomes U+FFFD.
// Stateless and safe to use from several threads.
class CodePageDecoder {
public:
    explicit CodePageDecoder(CodePage codePage) : codePage_(codePage) {}

    [[nodiscard]] QString decode(const QByteArray &data) const;

private:
    CodePage codePage_;
};

} // namespace Velocity::TextEncoding
