#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <memory>

#include "models/StudyPlanModels.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::services {

class AchievementService : public QObject {
    Q_OBJECT

public:
    struct AchievementEntry {
        models::AchievementDefinition def;
        bool unlocked{false};
        QString unlockedDate;
        int currentCount{0};
    };

    AchievementService(
        std::shared_ptr<LocalStore> store,
        std::shared_ptr<IQuestionTrainingService> trainingService,
        QObject* parent = nullptr
    );
    ~AchievementService() override = default;

    void recordEvent(const QString& eventName, const QVariantMap& payload = {});
    QVector<AchievementEntry> entries() const;
    int unlockedCount() const;
    int totalCount() const;

signals:
    void achievementsChanged();
    void achievementUnlocked(
        const QString& id,
        const QString& titleEn,
        const QString& titleUk,
        const QString& descriptionEn,
        const QString& descriptionUk
    );

private:
    static const QVector<models::AchievementDefinition>& catalog();
    int computeMetricForRule(const QString& id) const;
    void evaluateAll();

    std::shared_ptr<LocalStore> m_store;
    std::shared_ptr<IQuestionTrainingService> m_trainingService;
};

} // namespace devdialogue::services
