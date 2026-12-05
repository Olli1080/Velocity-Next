#ifndef VELOCITY_CORE_PACKAGE_TEXTDECODING_H
#define VELOCITY_CORE_PACKAGE_TEXTDECODING_H

#include <QByteArray>
#include <QString>

namespace PackageEditing
{

// Text from a package: a UTF-8 or UTF-16 byte order mark decides the
// encoding; without one the text is read as UTF-8, or as Latin-1 if it isn't
// valid UTF-8 (Windows-1252 files saved on a PC).
QString DecodeText(const QByteArray &data);

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_TEXTDECODING_H
