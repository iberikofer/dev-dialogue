#include <gtest/gtest.h>

#include <QString>
#include <QVariantMap>
#include <fstream>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <ostream>
#include <set>
#include <vector>

#include "services/DemoPreparationService.hpp"
#include "services/InterviewInsights.hpp"
#include "viewmodels/AnalyticsViewModel.hpp"
#include "viewmodels/DemoData.hpp"

using namespace devdialogue;
using namespace devdialogue::services;
using namespace devdialogue::services::insights;
using namespace devdialogue::viewmodels;

namespace {

inline void PrintTo(const QString& text, std::ostream* out) {
    *out << '"' << text.toStdString() << '"';
}

FeedbackSample sample(const char* direction, std::vector<std::string> strengths,
                      std::vector<std::string> weaknesses,
                      std::vector<models::QuestionScoreItem> questions = {}) {
    FeedbackSample result;
    result.direction = QString::fromLatin1(direction);
    result.report.strengths = std::move(strengths);
    result.report.weaknesses = std::move(weaknesses);
    result.report.questionScores = std::move(questions);
    return result;
}

models::QuestionScoreItem question(const char* text, int score) {
    models::QuestionScoreItem item;
    item.question = text;
    item.score = score;
    return item;
}

const TopicTally* find(const QVector<TopicTally>& tallies, const QString& id) {
    for (const TopicTally& tally : tallies) {
        if (tally.topicId == id) {
            return &tally;
        }
    }
    return nullptr;
}

models::InterviewSummary interview(const char* id, models::InterviewDirection direction,
                                   std::optional<int> score, const char* createdAt,
                                   models::InterviewStatus status = models::InterviewStatus::Completed) {
    models::InterviewSummary item;
    item.id = id;
    item.direction = direction;
    item.status = status;
    item.score = score;
    item.createdAt = createdAt;
    return item;
}

} // namespace

// ---------------------------------------------------------------------------
// Keyword matching
// ---------------------------------------------------------------------------

TEST(TestInterviewInsights, KeywordMustStartAWord) {
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("solid react hooks"), QStringLiteral("react")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("react."), QStringLiteral("react")));
    EXPECT_FALSE(mentionsKeyword(QStringLiteral("preact signals"), QStringLiteral("react")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("c# basics"), QStringLiteral("c#")));
}

TEST(TestInterviewInsights, ShortKeywordMustEndTheWordButLongMayContinue) {
    EXPECT_FALSE(mentionsKeyword(QStringLiteral("controlled components"), QStringLiteral("ts")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("ts and js types"), QStringLiteral("ts")));
    EXPECT_FALSE(mentionsKeyword(QStringLiteral("json schema"), QStringLiteral("js")));
    EXPECT_FALSE(mentionsKeyword(QStringLiteral("next.js routing"), QStringLiteral("js")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("hooks. js closures"), QStringLiteral("js")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("postgresql indexes"), QStringLiteral("postgres")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("react hooks and hooks rules"), QStringLiteral("hooks")));
    EXPECT_TRUE(mentionsKeyword(QStringLiteral("typescript generics"), QStringLiteral("typescript")));
    EXPECT_FALSE(mentionsKeyword(QStringLiteral("anything"), QString()));
}

// ---------------------------------------------------------------------------
// Topic tally
// ---------------------------------------------------------------------------

