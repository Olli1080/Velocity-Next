#pragma once

#include <iostream>
#include <XboxInternals/Types.h>
#include <XboxInternals/EnumTraits.h>
#include <XboxInternals/Flags.h>

namespace XboxInternals
{

enum class PasscodeKeys
{
    DPadUp,
    DPadDown,
    DPadLeft,
    DPadRight,
    X,
    Y,
    LT,
    RT,
    LB,
    RB
};

enum class SubscriptionTier
{
    None = 0,
    Silver = 3,
    Gold = 6,
    FamilyGold = 9
};

enum class ReservedFlags : u32
{
    PasswordProtected = 0x10000000,
    LiveEnabled = 0x20000000,
    Recovering = 0x40000000
};

template <>
struct EnableFlags<ReservedFlags> : std::true_type {};

enum class ConsoleLanguage
{
    None,
    English,
    Japanese,
    German,
    French,
    Spanish,
    Italian,
    Korean,
    TChinese,
    Portuguese,
    SChinese,
    Polish,
    Russian,
    Norwegian = 15
};

enum class XboxLiveServiceProvider : u32
{
    Disabled = 0,
    Unknown = 1,
    ProductionNet = 0x50524F44,	// PROD
    PartnerNet = 0x50415254		// PART
};

template <>
struct EnumTraits<XboxLiveServiceProvider>
{
    static XboxLiveServiceProvider FromRaw(u64 raw)
    {
        return RawOneOf(raw,
                { XboxLiveServiceProvider::Disabled, XboxLiveServiceProvider::ProductionNet, XboxLiveServiceProvider::PartnerNet },
                XboxLiveServiceProvider::Unknown);
    }
};

struct AccountInfo
{
    ReservedFlags reservedFlags;
    u32 liveFlags;
    std::wstring gamertag;
    u64 xuid;
    u32 cachedUserFlags;
    XboxLiveServiceProvider serviceProvider;
    u8 passcode[4];
    std::string onlineDomain;
    std::string kerberosRealm;
    u8 onlineKey[0x10];
};

const u8 RETAIL_KEY[0x10] = { 0xE1, 0xBC, 0x15, 0x9C, 0x73, 0xB1, 0xEA, 0xE9, 0xAB, 0x31, 0x70, 0xF3, 0xAD, 0x47, 0xEB, 0xF3 };
const u8 DEVKIT_KEY[0x10] = { 0xDA, 0xB6, 0x9A, 0xD9, 0x8E, 0x28, 0x76, 0x4F, 0x97, 0x7E, 0xE2, 0x48, 0x7E, 0x4F, 0x3F, 0x68 };
const u8 CONFOUNDER[8] = { 0x56, 0x65, 0x6C, 0x6F, 0x63, 0x69, 0x74, 0x79 };

} // namespace XboxInternals
