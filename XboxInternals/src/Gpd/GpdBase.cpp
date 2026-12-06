#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Narrow.h>
#include <string>
#include <utility>
#include <bit>

namespace XboxInternals
{

namespace
{
    // The lengths come from the file; checking them first keeps a corrupt one
    // from allocating up to 4 GiB before the read fails.
    void CheckFitsInFile(BaseIO &io, u64 address, u64 length, const char *what)
    {
        const u64 fileLength = io.Length();
        if (address > fileLength || length > fileLength - address)
            throw XboxInternals::Error(std::string("Xdbf: ") + what + " extends past the end of the file.\n");
    }
}

GpdBase::GpdBase(std::shared_ptr<FileIO> io) : io(std::move(io))
{
    xdbf = std::make_unique<Xdbf>(this->io);
    init();
}

GpdBase::GpdBase(std::string path) : GpdBase(std::make_shared<FileIO>(path))
{
}

void GpdBase::init()
{
    // read all the images
    for (u32 i = 0; i < xdbf->images.size(); i++)
    {
        // set up the information
        ImageEntry image;
        image.entry = xdbf->images.at(i);
        image.initialLength = image.entry.length;
        image.length = image.entry.length;
        const u32 address = xdbf->GetRealAddress(image.entry.addressSpecifier);
        CheckFitsInFile(*io, address, image.length, "An image entry");
        image.image.resize(image.length);

        // read in the image
        if (image.length > 0)
        {
            io->SetPosition(address);
            io->ReadBytes(image.image.data(), image.length);
        }

        image.length = static_cast<u32>(image.image.size());

        // add the image to the vector
        images.push_back(image);
    }

    // read all the settings
    for (u32 i = 0; i < xdbf->settings.entries.size(); i++)
        settings.push_back(readSettingEntry(xdbf->settings.entries.at(i)));

    // read all the strings
    for (u32 i = 0; i < xdbf->strings.size(); i++)
    {
        // read in the string entry
        StringEntry entry;
        entry.entry = xdbf->strings.at(i);
        entry.ws = readStringEntry(entry.entry);
        // read from an entry whose length is a u32, so it fits one
        entry.initialLength = static_cast<u32>(entry.ws.length());

        // add the entry to the vector
        strings.push_back(entry);
    }
}

std::wstring GpdBase::readStringEntry(XdbfEntry entry)
{
    // ensure that the entry is a string entry
    if (entry.type != EntryType::String)
        throw XboxInternals::Error("Xdbf: Error reading string entry. Specified entry isn't a string.\n");

    // seek to the entry's position
    io->SetPosition(xdbf->GetRealAddress(entry.addressSpecifier));

    // read the string
    return io->ReadWString(entry.length / 2);
}

SettingEntry GpdBase::readSettingEntry(XdbfEntry entry)
{
    // ensure the entry is a setting entry
    if (entry.type != EntryType::Setting)
        throw XboxInternals::Error("Xdbf: Error reading setting entry. The entry specified isn't a setting.\n");

    SettingEntry toReturn;
    toReturn.entry = entry;

    // seek to the position of the setting entry, skip past the id
    u32 entryAddr = xdbf->GetRealAddress(entry.addressSpecifier);
    io->SetPosition(entryAddr + 8);

    // read the setting entry type
    toReturn.type = io->ReadEnum<SettingEntryType>(1);
    if (toReturn.type == SettingEntryType::Unknown)
        throw XboxInternals::Error("Xdbf: Error reading setting entry. Invalid setting entry type.\n");

    // skip past the nonsense
    io->SetPosition(entryAddr + 0x10);

    switch (toReturn.type)
    {
            default: break;
        case SettingEntryType::Context:
            io->SetPosition(entryAddr);

            CheckFitsInFile(*io, entryAddr, entry.length, "A context setting");
            toReturn.binaryData.resize(entry.length);
            io->ReadBytes(toReturn.binaryData.data(), entry.length);
            break;
        case SettingEntryType::Int32:
            toReturn.int32 = io->ReadInt32();
            break;
        case SettingEntryType::Int64:
            toReturn.int64 = io->ReadInt64();
            break;
        case SettingEntryType::Double:
        {
            toReturn.doubleData = io->ReadDouble();
            break;
        }
        case SettingEntryType::UnicodeString:
        {
            u32 strLen = io->ReadDword();
            io->SetPosition(entryAddr + 0x18);
            toReturn.str = io->ReadWString(strLen);
            break;
        }
        case SettingEntryType::Float:
        {
            toReturn.floatData = io->ReadFloat();
            break;
        }
        case SettingEntryType::Binary:
        {
            const u32 size = io->ReadDword();
            CheckFitsInFile(*io, u64{entryAddr} + 0x18, size, "A binary setting");
            toReturn.binaryData.resize(size);
            io->SetPosition(entryAddr + 0x18);
            if (!toReturn.binaryData.empty())
                io->ReadBytes(toReturn.binaryData.data(), static_cast<u32>(toReturn.binaryData.size()));
            break;
        }
        case SettingEntryType::TimeStamp:
        {
            FileTime time = { io->ReadDword(), io->ReadDword() };
            toReturn.timeStamp = XboxInternals::ToTimePoint(time);
            break;
        }
    }

    return toReturn;
}

void GpdBase::DeleteSettingEntry(SettingEntry setting)
{
    // remove the entry from the list
    bool found = false;
    for (u32 i = 0; i < settings.size(); i++)
    {
        if (settings.at(i).entry.id == setting.entry.id)
        {
            settings.erase(settings.begin() + i);
            found = true;
            break;
        }
    }
    if (!found)
        throw XboxInternals::Error("Gpd: Error deleting setting entry. Setting doesn't exist.\n");

    // delete the entry from the file
    xdbf->DeleteEntry(setting.entry);
}

void GpdBase::DeleteImageEntry(ImageEntry image)
{
    // remove the entry from the list
    bool found = false;
    for (u32 i = 0 ; i < images.size(); i++)
    {
        if (images.at(i).entry.id == image.entry.id)
        {
            images.erase(images.begin() + i);
            found = true;
            break;
        }
    }
    if (!found)
        throw XboxInternals::Error("Gpd: Error deleting image entry. Image doesn't exist.\n");

    // delete the entry from the file
    xdbf->DeleteEntry(image.entry);
}

void GpdBase::CreateSettingEntry(SettingEntry *setting, u64 entryID)
{
    u32 entryLen = 0;
    switch (setting->type)
    {
        case SettingEntryType::Context:
            entryLen = XboxInternals::Narrow<u32>(setting->binaryData.size(), "GPD: The setting length");
            break;
        case SettingEntryType::Int32:
        case SettingEntryType::Float:
        case SettingEntryType::Int64:
        case SettingEntryType::Double:
        case SettingEntryType::TimeStamp:
            entryLen = 0x18;
            break;
        case SettingEntryType::UnicodeString:
            entryLen = XdbfHelpers::EntryLength(0x18, {setting->str});
            break;
        case SettingEntryType::Binary:
            entryLen = XboxInternals::Narrow<u32>(u64{0x18} + setting->binaryData.size(), "GPD: The setting length");
            break;
        default:
            throw XboxInternals::Error("Gpd: Error creating setting entry. Invalid setting entry type.\n");
    }

    // create the xdbf entry
    setting->entry = xdbf->CreateEntry(EntryType::Setting, entryID, entryLen);

    // add the new setting entry to the list
    settings.push_back(*setting);

    // Write the setting; the write may reallocate the entry
    WriteSettingEntry(settings.back());
    *setting = settings.back();
}

void GpdBase::CreateImageEntry(ImageEntry *image, u64 entryID)
{
    image->length = static_cast<u32>(image->image.size());
    // create Xdbf entry
    image->initialLength = image->length;
    image->entry = xdbf->CreateEntry(EntryType::Image, entryID, image->length);

    // add the new entry to the list
    images.push_back(*image);

    // Write the image
    WriteImageEntry(*image);
}

void GpdBase::WriteSettingEntry(SettingEntry &setting)
{
    // get the address of the entry in the file
    u32 entryAddr = xdbf->GetRealAddress(setting.entry.addressSpecifier);

    // Write the setting entry header
    io->SetPosition(entryAddr);
    io->Write(static_cast<u32>(setting.entry.id));
    io->SetPosition(entryAddr + 8);
    io->Write(static_cast<u8>(setting.type));

    io->SetPosition(entryAddr + 0x10);
    io->Flush();

    // Write setting
    switch (setting.type)
    {
            default: break;
        case SettingEntryType::Context:
        {
            const u32 binaryLength = XboxInternals::Narrow<u32>(setting.binaryData.size(), "GPD: The setting length");
            if (setting.entry.length != binaryLength)
            {
                // adjust the memory if the length changed
                xdbf->DeallocateMemory(xdbf->GetRealAddress(setting.entry.addressSpecifier), setting.entry.length);
                setting.entry.length = binaryLength;
                entryAddr = xdbf->AllocateMemory(setting.entry.length);
                setting.entry.addressSpecifier = xdbf->GetSpecifier(entryAddr);
            }
            io->SetPosition(entryAddr);
            if (!setting.binaryData.empty())
                io->Write(setting.binaryData.data(), binaryLength);
            break;
        }
        case SettingEntryType::Int32:
            io->Write(static_cast<u32>(setting.int32));
            break;
        case SettingEntryType::Float:
            io->Write(std::bit_cast<u32>(setting.floatData));
            break;
        case SettingEntryType::Int64:
            io->Write(static_cast<u64>(setting.int64));
            break;
        case SettingEntryType::Double:
            io->Write(std::bit_cast<u64>(setting.doubleData));
            break;
        case SettingEntryType::TimeStamp:
        {
            const FileTime time = XboxInternals::ToFileTime(setting.timeStamp);
            io->Write(time.highDateTime);
            io->Write(time.lowDateTime);
            break;
        }
        case SettingEntryType::UnicodeString:
        {
            u32 calculatedLength = XdbfHelpers::EntryLength(0x18, {setting.str});
            if (setting.entry.length != calculatedLength)
            {
                // adjust the memory if the length changed
                xdbf->DeallocateMemory(xdbf->GetRealAddress(setting.entry.addressSpecifier), setting.entry.length);
                setting.entry.length = calculatedLength;
                entryAddr = xdbf->AllocateMemory(setting.entry.length);
                setting.entry.addressSpecifier = xdbf->GetSpecifier(entryAddr);

                io->SetPosition(entryAddr);
                io->Write(static_cast<u32>(setting.entry.id));
                io->Write(u32{0});
                io->Write(static_cast<u8>(setting.type));
                io->SetPosition(entryAddr + 0x10);
            }
            io->Write(XdbfHelpers::StringBytes(setting.str));
            io->Write(u32{0});
            io->Write(setting.str);
            break;
        }
        case SettingEntryType::Binary:
        {
            const u32 dataLength = XboxInternals::Narrow<u32>(setting.binaryData.size(), "GPD: The setting length");
            u32 calculatedLength = XboxInternals::Narrow<u32>(u64{0x18} + dataLength, "GPD: The setting length");
            if (setting.entry.length != calculatedLength)
            {
                // adjust the memory if the length changed
                xdbf->DeallocateMemory(xdbf->GetRealAddress(setting.entry.addressSpecifier), setting.entry.length);
                setting.entry.length = calculatedLength;
                entryAddr = xdbf->AllocateMemory(setting.entry.length);
                setting.entry.addressSpecifier = xdbf->GetSpecifier(entryAddr);

                io->SetPosition(entryAddr);
                io->Write(static_cast<u32>(setting.entry.id));
                io->SetPosition(entryAddr + 8);
                io->Write(static_cast<u8>(setting.type));
                io->SetPosition(entryAddr + 0x10);
            }
            io->Write(dataLength);
            io->Write(u32{0});
            if (!setting.binaryData.empty())
                io->Write(setting.binaryData.data(), dataLength);
            break;
        }
    }

    if (setting.entry.id != SettingIDs::GamercardTitleAchievementsEarned &&
            setting.entry.id != SettingIDs::GamercardTitleCredEarned && setting.entry.id != SettingIDs::GamercardCred &&
            setting.entry.id != SettingIDs::GamercardAchievementsEarned)
        xdbf->UpdateEntry(&setting.entry);

    // Callers may pass a copy; keep the stored entry in step when the write
    // reallocated it, so a later delete does not free the old region twice.
    for (SettingEntry &stored : settings)
        if (&stored != &setting && stored.entry.id == setting.entry.id)
            stored = setting;

    io->Flush();
}

void GpdBase::WriteImageEntry(ImageEntry image)
{
    const u32 dataLength = static_cast<u32>(image.image.size());

    // allocate memory if needed
    if (image.length != image.initialLength || image.length != dataLength)
    {
        xdbf->DeallocateMemory(xdbf->GetRealAddress(image.entry.addressSpecifier), image.entry.length);
        image.entry.length = dataLength;
        image.entry.addressSpecifier = xdbf->GetSpecifier(xdbf->AllocateMemory(image.entry.length));
        image.length = dataLength;
    }

    // Write the image
    io->SetPosition(xdbf->GetRealAddress(image.entry.addressSpecifier));
    if (!image.image.empty())
        io->Write(image.image.data(), dataLength);
}

void GpdBase::Close()
{
    if (io)
        io->Close();
}

void GpdBase::Clean()
{
    xdbf->Clean();
    io = xdbf->io;
}

SettingEntry GpdBase::GetSetting(u64 id)
{
    for (u32 i = 0; i < settings.size(); i++)
        if (settings.at(i).entry.id == id)
            return settings.at(i);
    return SettingEntry();
}

} // namespace XboxInternals
