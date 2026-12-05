#include <XboxInternals/Error.h>
#include <XboxInternals/Account/AccountHelpers.h>
#include <XboxInternals/ByteOrder.h>

#include <cstring>

namespace XboxInternals
{

std::string AccountHelpers::CountryToString(XboxLiveCountry country)
{
    return XdbfHelpers::RegionIDtoString(country);
}

std::string AccountHelpers::SubscriptionTierToString(SubscriptionTier tier)
{
    switch (tier)
    {
        case SubscriptionTier::None:
            return std::string("No Subscription");
        case SubscriptionTier::Silver:
            return std::string("Silver");
        case SubscriptionTier::Gold:
            return std::string("Gold");
        case SubscriptionTier::FamilyGold:
            return std::string("Family Gold");
        default:
            throw XboxInternals::Error("Account: Invalid 'Subscription Tier' value.\n");
    }
}

std::string AccountHelpers::XboxLiveServiceProviderToString(XboxLiveServiceProvider provider)
{
    switch (provider)
    {
        case XboxLiveServiceProvider::Disabled:
            return std::string("Live Disabled");
        case XboxLiveServiceProvider::ProductionNet:
            return std::string("ProductionNet");
        case XboxLiveServiceProvider::PartnerNet:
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
        case ConsoleLanguage::None:
            return std::string("No Language");
        case ConsoleLanguage::English:
            return std::string("English");
        case ConsoleLanguage::Japanese:
            return std::string("Japanese");
        case ConsoleLanguage::German:
            return std::string("German");
        case ConsoleLanguage::French:
            return std::string("French");
        case ConsoleLanguage::Spanish:
            return std::string("Spanish");
        case ConsoleLanguage::Italian:
            return std::string("Italian");
        case ConsoleLanguage::Korean:
            return std::string("Korean");
        case ConsoleLanguage::TChinese:
            return std::string("TChinese");
        case ConsoleLanguage::Portuguese:
            return std::string("Portuguese");
        case ConsoleLanguage::SChinese:
            return std::string("SChinese");
        case ConsoleLanguage::Polish:
            return std::string("Polish");
        case ConsoleLanguage::Russian:
            return std::string("Russian");
        case ConsoleLanguage::Norwegian:
            return std::string("Norwegian");
        default:
            return std::string("Unknown Language");
    }
}

} // namespace XboxInternals
