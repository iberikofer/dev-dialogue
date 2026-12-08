#include "core/AppConfig.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdlib>
#include <nlohmann/json.hpp>

namespace devdialogue::core {

namespace {

bool defaultOnlineMode() {
#ifdef DEVDIALOGUE_ONLINE_MODE
    return DEVDIALOGUE_ONLINE_MODE != 0;
#else
    return false;
#endif
}

void loadLocalFeatureOverrides(bool& onlineMode) {
    if (!QCoreApplication::instance()) {
        return;
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    if (appDir.isEmpty()) {
        return;
    }
    const QString candidate = QDir(appDir).filePath(QStringLiteral("app-features.json"));
    if (!QFileInfo::exists(candidate)) {
        return;
    }
    QFile file(candidate);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    try {
        const QByteArray raw = file.readAll();
        const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (j.is_object()) {
            if (j.contains("onlineMode") && j["onlineMode"].is_boolean()) {
                onlineMode = j["onlineMode"].get<bool>();
            } else if (j.contains("authEnabled") && j["authEnabled"].is_boolean()) {
                onlineMode = j["authEnabled"].get<bool>();
            }
        }
    } catch (...) {
    }
}

} // namespace

AppConfig::AppConfig()
    : m_apiBaseUrl("http://localhost:5238"),
      m_supabaseUrl("https://lzvjmonlkryljwkanexr.supabase.co"),
      m_supabaseAnonKey(""),
      m_offlineMode(false),
      m_onlineMode(defaultOnlineMode()) {

    loadLocalFeatureOverrides(m_onlineMode);

    if (const char* envUrl = std::getenv("DEV_DIALOGUE_API_URL")) {
        m_apiBaseUrl = envUrl;
    }
    if (const char* envSbUrl = std::getenv("DEV_DIALOGUE_SUPABASE_URL")) {
        m_supabaseUrl = envSbUrl;
    }
    if (const char* envAnon = std::getenv("DEV_DIALOGUE_SUPABASE_ANON_KEY")) {
        m_supabaseAnonKey = envAnon;
    }
}

std::string AppConfig::apiBaseUrl() const { return m_apiBaseUrl; }
void AppConfig::setApiBaseUrl(const std::string& url) { m_apiBaseUrl = url; }

std::string AppConfig::supabaseUrl() const { return m_supabaseUrl; }
void AppConfig::setSupabaseUrl(const std::string& url) { m_supabaseUrl = url; }

std::string AppConfig::supabaseAnonKey() const { return m_supabaseAnonKey; }
void AppConfig::setSupabaseAnonKey(const std::string& key) { m_supabaseAnonKey = key; }

bool AppConfig::isOfflineModeEnabled() const { return m_offlineMode; }
void AppConfig::setOfflineModeEnabled(bool enabled) { m_offlineMode = enabled; }

bool AppConfig::onlineMode() const { return m_onlineMode; }
void AppConfig::setOnlineMode(bool enabled) { m_onlineMode = enabled; }

} // namespace devdialogue::core
