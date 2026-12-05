#pragma once

#include <XboxInternals/IO/BaseIO.h>

#include <ios>

namespace XboxInternals
{

class Xex;

inline constexpr int XEX_NULL_BUFFER_SIZE = 0x10000;

// Abstract class containing the operations common to all XexIOs
class XexBaseIO : public BaseIO
{
public:
    XexBaseIO(BaseIO *io, Xex *xex);

    void SetPosition(u64 offset, std::ios_base::seekdir dir) override;

    u64 GetPosition() override;

    void Flush() override;

    void Close() override;

protected:
    BaseIO *io;
    Xex *xex;
    u64 position;
};

} // namespace XboxInternals
