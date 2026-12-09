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
#ifdef DEV_DIALOGUE_ONLINE_MODE
    return DEV_DIALOGUE_ONLINE_MODE != 0;
#elif defined(DEVDIALOGUE_ONLINE_MODE)
    return DEVDIALOGUE_ONLINE_MODE != 0;
#else
    return false;
#endif
}

std::string buildDefaultApiUrl() {
#ifdef DEV_DIALOGUE_DEFAULT_API_URL
    const std::string val(DEV_DIALOGUE_DEFAULT_API_URL);
    if (!val.empty()) return val;
#endif
    return "http://localhost:5238";
}

std::string buildDefaultSupabaseUrl() {
#ifdef DEV_DIALOGUE_DEFAULT_SUPABASE_URL
    const std::string val(DEV_DIALOGUE_DEFAULT_SUPABASE_URL);
    if (!val.empty()) return val;
#endif
    return "https://lzvjmonlkryljwkanexr.supabase.co";
}

std::string buildDefaultSupabaseAnonKey() {
#ifdef DEV_DIALOGUE_DEFAULT_SUPABASE_ANON_KEY
    const std::string val(DEV_DIALOGUE_DEFAULT_SUPABASE_ANON_KEY);
    if (!val.empty()) return val;
#endif
    return "";
}

void loadJsonConfigFile(
    const QString& path,
    std::string& apiBaseUrl,
    std::string& supabaseUrl,
    std::string& supabaseAnonKey,
    bool& onlineMode
) {
    if (!QFileInfo::exists(path)) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    try {
        const QByteArray raw = file.readAll();
        const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (!j.is_object()) {
            return;
        }
        if (j.contains("onlineMode") && j["onlineMode"].is_boolean()) {
            onlineMode = j["onlineMode"].get<bool>();
        } else if (j.contains("authEnabled") && j["authEnabled"].is_boolean()) {
            onlineMode = j["authEnabled"].get<bool>();
        }
        if (j.contains("apiBaseUrl") && j["apiBaseUrl"].is_string()) {
            const std::string v = j["apiBaseUrl"].get<std::string>();
            if (!v.empty()) apiBaseUrl = v;
        } else if (j.contains("apiUrl") && j["apiUrl"].is_string()) {
            const std::string v = j["apiUrl"].get<std::string>();
            if (!v.empty()) apiBaseUrl = v;
        }
        if (j.contains("supabaseUrl") && j["supabaseUrl"].is_string()) {
            const std::string v = j["supabaseUrl"].get<std::string>();
            if (!v.empty()) supabaseUrl = v;
        }
        if (j.contains("supabaseAnonKey") && j["supabaseAnonKey"].is_string()) {
            const std::string v = j["supabaseAnonKey"].get<std::string>();
            if (!v.empty()) supabaseAnonKey = v;
        }
    } catch (...) {
    }
}

void loadLocalFeatureOverrides(
    std::string& apiBaseUrl,
    std::string& supabaseUrl,
    std::string& supabaseAnonKey,
    bool& onlineMode
) {
    if (!QCoreApplication::instance()) {
        return;
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    if (appDir.isEmpty()) {
        return;
    }
    loadJsonConfigFile(QDir(appDir).filePath(QStringLiteral("app-features.json")), apiBaseUrl, supabaseUrl, supabaseAnonKey, onlineMode);
    loadJsonConfigFile(QDir(appDir).filePath(QStringLiteral("config.json")), apiBaseUrl, supabaseUrl, supabaseAnonKey, onlineMode);
}

bool parseEnvBool(const char* raw, bool fallback) {
    if (!raw) return fallback;
    const QString val = QString::fromUtf8(raw).trimmed().toLower();
    if (val == QLatin1String("1") || val == QLatin1String("true") || val == QLatin1String("on")) {
        return true;
    }
    if (val == QLatin1String("0") || val == QLatin1String("false") || val == QLatin1String("off")) {
        return false;
    }
    return fallback;
}

} // namespace

AppConfig::AppConfig()
    : m_apiBaseUrl(buildDefaultApiUrl()),
      m_supabaseUrl(buildDefaultSupabaseUrl()),
      m_supabaseAnonKey(buildDefaultSupabaseAnonKey()),
      m_offlineMode(false),
      m_onlineMode(defaultOnlineMode()) {

    loadLocalFeatureOverrides(m_apiBaseUrl, m_supabaseUrl, m_supabaseAnonKey, m_onlineMode);

    if (qEnvironmentVariableIsSet("DEV_DIALOGUE_ONLINE_MODE")) {
        m_onlineMode = parseEnvBool(qEnvironmentVariable("DEV_DIALOGUE_ONLINE_MODE").toUtf8().constData(), m_onlineMode);
    } else if (qEnvironmentVariableIsSet("DEVDIALOGUE_ONLINE_MODE")) {
        m_onlineMode = parseEnvBool(qEnvironmentVariable("DEVDIALOGUE_ONLINE_MODE").toUtf8().constData(), m_onlineMode);
    }
    if (qEnvironmentVariableIsSet("DEV_DIALOGUE_API_URL")) {
        m_apiBaseUrl = qEnvironmentVariable("DEV_DIALOGUE_API_URL").toStdString();
    }
    if (qEnvironmentVariableIsSet("DEV_DIALOGUE_SUPABASE_URL")) {
        m_supabaseUrl = qEnvironmentVariable("DEV_DIALOGUE_SUPABASE_URL").toStdString();
    }
    if (qEnvironmentVariableIsSet("DEV_DIALOGUE_SUPABASE_ANON_KEY")) {
        m_supabaseAnonKey = qEnvironmentVariable("DEV_DIALOGUE_SUPABASE_ANON_KEY").toStdString();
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
