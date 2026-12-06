#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/Xdbf.h>
#include <XboxInternals/Narrow.h>
#include <XboxInternals/Utils.h>
#include <algorithm>
#include <filesystem>
#include <random>
#include <utility>

namespace XboxInternals
{

namespace
{
    // An entry's data has to lie in the file. Every reader and Clean() take
    // the length as it is, so a corrupt one allocated up to 4 GiB; the sum is
    // in 64 bits because GetRealAddress() wraps a huge specifier into the header.
    void CheckEntryExtent(const XdbfHeader &header, u64 fileLength, const XdbfEntry &entry)
    {
        const u64 dataStart = u64{header.entryTableLength} * 0x12 + u64{header.freeMemTableLength} * 8 + 0x18;
        const u64 address = dataStart + entry.addressSpecifier;
        if (address > fileLength || entry.length > fileLength - address)
            throw XboxInternals::Error("Xdbf: An entry extends past the end of the file.\n");
    }
}

Xdbf::Xdbf(const std::string &gpdPath) : Xdbf(std::make_shared<FileIO>(gpdPath))
{
}

Xdbf::Xdbf(std::shared_ptr<FileIO> io) : io(std::move(io))
{
    init();
    readHeader();
    readEntryTable();
    readFreeMemoryTable();
}

void Xdbf::Clean()
{
    const std::string originalPath = io->GetFilePath();

    // Build the replacement in the target's own directory. The system temp
    // directory can be a different filesystem (/tmp on tmpfs), and renaming
    // across filesystems fails with EXDEV after the original was already
    // deleted, losing the file.
    const std::filesystem::path targetPath = Utils::Utf8ToPath(originalPath);
    const std::filesystem::path targetDir = targetPath.parent_path();

    // Generate a unique filename next to the target
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(100000, 999999);
    const std::string suffix = ".xdbf-" + std::to_string(dis(gen)) + ".tmp";

    const std::string fileName = Utils::PathToUtf8(targetPath.filename());
    const std::filesystem::path tempFilePath = targetDir / Utils::Utf8ToPath(fileName + suffix);
    const std::string tempFileName = Utils::PathToUtf8(tempFilePath);

    FileIO tempFile(tempFileName.c_str(), true);

    try
    {
        // Write the old header
        tempFile.SetPosition(0);
        tempFile.Write(header.magic);
        tempFile.Write(header.version);
        tempFile.Write(header.entryTableLength);
        tempFile.Write(header.entryCount);
        tempFile.Write(header.freeMemTableLength);
        tempFile.Write(u32{1});

        // seek to the first position in the file where data can be written
        tempFile.SetPosition(GetRealAddress(0) - 1);
        tempFile.Write(u8{0});

        tempFile.Flush();

        // Write all of the achievements
        WriteNewEntryGroup(&achievements, &tempFile);

        // Write all of the images
        WriteNewEntryGroup(&images, &tempFile);

        // Write all of the settings
        WriteNewEntryGroup(&settings, &tempFile);

        // Write all of the title entries
        WriteNewEntryGroup(&titlesPlayed, &tempFile);

        // Write all of the strings
        WriteNewEntryGroup(&strings, &tempFile);

        // Write all of the achievements
        WriteNewEntryGroup(&avatarAwards, &tempFile);
    }
    catch (...)
    {
        tempFile.Close();
        std::error_code ignore;
        std::filesystem::remove(tempFilePath, ignore);
        throw;
    }

    tempFile.Close();
    io->Close();

    // Replace atomically where the platform supports it (POSIX rename replaces
    // an existing file). MinGW's rename cannot replace, so move the original
    // aside first and restore it if the swap fails.
    std::error_code renameError;
    std::filesystem::rename(tempFilePath, targetPath, renameError);
    if (renameError)
    {
        const std::filesystem::path backupPath =
            targetDir / Utils::Utf8ToPath(fileName + suffix + ".bak");

        std::error_code backupError;
        std::filesystem::rename(targetPath, backupPath, backupError);
        if (backupError)
        {
            std::error_code ignore;
            std::filesystem::remove(tempFilePath, ignore);
            throw XboxInternals::Error("XDBF: Could not replace the file while cleaning it.\n");
        }

        std::error_code moveError;
        std::filesystem::rename(tempFilePath, targetPath, moveError);
        if (moveError)
        {
            std::error_code ignore;
            std::filesystem::rename(backupPath, targetPath, ignore);
            std::filesystem::remove(tempFilePath, ignore);
            throw XboxInternals::Error("XDBF: Could not replace the file while cleaning it.\n");
        }

        std::error_code ignore;
        std::filesystem::remove(backupPath, ignore);
    }

    io = std::make_shared<FileIO>(originalPath);

    // Write the updated entry table
    WriteEntryListing();

    // clear all of the existing entries
    achievements.entries.clear();
    images.clear();
    settings.entries.clear();
    titlesPlayed.entries.clear();
    strings.clear();
    avatarAwards.entries.clear();

    // clear the free memory
    freeMemory.clear();

    io->SetPosition(0, std::ios_base::end);
    // XDBF addresses are 32-bit.
    const u32 endSpecifier = GetSpecifier(XboxInternals::Narrow<u32>(io->GetPosition(), "XDBF: The file length"));
    XdbfFreeMemEntry  entry = { endSpecifier, 0xFFFFFFFF - endSpecifier };
    freeMemory.push_back(entry);

    WriteFreeMemTable();

    // reload the file listing
    readEntryTable();
}

void Xdbf::WriteNewEntryGroup(XdbfEntryGroup *group, FileIO *newIO)
{
    // iterate through all of the entries
    for (u32 i = 0; i < group->entries.size(); i++)
        WriteNewEntry(&group->entries.at(i), newIO);

    // Write synchronization data
    WriteNewEntry(&group->syncs.entry, newIO);
    WriteNewEntry(&group->syncData.entry, newIO);
}

void Xdbf::WriteNewEntryGroup(std::vector<XdbfEntry> *group, FileIO *newIO)
{
    // iterate through all of the entries
    for (u32 i = 0; i < group->size(); i++)
        WriteNewEntry(&group->at(i), newIO);
}

void Xdbf::WriteNewEntry(XdbfEntry *entry, FileIO *newIO)
{
    // read in the entry data
    std::vector<u8> buffer(entry->length);
    io->SetPosition(GetRealAddress(entry->addressSpecifier));
    io->ReadBytes(buffer.data(), entry->length);

    // update the entry address
    entry->addressSpecifier = GetSpecifier(XboxInternals::Narrow<u32>(newIO->GetPosition(), "Xdbf: The entry address"));

    // Write the entry data
    newIO->Write(buffer.data(), entry->length);
}

void Xdbf::init()
{
    achievements.syncs.lengthChanged = false;
    settings.syncs.lengthChanged = false;
    titlesPlayed.syncs.lengthChanged = false;
    avatarAwards.syncs.lengthChanged = false;

    achievements.syncs.entry = XdbfEntry{};
    settings.syncs.entry = XdbfEntry{};
    titlesPlayed.syncs.entry = XdbfEntry{};
    avatarAwards.syncs.entry = XdbfEntry{};

    achievements.syncData.entry = XdbfEntry{};
    settings.syncData.entry = XdbfEntry{};
    titlesPlayed.syncData.entry = XdbfEntry{};
    avatarAwards.syncData.entry = XdbfEntry{};
}

void Xdbf::readHeader()
{
    // seek to the beginning of the file
    io->SetPosition(0);

    // ensure the magic is correct
    header.magic = io->ReadDword();
    if (header.magic != 0x58444246)
        throw XboxInternals::Error("Xdbf: Invalid magic.\n");

    // read in the rest of the header
    header.version = io->ReadDword();
    header.entryTableLength = io->ReadDword();
    header.entryCount = io->ReadDword();
    header.freeMemTableLength = io->ReadDword();
    header.freeMemTableEntryCount = io->ReadDword();

    // make sure that there is at least free mem table 1 entry
    if (header.freeMemTableEntryCount == 0)
    {
        header.freeMemTableEntryCount = 1;
        WriteHeader();
    }
}

void Xdbf::readEntryTable()
{
    // seek to the beginning of the entry table
    io->SetPosition(0x18);

    // read achievement table entries
    readEntryGroup(&achievements, EntryType::Achievement);

    // read images
    readEntryGroup(&images, EntryType::Image);

    // read setting table entries
    readEntryGroup(&settings, EntryType::Setting);

    // read title table entries
    readEntryGroup(&titlesPlayed, EntryType::Title);

    // read strings
    readEntryGroup(&strings, EntryType::String);

    // read avatar award table entries
    readEntryGroup(&avatarAwards, EntryType::AvatarAward);
}

SyncData Xdbf::readSyncData(XdbfEntry entry)
{
    // make sure the entry passed in is sync data
    if (entry.type == EntryType::Image || entry.type == EntryType::String || (entry.id != 0x200000000 && entry.id != 2))
        throw XboxInternals::Error("Xdbf: Error reading sync list. Specified entry isn't a sync list.\n");

    // preserve io position
    const u64 pos = io->GetPosition();

    SyncData data;
    data.entry = entry;

    // seek to the sync data entry in the file
    io->SetPosition(GetRealAddress(entry.addressSpecifier));

    // read the data
    data.nextSyncID = io->ReadUInt64();
    data.lastSyncID = io->ReadUInt64();

    FileTime time = { io->ReadDword(), io->ReadDword() };
    data.lastSyncedTime = XboxInternals::ToTimePoint(time);

    io->SetPosition(pos);

    return data;
}

void Xdbf::WriteSyncData(SyncData *data)
{
    // seek to the sync data position
    io->SetPosition(GetRealAddress(data->entry.addressSpecifier));

    io->Write(data->nextSyncID);
    io->Write(data->lastSyncID);

    // Write the last time synced
    const FileTime lastSynced = XboxInternals::ToFileTime(data->lastSyncedTime);
    io->Write(lastSynced.highDateTime);
    io->Write(lastSynced.lowDateTime);
}

SyncList Xdbf::readSyncList(XdbfEntry entry)
{
    // make sure the entry passed in is a sync list
    if (entry.type == EntryType::Image || entry.type == EntryType::String || (entry.id != 0x100000000 && entry.id != 1))
        throw XboxInternals::Error("Xdbf: Error reading sync list. Specified entry isn't a sync list.\n");

    // preserve io position
    const u64 pos = io->GetPosition();

    SyncList toReturn{};
    toReturn.entry = entry;

    // seek to the beginning of the entry
    io->SetPosition(GetRealAddress(entry.addressSpecifier));

    // iterate through all the syncs
    for (u32 i = 0; i < (entry.length / 16); i++)
    {
        // read in the sync
        SyncEntry sync = { io->ReadUInt64(), io->ReadUInt64() };

        // if the sync value is 0, then it was already synced
        if (sync.syncValue == 0)
            toReturn.synced.push_back(sync);
        else
            toReturn.toSync.push_back(sync);
    }

    io->SetPosition(pos);

    return toReturn;
}

void Xdbf::WriteSyncList(SyncList *syncs)
{
    // if the length has changed, then we need to allocated more/less memory
    if (syncs->lengthChanged)
    {
        // free the old memory
        DeallocateMemory(GetRealAddress(syncs->entry.addressSpecifier), syncs->entry.length);

        // update entry length
        syncs->entry.length = XboxInternals::Narrow<u32>((syncs->synced.size() + syncs->toSync.size()) * 0x10,
                "XDBF: The sync list length");

        // allocate new memory
        syncs->entry.addressSpecifier = GetSpecifier(AllocateMemory(syncs->entry.length));
        syncs->lengthChanged = false;
    }

    // seek to the sync list position
    io->SetPosition(GetRealAddress(syncs->entry.addressSpecifier));

    // Write the synced ones
    for (u32 i = 0; i < syncs->synced.size(); i++)
    {
        io->Write(syncs->synced.at(i).entryID);
        io->Write(syncs->synced.at(i).syncValue);
    }

    // Write the toSync ones
    for (size_t i = 0; i < syncs->toSync.size(); i++)
    {
        io->Write(syncs->toSync.at(i).entryID);
        io->Write(syncs->toSync.at(i).syncValue);
    }
}

void Xdbf::readFreeMemoryTable()
{
    // seek to the beginning of the free memory table
    u32 tableStartAddr = 0x18 + (header.entryTableLength * 0x12);
    io->SetPosition(tableStartAddr);

    // iterate through all of the free memory table entries
    for (u32 i = 0; i < header.freeMemTableEntryCount; i++)
    {
        XdbfFreeMemEntry entry = { io->ReadDword(), io->ReadDword() };
        freeMemory.push_back(entry);
    }
}

u32 Xdbf::GetRealAddress(u32 specifier)
{
    return specifier + (header.entryTableLength * 0x12) + (header.freeMemTableLength * 8) + 0x18;
}

u32 Xdbf::GetSpecifier(u32 address)
{
    u32 headerSize = (header.entryTableLength * 0x12) + (header.freeMemTableLength * 8) + 0x18;
    if (address < headerSize)
        throw XboxInternals::Error("Xdbf: Invalid address for converting.\n");
    return address - headerSize;
}

XdbfEntry Xdbf::CreateEntry(EntryType type, u64 id, u32 size)
{
    XdbfEntry entry = { type, id, 0, size };

    header.entryCount++;

    if (id == ((type == EntryType::AvatarAward) ? 1ULL : 0x100000000ULL) ||
            id == ((type == EntryType::AvatarAward) ? 2ULL : 0x200000000ULL))
    {
        // allocate memory for the entry
        entry.addressSpecifier = GetSpecifier(AllocateMemory(size));
        WriteEntryListing();

        WriteHeader();

        return entry;
    }

    // make sure the entry doesn't already exist
    std::vector<XdbfEntry> *entries;
    switch (entry.type)
    {
        case EntryType::Achievement:
            entries = &achievements.entries;
            break;
        case EntryType::Image:
            entries = &images;
            break;
        case EntryType::Setting:
            entries = &settings.entries;
            break;
        case EntryType::Title:
            entries = &titlesPlayed.entries;
            break;
        case EntryType::String:
            entries = &strings;
            break;
        case EntryType::AvatarAward:
            entries = &avatarAwards.entries;
            break;
        default:
            throw XboxInternals::Error("Xdbf: Error creating entry. Invalid entry type.\n");
    }
    for (u32 i = 0; i < entries->size(); i++)
        if (entries->at(i).id == entry.id)
            throw XboxInternals::Error("Xdbf: Error creating entry. Entry already exists.\n");

    // allocate memory for the entry
    entry.addressSpecifier = GetSpecifier(AllocateMemory(size));

    // add the entry to the listing, and create a new sync for the entry if needed
    switch (entry.type)
    {
            default: break;
        case EntryType::Undefined:
            throw XboxInternals::Error("Xdbf: Cannot create entry with Undefined type.\n");
        case EntryType::Achievement:
        {
            // add the entry to the list
            achievements.entries.push_back(entry);
            // create a sync for the entry
            SyncEntry sync = { entry.id, achievements.syncData.nextSyncID++ };
            achievements.syncs.toSync.push_back(sync);
            achievements.syncs.lengthChanged = true;
            // re-Write the sync list
            WriteSyncList(&achievements.syncs);
            WriteSyncData(&achievements.syncData);
            break;
        }
        case EntryType::Image:
            images.push_back(entry);
            break;
        case EntryType::Setting:
        {
            // add the entry to the list
            settings.entries.push_back(entry);

            // create a sync for the entry
            SyncEntry sync;
            sync.entryID = entry.id;
            if (entry.id != SettingIDs::GamercardTitleAchievementsEarned && entry.id != SettingIDs::GamercardTitleCredEarned &&
                    entry.id != SettingIDs::GamercardCred && entry.id != SettingIDs::GamercardAchievementsEarned)
                sync.syncValue = settings.syncData.nextSyncID++;
            else
                sync.syncValue = 0;
            settings.syncs.toSync.push_back(sync);
            settings.syncs.lengthChanged = true;

            // re-Write the sync list
            WriteSyncList(&settings.syncs);
            WriteSyncData(&settings.syncData);
            break;
        }
        case EntryType::Title:
        {
            // add the entry to the list
            titlesPlayed.entries.push_back(entry);
            // create a sync for the entry
            SyncEntry sync = { entry.id, titlesPlayed.syncData.nextSyncID++ };
            titlesPlayed.syncs.toSync.push_back(sync);
            titlesPlayed.syncs.lengthChanged = true;
            // re-Write the sync list
            WriteSyncList(&titlesPlayed.syncs);
            WriteSyncData(&titlesPlayed.syncData);
            break;
        }
        case EntryType::String:
            strings.push_back(entry);
            break;
        case EntryType::AvatarAward:
        {
            // add the entry to the list
            avatarAwards.entries.push_back(entry);
            // create a sync for the entry
            SyncEntry sync = { entry.id, avatarAwards.syncData.nextSyncID++ };
            avatarAwards.syncs.toSync.push_back(sync);
            avatarAwards.syncs.lengthChanged = true;
            // re-Write the sync list
            WriteSyncList(&avatarAwards.syncs);
            WriteSyncData(&avatarAwards.syncData);
            break;
        }
    }

    WriteEntryListing();

    WriteHeader();

    return entry;
}

u32 Xdbf::AllocateMemory(u32 size)
{
    if (size == 0)
        return GetRealAddress(0);

    u32 toReturn;

    // first check and see if we can allocate some of the memory in the free memory table
    size_t index = 0;
    for (; index < freeMemory.size() - 1; index++)
    {
        if (freeMemory.at(index).length >= size)
            break;
    }
    // if the memory wasn't found in the table, then we need to append it to the file
    if (index == (freeMemory.size() - 1))
    {
        // get the position in the file of the memory allocated
        io->SetPosition(0, std::ios_base::end);
        toReturn = XboxInternals::Narrow<u32>(io->GetPosition(), "Xdbf: The file length");

        io->Flush();
        io->SetPosition(size - 1, std::ios_base::end);
        io->Write(u8{0});
        io->Flush();

        updateFreeMemTable();
        WriteFreeMemTable();
    }
    else
    {
        // get the the real address of the free memory in the file
        toReturn = GetRealAddress(freeMemory.at(index).addressSpecifier);

        // erase the entry used from the vector
        XdbfFreeMemEntry temp = freeMemory.at(index);
        freeMemory.erase(freeMemory.begin() + index);

        // update the header
        header.freeMemTableEntryCount--;

        // if there is more memory there than needed, then give some back
        if (size != temp.length)
            DeallocateMemory(GetRealAddress(temp.addressSpecifier + size), temp.length - size);

        // update what needs to be updated
        WriteFreeMemTable();
        WriteHeader();
    }

    return toReturn;
}

void Xdbf::DeallocateMemory(u32 addr, u32 size)
{
    if (size == 0)
        return;

    // create a new free mem table entry
    XdbfFreeMemEntry entry;
    entry.addressSpecifier = GetSpecifier(addr);
    entry.length = size;

    // add the new entry to the table
    freeMemory.insert(freeMemory.begin() + (freeMemory.size() - 1), entry);

    // update the header
    header.freeMemTableEntryCount++;
    updateFreeMemTable();

    // update the table
    WriteFreeMemTable();
}

void Xdbf::updateFreeMemTable()
{
    io->SetPosition(0, std::ios_base::end);
    u32 len = GetSpecifier(XboxInternals::Narrow<u32>(io->GetPosition(), "XDBF: The file length"));

    freeMemory.back().addressSpecifier = len;
    freeMemory.back().length = 0xFFFFFFFF - len;
}

void Xdbf::readEntryGroup(XdbfEntryGroup *group, EntryType type)
{
    XdbfEntry entry = { static_cast<EntryType>(io->ReadInt16()), io->ReadUInt64(), io->ReadDword(), io->ReadDword() };
    group->syncData.entry.type = EntryType::Undefined;
    group->syncs.entry.type = EntryType::Undefined;

    while (entry.type == type)
    {
        CheckEntryExtent(header, io->Length(), entry);

        if (entry.id == ((type == EntryType::AvatarAward) ? 1ULL : 0x100000000ULL))
            group->syncs = readSyncList(entry);
        else if (entry.id == ((type == EntryType::AvatarAward) ? 2ULL : 0x200000000ULL))
            group->syncData = readSyncData(entry);
        else
            group->entries.push_back(entry);

        entry.type = io->ReadEnum<EntryType>(2);
        entry.id = io->ReadUInt64();
        entry.addressSpecifier = io->ReadDword();
        entry.length = io->ReadDword();
    }

    // back the io up 1 entry
    io->SetPosition(io->GetPosition() - 0x12);
}

void Xdbf::readEntryGroup(std::vector<XdbfEntry> *group, EntryType type)
{
    XdbfEntry entry;

    while (true)
    {
        entry.type = io->ReadEnum<EntryType>(2);
        entry.id = io->ReadUInt64();
        entry.addressSpecifier = io->ReadDword();
        entry.length = io->ReadDword();

        if (entry.type != type)
            break;
        CheckEntryExtent(header, io->Length(), entry);
        group->push_back(entry);
    }

    // back the io up 1 entry
    io->SetPosition(io->GetPosition() - 0x12);
}

void Xdbf::WriteEntryListing()
{
    // seek to the beginning of the entry table
    io->SetPosition(0x18);

    // clear the current table
    u8 buffer[0x12] = {0};
    for (u32 i = 0; i < header.entryTableLength; i++)
        io->Write(buffer, 0x12);
    io->SetPosition(0x18);
    io->Flush();

    // Write achievement entries
    WriteEntryGroup(&achievements);
    io->Flush();

    // Write image entries
    WriteEntryGroup(&images);
    io->Flush();

    // Write setting entries
    WriteEntryGroup(&settings);
    io->Flush();

    // Write title entries
    WriteEntryGroup(&titlesPlayed);
    io->Flush();

    // Write string entries
    WriteEntryGroup(&strings);
    io->Flush();

    // Write avatar award entries
    WriteEntryGroup(&avatarAwards);
    io->Flush();

    // just to be safe i guess
    io->Flush();
}

void Xdbf::WriteFreeMemTable()
{
    // update the last free memory table entry
    io->SetPosition(0, std::ios_base::end);
    u32 temp = GetSpecifier(XboxInternals::Narrow<u32>(io->GetPosition(), "XDBF: The file length"));
    freeMemory.at(freeMemory.size() - 1).addressSpecifier = temp;
    freeMemory.at(freeMemory.size() - 1).length = (0xFFFFFFFF - temp);

    // seek to the free memory table position
    io->SetPosition(0x18 + (header.entryTableLength * 0x12));

    // make sure we didn't run out of free memory table space
    if (freeMemory.size() > header.freeMemTableLength)
        Clean();

    // Write the table
    for (u32 i = 0; i < freeMemory.size(); i++)
    {
        io->Write(freeMemory.at(i).addressSpecifier);
        io->Write(freeMemory.at(i).length);
    }

    // null out the rest of the table
    for (u32 i = 0; i < (header.freeMemTableLength - freeMemory.size()); i++)
        io->Write(u64{0});
}

void Xdbf::WriteHeader()
{
    io->SetPosition(0);
    io->Write(header.magic);
    io->Write(header.version);
    io->Write(header.entryTableLength);
    io->Write(header.entryCount);
    io->Write(header.freeMemTableLength);
    io->Write(header.freeMemTableEntryCount);
}

void Xdbf::WriteEntryGroup(XdbfEntryGroup *group)
{
    std::sort(group->entries.begin(), group->entries.end(), compareEntries);

    if (group->syncs.entry.type == EntryType::AvatarAward)
    {
        // Write the sync stuffs
        if (group->syncs.entry.type != EntryType::Undefined)
            WriteEntry(&group->syncs.entry);
        if (group->syncData.entry.type != EntryType::Undefined)
            WriteEntry(&group->syncData.entry);

        // Write all the entries
        for (u32 i = 0; i < group->entries.size(); i++)
            WriteEntry(&group->entries.at(i));
    }
    else
    {
        // Write all the entries
        for (u32 i = 0; i < group->entries.size(); i++)
            WriteEntry(&group->entries.at(i));

        // Write the sync stuffs
        if (group->syncs.entry.type != EntryType::Undefined)
            WriteEntry(&group->syncs.entry);
        if (group->syncData.entry.type != EntryType::Undefined)
            WriteEntry(&group->syncData.entry);
    }
}

void Xdbf::WriteEntryGroup(std::vector<XdbfEntry> *group)
{
    std::sort(group->begin(), group->end(), compareEntries);

    // Write all the entries
    for (u32 i = 0; i < group->size(); i++)
        WriteEntry(&group->at(i));
}

void Xdbf::WriteEntry(XdbfEntry *entry)
{
    io->Write(static_cast<u16>(entry->type));
    io->Write(static_cast<u64>(entry->id));
    io->Write(static_cast<u32>(entry->addressSpecifier));
    io->Write(static_cast<u32>(entry->length));
}

void Xdbf::UpdateEntry(XdbfEntry *entry)
{
    // neither of these entry types have syncs
    if (entry->type == EntryType::Image || entry->type == EntryType::String)
        return;

    XdbfEntryGroup *group;
    switch (entry->type)
    {
        case EntryType::Achievement:
            group = &achievements;
            break;
        case EntryType::Setting:
            group = &settings;
            break;
        case EntryType::Title:
            group = &titlesPlayed;
            break;
        case EntryType::AvatarAward:
            group = &avatarAwards;
            break;
        default:
            throw XboxInternals::Error("Xdbf: Error updating entry. Invalid entry type.\n");
    }

    // find the entry in the table and update it
    for (u32 i = 0; i < group->entries.size(); i++)
    {
        if (group->entries.at(i).id == entry->id)
        {
            group->entries.at(i).addressSpecifier = entry->addressSpecifier;
            group->entries.at(i).length = entry->length;
        }
    }

    // if the sync data doesn't exist, then create it
    if (group->syncData.entry.type == EntryType::Undefined)
    {
        group->syncData.entry = CreateEntry(entry->type, (entry->type == EntryType::AvatarAward) ? 2 : 0x200000000,
                0x18);
        group->syncData.lastSyncedTime = FileTimePoint{};     // 1970, as before
        group->syncData.lastSyncID = 0;
        group->syncData.nextSyncID = 1;
    }

    // if the sync list doesn't exist, then create it
    if (group->syncs.entry.type == EntryType::Undefined)
    {
        group->syncs.entry = CreateEntry(entry->type, (entry->type == EntryType::AvatarAward) ? 1 : 0x100000000, 0);
        group->syncs.lengthChanged = true;
    }

    // Queue the entry once, at the back with a new sync ID: take it out of the
    // synced list and out of the queue wherever it is (a file written by an
    // older version may hold it more than once), then append it.
    const size_t syncCount = group->syncs.synced.size() + group->syncs.toSync.size();
    const auto isEntry = [entry](const SyncEntry &sync) { return sync.entryID == entry->id; };
    std::erase_if(group->syncs.synced, isEntry);
    std::erase_if(group->syncs.toSync, isEntry);
    group->syncs.toSync.push_back({ entry->id, group->syncData.nextSyncID++ });

    // the list is written in place only while its length stays the same
    if (group->syncs.synced.size() + group->syncs.toSync.size() != syncCount)
        group->syncs.lengthChanged = true;

    // re-Write the new sync list
    WriteSyncList(&group->syncs);

    // re-Write the updated sync data
    WriteSyncData(&group->syncData);

    WriteEntryListing();
}

void Xdbf::ReWriteEntry(XdbfEntry entry, u8 *entryBuffer)
{
    // get the entry list
    std::vector<XdbfEntry> *entryList;
    switch (entry.type)
    {
        case EntryType::Achievement:
            entryList = &achievements.entries;
            break;
        case EntryType::Image:
            entryList = &images;
            break;
        case EntryType::Setting:
            entryList = &settings.entries;
            break;
        case EntryType::Title:
            entryList = &titlesPlayed.entries;
            break;
        case EntryType::String:
            entryList = &strings;
            break;
        case EntryType::AvatarAward:
            entryList = &avatarAwards.entries;
            break;
        default:
            throw XboxInternals::Error("Xdbf: Error rewriting entry, entry type not supported.\n");
    }

    // make sure the entry already exists
    u32 i;
    for (i = 0; i < entryList->size(); i++)
        if (entryList->at(i).id == entry.id)
            break;
    if (i == entryList->size())
        throw XboxInternals::Error("Xdbf: Error rewriting entry, entry not found.\n");

    // if the size has changed, then we need to reallocate memory
    if (entry.length != entryList->at(i).length)
    {
        DeallocateMemory(GetRealAddress(entryList->at(i).addressSpecifier), entryList->at(i).length);
        entryList->at(i).addressSpecifier = GetSpecifier(AllocateMemory(entry.length));
        entryList->at(i).length = entry.length;
    }

    // Write the entry
    io->SetPosition(GetRealAddress(entry.addressSpecifier));
    io->Write(entryBuffer, entry.length);

    // update the file
    UpdateEntry(&entryList->at(i));
    WriteEntryListing();
}

void Xdbf::DeleteEntry(XdbfEntry entry)
{
    // make sure that the entry exists
    std::vector<XdbfEntry> *entries;
    XdbfEntryGroup *group = 0;
    switch (entry.type)
    {
        case EntryType::Achievement:
            entries = &achievements.entries;
            group = &achievements;
            break;
        case EntryType::Image:
            entries = &images;
            break;
        case EntryType::Setting:
            entries = &settings.entries;
            group = &settings;
            break;
        case EntryType::Title:
            entries = &titlesPlayed.entries;
            group = &titlesPlayed;
            break;
        case EntryType::String:
            entries = &strings;
            break;
        case EntryType::AvatarAward:
            entries = &avatarAwards.entries;
            group = &avatarAwards;
            break;
        default:
            throw XboxInternals::Error("Xdbf: Error deleting entry. Invalid entry type.\n");
    }
    u32 index;
    for (index = 0; index < entries->size(); index++)
        if (entries->at(index).id == entry.id)
            break;
    // if the entry doesn't exist then we have some problems
    if (index == entries->size())
        throw XboxInternals::Error("Xdbf: Error deleting entry. Specified entry doesn't exist.");

    // deallocate the entry's memory
    DeallocateMemory(GetRealAddress(entry.addressSpecifier), entry.length);

    // remove the entry from the listing
    entries->erase(entries->begin() + index);

    // delete the sync if needed
    switch (entry.type)
    {
        case EntryType::Achievement:
        case EntryType::Setting:
        case EntryType::Title:
        case EntryType::AvatarAward:
        {
            // delete every sync of the entry (a file written by an older
            // version may hold more than one)
            const auto isEntry = [&entry](const SyncEntry &sync) { return sync.entryID == entry.id; };
            if (std::erase_if(group->syncs.synced, isEntry) + std::erase_if(group->syncs.toSync, isEntry) != 0)
                group->syncs.lengthChanged = true;

            WriteSyncList(&group->syncs);
            break;
        }
        case EntryType::Image:
        case EntryType::String:
            break;
        default:
            throw XboxInternals::Error("Xdbf: Error deleting entry. Invalid entry type.\n");
    }

    // re-Write the entry table
    WriteEntryListing();

    // update the header
    header.entryCount--;
    WriteHeader();
}

void Xdbf::ExtractEntry(XdbfEntry entry, u8 *outBuffer)
{
    // seek to the beginning of the entry
    io->SetPosition(GetRealAddress(entry.addressSpecifier));

    // read the bytes of the entry
    io->ReadBytes(outBuffer, entry.length);
}

bool compareEntries(XdbfEntry a, XdbfEntry b)
{
    if (a.type < b.type)
        return true;
    else
        return a.id < b.id;
}

} // namespace XboxInternals
