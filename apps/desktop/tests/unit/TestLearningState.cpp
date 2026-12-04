#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDate>
#include <QElapsedTimer>
#include <QFile>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>
#include <functional>
#include <memory>
#include <ostream>

#include "models/StudyPlanModels.hpp"
#include "services/AchievementService.hpp"
#include "services/DemoPreparationService.hpp"
#include "services/LocalQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"
#include "services/StudyPlanService.hpp"
#include "viewmodels/DailyQuestionViewModel.hpp"
#include "viewmodels/PreparationViewModel.hpp"
#include "viewmodels/StudyPlanViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::models;
using namespace devdialogue::services;
using namespace devdialogue::viewmodels;

namespace {

inline void PrintTo(const QString& text, std::ostream* out) {
    *out << '"' << text.toStdString() << '"';
}

bool waitUntil(const std::function<bool()>& condition, int timeoutMs = 4000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
    return true;
}

// Every test gets its own store file in a fresh temporary folder.
class LearningStateTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(m_dir.isValid()); }

    QString storePath() const { return m_dir.filePath(QStringLiteral("state.json")); }
    std::shared_ptr<LocalStore> openStore() const { return std::make_shared<LocalStore>(storePath()); }

    void writeFile(const QByteArray& content) const {
        QFile file(storePath());
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(content);
    }

    QTemporaryDir m_dir;
};

// Counts how often `signal` of `sender` fires.
template <typename Sender, typename Signal>
std::shared_ptr<int> countSignal(Sender* sender, Signal signal) {
    auto count = std::make_shared<int>(0);
    QObject::connect(sender, signal, [count](auto&&...) { ++*count; });
    return count;
}

StudyPlanItem planItem(const QString& id) {
    StudyPlanItem item;
    item.id = id;
    item.topicId = id;
    item.direction = QStringLiteral("frontend");
    item.titleEn = QStringLiteral("Title ") + id;
    item.titleUk = QStringLiteral("Назва ") + id;
    return item;
}

} // namespace

// ---------------------------------------------------------------------------
// LocalStore
// ---------------------------------------------------------------------------

TEST_F(LearningStateTest, StoreStartsEmptyWithoutFile) {
    auto store = openStore();
    EXPECT_TRUE(store->knownCardIds().isEmpty());
    EXPECT_EQ(store->reviewedCardsCount(), 0);
    EXPECT_TRUE(store->studyPlanItems().isEmpty());
    EXPECT_TRUE(store->dailyState().lastAnsweredDate.isEmpty());
    EXPECT_TRUE(store->unlockedAchievements().isEmpty());
    EXPECT_FALSE(QFile::exists(storePath()));
}

TEST_F(LearningStateTest, StoreKeepsEverythingAfterReopen) {
    {
        auto store = openStore();
        store->setCardKnown(QStringLiteral("fe-01"), true);
        store->setCardKnown(QStringLiteral("be-02"), true);
        store->incrementReviewedCardsCount(4);
        store->incrementPreparationAnalyzedCount();
        store->markTabVisited(QStringLiteral("home"));
        store->markTabVisited(QStringLiteral("training"));

        StudyPlanItem item = planItem(QStringLiteral("fe-react-core"));
        item.categoryEn = QStringLiteral("Framework");
        item.categoryUk = QStringLiteral("Фреймворк");
        item.priority = QStringLiteral("high");
        item.completed = true;
        item.completedAtIso = QStringLiteral("2026-12-01T10:00:00Z");
        item.materials.append({QStringLiteral("React docs"), QStringLiteral("https://react.dev/learn")});
        store->setStudyPlanItems({item});

        DailyQuestionState daily;
        daily.lastAnsweredDate = QStringLiteral("2026-12-03");
        daily.lastAnsweredKnown = true;
        daily.streakCount = 2;
        daily.bestStreak = 5;
        daily.historyDates = {QStringLiteral("2026-12-02"), QStringLiteral("2026-12-03")};
        store->setDailyState(daily);

        store->markAchievementUnlocked(QStringLiteral("first_card"), QStringLiteral("2026-12-03"));
    }

    auto reopened = openStore();
    EXPECT_EQ(reopened->knownCardIds(), (QSet<QString>{QStringLiteral("fe-01"), QStringLiteral("be-02")}));
    EXPECT_EQ(reopened->reviewedCardsCount(), 4);
    EXPECT_EQ(reopened->preparationAnalyzedCount(), 1);
    EXPECT_EQ(reopened->visitedTabs(), (QSet<QString>{QStringLiteral("home"), QStringLiteral("training")}));

    ASSERT_EQ(reopened->studyPlanItems().size(), 1);
    const StudyPlanItem& item = reopened->studyPlanItems().first();
    EXPECT_EQ(item.id, QStringLiteral("fe-react-core"));
    EXPECT_EQ(item.titleEn, QStringLiteral("Title fe-react-core"));
    EXPECT_EQ(item.titleUk, QStringLiteral("Назва fe-react-core"));
    EXPECT_EQ(item.categoryUk, QStringLiteral("Фреймворк"));
    EXPECT_EQ(item.priority, QStringLiteral("high"));
    EXPECT_TRUE(item.completed);
    EXPECT_EQ(item.completedAtIso, QStringLiteral("2026-12-01T10:00:00Z"));
    ASSERT_EQ(item.materials.size(), 1);
    EXPECT_EQ(item.materials.first().url, QStringLiteral("https://react.dev/learn"));

    const DailyQuestionState& daily = reopened->dailyState();
    EXPECT_EQ(daily.lastAnsweredDate, QStringLiteral("2026-12-03"));
    EXPECT_TRUE(daily.lastAnsweredKnown);
    EXPECT_EQ(daily.streakCount, 2);
    EXPECT_EQ(daily.bestStreak, 5);
    EXPECT_EQ(daily.historyDates.size(), 2);

    EXPECT_EQ(reopened->achievementUnlockedDate(QStringLiteral("first_card")), QStringLiteral("2026-12-03"));
}

