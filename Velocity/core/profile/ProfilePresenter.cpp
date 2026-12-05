#include "profile/ProfilePresenter.h"

#include "UserPrompt.h"
#include "profile/Gamercard.h"
#include "profile/Regions.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/Account/AccountHelpers.h>

#include <exception>

using namespace XboxInternals;

namespace ProfileEditing
{

namespace
{
    QByteArray Bytes(const std::vector<u8> &data)
    {
        return QByteArray(reinterpret_cast<const char *>(data.data()), static_cast<qsizetype>(data.size()));
    }

    QString Hex(u64 value)
    {
        return QString::number(value, 16).toUpper();
    }

    QString GpdFileName(u32 titleId)
    {
        return Hex(titleId) + ".gpd";
    }

    QString Describe(std::exception_ptr error)
    {
        try
        {
            std::rethrow_exception(error);
        }
        catch (const XboxInternals::Error &message)
        {
            return QString::fromUtf8(message.what());
        }
        catch (const std::exception &e)
        {
            return QString::fromUtf8(e.what());
        }
        catch (...)
        {
            return "Unknown error.";
        }
    }

    // The game GPD's own name, or the dashboard's if the GPD has none.
    TitleListEntry ListEntry(const GameGpd &gpd, const TitleEntry &title)
    {
        const std::wstring &name = gpd.gameName.ws.empty() ? title.gameName : gpd.gameName.ws;
        return {QString::fromStdWString(name), Bytes(gpd.thumbnail.image)};
    }

    GamercardForm ToForm(const Gamercard &card)
    {
        GamercardForm form;
        form.gamertag = QString::fromStdWString(card.gamertag);
        form.liveEnabled = card.liveEnabled;
        form.recovering = card.recovering;
        form.passcodeEnabled = card.passcodeEnabled;
        for (size_t i = 0; i < form.passcode.size(); ++i)
            form.passcode[i] = card.passcode[i];

        switch (card.serviceProvider)
        {
            case XboxLiveServiceProvider::ProductionNet:
                form.network = GamercardForm::kProductionNet;
                break;
            case XboxLiveServiceProvider::PartnerNet:
                form.network = GamercardForm::kPartnerNet;
                break;
            case XboxLiveServiceProvider::Disabled:
                form.network = -1;
                break;
            default:
                form.network = GamercardForm::kOtherNetwork;
                form.otherNetwork = QString::fromStdString(
                        AccountHelpers::XboxLiveServiceProviderToString(card.serviceProvider));
                // a provider XboxInternals doesn't know is read as
                // ServiceProviderUnknown, whose four bytes spell nothing
                if (form.otherNetwork.trimmed().isEmpty() || card.serviceProvider == XboxLiveServiceProvider::Unknown)
                    form.otherNetwork = "Unknown";
                break;
        }

        form.name = QString::fromStdWString(card.name);
        form.motto = QString::fromStdWString(card.motto);
        form.location = QString::fromStdWString(card.location);
        form.bio = QString::fromStdWString(card.bio);
        form.zone = static_cast<int>(card.zone);
        form.region = RegionIndex(card.region);
        form.yearsOnLive = static_cast<int>(card.yearsOnLive);
        form.reputation = card.reputation;
        return form;
    }

