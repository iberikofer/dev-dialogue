#pragma once

#include <QDate>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <functional>
#include <memory>

#include "models/TrainingModels.hpp"
#include "services/AchievementService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class DailyQuestionViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString todayDateText READ todayDateText NOTIFY stateChanged)
    Q_PROPERTY(int streakCount READ streakCount NOTIFY stateChanged)
    Q_PROPERTY(int bestStreak READ bestStreak NOTIFY stateChanged)
    Q_PROPERTY(int totalAnsweredDays READ totalAnsweredDays NOTIFY stateChanged)
    Q_PROPERTY(bool hasAnsweredToday READ hasAnsweredToday NOTIFY stateChanged)
    Q_PROPERTY(bool answeredKnownToday READ answeredKnownToday NOTIFY stateChanged)
    Q_PROPERTY(bool answerRevealed READ answerRevealed NOTIFY stateChanged)
    Q_PROPERTY(QString userAnswerText READ userAnswerText WRITE setUserAnswerText NOTIFY userAnswerTextChanged)
    Q_PROPERTY(QVariantMap card READ card NOTIFY stateChanged)

public:
    DailyQuestionViewModel(
        std::shared_ptr<services::IQuestionTrainingService> trainingService,
        std::shared_ptr<services::LocalStore> store,
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~DailyQuestionViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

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

    // Source of "today". Defaults to the local calendar date; tests set a
    // fixed date to check the streak across days and clock changes.
    void setDateProvider(std::function<QDate()> provider);

    Q_INVOKABLE void refreshForToday();
    Q_INVOKABLE void submitAnswerAndReveal();
    Q_INVOKABLE void markTodayResult(bool known);

signals:
    void uiLanguageChanged();
    void userAnswerTextChanged();
    void stateChanged();

private:
    int computeEffectiveStreak(const models::DailyQuestionState& state, const QDate& today) const;
    models::FlashcardItem pickCardForDate(const QDate& date) const;
    bool isUk() const;
    QDate today() const;

    std::shared_ptr<services::IQuestionTrainingService> m_trainingService;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<services::AchievementService> m_achievementService;
    std::function<QDate()> m_dateProvider;

    QString m_uiLanguage{QStringLiteral("en")};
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
};

} // namespace devdialogue::viewmodels
