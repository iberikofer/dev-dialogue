#include "services/AuthService.hpp"
#include "network/NetworkEndpoints.hpp"
#include "core/Constants.hpp"

#include <QUrl>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <nlohmann/json.hpp>

namespace devdialogue::services {

AuthService::AuthService(
    std::shared_ptr<network::ApiClient> apiClient,
    std::shared_ptr<ISecureStorage> storage,
    std::shared_ptr<core::AppConfig> config,
    QObject* parent
) : QObject(parent),
    m_apiClient(std::move(apiClient)),
    m_storage(std::move(storage)),
    m_config(std::move(config)) {

    if (m_apiClient) {
        connect(m_apiClient.get(), &network::ApiClient::unauthorizedDetected,
                this, &AuthService::handleUnauthorizedDetected);
    }
}

void AuthService::loginWithEmail(
    const QString& email,
    const QString& password,
    std::function<void(bool success, const QString& error)> callback
) {
    if (m_config->supabaseUrl().empty() || m_config->supabaseAnonKey().empty()) {
        const QString errStr = QStringLiteral("AUTH_NOT_CONFIGURED");
        if (callback) callback(false, errStr);
        emit authErrorOccurred(errStr);
        return;
    }

    QString supabaseUrl = QString::fromStdString(m_config->supabaseUrl());
    if (supabaseUrl.endsWith('/')) {
        supabaseUrl.chop(1);
    }
    QUrl url(supabaseUrl + endpoints::supabase::PasswordToken);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("apikey", QByteArray::fromStdString(m_config->supabaseAnonKey()));

    nlohmann::json body = {
        {"email", email.toStdString()},
        {"password", password.toStdString()}
    };
    QByteArray payload = QByteArray::fromStdString(body.dump());

    m_apiClient->executeRawRequest(req, "POST", payload, core::constants::StandardTimeoutMs,
        [this, callback](int statusCode, const QByteArray& data, const QString& netErr) {
            if (!netErr.isEmpty() && statusCode == 0) {
                if (callback) callback(false, netErr);
                emit authErrorOccurred(netErr);
                return;
            }

            try {
                auto j = nlohmann::json::parse(data.toStdString());
                if (statusCode >= 200 && statusCode < 300 && j.contains("access_token")) {
                    std::string access = j.at("access_token").get<std::string>();
                    std::string refresh = j.value("refresh_token", "");

                    m_apiClient->setTokens(access, refresh);

                    // Fetch user profile from ASP.NET backend
                    fetchCurrentUserProfile([this, callback](bool ok) {
                        const QString err = m_lastProfileError.isEmpty()
                            ? QStringLiteral("Failed to load user profile")
                            : QStringLiteral("Failed to load user profile: %1").arg(m_lastProfileError);
                        if (callback) callback(ok, ok ? QString() : err);
                    });
                    return;
                }

                auto err = models::ApiError::fromJson(j, statusCode);
                QString errStr = QString::fromStdString(err.message);
                if (callback) callback(false, errStr);
                emit authErrorOccurred(errStr);
            } catch (const std::exception& e) {
                QString errStr = QString("Failed to parse login response: %1").arg(e.what());
                if (callback) callback(false, errStr);
                emit authErrorOccurred(errStr);
            }
        });
}

void AuthService::registerUser(
    const QString& email,
    const QString& password,
    const QString& fullName,
    std::function<void(bool success, bool confirmationRequired, const QString& error)> callback
) {
    if (m_config->supabaseUrl().empty() || m_config->supabaseAnonKey().empty()) {
        const QString errStr = QStringLiteral("AUTH_NOT_CONFIGURED");
        if (callback) callback(false, false, errStr);
        emit authErrorOccurred(errStr);
        return;
    }

    QString supabaseUrl = QString::fromStdString(m_config->supabaseUrl());
    if (supabaseUrl.endsWith('/')) {
        supabaseUrl.chop(1);
    }
    QUrl url(supabaseUrl + endpoints::supabase::Signup);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("apikey", QByteArray::fromStdString(m_config->supabaseAnonKey()));

    nlohmann::json body = {
        {"email", email.toStdString()},
        {"password", password.toStdString()},
        {"data", {
            {"full_name", fullName.toStdString()}
        }}
    };
    QByteArray payload = QByteArray::fromStdString(body.dump());

    m_apiClient->executeRawRequest(req, "POST", payload, core::constants::StandardTimeoutMs,
        [this, email, fullName, callback](int statusCode, const QByteArray& data, const QString& netErr) {
            if (!netErr.isEmpty() && statusCode == 0) {
                if (callback) callback(false, false, netErr);
                emit authErrorOccurred(netErr);
                return;
            }

            try {
                auto j = nlohmann::json::parse(data.toStdString());
                if (statusCode >= 200 && statusCode < 300) {
                    // Check if a session was created or if email confirmation is required
                    if (j.contains("access_token") && !j["access_token"].is_null()) {
                        std::string access = j.at("access_token").get<std::string>();
                        std::string refresh = j.value("refresh_token", "");
                        m_apiClient->setTokens(access, refresh);

                        fetchCurrentUserProfile([this, fullName, callback](bool ok) {
                            // Ensure newly registered user's nickname is persisted and opted into
                            // the leaderboard automatically even if the JWT lacks a top-level name claim.
                            if (ok && m_currentUser.has_value()) {
                                const QString existingNick = m_currentUser->nickname.has_value()
                                    ? QString::fromStdString(*m_currentUser->nickname).trimmed()
                                    : QString();
                                const QString trimmedName = fullName.trimmed();
                                static const QRegularExpression kNickRe(QStringLiteral("^[a-zA-Z0-9_-]{3,20}$"));
                                if (existingNick.isEmpty() && kNickRe.match(trimmedName).hasMatch()) {
                                    updateCloudProfile(trimmedName, true, nullptr);
                                }
                            }
                            const QString err = m_lastProfileError.isEmpty()
                                ? QStringLiteral("Failed to load user profile")
                                : QStringLiteral("Failed to load user profile: %1").arg(m_lastProfileError);
                            if (callback) callback(ok, false, ok ? QString() : err);
                        });
                    } else {
                        // Email confirmation required (no session returned)
                        emit emailConfirmationRequired(email);
                        if (callback) callback(true, true, "");
                    }
                    return;
                }

                auto err = models::ApiError::fromJson(j, statusCode);
                QString errStr = QString::fromStdString(err.message);
                if (callback) callback(false, false, errStr);
                emit authErrorOccurred(errStr);
            } catch (const std::exception& e) {
                QString errStr = QString("Failed to parse registration response: %1").arg(e.what());
                if (callback) callback(false, false, errStr);
                emit authErrorOccurred(errStr);
            }
        });
}

void AuthService::refreshToken(std::function<void(bool success, const QString& error)> callback) {
    if (m_isRefreshing) {
        if (callback) callback(false, "Refresh already in flight");
        return;
    }

    std::string currentRefreshToken = m_apiClient->refreshToken();
    if (currentRefreshToken.empty()) {
        models::ApiError err{401, "No refresh token available", "", false};
        m_apiClient->onRefreshFailed(err);
        if (callback) callback(false, "No refresh token available");
        return;
    }

    m_isRefreshing = true;

    QString supabaseUrl = QString::fromStdString(m_config->supabaseUrl());
    if (supabaseUrl.endsWith('/')) {
        supabaseUrl.chop(1);
    }
    QUrl url(supabaseUrl + endpoints::supabase::RefreshToken);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("apikey", QByteArray::fromStdString(m_config->supabaseAnonKey()));

    nlohmann::json body = {
        {"refresh_token", currentRefreshToken}
    };
    QByteArray payload = QByteArray::fromStdString(body.dump());

    m_apiClient->executeRawRequest(req, "POST", payload, core::constants::StandardTimeoutMs,
        [this, callback](int statusCode, const QByteArray& data, const QString& netErr) {
            m_isRefreshing = false;

            if (!netErr.isEmpty() && statusCode == 0) {
                models::ApiError err{0, netErr.toStdString(), "", true};
                m_apiClient->onRefreshFailed(err);
                if (callback) callback(false, netErr);
                return;
            }

            try {
                auto j = nlohmann::json::parse(data.toStdString());
                if (statusCode >= 200 && statusCode < 300 && j.contains("access_token")) {
                    std::string newAccess = j.at("access_token").get<std::string>();
                    std::string newRefresh = j.value("refresh_token", "");

                    m_apiClient->onRefreshSucceeded(newAccess, newRefresh);
                    if (callback) callback(true, "");
                    return;
                }

                auto err = models::ApiError::fromJson(j, statusCode);
                m_apiClient->onRefreshFailed(err);
                if (callback) callback(false, QString::fromStdString(err.message));
            } catch (const std::exception& e) {
                models::ApiError err{statusCode, e.what(), data.toStdString(), false};
                m_apiClient->onRefreshFailed(err);
                if (callback) callback(false, e.what());
            }
        });
}

void AuthService::restoreSession(std::function<void(bool success)> callback) {
    if (m_apiClient->accessToken().empty()) {
        emit sessionRestoreCompleted(false);
        if (callback) callback(false);
        return;
    }

    fetchCurrentUserProfile([this, callback](bool ok) {
        if (ok) {
            emit sessionRestoreCompleted(true);
            if (callback) callback(true);
        } else {
            // Access token might be expired, attempt single refresh
            refreshToken([this, callback](bool refreshOk, const QString&) {
                if (refreshOk) {
                    fetchCurrentUserProfile([this, callback](bool profileOk) {
                        if (!profileOk) {
                            m_apiClient->clearTokens();
                        }
                        emit sessionRestoreCompleted(profileOk);
                        if (callback) callback(profileOk);
                    });
                } else {
                    m_apiClient->clearTokens();
                    emit sessionRestoreCompleted(false);
                    if (callback) callback(false);
                }
            });
        }
    });
}

void AuthService::setRememberMe(bool remember) {
    if (m_apiClient) {
        m_apiClient->setPersistTokens(remember);
    }
}

bool AuthService::rememberMe() const {
    return !m_apiClient || m_apiClient->persistTokens();
}

void AuthService::fetchCurrentUserProfile(std::function<void(bool success)> callback) {
    m_apiClient->get<models::AuthMeResponse>(endpoints::api::AuthMe,
        [this, callback](const std::variant<models::AuthMeResponse, models::ApiError>& res) {
            if (std::holds_alternative<models::AuthMeResponse>(res)) {
                m_lastProfileError.clear();
                const auto& me = std::get<models::AuthMeResponse>(res);
                models::UserProfile profile;
                profile.id = me.id;
                profile.email = me.email;
                profile.fullName = me.fullName;
                profile.nickname = me.nickname;
                profile.avatarUrl = me.avatarUrl;
                profile.role = me.role;
                profile.leaderboardOptIn = me.leaderboardOptIn;

                m_currentUser = profile;
                emit userChanged();
                if (callback) callback(true);
            } else {
                const auto& err = std::get<models::ApiError>(res);
                m_lastProfileError = QString::fromStdString(err.message);
                if (callback) callback(false);
            }
        });
}

void AuthService::updateCloudProfile(
    const QString& nickname,
    bool leaderboardOptIn,
    std::function<void(bool success, const QString& error)> callback
) {
    if (!m_apiClient) {
        if (callback) callback(false, QStringLiteral("Client not initialized"));
        return;
    }

    models::UpdateCloudProfileRequest req;
    const QString trimmed = nickname.trimmed();
    if (!trimmed.isEmpty()) {
        req.nickname = trimmed.toStdString();
    }
    req.leaderboardOptIn = leaderboardOptIn;

    m_apiClient->put<models::UpdateCloudProfileRequest, models::AuthMeResponse>(
        endpoints::api::AuthProfile,
        req,
        [this, callback](const std::variant<models::AuthMeResponse, models::ApiError>& res) {
            if (std::holds_alternative<models::AuthMeResponse>(res)) {
                m_lastProfileError.clear();
                const auto& me = std::get<models::AuthMeResponse>(res);
                if (m_currentUser.has_value()) {
                    m_currentUser->nickname = me.nickname;
                    m_currentUser->leaderboardOptIn = me.leaderboardOptIn;
                    m_currentUser->fullName = me.fullName;
                } else {
                    models::UserProfile profile;
                    profile.id = me.id;
                    profile.email = me.email;
                    profile.fullName = me.fullName;
                    profile.nickname = me.nickname;
                    profile.avatarUrl = me.avatarUrl;
                    profile.role = me.role;
                    profile.leaderboardOptIn = me.leaderboardOptIn;
                    m_currentUser = profile;
                }
                emit userChanged();
                if (callback) callback(true, QString());
            } else {
                const auto& err = std::get<models::ApiError>(res);
                const QString msg = !err.code.empty()
                                        ? QString::fromStdString(err.code)
                                        : QString::fromStdString(err.message);
                if (callback) callback(false, msg);
            }
        });
}

void AuthService::mockLogin(models::UserRole role) {
    const models::UserRole effectiveRole = role;

    models::UserProfile mockUser;
    mockUser.id = "mock-user-123";
    mockUser.email = (effectiveRole == models::UserRole::Admin) ? "admin@devdialogue.local" : "candidate@devdialogue.local";
    mockUser.fullName = (effectiveRole == models::UserRole::Admin) ? "Mock Administrator" : "Mock Candidate";
    mockUser.role = effectiveRole;
    mockUser.dailyInterviewsCount = 0;
    mockUser.createdAt = "2026-01-01T00:00:00Z";

    if (m_apiClient) {
        m_apiClient->clearTokens();
    }
    m_currentUser = mockUser;
    emit userChanged();
}

void AuthService::logout() {
    m_currentUser = std::nullopt;
    if (m_apiClient) {
        m_apiClient->clearTokens();
    }
    emit userChanged();
}

void AuthService::handleUnauthorizedDetected() {
    if (m_isRefreshing) {
        return;
    }
    if (!m_apiClient->refreshToken().empty()) {
        refreshToken([this](bool ok, const QString&) {
            if (!ok) {
                logout();
                emit sessionExpired();
            }
        });
    } else {
        models::ApiError err;
        err.statusCode = 401;
        err.message = "AUTH_REQUIRED";
        m_apiClient->clearRefreshQueue(err);
        logout();
        emit sessionExpired();
    }
}

} // namespace devdialogue::services