TEST_F(LearningStateTest, StoreIgnoresRepeatedChanges) {
    auto store = openStore();
    const auto changed = countSignal(store.get(), &LocalStore::storeChanged);

    EXPECT_TRUE(store->markTabVisited(QStringLiteral("home")));
    EXPECT_FALSE(store->markTabVisited(QStringLiteral("home")));
    EXPECT_FALSE(store->markTabVisited(QString()));
    store->setCardKnown(QStringLiteral("fe-01"), true);
    store->setCardKnown(QStringLiteral("fe-01"), true);
    store->markAchievementUnlocked(QStringLiteral("first_card"), QStringLiteral("2026-12-01"));
    store->markAchievementUnlocked(QStringLiteral("first_card"), QStringLiteral("2026-12-02"));

    EXPECT_EQ(*changed, 3);
    EXPECT_EQ(store->achievementUnlockedDate(QStringLiteral("first_card")), QStringLiteral("2026-12-01"));
}

TEST_F(LearningStateTest, StoreForgetsUnknownCardOnlyWhenAsked) {
    auto store = openStore();
    store->setCardKnown(QStringLiteral("fe-01"), true);
    store->setCardKnown(QStringLiteral("fe-02"), true);
    store->setCardKnown(QStringLiteral("fe-01"), false);
    store->resetKnownCards({QStringLiteral("fe-02"), QStringLiteral("missing")});
    EXPECT_TRUE(openStore()->knownCardIds().isEmpty());
}

TEST_F(LearningStateTest, CorruptedFileStartsFromDefaultsAndIsRepairedOnSave) {
    writeFile("{\"schemaVersion\": 1, \"knownCardIds\": [\"fe-01\"");

    auto store = openStore();
    EXPECT_TRUE(store->knownCardIds().isEmpty());

    store->setCardKnown(QStringLiteral("fe-02"), true);
    EXPECT_EQ(openStore()->knownCardIds(), QSet<QString>{QStringLiteral("fe-02")});
}

TEST_F(LearningStateTest, FileWithUnknownSchemaVersionIsNotRead) {
    writeFile("{\"schemaVersion\": 99, \"knownCardIds\": [\"fe-01\"], \"reviewedCardsCount\": 7}");
    auto store = openStore();
    EXPECT_TRUE(store->knownCardIds().isEmpty());
    EXPECT_EQ(store->reviewedCardsCount(), 0);

    writeFile("[1, 2, 3]");
    EXPECT_TRUE(openStore()->knownCardIds().isEmpty());
}

