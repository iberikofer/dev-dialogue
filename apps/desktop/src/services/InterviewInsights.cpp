#include "services/InterviewInsights.hpp"

#include <QHash>
#include <QStringList>
#include <algorithm>

namespace devdialogue::services::insights {

namespace {

constexpr int ShortKeywordLength = 3;

bool isWordChar(QChar c) {
    return c.isLetterOrNumber();
}

enum class Tone { Good, Weak };

struct FeedbackItem {
    QString text;
    Tone tone;
};

// The items of one report that say something good or bad.
std::vector<FeedbackItem> itemsOf(const models::InterviewFeedbackReport& report) {
    std::vector<FeedbackItem> items;
    for (const std::string& text : report.strengths) {
        items.push_back({QString::fromStdString(text), Tone::Good});
    }
    for (const std::string& text : report.weaknesses) {
        items.push_back({QString::fromStdString(text), Tone::Weak});
    }
    for (const models::QuestionScoreItem& question : report.questionScores) {
        if (question.score >= GoodQuestionScore) {
            items.push_back({QString::fromStdString(question.question), Tone::Good});
        } else if (question.score < WeakQuestionScore) {
            items.push_back({QString::fromStdString(question.question), Tone::Weak});
        }
    }
    return items;
}

} // namespace

bool mentionsKeyword(const QString& text, const QString& keyword) {
    if (keyword.isEmpty()) {
        return false;
    }
    const bool mustEndWord = keyword.size() <= ShortKeywordLength;
    qsizetype from = 0;
    while (true) {
        const qsizetype pos = text.indexOf(keyword, from);
        if (pos < 0) {
            return false;
        }
        const qsizetype end = pos + keyword.size();
        // A dot inside a name ("next.js", "node.js") does not start a word.
        const bool afterInnerDot = pos >= 2 && text.at(pos - 1) == QLatin1Char('.') && isWordChar(text.at(pos - 2));
        const bool startsWord = pos == 0 || (!isWordChar(text.at(pos - 1)) && !afterInnerDot);
        const bool endsWord = end >= text.size() || !isWordChar(text.at(end));
        if (startsWord && (endsWord || !mustEndWord)) {
            return true;
        }
        from = pos + 1;
    }
}

QVector<TopicTally> tallyTopics(const std::vector<FeedbackSample>& samples,
                                const DemoPreparationService& catalog) {
    QVector<TopicTally> tallies;
    QHash<QString, qsizetype> indexById;
    QHash<QString, QVector<DemoPreparationService::TopicDefinition>> topicsByDirection;

    for (const FeedbackSample& sample : samples) {
        const QString direction = sample.direction.trimmed().toLower();
        if (!topicsByDirection.contains(direction)) {
            topicsByDirection.insert(direction, catalog.getDefinitionsForDirection(direction));
        }
        const auto& topics = topicsByDirection[direction];

        for (const FeedbackItem& item : itemsOf(sample.report)) {
            const QString text = item.text.toLower();
            for (const auto& topic : topics) {
                const QStringList keywords = topic.keywords + topic.questionKeywords;
                const bool mentioned = std::any_of(keywords.cbegin(), keywords.cend(),
                                                   [&text](const QString& keyword) {
                                                       return mentionsKeyword(text, keyword.toLower());
                                                   });
                if (!mentioned) {
                    continue;
                }
                if (!indexById.contains(topic.id)) {
                    indexById.insert(topic.id, tallies.size());
                    tallies.append({topic.id, direction, topic.titleEn, topic.titleUk});
                }
                TopicTally& tally = tallies[indexById.value(topic.id)];
                if (item.tone == Tone::Good) {
                    ++tally.good;
                } else {
                    ++tally.weak;
                }
            }
        }
    }
    return tallies;
}

QVector<TopicTally> strongTopics(const QVector<TopicTally>& tallies, int limit) {
    QVector<TopicTally> result;
    for (const TopicTally& tally : tallies) {
        if (tally.good > tally.weak) {
            result.append(tally);
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const TopicTally& a, const TopicTally& b) {
        return a.good != b.good ? a.good > b.good : a.weak < b.weak;
    });
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

QVector<TopicTally> weakTopics(const QVector<TopicTally>& tallies, int limit) {
    QVector<TopicTally> result;
    for (const TopicTally& tally : tallies) {
        if (tally.weak > 0 && tally.weak >= tally.good) {
            result.append(tally);
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const TopicTally& a, const TopicTally& b) {
        return a.weak != b.weak ? a.weak > b.weak : a.good < b.good;
    });
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

} // namespace devdialogue::services::insights
