#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "models/TrainingModels.hpp"

namespace devdialogue::services {

class IQuestionTrainingService {
public:
    virtual ~IQuestionTrainingService() = default;

    virtual QStringList supportedDirections() const = 0;
    virtual QVector<models::FlashcardItem> allCards() const = 0;
    virtual QVector<models::FlashcardItem> cardsFor(
        const QString& direction,
        const QString& topicId = QString(),
        const QString& level = QString()
    ) const = 0;
    virtual QVector<models::TrainingTopicOption> topicsForDirection(const QString& direction) const = 0;
};

} // namespace devdialogue::services
