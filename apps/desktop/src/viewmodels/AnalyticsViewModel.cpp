#include "viewmodels/AnalyticsViewModel.hpp"

#include <QMap>
#include <QPointer>
#include <QVariantMap>
#include <algorithm>
#include <variant>

#include "viewmodels/DemoData.hpp"

namespace devdialogue::viewmodels {

namespace {

constexpr int HistoryPageSize = 50;

QString directionTitle(const QString& direction) {
    if (direction == QLatin1String("frontend")) return QStringLiteral("Frontend");
    if (direction == QLatin1String("backend")) return QStringLiteral("Backend");
    if (direction == QLatin1String("devops")) return QStringLiteral("DevOps");
    if (direction == QLatin1String("qa")) return QStringLiteral("QA");
    if (direction == QLatin1String("pm")) return QStringLiteral("PM");
    return direction;
}

QString levelTitle(const QString& level) {
    if (level == QLatin1String("junior")) return QStringLiteral("Junior");
    if (level == QLatin1String("middle")) return QStringLiteral("Middle");
    if (level == QLatin1String("senior")) return QStringLiteral("Senior");
    return level;
}

QString roleVacancyTitle(const QString& level, const QString& direction) {
    const QString lvl = levelTitle(level);
    if (direction == QLatin1String("frontend")) return lvl + QStringLiteral(" Frontend Developer");
    if (direction == QLatin1String("backend")) return lvl + QStringLiteral(" Backend Developer");
    if (direction == QLatin1String("devops")) return lvl + QStringLiteral(" DevOps Engineer");
    if (direction == QLatin1String("qa")) return lvl + QStringLiteral(" QA Engineer");
    if (direction == QLatin1String("pm")) return lvl + QStringLiteral(" Project Manager");
    return lvl + QLatin1Char(' ') + directionTitle(direction);
}

bool isFinished(const models::InterviewSummary& interview) {
    return interview.status == models::InterviewStatus::Completed;
}

// Requests still running for one refresh().
struct PendingLoad {
    std::vector<models::InterviewSummary> interviews;
    std::vector<services::insights::FeedbackSample> samples;
    int remaining{0};
};

} // namespace

AnalyticsViewModel::AnalyticsViewModel(std::shared_ptr<services::InterviewService> interviewService,
                                       std::shared_ptr<services::DemoPreparationService> topicCatalog,
                                       QObject* parent)
    : QObject(parent), m_interviewService(std::move(interviewService)), m_catalog(std::move(topicCatalog)) {}

bool AnalyticsViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

void AnalyticsViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    if (m_isDemoData) {
        // Demo reports are written in the interface language.
        loadDemo();
    } else {
        rebuildTopics();
        emit dataChanged();
    }
}

void AnalyticsViewModel::setLoading(bool value) {
    if (m_loading != value) {
        m_loading = value;
        emit loadingChanged();
    }
}

void AnalyticsViewModel::loadDemo() {
    apply({}, {}, false);
}

void AnalyticsViewModel::refresh() {
    const int generation = ++m_generation;
    setLoading(true);

    if (!m_interviewService || !backendLikelyOnline()) {
        loadDemo();
        return;
    }

    QPointer<AnalyticsViewModel> self(this);
    auto pending = std::make_shared<PendingLoad>();
    auto finishOne = [self, pending, generation]() {
        if (--pending->remaining > 0 || !self || generation != self->m_generation) {
            return;
        }
        self->apply(pending->interviews, std::move(pending->samples), false);
    };

    m_interviewService->getInterviews(
        1, HistoryPageSize,
        [self, pending, generation, finishOne](
            const std::variant<models::PagedResult<models::InterviewSummary>, models::ApiError>& result) {
            if (!self || generation != self->m_generation) {
                return;
            }
            const auto* page = std::get_if<models::PagedResult<models::InterviewSummary>>(&result);
            if (!page) {
                self->loadDemo();
                return;
            }
            pending->interviews = page->items;
            std::vector<models::InterviewSummary> finished;
            std::copy_if(page->items.begin(), page->items.end(), std::back_inserter(finished), isFinished);
            if (finished.empty()) {
                self->apply(pending->interviews, {}, false);
                return;
            }
            pending->remaining = static_cast<int>(finished.size());
            for (const models::InterviewSummary& interview : finished) {
                const QString direction = support::enumToString(interview.direction);
                self->m_interviewService->getInterview(
                    QString::fromStdString(interview.id),
                    [pending, finishOne, direction](
                        const std::variant<models::InterviewDetail, models::ApiError>& detail) {
                        // An interview whose report cannot be read still counts in
                        // the score chart; it only adds nothing to the topics.
                        if (const auto* loaded = std::get_if<models::InterviewDetail>(&detail)) {
                            if (loaded->feedback.has_value()) {
                                pending->samples.push_back({direction, *loaded->feedback});
                            }
                        }
                        finishOne();
                    });
            }
        });
}

