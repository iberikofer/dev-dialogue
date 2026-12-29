#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVector>
#include <optional>

#include "models/ApiContracts.hpp"
#include "models/CloudSyncModels.hpp"
#include "models/StudyPlanModels.hpp"
#include "models/TrainingModels.hpp"

namespace devdialogue::services {

// Unified local JSON storage for non-sensitive learning state:
// known flashcards, study plan items, daily question streak, achievements,
// bookmarked library links, and notes.
class LocalStore : public QObject {
    Q_OBJECT

public:
    static constexpr int CurrentSchemaVersion = 1;
    static constexpr int CloudSyncSchemaVersion = 1;

    explicit LocalStore(QObject* parent = nullptr);
    explicit LocalStore(const QString& storageFilePath, QObject* parent = nullptr);
    LocalStore(const QString& baseDir, const QString& profileKey, QObject* parent = nullptr);
    ~LocalStore() override = default;

    static QString profileKeyForUser(const std::optional<models::UserProfile>& user);
    static QString storagePathForProfile(const QString& baseDir, const QString& profileKey);

    QString profileKey() const { return m_profileKey; }
    void setProfileKey(const QString& profileKey, bool resetData = false);
    // Clears all persisted learning/achievement state for the active profile (used for fresh demo sessions).
    void clearCurrentProfileData();

    QString storageFilePath() const { return m_filePath; }

    // Flashcard deck state
    const QSet<QString>& knownCardIds() const { return m_knownCardIds; }
    const QSet<QString>& reviewCardIds() const { return m_reviewCardIds; }
    void setCardKnown(const QString& cardId, bool known);
    void resetKnownCards(const QSet<QString>& cardIds);

    // Custom AI flashcards & user folders (persisted across app updates)
    const QVector<models::FlashcardItem>& customCards() const { return m_customCards; }
    void addCustomCards(const QVector<models::FlashcardItem>& cards);
    void removeCustomCard(const QString& cardId);
    void updateCardCaseQuestion(const QString& cardId, const QString& caseUk, const QString& caseEn);
    QString cachedCaseQuestion(const QString& cardId, bool uk) const;

    const QVector<models::CustomFlashcardFolder>& customFolders() const { return m_customFolders; }
    void upsertCustomFolder(const models::CustomFlashcardFolder& folder);
    void removeCustomFolder(const QString& folderId);

    QStringList foldersForCard(const QString& cardId) const { return m_cardFolders.value(cardId); }
    void setCardInFolder(const QString& cardId, const QString& folderId, bool inFolder);

    // Unified Study Plan hub blocks
    const QVector<models::StudyPlanBlock>& studyPlans() const { return m_studyPlans; }
    void upsertStudyPlan(const models::StudyPlanBlock& plan);
    void removeStudyPlan(const QString& planId);

    int reviewedCardsCount() const { return m_reviewedCardsCount; }
    void incrementReviewedCardsCount(int delta = 1);

    int preparationAnalyzedCount() const { return m_preparationAnalyzedCount; }
    void incrementPreparationAnalyzedCount();

    const QSet<QString>& visitedTabs() const { return m_visitedTabs; }
    bool markTabVisited(const QString& tabKey);

    // Study plan state
    const QVector<models::StudyPlanItem>& studyPlanItems() const { return m_studyPlanItems; }
    void setStudyPlanItems(const QVector<models::StudyPlanItem>& items);

    // Daily question state
    const models::DailyQuestionState& dailyState() const { return m_dailyState; }
    void setDailyState(const models::DailyQuestionState& state);

    // Achievements unlocked state (achievement id -> unlocked yyyy-MM-dd)
    const QHash<QString, QString>& unlockedAchievements() const { return m_unlockedAchievements; }
    bool isAchievementUnlocked(const QString& id) const { return m_unlockedAchievements.contains(id); }
    QString achievementUnlockedDate(const QString& id) const { return m_unlockedAchievements.value(id); }
    void markAchievementUnlocked(const QString& id, const QString& dateIso);

    // Library bookmarks, keyed by link URL
    const QSet<QString>& bookmarkedUrls() const { return m_bookmarkedUrls; }
    bool isBookmarked(const QString& url) const { return m_bookmarkedUrls.contains(url); }
    void setBookmarked(const QString& url, bool bookmarked);

