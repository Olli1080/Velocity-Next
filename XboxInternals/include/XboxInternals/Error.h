#pragma once

#include <XboxInternals/Export.h>

#include <stdexcept>

#if defined(_MSC_VER)
#pragma warning(push)
// std::runtime_error is not exported from the C++ runtime; the class only adds
// constructors, so a DLL build shares nothing a client could disagree on.
#pragma warning(disable : 4275)
#endif

namespace XboxInternals
{

// An error thrown on purpose, with a message meant for the user: a damaged or
// unsupported file, a missing entry, an I/O failure. Velocity throws it for the
// same kind of error. Any other std::exception reaching a handler is a bug or a
// resource problem and is reported as unexpected.
//
// Exported so its type information is shared with the library's clients; a
// hidden copy per module could not be caught across the library boundary.
class XBOXINTERNALS_EXPORT Error : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

} // namespace XboxInternals

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