void AnalyticsViewModel::apply(const std::vector<models::InterviewSummary>& interviews,
                               std::vector<services::insights::FeedbackSample> samples, bool isDemo) {
    std::vector<models::InterviewSummary> scored;
    m_completedCount = 0;
    for (const models::InterviewSummary& interview : interviews) {
        if (isFinished(interview)) {
            ++m_completedCount;
            if (interview.score.has_value()) {
                scored.push_back(interview);
            }
        }
    }
    std::stable_sort(scored.begin(), scored.end(),
                     [](const models::InterviewSummary& a, const models::InterviewSummary& b) {
                         return support::parseTimestamp(a.createdAt) < support::parseTimestamp(b.createdAt);
                     });

    m_scorePoints.clear();
    m_roleStats.clear();
    m_bestScoreText.clear();

    struct RoleAccum {
        QString direction;
        QString level;
        int count{0};
        int scoredCount{0};
        int sumScore{0};
        int bestScore{0};
    };
    QMap<QString, RoleAccum> byRole;

    int total = 0;
    int globalBest = -1;
    for (const models::InterviewSummary& interview : interviews) {
        if (!isFinished(interview)) {
            continue;
        }
        const QString dir = support::enumToString(interview.direction);
        const QString lvl = support::enumToString(interview.level);
        const QString key = lvl + QLatin1Char('|') + dir;
        auto& acc = byRole[key];
        acc.direction = dir;
        acc.level = lvl;
        acc.count += 1;
        if (interview.score.has_value()) {
            const int sc = *interview.score;
            acc.scoredCount += 1;
            acc.sumScore += sc;
            acc.bestScore = std::max(acc.bestScore, sc);
            globalBest = std::max(globalBest, sc);
        }
    }

    for (const models::InterviewSummary& interview : scored) {
        QVariantMap point;
        point[QStringLiteral("score")] = *interview.score;
        point[QStringLiteral("dateText")] = support::formatDateTime(interview.createdAt);
        point[QStringLiteral("directionTitle")] = directionTitle(support::enumToString(interview.direction));
        m_scorePoints.append(point);
        total += *interview.score;
    }
    if (scored.empty()) {
        m_averageScoreText.clear();
    } else {
        QString text = QString::number(static_cast<double>(total) / static_cast<double>(scored.size()), 'f', 1);
        if (text.endsWith(QLatin1String(".0"))) {
            text.chop(2);
        }
        m_averageScoreText = text;
    }
    if (globalBest >= 0) {
        m_bestScoreText = QString::number(globalBest);
    }

    QList<RoleAccum> roleList = byRole.values();
    std::sort(roleList.begin(), roleList.end(), [](const RoleAccum& a, const RoleAccum& b) {
        if (a.bestScore != b.bestScore) return a.bestScore > b.bestScore;
        return a.count > b.count;
    });
    for (const auto& acc : roleList) {
        QVariantMap rm;
        rm[QStringLiteral("roleTitle")] = roleVacancyTitle(acc.level, acc.direction);
        rm[QStringLiteral("direction")] = acc.direction;
        rm[QStringLiteral("level")] = acc.level;
        rm[QStringLiteral("count")] = acc.count;
        rm[QStringLiteral("bestScore")] = acc.scoredCount > 0 ? acc.bestScore : -1;
        QString avgTxt;
        if (acc.scoredCount > 0) {
            avgTxt = QString::number(static_cast<double>(acc.sumScore) / static_cast<double>(acc.scoredCount), 'f', 1);
            if (avgTxt.endsWith(QLatin1String(".0"))) {
                avgTxt.chop(2);
            }
        }
        rm[QStringLiteral("averageScoreText")] = avgTxt;
        m_roleStats.append(rm);
    }

    m_samples = std::move(samples);
    m_isDemoData = isDemo;
    rebuildTopics();
    emit dataChanged();
    setLoading(false);
}

void AnalyticsViewModel::rebuildTopics() {
    m_strongTopics.clear();
    m_weakTopics.clear();
    if (!m_catalog) {
        return;
    }
    const bool uk = isUk();
    const auto toList = [uk](const QVector<services::insights::TopicTally>& tallies) {
        QVariantList list;
        for (const auto& tally : tallies) {
            QVariantMap map;
            map[QStringLiteral("id")] = tally.topicId;
            map[QStringLiteral("title")] = uk ? tally.titleUk : tally.titleEn;
            map[QStringLiteral("directionTitle")] = directionTitle(tally.direction);
            map[QStringLiteral("good")] = tally.good;
            map[QStringLiteral("weak")] = tally.weak;
            list.append(map);
        }
        return list;
    };
    const auto tallies = services::insights::tallyTopics(m_samples, *m_catalog);
    m_strongTopics = toList(services::insights::strongTopics(tallies, TopicListLimit));
    m_weakTopics = toList(services::insights::weakTopics(tallies, TopicListLimit));
}

} // namespace devdialogue::viewmodels
