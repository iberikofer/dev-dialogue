#pragma once

#include "services/IQuestionTrainingService.hpp"

namespace devdialogue::services {

class LocalQuestionTrainingService final : public IQuestionTrainingService {
public:
    LocalQuestionTrainingService() = default;
    ~LocalQuestionTrainingService() override = default;

    QStringList supportedDirections() const override;
    QVector<models::FlashcardItem> allCards() const override;
    QVector<models::FlashcardItem> cardsFor(
        const QString& direction,
        const QString& topicId = QString(),
        const QString& level = QString()
    ) const override;
    QVector<models::TrainingTopicOption> topicsForDirection(const QString& direction) const override;
};

} // namespace devdialogue::services