    // Notes, keyed by "topic:<id>" or "question:<card id>"
    const QHash<QString, models::NoteEntry>& notes() const { return m_notes; }
    models::NoteEntry note(const QString& key) const { return m_notes.value(key); }
    // Empty or blank text removes the note.
    void setNote(const QString& key, const QString& text, const QString& updatedAtIso);
    void removeNote(const QString& key);

    // Persisted interview completion stats for achievements
    int completedInterviewsCount() const { return m_completedInterviewsCount; }
    int bestInterviewScore() const { return m_bestInterviewScore; }
    const QSet<QString>& completedInterviewDirections() const { return m_completedInterviewDirections; }
    void recordCompletedInterview(const QString& direction, int score);

    // Local 5-question blitz quiz best record (never sent to server leaderboard)
    int blitzBestScore() const { return m_blitzBestScore; }
    int blitzBestTimeSeconds() const { return m_blitzBestTimeSeconds; }
    void updateBlitzRecord(int score, int elapsedSeconds);

    // Cloud interview sync queue (versioned independently via CloudSyncSchemaVersion)
    const QVector<models::CloudSyncQueueItem>& cloudSyncItems() const { return m_cloudSyncItems; }
    std::optional<models::CloudSyncQueueItem> cloudSyncItem(const QString& clientInterviewId) const;
    void upsertCloudSyncItem(const models::CloudSyncQueueItem& item);

    // Silent background cloud sync outbox (Local-First)
    struct CloudSyncItem {
        QString idempotencyKey;
        QString endpoint;
        QString verb;
        QString payloadJson;
        QString updatedAt;
        int retryCount{0};
    };
    const QVector<CloudSyncItem>& cloudSyncOutbox() const { return m_cloudSyncOutbox; }
    void enqueueCloudSync(const CloudSyncItem& item);
    void removeCloudSyncItem(const QString& idempotencyKey);
    void incrementCloudSyncRetry(const QString& idempotencyKey);

    // Cached leaderboard JSON snapshot for instant Local-First rendering
    QString cachedLeaderboardJson() const { return m_cachedLeaderboardJson; }
    void setCachedLeaderboardJson(const QString& json);

    // Cached global achievement rarity stats JSON for instant offline display
    QString cachedAchievementStatsJson() const { return m_cachedAchievementStatsJson; }
    void setCachedAchievementStatsJson(const QString& json);

signals:
    void profileChanged();
    void storeChanged();
    void cloudSyncChanged();
    void cloudSyncEnqueued();

private:
    void load();
    void save();
    void resetToDefaults();

    QString m_baseDir;
    QString m_profileKey;
    QString m_filePath;
    QSet<QString> m_knownCardIds;
    QSet<QString> m_reviewCardIds;
    QVector<models::FlashcardItem> m_customCards;
    QVector<models::CustomFlashcardFolder> m_customFolders;
    QHash<QString, QStringList> m_cardFolders;
    QHash<QString, QPair<QString, QString>> m_caseCache; // cardId -> (uk, en)
    QVector<models::StudyPlanBlock> m_studyPlans;
    int m_reviewedCardsCount{0};
    int m_preparationAnalyzedCount{0};
    QSet<QString> m_visitedTabs;
    QVector<models::StudyPlanItem> m_studyPlanItems;
    models::DailyQuestionState m_dailyState;
    QHash<QString, QString> m_unlockedAchievements;
    QSet<QString> m_bookmarkedUrls;
    QHash<QString, models::NoteEntry> m_notes;
    int m_completedInterviewsCount{0};
    int m_bestInterviewScore{0};
    QSet<QString> m_completedInterviewDirections;
    int m_blitzBestScore{0};
    int m_blitzBestTimeSeconds{0};
    QVector<models::CloudSyncQueueItem> m_cloudSyncItems;
    QVector<CloudSyncItem> m_cloudSyncOutbox;
    QString m_cachedLeaderboardJson;
    QString m_cachedAchievementStatsJson;
};

} // namespace devdialogue::services
