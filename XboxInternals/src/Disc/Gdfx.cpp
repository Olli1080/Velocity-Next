#include <XboxInternals/Error.h>
#include <XboxInternals/Disc/Gdfx.h>
#include <cstring>

namespace XboxInternals
{

void GdfxReadHeader(BaseIO *io, GdfxHeader *header)
{
    // make sure that the byte order is little endian
    io->SetEndian(EndianType::Little);

    // verify the magic
    io->ReadBytes(reinterpret_cast<u8*>(header->magic), 0x14);
    if (memcmp(header->magic, "MICROSOFT*XBOX*MEDIA", 0x14) != 0)
        throw XboxInternals::Error("GDFX: Invalid header magic\n");

    // read the rest of the header
    header->rootSector = io->ReadDword();
    header->rootSize = io->ReadDword();
    header->creationTime.lowDateTime = io->ReadDword();
    header->creationTime.highDateTime = io->ReadDword();
}

bool GdfxReadFileEntry(BaseIO *io, GdfxFileEntry *entry)
{
    // everything's little endian, so let's be safe
    io->SetEndian(EndianType::Little);

    // check to see if we're at the end
    u32 nextBytes = io->ReadDword();
    if (nextBytes == 0xFFFFFFFF)
        return false;

    // parse the entry
    entry->unknown = nextBytes;
    entry->sector = io->ReadDword();
    entry->size = io->ReadDword();
    entry->attributes = static_cast<GdfxDirentAttributes>(io->ReadByte());
    entry->nameLen = io->ReadByte();

    // GDF names are opaque bytes; ReadString would truncate at an embedded NUL.
    entry->name.resize(entry->nameLen);
    if (entry->nameLen != 0)
        io->ReadBytes(reinterpret_cast<u8 *>(&entry->name[0]), entry->nameLen);

    return true;
}

void GdfxWriteFileEntry(BaseIO *io, GdfxFileEntry *entry)
{
    // everything's little endian, so let's be safe
    io->SetEndian(EndianType::Little);

    // Write the entry
    io->Write(entry->unknown);
    io->Write(entry->sector);
    io->Write(entry->size);
    io->Write(XboxInternals::ToUnderlying(entry->attributes));
    io->Write(entry->nameLen);
    io->Write(entry->name);
}

int DirectoryFirstCompareGdfxEntries(const GdfxFileEntry &a, const GdfxFileEntry &b)
{
    // Compare so directories come first
    const bool aDirectory = XboxInternals::HasFlag(a.attributes, GdfxDirentAttributes::Directory);
    const bool bDirectory = XboxInternals::HasFlag(b.attributes, GdfxDirentAttributes::Directory);

    return aDirectory && !bDirectory;
}

} // namespace XboxInternals
