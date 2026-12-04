#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <memory>

#include "models/TrainingModels.hpp"
#include "services/AchievementService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class TrainingViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString direction READ direction WRITE setDirection NOTIFY filterChanged)
    Q_PROPERTY(QString topicId READ topicId WRITE setTopicId NOTIFY filterChanged)
    Q_PROPERTY(QString level READ level WRITE setLevel NOTIFY filterChanged)
    Q_PROPERTY(QStringList directions READ directions CONSTANT)
    Q_PROPERTY(QVariantList availableTopics READ availableTopics NOTIFY topicsChanged)
    Q_PROPERTY(int deckTotalCount READ deckTotalCount NOTIFY deckStatsChanged)
    Q_PROPERTY(int deckKnownCount READ deckKnownCount NOTIFY deckStatsChanged)

    Q_PROPERTY(bool sessionActive READ sessionActive NOTIFY sessionChanged)
    Q_PROPERTY(bool sessionCompleted READ sessionCompleted NOTIFY sessionChanged)
    Q_PROPERTY(bool answerRevealed READ answerRevealed NOTIFY sessionChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY sessionChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY sessionChanged)
    Q_PROPERTY(int knownInSessionCount READ knownInSessionCount NOTIFY sessionChanged)
    Q_PROPERTY(int reviewInSessionCount READ reviewInSessionCount NOTIFY sessionChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY sessionChanged)
    Q_PROPERTY(int hardCardsCount READ hardCardsCount NOTIFY sessionChanged)
    Q_PROPERTY(QVariantMap currentCard READ currentCard NOTIFY sessionChanged)
    Q_PROPERTY(QVariantList reviewMaterials READ reviewMaterials NOTIFY sessionChanged)

public:
    TrainingViewModel(
        std::shared_ptr<services::IQuestionTrainingService> trainingService,
        std::shared_ptr<services::LocalStore> store,
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~TrainingViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QString direction() const { return m_direction; }
    void setDirection(const QString& direction);

    QString topicId() const { return m_topicId; }
    void setTopicId(const QString& topicId);

    QString level() const { return m_level; }
    void setLevel(const QString& level);

    QStringList directions() const;
    QVariantList availableTopics() const { return m_availableTopics; }
    int deckTotalCount() const { return m_deckTotalCount; }
    int deckKnownCount() const { return m_deckKnownCount; }

    bool sessionActive() const { return m_sessionActive; }
    bool sessionCompleted() const { return m_sessionCompleted; }
    bool answerRevealed() const { return m_answerRevealed; }
    int currentIndex() const { return m_currentIndex; }
    int totalCount() const { return static_cast<int>(m_sessionCards.size()); }
    int knownInSessionCount() const;
    int reviewInSessionCount() const;
    bool canGoBack() const { return m_sessionActive && !m_sessionCompleted && m_currentIndex > 0; }
    int hardCardsCount() const { return reviewInSessionCount(); }
    QVariantMap currentCard() const;
    QVariantList reviewMaterials() const;

    Q_INVOKABLE void startSession();
    Q_INVOKABLE void retryHardCards();
    Q_INVOKABLE void revealAnswer();
    Q_INVOKABLE void markKnown();
    Q_INVOKABLE void markForReview();
    Q_INVOKABLE void previousCard();
    Q_INVOKABLE void exitSession();
    Q_INVOKABLE void resetKnownForCurrentDeck();

signals:
    void uiLanguageChanged();
    void filterChanged();
    void topicsChanged();
    void deckStatsChanged();
    void sessionChanged();

private:
    void rebuildTopics();
    void updateDeckStats();
    void startWithCards(QVector<models::FlashcardItem> cards);
    void applyDecision(bool known);
    bool isUk() const;

    std::shared_ptr<services::IQuestionTrainingService> m_trainingService;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<services::AchievementService> m_achievementService;

    QString m_uiLanguage{QStringLiteral("en")};
    QString m_direction{QStringLiteral("frontend")};
    QString m_topicId;
    QString m_level{QStringLiteral("all")};

    QVariantList m_availableTopics;
    int m_deckTotalCount{0};
    int m_deckKnownCount{0};

    bool m_sessionActive{false};
    bool m_sessionCompleted{false};
    bool m_answerRevealed{false};
    int m_currentIndex{0};
    quint64 m_sessionSeedCounter{0};

    QVector<models::FlashcardItem> m_sessionCards;
    QHash<QString, bool> m_sessionDecisions; // card id -> known (true) / review (false)
};

} // namespace devdialogue::viewmodels
