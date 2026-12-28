#pragma once

#include <QSet>
#include <QTimer>
#include <memory>

#include "core/AppConfig.hpp"
#include "network/ApiClient.hpp"
#include "services/AuthService.hpp"
#include "services/ICloudSyncService.hpp"
#include "services/InterviewService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::services {

class CloudSyncService : public ICloudSyncService {
    Q_OBJECT

public:
    CloudSyncService(
        std::shared_ptr<core::AppConfig> config,
        std::shared_ptr<network::ApiClient> apiClient,
        std::shared_ptr<AuthService> authService,
        std::shared_ptr<InterviewService> interviewService,
        std::shared_ptr<LocalStore> store,
        QObject* parent = nullptr
    );
    ~CloudSyncService() override = default;

    void enqueueCompletedInterview(const QString& interviewId) override;
    void syncNow(bool includeFailed = false) override;

    bool isSyncing() const override { return m_isSyncing; }
    int pendingCount() const override;
    int failedCount() const override;
    QString lastError() const override { return m_lastError; }

    QString statusForInterview(const QString& interviewId) const override;
    QString cloudIdForInterview(const QString& interviewId) const override;
    QString errorForInterview(const QString& interviewId) const override;
    bool isKnownCloudDuplicate(const QString& cloudInterviewId) const override;

private:
    QString currentAuthenticatedUserId() const;
    QString cloudSyncEndpointUrl() const;
    std::optional<models::CloudSyncQueueItem> nextEligibleItem(const QString& userId, bool includeFailed) const;
    void processNext(const QString& userId, bool includeFailed);
    void sendSyncPayload(models::CloudSyncQueueItem item, const QString& userId, bool includeFailed);
    void finishSyncRun();
    void scheduleNextRetryTimer(const QString& userId);
    static qint64 backoffSecondsForAttempt(int priorRetries);

    std::shared_ptr<core::AppConfig> m_config;
    std::shared_ptr<network::ApiClient> m_apiClient;
    std::shared_ptr<AuthService> m_authService;
    std::shared_ptr<InterviewService> m_interviewService;
    std::shared_ptr<LocalStore> m_store;

    QTimer m_retryTimer;
    QSet<QString> m_attemptedInRun;
    bool m_isSyncing{false};
    bool m_pausedForAuth{false};
    bool m_resyncRequested{false};
    bool m_resyncIncludeFailed{false};
    QString m_lastError;
};

} // namespace devdialogue::services
