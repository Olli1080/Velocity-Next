#ifndef XEXZEROBASEDCOMPRESSIONIO_H
#define XEXZEROBASEDCOMPRESSIONIO_H

#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/IO/XexBaseIO.h>

class Xex;

class XexZeroBasedCompressionIO : public XexBaseIO
{
public:
    XexZeroBasedCompressionIO(BaseIO *io, Xex *xex);

    void ReadBytes(u8 *outBuffer, u32 readLength) override;

    void WriteBytes(u8 *buffer, u32 len) override;

    u64 Length() override;
};

#endif // XEXZEROBASEDCOMPRESSIONIO_H
