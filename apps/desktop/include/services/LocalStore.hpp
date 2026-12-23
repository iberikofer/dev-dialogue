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
    void setProfileKey(const QString& profileKey);

    QString storageFilePath() const { return m_filePath; }

    // Flashcard deck state
    const QSet<QString>& knownCardIds() const { return m_knownCardIds; }
    void setCardKnown(const QString& cardId, bool known);
    void resetKnownCards(const QSet<QString>& cardIds);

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

signals:
    void profileChanged();
    void storeChanged();
    void cloudSyncChanged();

private:
    void load();
    void save();
    void resetToDefaults();

    QString m_baseDir;
    QString m_profileKey;
    QString m_filePath;
    QSet<QString> m_knownCardIds;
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
};

} // namespace devdialogue::services
