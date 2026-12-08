#include <gtest/gtest.h>

#include <QDate>
#include <QSet>
#include <QTemporaryDir>
#include <memory>

#include "services/AchievementService.hpp"
#include "services/LocalQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"
#include "viewmodels/DailyQuestionViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::services;
using namespace devdialogue::viewmodels;

namespace {

struct DailyFixture {
    QTemporaryDir tempDir;
    QDate fakeToday{2026, 12, 1};
    std::shared_ptr<LocalStore> store;
    std::shared_ptr<LocalQuestionTrainingService> trainingService;
    std::shared_ptr<AchievementService> achievementService;
    std::unique_ptr<DailyQuestionViewModel> vm;

    explicit DailyFixture(const QString& profileKey = QStringLiteral("user:daily-test")) {
        EXPECT_TRUE(tempDir.isValid());
        store = std::make_shared<LocalStore>(tempDir.path(), profileKey);
        trainingService = std::make_shared<LocalQuestionTrainingService>();
        achievementService = std::make_shared<AchievementService>(store, trainingService);
        vm = std::make_unique<DailyQuestionViewModel>(trainingService, store, achievementService);
        vm->setDateProvider([this]() { return fakeToday; });
    }
};

} // namespace

TEST(TestDailyQuestion, SameDateGivesDeterministicQuestionAndRotatesAcrossDays) {
    DailyFixture fx;
    const QString firstId = fx.vm->card().value(QStringLiteral("id")).toString();
    const QString firstQuestion = fx.vm->card().value(QStringLiteral("question")).toString();
    ASSERT_FALSE(firstId.isEmpty());
    ASSERT_FALSE(firstQuestion.isEmpty());

    // Re-evaluating or reconstructing on the exact same day yields the exact same card
    fx.vm->refreshForToday();
    EXPECT_EQ(fx.vm->card().value(QStringLiteral("id")).toString(), firstId);

    DailyQuestionViewModel secondVm(fx.trainingService, fx.store, fx.achievementService);
    secondVm.setDateProvider([&]() { return fx.fakeToday; });
    EXPECT_EQ(secondVm.card().value(QStringLiteral("id")).toString(), firstId);

    // Stepping across 30 days rotates through many distinct questions
    QSet<QString> seenIds;
    for (int i = 0; i < 30; ++i) {
        fx.fakeToday = QDate(2026, 12, 1).addDays(i);
        fx.vm->refreshForToday();
        seenIds.insert(fx.vm->card().value(QStringLiteral("id")).toString());
    }
    EXPECT_GT(seenIds.size(), 15);
}

TEST(TestDailyQuestion, SingleAnswerPerDayAndReopenPreservesResult) {
    DailyFixture fx;
    EXPECT_FALSE(fx.vm->hasAnsweredToday());
    EXPECT_FALSE(fx.vm->answerRevealed());
    EXPECT_EQ(fx.vm->streakCount(), 0);

    fx.vm->setUserAnswerText(QStringLiteral("My draft answer"));
    fx.vm->submitAnswerAndReveal();
    EXPECT_TRUE(fx.vm->answerRevealed());
    EXPECT_FALSE(fx.vm->hasAnsweredToday());

    fx.vm->markTodayResult(true);
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_TRUE(fx.vm->answeredKnownToday());
    EXPECT_EQ(fx.vm->streakCount(), 1);
    EXPECT_EQ(fx.vm->bestStreak(), 1);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 1);

    // Second submission on the same day must be ignored
    fx.vm->markTodayResult(false);
    EXPECT_TRUE(fx.vm->answeredKnownToday());
    EXPECT_EQ(fx.vm->streakCount(), 1);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 1);
    EXPECT_EQ(fx.store->dailyState().historyDates.size(), 1);

    // Simulate closing and reopening the app on the same day
    auto reloadedStore = std::make_shared<LocalStore>(fx.tempDir.path(), QStringLiteral("user:daily-test"));
    auto reloadedAch = std::make_shared<AchievementService>(reloadedStore, fx.trainingService);
    DailyQuestionViewModel reopenedVm(fx.trainingService, reloadedStore, reloadedAch);
    reopenedVm.setDateProvider([&]() { return fx.fakeToday; });

    EXPECT_TRUE(reopenedVm.hasAnsweredToday());
    EXPECT_TRUE(reopenedVm.answeredKnownToday());
    EXPECT_TRUE(reopenedVm.answerRevealed());
    EXPECT_EQ(reopenedVm.streakCount(), 1);
    EXPECT_EQ(reopenedVm.card().value(QStringLiteral("id")).toString(),
              fx.vm->card().value(QStringLiteral("id")).toString());
}

