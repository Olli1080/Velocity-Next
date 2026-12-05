#pragma once

#include <iostream>
#include <memory>

#include <XboxInternals/IO/FileIO.h>
#include "../Cryptography/XeKeys.h"
#include "../Gpd/XdbfHelpers.h"
#include "../Stfs/StfsConstants.h"

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT Ytgr
{
public:
    Ytgr(std::string filePath);
    Ytgr(FileIO *io);
    ~Ytgr();

    Ytgr(const Ytgr &) = delete;
    Ytgr &operator=(const Ytgr &) = delete;

    u32 magic;
    Version XSignerMinimumVersion;
    u32 structSize;
    FileTimePoint dateAddedToServer;
    u32 contentLength;
    u32 reserved;
    u8 contentHash[0x14];
    u8 rsaSignature[0x100];
    bool valid;

private:
    // set when the file was opened here; io points at it or at the
    // caller's file
    std::unique_ptr<FileIO> ownedIo;
    FileIO *io = nullptr;

    // parse Ytgr header
    void Parse();
};

} // namespace XboxInternals
