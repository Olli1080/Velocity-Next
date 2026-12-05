#ifndef VELOCITY_CORE_USERPROMPT_H
#define VELOCITY_CORE_USERPROMPT_H

#include <QString>

// What a presenter may ask of the user, without knowing about widgets. Dialogs
// implement it with QMessageBox and the main window's status bar; tests record
// the calls and script the answers.
class IUserPrompt
{
public:
    virtual ~IUserPrompt() = default;

    // A short, transient message (the status bar).
    virtual void showStatus(const QString &message) = 0;

    virtual void showError(const QString &title, const QString &message) = 0;
    virtual void showWarning(const QString &title, const QString &message) = 0;
    virtual void showInformation(const QString &title, const QString &message) = 0;

    // A yes/no question; true means yes.
    virtual bool confirm(const QString &title, const QString &question) = 0;
};

#endif // VELOCITY_CORE_USERPROMPT_H
