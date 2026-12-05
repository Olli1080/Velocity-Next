#pragma once

#include <XboxInternals/Types.h>
#include <XboxInternals/Gpd/XdbfDefinitions.h>
#include <ctime>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <string>

#include <XboxInternals/Export.h>

class XBOXINTERNALS_EXPORT XdbfHelpers
{
public:

    static std::string EntryTypeToString(EntryType type);

    static std::string SettingEntryTypeToString(SettingEntryType type);

    static bool CompareEntries(XdbfEntry a, XdbfEntry b);

    static std::time_t FILETIMEtoTimeT(FileTime time);

    static unsigned int FILETIMEtoMilliseconds(FileTime time);

    static FileTime TimeTtoFILETIME(std::time_t time);

    static FileTime TimeTtoFILETIME(std::time_t time, unsigned int milliseconds);

    static std::string AchievementTypeToString(AchievementFlags type);

    static std::string RegionIDtoString(XboxLiveCountry id);

    static std::string AssetSubcategoryToString(AssetSubcategory category);

    static std::string AssetGenderToString(AssetGender gender);

    static std::string IDtoString(u64 id);

    static std::string GetAchievementState(AchievementEntry *entry);

    // Bytes BaseIO::Write(std::wstring) writes for ws: UTF-16 with the
    // terminator. Throws XboxInternals::Error when that does not fit a u32.
    static u32 StringBytes(const std::wstring &ws);

    // Length of an entry of fixedSize bytes followed by the strings, each
    // written as StringBytes() counts it. Throws XboxInternals::Error when the
    // length does not fit a u32.
    static u32 EntryLength(u32 fixedSize,
            std::initializer_list<std::reference_wrapper<const std::wstring>> strings);
};