TEST_F(LearningStateTest, WrongFieldTypesAreSkipped) {
    writeFile(R"({
        "schemaVersion": 1,
        "knownCardIds": "fe-01",
        "reviewedCardsCount": -5,
        "preparationAnalyzedCount": "three",
        "visitedTabs": ["home", 4, ""],
        "studyPlanItems": [{"title": "no id"}, {"id": "fe-js-ts", "completed": "yes",
                            "materials": [{"title": "no url"}, {"url": "https://example.com"}]}],
        "achievements": {"first_card": 1, "ten_cards": "2026-12-01"}
    })");

    auto store = openStore();
    EXPECT_TRUE(store->knownCardIds().isEmpty());
    EXPECT_EQ(store->reviewedCardsCount(), 0);
    EXPECT_EQ(store->preparationAnalyzedCount(), 0);
    EXPECT_EQ(store->visitedTabs(), QSet<QString>{QStringLiteral("home")});
    ASSERT_EQ(store->studyPlanItems().size(), 1);
    EXPECT_EQ(store->studyPlanItems().first().id, QStringLiteral("fe-js-ts"));
    EXPECT_FALSE(store->studyPlanItems().first().completed);
    EXPECT_EQ(store->studyPlanItems().first().direction, QStringLiteral("frontend"));
    EXPECT_EQ(store->studyPlanItems().first().materials.size(), 1);
    EXPECT_FALSE(store->isAchievementUnlocked(QStringLiteral("first_card")));
    EXPECT_TRUE(store->isAchievementUnlocked(QStringLiteral("ten_cards")));
}

// ---------------------------------------------------------------------------
// Daily question streak
// ---------------------------------------------------------------------------

class DailyStreakTest : public LearningStateTest {
protected:
    void SetUp() override {
        LearningStateTest::SetUp();
        m_store = openStore();
        m_vm = std::make_unique<DailyQuestionViewModel>(
            std::make_shared<LocalQuestionTrainingService>(), m_store, nullptr);
        m_vm->setDateProvider([this]() { return m_today; });
    }

    // Moves the clock to `date` and lets the screen notice it.
    void setToday(const QDate& date) {
        m_today = date;
        m_vm->refreshForToday();
    }
    void answerOn(const QDate& date, bool known = true) {
        setToday(date);
        m_vm->markTodayResult(known);
    }

    const QDate m_day{2026, 12, 1};
    QDate m_today{m_day};
    std::shared_ptr<LocalStore> m_store;
    std::unique_ptr<DailyQuestionViewModel> m_vm;
};

TEST_F(DailyStreakTest, NoAnswersMeansNoStreak) {
    EXPECT_EQ(m_vm->streakCount(), 0);
    EXPECT_EQ(m_vm->bestStreak(), 0);
    EXPECT_FALSE(m_vm->hasAnsweredToday());
    EXPECT_FALSE(m_vm->card().isEmpty());
}

TEST_F(DailyStreakTest, AnsweringTodayStartsStreakOnce) {
    answerOn(m_day, false);
    EXPECT_TRUE(m_vm->hasAnsweredToday());
    EXPECT_FALSE(m_vm->answeredKnownToday());
    EXPECT_TRUE(m_vm->answerRevealed());
    EXPECT_EQ(m_vm->streakCount(), 1);
    EXPECT_EQ(m_vm->bestStreak(), 1);

    // A second answer on the same day changes nothing.
    m_vm->markTodayResult(true);
    EXPECT_FALSE(m_vm->answeredKnownToday());
    EXPECT_EQ(m_vm->streakCount(), 1);
    EXPECT_EQ(m_vm->totalAnsweredDays(), 1);
}

TEST_F(DailyStreakTest, AnsweredYesterdayKeepsStreakUntilTodaysAnswer) {
    answerOn(m_day);
    setToday(m_day.addDays(1));
    EXPECT_FALSE(m_vm->hasAnsweredToday());
    EXPECT_FALSE(m_vm->answerRevealed());
    EXPECT_EQ(m_vm->streakCount(), 1);

    m_vm->markTodayResult(true);
    EXPECT_EQ(m_vm->streakCount(), 2);
    EXPECT_EQ(m_vm->bestStreak(), 2);
}

TEST_F(DailyStreakTest, SkippedDayResetsStreakButKeepsBest) {
    answerOn(m_day);
    answerOn(m_day.addDays(1));
    answerOn(m_day.addDays(2));
    EXPECT_EQ(m_vm->streakCount(), 3);

    setToday(m_day.addDays(4));
    EXPECT_EQ(m_vm->streakCount(), 0);

    m_vm->markTodayResult(true);
    EXPECT_EQ(m_vm->streakCount(), 1);
    EXPECT_EQ(m_vm->bestStreak(), 3);
    EXPECT_EQ(m_vm->totalAnsweredDays(), 4);
}

