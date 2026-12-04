#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "services/AchievementService.hpp"
#include "services/DemoPreparationService.hpp"
#include "services/LocalQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"
#include "services/StudyPlanService.hpp"
#include "viewmodels/AchievementsViewModel.hpp"
#include "viewmodels/NavigationViewModel.hpp"
#include "viewmodels/PreparationViewModel.hpp"
#include "viewmodels/StudyPlanViewModel.hpp"
#include "viewmodels/TrainingViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::services;
using namespace devdialogue::viewmodels;

namespace {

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

} // namespace

TEST(TestTrainingAndStudyPlan, FlashcardBankCompletenessAndHttpsUrls) {
    LocalQuestionTrainingService service;
    const QStringList dirs = service.supportedDirections();
    ASSERT_EQ(dirs.size(), 5);
    EXPECT_EQ(service.allCards().size(), 100);

    for (const QString& dir : dirs) {
        const auto cards = service.cardsFor(dir);
        EXPECT_EQ(cards.size(), 20) << "Track " << dir.toStdString() << " should have 20 flashcards";
        EXPECT_FALSE(service.topicsForDirection(dir).isEmpty());

        for (const auto& card : cards) {
            EXPECT_FALSE(card.id.isEmpty());
            EXPECT_FALSE(card.questionEn.isEmpty());
            EXPECT_FALSE(card.questionUk.isEmpty());
            EXPECT_FALSE(card.answerEn.isEmpty());
            EXPECT_FALSE(card.answerUk.isEmpty());
            EXPECT_FALSE(card.topicTitleEn.isEmpty());
            EXPECT_FALSE(card.topicTitleUk.isEmpty());
            EXPECT_FALSE(card.resourceTitleEn.isEmpty());
            EXPECT_FALSE(card.resourceTitleUk.isEmpty());
            EXPECT_TRUE(card.resourceUrl.startsWith(QStringLiteral("https://")))
                << "Expected https URL, got: " << card.resourceUrl.toStdString();
        }
    }
}

TEST(TestTrainingAndStudyPlan, SessionCollectsReviewMaterialsOnlyForMissedCards) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    auto store = std::make_shared<LocalStore>(tempDir.path(), QStringLiteral("user:training"));
    auto trainingService = std::make_shared<LocalQuestionTrainingService>();
    auto achService = std::make_shared<AchievementService>(store, trainingService);

    TrainingViewModel vm(trainingService, store, achService);
    vm.setDirection(QStringLiteral("frontend"));
    vm.setTopicId(QStringLiteral("fe-react-core"));
    vm.startSession();

    ASSERT_TRUE(vm.sessionActive());
    ASSERT_GT(vm.totalCount(), 1);

    QString missedCardUrl;
    QSet<QString> missedUrls;

    for (int i = 0; i < vm.totalCount(); ++i) {
        const QVariantMap current = vm.currentCard();
        const QString url = current.value(QStringLiteral("resourceUrl")).toString();
        vm.revealAnswer();
        EXPECT_TRUE(vm.answerRevealed());
        if (i == 0) {
            missedCardUrl = url;
            missedUrls.insert(url);
            vm.markForReview();
        } else {
            vm.markKnown();
        }
    }

    EXPECT_TRUE(vm.sessionCompleted());
    EXPECT_EQ(vm.reviewInSessionCount(), 1);
    EXPECT_EQ(vm.knownInSessionCount(), vm.totalCount() - 1);

    const QVariantList reviewMats = vm.reviewMaterials();
    ASSERT_FALSE(reviewMats.isEmpty());
    QSet<QString> resultUrls;
    for (const QVariant& entry : reviewMats) {
        const QString u = entry.toMap().value(QStringLiteral("url")).toString();
        EXPECT_FALSE(resultUrls.contains(u)) << "Duplicate review URL";
        resultUrls.insert(u);
    }
    EXPECT_TRUE(resultUrls.contains(missedCardUrl));
    EXPECT_EQ(resultUrls, missedUrls);

    // Switching profile resets active session and clears previous deck stats
    store->setProfileKey(QStringLiteral("user:other"));
    EXPECT_FALSE(vm.sessionActive());
    EXPECT_EQ(vm.deckKnownCount(), 0);
}

