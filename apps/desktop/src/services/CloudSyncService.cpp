#include "services/CloudSyncService.hpp"

#include <QDateTime>
#include <QPointer>
#include <QUrl>
#include <algorithm>
#include <limits>
#include <variant>

#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::services {

namespace {

constexpr int MaxSyncPayloadBytes = 256 * 1024;

QString normalizeBaseUrl(std::string raw) {
    QString url = QString::fromStdString(std::move(raw)).trimmed();
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

bool isLoopbackUrl(const QString& urlString) {
    const QUrl url(urlString);
    const QString host = url.host().trimmed().toLower();
    return host == QLatin1String("localhost") ||
           host == QLatin1String("127.0.0.1") ||
           host == QLatin1String("::1");
}

} // namespace

CloudSyncService::CloudSyncService(
    std::shared_ptr<core::AppConfig> config,
    std::shared_ptr<network::ApiClient> apiClient,
    std::shared_ptr<AuthService> authService,
    std::shared_ptr<InterviewService> interviewService,
    std::shared_ptr<LocalStore> store,
    QObject* parent)
    : ICloudSyncService(parent),
      m_config(std::move(config)),
      m_apiClient(std::move(apiClient)),
      m_authService(std::move(authService)),
      m_interviewService(std::move(interviewService)),
      m_store(std::move(store)) {
    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, [this]() {
        syncNow(false);
    });

    if (m_authService) {
        connect(m_authService.get(), &AuthService::userChanged, this, [this]() {
            m_pausedForAuth = false;
            m_lastError.clear();
            emit syncStateChanged();
            syncNow(false);
        });
    }

    if (m_store) {
        connect(m_store.get(), &LocalStore::profileChanged, this, [this]() {
            emit syncStateChanged();
        });
        connect(m_store.get(), &LocalStore::cloudSyncChanged, this, [this]() {
            emit syncStateChanged();
        });
    }
}

QString CloudSyncService::currentAuthenticatedUserId() const {
    if (!m_authService || !m_authService->isAuthenticated()) {
        return {};
    }
    const auto user = m_authService->currentUser();
    if (!user.has_value() || user->id.empty()) {
        return {};
    }
    return QString::fromStdString(user->id).trimmed();
}

QString CloudSyncService::cloudSyncEndpointUrl() const {
    if (!m_config) {
        return {};
    }
    const QString cloudBase = normalizeBaseUrl(m_config->cloudApiBaseUrl());
    if (cloudBase.isEmpty() || isLoopbackUrl(cloudBase)) {
        // Never send cloud sync requests to a local loopback API.
        return {};
    }
    return cloudBase + QStringLiteral("/api/interviews/sync");
}

qint64 CloudSyncService::backoffSecondsForAttempt(int priorRetries) {
    switch (priorRetries) {
    case 0:
        return 60;       // 1 min
    case 1:
        return 300;      // 5 min
    case 2:
        return 1800;     // 30 min
    default:
        return 86400;    // 24 hours
    }
}

