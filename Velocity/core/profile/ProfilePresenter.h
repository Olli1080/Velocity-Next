#ifndef VELOCITY_CORE_PROFILE_PROFILEPRESENTER_H
#define VELOCITY_CORE_PROFILE_PROFILEPRESENTER_H

#include "profile/ProfileSession.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <array>
#include <memory>

class IUserPrompt;

namespace ProfileEditing
{

// The read-only part of the profile's front page.
struct ProfileInfo
{
    QString language;
    QString subscriptionTier;
    bool parentalControlled = false;
    bool creditCard = false;
    QString xuid;               // upper-case hex
    bool devKit = false;
    u32 gamerscore = 0;
    QByteArray gamerPicture;    // image data; empty: none
    QByteArray avatarImage;     // image data; empty: none
};

// The editable part of the front page, as its controls hold it.
struct GamercardForm
{
    static constexpr int kProductionNet = 0;
    static constexpr int kPartnerNet = 1;
    static constexpr int kOtherNetwork = 2;

    QString gamertag;
    bool liveEnabled = false;
    bool recovering = false;
    bool passcodeEnabled = false;
    std::array<int, 4> passcode{};  // button indices
    // kProductionNet, kPartnerNet, kOtherNetwork (named by otherNetwork; kept
    // as it is) or -1 (none: Xbox LIVE disabled; kept as it is)
    int network = -1;
    QString otherNetwork;

    QString name;
    QString motto;
    QString location;
    QString bio;
    int zone = 0;
    int region = -1;            // index into GamercardRegions(); -1: keep the stored value
    int yearsOnLive = 0;
    double reputation = 0.0;
};

struct TitleListEntry
{
    QString name;
    QByteArray thumbnail;       // image data from the game GPD; empty: none
};

// The profile editor's front page and the parts of the dialog that belong to
// the whole profile, as the presenter sees them.
class IProfileView
{
public:
    virtual ~IProfileView() = default;

    // Fills the front page without reporting the values back as edits.
    virtual void showProfile(const ProfileInfo &info, const GamercardForm &form) = 0;
    virtual void showTitleLists(const QList<TitleListEntry> &games,
            const QList<TitleListEntry> &awardGames) = 0;
    virtual GamercardForm gamercardForm() const = 0;
    virtual void showXuid(const QString &xuid) = 0;

    // The keyvault to resign with; empty: none.
    virtual QString keyVaultPath(bool devKit) = 0;
    // Where to save an extracted GPD; empty: cancelled.
    virtual QString askGpdSavePath(const QString &fileName) = 0;
};

// Opens a profile, fills the front page and title lists, follows the front
// page's edits, extracts GPDs and saves everything back.
class ProfilePresenter
{
public:
    ProfilePresenter(IProfileView &view, IUserPrompt &prompt);
    ~ProfilePresenter();

    // Opens `profile` (which must outlive the presenter) and shows it; on
    // failure tells the user why and returns false.
    bool open(StfsPackage &profile, ProfileSession::Options options);
    ProfileSession *session() { return current.get(); }

    void setLiveEnabled(bool enabled);
    void setConsoleType(bool devKit);

    void extractGameGpd(int gameRow);
    void extractAwardGpd(int awardGameRow);

    // Writes the front page and everything else back into the profile and
    // resigns it. False: nothing was saved because the form is invalid; the
    // dialog should stay open.
    bool save();

private:
    void show();

    IProfileView &view;
    IUserPrompt &prompt;
    std::unique_ptr<ProfileSession> current;
};

} // namespace ProfileEditing

#endif // VELOCITY_CORE_PROFILE_PROFILEPRESENTER_H