TEST(TestTrainingAndStudyPlan, PreparationTopicAddedInEnglishTranslatesWhenSwitchedToUkrainian) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    auto store = std::make_shared<LocalStore>(tempDir.path(), QStringLiteral("user:bilingual"));
    auto trainingService = std::make_shared<LocalQuestionTrainingService>();
    auto achService = std::make_shared<AchievementService>(store, trainingService);
    auto planService = std::make_shared<StudyPlanService>(store);
    auto prepService = std::make_shared<DemoPreparationService>();
    NavigationViewModel nav;

    PreparationViewModel prepVm(prepService, &nav);
    StudyPlanViewModel planVm(planService, achService);

    // Run Preparation analysis while UI is in English
    prepVm.setDirection(QStringLiteral("Frontend"));
    prepVm.setLevel(QStringLiteral("junior"));
    prepVm.setUiLanguage(QStringLiteral("en"));
    prepVm.setUserDescription(QStringLiteral(
        "I have worked a bit with HTML and CSS in college projects, nothing else yet."));
    ASSERT_TRUE(prepVm.isValidInput());

    prepVm.analyze();
    ASSERT_TRUE(waitUntil([&]() { return !prepVm.isAnalyzing() && prepVm.hasResult(); }));
    ASSERT_FALSE(prepVm.recommendedTopics().isEmpty());

    const QVariantMap firstRec = prepVm.recommendedTopics().first().toMap();
    const QString enTitle = firstRec.value(QStringLiteral("titleEn")).toString();
    const QString ukTitle = firstRec.value(QStringLiteral("titleUk")).toString();
    ASSERT_FALSE(enTitle.isEmpty());
    ASSERT_FALSE(ukTitle.isEmpty());
    EXPECT_NE(enTitle, ukTitle);

    planVm.setUiLanguage(QStringLiteral("en"));
    ASSERT_TRUE(planVm.addFromPreparationTopic(firstRec, QStringLiteral("frontend")));
    ASSERT_EQ(planVm.totalCount(), 1);
    EXPECT_EQ(planVm.items().first().toMap().value(QStringLiteral("title")).toString(), enTitle);

    // Switching UI language to Ukrainian must display the Ukrainian topic title & category
    planVm.setUiLanguage(QStringLiteral("uk"));
    EXPECT_EQ(planVm.items().first().toMap().value(QStringLiteral("title")).toString(), ukTitle);
    EXPECT_EQ(planVm.items().first().toMap().value(QStringLiteral("category")).toString(),
              firstRec.value(QStringLiteral("categoryUk")).toString());

    // Reloading from disk preserves both languages
    auto reloadedStore = std::make_shared<LocalStore>(tempDir.path(), QStringLiteral("user:bilingual"));
    auto reloadedPlanService = std::make_shared<StudyPlanService>(reloadedStore);
    auto reloadedAch = std::make_shared<AchievementService>(reloadedStore, trainingService);
    StudyPlanViewModel reloadedVm(reloadedPlanService, reloadedAch);
    reloadedVm.setUiLanguage(QStringLiteral("uk"));
    ASSERT_EQ(reloadedVm.totalCount(), 1);
    EXPECT_EQ(reloadedVm.items().first().toMap().value(QStringLiteral("title")).toString(), ukTitle);
    reloadedVm.setUiLanguage(QStringLiteral("en"));
    EXPECT_EQ(reloadedVm.items().first().toMap().value(QStringLiteral("title")).toString(), enTitle);
}