TEST(TestDailyQuestion, ConsecutiveDaysIncrementStreakAndUnlockStreakThree) {
    DailyFixture fx;

    // Day 1 (2026-12-01)
    fx.vm->markTodayResult(true);
    EXPECT_EQ(fx.vm->streakCount(), 1);
    EXPECT_EQ(fx.vm->bestStreak(), 1);
    EXPECT_TRUE(fx.store->isAchievementUnlocked(QStringLiteral("daily_habit")));
    EXPECT_FALSE(fx.store->isAchievementUnlocked(QStringLiteral("streak_3")));

    // Day 2 (2026-12-02): yesterday's streak remains alive before answering today
    fx.fakeToday = QDate(2026, 12, 2);
    fx.vm->refreshForToday();
    EXPECT_FALSE(fx.vm->hasAnsweredToday());
    EXPECT_FALSE(fx.vm->answerRevealed());
    EXPECT_EQ(fx.vm->streakCount(), 1);

    fx.vm->markTodayResult(false);
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_FALSE(fx.vm->answeredKnownToday());
    EXPECT_EQ(fx.vm->streakCount(), 2);
    EXPECT_EQ(fx.vm->bestStreak(), 2);

    // Day 3 (2026-12-03) -> reaches 3-day streak achievement
    fx.fakeToday = QDate(2026, 12, 3);
    fx.vm->refreshForToday();
    fx.vm->markTodayResult(true);
    EXPECT_EQ(fx.vm->streakCount(), 3);
    EXPECT_EQ(fx.vm->bestStreak(), 3);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 3);
    EXPECT_TRUE(fx.store->isAchievementUnlocked(QStringLiteral("streak_3")));
}

TEST(TestDailyQuestion, SkippingDayResetsActiveStreakButPreservesBestStreak) {
    DailyFixture fx;

    // Day 1 & Day 2 answered
    fx.vm->markTodayResult(true);
    fx.fakeToday = QDate(2026, 12, 2);
    fx.vm->refreshForToday();
    fx.vm->markTodayResult(true);
    EXPECT_EQ(fx.vm->streakCount(), 2);
    EXPECT_EQ(fx.vm->bestStreak(), 2);

    // Skip Day 3 -> jump to Day 4 (2026-12-04)
    fx.fakeToday = QDate(2026, 12, 4);
    fx.vm->refreshForToday();
    EXPECT_FALSE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 0);
    EXPECT_EQ(fx.vm->bestStreak(), 2);

    // Answering on Day 4 starts a new streak at 1
    fx.vm->markTodayResult(true);
    EXPECT_EQ(fx.vm->streakCount(), 1);
    EXPECT_EQ(fx.vm->bestStreak(), 2);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 3);
}

TEST(TestDailyQuestion, BackwardClockMoveUsesHistoryWithoutCorruptingStreak) {
    DailyFixture fx;

    for (int d = 1; d <= 3; ++d) {
        fx.fakeToday = QDate(2026, 12, d);
        fx.vm->refreshForToday();
        fx.vm->markTodayResult(true);
    }
    EXPECT_EQ(fx.vm->streakCount(), 3);
    EXPECT_EQ(fx.vm->bestStreak(), 3);

    // System clock moved back to Dec 2
    fx.fakeToday = QDate(2026, 12, 2);
    fx.vm->refreshForToday();
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 2);
    EXPECT_EQ(fx.vm->bestStreak(), 3);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 3);

    // Clock moved back to Dec 1
    fx.fakeToday = QDate(2026, 12, 1);
    fx.vm->refreshForToday();
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 1);

    // Clock restored to Dec 3 -> full 3-day streak still intact
    fx.fakeToday = QDate(2026, 12, 3);
    fx.vm->refreshForToday();
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 3);
    EXPECT_EQ(fx.vm->bestStreak(), 3);
}

TEST(TestDailyQuestion, LanguageAndProfileSwitchUpdateQuestionAndProgress) {
    DailyFixture fx(QStringLiteral("demo:candidate"));

    const QString questionEn = fx.vm->card().value(QStringLiteral("question")).toString();
    fx.vm->setUiLanguage(QStringLiteral("uk"));
    const QString questionUk = fx.vm->card().value(QStringLiteral("question")).toString();
    EXPECT_NE(questionEn, questionUk);

    fx.vm->setUserAnswerText(QStringLiteral("Candidate answer"));
    fx.vm->markTodayResult(true);
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 1);

    // Switch to another profile -> today's state resets cleanly
    fx.store->setProfileKey(QStringLiteral("demo:admin"));
    EXPECT_FALSE(fx.vm->hasAnsweredToday());
    EXPECT_FALSE(fx.vm->answerRevealed());
    EXPECT_TRUE(fx.vm->userAnswerText().isEmpty());
    EXPECT_EQ(fx.vm->streakCount(), 0);
    EXPECT_EQ(fx.vm->totalAnsweredDays(), 0);

    // Switch back -> candidate progress restored
    fx.store->setProfileKey(QStringLiteral("demo:candidate"));
    EXPECT_TRUE(fx.vm->hasAnsweredToday());
    EXPECT_EQ(fx.vm->streakCount(), 1);
}

TEST(TestDailyQuestion, AdaptiveModeFavorsTargetDirectionAndLevelInQuizDeck) {
    DailyFixture fx;
    const auto allCards = fx.trainingService->allCards();
    ASSERT_GT(allCards.size(), 10);

    const auto weighted = DailyQuestionViewModel::buildWeightedQuizDeck(
        allCards,
        true,
        QStringLiteral("backend"),
        QStringLiteral("junior"),
        {QStringLiteral("C#"), QStringLiteral("PostgreSQL")},
        12345u);
    ASSERT_EQ(weighted.size(), allCards.size());

    // First slice of cards should be heavily dominated (>= 70%) by the target track
    const int headWindow = std::min<int>(10, static_cast<int>(weighted.size()));
    int backendHits = 0;
    for (int i = 0; i < headWindow; ++i) {
        if (weighted.at(i).direction == QLatin1String("backend")) {
            ++backendHits;
        }
    }
    EXPECT_GE(backendHits, 7);
}
