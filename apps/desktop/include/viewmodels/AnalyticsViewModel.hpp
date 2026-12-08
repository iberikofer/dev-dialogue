#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <memory>
#include <vector>

#include "models/ApiContracts.hpp"
#include "services/DemoPreparationService.hpp"
#include "services/InterviewInsights.hpp"
#include "services/InterviewService.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

// Progress screen: interview scores over time and the topics that go well
// or badly across all feedback. Without the server it reads the same demo
// history as Home. The daily streak comes from DailyQuestionViewModel.
class AnalyticsViewModel : public QObject, public support::BackendAware {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool isDemoData READ isDemoData NOTIFY dataChanged)
    Q_PROPERTY(int completedCount READ completedCount NOTIFY dataChanged)
    Q_PROPERTY(int totalInterviews READ totalInterviews NOTIFY dataChanged)
    Q_PROPERTY(QString averageScoreText READ averageScoreText NOTIFY dataChanged)
    Q_PROPERTY(QString bestScoreText READ bestScoreText NOTIFY dataChanged)
    Q_PROPERTY(int reportCount READ reportCount NOTIFY dataChanged)
    // [{ score, dateText, directionTitle }], oldest first.
    Q_PROPERTY(QVariantList scorePoints READ scorePoints NOTIFY dataChanged)
    // [{ roleTitle, direction, level, count, bestScore, averageScoreText }]
    Q_PROPERTY(QVariantList roleStats READ roleStats NOTIFY dataChanged)
    // [{ id, title, directionTitle, good, weak }]
    Q_PROPERTY(QVariantList strongTopics READ strongTopics NOTIFY dataChanged)
    Q_PROPERTY(QVariantList weakTopics READ weakTopics NOTIFY dataChanged)
    Q_PROPERTY(int goodQuestionScore READ goodQuestionScore CONSTANT)
    Q_PROPERTY(int weakQuestionScore READ weakQuestionScore CONSTANT)

public:
    static constexpr int TopicListLimit = 5;

    explicit AnalyticsViewModel(std::shared_ptr<services::InterviewService> interviewService,
                                std::shared_ptr<services::DemoPreparationService> topicCatalog,
                                QObject* parent = nullptr);

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    bool loading() const { return m_loading; }
    bool isDemoData() const { return m_isDemoData; }
    int completedCount() const { return m_completedCount; }
    int totalInterviews() const { return m_completedCount; }
    QString averageScoreText() const { return m_averageScoreText; }
    QString bestScoreText() const { return m_bestScoreText; }
    int reportCount() const { return static_cast<int>(m_samples.size()); }
    QVariantList scorePoints() const { return m_scorePoints; }
    QVariantList roleStats() const { return m_roleStats; }
    QVariantList strongTopics() const { return m_strongTopics; }
    QVariantList weakTopics() const { return m_weakTopics; }
    int goodQuestionScore() const { return services::insights::GoodQuestionScore; }
    int weakQuestionScore() const { return services::insights::WeakQuestionScore; }

    // Loads the history and the feedback of every finished interview.
    Q_INVOKABLE void refresh();

    // Shows the given history and feedback. Used by refresh() and by tests.
    void apply(const std::vector<models::InterviewSummary>& interviews,
               std::vector<services::insights::FeedbackSample> samples, bool isDemo);

signals:
    void uiLanguageChanged();
    void loadingChanged();
    void dataChanged();

private:
    void setLoading(bool value);
    void loadDemo();
    void rebuildTopics();
    bool isUk() const;

    std::shared_ptr<services::InterviewService> m_interviewService;
    std::shared_ptr<services::DemoPreparationService> m_catalog;

    QString m_uiLanguage{QStringLiteral("en")};
    bool m_loading{false};
    bool m_isDemoData{false};
    int m_generation{0};

    std::vector<services::insights::FeedbackSample> m_samples;
    int m_completedCount{0};
    QString m_averageScoreText;
    QString m_bestScoreText;
    QVariantList m_scorePoints;
    QVariantList m_roleStats;
    QVariantList m_strongTopics;
    QVariantList m_weakTopics;
};

} // namespace devdialogue::viewmodels