TEST(TestInterviewInsights, StrengthsWeaknessesAndScoresCountPerTopic) {
    DemoPreparationService catalog;
    const auto tallies = tallyTopics(
        {sample("frontend", {"Solid React hooks knowledge"}, {"TypeScript generics are shaky"},
                {question("Explain CSS grid vs flexbox", 85), question("React reconciliation", 70),
                 question("Next.js SSR and caching", 40)})},
        catalog);

    const TopicTally* react = find(tallies, QStringLiteral("fe-react-core"));
    ASSERT_NE(react, nullptr);
    EXPECT_EQ(react->good, 1);  // the 70-point question counts neither way
    EXPECT_EQ(react->weak, 0);
    EXPECT_EQ(react->titleUk, QStringLiteral("React: хуки, стан та життєвий цикл компонентів"));

    const TopicTally* ts = find(tallies, QStringLiteral("fe-js-ts"));
    ASSERT_NE(ts, nullptr);
    EXPECT_EQ(ts->good, 0);
    EXPECT_EQ(ts->weak, 1);

    const TopicTally* css = find(tallies, QStringLiteral("fe-html-css"));
    ASSERT_NE(css, nullptr);
    EXPECT_EQ(css->good, 1);

    const TopicTally* next = find(tallies, QStringLiteral("fe-nextjs"));
    ASSERT_NE(next, nullptr);
    EXPECT_EQ(next->weak, 1);
}

TEST(TestInterviewInsights, ScoreThresholdsAreInclusiveForGood) {
    DemoPreparationService catalog;
    const auto tallies = tallyTopics(
        {sample("frontend", {}, {},
                {question("React state", GoodQuestionScore), question("Redux store", WeakQuestionScore),
                 question("TypeScript unions", WeakQuestionScore - 1)})},
        catalog);
    EXPECT_EQ(find(tallies, QStringLiteral("fe-react-core"))->good, 1);
    EXPECT_EQ(find(tallies, QStringLiteral("fe-state-mgmt")), nullptr);
    EXPECT_EQ(find(tallies, QStringLiteral("fe-js-ts"))->weak, 1);
}

TEST(TestInterviewInsights, OneItemCountsOncePerTopicAndAddsUpAcrossInterviews) {
    DemoPreparationService catalog;
    const auto tallies = tallyTopics(
        {sample("frontend", {"TypeScript and JavaScript async/await"}, {}),
         sample("frontend", {"Good TypeScript types"}, {"React batching"}),
         sample("frontend", {}, {"React effects cleanup"})},
        catalog);
    const TopicTally* ts = find(tallies, QStringLiteral("fe-js-ts"));
    ASSERT_NE(ts, nullptr);
    EXPECT_EQ(ts->good, 2);
    const TopicTally* react = find(tallies, QStringLiteral("fe-react-core"));
    ASSERT_NE(react, nullptr);
    EXPECT_EQ(react->weak, 2);
}

TEST(TestInterviewInsights, TopicsComeFromTheInterviewDirectionOnly) {
    DemoPreparationService catalog;
    const auto tallies = tallyTopics({sample("backend", {"Explains React hooks well"}, {})}, catalog);
    EXPECT_EQ(find(tallies, QStringLiteral("fe-react-core")), nullptr);
    EXPECT_TRUE(tallyTopics({sample("unknown", {"React"}, {"SQL"})}, catalog).isEmpty());
}

TEST(TestInterviewInsights, UkrainianFeedbackIsFound) {
    DemoPreparationService catalog;
    const auto tallies =
        tallyTopics({sample("backend", {}, {"Вивчіть, як працюють B-tree індекси та чим вони обходяться"})}, catalog);
    const TopicTally* sql = find(tallies, QStringLiteral("be-sql-db"));
    ASSERT_NE(sql, nullptr);
    EXPECT_EQ(sql->weak, 1);
    EXPECT_EQ(sql->direction, QStringLiteral("backend"));
}