void CloudSyncService::enqueueCompletedInterview(const QString& interviewId) {
    if (interviewId.trimmed().isEmpty() || viewmodels::support::isOfflineSessionId(interviewId)) {
        return;
    }
    const QString userId = currentAuthenticatedUserId();
    if (userId.isEmpty() || !m_store || !m_interviewService) {
        // Guest / offline mode: never queue or send cloud sync requests.
        return;
    }

    if (const auto existing = m_store->cloudSyncItem(interviewId);
        existing.has_value() && existing->userId == userId &&
        existing->status == models::CloudSyncStatus::Synced) {
        return;
    }

    QPointer<CloudSyncService> self(this);
    m_interviewService->getInterview(
        interviewId,
        [self, interviewId, userId](const std::variant<models::InterviewDetail, models::ApiError>& result) {
            if (!self || !self->m_store) {
                return;
            }
            // Verify the same authenticated user is still signed in.
            if (self->currentAuthenticatedUserId() != userId) {
                return;
            }
            const auto* detail = std::get_if<models::InterviewDetail>(&result);
            if (!detail || !detail->feedback.has_value()) {
                return;
            }

            models::SyncInterviewRequest payload;
            payload.clientInterviewId = interviewId.left(64).toStdString();
            payload.direction = detail->direction == models::InterviewDirection::Unknown
                ? models::InterviewDirection::Frontend
                : detail->direction;
            payload.level = detail->level == models::InterviewLevel::Unknown
                ? models::InterviewLevel::Junior
                : detail->level;
            payload.language = detail->language == models::InterviewLanguage::Unknown
                ? models::InterviewLanguage::Uk
                : detail->language;
            payload.stage = detail->stage == models::InterviewStage::Unknown
                ? models::InterviewStage::HardSkills
                : detail->stage;
            payload.score = std::clamp(detail->score.value_or(detail->feedback->score), 0, 100);
            payload.questionCount = std::clamp(std::max(1, detail->questionCount), 1, 50);

            const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
            QDateTime completedDt = QDateTime::fromString(
                QString::fromStdString(detail->updatedAt), Qt::ISODateWithMs);
            if (!completedDt.isValid()) {
                completedDt = QDateTime::fromString(QString::fromStdString(detail->updatedAt), Qt::ISODate);
            }
            if (!completedDt.isValid()) {
                completedDt = nowUtc;
            }
            QDateTime startedDt = QDateTime::fromString(
                QString::fromStdString(detail->createdAt), Qt::ISODateWithMs);
            if (!startedDt.isValid()) {
                startedDt = QDateTime::fromString(QString::fromStdString(detail->createdAt), Qt::ISODate);
            }
            if (!startedDt.isValid() || startedDt > completedDt) {
                startedDt = completedDt;
            }

            payload.startedAt = startedDt.toUTC().toString(Qt::ISODate).toStdString();
            payload.completedAt = completedDt.toUTC().toString(Qt::ISODate).toStdString();
            payload.transcript = detail->transcript;
            payload.feedback = *detail->feedback;

            models::CloudSyncQueueItem item;
            item.clientInterviewId = interviewId;
            item.userId = userId;
            item.status = models::CloudSyncStatus::Pending;
            item.retryCount = 0;
            item.nextRetryAtIso.clear();
            item.lastError.clear();
            item.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            item.payload = std::move(payload);

            self->m_store->upsertCloudSyncItem(item);
            self->syncNow(false);
        });
}

void CloudSyncService::syncNow(bool includeFailed) {
    if (m_isSyncing) {
        m_resyncRequested = true;
        if (includeFailed) {
            m_resyncIncludeFailed = true;
        }
        return;
    }

    const QString userId = currentAuthenticatedUserId();
    if (userId.isEmpty() || !m_store || !m_apiClient) {
        return;
    }

    if (m_pausedForAuth && !includeFailed) {
        return;
    }
    if (includeFailed) {
        m_pausedForAuth = false;
    }

    const QString endpointUrl = cloudSyncEndpointUrl();
    if (endpointUrl.isEmpty()) {
        return;
    }

    if (!nextEligibleItem(userId, includeFailed).has_value()) {
        scheduleNextRetryTimer(userId);
        return;
    }

    m_retryTimer.stop();
    m_attemptedInRun.clear();
    m_isSyncing = true;
    m_lastError.clear();
    emit syncStateChanged();

    processNext(userId, includeFailed);
}

std::optional<models::CloudSyncQueueItem> CloudSyncService::nextEligibleItem(
    const QString& userId,
    bool includeFailed) const {
    if (!m_store || userId.isEmpty()) {
        return std::nullopt;
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId != userId || m_attemptedInRun.contains(item.clientInterviewId)) {
            continue;
        }
        if (item.status == models::CloudSyncStatus::Pending) {
            if (item.nextRetryAtIso.isEmpty()) {
                return item;
            }
            const QDateTime due = QDateTime::fromString(item.nextRetryAtIso, Qt::ISODate);
            if (!due.isValid() || due <= now) {
                return item;
            }
        } else if (includeFailed && item.status == models::CloudSyncStatus::Failed) {
            return item;
        }
    }
    return std::nullopt;
}

