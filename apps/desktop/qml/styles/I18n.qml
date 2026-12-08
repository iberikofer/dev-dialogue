pragma Singleton
import QtQuick

// UI-side interface language state.
// Driven by settingsVM.uiLanguage ("uk" | "en") and completely independent
// of the AI model language (settingsVM.modelLanguage).
QtObject {
    property string language: "uk"
    readonly property bool isUkrainian: language === "uk"

    function t(uk, en) {
        return isUkrainian ? uk : en
    }

    function setLanguage(code) {
        const normalized = (code === "en") ? "en" : "uk"
        if (language !== normalized) {
            language = normalized
            Qt.uiLanguage = normalized
        }
    }

    function toggle() {
        setLanguage(isUkrainian ? "en" : "uk")
    }
}
