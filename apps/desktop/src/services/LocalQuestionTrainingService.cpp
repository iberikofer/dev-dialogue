#include "services/LocalQuestionTrainingService.hpp"

#include <QSet>

#include "models/ApiContracts.hpp"
#include "services/TrainingQuestionBank.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::services {

using viewmodels::support::enumToString;

QStringList LocalQuestionTrainingService::supportedDirections() const {
    return {
        enumToString(models::InterviewDirection::Frontend),
        enumToString(models::InterviewDirection::Backend),
        enumToString(models::InterviewDirection::DevOps),
        enumToString(models::InterviewDirection::Qa),
        enumToString(models::InterviewDirection::Pm)
    };
}

QVector<models::FlashcardItem> LocalQuestionTrainingService::allCards() const {
    return training_bank::allFlashcards();
}

QVector<models::FlashcardItem> LocalQuestionTrainingService::cardsFor(
    const QString& direction,
    const QString& topicId,
    const QString& level
) const {
    const QString dirNorm = direction.trimmed().toLower();
    const QString topicNorm = topicId.trimmed().toLower();
    const QString levelNorm = level.trimmed().toLower();

    QVector<models::FlashcardItem> filtered;
    const auto& bank = training_bank::allFlashcards();
    for (const auto& card : bank) {
        if (!dirNorm.isEmpty() && card.direction != dirNorm) {
            continue;
        }
        if (!topicNorm.isEmpty() && card.topicId != topicNorm) {
            continue;
        }
        if (!levelNorm.isEmpty() && levelNorm != QStringLiteral("all") && card.level != levelNorm) {
            continue;
        }
        filtered.append(card);
    }
    return filtered;
}

QVector<models::TrainingTopicOption> LocalQuestionTrainingService::topicsForDirection(const QString& direction) const {
    const QString dirNorm = direction.trimmed().toLower();
    QVector<models::TrainingTopicOption> topics;
    QSet<QString> seen;

    const auto& bank = training_bank::allFlashcards();
    for (const auto& card : bank) {
        if (card.direction != dirNorm || seen.contains(card.topicId)) {
            continue;
        }
        seen.insert(card.topicId);
        topics.append({card.topicId, card.topicTitleEn, card.topicTitleUk});
    }
    return topics;
}

} // namespace devdialogue::services
