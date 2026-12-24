#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "services/AuthService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LeaderboardService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class LeaderboardViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY stateChanged)
    Q_PROPERTY(bool isRefreshing READ isRefreshing NOTIFY stateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged)

    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY filtersChanged)
    Q_PROPERTY(QString direction READ direction WRITE setDirection NOTIFY filtersChanged)
    Q_PROPERTY(QString level READ level WRITE setLevel NOTIFY filtersChanged)
    Q_PROPERTY(QString period READ period WRITE setPeriod NOTIFY filtersChanged)
    Q_PROPERTY(QVariantList directionOptions READ directionOptions NOTIFY optionsChanged)
    Q_PROPERTY(QVariantList levelOptions READ levelOptions NOTIFY optionsChanged)

    Q_PROPERTY(QVariantList items READ items NOTIFY stateChanged)
    Q_PROPERTY(QVariantList topThree READ topThree NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap myEntry READ myEntry NOTIFY stateChanged)
    Q_PROPERTY(bool hasMyEntry READ hasMyEntry NOTIFY stateChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY stateChanged)
    Q_PROPERTY(int page READ page NOTIFY stateChanged)
    Q_PROPERTY(int pageSize READ pageSize CONSTANT)
    Q_PROPERTY(int totalPages READ totalPages NOTIFY stateChanged)
    Q_PROPERTY(int minCompletedInterviews READ minCompletedInterviews NOTIFY stateChanged)
    Q_PROPERTY(int totalAchievements READ totalAchievements NOTIFY stateChanged)
    Q_PROPERTY(int maxAchievementPoints READ maxAchievementPoints NOTIFY stateChanged)

    // Local 5-question timed blitz quiz mini-game (never sent to server leaderboard)
    Q_PROPERTY(bool blitzActive READ blitzActive NOTIFY blitzChanged)
    Q_PROPERTY(bool blitzCompleted READ blitzCompleted NOTIFY blitzChanged)
    Q_PROPERTY(int blitzIndex READ blitzIndex NOTIFY blitzChanged)
    Q_PROPERTY(int blitzTotal READ blitzTotal CONSTANT)
    Q_PROPERTY(int blitzScore READ blitzScore NOTIFY blitzChanged)
    Q_PROPERTY(int blitzElapsedSeconds READ blitzElapsedSeconds NOTIFY blitzChanged)
    Q_PROPERTY(int blitzBestScore READ blitzBestScore NOTIFY blitzChanged)
    Q_PROPERTY(int blitzBestTimeSeconds READ blitzBestTimeSeconds NOTIFY blitzChanged)
    Q_PROPERTY(QVariantMap currentBlitzQuestion READ currentBlitzQuestion NOTIFY blitzChanged)
    Q_PROPERTY(QStringList puzzleSelectedSlots READ puzzleSelectedSlots NOTIFY blitzChanged)
    Q_PROPERTY(QString puzzleFeedback READ puzzleFeedback NOTIFY blitzChanged)

