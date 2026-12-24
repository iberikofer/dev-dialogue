#include "viewmodels/FormValidator.hpp"

#include <QRegularExpression>

namespace devdialogue::viewmodels {

namespace {

constexpr int MinNicknameLength = 3;
constexpr int MaxNicknameLength = 20;
constexpr int MinPasswordLength = 8;
constexpr int MaxPasswordLength = 72;

} // namespace

FormValidator::FormValidator(QObject* parent) : QObject(parent) {}

bool FormValidator::isValidNickname(const QString& text) {
    static const QRegularExpression pattern(QStringLiteral("^[a-zA-Z0-9_-]+$"));
    return text.size() >= MinNicknameLength && text.size() <= MaxNicknameLength
        && pattern.match(text).hasMatch();
}

bool FormValidator::isValidPassword(const QString& text) {
    static const QRegularExpression letter(QStringLiteral("[a-zA-Z]"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    return text.size() >= MinPasswordLength && text.size() <= MaxPasswordLength
        && letter.match(text).hasMatch() && digit.match(text).hasMatch();
}

QString FormValidator::passwordError(const QString& text, bool isUk) {
    static const QRegularExpression letter(QStringLiteral("[a-zA-Z]"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));

    if (text.size() < MinPasswordLength) {
        const int missing = MinPasswordLength - static_cast<int>(text.size());
        return isUk
            ? QStringLiteral("Пароль закороткий (%1 із %2 мін. символів — додайте ще %3).")
                  .arg(text.size()).arg(MinPasswordLength).arg(missing)
            : QStringLiteral("Password is too short (%1/%2 min characters — add %3 more).")
                  .arg(text.size()).arg(MinPasswordLength).arg(missing);
    }
    if (text.size() > MaxPasswordLength) {
        return isUk
            ? QStringLiteral("Пароль задовгий (%1 символів, максимум %2).")
                  .arg(text.size()).arg(MaxPasswordLength)
            : QStringLiteral("Password is too long (%1 characters, maximum %2).")
                  .arg(text.size()).arg(MaxPasswordLength);
    }
    const bool hasLetter = letter.match(text).hasMatch();
    const bool hasDigit = digit.match(text).hasMatch();
    if (!hasLetter && !hasDigit) {
        return isUk
            ? QStringLiteral("Пароль має містити щонайменше одну латинську літеру та одну цифру.")
            : QStringLiteral("Password must contain at least one English letter and one digit.");
    }
    if (!hasLetter) {
        return isUk
            ? QStringLiteral("У паролі немає латинських літер — додайте хоча б одну (a–z або A–Z).")
            : QStringLiteral("Password is missing letters — add at least one English letter (a–z or A–Z).");
    }
    if (!hasDigit) {
        return isUk
            ? QStringLiteral("У паролі немає цифр — додайте хоча б одну цифру (0–9).")
            : QStringLiteral("Password is missing digits — add at least one digit (0–9).");
    }
    return QString();
}

bool FormValidator::isValidEmail(const QString& text) {
    static const QRegularExpression pattern(QStringLiteral("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$"));
    return pattern.match(text).hasMatch();
}

} // namespace devdialogue::viewmodels
