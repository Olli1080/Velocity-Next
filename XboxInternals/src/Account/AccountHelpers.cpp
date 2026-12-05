#include <XboxInternals/Error.h>
#include <XboxInternals/Account/AccountHelpers.h>
#include <XboxInternals/ByteOrder.h>

#include <cstring>

std::string AccountHelpers::CountryToString(XboxLiveCountry country)
{
    return XdbfHelpers::RegionIDtoString(country);
}

std::string AccountHelpers::SubscriptionTierToString(SubscriptionTier tier)
{
    switch (tier)
    {
        case NoSubscription:
            return std::string("No Subscription");
        case Silver:
            return std::string("Silver");
        case Gold:
            return std::string("Gold");
        case FamilyGold:
            return std::string("Family Gold");
        default:
            throw XboxInternals::Error("Account: Invalid 'Subscription Tier' value.\n");
    }
}

std::string AccountHelpers::XboxLiveServiceProviderToString(XboxLiveServiceProvider provider)
{
    switch (provider)
    {
        case LiveDisabled:
            return std::string("Live Disabled");
        case ProductionNet:
            return std::string("ProductionNet");
        case PartnerNet:
            return std::string("PartnerNet");
        default:
            // a four-character code, stored big-endian
            char temp[5] = {0};
            const u32 code = ByteOrder::Swap(static_cast<u32>(provider));
            memcpy(temp, &code, 4);
            return std::string(temp);
    }
}

std::string AccountHelpers::ConsoleLanguageToString(ConsoleLanguage language)
{
    switch (language)
    {
        case NoLanguage:
            return std::string("No Language");
        case English:
            return std::string("English");
        case Japanese:
            return std::string("Japanese");
        case German:
            return std::string("German");
        case French:
            return std::string("French");
        case Spanish:
            return std::string("Spanish");
        case Italian:
            return std::string("Italian");
        case Korean:
            return std::string("Korean");
        case TChinese:
            return std::string("TChinese");
        case Portuguese:
            return std::string("Portuguese");
        case SChinese:
            return std::string("SChinese");
        case Polish:
            return std::string("Polish");
        case Russian:
            return std::string("Russian");
        case Norwegian:
            return std::string("Norwegian");
        default:
            return std::string("Unknown Language");
    }
}


