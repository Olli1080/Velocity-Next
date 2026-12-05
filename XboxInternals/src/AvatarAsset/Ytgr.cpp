#include <XboxInternals/Error.h>
#include <XboxInternals/AvatarAsset/Ytgr.h>

#include <botan/hash.h>

#include <cstring>

namespace XboxInternals
{

Ytgr::Ytgr(std::string filePath) : ownedIo(std::make_unique<FileIO>(filePath)),
    io(ownedIo.get())
{
    Parse();
}

Ytgr::Ytgr(FileIO *io) : io(io)
{
    Parse();
}

Ytgr::~Ytgr() = default;

void Ytgr::Parse()
{
    io->SetPosition(0);

    // verify the magic
    magic = io->ReadDword();
    if (magic != 0x59544752)
        throw XboxInternals::Error("Ytgr: Invalid magic.");

    // read the version
    io->SetEndian(EndianType::Little);
    u32 tempV = io->ReadDword();
    XSignerMinimumVersion.major = static_cast<u16>(tempV >> 28);     // top 4 bits
    XSignerMinimumVersion.minor = static_cast<u16>((tempV >> 24) & 0xF);
    XSignerMinimumVersion.build = static_cast<u16>((tempV >> 8) & 0xFFFF);
    XSignerMinimumVersion.revision = static_cast<u16>(tempV & 0xFF);

    structSize = io->ReadDword();
    if (structSize != 0x130)
        throw XboxInternals::Error("Ytgr: Invalid struct size.");

    // parse the timestamp
    FileTime fileTime;
    fileTime.lowDateTime = io->ReadDword();
    fileTime.highDateTime = io->ReadDword();
    dateAddedToServer = XboxInternals::ToTimePoint(fileTime);

    contentLength = io->ReadDword();
    reserved = io->ReadDword();
    io->ReadBytes(contentHash, 0x14);
    io->ReadBytes(rsaSignature, 0x100);

    // verify the signature
    u8 message[0x30];
    io->SetPosition(0);
    io->ReadBytes(message, 0x30);
    valid = XeKeys::VerifyRSASignature(XeKeysRsaKeys::LIVE, message, 0x30, rsaSignature) ||
            XeKeys::VerifyRSASignature(XeKeysRsaKeys::Unknown, message, 0x30, rsaSignature);

    // verify the hash
    u8 block[0x1000];
    u8 calculatedHash[0x14];
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");

    io->SetPosition(0x130);
    u32 tempLen = contentLength;

    while (tempLen >= 0x1000)
    {
        io->ReadBytes(block, 0x1000);
        sha1->update(block, 0x1000);
        tempLen -= 0x1000;
    }
    if (tempLen != 0)
    {
        io->ReadBytes(block, tempLen);
        sha1->update(block, tempLen);
    }

    sha1->final(calculatedHash);

    // make sure both the signature and hash are valid
    valid = valid && !memcmp(contentHash, calculatedHash, 0x14);
}

} // namespace XboxInternals
