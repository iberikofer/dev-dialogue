#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace devdialogue::models {

struct StudyPlanMaterial {
    QString title;
    QString url;
};

struct StudyPlanItem {
    QString id;
    QString topicId;
    QString direction;
    QString titleEn;
    QString titleUk;
    QString categoryEn;
    QString categoryUk;
    QString priority{QStringLiteral("medium")};
    bool isManual{false};
    bool completed{false};
    QString addedAtIso;
    QString completedAtIso;
    QVector<StudyPlanMaterial> materials;
};

struct PlanQuestionItem {
    QString id;
    QString topicId;
    QString tag;
    QString question;
    QString answer;
    bool isGap{true};
    bool pinnedToPrompt{false};
};

struct StudyPlanSession {
    QString id;
    QString name;
    int cardCount{5};
    int progressWeight{20};
    bool completed{false};
    QStringList cardIds;
};

struct StudyPlanBlock {
    QString id;
    QString title;
    QString description;
    QString direction{QStringLiteral("frontend")};
    QString level{QStringLiteral("junior")};
    QString sourceDescription;
    QString analysisSource;
    QString aiParagraphRaw;
    QStringList missingFrameworks;
    QString folderId;
    QStringList flashcardIds;
    QVector<PlanQuestionItem> knownQuestions;
    QVector<PlanQuestionItem> gapQuestions;
    QVector<StudyPlanItem> topics;
    QVector<StudyPlanSession> sessions;
    QString notes;
    bool interviewCompleted{false};
    QString createdAtIso;
    QString updatedAtIso;
};

struct DailyQuestionState {
    QString lastAnsweredDate;
    bool lastAnsweredKnown{false};
    int streakCount{0};
    int bestStreak{0};
    QStringList historyDates;
};

struct AchievementDefinition {
    QString id;
    QString titleEn;
    QString titleUk;
    QString descriptionEn;
    QString descriptionUk;
    QString iconName;
    int targetCount{1};
};

// The user's own note to a topic or a question.
struct NoteEntry {
    QString text;
    QString updatedAtIso;
};

struct AchievementState {
    QString id;
    bool unlocked{false};
    QString unlockedDate;
};

} // namespace devdialogue::models
