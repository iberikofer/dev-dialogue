#include "services/CloudSyncService.hpp"

#include <QDateTime>
#include <QDebug>
#include <QLocale>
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

bool preferUkrainianText(models::InterviewLanguage lang) {
    if (lang == models::InterviewLanguage::Uk) {
        return true;
    }
    if (lang == models::InterviewLanguage::En) {
        return false;
    }
    return QLocale::system().language() == QLocale::Ukrainian;
}

bool hasCandidateAnswer(const std::vector<models::InterviewMessage>& transcript) {
    for (const auto& msg : transcript) {
        if (msg.role == "user" && !QString::fromStdString(msg.content).trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

QDateTime parseIsoUtcOrNow(const std::string& raw, const QDateTime& fallbackUtc) {
    QDateTime dt = QDateTime::fromString(QString::fromStdString(raw), Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(QString::fromStdString(raw), Qt::ISODate);
    }
    return dt.isValid() ? dt.toUTC() : fallbackUtc;
}

std::optional<models::SyncInterviewRequest> buildPayloadFromDetail(
    const QString& interviewId,
    const models::InterviewDetail& detail,
    QString* outIneligibleReason) {
    const bool uk = preferUkrainianText(detail.language);
    if (detail.status == models::InterviewStatus::Abandoned || !hasCandidateAnswer(detail.transcript)) {
        if (outIneligibleReason) {
            *outIneligibleReason = uk
                ? QStringLiteral("Співбесіда без жодної відповіді не підлягає синхронізації з хмарою.")
                : QStringLiteral("Interview with no answers is not eligible for cloud sync.");
        }
        return std::nullopt;
    }
    if (!detail.feedback.has_value()) {
        if (outIneligibleReason) {
            *outIneligibleReason = uk
                ? QStringLiteral("Неможливо синхронізувати співбесіду без сформованого звіту.")
                : QStringLiteral("Interview without generated feedback cannot be synced.");
        }
        return std::nullopt;
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    QDateTime completedDt = parseIsoUtcOrNow(detail.updatedAt, nowUtc);
    if (completedDt > nowUtc.addSecs(60)) {
        completedDt = nowUtc;
    }
    QDateTime startedDt = parseIsoUtcOrNow(detail.createdAt, completedDt);
    if (startedDt > completedDt) {
        startedDt = completedDt;
    }

    models::SyncInterviewRequest payload;
    payload.clientInterviewId = interviewId.trimmed().left(64).toStdString();
    payload.direction = detail.direction == models::InterviewDirection::Unknown
        ? models::InterviewDirection::Frontend
        : detail.direction;
    payload.level = (detail.level == models::InterviewLevel::Unknown || detail.level == models::InterviewLevel::Trainee)
        ? models::InterviewLevel::Junior
        : detail.level;
    payload.language = detail.language == models::InterviewLanguage::Unknown
        ? models::InterviewLanguage::Uk
        : detail.language;
    payload.stage = detail.stage == models::InterviewStage::Unknown
        ? models::InterviewStage::HardSkills
        : detail.stage;
    payload.score = std::clamp(detail.score.value_or(detail.feedback->score), 0, 100);
    payload.questionCount = std::clamp(std::max(1, detail.questionCount), 1, 50);
    payload.startedAt = startedDt.toString(Qt::ISODate).toStdString();
    payload.completedAt = completedDt.toString(Qt::ISODate).toStdString();
    payload.transcript = detail.transcript;
    payload.feedback = *detail.feedback;
    return payload;
}

void normalizeFallbackPayload(models::SyncInterviewRequest& payload, const QString& clientInterviewId) {
    if (payload.clientInterviewId.empty()) {
        payload.clientInterviewId = clientInterviewId.trimmed().left(64).toStdString();
    }
    if (payload.direction == models::InterviewDirection::Unknown) {
        payload.direction = models::InterviewDirection::Frontend;
    }
    if (payload.level == models::InterviewLevel::Unknown || payload.level == models::InterviewLevel::Trainee) {
        payload.level = models::InterviewLevel::Junior;
    }
    if (payload.language == models::InterviewLanguage::Unknown) {
        payload.language = models::InterviewLanguage::Uk;
    }
    if (payload.stage == models::InterviewStage::Unknown) {
        payload.stage = models::InterviewStage::HardSkills;
    }
    payload.score = std::clamp(payload.score, 0, 100);
    payload.questionCount = std::clamp(std::max(1, payload.questionCount), 1, 50);

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    QDateTime completedDt = parseIsoUtcOrNow(payload.completedAt, nowUtc);
    if (completedDt > nowUtc.addSecs(60)) {
        completedDt = nowUtc;
    }
    QDateTime startedDt = parseIsoUtcOrNow(payload.startedAt, completedDt);
    if (startedDt > completedDt) {
        startedDt = completedDt;
    }
    payload.startedAt = startedDt.toString(Qt::ISODate).toStdString();
    payload.completedAt = completedDt.toString(Qt::ISODate).toStdString();
}

QString localizeValidationRule(const QString& field, const QString& rule, bool uk) {
    const QString f = field.trimmed();
    const QString r = rule.trimmed();
    if (r == QLatin1String("unsupported_value")) {
        return uk ? QStringLiteral("непідтримуване значення поля «%1»").arg(f)
                  : QStringLiteral("unsupported value for field '%1'").arg(f);
    }
    if (r == QLatin1String("within_last_90_days_and_not_future")) {
        return uk ? QStringLiteral("дата завершення (%1) має бути за останні 90 днів і не в майбутньому").arg(f)
                  : QStringLiteral("completion time (%1) must be within the last 90 days and not in the future").arg(f);
    }
    if (r == QLatin1String("must_not_exceed_completedAt")) {
        return uk ? QStringLiteral("дата початку (%1) пізніша за дату завершення").arg(f)
                  : QStringLiteral("start time (%1) is later than completion time").arg(f);
    }
    if (r == QLatin1String("range_0_to_100") || r == QLatin1String("range_1_to_50")) {
        return uk ? QStringLiteral("значення «%1» поза допустимим діапазоном (%2)").arg(f, r)
                  : QStringLiteral("field '%1' is out of range (%2)").arg(f, r);
    }
    return uk ? QStringLiteral("%1 (%2)").arg(f, r)
              : QStringLiteral("%1 (%2)").arg(f, r);
}

QString formatSyncErrorMessage(const models::ApiError& err, bool uk) {
    if (err.statusCode == 400) {
        QStringList parts;
        QStringList logParts;
        for (const auto& [field, rule] : err.validationDetails) {
            const QString f = QString::fromStdString(field);
            const QString r = QString::fromStdString(rule);
            logParts.append(QStringLiteral("%1:%2").arg(f, r));
            parts.append(localizeValidationRule(f, r, uk));
        }
        if (parts.isEmpty() && !err.validationErrors.empty()) {
            for (const auto& [field, msgs] : err.validationErrors) {
                const QString f = QString::fromStdString(field);
                const QString r = msgs.empty() ? QStringLiteral("invalid") : QString::fromStdString(msgs.front());
                logParts.append(QStringLiteral("%1:%2").arg(f, r));
                parts.append(localizeValidationRule(f, r, uk));
            }
        }
        qWarning().noquote() << "[CloudSync] 400 validation error; code="
                             << QString::fromStdString(err.code)
                             << "fields=" << (logParts.isEmpty() ? QStringLiteral("unspecified") : logParts.join(QLatin1String(", ")));
        if (!parts.isEmpty()) {
            return uk ? QStringLiteral("Помилка даних (%1)").arg(parts.join(QLatin1String("; ")))
                      : QStringLiteral("Invalid sync data (%1)").arg(parts.join(QLatin1String("; ")));
        }
    }

    if (err.statusCode == 413) {
        qWarning() << "[CloudSync] 413 payload too large";
        return uk ? QStringLiteral("Розмір звіту перевищує ліміт 256 КБ для синхронізації.")
                  : QStringLiteral("Sync payload exceeds the 256 KB limit.");
    }

    return err.message.empty()
        ? QStringLiteral("HTTP %1").arg(err.statusCode)
        : QString::fromStdString(err.message);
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
            if (!detail) {
                return;
            }

            QString ineligibleReason;
            auto maybePayload = buildPayloadFromDetail(interviewId, *detail, &ineligibleReason);
            if (!maybePayload.has_value()) {
                models::CloudSyncQueueItem ineligibleItem;
                ineligibleItem.clientInterviewId = interviewId;
                ineligibleItem.userId = userId;
                ineligibleItem.status = models::CloudSyncStatus::NotEligible;
                ineligibleItem.lastError = ineligibleReason;
                ineligibleItem.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                self->m_store->upsertCloudSyncItem(ineligibleItem);
                return;
            }

            models::CloudSyncQueueItem item;
            item.clientInterviewId = interviewId;
            item.userId = userId;
            item.status = models::CloudSyncStatus::Pending;
            item.retryCount = 0;
            item.nextRetryAtIso.clear();
            item.lastError.clear();
            item.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            item.payload = std::move(*maybePayload);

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
        if (includeFailed) {
            for (const auto& item : m_store->cloudSyncItems()) {
                if (item.userId == userId && item.status == models::CloudSyncStatus::NotEligible && !item.lastError.isEmpty()) {
                    m_lastError = item.lastError;
                    emit syncStateChanged();
                    break;
                }
            }
        }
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
            if (includeFailed || item.nextRetryAtIso.isEmpty()) {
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

    if (m_interviewService) {
        QPointer<CloudSyncService> self(this);
        m_interviewService->getInterview(
            item.clientInterviewId,
            [self, item, userId, includeFailed](
                const std::variant<models::InterviewDetail, models::ApiError>& detailRes) mutable {
                if (!self || !self->m_store) {
                    return;
                }
                if (self->currentAuthenticatedUserId() != userId) {
                    self->finishSyncRun();
                    return;
                }

                if (const auto* detail = std::get_if<models::InterviewDetail>(&detailRes)) {
                    QString ineligibleReason;
                    auto rebuilt = buildPayloadFromDetail(item.clientInterviewId, *detail, &ineligibleReason);
                    if (!rebuilt.has_value()) {
                        item.status = models::CloudSyncStatus::NotEligible;
                        item.lastError = ineligibleReason;
                        item.nextRetryAtIso.clear();
                        item.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                        self->m_store->upsertCloudSyncItem(item);
                        self->m_lastError = ineligibleReason;
                        self->processNext(userId, includeFailed);
                        return;
                    }
                    item.payload = std::move(*rebuilt);
                } else {
                    normalizeFallbackPayload(item.payload, item.clientInterviewId);
                    if (!hasCandidateAnswer(item.payload.transcript)) {
                        const bool uk = preferUkrainianText(item.payload.language);
                        item.status = models::CloudSyncStatus::NotEligible;
                        item.lastError = uk
                            ? QStringLiteral("Співбесіда без жодної відповіді не підлягає синхронізації з хмарою.")
                            : QStringLiteral("Interview with no answers is not eligible for cloud sync.");
                        item.nextRetryAtIso.clear();
                        item.updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                        self->m_store->upsertCloudSyncItem(item);
                        self->m_lastError = item.lastError;
                        self->processNext(userId, includeFailed);
                        return;
                    }
                }

                self->sendSyncPayload(std::move(item), userId, includeFailed);
            });
        return;
    }

    normalizeFallbackPayload(item.payload, item.clientInterviewId);
    sendSyncPayload(std::move(item), userId, includeFailed);
}

void CloudSyncService::sendSyncPayload(models::CloudSyncQueueItem item, const QString& userId, bool includeFailed) {
    const nlohmann::json serialized = item.payload;
    if (serialized.dump().size() > MaxSyncPayloadBytes) {
        const bool uk = preferUkrainianText(item.payload.language);
        item.status = models::CloudSyncStatus::Failed;
        item.lastError = uk
            ? QStringLiteral("Розмір звіту перевищує ліміт 256 КБ для синхронізації.")
            : QStringLiteral("Payload exceeds the 256 KB sync limit.");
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
            const bool uk = preferUkrainianText(item.payload.language);
            const QString errMsg = formatSyncErrorMessage(err, uk);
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
