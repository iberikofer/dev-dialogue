#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <optional>

#include "models/ApiContracts.hpp"
#include "models/StudyPlanModels.hpp"
#include "services/LocalStore.hpp"

using namespace devdialogue;
using namespace devdialogue::models;
using namespace devdialogue::services;

TEST(TestLocalStore, MissingEmptyAndCorruptFilesResetToDefaults) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    // 1. Missing file
    {
        const QString path = tempDir.filePath(QStringLiteral("missing.json"));
        LocalStore store(path);
        EXPECT_TRUE(store.knownCardIds().isEmpty());
        EXPECT_EQ(store.reviewedCardsCount(), 0);
        EXPECT_EQ(store.preparationAnalyzedCount(), 0);
        EXPECT_TRUE(store.visitedTabs().isEmpty());
        EXPECT_TRUE(store.studyPlanItems().isEmpty());
        EXPECT_TRUE(store.dailyState().lastAnsweredDate.isEmpty());
        EXPECT_EQ(store.dailyState().streakCount, 0);
        EXPECT_TRUE(store.unlockedAchievements().isEmpty());
    }

    // 2. Empty file
    {
        const QString path = tempDir.filePath(QStringLiteral("empty.json"));
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.close();

        LocalStore store(path);
        EXPECT_TRUE(store.knownCardIds().isEmpty());
        EXPECT_TRUE(store.studyPlanItems().isEmpty());
    }

    // 3. Corrupt JSON
    {
        const QString path = tempDir.filePath(QStringLiteral("corrupt.json"));
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write("{ invalid json !!!");
        f.close();

        LocalStore store(path);
        EXPECT_TRUE(store.knownCardIds().isEmpty());
        EXPECT_EQ(store.reviewedCardsCount(), 0);
        EXPECT_TRUE(store.unlockedAchievements().isEmpty());
    }

    // 4. Unsupported schema version
    {
        const QString path = tempDir.filePath(QStringLiteral("future_schema.json"));
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(R"({"schemaVersion": 999, "reviewedCardsCount": 42})");
        f.close();

        LocalStore store(path);
        EXPECT_EQ(store.reviewedCardsCount(), 0);
    }
}

TEST(TestLocalStore, RoundTripPersistenceAcrossReload) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("nested/state.json"));

    {
        LocalStore store(path);
        store.setCardKnown(QStringLiteral("fe-1"), true);
        store.setCardKnown(QStringLiteral("be-2"), true);
        store.setCardKnown(QStringLiteral("be-2"), false);
        store.incrementReviewedCardsCount(5);
        store.incrementPreparationAnalyzedCount();
        EXPECT_TRUE(store.markTabVisited(QStringLiteral("home")));
        EXPECT_FALSE(store.markTabVisited(QStringLiteral("home")));
        EXPECT_TRUE(store.markTabVisited(QStringLiteral("daily")));

        StudyPlanItem item;
        item.id = QStringLiteral("fe-react-core");
        item.topicId = QStringLiteral("fe-react-core");
        item.direction = QStringLiteral("frontend");
        item.titleEn = QStringLiteral("React Core");
        item.titleUk = QStringLiteral("Основи React");
        item.categoryEn = QStringLiteral("Framework");
        item.categoryUk = QStringLiteral("Фреймворк");
        item.priority = QStringLiteral("high");
        item.isManual = false;
        item.completed = true;
        item.addedAtIso = QStringLiteral("2026-12-01T10:00:00Z");
        item.completedAtIso = QStringLiteral("2026-12-02T12:00:00Z");
        item.materials.append({QStringLiteral("React Docs"), QStringLiteral("https://react.dev/learn")});
        store.setStudyPlanItems({item});

        DailyQuestionState daily;
        daily.lastAnsweredDate = QStringLiteral("2026-12-04");
        daily.lastAnsweredKnown = true;
        daily.streakCount = 3;
        daily.bestStreak = 4;
        daily.historyDates = {
            QStringLiteral("2026-12-02"),
            QStringLiteral("2026-12-03"),
            QStringLiteral("2026-12-04")
        };
        store.setDailyState(daily);

        store.markAchievementUnlocked(QStringLiteral("daily_habit"), QStringLiteral("2026-12-02"));
        store.markAchievementUnlocked(QStringLiteral("streak_3"), QStringLiteral("2026-12-04"));
    }

    // Reload from disk in a fresh LocalStore instance
    LocalStore reloaded(path);
    EXPECT_TRUE(reloaded.knownCardIds().contains(QStringLiteral("fe-1")));
    EXPECT_FALSE(reloaded.knownCardIds().contains(QStringLiteral("be-2")));
    EXPECT_EQ(reloaded.reviewedCardsCount(), 5);
    EXPECT_EQ(reloaded.preparationAnalyzedCount(), 1);
    EXPECT_EQ(reloaded.visitedTabs().size(), 2);
    EXPECT_TRUE(reloaded.visitedTabs().contains(QStringLiteral("home")));
    EXPECT_TRUE(reloaded.visitedTabs().contains(QStringLiteral("daily")));

    ASSERT_EQ(reloaded.studyPlanItems().size(), 1);
    const auto& loadedItem = reloaded.studyPlanItems().first();
    EXPECT_EQ(loadedItem.id, QStringLiteral("fe-react-core"));
    EXPECT_EQ(loadedItem.titleEn, QStringLiteral("React Core"));
    EXPECT_EQ(loadedItem.titleUk, QStringLiteral("Основи React"));
    EXPECT_EQ(loadedItem.categoryEn, QStringLiteral("Framework"));
    EXPECT_EQ(loadedItem.categoryUk, QStringLiteral("Фреймворк"));
    EXPECT_TRUE(loadedItem.completed);
    ASSERT_EQ(loadedItem.materials.size(), 1);
    EXPECT_EQ(loadedItem.materials.first().url, QStringLiteral("https://react.dev/learn"));

    EXPECT_EQ(reloaded.dailyState().lastAnsweredDate, QStringLiteral("2026-12-04"));
    EXPECT_TRUE(reloaded.dailyState().lastAnsweredKnown);
    EXPECT_EQ(reloaded.dailyState().streakCount, 3);
    EXPECT_EQ(reloaded.dailyState().bestStreak, 4);
    EXPECT_EQ(reloaded.dailyState().historyDates.size(), 3);

    EXPECT_TRUE(reloaded.isAchievementUnlocked(QStringLiteral("daily_habit")));
    EXPECT_EQ(reloaded.achievementUnlockedDate(QStringLiteral("streak_3")), QStringLiteral("2026-12-04"));
}

