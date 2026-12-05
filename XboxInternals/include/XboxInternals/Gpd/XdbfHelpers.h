#pragma once

#include <XboxInternals/Types.h>
#include <XboxInternals/Gpd/XdbfDefinitions.h>
#include <iostream>
#include <time.h>

#include <XboxInternals/Export.h>

class XBOXINTERNALS_EXPORT XdbfHelpers
{
public:

    static std::string EntryTypeToString(EntryType type);

    static std::string SettingEntryTypeToString(SettingEntryType type);

    static bool CompareEntries(XdbfEntry a, XdbfEntry b);

    static time_t FILETIMEtoTimeT(FileTime time);

    static unsigned int FILETIMEtoMilliseconds(FileTime time);

    static FileTime TimeTtoFILETIME(time_t time);

    static FileTime TimeTtoFILETIME(time_t time, unsigned int milliseconds);

    static std::string AchievementTypeToString(AchievementFlags type);

    static std::string RegionIDtoString(XboxLiveCountry id);

    static std::string AssetSubcategoryToString(AssetSubcategory category);

    static std::string AssetGenderToString(AssetGender gender);

    static std::string IDtoString(u64 id);

    static std::string GetAchievementState(AchievementEntry *entry);
};