// Every question the interviewer takes from the frontend bank must lead to its
// Library topics, no more and no fewer, in both languages. The table is keyed
// by the "topic" field of the bank: a new question needs a line here.
TEST(TestInterviewInsights, FrontendQuestionBankLeadsToTheRightTopics) {
    const std::map<std::string, std::set<std::string>> expected = {
        {"React Components & State", {"fe-react-core"}},
        {"React Lifecycle & Hooks", {"fe-react-core"}},
        {"CSS Layout", {"fe-html-css"}},
        {"JavaScript Variables & Scope", {"fe-js-ts"}},
        {"JavaScript Types & Equality", {"fe-js-ts"}},
        {"Closures", {"fe-js-ts"}},
        {"The this Keyword", {"fe-js-ts"}},
        {"Promises & async/await", {"fe-js-ts"}},
        {"DOM Events", {"fe-browser"}},
        {"Semantic HTML & Accessibility", {"fe-html-css"}},
        {"CSS Specificity & Cascade", {"fe-html-css"}},
        {"React Lists & Keys", {"fe-react-core"}},
        {"Props & State", {"fe-react-core"}},
        {"HTTP Requests", {"fe-network"}},
        {"Browser Storage", {"fe-browser"}},
        {"Virtual DOM & Reconciliation", {"fe-react-core"}},
        {"React Performance", {"fe-react-core"}},
        {"Rendering Strategies", {"fe-nextjs"}},
        {"JavaScript Runtime", {"fe-js-ts"}},
        {"State Management", {"fe-react-core", "fe-state-mgmt"}},
        {"Custom Hooks", {"fe-react-core"}},
        {"React Context", {"fe-performance", "fe-react-core"}},
        {"TypeScript", {"fe-js-ts"}},
        {"Browser Rendering", {"fe-browser"}},
        {"CORS", {"fe-network"}},
        {"Frontend Security", {"fe-security"}},
        {"Frontend Testing", {"fe-testing"}},
        {"Bundling & Code Splitting", {"fe-build-tools", "fe-performance"}},
        {"Data Fetching", {"fe-react-core"}},
        {"Debounce & Throttle", {"fe-performance"}},
        {"Frontend Architecture", {"fe-architecture", "fe-performance"}},
        {"Web Performance", {"fe-performance"}},
        {"Rendering Architecture", {"fe-nextjs", "fe-react-core"}},
        {"Design Systems", {"fe-architecture"}},
        {"Real-time Data", {"fe-network"}},
        {"Monorepo & Tooling", {"fe-architecture"}},
        {"Performance Monitoring", {"fe-performance"}},
        {"Legacy Migration", {"fe-architecture", "fe-js-ts"}},
        {"Error Handling & Observability", {"fe-architecture"}},
        {"Authentication Architecture", {"fe-security"}},
        {"Internationalization", {"fe-architecture"}},
        {"Testing Strategy", {"fe-testing"}},
        {"Memory Leaks", {"fe-performance"}},
        {"Technical Decisions", {"fe-architecture"}},
        {"Deployment & Caching", {"fe-architecture"}},
    };

    std::ifstream file(FRONTEND_QUESTION_BANK);
    ASSERT_TRUE(file.is_open()) << FRONTEND_QUESTION_BANK;
    const nlohmann::json bank = nlohmann::json::parse(file).at("questions");
    ASSERT_EQ(bank.size(), expected.size());

    DemoPreparationService catalog;
    for (const auto& entry : bank) {
        const std::string topic = entry["topic"];
        ASSERT_TRUE(expected.contains(topic)) << "no expected Library topic for: " << topic;
        for (const char* language : {"uk", "en"}) {
            const std::string text = entry[language]["q"];
            std::set<std::string> found;
            for (const TopicTally& tally : tallyTopics({sample("frontend", {}, {text})}, catalog)) {
                found.insert(tally.topicId.toStdString());
            }
            EXPECT_EQ(found, expected.at(topic)) << language << ": " << text;
        }
    }
}

