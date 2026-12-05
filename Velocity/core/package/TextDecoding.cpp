#include "package/TextDecoding.h"

#include <QStringDecoder>

namespace PackageEditing
{

QString DecodeText(const QByteArray &data)
{
    const auto starts = [&data](std::initializer_list<unsigned char> bom)
    {
        if (data.size() < static_cast<qsizetype>(bom.size()))
            return false;
        qsizetype i = 0;
        for (unsigned char byte : bom)
            if (static_cast<unsigned char>(data[i++]) != byte)
                return false;
        return true;
    };

    if (starts({0xEF, 0xBB, 0xBF}))
        return QStringDecoder(QStringDecoder::Utf8)(data.mid(3));
    if (starts({0xFF, 0xFE}))
        return QStringDecoder(QStringDecoder::Utf16LE)(data.mid(2));
    if (starts({0xFE, 0xFF}))
        return QStringDecoder(QStringDecoder::Utf16BE)(data.mid(2));

    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(data);
    if (!utf8.hasError())
        return text;
    return QStringDecoder(QStringDecoder::Latin1)(data);
}

} // namespace PackageEditing