TEST_F(DailyStreakTest, ClockMovedBackCountsAnsweredDaysWithoutLosingData) {
    answerOn(m_day);
    answerOn(m_day.addDays(1));
    answerOn(m_day.addDays(2));

    // Back to a day that was answered: the streak ends on that day.
    setToday(m_day.addDays(1));
    EXPECT_TRUE(m_vm->hasAnsweredToday());
    EXPECT_EQ(m_vm->streakCount(), 2);
    m_vm->markTodayResult(false);
    EXPECT_EQ(m_vm->totalAnsweredDays(), 3);

    // Back before the first answer: no streak.
    setToday(m_day.addDays(-3));
    EXPECT_EQ(m_vm->streakCount(), 0);

    // Answering in the past does not rewrite the latest answer.
    m_vm->markTodayResult(true);
    EXPECT_EQ(m_store->dailyState().lastAnsweredDate, m_day.addDays(2).toString(Qt::ISODate));
    EXPECT_EQ(m_store->dailyState().streakCount, 3);
    EXPECT_EQ(m_vm->totalAnsweredDays(), 4);

    // Clock fixed again: the stored streak is intact.
    setToday(m_day.addDays(2));
    EXPECT_EQ(m_vm->streakCount(), 3);
    EXPECT_EQ(m_vm->bestStreak(), 3);
}

TEST_F(DailyStreakTest, StreakSurvivesRestart) {
    answerOn(m_day);
    answerOn(m_day.addDays(1));

    DailyQuestionViewModel restarted(std::make_shared<LocalQuestionTrainingService>(), openStore(), nullptr);
    restarted.setDateProvider([this]() { return m_day.addDays(1); });
    EXPECT_TRUE(restarted.hasAnsweredToday());
    EXPECT_EQ(restarted.streakCount(), 2);
}

TEST_F(DailyStreakTest, SameCardForTheWholeDay) {
    const QString first = m_vm->card().value(QStringLiteral("id")).toString();
    setToday(m_day);
    EXPECT_EQ(m_vm->card().value(QStringLiteral("id")).toString(), first);
}

// ---------------------------------------------------------------------------
// Achievement rules
// ---------------------------------------------------------------------------

class AchievementRulesTest : public LearningStateTest {
protected:
    void SetUp() override {
        LearningStateTest::SetUp();
        m_store = openStore();
        m_training = std::make_shared<LocalQuestionTrainingService>();
        m_service = std::make_unique<AchievementService>(m_store, m_training);
    }

    bool unlocked(const QString& id) const { return m_store->isAchievementUnlocked(id); }
    // Re-evaluates the rules after the store was changed directly.
    void evaluate() { m_service->recordEvent(QStringLiteral("study_plan_changed")); }

    std::shared_ptr<LocalStore> m_store;
    std::shared_ptr<LocalQuestionTrainingService> m_training;
    std::unique_ptr<AchievementService> m_service;
};

TEST_F(AchievementRulesTest, NothingIsUnlockedAtStart) {
    EXPECT_EQ(m_service->unlockedCount(), 0);
    EXPECT_EQ(m_service->totalCount(), m_service->entries().size());
    for (const auto& entry : m_service->entries()) {
        EXPECT_FALSE(entry.unlocked) << entry.def.id.toStdString();
        EXPECT_EQ(entry.currentCount, 0) << entry.def.id.toStdString();
    }
}

TEST_F(AchievementRulesTest, ExplorerNeedsSevenDifferentSections) {
    // The description names the same number the rule checks.
    for (const auto& entry : m_service->entries()) {
        if (entry.def.id == QStringLiteral("explorer")) {
            EXPECT_EQ(entry.def.targetCount, 7);
            EXPECT_TRUE(entry.def.descriptionEn.contains(QStringLiteral("7 different sections")));
            EXPECT_TRUE(entry.def.descriptionUk.contains(QStringLiteral("7 різних розділів")));
        }
    }

    const QStringList tabs = {"home", "setup", "preparation", "training", "study_plan", "daily"};
    for (const QString& tab : tabs) {
        m_service->recordEvent(QStringLiteral("tab_visited"), {{QStringLiteral("tab"), tab}});
    }
    m_service->recordEvent(QStringLiteral("tab_visited"), {{QStringLiteral("tab"), QStringLiteral("home")}});
    EXPECT_FALSE(unlocked(QStringLiteral("explorer")));

    m_service->recordEvent(QStringLiteral("tab_visited"), {{QStringLiteral("tab"), QStringLiteral("achievements")}});
    EXPECT_TRUE(unlocked(QStringLiteral("explorer")));
}