TEST(TestLocalStore, ProfileKeysAndFilesAreIsolatedPerAccount) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    UserProfile demoCandidate;
    demoCandidate.id = "mock-user-123";
    demoCandidate.email = "candidate@devdialogue.local";
    demoCandidate.role = UserRole::User;

    UserProfile demoAdmin;
    demoAdmin.id = "mock-user-123";
    demoAdmin.email = "admin@devdialogue.local";
    demoAdmin.role = UserRole::Admin;

    UserProfile userA;
    userA.id = "u-alpha";
    userA.email = "alpha@example.com";
    userA.role = UserRole::User;

    UserProfile userB;
    userB.id = "u-beta";
    userB.email = "beta@example.com";
    userB.role = UserRole::User;

    const QString guestKey = LocalStore::profileKeyForUser(std::nullopt);
    const QString candidateKey = LocalStore::profileKeyForUser(demoCandidate);
    const QString adminKey = LocalStore::profileKeyForUser(demoAdmin);
    const QString userAKey = LocalStore::profileKeyForUser(userA);
    const QString userBKey = LocalStore::profileKeyForUser(userB);

    EXPECT_NE(guestKey, candidateKey);
    EXPECT_NE(candidateKey, adminKey);
    EXPECT_NE(adminKey, userAKey);
    EXPECT_NE(userAKey, userBKey);

    LocalStore store(tempDir.path(), candidateKey);
    int profileChangeCount = 0;
    QObject::connect(&store, &LocalStore::profileChanged, [&]() {
        profileChangeCount++;
    });

    // Calling setProfileKey with the same key must be a no-op
    store.setProfileKey(candidateKey);
    EXPECT_EQ(profileChangeCount, 0);

    // Mutate Demo candidate progress
    store.setCardKnown(QStringLiteral("fe-1"), true);
    store.incrementReviewedCardsCount(4);
    DailyQuestionState candDaily;
    candDaily.lastAnsweredDate = QStringLiteral("2026-12-04");
    candDaily.streakCount = 2;
    candDaily.bestStreak = 2;
    candDaily.historyDates = {QStringLiteral("2026-12-03"), QStringLiteral("2026-12-04")};
    store.setDailyState(candDaily);
    const QString candidateFile = store.storageFilePath();

    // Switch to Demo admin -> clean separate state
    store.setProfileKey(adminKey);
    EXPECT_EQ(profileChangeCount, 1);
    EXPECT_NE(store.storageFilePath(), candidateFile);
    EXPECT_TRUE(store.knownCardIds().isEmpty());
    EXPECT_EQ(store.reviewedCardsCount(), 0);
    EXPECT_EQ(store.dailyState().streakCount, 0);

    store.setCardKnown(QStringLiteral("be-1"), true);
    store.markAchievementUnlocked(QStringLiteral("first_card"), QStringLiteral("2026-12-04"));

    // Switch to User A -> clean separate state
    store.setProfileKey(userAKey);
    EXPECT_EQ(profileChangeCount, 2);
    EXPECT_TRUE(store.knownCardIds().isEmpty());
    EXPECT_FALSE(store.isAchievementUnlocked(QStringLiteral("first_card")));

    // Switch back to Demo candidate -> original progress intact, admin card absent
    store.setProfileKey(candidateKey);
    EXPECT_EQ(profileChangeCount, 3);
    EXPECT_TRUE(store.knownCardIds().contains(QStringLiteral("fe-1")));
    EXPECT_FALSE(store.knownCardIds().contains(QStringLiteral("be-1")));
    EXPECT_EQ(store.reviewedCardsCount(), 4);
    EXPECT_EQ(store.dailyState().streakCount, 2);
}
