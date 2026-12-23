#pragma once

#include <QString>

namespace devdialogue::services {

// Windows privacy settings for the microphone, as read from the registry
// ConsentStore\microphone "Value" entries: "Allow", "Deny" or empty when unset.
// `user` is "Microphone access" for this user, `desktopApps` the NonPackaged key
// ("Let desktop apps access your microphone", which covers this app), `machine`
// the device-wide switch. Any "Deny" blocks recording.
inline bool micConsentAllows(const QString& user, const QString& desktopApps, const QString& machine) {
    for (const QString& value : {user, desktopApps, machine}) {
        if (value.compare(QStringLiteral("Deny"), Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    return true;
}

} // namespace devdialogue::services