    // `card` holds what is stored; the form's values replace it where the
    // form has one.
    void ApplyForm(const GamercardForm &form, Gamercard &card)
    {
        card.gamertag = form.gamertag.toStdWString();
        card.liveEnabled = form.liveEnabled;
        card.recovering = form.recovering;
        card.passcodeEnabled = form.passcodeEnabled;
        for (size_t i = 0; i < card.passcode.size(); ++i)
            card.passcode[i] = static_cast<u8>(form.passcodeEnabled ? form.passcode[i] : 0);

        // the network box is disabled, and its choice ignored, while LIVE is off
        if (!form.liveEnabled)
            card.serviceProvider = XboxLiveServiceProvider::Disabled;
        else if (form.network == GamercardForm::kProductionNet)
            card.serviceProvider = XboxLiveServiceProvider::ProductionNet;
        else if (form.network == GamercardForm::kPartnerNet)
            card.serviceProvider = XboxLiveServiceProvider::PartnerNet;

        card.name = form.name.toStdWString();
        card.motto = form.motto.toStdWString();
        card.location = form.location.toStdWString();
        card.bio = form.bio.toStdWString();
        if (form.zone >= 0)
            card.zone = static_cast<u32>(form.zone);

        const auto regions = GamercardRegions();
        if (form.region >= 0 && static_cast<size_t>(form.region) < regions.size())
            card.region = regions[static_cast<size_t>(form.region)].value;

        if (form.yearsOnLive >= 0)
            card.yearsOnLive = static_cast<u32>(form.yearsOnLive);
        card.reputation = static_cast<float>(form.reputation);
    }
}

ProfilePresenter::ProfilePresenter(IProfileView &view, IUserPrompt &prompt) :
    view(view), prompt(prompt)
{
}

ProfilePresenter::~ProfilePresenter() = default;

bool ProfilePresenter::open(StfsPackage &profile, ProfileSession::Options options)
{
    prompt.showStatus("Loading profile...");
    try
    {
        current = std::make_unique<ProfileSession>(profile, std::move(options));
    }
    catch (const ProfileOpenError &error)
    {
        prompt.showError(QString::fromStdString(error.title), QString::fromUtf8(error.what()));
        return false;
    }

    show();
    prompt.showStatus("Profile loaded successfully");
    return true;
}

void ProfilePresenter::show()
{
    Account &account = current->account();
    DashboardGpd &dashboard = current->dashboard();
    StfsPackage &profile = current->profile();

    ProfileInfo info;
    info.language = QString::fromStdString(AccountHelpers::ConsoleLanguageToString(account.GetLanguage()));
    info.subscriptionTier = QString::fromStdString(
            AccountHelpers::SubscriptionTierToString(account.GetSubscriptionTier()));
    info.parentalControlled = account.IsParentalControlled();
    info.creditCard = account.IsPaymentInstrumentCreditCard();
    info.xuid = Hex(account.GetXUID());
    info.devKit = current->consoleType() == ConsoleType::DevKit;
    info.gamerscore = dashboard.gamerscoreUnlocked.int32;
    info.gamerPicture = Bytes(profile.metaData->thumbnailImage);
    if (dashboard.avatarImage.entry.type != EntryType::Undefined)
        info.avatarImage = Bytes(dashboard.avatarImage.image);

    view.showProfile(info, ToForm(ReadGamercard(account, dashboard)));

    QList<TitleListEntry> games;
    for (const GameTitle &game : current->titles().games)
        games.append(ListEntry(*game.gpd, *game.title));

    QList<TitleListEntry> awardGames;
    for (const AwardTitle &awardGame : current->titles().awardGames)
        awardGames.append(ListEntry(*awardGame.gameGpd, *awardGame.title));

    view.showTitleLists(games, awardGames);
}

void ProfilePresenter::setLiveEnabled(bool enabled)
{
    if (!current)
        return;

    Account &account = current->account();
    if (enabled)
        account.SetXUIDOnline();
    else
        account.SetXUIDOffline();
    view.showXuid(Hex(account.GetXUID()));
}

void ProfilePresenter::setConsoleType(bool devKit)
{
    if (current)
        current->setConsoleType(devKit ? ConsoleType::DevKit : ConsoleType::Retail);
}

void ProfilePresenter::extractGameGpd(int gameRow)
{
    if (!current)
        return;
    const GameTitle *game = current->titles().game(gameRow);
    if (game == nullptr)
        return;

    const u32 titleId = game->title->titleID;
    const QString gpdName = GpdFileName(titleId);
    const QString path = view.askGpdSavePath(gpdName);
    if (path.isEmpty())
        return;

    try
    {
        current->extractGameGpd(titleId, path.toStdString());
    }
    catch (...)
    {
        prompt.showError("Error", "Failed to extract " + gpdName + ".\n\n" + Describe(std::current_exception()));
        return;
    }
    prompt.showStatus("Extracted Gpd successfully");
    prompt.showInformation("Success", "Successfully extracted " + gpdName + " from your profile.\n");
}

void ProfilePresenter::extractAwardGpd(int awardGameRow)
{
    if (!current)
        return;
    const AwardTitle *awardGame = current->titles().awardGame(awardGameRow);
    if (awardGame == nullptr)
        return;

    const u32 titleId = awardGame->title->titleID;
    const QString gpdName = GpdFileName(titleId);
    const QString path = view.askGpdSavePath(gpdName);
    if (path.isEmpty())
        return;

    try
    {
        current->extractAwardGpd(titleId, path.toStdString());
    }
    catch (...)
    {
        prompt.showError("Error", "Failed to extract " + gpdName + ".\n\n" + Describe(std::current_exception()));
        return;
    }
    prompt.showStatus("Extracted Gpd successfully");
    prompt.showInformation("Success", "Successfully extracted " + gpdName + " from your profile.\n");
}

bool ProfilePresenter::save()
{
    if (!current || current->isSaved())
        return true;

    const GamercardForm form = view.gamercardForm();
    if (form.bio.length() > static_cast<qsizetype>(kMaxBioLength))
    {
        prompt.showWarning("Invalid Length",
                "The length of a gamer's bio must be less than or equal to 499 characters.\n");
        return false;
    }

    const QString kvPath = view.keyVaultPath(current->consoleType() == ConsoleType::DevKit);
    if (kvPath.isEmpty())
        prompt.showWarning("Warning",
                "No KV supplied. Profile not resigned.\n\nTo resign, close and reopen the profile with a KV file.");

    try
    {
        Account &account = current->account();
        DashboardGpd &dashboard = current->dashboard();
        Gamercard card = ReadGamercard(account, dashboard);
        ApplyForm(form, card);
        WriteGamercard(account, dashboard, card);

        const SaveReport report = current->save(kvPath.toStdString());
        for (const std::string &error : report.errors)
            prompt.showError("Resign Failed", QString::fromStdString(error));
    }
    catch (...)
    {
        prompt.showError("Error",
                "An error occurred while saving the profile.\n\n" + Describe(std::current_exception()));
        return true;
    }

    prompt.showStatus("Saved all changes");
    return true;
}

} // namespace ProfileEditing
