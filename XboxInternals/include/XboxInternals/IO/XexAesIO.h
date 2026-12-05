#pragma once

#include <XboxInternals/IO/BaseIO.h>
#include <XboxInternals/IO/XexBaseIO.h>
#include <XboxInternals/Xex/XexDefinitions.h>

#include <memory>

namespace Botan { class BlockCipher; }

namespace XboxInternals
{

class Xex;

// Only a pointer is stored here; XexAesIO.cpp includes Botan's header and
// defines the destructor, so users of this header need no Botan include path.

class XexAesIO : public XexBaseIO
{
public:
    XexAesIO(BaseIO *io, Xex *xex, const u8 *key);
    ~XexAesIO();

    void ReadBytes(u8 *outBuffer, u32 readLength) override;

    void WriteBytes(u8 *buffer, u32 len) override;

    u64 Length() override;

private:
    u8 curIV[XEX_AES_BLOCK_SIZE];
    u8 curDecryptedBlock[XEX_AES_BLOCK_SIZE];
    u64 curAesBlockAddress;
    std::unique_ptr<Botan::BlockCipher> aes;

    void AesCbcDecrypt(const u8 *bufferEnc);
};

} // namespace XboxInternals
