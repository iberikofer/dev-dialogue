#pragma once

#include <QObject>
#include <QString>
#include <memory>

#include "services/ICloudSyncService.hpp"

namespace devdialogue::viewmodels {

class CloudSyncViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool syncing READ syncing NOTIFY stateChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY stateChanged)
    Q_PROPERTY(int failedCount READ failedCount NOTIFY stateChanged)
    Q_PROPERTY(bool hasPendingOrFailed READ hasPendingOrFailed NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)

public:
    explicit CloudSyncViewModel(
        std::shared_ptr<services::ICloudSyncService> service,
        QObject* parent = nullptr
    );

    bool syncing() const;
    int pendingCount() const;
    int failedCount() const;
    bool hasPendingOrFailed() const;
    QString lastError() const;

    Q_INVOKABLE void syncNow();
    Q_INVOKABLE QString statusForInterview(const QString& interviewId) const;
    Q_INVOKABLE QString errorForInterview(const QString& interviewId) const;

signals:
    void stateChanged();

private:
    std::shared_ptr<services::ICloudSyncService> m_service;
};

} // namespace devdialogue::viewmodels
