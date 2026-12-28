#pragma once

#include <QObject>
#include <QStringList>
#include "services/IPreparationService.hpp"

namespace devdialogue::services {

class DemoPreparationService : public QObject, public IPreparationService {
    Q_OBJECT

public:
    explicit DemoPreparationService(QObject* parent = nullptr);
    ~DemoPreparationService() override = default;

    void analyzeProfile(
        const QString& direction,
        const QString& level,
        const QString& userDescription,
        const QString& language,
        std::function<void(const models::PreparationPlanResult& result, const QString& error)> callback
    ) override;

    // Helper for direct deterministic synchronous evaluation (useful for unit tests without waiting)
    models::PreparationPlanResult evaluateSynchronously(
        const QString& direction,
        const QString& level,
        const QString& userDescription,
        const QString& language
    ) const;

    // Topic catalog of a direction: titles, keywords and study materials.
    // Also read by the Progress screen to find topics in interview feedback
    // and by the Library, which lists the materials.
    struct TopicDefinition {
        QString id;
        QString titleEn;
        QString titleUk;
        QString categoryEn;
        QString categoryUk;
        models::TopicPriority basePriority;
        // What a candidate writes about a skill they have. Empty: the preparation
        // analysis and the study plan skip the topic.
        QStringList keywords;
        QVector<models::StudyMaterial> materialsEn;
        QVector<models::StudyMaterial> materialsUk;
        bool isAdvanced;
        bool isFundamental;
        // More words that name the topic in an interview question. They help to
        // find the topic, but do not show that the candidate knows it.
        QStringList questionKeywords{};
    };

    QVector<TopicDefinition> getDefinitionsForDirection(const QString& direction) const;

private:
    models::PreparationTopicStatus evaluateStatus(
        const QString& descriptionLower,
        const QStringList& keywords,
        QString& outReason,
        bool isUk
    ) const;

    models::TopicPriority adjustPriority(
        models::TopicPriority base,
        bool isFundamental,
        bool isAdvanced,
        const QString& level
    ) const;
};

} // namespace devdialogue::services