TEST_F(AchievementRulesTest, ReviewedCardsUnlockFirstAndTen) {
    m_service->recordEvent(QStringLiteral("flashcard_reviewed"));
    EXPECT_TRUE(unlocked(QStringLiteral("first_card")));
    EXPECT_FALSE(unlocked(QStringLiteral("ten_cards")));

    m_service->recordEvent(QStringLiteral("flashcard_reviewed"), {{QStringLiteral("count"), 8}});
    EXPECT_FALSE(unlocked(QStringLiteral("ten_cards")));
    m_service->recordEvent(QStringLiteral("flashcard_reviewed"));
    EXPECT_TRUE(unlocked(QStringLiteral("ten_cards")));
}

TEST_F(AchievementRulesTest, KnownCardsUnlockDeckMasterAndPolymath) {
    const auto cards = m_training->allCards();
    int marked = 0;
    for (const auto& card : cards) {
        if (card.direction == QStringLiteral("frontend") && marked < 19) {
            m_store->setCardKnown(card.id, true);
            ++marked;
        }
    }
    evaluate();
    EXPECT_FALSE(unlocked(QStringLiteral("deck_master")));
    EXPECT_FALSE(unlocked(QStringLiteral("polymath")));

    for (const auto& card : cards) {
        if (card.direction == QStringLiteral("backend")) {
            m_store->setCardKnown(card.id, true);
            break;
        }
    }
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("deck_master")));
    EXPECT_FALSE(unlocked(QStringLiteral("polymath")));

    for (const auto& card : cards) {
        if (card.direction == QStringLiteral("qa")) {
            m_store->setCardKnown(card.id, true);
            break;
        }
    }
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("polymath")));
}

TEST_F(AchievementRulesTest, PreparationAnalysisUnlocksSelfAssessment) {
    m_service->recordEvent(QStringLiteral("preparation_analyzed"));
    EXPECT_TRUE(unlocked(QStringLiteral("prep_analyzer")));
}

TEST_F(AchievementRulesTest, StudyPlanRules) {
    StudyPlanService plan(m_store);
    plan.addTopic(planItem(QStringLiteral("a")));
    plan.addTopic(planItem(QStringLiteral("b")));
    evaluate();
    EXPECT_FALSE(unlocked(QStringLiteral("plan_builder")));

    plan.addTopic(planItem(QStringLiteral("c")));
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("plan_builder")));

    plan.toggleCompleted(QStringLiteral("a"));
    plan.toggleCompleted(QStringLiteral("b"));
    evaluate();
    EXPECT_FALSE(unlocked(QStringLiteral("plan_finisher")));
    plan.toggleCompleted(QStringLiteral("c"));
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("plan_finisher")));
}

TEST_F(AchievementRulesTest, DailyRules) {
    DailyQuestionState daily;
    daily.historyDates = {QStringLiteral("2026-12-01")};
    daily.lastAnsweredDate = QStringLiteral("2026-12-01");
    daily.streakCount = 2;
    daily.bestStreak = 2;
    m_store->setDailyState(daily);
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("daily_habit")));
    EXPECT_FALSE(unlocked(QStringLiteral("streak_3")));

    // A best streak of 3 counts even after the current one broke.
    daily.streakCount = 1;
    daily.bestStreak = 3;
    m_store->setDailyState(daily);
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("streak_3")));
}

TEST_F(AchievementRulesTest, UnlockIsAnnouncedOnceAndKept) {
    QStringList unlockedIds;
    QObject::connect(m_service.get(), &AchievementService::achievementUnlocked,
                     [&unlockedIds](const QString& id) { unlockedIds.append(id); });
    StudyPlanService plan(m_store);
    for (const QString& id : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
        plan.addTopic(planItem(id));
    }
    evaluate();
    evaluate();
    EXPECT_EQ(unlockedIds, QStringList{QStringLiteral("plan_builder")});

    // Emptying the plan does not take the achievement back.
    for (const QString& id : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
        plan.removeItem(id);
    }
    evaluate();
    EXPECT_TRUE(unlocked(QStringLiteral("plan_builder")));
    EXPECT_EQ(m_service->unlockedCount(), 1);

    // A restart reads the unlock from the store.
    AchievementService restarted(openStore(), m_training);
    EXPECT_EQ(restarted.unlockedCount(), 1);
}

