// Internal to XboxInternals: the error the LZX decoder throws.
#pragma once

#include <string>

namespace XexLzx
{
    [[noreturn]] inline void Throw(const char *message)
    {
        throw std::string("XEX LZX: ") + message;
    }
}
