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
    QString caseQuestionEn;
    QString caseQuestionUk;
    QString kind{QStringLiteral("classic")};
    bool isCustom{false};
};

struct CustomFlashcardFolder {
    QString id;
    QString name;
    QString color{QStringLiteral("#3b82f6")};
    QString description;
    QString createdAtIso;
};

struct TrainingTopicOption {
    QString id;
    QString titleEn;
    QString titleUk;
};

} // namespace devdialogue::models
