#pragma once

#include "AccountDefinitions.h"
#include <XboxInternals/Gpd/XdbfHelpers.h>
#include <XboxInternals/Gpd/XdbfDefinitions.h>
#include <XboxInternals/IO/FileIO.h>
#include <iostream>

#include <XboxInternals/Export.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT AccountHelpers
{
public:
    static std::string CountryToString(XboxLiveCountry country);

    static std::string SubscriptionTierToString(SubscriptionTier tier);

    static std::string ConsoleLanguageToString(ConsoleLanguage language);

    static std::string XboxLiveServiceProviderToString(XboxLiveServiceProvider provider);
};

} // namespace XboxInternals