// The interviewer rephrases questions, so other wordings must work as well.
TEST(TestInterviewInsights, RephrasedQuestionsLeadToTheRightTopics) {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"How do you measure LCP and INP?", "fe-performance"},
        {"Яка стратегія тестування підійде вашій команді?", "fe-testing"},
        {"Коли варто обрати controlled input, а коли uncontrolled?", "fe-react-core"},
        {"Чим контрольовані компоненти кращі за неконтрольовані?", "fe-react-core"},
        {"Поясніть цикл подій у браузері.", "fe-js-ts"},
        {"Що таке спливання події і як його зупинити?", "fe-browser"},
        {"How does the browser build the DOM tree and the CSSOM?", "fe-browser"},
        {"Які HTTP-методи ви знаєте?", "fe-network"},
        {"When would you pick SSE over WebSocket?", "fe-network"},
        {"What does error tracking give you in production?", "fe-architecture"},
    };
    DemoPreparationService catalog;
    for (const auto& [text, topicId] : cases) {
        const auto tallies = tallyTopics({sample("frontend", {}, {text})}, catalog);
        ASSERT_EQ(tallies.size(), 1) << text;
        EXPECT_EQ(tallies.first().topicId.toStdString(), topicId) << text;
    }
    // A link in a text is not a question about HTTP.
    EXPECT_TRUE(tallyTopics({sample("frontend", {}, {"See https://example.com"})}, catalog).isEmpty());
}

TEST(TestInterviewInsights, StrongAndWeakListsSplitSortAndLimit) {
    const QVector<TopicTally> tallies = {
        {QStringLiteral("a"), QStringLiteral("frontend"), {}, {}, 3, 1},
        {QStringLiteral("b"), QStringLiteral("frontend"), {}, {}, 5, 0},
        {QStringLiteral("tie"), QStringLiteral("frontend"), {}, {}, 2, 2},
        {QStringLiteral("c"), QStringLiteral("frontend"), {}, {}, 0, 4},
        {QStringLiteral("d"), QStringLiteral("frontend"), {}, {}, 1, 4},
        {QStringLiteral("e"), QStringLiteral("frontend"), {}, {}, 3, 0},
    };

    const auto strong = strongTopics(tallies, 2);
    ASSERT_EQ(strong.size(), 2);
    EXPECT_EQ(strong[0].topicId, QStringLiteral("b"));
    EXPECT_EQ(strong[1].topicId, QStringLiteral("e"));  // same good as "a", fewer weak

    const auto weak = weakTopics(tallies, 10);
    ASSERT_EQ(weak.size(), 3);
    EXPECT_EQ(weak[0].topicId, QStringLiteral("c"));
    EXPECT_EQ(weak[1].topicId, QStringLiteral("d"));
    EXPECT_EQ(weak[2].topicId, QStringLiteral("tie"));  // a tie needs work
}

// ---------------------------------------------------------------------------
// AnalyticsViewModel
// ---------------------------------------------------------------------------

TEST(TestAnalyticsViewModel, EmptyHistoryShowsNothing) {
    AnalyticsViewModel vm(nullptr, std::make_shared<DemoPreparationService>());
    vm.apply({}, {}, false);
    EXPECT_FALSE(vm.loading());
    EXPECT_EQ(vm.completedCount(), 0);
    EXPECT_TRUE(vm.scorePoints().isEmpty());
    EXPECT_TRUE(vm.averageScoreText().isEmpty());
    EXPECT_TRUE(vm.strongTopics().isEmpty());
    EXPECT_TRUE(vm.weakTopics().isEmpty());
    EXPECT_EQ(vm.reportCount(), 0);
}

TEST(TestAnalyticsViewModel, ScoresAreOldestFirstAndOnlyFinishedCount) {
    AnalyticsViewModel vm(nullptr, std::make_shared<DemoPreparationService>());
    vm.apply({interview("new", models::InterviewDirection::Frontend, 90, "2026-12-03T10:00:00Z"),
              interview("old", models::InterviewDirection::Backend, 70, "2026-12-01T10:00:00Z"),
              interview("unscored", models::InterviewDirection::Qa, std::nullopt, "2026-12-02T10:00:00Z"),
              interview("active", models::InterviewDirection::Pm, 50, "2026-12-04T10:00:00Z",
                        models::InterviewStatus::Active)},
             {}, false);

    EXPECT_EQ(vm.completedCount(), 3);
    ASSERT_EQ(vm.scorePoints().size(), 2);
    EXPECT_EQ(vm.scorePoints()[0].toMap().value(QStringLiteral("score")).toInt(), 70);
    EXPECT_EQ(vm.scorePoints()[0].toMap().value(QStringLiteral("directionTitle")).toString(), QStringLiteral("Backend"));
    EXPECT_EQ(vm.scorePoints()[1].toMap().value(QStringLiteral("score")).toInt(), 90);
    EXPECT_EQ(vm.averageScoreText(), QStringLiteral("80"));
}

