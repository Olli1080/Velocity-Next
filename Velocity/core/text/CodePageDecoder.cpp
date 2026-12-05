#include "text/CodePageDecoder.h"

#include <QFile>
#include <QtGlobal>

namespace Velocity::TextEncoding {

namespace {

// A code page's double-byte pairs as a dense lead x trail rectangle of UTF-16
// code units; 0 marks an unmapped pair. See tools/codepage_grid.py.
class Grid {
public:
    explicit Grid(const QString &resource)
    {
        QFile file(resource);
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning("Code page table %s is missing", qPrintable(resource));
            return;
        }

        const QByteArray data = file.readAll();
        if (data.size() < 8 || !data.startsWith("VCPG")) {
            qWarning("Code page table %s is not a VCPG grid", qPrintable(resource));
            return;
        }

        const auto byte = [&data](qsizetype index) { return static_cast<quint8>(data[index]); };
        leadMin_ = byte(4);
        leadMax_ = byte(5);
        trailMin_ = byte(6);
        trailMax_ = byte(7);

        const qsizetype cells = (qsizetype(leadMax_) - leadMin_ + 1) * (qsizetype(trailMax_) - trailMin_ + 1);
        if (leadMax_ < leadMin_ || trailMax_ < trailMin_ || data.size() != 8 + cells * 2) {
            qWarning("Code page table %s has the wrong size", qPrintable(resource));
            return;
        }

        cells_.resize(cells);
        for (qsizetype i = 0; i < cells; ++i)
            cells_[i] = char16_t(byte(8 + i * 2) | (byte(9 + i * 2) << 8));
    }

    // The UTF-16 code unit of the pair, or 0 if it is not mapped.
    char16_t at(quint8 lead, quint8 trail) const
    {
        if (cells_.isEmpty() || lead < leadMin_ || lead > leadMax_ ||
            trail < trailMin_ || trail > trailMax_)
            return 0;
        return cells_[(lead - leadMin_) * (trailMax_ - trailMin_ + 1) + (trail - trailMin_)];
    }

private:
    quint8 leadMin_ = 1;
    quint8 leadMax_ = 0;
    quint8 trailMin_ = 1;
    quint8 trailMax_ = 0;
    QList<char16_t> cells_;
};

const Grid &GridFor(CodePage codePage)
{
    // Loaded on first use; function-local statics are initialized thread-safely.
    switch (codePage) {
    case CodePage::Cp932: { static const Grid grid(QStringLiteral(":/codepages/cp932.bin")); return grid; }
    case CodePage::Cp936: { static const Grid grid(QStringLiteral(":/codepages/cp936.bin")); return grid; }
    case CodePage::Cp949: { static const Grid grid(QStringLiteral(":/codepages/cp949.bin")); return grid; }
    case CodePage::Cp950: break;
    }
    static const Grid grid(QStringLiteral(":/codepages/cp950.bin"));
    return grid;
}

bool IsLeadByte(CodePage codePage, quint8 byte)
{
    switch (codePage) {
    case CodePage::Cp932:
        return (byte >= 0x81 && byte <= 0x9F) || (byte >= 0xE0 && byte <= 0xEF) ||
               (byte >= 0xFA && byte <= 0xFC);
    case CodePage::Cp936:
        return byte >= 0x81 && byte <= 0xFE;
    case CodePage::Cp949:
        return byte >= 0xA1 && byte <= 0xFE;
    case CodePage::Cp950:
        return byte >= 0xA1 && byte <= 0xF9;
    }
    return false;
}

} // namespace

QString CodePageDecoder::decode(const QByteArray &data) const
{
    const Grid &grid = GridFor(codePage_);

    QString result;
    result.reserve(data.size());

    const auto *bytes = reinterpret_cast<const quint8 *>(data.constData());
    const qsizetype size = data.size();

    for (qsizetype i = 0; i < size;) {
        const quint8 byte = bytes[i];

        if (byte < 0x80) {
            result.append(QChar(byte));
            ++i;
            continue;
        }

        // Shift-JIS keeps half-width katakana in single bytes.
        if (codePage_ == CodePage::Cp932 && byte >= 0xA1 && byte <= 0xDF) {
            result.append(QChar(0xFF61 + (byte - 0xA1)));
            ++i;
            continue;
        }

        if (!IsLeadByte(codePage_, byte)) {
            result.append(QChar::ReplacementCharacter);
            ++i;
            continue;
        }

        if (i + 1 >= size) {
            result.append(QChar::ReplacementCharacter); // lead byte at the end
            break;
        }

        // The pair is consumed even when it is not mapped.
        const char16_t unicode = grid.at(byte, bytes[i + 1]);
        result.append(unicode != 0 ? QChar(unicode) : QChar(QChar::ReplacementCharacter));
        i += 2;
    }

    return result;
}

} // namespace Velocity::TextEncoding
