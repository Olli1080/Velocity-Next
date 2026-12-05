// Internal to XboxInternals: the error the LZX decoder throws.
#pragma once

#include <string>

#include <XboxInternals/Error.h>

namespace XboxInternals
{

namespace XexLzx
{
    [[noreturn]] inline void Throw(const char *message)
    {
        throw XboxInternals::Error(std::string("XEX LZX: ") + message);
    }
}

} // namespace XboxInternals