TEST_F(AchievementRulesTest, ProgressIsCappedAtTarget) {
    m_service->recordEvent(QStringLiteral("flashcard_reviewed"), {{QStringLiteral("count"), 3}});
    for (const auto& entry : m_service->entries()) {
        if (entry.def.id == QStringLiteral("ten_cards")) {
            EXPECT_EQ(entry.currentCount, 3);
        }
        if (entry.def.id == QStringLiteral("first_card")) {
            EXPECT_TRUE(entry.unlocked);
            EXPECT_EQ(entry.currentCount, 1);
        }
    }
}

// ---------------------------------------------------------------------------
// Study plan
// ---------------------------------------------------------------------------

TEST_F(LearningStateTest, PlanAddsTopicOnceAndKeepsItAfterRestart) {
    auto store = openStore();
    StudyPlanService plan(store);
    const auto changed = countSignal(&plan, &StudyPlanService::planChanged);

    EXPECT_TRUE(plan.addTopic(planItem(QStringLiteral("fe-js-ts"))));
    EXPECT_FALSE(plan.addTopic(planItem(QStringLiteral("fe-js-ts"))));
    EXPECT_TRUE(plan.containsTopic(QStringLiteral("fe-js-ts")));
    EXPECT_EQ(*changed, 1);
    EXPECT_FALSE(plan.items().first().addedAtIso.isEmpty());

    StudyPlanItem noId;
    EXPECT_FALSE(plan.addTopic(noId));

    StudyPlanService restarted(openStore());
    ASSERT_EQ(restarted.totalCount(), 1);
    EXPECT_EQ(restarted.items().first().titleUk, QStringLiteral("Назва fe-js-ts"));
}

TEST_F(LearningStateTest, PlanAddsNewestFirst) {
    StudyPlanService plan(openStore());
    plan.addTopic(planItem(QStringLiteral("first")));
    plan.addTopic(planItem(QStringLiteral("second")));
    ASSERT_EQ(plan.totalCount(), 2);
    EXPECT_EQ(plan.items().at(0).id, QStringLiteral("second"));
    EXPECT_EQ(plan.items().at(1).id, QStringLiteral("first"));
}

TEST_F(LearningStateTest, PlanManualTopicChecksTitleUrlAndDuplicates) {
    StudyPlanService plan(openStore());
    EXPECT_FALSE(plan.addManualTopic(QStringLiteral("   "), QString(), QStringLiteral("backend")));
    EXPECT_FALSE(plan.addManualTopic(QStringLiteral("Kafka"), QStringLiteral("ftp://example.com"), QStringLiteral("backend")));
    EXPECT_FALSE(plan.addManualTopic(QStringLiteral("Kafka"), QStringLiteral("http://"), QStringLiteral("backend")));

    EXPECT_TRUE(plan.addManualTopic(QStringLiteral("Kafka"), QStringLiteral("kafka.apache.org"), QStringLiteral("Backend")));
    EXPECT_FALSE(plan.addManualTopic(QStringLiteral("kafka"), QString(), QStringLiteral("backend")));
    EXPECT_TRUE(plan.addManualTopic(QStringLiteral("Kafka"), QString(), QStringLiteral("devops")));

    const StudyPlanItem item = plan.items().last();
    EXPECT_TRUE(item.isManual);
    EXPECT_EQ(item.direction, QStringLiteral("backend"));
    ASSERT_EQ(item.materials.size(), 1);
    EXPECT_EQ(item.materials.first().url, QStringLiteral("https://kafka.apache.org"));
    EXPECT_TRUE(plan.items().first().materials.isEmpty());
}

