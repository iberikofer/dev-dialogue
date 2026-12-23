#include "viewmodels/CloudSyncViewModel.hpp"

namespace devdialogue::viewmodels {

CloudSyncViewModel::CloudSyncViewModel(
    std::shared_ptr<services::ICloudSyncService> service,
    QObject* parent)
    : QObject(parent),
      m_service(std::move(service)) {
    if (m_service) {
        connect(m_service.get(), &services::ICloudSyncService::syncStateChanged,
                this, &CloudSyncViewModel::stateChanged);
        connect(m_service.get(), &services::ICloudSyncService::interviewSynced,
                this, &CloudSyncViewModel::stateChanged);
    }
}

bool CloudSyncViewModel::syncing() const {
    return m_service && m_service->isSyncing();
}

int CloudSyncViewModel::pendingCount() const {
    return m_service ? m_service->pendingCount() : 0;
}

int CloudSyncViewModel::failedCount() const {
    return m_service ? m_service->failedCount() : 0;
}

bool CloudSyncViewModel::hasPendingOrFailed() const {
    return pendingCount() > 0 || failedCount() > 0;
}

QString CloudSyncViewModel::lastError() const {
    return m_service ? m_service->lastError() : QString();
}

void CloudSyncViewModel::syncNow() {
    if (m_service) {
        m_service->syncNow(true);
    }
}

QString CloudSyncViewModel::statusForInterview(const QString& interviewId) const {
    return m_service ? m_service->statusForInterview(interviewId) : QString();
}

QString CloudSyncViewModel::errorForInterview(const QString& interviewId) const {
    return m_service ? m_service->errorForInterview(interviewId) : QString();
}

} // namespace devdialogue::viewmodels