public:
    static constexpr int DefaultPageSize = 20;
    static constexpr int BlitzQuestionCount = 5;

    LeaderboardViewModel(
        std::shared_ptr<services::LeaderboardService> leaderboardService,
        std::shared_ptr<services::AuthService> authService,
        std::shared_ptr<services::IQuestionTrainingService> trainingService,
        std::shared_ptr<services::LocalStore> store,
        QObject* parent = nullptr
    );
    ~LeaderboardViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    bool isLoading() const { return m_isLoading; }
    bool isRefreshing() const { return m_isRefreshing; }
    QString errorMessage() const { return m_errorMessage; }

    QString mode() const { return m_mode; }
    void setMode(const QString& mode);

    QString direction() const { return m_direction; }
    void setDirection(const QString& direction);

    QString level() const { return m_level; }
    void setLevel(const QString& level);

    QString period() const { return m_period; }
    void setPeriod(const QString& period);

    QVariantList directionOptions() const { return m_directionOptions; }
    QVariantList levelOptions() const { return m_levelOptions; }

    QVariantList items() const { return m_items; }
    QVariantList topThree() const { return m_topThree; }
    QVariantMap myEntry() const { return m_myEntry; }
    bool hasMyEntry() const { return !m_myEntry.isEmpty(); }
    int totalCount() const { return m_totalCount; }
    int page() const { return m_page; }
    int pageSize() const { return DefaultPageSize; }
    int totalPages() const { return m_totalPages; }
    int minCompletedInterviews() const { return m_minCompletedInterviews; }
    int totalAchievements() const { return m_totalAchievements; }
    int maxAchievementPoints() const { return m_maxAchievementPoints; }

    bool blitzActive() const { return m_blitzActive; }
    bool blitzCompleted() const { return m_blitzCompleted; }
    int blitzIndex() const { return m_blitzIndex; }
    int blitzTotal() const { return BlitzQuestionCount; }
    int blitzScore() const { return m_blitzScore; }
    int blitzElapsedSeconds() const { return m_blitzElapsedSeconds; }
    int blitzBestScore() const { return m_blitzBestScore; }
    int blitzBestTimeSeconds() const { return m_blitzBestTimeSeconds; }
    QVariantMap currentBlitzQuestion() const;
    QStringList puzzleSelectedSlots() const { return m_puzzleSelectedSlots; }
    QString puzzleFeedback() const { return m_puzzleFeedback; }

    Q_INVOKABLE void loadOptions();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void goToPage(int page);

    Q_INVOKABLE void startBlitz();
    Q_INVOKABLE void answerBlitz(int optionIndex);
    Q_INVOKABLE void placePuzzleTag(const QString& tag);
    Q_INVOKABLE void clearPuzzleSlot(int slotIndex);
    Q_INVOKABLE void advancePuzzleRound();
    Q_INVOKABLE void tickBlitzSecond();
    Q_INVOKABLE void resetBlitz();

signals:
    void uiLanguageChanged();
    void filtersChanged();
    void optionsChanged();
    void stateChanged();
    void blitzChanged();

private:
    struct PuzzleSide {
        QString prompt;
        QStringList tokens;
        QStringList correctTerms;
        QStringList tagPool;
    };

    struct BlitzItem {
        PuzzleSide en;
        PuzzleSide uk;
    };

    void initCurrentRoundSlots();

    void rebuildOptions();
    bool isUk() const;
    QVariantMap mapEntry(const models::LeaderboardEntryDto& entry) const;

    std::shared_ptr<services::LeaderboardService> m_service;
    std::shared_ptr<services::AuthService> m_authService;
    std::shared_ptr<services::IQuestionTrainingService> m_trainingService;
    std::shared_ptr<services::LocalStore> m_store;

    QString m_uiLanguage{QStringLiteral("uk")};
    bool m_isLoading{false};
    bool m_isRefreshing{false};
    QString m_errorMessage;

    QString m_mode{QStringLiteral("overall")};
    QString m_direction;
    QString m_level;
    QString m_period{QStringLiteral("all")};
    QStringList m_rawDirections{
        QStringLiteral("frontend"), QStringLiteral("backend"),
        QStringLiteral("devops"), QStringLiteral("qa"), QStringLiteral("pm")
    };
    QStringList m_rawLevels{
        QStringLiteral("junior"), QStringLiteral("middle"), QStringLiteral("senior")
    };
    QVariantList m_directionOptions;
    QVariantList m_levelOptions;

    QVariantList m_items;
    QVariantList m_topThree;
    QVariantMap m_myEntry;
    int m_totalCount{0};
    int m_page{1};
    int m_totalPages{0};
    int m_minCompletedInterviews{1};
    int m_totalAchievements{14};
    int m_maxAchievementPoints{350};
    bool m_optionsLoaded{false};

    bool m_blitzActive{false};
    bool m_blitzCompleted{false};
    int m_blitzIndex{0};
    int m_blitzScore{0};
    int m_blitzElapsedSeconds{0};
    int m_blitzBestScore{0};
    int m_blitzBestTimeSeconds{0};
    QVector<BlitzItem> m_blitzItems;
    QStringList m_puzzleSelectedSlots;
    QString m_puzzleFeedback;
};

} // namespace devdialogue::viewmodels