void CloudSyncService::processNext(const QString& userId, bool includeFailed) {
    if (currentAuthenticatedUserId() != userId) {
        finishSyncRun();
        return;
    }

    const auto maybeItem = nextEligibleItem(userId, includeFailed);
    if (!maybeItem.has_value()) {
        finishSyncRun();
        return;
    }

    models::CloudSyncQueueItem item = *maybeItem;
    m_attemptedInRun.insert(item.clientInterviewId);
    const nlohmann::json serialized = item.payload;
    if (serialized.dump().size() > MaxSyncPayloadBytes) {
        item.status = models::CloudSyncStatus::Failed;
        item.lastError = QStringLiteral("Payload exceeds the 256 KB sync limit.");
        item.nextRetryAtIso.clear();
        item.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        m_store->upsertCloudSyncItem(item);
        m_lastError = item.lastError;
        processNext(userId, includeFailed);
        return;
    }

    const QString url = cloudSyncEndpointUrl();
    if (url.isEmpty()) {
        finishSyncRun();
        return;
    }

    QPointer<CloudSyncService> self(this);
    m_apiClient->post<models::SyncInterviewRequest, models::SyncInterviewResponse>(
        url,
        item.payload,
        [self, item, userId, includeFailed](
            const std::variant<models::SyncInterviewResponse, models::ApiError>& res) mutable {
            if (!self || !self->m_store) {
                return;
            }
            if (self->currentAuthenticatedUserId() != userId) {
                self->finishSyncRun();
                return;
            }

            const QDateTime now = QDateTime::currentDateTimeUtc();
            const QString nowIso = now.toString(Qt::ISODate);

            if (const auto* ok = std::get_if<models::SyncInterviewResponse>(&res)) {
                item.status = models::CloudSyncStatus::Synced;
                item.cloudId = QString::fromStdString(ok->interviewId);
                item.lastError.clear();
                item.nextRetryAtIso.clear();
                item.updatedAtIso = nowIso;
                self->m_store->upsertCloudSyncItem(item);
                emit self->interviewSynced(item.clientInterviewId, item.cloudId);
                self->processNext(userId, includeFailed);
                return;
            }

            const auto& err = std::get<models::ApiError>(res);
            const QString errMsg = err.message.empty()
                ? QStringLiteral("HTTP %1").arg(err.statusCode)
                : QString::fromStdString(err.message);
            self->m_lastError = errMsg;

            if (err.statusCode == 401) {
                // ApiClient already attempted one token refresh; pause until user signs in again.
                self->m_pausedForAuth = true;
                self->finishSyncRun();
                return;
            }

            if (err.statusCode == 400 || err.statusCode == 413) {
                item.status = models::CloudSyncStatus::Failed;
                item.lastError = errMsg;
                item.nextRetryAtIso.clear();
                item.updatedAtIso = nowIso;
                self->m_store->upsertCloudSyncItem(item);
                self->processNext(userId, includeFailed);
                return;
            }

            // 404, 429, 5xx, or network error: keep pending with exponential backoff.
            const qint64 delaySec = backoffSecondsForAttempt(item.retryCount);
            item.status = models::CloudSyncStatus::Pending;
            item.retryCount += 1;
            item.nextRetryAtIso = now.addSecs(delaySec).toString(Qt::ISODate);
            item.lastError = errMsg;
            item.updatedAtIso = nowIso;
            self->m_store->upsertCloudSyncItem(item);

            if (err.isNetworkDown || err.statusCode == 0 || err.statusCode == 404 || err.statusCode == 429 || err.statusCode >= 500) {
                // Stop batch on transient outage or missing endpoint so remaining items wait for backoff/recovery.
                self->finishSyncRun();
                return;
            }

            self->processNext(userId, includeFailed);
        });
}

