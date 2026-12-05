#ifndef VELOCITY_TESTS_FAKES_H
#define VELOCITY_TESTS_FAKES_H

// Recording fakes for the presenter tests.

#include "UserPrompt.h"

#include <QString>
#include <QStringList>

namespace VelocityTest
{

class FakePrompt : public IUserPrompt
{
public:
    void showStatus(const QString &message) override { statuses.append(message); }
    void showError(const QString &title, const QString &message) override
    {
        errors.append(title + ": " + message);
    }
    bool confirm(const QString &, const QString &question) override
    {
        questions.append(question);
        return answer;
    }

    bool answer = true;
    QStringList statuses;
    QStringList errors;
    QStringList questions;
};

} // namespace VelocityTest

#endif // VELOCITY_TESTS_FAKES_H
