#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <memory>

#include "models/StudyPlanModels.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::services {

class StudyPlanService : public QObject {
    Q_OBJECT

public:
    explicit StudyPlanService(std::shared_ptr<LocalStore> store, QObject* parent = nullptr);
    ~StudyPlanService() override = default;

    QVector<models::StudyPlanItem> items() const;
    bool containsTopic(const QString& topicId) const;
    int totalCount() const;
    int completedCount() const;
    int progressPercent() const;

    bool addTopic(const models::StudyPlanItem& item);
    bool addManualTopic(const QString& title, const QString& url, const QString& direction);
    void toggleCompleted(const QString& id);
    void removeItem(const QString& id);

signals:
    void planChanged();

private:
    std::shared_ptr<LocalStore> m_store;
};

} // namespace devdialogue::services
