#pragma once

#include <QObject>
#include <QString>

namespace devdialogue::services {

class ICloudSyncService : public QObject {
    Q_OBJECT

public:
    explicit ICloudSyncService(QObject* parent = nullptr) : QObject(parent) {}
    ~ICloudSyncService() override = default;

    virtual void enqueueCompletedInterview(const QString& interviewId) = 0;
    virtual void syncNow(bool includeFailed = false) = 0;

    virtual bool isSyncing() const = 0;
    virtual int pendingCount() const = 0;
    virtual int failedCount() const = 0;
    virtual QString lastError() const = 0;

    virtual QString statusForInterview(const QString& interviewId) const = 0;
    virtual QString cloudIdForInterview(const QString& interviewId) const = 0;
    virtual QString errorForInterview(const QString& interviewId) const = 0;
    virtual bool isKnownCloudDuplicate(const QString& cloudInterviewId) const = 0;

signals:
    void syncStateChanged();
    void interviewSynced(const QString& clientInterviewId, const QString& cloudId);
};

} // namespace devdialogue::services
