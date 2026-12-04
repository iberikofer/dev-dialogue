#pragma once

#include <QString>
#include <QVector>
#include <vector>

#include "models/ApiContracts.hpp"
#include "services/DemoPreparationService.hpp"

// Which topics go well and which go badly across interview feedback.
//
// Feedback is free text, so a topic is found by the keywords of the
// preparation topic catalog, within the direction of the interview. A
// strength counts as a good mention, a weakness as a weak one. A question
// score counts as good from GoodQuestionScore and as weak below
// WeakQuestionScore; scores in between say nothing either way.
namespace devdialogue::services::insights {

constexpr int GoodQuestionScore = 80;
constexpr int WeakQuestionScore = 60;

struct FeedbackSample {
    QString direction;  // "frontend", "backend", ...
    models::InterviewFeedbackReport report;
};

struct TopicTally {
    QString topicId;
    QString direction;
    QString titleEn;
    QString titleUk;
    int good{0};
    int weak{0};
};

// True when `keyword` starts a word in `text` (both lower case). Keywords of
// up to 3 characters ("ts", "sql") must also end the word, so "ts" does not
// match "components"; longer ones may continue ("postgres" -> "postgresql").
bool mentionsKeyword(const QString& text, const QString& keyword);

// Mentions per topic, for topics mentioned at least once. One feedback item
// counts once per topic, however many of its keywords it contains.
QVector<TopicTally> tallyTopics(const std::vector<FeedbackSample>& samples,
                                const DemoPreparationService& catalog);

// Topics with more good than weak mentions, most good first.
QVector<TopicTally> strongTopics(const QVector<TopicTally>& tallies, int limit);
// Topics with weak mentions and no more good ones than weak, most weak first.
QVector<TopicTally> weakTopics(const QVector<TopicTally>& tallies, int limit);

} // namespace devdialogue::services::insights
