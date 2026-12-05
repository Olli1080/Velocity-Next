#include <XboxInternals/Error.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <sstream>
#include <format>

namespace XboxInternals
{

using std::stringstream;


DashboardGpd::DashboardGpd(std::string gpdPath) : GpdBase(gpdPath)
{
    init();
}

DashboardGpd::DashboardGpd(FileIO *io) : GpdBase(io)
{
    init();
}

void DashboardGpd::CleanGpd()
{
    xdbf->Clean();
    io = xdbf->io;
}

void DashboardGpd::init()
{
    // set all the settings defaultly to zero, so there is a way of checking whether or not
    // the entries were actually read in
    gamercardRegion.entry.type =
        gamerzone.entry.type =
            gamerscoreUnlocked.entry.type =
                achievementsUnlocked.entry.type =
                        reputation.entry.type =
                                gamePlayedCount.entry.type =
                                        motto.entry.type =
                                                gamerPictureKey.entry.type =
                                                        gamerName.entry.type =
                                                                gamerLocation.entry.type =
                                                                        avatarInformation.entry.type =
                                                                                avatarImage.entry.type =
                                                                                        yearsOnLive.entry.type =
                                                                                                gamerBio.entry.type = EntryType::Undefined;

    // read in all the title entries
    for (u32 i = 0; i < xdbf->titlesPlayed.entries.size(); i++)
        gamesPlayed.push_back(readTitleEntry(xdbf->titlesPlayed.entries.at(i)));

    // find the avatar image
    for (u32 i = 0; i < images.size(); i++)
        if (images.at(i).entry.id == SettingIDs::AvatarImage)
        {
            avatarImage = images.at(i);
            break;
        }

    // read in all of the IMPOTANT setting entries
    for (u32 i = 0; i < settings.size(); i++)
    {
        switch (settings.at(i).entry.id)
        {
            case SettingIDs::GamercardRegion:
                gamercardRegion = settings.at(i);
                break;
            case SettingIDs::GamercardZone:
                gamerzone = settings.at(i);
                break;
            case SettingIDs::GamercardCred:
                gamerscoreUnlocked = settings.at(i);
                break;
            case SettingIDs::GamercardAchievementsEarned:
                achievementsUnlocked = settings.at(i);
                break;
            case SettingIDs::GamercardRep:
                reputation = settings.at(i);
                break;
            case SettingIDs::GamercardMotto:
                motto = settings.at(i);
                break;
            case SettingIDs::GamercardTitlesPlayed:
                gamePlayedCount = settings.at(i);
                break;
            case SettingIDs::GamercardPictureKey:
                gamerPictureKey = settings.at(i);
                break;
            case SettingIDs::GamercardUserName:
                gamerName = settings.at(i);
                break;
            case SettingIDs::GamercardUserLocation:
                gamerLocation = settings.at(i);
                break;
            case SettingIDs::GamercardAvatarInfo1:
                avatarInformation = settings.at(i);
                break;
            case SettingIDs::YearsOnLive:
                yearsOnLive = settings.at(i);
                break;
            case SettingIDs::GamercardUserBio:
                gamerBio = settings.at(i);
                break;
        }
    }
}

TitleEntry DashboardGpd::readTitleEntry(XdbfEntry entry)
{
    // ensure that the entry is a title entry
    if (entry.type != EntryType::Title)
        throw XboxInternals::Error("Gpd: Error reading title entry. Specified entry isn't a title.\n");

    TitleEntry toReturn;
    toReturn.entry = entry;

    // seek to title entry position
    io->SetPosition(xdbf->GetRealAddress(entry.addressSpecifier));

    // read the entry
    toReturn.titleID = io->ReadDword();
    toReturn.achievementCount = io->ReadDword();
    toReturn.achievementsUnlocked = io->ReadDword();
    toReturn.totalGamerscore = io->ReadDword();
    toReturn.gamerscoreUnlocked = io->ReadDword();
    toReturn.achievementsUnlockedOnline = io->ReadWord();
    toReturn.avatarAwardsEarned = io->ReadByte();
    toReturn.avatarAwardCount = io->ReadByte();
    toReturn.maleAvatarAwardsEarned = io->ReadByte();
    toReturn.maleAvatarAwardCount = io->ReadByte();
    toReturn.femaleAvatarAwardsEarned = io->ReadByte();
    toReturn.femaleAvatarAwardCount = io->ReadByte();
    toReturn.flags = static_cast<TitleEntryFlags>(io->ReadDword());

    // read the last time played
    FileTime time = { io->ReadDword(), io->ReadDword() };
    toReturn.lastPlayed = XboxInternals::ToOptionalTimePoint(time);

    // read the game name
    toReturn.gameName = io->ReadWString();

    toReturn.initialLength = entry.length;

    return toReturn;
}

std::string DashboardGpd::GetSmallBoxArtURL(TitleEntry *entry)
{
    return std::format("http://tiles.xbox.com/consoleAssets/{:x}/en-us/smallboxart.jpg", entry->titleID);
}

std::string DashboardGpd::GetLargeBoxArtURL(TitleEntry *entry)
{
    return std::format("http://tiles.xbox.com/consoleAssets/{:x}/en-us/largeboxart.jpg", entry->titleID);
}

void DashboardGpd::WriteTitleEntry(TitleEntry *entry)
{
    u32 calculatedLength = XdbfHelpers::EntryLength(0x28, {entry->gameName});

    if (calculatedLength != entry->initialLength)
    {
        // adjust the memory if the length changed
        xdbf->DeallocateMemory(xdbf->GetRealAddress(entry->entry.addressSpecifier), entry->entry.length);
        entry->entry.length = calculatedLength;
        entry->entry.addressSpecifier = xdbf->GetSpecifier(xdbf->AllocateMemory(entry->entry.length));
    }

    // seek to the position of the title entry
    io->SetPosition(xdbf->GetRealAddress(entry->entry.addressSpecifier));

    io->Flush();

    // Write the title entry
    io->Write(entry->titleID);
    io->Write(entry->achievementCount);
    io->Write(entry->achievementsUnlocked);
    io->Write(entry->totalGamerscore);
    io->Write(entry->gamerscoreUnlocked);
    io->Write(entry->achievementsUnlockedOnline);
    io->Write(entry->avatarAwardsEarned);
    io->Write(entry->avatarAwardCount);
    io->Write(entry->maleAvatarAwardsEarned);
    io->Write(entry->maleAvatarAwardCount);
    io->Write(entry->femaleAvatarAwardsEarned);
    io->Write(entry->femaleAvatarAwardCount);
    io->Write(XboxInternals::ToUnderlying(entry->flags));

    // Write the time last played; never is FILETIME 0. It used to skip the
    // field instead, which left whatever the entry's memory held before.
    const FileTime time = XboxInternals::ToFileTime(entry->lastPlayed);
    io->Write(time.highDateTime);
    io->Write(time.lowDateTime);

    io->Write(entry->gameName);

    xdbf->UpdateEntry(&entry->entry);

    io->Flush();
}

void DashboardGpd::DeleteTitleEntry(TitleEntry *entry)
{
    // Copy first: the caller may pass a pointer into gamesPlayed, which the
    // erase below invalidates.
    const XdbfEntry toDelete = entry->entry;

    bool found = false;
    for (u32 i = 0; i < gamesPlayed.size(); i++)
    {
        if (gamesPlayed.at(i).entry.id == toDelete.id)
        {
            gamesPlayed.erase(gamesPlayed.begin() + i);
            found = true;
            break;
        }
    }

    if (!found)
        throw XboxInternals::Error("Gpd: Error deleting title entry. Title doesn't exist.\n");

    // delete the entry from the file
    xdbf->DeleteEntry(toDelete);
}

void DashboardGpd::CreateTitleEntry(TitleEntry *entry)
{
    entry->initialLength = XdbfHelpers::EntryLength(0x28, {entry->gameName});

    // create a new xdbf entry
    entry->entry = xdbf->CreateEntry(EntryType::Title, entry->titleID, XdbfHelpers::EntryLength(0x28, {entry->gameName}));

    // add the title entry to the vector
    gamesPlayed.push_back(*entry);

    // Write the data to the entry
    WriteTitleEntry(entry);
}

DashboardGpd::~DashboardGpd(void)
{
}

} // namespace XboxInternals
