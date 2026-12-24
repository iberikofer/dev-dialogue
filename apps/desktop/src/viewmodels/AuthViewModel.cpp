#include "viewmodels/AuthViewModel.hpp"

namespace devdialogue::viewmodels {

AuthViewModel::AuthViewModel(std::shared_ptr<services::AuthService> authService,
                             std::shared_ptr<core::AppConfig> config,
                             QObject* parent)
    : QObject(parent),
      m_authService(std::move(authService)),
      m_config(std::move(config)) {

    if (m_authService) {
        connect(m_authService.get(), &services::AuthService::userChanged,
                this, [this]() {
                    if (m_authService->isAuthenticated()) {
                        m_isOfflineGuest = false;
                        setLoginModalOpen(false);
                    }
                    emit authStateChanged();
                });

        connect(m_authService.get(), &services::AuthService::sessionRestoreCompleted,
                this, [this](bool restored) {
                    if (!restored && authEnabled() && !m_isOfflineGuest) {
                        setLoginModalOpen(true);
                    }
                    emit authStateChanged();
                });

        connect(m_authService.get(), &services::AuthService::authErrorOccurred,
                this, [this](const QString& err) {
                    m_errorMessage = err;
                    emit errorOccurred(m_errorMessage);
                });

        connect(m_authService.get(), &services::AuthService::emailConfirmationRequired,
                this, [this](const QString& email) {
                    m_successMessage = QStringLiteral("CONFIRM_EMAIL:%1").arg(email);
                    emit successMessageChanged();
                });
    }
}

bool AuthViewModel::isAuthenticated() const {
    return m_authService && m_authService->isAuthenticated();
}

bool AuthViewModel::isMockUser() const {
    return m_authService && m_authService->isMockUser();
}

bool AuthViewModel::hasCloudSession() const {
    return m_authService && m_authService->hasCloudSession();
}

bool AuthViewModel::requiresAuth() const {
    return authEnabled() && !isAuthenticated() && !m_isOfflineGuest;
}

bool AuthViewModel::isAdmin() const {
    return m_authService && m_authService->isAdmin();
}

bool AuthViewModel::isAdminViewActive() const {
    return m_isAdminViewActive;
}

void AuthViewModel::setAdminViewActive(bool active) {
    if (m_isAdminViewActive != active) {
        m_isAdminViewActive = active;
        emit adminViewChanged();
    }
}

QString AuthViewModel::userEmail() const {
    if (m_authService) {
        auto user = m_authService->currentUser();
        if (user.has_value()) {
            return QString::fromStdString(user->email);
        }
    }
    return QString();
}

QString AuthViewModel::userFullName() const {
    if (m_authService) {
        auto user = m_authService->currentUser();
        if (user.has_value() && user->fullName.has_value()) {
            return QString::fromStdString(user->fullName.value());
        }
    }
    return QString();
}

QString AuthViewModel::userNickname() const {
    if (m_authService) {
        auto user = m_authService->currentUser();
        if (user.has_value() && user->nickname.has_value()) {
            return QString::fromStdString(user->nickname.value());
        }
    }
    return QString();
}

bool AuthViewModel::leaderboardOptIn() const {
    if (m_authService) {
        auto user = m_authService->currentUser();
        if (user.has_value()) {
            return user->leaderboardOptIn;
        }
    }
    return false;
}

void AuthViewModel::setRememberMe(bool remember) {
    if (m_rememberMe != remember) {
        m_rememberMe = remember;
        if (m_authService) {
            m_authService->setRememberMe(remember);
        }
        emit rememberMeChanged();
    }
}

void AuthViewModel::setLoginModalOpen(bool open) {
    if (open && !authEnabled()) {
        open = false;
    }
    if (m_isLoginModalOpen != open) {
        m_isLoginModalOpen = open;
        emit loginModalChanged();
    }
}

bool AuthViewModel::onlineMode() const {
    return m_config && m_config->onlineMode();
}

bool AuthViewModel::authEnabled() const {
    return onlineMode();
}

bool AuthViewModel::registrationEnabled() const {
    return onlineMode();
}

bool AuthViewModel::googleAuthEnabled() const {
    return onlineMode();
}

bool AuthViewModel::demoAccessEnabled() const {
    return true;
}

void AuthViewModel::applyOnlineMode(bool enabled) {
    if (!m_config) {
        return;
    }
    if (m_config->onlineMode() == enabled) {
        return;
    }
    m_config->setOnlineMode(enabled);
    if (!enabled && m_isLoginModalOpen) {
        setLoginModalOpen(false);
    }
    emit featureFlagsChanged();
    emit authStateChanged();
}

void AuthViewModel::applyFeatureFlags(bool auth, bool registration, bool googleAuth) {
    applyOnlineMode(auth || registration || googleAuth);
}

void AuthViewModel::loginWithEmail(const QString& email, const QString& password) {
    if (!m_authService || !authEnabled()) return;

    m_isBusy = true;
    emit busyStateChanged();
    m_errorMessage.clear();
    emit errorOccurred(m_errorMessage);
    if (!m_successMessage.isEmpty()) {
        m_successMessage.clear();
        emit successMessageChanged();
    }

    m_authService->setRememberMe(m_rememberMe);
    m_authService->loginWithEmail(email, password, [this](bool success, const QString& error) {
        m_isBusy = false;
        emit busyStateChanged();

        if (success) {
            m_isOfflineGuest = false;
            setLoginModalOpen(false);
            emit authStateChanged();
        } else {
            m_errorMessage = error;
            emit errorOccurred(m_errorMessage);
        }
    });
}

void AuthViewModel::registerUser(const QString& email, const QString& password, const QString& fullName) {
    if (!m_authService || !registrationEnabled()) return;

    m_isBusy = true;
    emit busyStateChanged();
    m_errorMessage.clear();
    emit errorOccurred(m_errorMessage);
    if (!m_successMessage.isEmpty()) {
        m_successMessage.clear();
        emit successMessageChanged();
    }

    m_authService->setRememberMe(m_rememberMe);
    m_authService->registerUser(email, password, fullName, [this, email](bool success, bool confirmationRequired, const QString& error) {
        m_isBusy = false;
        emit busyStateChanged();

        if (success) {
            if (confirmationRequired) {
                m_successMessage = QStringLiteral("CONFIRM_EMAIL:%1").arg(email);
                emit successMessageChanged();
            } else {
                m_isOfflineGuest = false;
                setLoginModalOpen(false);
                emit authStateChanged();
            }
        } else {
            m_errorMessage = error;
            emit errorOccurred(m_errorMessage);
        }
    });
}

void AuthViewModel::enterOfflineMode() {
    m_isOfflineGuest = true;
    m_errorMessage.clear();
    emit errorOccurred(m_errorMessage);
    if (!m_successMessage.isEmpty()) {
        m_successMessage.clear();
        emit successMessageChanged();
    }
    setLoginModalOpen(false);
    emit authStateChanged();
}

void AuthViewModel::saveCloudProfile(const QString& nickname, bool leaderboardOptIn) {
    if (!m_authService || !isAuthenticated()) {
        return;
    }
    m_isProfileSaving = true;
    emit profileBusyChanged();

    m_authService->updateCloudProfile(nickname, leaderboardOptIn, [this](bool success, const QString& error) {
        m_isProfileSaving = false;
        emit profileBusyChanged();
        emit cloudProfileSaved(success, error);
    });
}

void AuthViewModel::mockLogin(const QString& roleStr) {
    if (!m_authService || !demoAccessEnabled()) return;

    m_isOfflineGuest = false;
    models::UserRole role = (roleStr.toLower() == "admin") ? models::UserRole::Admin : models::UserRole::User;
    m_authService->mockLogin(role);
    setLoginModalOpen(false);
}

void AuthViewModel::toggleAdminView() {
    setAdminViewActive(!m_isAdminViewActive);
}

void AuthViewModel::logout() {
    m_isOfflineGuest = false;
    if (m_authService) {
        m_authService->logout();
    }
    if (authEnabled()) {
        setLoginModalOpen(true);
    }
    emit authStateChanged();
}

} // namespace devdialogue::viewmodels
