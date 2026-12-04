#pragma once

#include <QString>

namespace devdialogue::models {

struct FlashcardItem {
    QString id;
    QString direction;
    QString topicId;
    QString topicTitleEn;
    QString topicTitleUk;
    QString level;
    QString questionEn;
    QString questionUk;
    QString answerEn;
    QString answerUk;
    QString resourceTitleEn;
    QString resourceTitleUk;
    QString resourceUrl;
};

struct TrainingTopicOption {
    QString id;
    QString titleEn;
    QString titleUk;
};

} // namespace devdialogue::models
