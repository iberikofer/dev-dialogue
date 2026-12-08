#pragma once

#include <QDate>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>
#include <memory>

#include "models/TrainingModels.hpp"
#include "network/ApiClient.hpp"
#include "services/AchievementService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class DailyQuestionViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString modelLanguage READ modelLanguage WRITE setModelLanguage NOTIFY modelLanguageChanged)
    Q_PROPERTY(QString todayDateText READ todayDateText NOTIFY stateChanged)
    Q_PROPERTY(int streakCount READ streakCount NOTIFY stateChanged)
    Q_PROPERTY(int currentStreak READ streakCount NOTIFY stateChanged)
    Q_PROPERTY(int bestStreak READ bestStreak NOTIFY stateChanged)
    Q_PROPERTY(int totalAnsweredDays READ totalAnsweredDays NOTIFY stateChanged)
    Q_PROPERTY(bool hasAnsweredToday READ hasAnsweredToday NOTIFY stateChanged)
    Q_PROPERTY(bool answeredKnownToday READ answeredKnownToday NOTIFY stateChanged)
    Q_PROPERTY(bool answerRevealed READ answerRevealed NOTIFY stateChanged)
    Q_PROPERTY(QString userAnswerText READ userAnswerText WRITE setUserAnswerText NOTIFY userAnswerTextChanged)
    Q_PROPERTY(QVariantMap card READ card NOTIFY stateChanged)

    // Interactive AI Quiz session properties
    Q_PROPERTY(QString quizPhase READ quizPhase NOTIFY quizChanged)
    Q_PROPERTY(int sessionAnsweredCount READ sessionAnsweredCount NOTIFY quizChanged)
    Q_PROPERTY(QVariantMap currentQuestion READ currentQuestion NOTIFY quizChanged)
    Q_PROPERTY(int quizAverageScore READ quizAverageScore NOTIFY quizChanged)
    Q_PROPERTY(QVariantList quizResults READ quizResults NOTIFY quizChanged)
    Q_PROPERTY(QString quizError READ quizError NOTIFY quizChanged)

public:
    DailyQuestionViewModel(
        std::shared_ptr<services::IQuestionTrainingService> trainingService,
        std::shared_ptr<services::LocalStore> store,
        std::shared_ptr<services::AchievementService> achievementService,
        std::shared_ptr<network::ApiClient> apiClient = nullptr,
        QObject* parent = nullptr
    );
    ~DailyQuestionViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QString modelLanguage() const { return m_modelLanguage; }
    void setModelLanguage(const QString& language);

    QString todayDateText() const { return m_todayDateText; }
    int streakCount() const { return m_effectiveStreak; }
    int bestStreak() const { return m_bestStreak; }
    int totalAnsweredDays() const { return m_totalAnsweredDays; }
    bool hasAnsweredToday() const { return m_hasAnsweredToday; }
    bool answeredKnownToday() const { return m_answeredKnownToday; }
    bool answerRevealed() const { return m_answerRevealed; }

    QString userAnswerText() const { return m_userAnswerText; }
    void setUserAnswerText(const QString& text);

    QVariantMap card() const;

    QString quizPhase() const { return m_quizPhase; }
    int sessionAnsweredCount() const { return static_cast<int>(m_quizSubmissions.size()); }
    QVariantMap currentQuestion() const;
    int quizAverageScore() const { return m_quizAverageScore; }
    QVariantList quizResults() const { return m_quizResults; }
    QString quizError() const { return m_quizError; }

    // Source of "today". Defaults to the local calendar date; tests set a
    // fixed date to check the streak across days and clock changes.
    void setDateProvider(std::function<QDate()> provider);

    Q_INVOKABLE void refreshForToday();
    Q_INVOKABLE void submitAnswerAndReveal();
    Q_INVOKABLE void markTodayResult(bool known);

    Q_INVOKABLE void startQuiz();
    Q_INVOKABLE void submitQuizAnswer(const QString& answerText);
    Q_INVOKABLE void finishQuiz();
    Q_INVOKABLE void resetQuiz();

    void setAdaptiveProfile(bool enabled,
                            const QString& direction,
                            const QString& level,
                            const QStringList& knownSkills);

    static QVector<models::FlashcardItem> buildWeightedQuizDeck(
        const QVector<models::FlashcardItem>& allCards,
        bool adaptiveEnabled,
        const QString& targetDirection,
        const QString& targetLevel,
        const QStringList& knownSkills,
        quint32 seed = 0);

signals:
    void uiLanguageChanged();
    void modelLanguageChanged();
    void userAnswerTextChanged();
    void stateChanged();
    void quizChanged();
    void answerSubmitted();

private:
    struct QuizSubmission {
        models::FlashcardItem card;
        QString userAnswer;
    };

    int computeEffectiveStreak(const models::DailyQuestionState& state, const QDate& today) const;
    models::FlashcardItem pickCardForDate(const QDate& date) const;
    QVariantMap cardToMap(const models::FlashcardItem& item, bool useUkText) const;
    bool isUk() const;
    bool isModelUk() const;
    QDate today() const;

    std::shared_ptr<services::IQuestionTrainingService> m_trainingService;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<services::AchievementService> m_achievementService;
    std::shared_ptr<network::ApiClient> m_apiClient;
    std::function<QDate()> m_dateProvider;

    QString m_uiLanguage{QStringLiteral("en")};
    QString m_modelLanguage{QStringLiteral("uk")};
    QDate m_activeDate;
    QString m_todayDateText;
    int m_effectiveStreak{0};
    int m_bestStreak{0};
    int m_totalAnsweredDays{0};
    bool m_hasAnsweredToday{false};
    bool m_answeredKnownToday{false};
    bool m_answerRevealed{false};
    QString m_userAnswerText;
    models::FlashcardItem m_todayCard;

    QString m_quizPhase{QStringLiteral("idle")};
    QVector<models::FlashcardItem> m_quizDeck;
    int m_quizIndex{0};
    QVector<QuizSubmission> m_quizSubmissions;
    int m_quizAverageScore{0};
    QVariantList m_quizResults;
    QString m_quizError;
    quint64 m_quizSeedCounter{0};

    bool m_adaptiveEnabled{false};
    QString m_adaptiveDirection;
    QString m_adaptiveLevel;
    QStringList m_adaptiveKnownSkills;
};

} // namespace devdialogue::viewmodels