TEST(TestAnalyticsViewModel, TopicTitlesFollowTheLanguage) {
    AnalyticsViewModel vm(nullptr, std::make_shared<DemoPreparationService>());
    vm.apply({interview("a", models::InterviewDirection::Frontend, 85, "2026-12-01T10:00:00Z")},
             {sample("frontend", {"React hooks"}, {"TypeScript generics"})}, false);
    ASSERT_EQ(vm.strongTopics().size(), 1);
    EXPECT_EQ(vm.strongTopics()[0].toMap().value(QStringLiteral("title")).toString(),
              QStringLiteral("React Framework, Hooks & Component Lifecycle"));
    ASSERT_EQ(vm.weakTopics().size(), 1);
    EXPECT_EQ(vm.weakTopics()[0].toMap().value(QStringLiteral("id")).toString(), QStringLiteral("fe-js-ts"));

    vm.setUiLanguage(QStringLiteral("uk"));
    EXPECT_EQ(vm.strongTopics()[0].toMap().value(QStringLiteral("title")).toString(),
              QStringLiteral("React: хуки, стан та життєвий цикл компонентів"));
}

TEST(TestAnalyticsViewModel, WithoutServerUsesEmptyRealState) {
    AnalyticsViewModel vm(nullptr, std::make_shared<DemoPreparationService>());
    vm.refresh();
    EXPECT_FALSE(vm.loading());
    EXPECT_FALSE(vm.isDemoData());
    EXPECT_EQ(vm.completedCount(), 0);
    EXPECT_EQ(vm.totalInterviews(), 0);
    EXPECT_TRUE(vm.averageScoreText().isEmpty());
    EXPECT_TRUE(vm.bestScoreText().isEmpty());
    EXPECT_TRUE(vm.roleStats().isEmpty());
}

TEST(TestAnalyticsViewModel, ComputesBestScoreAndRoleStats) {
    AnalyticsViewModel vm(nullptr, std::make_shared<DemoPreparationService>());
    auto iv1 = interview("a", models::InterviewDirection::Frontend, 80, "2026-12-01T10:00:00Z");
    iv1.level = models::InterviewLevel::Junior;
    auto iv2 = interview("b", models::InterviewDirection::Frontend, 94, "2026-12-02T10:00:00Z");
    iv2.level = models::InterviewLevel::Junior;
    auto iv3 = interview("c", models::InterviewDirection::Backend, 72, "2026-12-03T10:00:00Z");
    iv3.level = models::InterviewLevel::Middle;

    vm.apply({iv1, iv2, iv3}, {}, false);
    EXPECT_EQ(vm.totalInterviews(), 3);
    EXPECT_EQ(vm.bestScoreText(), QStringLiteral("94"));
    ASSERT_EQ(vm.roleStats().size(), 2);

    const QVariantMap first = vm.roleStats()[0].toMap();
    EXPECT_EQ(first.value(QStringLiteral("roleTitle")).toString(), QStringLiteral("Junior Frontend Developer"));
    EXPECT_EQ(first.value(QStringLiteral("count")).toInt(), 2);
    EXPECT_EQ(first.value(QStringLiteral("bestScore")).toInt(), 94);
    EXPECT_EQ(first.value(QStringLiteral("averageScoreText")).toString(), QStringLiteral("87"));
}
