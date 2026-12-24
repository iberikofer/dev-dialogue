#pragma once

#include <QObject>
#include <QString>
#include <memory>
#include "core/AppConfig.hpp"
#include "services/AuthService.hpp"

namespace devdialogue::viewmodels {

class AuthViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isAuthenticated READ isAuthenticated NOTIFY authStateChanged)
    Q_PROPERTY(bool isMockUser READ isMockUser NOTIFY authStateChanged)
    Q_PROPERTY(bool hasCloudSession READ hasCloudSession NOTIFY authStateChanged)
    Q_PROPERTY(bool isOfflineGuest READ isOfflineGuest NOTIFY authStateChanged)
    Q_PROPERTY(bool requiresAuth READ requiresAuth NOTIFY authStateChanged)
    Q_PROPERTY(bool isAdmin READ isAdmin NOTIFY authStateChanged)
    Q_PROPERTY(bool isAdminViewActive READ isAdminViewActive WRITE setAdminViewActive NOTIFY adminViewChanged)
    Q_PROPERTY(QString userEmail READ userEmail NOTIFY authStateChanged)
    Q_PROPERTY(QString userFullName READ userFullName NOTIFY authStateChanged)
    Q_PROPERTY(QString userNickname READ userNickname NOTIFY authStateChanged)
    Q_PROPERTY(bool leaderboardOptIn READ leaderboardOptIn NOTIFY authStateChanged)
    Q_PROPERTY(bool rememberMe READ rememberMe WRITE setRememberMe NOTIFY rememberMeChanged)
    Q_PROPERTY(bool isProfileSaving READ isProfileSaving NOTIFY profileBusyChanged)
    Q_PROPERTY(bool isLoginModalOpen READ isLoginModalOpen WRITE setLoginModalOpen NOTIFY loginModalChanged)
    Q_PROPERTY(bool isBusy READ isBusy NOTIFY busyStateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorOccurred)
    Q_PROPERTY(QString successMessage READ successMessage NOTIFY successMessageChanged)
    Q_PROPERTY(bool onlineMode READ onlineMode NOTIFY featureFlagsChanged)
    Q_PROPERTY(bool authEnabled READ authEnabled NOTIFY featureFlagsChanged)
    Q_PROPERTY(bool registrationEnabled READ registrationEnabled NOTIFY featureFlagsChanged)
    Q_PROPERTY(bool googleAuthEnabled READ googleAuthEnabled NOTIFY featureFlagsChanged)
    Q_PROPERTY(bool demoAccessEnabled READ demoAccessEnabled CONSTANT)

public:
    explicit AuthViewModel(std::shared_ptr<services::AuthService> authService,
                           std::shared_ptr<core::AppConfig> config = nullptr,
                           QObject* parent = nullptr);
    ~AuthViewModel() override = default;

    bool isAuthenticated() const;
    bool isMockUser() const;
    bool hasCloudSession() const;
    bool isOfflineGuest() const { return m_isOfflineGuest; }
    bool requiresAuth() const;
    bool isAdmin() const;
    bool isAdminViewActive() const;
    void setAdminViewActive(bool active);

    QString userEmail() const;
    QString userFullName() const;
    QString userNickname() const;
    bool leaderboardOptIn() const;

    bool rememberMe() const { return m_rememberMe; }
    void setRememberMe(bool remember);
    bool isProfileSaving() const { return m_isProfileSaving; }

    bool isLoginModalOpen() const { return m_isLoginModalOpen; }
    void setLoginModalOpen(bool open);

    bool isBusy() const { return m_isBusy; }
    QString errorMessage() const { return m_errorMessage; }
    QString successMessage() const { return m_successMessage; }

    bool onlineMode() const;
    bool authEnabled() const;
    bool registrationEnabled() const;
    bool googleAuthEnabled() const;
    bool demoAccessEnabled() const;
    void applyOnlineMode(bool enabled);
    void applyFeatureFlags(bool authEnabled, bool registrationEnabled, bool googleAuthEnabled);

    // QML-invokable actions
    Q_INVOKABLE void loginWithEmail(const QString& email, const QString& password);
    Q_INVOKABLE void registerUser(const QString& email, const QString& password, const QString& fullName);
    Q_INVOKABLE void enterOfflineMode();
    Q_INVOKABLE void saveCloudProfile(const QString& nickname, bool leaderboardOptIn);
    Q_INVOKABLE void mockLogin(const QString& roleStr = "candidate");
    Q_INVOKABLE void toggleAdminView();
    Q_INVOKABLE void logout();

signals:
    void authStateChanged();
    void adminViewChanged();
    void loginModalChanged();
    void rememberMeChanged();
    void profileBusyChanged();
    void cloudProfileSaved(bool success, const QString& message);
    void busyStateChanged();
    void errorOccurred(const QString& error);
    void successMessageChanged();
    void featureFlagsChanged();

private:
    std::shared_ptr<services::AuthService> m_authService;
    std::shared_ptr<core::AppConfig> m_config;
    bool m_isAdminViewActive{true};
    bool m_isLoginModalOpen{false};
    bool m_isOfflineGuest{false};
    bool m_rememberMe{true};
    bool m_isProfileSaving{false};
    bool m_isBusy{false};
    QString m_errorMessage;
    QString m_successMessage;
};

} // namespace devdialogue::viewmodels