TEST(TestTrainingAndStudyPlan, ManualStudyPlanValidationAndAccountIsolation) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    auto store = std::make_shared<LocalStore>(tempDir.path(), QStringLiteral("demo:candidate"));
    auto trainingService = std::make_shared<LocalQuestionTrainingService>();
    auto achService = std::make_shared<AchievementService>(store, trainingService);
    auto planService = std::make_shared<StudyPlanService>(store);
    StudyPlanViewModel vm(planService, achService);

    // Invalid URL rejected
    EXPECT_FALSE(vm.addManualTopic(QStringLiteral("HTTP Caching"), QStringLiteral("not a valid url :::"), QStringLiteral("backend")));
    EXPECT_FALSE(vm.errorMessage().isEmpty());

    // Bare domain normalized to https://
    EXPECT_TRUE(vm.addManualTopic(QStringLiteral("HTTP Caching"), QStringLiteral("developer.mozilla.org/en-US/docs/Web/HTTP/Caching"), QStringLiteral("backend")));
    EXPECT_TRUE(vm.errorMessage().isEmpty());
    ASSERT_EQ(vm.totalCount(), 1);
    const QVariantList mats = vm.items().first().toMap().value(QStringLiteral("materials")).toList();
    ASSERT_EQ(mats.size(), 1);
    EXPECT_EQ(mats.first().toMap().value(QStringLiteral("url")).toString(),
              QStringLiteral("https://developer.mozilla.org/en-US/docs/Web/HTTP/Caching"));

    // Duplicate manual topic in same track rejected
    EXPECT_FALSE(vm.addManualTopic(QStringLiteral("http caching"), QString(), QStringLiteral("backend")));

    // Toggle completion & progress
    const QString id = vm.items().first().toMap().value(QStringLiteral("id")).toString();
    vm.toggleCompleted(id);
    EXPECT_EQ(vm.completedCount(), 1);
    EXPECT_EQ(vm.progressPercent(), 100);

    // Switching account clears visible study plan for the new profile
    store->setProfileKey(QStringLiteral("demo:admin"));
    EXPECT_EQ(vm.totalCount(), 0);
    EXPECT_EQ(vm.completedCount(), 0);

    // Switching back restores candidate's study plan
    store->setProfileKey(QStringLiteral("demo:candidate"));
    EXPECT_EQ(vm.totalCount(), 1);
    EXPECT_EQ(vm.completedCount(), 1);
}

TEST(TestTrainingAndStudyPlan, WorkspaceExplorerRequiresAllSevenMainTabs) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    auto store = std::make_shared<LocalStore>(tempDir.path(), QStringLiteral("user:explorer"));
    auto trainingService = std::make_shared<LocalQuestionTrainingService>();
    auto achService = std::make_shared<AchievementService>(store, trainingService);
    AchievementsViewModel vm(achService);

    auto findExplorer = [&]() -> QVariantMap {
        for (const QVariant& entry : vm.achievements()) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("id")).toString() == QStringLiteral("explorer")) {
                return map;
            }
        }
        return {};
    };

    // Secondary tabs (session, admin, account) plus 5 main tabs must NOT unlock explorer
    vm.recordTabVisited(QStringLiteral("session"));
    vm.recordTabVisited(QStringLiteral("admin"));
    vm.recordTabVisited(QStringLiteral("account"));
    vm.recordTabVisited(QStringLiteral("home"));
    vm.recordTabVisited(QStringLiteral("setup"));
    vm.recordTabVisited(QStringLiteral("preparation"));
    vm.recordTabVisited(QStringLiteral("training"));
    vm.recordTabVisited(QStringLiteral("study_plan"));

    QVariantMap explorer = findExplorer();
    ASSERT_FALSE(explorer.isEmpty());
    EXPECT_FALSE(explorer.value(QStringLiteral("unlocked")).toBool());
    EXPECT_EQ(explorer.value(QStringLiteral("currentCount")).toInt(), 5);
    EXPECT_EQ(explorer.value(QStringLiteral("targetCount")).toInt(), 7);
    EXPECT_EQ(explorer.value(QStringLiteral("description")).toString(),
              QStringLiteral("Open all 7 main workspace tabs at least once."));

    // Visiting the remaining 2 main workspace tabs unlocks explorer
    int toastCount = 0;
    QObject::connect(&vm, &AchievementsViewModel::achievementUnlockedToast, [&](const QString&) {
        toastCount++;
    });
    vm.recordTabVisited(QStringLiteral("daily"));
    vm.recordTabVisited(QStringLiteral("achievements"));

    explorer = findExplorer();
    EXPECT_TRUE(explorer.value(QStringLiteral("unlocked")).toBool());
    EXPECT_EQ(explorer.value(QStringLiteral("currentCount")).toInt(), 7);
    EXPECT_EQ(toastCount, 1);
}