TEST_F(LearningStateTest, PlanRemovesOnlyTheGivenItem) {
    auto store = openStore();
    StudyPlanService plan(store);
    plan.addTopic(planItem(QStringLiteral("a")));
    plan.addTopic(planItem(QStringLiteral("b")));
    plan.toggleCompleted(QStringLiteral("a"));
    EXPECT_EQ(plan.completedCount(), 1);
    EXPECT_EQ(plan.progressPercent(), 50);

    const auto changed = countSignal(&plan, &StudyPlanService::planChanged);
    plan.removeItem(QStringLiteral("missing"));
    plan.removeItem(QString());
    EXPECT_EQ(*changed, 0);

    plan.removeItem(QStringLiteral("a"));
    EXPECT_EQ(*changed, 1);
    EXPECT_FALSE(plan.containsTopic(QStringLiteral("a")));
    EXPECT_TRUE(plan.containsTopic(QStringLiteral("b")));
    EXPECT_EQ(plan.completedCount(), 0);
    EXPECT_EQ(StudyPlanService(openStore()).totalCount(), 1);
}

TEST_F(LearningStateTest, PlanToggleSetsAndClearsCompletionDate) {
    StudyPlanService plan(openStore());
    plan.addTopic(planItem(QStringLiteral("a")));
    plan.toggleCompleted(QStringLiteral("a"));
    EXPECT_TRUE(plan.items().first().completed);
    EXPECT_FALSE(plan.items().first().completedAtIso.isEmpty());
    plan.toggleCompleted(QStringLiteral("a"));
    EXPECT_FALSE(plan.items().first().completed);
    EXPECT_TRUE(plan.items().first().completedAtIso.isEmpty());
}

TEST_F(LearningStateTest, PreparationTopicInPlanFollowsLanguageSwitch) {
    PreparationViewModel preparation(std::make_shared<DemoPreparationService>());
    preparation.setDirection(QStringLiteral("frontend"));
    preparation.setLevel(QStringLiteral("junior"));
    preparation.setLanguage(QStringLiteral("uk"));
    preparation.setUserDescription(QStringLiteral("Знаю HTML та CSS, трохи JavaScript, хочу вивчити React і Next.js."));
    preparation.analyze();
    ASSERT_TRUE(waitUntil([&]() { return preparation.hasResult(); }));

    QVariantMap topic;
    for (const QVariant& entry : preparation.recommendedTopics()) {
        if (entry.toMap().value(QStringLiteral("id")) == QStringLiteral("fe-react-core")) {
            topic = entry.toMap();
        }
    }
    ASSERT_FALSE(topic.isEmpty());

    auto store = openStore();
    StudyPlanViewModel plan(std::make_shared<StudyPlanService>(store), nullptr);
    plan.setUiLanguage(QStringLiteral("uk"));
    ASSERT_TRUE(plan.addFromPreparationTopic(topic, QStringLiteral("frontend")));
    auto first = [&plan]() { return plan.items().first().toMap(); };
    EXPECT_EQ(first().value(QStringLiteral("title")).toString(),
              QStringLiteral("React: хуки, стан та життєвий цикл компонентів"));
    EXPECT_EQ(first().value(QStringLiteral("category")).toString(), QStringLiteral("Фреймворк"));

    plan.setUiLanguage(QStringLiteral("en"));
    EXPECT_EQ(first().value(QStringLiteral("title")).toString(),
              QStringLiteral("React Framework, Hooks & Component Lifecycle"));
    EXPECT_EQ(first().value(QStringLiteral("category")).toString(), QStringLiteral("Framework"));

    // Both languages are kept on disk too.
    const StudyPlanItem saved = openStore()->studyPlanItems().first();
    EXPECT_EQ(saved.titleEn, QStringLiteral("React Framework, Hooks & Component Lifecycle"));
    EXPECT_EQ(saved.titleUk, QStringLiteral("React: хуки, стан та життєвий цикл компонентів"));
}

TEST_F(LearningStateTest, TopicWithOneLanguageIsStoredAsIs) {
    StudyPlanViewModel plan(std::make_shared<StudyPlanService>(openStore()), nullptr);
    const QVariantMap topic{{QStringLiteral("id"), QStringLiteral("custom")},
                            {QStringLiteral("title"), QStringLiteral("Kafka")},
                            {QStringLiteral("category"), QStringLiteral("Messaging")}};
    ASSERT_TRUE(plan.addFromPreparationTopic(topic, QStringLiteral("backend")));
    plan.setUiLanguage(QStringLiteral("uk"));
    EXPECT_EQ(plan.items().first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Kafka"));
    EXPECT_EQ(plan.items().first().toMap().value(QStringLiteral("category")).toString(), QStringLiteral("Messaging"));
}