void CloudSyncService::finishSyncRun() {
    m_isSyncing = false;
    m_attemptedInRun.clear();
    emit syncStateChanged();

    const QString userId = currentAuthenticatedUserId();
    if (m_resyncRequested && !userId.isEmpty() && !m_pausedForAuth) {
        const bool includeFailed = m_resyncIncludeFailed;
        m_resyncRequested = false;
        m_resyncIncludeFailed = false;
        syncNow(includeFailed);
        return;
    }

    m_resyncRequested = false;
    m_resyncIncludeFailed = false;
    scheduleNextRetryTimer(userId);
}

void CloudSyncService::scheduleNextRetryTimer(const QString& userId) {
    m_retryTimer.stop();
    if (!m_store || userId.isEmpty() || m_pausedForAuth) {
        return;
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    qint64 minDelayMs = std::numeric_limits<qint64>::max();

    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId != userId || item.status != models::CloudSyncStatus::Pending) {
            continue;
        }
        if (item.nextRetryAtIso.isEmpty()) {
            minDelayMs = 1000;
            break;
        }
        const QDateTime due = QDateTime::fromString(item.nextRetryAtIso, Qt::ISODate);
        if (!due.isValid()) {
            minDelayMs = 1000;
            break;
        }
        const qint64 ms = std::max<qint64>(1000, now.msecsTo(due));
        minDelayMs = std::min(minDelayMs, ms);
    }

    if (minDelayMs < std::numeric_limits<qint64>::max()) {
        // Clamp to max int ms (~24 days) for QTimer::start(int).
        const int clamped = static_cast<int>(std::min<qint64>(minDelayMs, 24LL * 60 * 60 * 1000));
        m_retryTimer.start(clamped);
    }
}

int CloudSyncService::pendingCount() const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty()) {
        return 0;
    }
    int count = 0;
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId && item.status == models::CloudSyncStatus::Pending) {
            ++count;
        }
    }
    return count;
}

int CloudSyncService::failedCount() const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty()) {
        return 0;
    }
    int count = 0;
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId && item.status == models::CloudSyncStatus::Failed) {
            ++count;
        }
    }
    return count;
}

QString CloudSyncService::statusForInterview(const QString& interviewId) const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty() || interviewId.isEmpty()) {
        return {};
    }
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId &&
            (item.clientInterviewId == interviewId ||
             (!item.cloudId.isEmpty() && item.cloudId == interviewId))) {
            return models::cloudSyncStatusToString(item.status);
        }
    }
    return {};
}

QString CloudSyncService::cloudIdForInterview(const QString& interviewId) const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty() || interviewId.isEmpty()) {
        return {};
    }
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId && item.clientInterviewId == interviewId) {
            return item.cloudId;
        }
    }
    return {};
}

QString CloudSyncService::errorForInterview(const QString& interviewId) const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty() || interviewId.isEmpty()) {
        return {};
    }
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId && item.clientInterviewId == interviewId) {
            return item.lastError;
        }
    }
    return {};
}

bool CloudSyncService::isKnownCloudDuplicate(const QString& cloudInterviewId) const {
    const QString userId = currentAuthenticatedUserId();
    if (!m_store || userId.isEmpty() || cloudInterviewId.isEmpty()) {
        return false;
    }
    for (const auto& item : m_store->cloudSyncItems()) {
        if (item.userId == userId &&
            item.status == models::CloudSyncStatus::Synced &&
            !item.cloudId.isEmpty() &&
            item.cloudId == cloudInterviewId &&
            item.clientInterviewId != cloudInterviewId) {
            return true;
        }
    }
    return false;
}

} // namespace devdialogue::services
