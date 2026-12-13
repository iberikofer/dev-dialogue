#pragma once

#include <string>

namespace devdialogue::core {

class AppConfig {
public:
    AppConfig();

    std::string apiBaseUrl() const;
    void setApiBaseUrl(const std::string& url);

    std::string cloudApiBaseUrl() const;
    void setCloudApiBaseUrl(const std::string& url);

    std::string supabaseUrl() const;
    void setSupabaseUrl(const std::string& url);

    std::string supabaseAnonKey() const;
    void setSupabaseAnonKey(const std::string& key);

    bool isOfflineModeEnabled() const;
    void setOfflineModeEnabled(bool enabled);

    bool onlineMode() const;
    void setOnlineMode(bool enabled);

    bool authEnabled() const { return onlineMode(); }
    void setAuthEnabled(bool enabled) { setOnlineMode(enabled); }

    bool registrationEnabled() const { return onlineMode(); }
    void setRegistrationEnabled(bool enabled) { setOnlineMode(enabled); }

    bool googleAuthEnabled() const { return onlineMode(); }
    void setGoogleAuthEnabled(bool enabled) { setOnlineMode(enabled); }

private:
    std::string m_apiBaseUrl;
    std::string m_cloudApiBaseUrl;
    std::string m_supabaseUrl;
    std::string m_supabaseAnonKey;
    bool m_offlineMode{false};
    bool m_onlineMode{false};
};

} // namespace devdialogue::core
