#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>
#include <functional>
#include <memory>
#include <ostream>

#include <nlohmann/json.hpp>

#include "core/AppConfig.hpp"
#include "network/ApiClient.hpp"
#include "services/AdminService.hpp"
#include "services/AuthService.hpp"
#include "services/InMemorySecureStorage.hpp"
#include "services/InterviewService.hpp"
#include "services/MicConsent.hpp"
#include "tests/helpers/MockHttpServer.hpp"
#include "viewmodels/AdminViewModel.hpp"
#include "viewmodels/BackendStatusViewModel.hpp"
#include "viewmodels/ChatViewModel.hpp"
#include "viewmodels/DashboardViewModel.hpp"
#include "viewmodels/DemoData.hpp"
#include "viewmodels/InterviewListModel.hpp"
#include "viewmodels/MessageListModel.hpp"
#include "viewmodels/NavigationViewModel.hpp"
#include "viewmodels/QuestionListModel.hpp"
#include "viewmodels/ReportViewModel.hpp"
#include "viewmodels/SettingsViewModel.hpp"
#include "viewmodels/SetupViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::viewmodels;

// Lets GoogleTest print QString values as text when an expectation fails.
inline void PrintTo(const QString& text, std::ostream* out) {
    *out << '"' << text.toStdString() << '"';
}

namespace {

using Request = test::MockHttpServer::HttpRequest;
using Response = test::MockHttpServer::HttpResponse;

Response jsonResponse(int status, const nlohmann::json& body) {
    return {status, status < 400 ? "OK" : "Error", QByteArray::fromStdString(body.dump()), "application/json", {}};
}

// Spins the event loop until the condition holds or the time runs out.
bool waitUntil(const std::function<bool()>& condition, int timeoutMs = 8000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return true;
}

QString cell(QAbstractItemModel* model, int row, int role) {
    return model->data(model->index(row, 0), role).toString();
}

// Services pointed at a local mock HTTP server, as in the service tests.
class ViewModelTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Interviews finished offline by an earlier test stay out of this one.
        demo::clearFinishedInterviews();
        ASSERT_TRUE(server.start());

        config = std::make_shared<core::AppConfig>();
        config->setApiBaseUrl(server.url().toStdString());
        config->setSupabaseUrl(server.url().toStdString());
        config->setSupabaseAnonKey("test-anon-key");

        storage = std::make_shared<services::InMemorySecureStorage>();
        client = std::make_shared<network::ApiClient>(config, storage);
        interviewService = std::make_shared<services::InterviewService>(client);
        adminService = std::make_shared<services::AdminService>(client);
        authService = std::make_shared<services::AuthService>(client, storage, config);
    }

    void TearDown() override { server.stop(); }

    // Installs a request handler and records every request line it sees.
    void serve(std::function<Response(const Request&)> handler) {
        server.setHandler([this, handler](const Request& request) {
            requests.append(request.method + " " + request.path);
            return handler(request);
        });
    }

    // Makes every request fail at the transport level.
    void takeBackendDown() { server.stop(); }

    test::MockHttpServer server;
    QStringList requests;
    std::shared_ptr<core::AppConfig> config;
    std::shared_ptr<services::InMemorySecureStorage> storage;
    std::shared_ptr<network::ApiClient> client;
    std::shared_ptr<services::InterviewService> interviewService;
    std::shared_ptr<services::AdminService> adminService;
    std::shared_ptr<services::AuthService> authService;
};

models::InterviewSummary completedInterview(const std::string& id, int score) {
    models::InterviewSummary item;
    item.id = id;
    item.userId = "u-1";
    item.direction = models::InterviewDirection::Qa;
    item.level = models::InterviewLevel::Middle;
    item.status = models::InterviewStatus::Completed;
    item.score = score;
    item.questionCount = 5;
    item.createdAt = "2026-11-04T12:00:00Z";
    item.updatedAt = "2026-11-04T12:30:00Z";
    return item;
}

models::QuestionBankItem bankQuestion(const std::string& id, models::InterviewDirection direction) {
    models::QuestionBankItem item;
    item.id = id;
    item.direction = direction;
    item.level = models::InterviewLevel::Junior;
    item.stage = models::InterviewStage::HardSkills;
    item.topic = "Topic " + id;
    item.questionText = "Text of " + id;
    item.isActive = true;
    item.createdAt = "2026-11-04T12:00:00Z";
    return item;
}

} // namespace

// ===========================================================================
// DashboardViewModel
// ===========================================================================

TEST_F(ViewModelTest, DashboardShowsStatsAndHistoryFromTheApi) {
    serve([](const Request& request) {
        if (request.path == "/api/interviews/stats") {
            models::UserDashboardStats stats;
            stats.totalInterviews = 12;
            stats.averageScore = 91.25;
            stats.dailyInterviewsCount = 3;
            stats.dailyLimit = 10;
            stats.remainingToday = 7;
            return jsonResponse(200, stats);
        }
        models::PagedResult<models::InterviewSummary> page;
        page.items = {completedInterview("i-1", 95), completedInterview("i-2", 87), completedInterview("i-3", 80)};
        page.totalCount = 3;
        return jsonResponse(200, page);
    });

    DashboardViewModel dashboard(interviewService);
    int loadingChanges = 0;
    QObject::connect(&dashboard, &DashboardViewModel::loadingChanged, &dashboard, [&]() { ++loadingChanges; });

    dashboard.refresh();
    EXPECT_TRUE(dashboard.loading());
    ASSERT_TRUE(waitUntil([&]() { return !dashboard.loading(); }));

    EXPECT_EQ(loadingChanges, 2);
    EXPECT_FALSE(dashboard.isDemoData());
    EXPECT_EQ(dashboard.totalInterviews(), 12);
    EXPECT_EQ(dashboard.averageScoreText().toStdString(), "91.3");
    EXPECT_EQ(dashboard.remainingToday(), 7);
    EXPECT_EQ(dashboard.interviewCount(), 3);
    EXPECT_EQ(cell(dashboard.interviews(), 0, InterviewListModel::InterviewIdRole).toStdString(), "i-1");
    EXPECT_EQ(cell(dashboard.interviews(), 0, InterviewListModel::DirectionRole).toStdString(), "qa");
}

TEST_F(ViewModelTest, DashboardShowsEmptyRealStateWhenTheApiFails) {
    serve([](const Request&) { return jsonResponse(500, {{"message", "boom"}}); });

    DashboardViewModel dashboard(interviewService);
    dashboard.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !dashboard.loading(); }));

    EXPECT_FALSE(dashboard.isDemoData());
    EXPECT_EQ(dashboard.totalInterviews(), 0);
    EXPECT_TRUE(dashboard.averageScoreText().isEmpty());
    EXPECT_EQ(dashboard.interviewCount(), 0);
}

TEST_F(ViewModelTest, DashboardSkipsTheNetworkWhileTheBackendIsKnownToBeDown) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    DashboardViewModel dashboard(interviewService);
    dashboard.setBackendOnlineProbe([]() { return false; });
    dashboard.refresh();

    // Empty real state is applied synchronously and nothing is requested.
    EXPECT_FALSE(dashboard.loading());
    EXPECT_FALSE(dashboard.isDemoData());
    EXPECT_EQ(dashboard.interviewCount(), 0);
    QCoreApplication::processEvents();
    EXPECT_TRUE(requests.isEmpty());
}

TEST_F(ViewModelTest, DashboardAverageScoreTextIsEmptyWithoutScores) {
    DashboardViewModel dashboard(interviewService);
    EXPECT_TRUE(dashboard.averageScoreText().isEmpty());
}

// ===========================================================================
// SetupViewModel
// ===========================================================================

TEST_F(ViewModelTest, SetupStartsTheInterviewAndOpensTheChatRoom) {
    nlohmann::json sentBody;
    serve([&sentBody](const Request& request) {
        sentBody = nlohmann::json::parse(request.body.toStdString(), nullptr, false);
        models::CreateInterviewResponse created;
        created.interviewId = "interview-42";
        created.firstQuestion = "What is a closure?";
        return jsonResponse(200, created);
    });

    NavigationViewModel navigation;
    SetupViewModel setup(interviewService, &navigation);
    setup.setDirection("backend");
    setup.setLevel("middle");
    setup.setLanguage("en");

    QString startedId, startedQuestion;
    bool startedOffline = true;
    QObject::connect(&setup, &SetupViewModel::interviewStarted, &setup,
                     [&](const QString& id, const QString&, const QString&, const QString&, const QString& question,
                         bool offline) {
                         startedId = id;
                         startedQuestion = question;
                         startedOffline = offline;
                     });

    setup.start();
    EXPECT_TRUE(setup.isBusy());
    ASSERT_TRUE(waitUntil([&]() { return !startedId.isEmpty(); }));

    EXPECT_FALSE(setup.isBusy());
    EXPECT_EQ(startedId.toStdString(), "interview-42");
    EXPECT_EQ(startedQuestion.toStdString(), "What is a closure?");
    EXPECT_FALSE(startedOffline);
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::ChatRoom);
    EXPECT_EQ(navigation.activeInterviewId().toStdString(), "interview-42");

    // The chosen options reach the API as contract strings.
    ASSERT_EQ(requests.size(), 1);
    EXPECT_EQ(requests.first().toStdString(), "POST /api/interviews");
    EXPECT_EQ(sentBody.value("direction", ""), "backend");
    EXPECT_EQ(sentBody.value("level", ""), "middle");
    EXPECT_EQ(sentBody.value("language", ""), "en");
}

TEST_F(ViewModelTest, SetupReportsARequestTheServerRejected) {
    serve([](const Request&) { return jsonResponse(429, {{"message", "Daily interview limit reached"}}); });

    NavigationViewModel navigation;
    SetupViewModel setup(interviewService, &navigation);
    bool started = false;
    QObject::connect(&setup, &SetupViewModel::interviewStarted, &setup, [&]() { started = true; });

    setup.start();
    ASSERT_TRUE(waitUntil([&]() { return !setup.isBusy(); }));

    EXPECT_EQ(setup.errorMessage().toStdString(), "Daily interview limit reached");
    EXPECT_FALSE(started);
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Landing);
}

TEST_F(ViewModelTest, SetupReportsErrorWhenTheBackendIsUnreachable) {
    takeBackendDown();

    NavigationViewModel navigation;
    SetupViewModel setup(interviewService, &navigation);
    bool started = false;
    QObject::connect(&setup, &SetupViewModel::interviewStarted, &setup,
                     [&](const QString&, const QString&, const QString&, const QString&, const QString&, bool) {
                         started = true;
                     });

    setup.start();
    ASSERT_TRUE(waitUntil([&]() { return !setup.isBusy(); }, 20000));

    EXPECT_FALSE(started);
    EXPECT_FALSE(setup.errorMessage().isEmpty());
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Landing);
}

TEST_F(ViewModelTest, SetupReportsOfflineErrorWithoutNetworkCallWhenBackendDown) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    NavigationViewModel navigation;
    SetupViewModel setup(interviewService, &navigation);
    setup.setBackendOnlineProbe([]() { return false; });
    bool started = false;
    QObject::connect(&setup, &SetupViewModel::interviewStarted, &setup,
                     [&](const QString&, const QString&, const QString&, const QString&, const QString&, bool) {
                         started = true;
                     });

    setup.start();

    EXPECT_FALSE(started);
    EXPECT_FALSE(setup.isBusy());
    EXPECT_FALSE(setup.errorMessage().isEmpty());
    QCoreApplication::processEvents();
    EXPECT_TRUE(requests.isEmpty());
}

TEST_F(ViewModelTest, SetupBlocksInterviewWhenLocalModelMissing) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    NavigationViewModel navigation;
    SetupViewModel setup(interviewService, &navigation);
    setup.setLocalModelReadyProbe([]() { return false; });

    bool started = false;
    bool modelRequiredEmitted = false;
    QObject::connect(&setup, &SetupViewModel::interviewStarted, &setup, [&]() { started = true; });
    QObject::connect(&setup, &SetupViewModel::localModelRequired, &setup, [&]() { modelRequiredEmitted = true; });

    setup.start();
    QCoreApplication::processEvents();

    EXPECT_FALSE(started);
    EXPECT_TRUE(modelRequiredEmitted);
    EXPECT_FALSE(setup.errorMessage().isEmpty());
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Landing);
    EXPECT_TRUE(requests.isEmpty());
}

// ===========================================================================
// ChatViewModel
// ===========================================================================

TEST_F(ViewModelTest, ChatSendsTheAnswerAndAppendsTheInterviewersReply) {
    nlohmann::json sentBody;
    serve([&sentBody](const Request& request) {
        sentBody = nlohmann::json::parse(request.body.toStdString(), nullptr, false);
        models::SendMessageResponse reply;
        reply.message = "How would you test that?";
        reply.questionCount = 2;
        return jsonResponse(200, reply);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "backend", "middle", "en", "What is a closure?", false);

    ASSERT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_EQ(cell(chat.messagesModel(), 0, MessageListModel::ContentRole).toStdString(), "What is a closure?");
    EXPECT_EQ(chat.currentDirection().toStdString(), "backend");
    EXPECT_EQ(chat.elapsedText().toStdString(), "00:00");

    chat.sendAnswer("  A function with its scope.  ");
    EXPECT_TRUE(chat.isBusy());
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    ASSERT_EQ(chat.messagesModel()->rowCount(), 3);
    EXPECT_EQ(cell(chat.messagesModel(), 1, MessageListModel::RoleRole).toStdString(), "user");
    EXPECT_EQ(cell(chat.messagesModel(), 1, MessageListModel::ContentRole).toStdString(), "A function with its scope.");
    EXPECT_EQ(cell(chat.messagesModel(), 2, MessageListModel::RoleRole).toStdString(), "assistant");
    EXPECT_EQ(cell(chat.messagesModel(), 2, MessageListModel::ContentRole).toStdString(), "How would you test that?");

    ASSERT_EQ(requests.size(), 1);
    EXPECT_EQ(requests.first().toStdString(), "POST /api/interviews/interview-42/message");
    EXPECT_EQ(sentBody.value("content", ""), "A function with its scope.");
    EXPECT_FALSE(sentBody.contains("voice"));
}

TEST_F(ViewModelTest, SubtitlesShowTheLastLineWithoutCode_AndMarkTheCandidatesOne) {
    serve([](const Request&) {
        models::SendMessageResponse reply;
        reply.message = "Ось приклад:\n\n```js\nuseEffect(() => {}, []);\n```\n\nТут масив порожній.";
        return jsonResponse(200, reply);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    EXPECT_TRUE(chat.subtitleText().isEmpty());
    chat.beginSession("interview-42", "frontend", "junior", "uk", "Що таке useEffect?", false);
    EXPECT_EQ(chat.subtitleText().toStdString(), "Що таке useEffect?");
    EXPECT_FALSE(chat.subtitleFromCandidate());

    chat.sendAnswer(QString::fromUtf8("Ефект після рендеру."), true);
    EXPECT_TRUE(chat.subtitleFromCandidate());
    EXPECT_EQ(chat.subtitleText().toStdString(), "Ефект після рендеру.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    EXPECT_FALSE(chat.subtitleFromCandidate());
    EXPECT_EQ(chat.subtitleText().toStdString(), "Ось приклад: [приклад коду в чаті] Тут масив порожній.");
}

TEST_F(ViewModelTest, DictatedAnswerIsSentWithTheVoiceMark) {
    nlohmann::json sentBody;
    serve([&sentBody](const Request& request) {
        sentBody = nlohmann::json::parse(request.body.toStdString(), nullptr, false);
        models::SendMessageResponse reply;
        reply.message = "Thanks.";
        return jsonResponse(200, reply);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "frontend", "junior", "uk", "What is useEffect?", false);

    EXPECT_TRUE(chat.handleVoiceInput(QString::fromUtf8("юз-ефект запускає код після рендеру в ракет")).isEmpty());
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    EXPECT_EQ(sentBody.value("voice", false), true);
}

TEST_F(ViewModelTest, ChatIgnoresBlankAnswersAndAnswersWithoutASession) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);

    chat.sendAnswer("No session yet");
    EXPECT_EQ(chat.messagesModel()->rowCount(), 0);

    chat.beginSession("session-local", "frontend", "junior", "en", QString(), true);
    chat.sendAnswer("   \n  ");
    EXPECT_EQ(chat.candidateAnswersCount(), 0);
    EXPECT_FALSE(chat.isBusy());
}

TEST_F(ViewModelTest, ChatOfflineSessionUsesTheScriptedRepliesInOrder) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.setFallbackReplyDelay(5);
    chat.beginSession("session-local", "devops", "junior", "en", QString(), true);

    // Without a first question the interviewer opens with the welcome line.
    ASSERT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_EQ(cell(chat.messagesModel(), 0, MessageListModel::ContentRole),
              demo::chatWelcome("devops", "junior", "en"));

    // The follow-up questions belong to the chosen track.
    const QStringList replies = demo::chatReplies("devops", "en");
    EXPECT_NE(replies.at(0), demo::chatReplies("frontend", "en").at(0));
    chat.sendAnswer("First answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(cell(chat.messagesModel(), 2, MessageListModel::ContentRole), replies.at(0));

    chat.sendAnswer("Second answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(cell(chat.messagesModel(), 4, MessageListModel::ContentRole), replies.at(1));

    EXPECT_EQ(chat.candidateAnswersCount(), 2);
    // A local session never talks to the backend.
    EXPECT_TRUE(requests.isEmpty());
}

TEST_F(ViewModelTest, ChatFinishedOfflineInterviewJoinsTheDemoHistory) {
    const models::UserDashboardStats before = demo::dashboardStats();
    const size_t historyBefore = demo::interviews().size();

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.setFallbackReplyDelay(1);
    chat.beginSession("session-done", "qa", "middle", "en", QString(), true);
    chat.sendAnswer("I write regression suites in Playwright and keep them in CI.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    chat.completeInterview();

    const models::InterviewDetail* recorded = demo::finishedInterview("session-done");
    ASSERT_NE(recorded, nullptr);
    EXPECT_EQ(recorded->direction, models::InterviewDirection::Qa);
    EXPECT_EQ(recorded->level, models::InterviewLevel::Middle);
    EXPECT_EQ(recorded->transcript.size(), 3u);

    const models::UserDashboardStats after = demo::dashboardStats();
    EXPECT_EQ(demo::interviews().size(), historyBefore + 1);
    EXPECT_EQ(after.totalInterviews, before.totalInterviews + 1);
    EXPECT_EQ(after.remainingToday, before.remainingToday - 1);
    // Newest first.
    EXPECT_EQ(demo::interviews().front().id, "session-done");
}

TEST_F(ViewModelTest, ChatKeepsTheLastScriptedReplyOnceTheScriptIsExhausted) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.setFallbackReplyDelay(1);
    chat.beginSession("session-local", "frontend", "junior", "uk", QString(), true);

    const QStringList replies = demo::chatReplies("frontend", "uk");
    for (int i = 0; i < replies.size() + 2; ++i) {
        chat.sendAnswer(QStringLiteral("Answer %1").arg(i));
        ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    }

    const int lastRow = chat.messagesModel()->rowCount() - 1;
    EXPECT_EQ(cell(chat.messagesModel(), lastRow, MessageListModel::ContentRole), replies.last());
}

TEST_F(ViewModelTest, ChatPreservesDraftAndAllowsRetryWhenSendingFails) {
    bool shouldFail = true;
    serve([&](const Request&) {
        if (shouldFail) {
            return jsonResponse(503, {{"message", "Service waking up"}});
        }
        models::SendMessageResponse ok;
        ok.message = "Real backend reply";
        ok.questionCount = 1;
        return jsonResponse(200, ok);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "frontend", "junior", "en", "First question", false);

    QString restoredDraft;
    QObject::connect(&chat, &ChatViewModel::restoreDraftRequested, &chat,
                     [&](const QString& draft) { restoredDraft = draft; });

    chat.sendAnswer("My answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    EXPECT_FALSE(chat.isLocalSession());
    EXPECT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_EQ(chat.candidateAnswersCount(), 0);
    EXPECT_TRUE(chat.hasPendingRetryMessage());
    EXPECT_EQ(chat.lastUnsentAnswer().toStdString(), "My answer");
    EXPECT_EQ(restoredDraft.toStdString(), "My answer");
    EXPECT_FALSE(chat.errorMessage().isEmpty());

    shouldFail = false;
    chat.retryLastMessage();
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    EXPECT_FALSE(chat.hasPendingRetryMessage());
    EXPECT_TRUE(chat.errorMessage().isEmpty());
    ASSERT_EQ(chat.messagesModel()->rowCount(), 3);
    EXPECT_EQ(cell(chat.messagesModel(), 2, MessageListModel::ContentRole).toStdString(), "Real backend reply");
}

TEST_F(ViewModelTest, ChatCompletionFailureMarksUnsyncedAndRetriesOnRecovery) {
    bool shouldFail = true;
    serve([&](const Request&) {
        if (shouldFail) {
            return jsonResponse(503, {{"message", "Render waking up"}});
        }
        models::CompleteInterviewResponse done;
        done.score = 88;
        return jsonResponse(200, done);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "backend", "middle", "uk", "First question", false);

    QString completedId;
    QObject::connect(&chat, &ChatViewModel::interviewCompleted, &chat, [&](const QString& id) { completedId = id; });

    chat.completeInterview();
    ASSERT_TRUE(waitUntil([&]() { return !chat.isCompleting(); }));

    EXPECT_TRUE(completedId.isEmpty());
    EXPECT_TRUE(chat.hasActiveSession());
    EXPECT_TRUE(chat.hasUnsyncedCompletion());
    EXPECT_FALSE(chat.isLocalSession());
    EXPECT_FALSE(chat.errorMessage().isEmpty());
    EXPECT_NE(navigation.currentViewIndex(), NavigationViewModel::Report);

    shouldFail = false;
    chat.onBackendOnlineRecovered();
    ASSERT_TRUE(waitUntil([&]() { return !completedId.isEmpty(); }));

    EXPECT_FALSE(chat.hasUnsyncedCompletion());
    EXPECT_FALSE(chat.hasActiveSession());
    EXPECT_EQ(completedId.toStdString(), "interview-42");
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Report);
    EXPECT_EQ(requests.size(), 2);
}

TEST_F(ViewModelTest, ChatCompletionOpensTheReport) {
    serve([](const Request&) {
        models::CompleteInterviewResponse done;
        done.score = 80;
        return jsonResponse(200, done);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "frontend", "junior", "en", "First question", false);

    QString completedId;
    QObject::connect(&chat, &ChatViewModel::interviewCompleted, &chat, [&](const QString& id) { completedId = id; });

    chat.completeInterview();
    EXPECT_TRUE(chat.isCompleting());
    ASSERT_TRUE(waitUntil([&]() { return !completedId.isEmpty(); }));

    EXPECT_FALSE(chat.isCompleting());
    EXPECT_EQ(completedId.toStdString(), "interview-42");
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Report);
    EXPECT_EQ(navigation.activeInterviewId().toStdString(), "interview-42");
    EXPECT_EQ(requests.first().toStdString(), "POST /api/interviews/interview-42/complete");
}

TEST_F(ViewModelTest, ChatResumesAnInterviewFromItsTranscript) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-7";
        detail.direction = models::InterviewDirection::Pm;
        detail.level = models::InterviewLevel::Trainee;
        detail.language = models::InterviewLanguage::En;
        detail.transcript = {
            {"system", "hidden prompt", "2026-11-04T12:00:00Z"},
            {"assistant", "Describe a backlog.", "2026-11-04T12:00:01Z"},
            {"user", "A prioritised list.", "2026-11-04T12:01:00Z"},
        };
        return jsonResponse(200, detail);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.openSession("interview-7");
    ASSERT_TRUE(waitUntil([&]() { return chat.messagesModel()->rowCount() == 2; }));

    EXPECT_EQ(chat.currentDirection().toStdString(), "pm");
    EXPECT_EQ(chat.currentLevel().toStdString(), "trainee");
    EXPECT_EQ(chat.sessionLanguage().toStdString(), "en");
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    EXPECT_EQ(requests.first().toStdString(), "GET /api/interviews/interview-7");
}

TEST_F(ViewModelTest, ChatFollowUpButtonsAndNextQuestionClearsTranscript) {
    serve([](const Request& request) {
        const nlohmann::json reqBody = nlohmann::json::parse(request.body.toStdString());
        const std::string action = reqBody.contains("action") ? reqBody.at("action").get<std::string>() : "";
        models::SendMessageResponse resp;
        if (action == "explain_reference") {
            resp.message = "Reference explanation.";
            resp.questionCount = 1;
            resp.awaitingNextAction = true;
            resp.suggestedActions = {"explain_answer", "next_question"};
        } else if (action == "next_question") {
            resp.message = "Second question from DB.";
            resp.questionCount = 2;
            resp.awaitingNextAction = false;
        } else {
            resp.message = "Оцінка: 87/100";
            resp.questionCount = 1;
            resp.awaitingNextAction = true;
            resp.suggestedActions = {"explain_reference", "explain_answer", "next_question"};
        }
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-99", "backend", "junior", "uk", "First question", false);

    chat.sendAnswer("My answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_TRUE(chat.awaitingNextAction());
    EXPECT_EQ(chat.suggestedActions().size(), 3);
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    EXPECT_EQ(chat.messagesModel()->rowCount(), 3);

    chat.triggerFollowUpAction("explain_reference");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_TRUE(chat.awaitingNextAction());
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    EXPECT_EQ(chat.messagesModel()->rowCount(), 5);

    chat.triggerFollowUpAction("next_question");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_FALSE(chat.awaitingNextAction());
    EXPECT_TRUE(chat.suggestedActions().isEmpty());
    // One chat = one question: previous question thread cleared to the fresh question only
    ASSERT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_EQ(cell(chat.messagesModel(), 0, MessageListModel::ContentRole).toStdString(), "Second question from DB.");
}

TEST_F(ViewModelTest, ChatANewSessionDiscardsThePreviousTranscript) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.setFallbackReplyDelay(1);
    chat.beginSession("session-a", "frontend", "junior", "en", QString(), true);
    chat.sendAnswer("Answer in the first session");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    chat.beginSession("session-b", "backend", "middle", "en", "Fresh question", true);

    ASSERT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_EQ(cell(chat.messagesModel(), 0, MessageListModel::ContentRole).toStdString(), "Fresh question");
    EXPECT_EQ(chat.candidateAnswersCount(), 0);
    EXPECT_EQ(chat.interviewId().toStdString(), "session-b");
}

TEST_F(ViewModelTest, ChatFollowsTheServerQuestionFlow) {
    serve([](const Request& request) {
        const nlohmann::json body = nlohmann::json::parse(request.body.toStdString());
        const std::string action = body.contains("action") ? body.at("action").get<std::string>() : "";
        const std::string content = body.value("content", "");
        models::SendMessageResponse resp;
        resp.totalQuestions = 5;
        if (action == "next_question") {
            resp.message = "Second question?";
            resp.questionNumber = 2;
            resp.answeredQuestions = 1;
        } else if (content == "I am a frontend developer.") {
            // Intro: a short reaction and the first question, no score.
            resp.message = "Got it.\n\nFirst question?";
            resp.questionNumber = 1;
            resp.answeredQuestions = 0;
        } else {
            resp.message = "Partly right.";
            resp.awaitingNextAction = true;
            resp.lastScore = 64;
            resp.criteriaBreakdown = {{"Accuracy", 70, 0.45}, {"Completeness", 60, 0.25},
                                      {"Terminology", 65, 0.15}, {"Clarity", 55, 0.15}};
            resp.suggestedActions = {"explain_reference", "explain_answer", "next_question"};
            resp.questionNumber = 1;
            resp.answeredQuestions = 1;
        }
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-5", "frontend", "junior", "en", "Hi, tell me about yourself?", false, 5);
    EXPECT_EQ(chat.questionNumber(), 0);
    EXPECT_EQ(chat.totalQuestions(), 5);

    QString lastEmotion;
    QObject::connect(&chat, &ChatViewModel::avatarReactRequested, &chat,
                     [&](const QString& emotion, const QStringList&, const QJsonArray&) { lastEmotion = emotion; });

    chat.sendAnswer("I am a frontend developer.");
    // The interviewer thinks while the server answers.
    EXPECT_EQ(lastEmotion, QString("thinking"));
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(chat.questionNumber(), 1);
    EXPECT_EQ(chat.candidateAnswersCount(), 0); // the intro is not an answer
    EXPECT_EQ(chat.lastScore(), -1);

    chat.sendAnswer("A closure keeps its scope.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    EXPECT_EQ(chat.lastScore(), 64);
    ASSERT_EQ(chat.lastCriteria().size(), 4);
    EXPECT_EQ(chat.lastCriteria().at(0).toMap().value("name").toString(), QString("Accuracy"));
    EXPECT_EQ(chat.lastCriteria().at(3).toMap().value("score").toInt(), 55);

    chat.triggerFollowUpAction("next_question");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(chat.questionNumber(), 2);
    EXPECT_EQ(chat.lastScore(), -1);
    EXPECT_TRUE(chat.lastCriteria().isEmpty());
}

TEST_F(ViewModelTest, ChatFinishActionCompletesWithoutAClosingSpeech) {
    serve([](const Request& request) {
        if (request.path.endsWith("/complete")) {
            models::CompleteInterviewResponse done;
            done.score = 72;
            return jsonResponse(200, done);
        }
        models::SendMessageResponse resp;
        resp.message = "Right.";
        resp.awaitingNextAction = true;
        resp.lastScore = 80;
        resp.suggestedActions = {"explain_answer", "finish"};
        resp.questionNumber = 5;
        resp.totalQuestions = 5;
        resp.answeredQuestions = 5;
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-8", "frontend", "junior", "en", "Last question?", false, 5);
    chat.sendAnswer("Final answer.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    ASSERT_TRUE(chat.hasSuggestedAction("finish"));

    int score = -100;
    QObject::connect(&chat, &ChatViewModel::interviewCompletedWithScore, &chat,
                     [&](const QString&, const QString&, const QString&, int s) { score = s; });
    const int rowsBefore = chat.messagesModel()->rowCount();

    chat.triggerFollowUpAction("finish");
    ASSERT_TRUE(waitUntil([&]() { return score != -100; }));

    EXPECT_EQ(score, 72);
    EXPECT_EQ(chat.messagesModel()->rowCount(), rowsBefore); // nothing said, nothing asked
    EXPECT_EQ(navigation.currentViewIndex(), NavigationViewModel::Report);
    EXPECT_EQ(requests.last().toStdString(), "POST /api/interviews/interview-8/complete");
}

TEST_F(ViewModelTest, ChatStaysInTheRoomWhenSavingTheResultFails) {
    serve([](const Request&) { return jsonResponse(500, {{"message", "database is locked"}}); });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-9", "frontend", "junior", "uk", "Питання?", false, 5);

    bool completed = false;
    QObject::connect(&chat, &ChatViewModel::interviewCompleted, &chat, [&]() { completed = true; });

    chat.completeInterview();
    ASSERT_TRUE(waitUntil([&]() { return !chat.isCompleting(); }));

    EXPECT_FALSE(completed);
    EXPECT_TRUE(chat.hasActiveSession());
    EXPECT_NE(navigation.currentViewIndex(), NavigationViewModel::Report);
    EXPECT_TRUE(chat.errorMessage().contains("database is locked"));
}

TEST_F(ViewModelTest, ChatResumesServerProgressAndButtons) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-3";
        detail.language = models::InterviewLanguage::Uk;
        detail.transcript = {
            {"assistant", "Hi, tell me about yourself?", "2026-12-01T10:00:00Z"},
            {"user", "I am a developer.", "2026-12-01T10:00:10Z"},
            {"assistant", "Got it.", "2026-12-01T10:00:12Z"},
            {"assistant", "First question?", "2026-12-01T10:00:12Z"},
            {"user", "My answer.", "2026-12-01T10:01:00Z"},
            {"assistant", "Partly right.", "2026-12-01T10:01:05Z"},
        };
        detail.questionNumber = 1;
        detail.totalQuestions = 5;
        detail.answeredQuestions = 1;
        detail.awaitingNextAction = true;
        detail.suggestedActions = {"explain_reference", "explain_answer", "next_question"};
        return jsonResponse(200, detail);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.openSession("interview-3");
    ASSERT_TRUE(waitUntil([&]() { return chat.messagesModel()->rowCount() == 6; }));

    // Two user messages, but only one of them answered a question.
    EXPECT_EQ(chat.candidateAnswersCount(), 1);
    EXPECT_EQ(chat.questionNumber(), 1);
    EXPECT_EQ(chat.totalQuestions(), 5);
    EXPECT_TRUE(chat.awaitingNextAction());
    EXPECT_EQ(chat.suggestedActions().size(), 3);
}

TEST_F(ViewModelTest, ChatWithoutServerProgressKeepsCountingItself) {
    // The demo API sends no progress: the chat counts answers as before.
    serve([](const Request&) {
        models::SendMessageResponse resp;
        resp.message = "Next question?";
        resp.questionCount = 2;
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-4", "frontend", "junior", "en", "First question?", false);
    EXPECT_EQ(chat.questionNumber(), -1);

    chat.sendAnswer("An answer.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    EXPECT_EQ(chat.questionNumber(), -1);
    EXPECT_EQ(chat.totalQuestions(), 5);
    EXPECT_EQ(chat.candidateAnswersCount(), 0); // not scored, so the old rule takes it back
}

// ===========================================================================
// ReportViewModel
// ===========================================================================

TEST_F(ViewModelTest, ReportShowsTheFeedbackOfTheInterview) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-42";
        models::InterviewFeedbackReport feedback;
        feedback.summary = "Solid answers.";
        feedback.score = 73;
        feedback.strengths = {"Clear structure", "Good examples"};
        feedback.weaknesses = {"Shallow on indexes"};
        feedback.recommendations = {{"SQL indexes", "https://use-the-index-luke.com"}};
        feedback.questionScores = {{"Explain ACID", 70, "Missed isolation levels."}};
        detail.feedback = feedback;
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    EXPECT_FALSE(report.hasReport());

    report.load("interview-42");
    EXPECT_TRUE(report.loading());
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    EXPECT_TRUE(report.hasReport());
    EXPECT_FALSE(report.isDemoData());
    EXPECT_FALSE(report.isUnsyncedDraft());
    EXPECT_EQ(report.score(), 73);
    EXPECT_EQ(report.summary().toStdString(), "Solid answers.");
    EXPECT_EQ(report.strengths(), QStringList({"Clear structure", "Good examples"}));
    EXPECT_EQ(report.weaknesses(), QStringList({"Shallow on indexes"}));

    ASSERT_EQ(report.recommendations().size(), 1);
    const QVariantMap recommendation = report.recommendations().first().toMap();
    EXPECT_EQ(recommendation.value("topic").toString().toStdString(), "SQL indexes");
    EXPECT_EQ(recommendation.value("resource").toString().toStdString(), "https://use-the-index-luke.com");

    ASSERT_EQ(report.questionScores().size(), 1);
    const QVariantMap question = report.questionScores().first().toMap();
    EXPECT_EQ(question.value("question").toString().toStdString(), "Explain ACID");
    EXPECT_EQ(question.value("score").toInt(), 70);
    EXPECT_EQ(question.value("comment").toString().toStdString(), "Missed isolation levels.");
}

TEST_F(ViewModelTest, ReportOfALocalDemoSessionNeedsNoBackend) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    ReportViewModel report(interviewService);
    report.load("session-k3x9p0a");

    EXPECT_FALSE(report.loading());
    EXPECT_TRUE(report.hasReport());
    EXPECT_TRUE(report.isDemoData());
    EXPECT_FALSE(report.isUnsyncedDraft());
    EXPECT_EQ(report.score(), demo::report("session-k3x9p0a", "en").score);
    QCoreApplication::processEvents();
    EXPECT_TRUE(requests.isEmpty());
}

TEST_F(ViewModelTest, ReportScoresTheTranscriptWhenTheInterviewHasNoFeedbackYet) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-42";
        detail.direction = models::InterviewDirection::Backend;
        detail.language = models::InterviewLanguage::En;
        detail.transcript = {{"assistant", "Hello. What is an index?", ""}, {"user", "A lookup structure.", ""}};
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    report.load("interview-42");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    EXPECT_TRUE(report.isDemoData());
    EXPECT_TRUE(report.isUnsyncedDraft());
    EXPECT_EQ(report.direction().toStdString(), "backend");
    ASSERT_EQ(report.questionScores().size(), 1);
    EXPECT_EQ(report.questionScores().first().toMap().value("question").toString().toStdString(),
              "What is an index?");
}

TEST_F(ViewModelTest, ReportOfAServerInterviewThatFailsToLoadShowsAnError) {
    serve([](const Request&) { return jsonResponse(500, {{"message", "Database unavailable"}}); });

    ReportViewModel report(interviewService);
    report.load("interview-42");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    // No stand-in numbers for an interview that has its own.
    EXPECT_FALSE(report.hasReport());
    EXPECT_FALSE(report.isDemoData());
    EXPECT_TRUE(report.questionScores().isEmpty());
    EXPECT_TRUE(report.errorMessage().contains("Database unavailable"));
}

TEST_F(ViewModelTest, ReportNamesTheLibraryTopicsThatWentBadly) {
    serve([](const Request&) {
        const auto scored = [](const char* text, int score) {
            models::QuestionScoreItem item;
            item.question = text;
            item.score = score;
            return item;
        };
        models::InterviewDetail detail;
        detail.id = "interview-topics";
        detail.direction = models::InterviewDirection::Frontend;
        models::InterviewFeedbackReport feedback;
        feedback.questionScores = {scored("Що таке CORS і навіщо браузер робить preflight-запит?", 40),
                                   scored("Навіщо React потрібен key при рендері списків?", 90),
                                   scored("Розкажіть про себе.", 30)};
        detail.feedback = feedback;
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    EXPECT_TRUE(report.weakTopics().isEmpty());
    report.load("interview-topics");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    // The strong topic and the question of no known topic are left out.
    ASSERT_EQ(report.weakTopics().size(), 1);
    const QVariantMap topic = report.weakTopics().first().toMap();
    EXPECT_EQ(topic.value("id").toString().toStdString(), "fe-network");
    EXPECT_FALSE(topic.value("titleUk").toString().isEmpty());
    EXPECT_FALSE(topic.value("titleEn").toString().isEmpty());
}

TEST_F(ViewModelTest, ReportOfAnOldInterviewWithCameraData_ShowsNoCamera) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-camera";
        detail.direction = models::InterviewDirection::Frontend;
        detail.level = models::InterviewLevel::Junior;
        detail.createdAt = "2026-11-20T10:00:00Z";
        models::InterviewFeedbackReport feedback;
        feedback.summary = "Solid answers.";
        feedback.score = 70;
        models::QuestionScoreItem q1;
        q1.question = "What does useEffect do?";
        q1.score = 70;
        q1.comment = "Missing the cleanup.";
        q1.criteria = {{"accuracy", 75}, {"completeness", 60}, {"terminology", 70}, {"clarity", 72}};
        feedback.questionScores = {q1};
        detail.feedback = feedback;

        // Saved before the camera was removed: a camera criterion and a camera summary in the JSON.
        nlohmann::json body = detail;
        body["feedback"]["question_scores"][0]["criteria"]["visual"] = 12;
        body["feedback"]["visual_assessment"] = {
            {"overall_score", 12}, {"presence_score", 0}, {"hands_score", 10}, {"lighting_score", 20},
            {"appearance_score", 30}, {"posture_score", 10}, {"emotion_score", 15},
            {"dominant_emotion", "absent"}, {"included_in_score", true}, {"samples_analyzed", 40}};
        return jsonResponse(200, body);
    });

    ReportViewModel report(interviewService);
    report.load("interview-camera");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    ASSERT_TRUE(report.hasReport());
    EXPECT_EQ(report.metaObject()->indexOfProperty("hasVisualAssessment"), -1);
    ASSERT_EQ(report.questionScores().size(), 1);
    const QVariantMap q = report.questionScores().first().toMap();
    EXPECT_TRUE(q.value("hasCriteria").toBool());
    EXPECT_FALSE(q.contains("hasVisual"));
    EXPECT_FALSE(q.contains("visual"));
}

TEST_F(ViewModelTest, ReportTipsPickTheTwoWeakestCriteriaBelow75) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-tips";
        detail.direction = models::InterviewDirection::Backend;
        detail.level = models::InterviewLevel::Junior;
        detail.createdAt = "2026-11-20T10:00:00Z";
        models::InterviewFeedbackReport feedback;
        feedback.summary = "Mixed answers.";
        feedback.score = 68;
        models::QuestionScoreItem q1;
        q1.question = "Q1";
        q1.score = 70;
        q1.criteria = {{"accuracy", 90}, {"completeness", 50}, {"terminology", 70}, {"clarity", 60}};
        models::QuestionScoreItem q2;
        q2.question = "Q2";
        q2.score = 66;
        q2.criteria = {{"accuracy", 80}, {"completeness", 60}, {"terminology", 76}, {"clarity", 70}};
        models::QuestionScoreItem noCriteria;
        noCriteria.question = "Intro";
        noCriteria.score = 80;
        feedback.questionScores = {q1, q2, noCriteria};
        detail.feedback = feedback;
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    report.load("interview-tips");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    // Averages: accuracy 85, completeness 55, terminology 73, clarity 65.
    const QVariantList weak = report.weakCriteria();
    ASSERT_EQ(weak.size(), 2);
    EXPECT_EQ(weak.at(0).toMap().value("key").toString(), QString("completeness"));
    EXPECT_EQ(weak.at(0).toMap().value("score").toInt(), 55);
    EXPECT_EQ(weak.at(1).toMap().value("key").toString(), QString("clarity"));
    EXPECT_EQ(weak.at(1).toMap().value("score").toInt(), 65);
}

TEST_F(ViewModelTest, ReportTipsHaveNoWeakCriteriaWhenAllAre75OrMore) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-strong";
        detail.direction = models::InterviewDirection::Qa;
        detail.level = models::InterviewLevel::Middle;
        detail.createdAt = "2026-11-20T10:00:00Z";
        models::InterviewFeedbackReport feedback;
        feedback.score = 85;
        models::QuestionScoreItem q1;
        q1.question = "Q1";
        q1.score = 85;
        q1.criteria = {{"accuracy", 90}, {"completeness", 75}, {"terminology", 80}, {"clarity", 88}};
        feedback.questionScores = {q1};
        detail.feedback = feedback;
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    report.load("interview-strong");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));
    ASSERT_TRUE(report.hasReport());
    EXPECT_TRUE(report.weakCriteria().isEmpty());
}

TEST_F(ViewModelTest, ReportShowsTimingMetricsAndExportsValidPdf) {
    serve([](const Request&) {
        models::InterviewDetail detail;
        detail.id = "interview-pdf";
        detail.direction = models::InterviewDirection::Qa;
        detail.level = models::InterviewLevel::Junior;
        detail.createdAt = "2026-11-17T03:00:00Z";
        models::InterviewFeedbackReport feedback;
        feedback.summary = "Strong smoke vs regression answer, weak on verification vs validation.";
        feedback.score = 62;
        feedback.averageResponseSeconds = 21;
        feedback.totalDurationSeconds = 64;
        feedback.timingAnalysis = "Consistent 21s average pace with quick 4s skip on first question.";
        feedback.strengths = {"Smoke vs regression testing (88/100)"};
        feedback.weaknesses = {"Verification vs validation (15/100)"};
        feedback.recommendations = {{"Test Pyramid", "https://martinfowler.com/articles/practical-test-pyramid.html"}};
        models::QuestionScoreItem q1;
        q1.question = "Explain smoke vs regression testing";
        q1.score = 88;
        q1.comment = "Accurate and concise.";
        q1.responseSeconds = 28;
        q1.userAnswer = "Smoke verifies build stability; regression checks existing features.";
        q1.criteria = {{"accuracy", 90}, {"completeness", 85}, {"terminology", 88}, {"clarity", 86}};
        feedback.questionScores = {q1};
        detail.feedback = feedback;
        return jsonResponse(200, detail);
    });

    ReportViewModel report(interviewService);
    report.load("interview-pdf");
    ASSERT_TRUE(waitUntil([&]() { return !report.loading(); }));

    ASSERT_TRUE(report.hasReport());
    EXPECT_EQ(report.averageResponseSeconds(), 21);
    EXPECT_EQ(report.totalDurationSeconds(), 64);
    EXPECT_EQ(report.timingAnalysis().toStdString(),
              "Consistent 21s average pace with quick 4s skip on first question.");

    ASSERT_EQ(report.questionScores().size(), 1);
    const QVariantMap q = report.questionScores().first().toMap();
    EXPECT_EQ(q.value("responseSeconds").toInt(), 28);
    EXPECT_TRUE(q.value("hasCriteria").toBool());
    EXPECT_EQ(q.value("accuracy").toInt(), 90);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString outPath = tempDir.filePath("test-report.pdf");
    const QString saved = report.exportPdf(outPath);
    EXPECT_EQ(saved, outPath);

    QFile pdfFile(outPath);
    ASSERT_TRUE(pdfFile.exists());
    ASSERT_TRUE(pdfFile.open(QIODevice::ReadOnly));
    const QByteArray header = pdfFile.read(8);
    EXPECT_TRUE(header.startsWith("%PDF-"));
    EXPECT_GT(pdfFile.size(), 1500);
}

TEST_F(ViewModelTest, PdfExportSpeaksTheInterfaceLanguage) {
    ReportViewModel report(interviewService);

    report.setUiLanguage("uk");
    report.exportPdf();
    EXPECT_EQ(report.exportError().toStdString(), "Немає звіту для експорту.");

    report.setUiLanguage("en");
    report.exportPdf();
    EXPECT_EQ(report.exportError().toStdString(), "No report loaded to export.");
}

TEST_F(ViewModelTest, ReportOfAServerInterviewNeedsTheServer) {
    serve([](const Request&) { return jsonResponse(200, nlohmann::json::object()); });

    ReportViewModel report(interviewService);
    report.setBackendOnlineProbe([]() { return false; });
    report.load("interview-42");

    EXPECT_FALSE(report.loading());
    EXPECT_FALSE(report.hasReport());
    EXPECT_FALSE(report.errorMessage().isEmpty());
    QCoreApplication::processEvents();
    EXPECT_TRUE(requests.isEmpty());

    // A report that loads afterwards clears the error.
    report.load("mock-1");
    EXPECT_TRUE(report.hasReport());
    EXPECT_TRUE(report.errorMessage().isEmpty());
}

TEST_F(ViewModelTest, ReportOfAnOfflineInterviewIsBuiltFromItsTranscript) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.setFallbackReplyDelay(1);
    chat.beginSession("session-pm", "pm", "junior", "uk", QString(), true);
    chat.sendAnswer(QString::fromUtf8("Працюю з беклогом два роки."));
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    chat.completeInterview();

    ReportViewModel report(interviewService);
    report.load("session-pm");

    EXPECT_FALSE(report.loading());
    EXPECT_TRUE(report.isDemoData());
    EXPECT_FALSE(report.isUnsyncedDraft());
    EXPECT_EQ(report.direction().toStdString(), "pm");
    EXPECT_EQ(report.level().toStdString(), "junior");
    ASSERT_EQ(report.questionScores().size(), 1);
    // The interviewer's welcome ends with the question that was answered.
    const QString asked = report.questionScores().first().toMap().value("question").toString();
    EXPECT_TRUE(demo::chatWelcome("pm", "junior", "uk").endsWith(asked));
    // Reported in the interview language, whatever the interface shows.
    const QString summary = report.summary();
    report.setUiLanguage("en");
    EXPECT_EQ(report.summary(), summary);
    QCoreApplication::processEvents();
    EXPECT_TRUE(requests.isEmpty());
}

TEST_F(ViewModelTest, DemoReportScoresDetailedAnswersAboveShortOnes) {
    const std::vector<models::InterviewMessage> transcript = {
        {"assistant", "First question?", ""},
        {"user", "Yes.", ""},
        {"assistant", "Second question?", ""},
        {"user", QString("word ").repeated(60).toStdString(), ""},
    };
    const models::InterviewFeedbackReport result = demo::reportFromTranscript("frontend", transcript, "en");

    ASSERT_EQ(result.questionScores.size(), 2u);
    EXPECT_LT(result.questionScores[0].score, result.questionScores[1].score);
    EXPECT_EQ(result.score, (result.questionScores[0].score + result.questionScores[1].score + 1) / 2);
    EXPECT_EQ(result.weaknesses.size(), 1u);
    EXPECT_EQ(result.strengths.size(), 1u);
    EXPECT_FALSE(result.recommendations.empty());

    const models::InterviewFeedbackReport empty = demo::reportFromTranscript("frontend", {}, "en");
    EXPECT_EQ(empty.score, 0);
    EXPECT_TRUE(empty.questionScores.empty());
}

TEST_F(ViewModelTest, ReportSampleFollowsTheInterfaceLanguage) {
    ReportViewModel report(interviewService);
    report.load("mock-1");
    const QString english = report.summary();

    int reportChanges = 0;
    QObject::connect(&report, &ReportViewModel::reportChanged, &report, [&]() { ++reportChanges; });
    report.setUiLanguage("uk");

    EXPECT_EQ(reportChanges, 1);
    EXPECT_NE(report.summary(), english);
    EXPECT_EQ(report.summary(), QString::fromStdString(demo::report("mock-1", "uk").summary));
}

// ===========================================================================
// AdminViewModel
// ===========================================================================

TEST_F(ViewModelTest, AdminLoadsAPageOfQuestionsAndDerivesThePageCount) {
    serve([](const Request&) {
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend),
                      bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.page = 1;
        page.pageSize = 20;
        page.totalCount = 45;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    EXPECT_FALSE(admin.isDemoData());
    EXPECT_EQ(admin.questionCount(), 2);
    EXPECT_EQ(admin.totalCount(), 45);
    EXPECT_EQ(admin.totalPages(), 3);
    EXPECT_EQ(cell(admin.questions(), 1, QuestionListModel::DirectionRole).toStdString(), "backend");
    EXPECT_EQ(requests.first().toStdString(), "GET /api/admin/questions?page=1&pageSize=20");
}

TEST_F(ViewModelTest, AdminTrackFilterReloadsFromTheFirstPage) {
    serve([](const Request&) {
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.totalCount = 1;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setDirectionFilter("backend");
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    EXPECT_EQ(admin.directionFilter().toStdString(), "backend");
    EXPECT_EQ(admin.page(), 1);
    ASSERT_EQ(requests.size(), 1);
    EXPECT_EQ(requests.first().toStdString(), "GET /api/admin/questions?direction=backend&page=1&pageSize=20");
}

TEST_F(ViewModelTest, AdminShowsFilteredSampleQuestionsWhenTheApiFails) {
    serve([](const Request&) { return jsonResponse(500, {{"message", "boom"}}); });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));
    EXPECT_TRUE(admin.isDemoData());
    EXPECT_EQ(admin.questionCount(), static_cast<int>(demo::questions("en").size()));

    admin.setDirectionFilter("backend");
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));
    ASSERT_EQ(admin.questionCount(), 1);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::DirectionRole).toStdString(), "backend");

    admin.setDirectionFilter("qa");
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));
    EXPECT_EQ(admin.questionCount(), 0);
}

TEST_F(ViewModelTest, AdminCreatedQuestionAppearsFirstInTheList) {
    nlohmann::json sentBody;
    serve([&sentBody](const Request& request) {
        if (request.method == "POST") {
            sentBody = nlohmann::json::parse(request.body.toStdString(), nullptr, false);
            models::QuestionBankItem created = bankQuestion("q-server", models::InterviewDirection::DevOps);
            created.topic = "Containers";
            return jsonResponse(201, created);
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend)};
        page.totalCount = 1;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    int created = 0;
    QObject::connect(&admin, &AdminViewModel::questionCreated, &admin, [&]() { ++created; });
    admin.createQuestion("devops", "middle", "  Containers  ", "  Why multi-stage builds?  ");
    EXPECT_TRUE(admin.isSubmitting());
    ASSERT_TRUE(waitUntil([&]() { return created == 1; }));

    EXPECT_FALSE(admin.isSubmitting());
    ASSERT_EQ(admin.questionCount(), 2);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).toStdString(), "q-server");
    EXPECT_EQ(sentBody.value("direction", ""), "devops");
    EXPECT_EQ(sentBody.value("level", ""), "middle");
    EXPECT_EQ(sentBody.value("stage", ""), "hard_skills");
    EXPECT_EQ(sentBody.value("topic", ""), "Containers");
    EXPECT_EQ(sentBody.value("questionText", ""), "Why multi-stage builds?");
}

TEST_F(ViewModelTest, AdminKeepsANewQuestionLocallyWhenSavingFails) {
    serve([](const Request& request) {
        if (request.method == "POST") {
            return jsonResponse(500, {{"message", "boom"}});
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.totalCount = 0;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    int created = 0;
    QObject::connect(&admin, &AdminViewModel::questionCreated, &admin, [&]() { ++created; });
    admin.createQuestion("qa", "junior", "Test design", "What is boundary value analysis?");
    ASSERT_TRUE(waitUntil([&]() { return created == 1; }));

    ASSERT_EQ(admin.questionCount(), 1);
    EXPECT_TRUE(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).startsWith("q-"));
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::TopicRole).toStdString(), "Test design");
    EXPECT_TRUE(admin.questions()->data(admin.questions()->index(0, 0), QuestionListModel::IsActiveRole).toBool());
}

TEST_F(ViewModelTest, AdminRejectsQuestionsWithoutTopicOrText) {
    AdminViewModel admin(adminService, authService);
    int created = 0;
    QObject::connect(&admin, &AdminViewModel::questionCreated, &admin, [&]() { ++created; });

    admin.createQuestion("qa", "junior", "   ", "Some text");
    admin.createQuestion("qa", "junior", "Topic", "");

    EXPECT_EQ(created, 0);
    EXPECT_EQ(admin.questionCount(), 0);
    EXPECT_FALSE(admin.isSubmitting());
}

TEST_F(ViewModelTest, AdminDeleteRemovesTheRowAndTellsTheServerAfterTheUndoWindow) {
    serve([](const Request& request) {
        if (request.method == "DELETE") {
            return jsonResponse(200, nlohmann::json::object());
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend),
                      bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.totalCount = 2;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setUndoWindow(150);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    QString deletedTopic;
    QObject::connect(&admin, &AdminViewModel::questionDeleted, &admin,
                     [&](const QString& topic) { deletedTopic = topic; });
    admin.deleteQuestion("q-1");
    ASSERT_EQ(admin.questionCount(), 1);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).toStdString(), "q-2");
    EXPECT_EQ(deletedTopic.toStdString(), "Topic q-1");
    EXPECT_FALSE(requests.contains("DELETE /api/admin/questions/q-1"));
    ASSERT_TRUE(waitUntil([&]() { return requests.contains("DELETE /api/admin/questions/q-1"); }));
    EXPECT_EQ(admin.questionCount(), 1);
}

TEST_F(ViewModelTest, AdminUndoPutsTheQuestionBackWithoutTellingTheServer) {
    serve([](const Request& request) {
        if (request.method == "DELETE") {
            return jsonResponse(200, nlohmann::json::object());
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend),
                      bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.totalCount = 2;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setUndoWindow(100);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    admin.deleteQuestion("q-1");
    EXPECT_EQ(admin.totalCount(), 1);
    admin.undoDelete();

    ASSERT_EQ(admin.questionCount(), 2);
    EXPECT_EQ(admin.totalCount(), 2);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).toStdString(), "q-1");
    // Well past the undo window, nothing was sent.
    EXPECT_FALSE(waitUntil([&]() { return requests.contains("DELETE /api/admin/questions/q-1"); }, 400));
}

TEST_F(ViewModelTest, AdminDeleteRefusedByTheServerBringsTheRowBack) {
    serve([](const Request& request) {
        if (request.method == "DELETE") {
            return jsonResponse(409, {{"message", "Question is used by an active interview"}});
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend),
                      bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.totalCount = 2;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setUndoWindow(10);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    QString failedTopic;
    QString failedReason;
    QObject::connect(&admin, &AdminViewModel::questionDeleteFailed, &admin,
                     [&](const QString& topic, const QString& reason) {
                         failedTopic = topic;
                         failedReason = reason;
                     });
    admin.deleteQuestion("q-1");
    ASSERT_EQ(admin.questionCount(), 1);
    ASSERT_TRUE(waitUntil([&]() { return !failedTopic.isEmpty(); }));

    EXPECT_EQ(failedTopic.toStdString(), "Topic q-1");
    EXPECT_EQ(failedReason.toStdString(), "Question is used by an active interview");
    ASSERT_EQ(admin.questionCount(), 2);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).toStdString(), "q-1");
}

TEST_F(ViewModelTest, AdminSecondDeleteSendsTheFirstOneAtOnce) {
    serve([](const Request& request) {
        if (request.method == "DELETE") {
            return jsonResponse(200, nlohmann::json::object());
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend),
                      bankQuestion("q-2", models::InterviewDirection::Backend)};
        page.totalCount = 2;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setUndoWindow(60000);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    admin.deleteQuestion("q-1");
    admin.deleteQuestion("q-2");
    EXPECT_EQ(admin.questionCount(), 0);
    ASSERT_TRUE(waitUntil([&]() { return requests.contains("DELETE /api/admin/questions/q-1"); }));
    EXPECT_FALSE(requests.contains("DELETE /api/admin/questions/q-2"));

    // Undo now only concerns the last one.
    admin.undoDelete();
    ASSERT_EQ(admin.questionCount(), 1);
    EXPECT_EQ(cell(admin.questions(), 0, QuestionListModel::QuestionIdRole).toStdString(), "q-2");
}

TEST_F(ViewModelTest, AdminSendsAWaitingDeleteAtOnceWhenAskedBeforeClosing) {
    serve([](const Request& request) {
        if (request.method == "DELETE") {
            return jsonResponse(200, nlohmann::json::object());
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend)};
        page.totalCount = 1;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.setUndoWindow(60000);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    // Nothing waiting: the window can close straight away.
    EXPECT_FALSE(admin.sendPendingDeletes());

    int settled = 0;
    QObject::connect(&admin, &AdminViewModel::deletesSettled, &admin, [&]() { ++settled; });
    admin.deleteQuestion("q-1");
    EXPECT_TRUE(admin.sendPendingDeletes());
    ASSERT_TRUE(waitUntil([&]() { return settled == 1; }));
    EXPECT_TRUE(requests.contains("DELETE /api/admin/questions/q-1"));
    EXPECT_FALSE(admin.sendPendingDeletes());
}

TEST_F(ViewModelTest, AdminActiveSwitchIsRevertedWhenTheServerRefuses) {
    serve([](const Request& request) {
        if (request.method == "PUT") {
            return jsonResponse(400, {{"message", "Question is used by an active interview"}});
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend)};
        page.totalCount = 1;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    const auto isActive = [&]() {
        return admin.questions()->data(admin.questions()->index(0, 0), QuestionListModel::IsActiveRole).toBool();
    };

    admin.setQuestionActive("q-1", false);
    EXPECT_FALSE(isActive()); // switched optimistically
    ASSERT_TRUE(waitUntil([&]() { return !admin.errorMessage().isEmpty(); }));

    EXPECT_TRUE(isActive());
    EXPECT_EQ(admin.errorMessage().toStdString(), "Question is used by an active interview");
    EXPECT_TRUE(requests.contains("PUT /api/admin/questions/q-1"));
}

TEST_F(ViewModelTest, AdminActiveSwitchSendsOnlyTheChangedField) {
    nlohmann::json sentBody;
    serve([&sentBody](const Request& request) {
        if (request.method == "PUT") {
            sentBody = nlohmann::json::parse(request.body.toStdString(), nullptr, false);
            models::QuestionBankItem updated = bankQuestion("q-1", models::InterviewDirection::Frontend);
            updated.isActive = false;
            return jsonResponse(200, updated);
        }
        models::PagedResult<models::QuestionBankItem> page;
        page.items = {bankQuestion("q-1", models::InterviewDirection::Frontend)};
        page.totalCount = 1;
        return jsonResponse(200, page);
    });

    AdminViewModel admin(adminService, authService);
    admin.refresh();
    ASSERT_TRUE(waitUntil([&]() { return !admin.loading(); }));

    admin.setQuestionActive("q-1", false);
    ASSERT_TRUE(waitUntil([&]() { return !sentBody.is_null(); }));

    EXPECT_EQ(sentBody.size(), 1u);
    EXPECT_EQ(sentBody.value("isActive", true), false);
    EXPECT_TRUE(admin.errorMessage().isEmpty());
}

// ===========================================================================
// BackendStatusViewModel
// ===========================================================================

TEST_F(ViewModelTest, BackendStatusFollowsTheHealthCheck) {
    serve([](const Request&) { return jsonResponse(200, {{"status", "ok"}}); });

    BackendStatusViewModel status(client);
    ASSERT_TRUE(waitUntil([&]() { return requests.contains("GET /api/health/ping"); }));
    EXPECT_FALSE(status.isOffline());

    int statusChanges = 0;
    QObject::connect(&status, &BackendStatusViewModel::statusChanged, &status, [&]() { ++statusChanges; });

    takeBackendDown();
    status.checkHealth();
    EXPECT_TRUE(status.isChecking());
    ASSERT_TRUE(waitUntil([&]() { return status.isOffline(); }, 20000));
    EXPECT_EQ(statusChanges, 1);
    EXPECT_FALSE(status.isChecking());
}

TEST_F(ViewModelTest, BackendStatusReportsLocalModelMissingAndReady) {
    bool downloaded = false;
    bool downloadTriggered = false;
    serve([&](const Request& req) {
        if (req.path == "/api/health/local-model") {
            return jsonResponse(200, {
                {"aiProvider", "Ollama"},
                {"model", "gemma4:e4b"},
                {"required", true},
                {"ollamaInstalled", true},
                {"ollamaRunning", true},
                {"modelDownloaded", downloaded},
                {"isDownloading", false},
                {"downloadProgress", downloaded ? 100 : 0},
                {"statusText", downloaded ? "Ready" : "Model not downloaded"},
                {"error", ""}
            });
        }
        if (req.path == "/api/health/local-model/download") {
            downloadTriggered = true;
            downloaded = true;
            return jsonResponse(202, {
                {"model", "gemma4:e4b"},
                {"required", true},
                {"modelDownloaded", true},
                {"isDownloading", false},
                {"downloadProgress", 100},
                {"statusText", "Ready"},
                {"error", ""}
            });
        }
        return jsonResponse(200, {{"status", "healthy"}});
    });

    BackendStatusViewModel status(client);
    status.refreshLocalModelStatus();
    ASSERT_TRUE(waitUntil([&]() { return status.localModelChecked(); }));
    EXPECT_FALSE(status.localModelReady());
    EXPECT_EQ(status.localModelName().toStdString(), "gemma4:e4b");

    status.downloadLocalModel();
    ASSERT_TRUE(waitUntil([&]() { return status.localModelReady(); }));
    EXPECT_TRUE(downloadTriggered);
    EXPECT_EQ(status.modelDownloadProgress(), 100);
}

TEST_F(ViewModelTest, RemoteVersionComparisonDetectsOnlyNewerVersions) {
    EXPECT_TRUE(BackendStatusViewModel::isRemoteVersionNewer("1.0.22", "1.0.0"));
    EXPECT_TRUE(BackendStatusViewModel::isRemoteVersionNewer("v1.0.23", "1.0.22"));
    EXPECT_TRUE(BackendStatusViewModel::isRemoteVersionNewer("1.1.0", "1.0.99"));
    EXPECT_TRUE(BackendStatusViewModel::isRemoteVersionNewer("2.0.0", "1.9.9"));
    EXPECT_FALSE(BackendStatusViewModel::isRemoteVersionNewer("1.0.22", "1.0.22"));
    EXPECT_FALSE(BackendStatusViewModel::isRemoteVersionNewer("1.0.21", "1.0.22"));
    EXPECT_FALSE(BackendStatusViewModel::isRemoteVersionNewer("", "1.0.22"));
}

// ===========================================================================
// SettingsViewModel
// ===========================================================================

TEST_F(ViewModelTest, AccountIsEmptyWithoutASignedInUser) {
    SettingsViewModel account(authService);

    EXPECT_TRUE(account.isGuest());
    EXPECT_TRUE(account.displayName().isEmpty());
    EXPECT_TRUE(account.email().isEmpty());
    EXPECT_EQ(account.role().toStdString(), "user");
    EXPECT_FALSE(account.isDemoAccount());
    EXPECT_FALSE(config->onlineMode());
    EXPECT_FALSE(config->authEnabled());
    EXPECT_FALSE(config->registrationEnabled());
    EXPECT_FALSE(config->googleAuthEnabled());

    // UI language and AI model language are independent.
    account.setUiLanguage(QStringLiteral("en"));
    account.setModelLanguage(QStringLiteral("uk"));
    EXPECT_EQ(account.uiLanguage().toStdString(), "en");
    EXPECT_EQ(account.modelLanguage().toStdString(), "uk");
    account.setUiLanguage(QStringLiteral("uk"));
    account.setModelLanguage(QStringLiteral("en"));
    EXPECT_EQ(account.uiLanguage().toStdString(), "uk");
    EXPECT_EQ(account.modelLanguage().toStdString(), "en");
}

TEST_F(ViewModelTest, AccountFollowsTheSignedInUser) {
    SettingsViewModel account(authService);
    int profileChanges = 0;
    QObject::connect(&account, &SettingsViewModel::profileChanged, &account, [&]() { ++profileChanges; });

    authService->mockLogin(models::UserRole::User);

    EXPECT_EQ(profileChanges, 1);
    EXPECT_EQ(account.displayName().toStdString(), "Demo candidate");
    EXPECT_EQ(account.email().toStdString(), "candidate@devdialogue.local");
    EXPECT_EQ(account.role().toStdString(), "user");
    EXPECT_TRUE(account.isDemoAccount());
    EXPECT_TRUE(account.avatarUrl().isEmpty());

    authService->logout();
    EXPECT_EQ(profileChanges, 2);
    EXPECT_TRUE(account.displayName().isEmpty());
    EXPECT_FALSE(account.isDemoAccount());
}

TEST_F(ViewModelTest, AccountUsesTheEmailNameWhenThereIsNoFullName) {
    serve([](const Request& request) {
        if (request.path.startsWith("/auth/v1/token")) {
            return jsonResponse(200, {{"access_token", "jwt"}, {"refresh_token", "refresh"}});
        }
        return jsonResponse(200, {{"id", "u-42"}, {"email", "dev.user@example.com"}, {"fullName", nullptr},
                                  {"avatarUrl", "https://example.com/a.png"}, {"role", "admin"}});
    });

    SettingsViewModel account(authService);
    bool done = false;
    authService->loginWithEmail("dev.user@example.com", "secret123", [&](bool, const QString&) { done = true; });
    ASSERT_TRUE(waitUntil([&]() { return done; }));

    EXPECT_EQ(account.displayName().toStdString(), "dev.user");
    EXPECT_EQ(account.role().toStdString(), "admin");
    EXPECT_EQ(account.avatarUrl().toStdString(), "https://example.com/a.png");
    EXPECT_FALSE(account.isDemoAccount());
}

// ===========================================================================
// ChatViewModel session state (sidebar entry and offline badge)
// ===========================================================================

TEST_F(ViewModelTest, ChatSessionIsActiveUntilItIsFinished) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    EXPECT_FALSE(chat.hasActiveSession());

    chat.beginSession("session-local", "frontend", "junior", "en", QString(), true);
    EXPECT_TRUE(chat.hasActiveSession());
    EXPECT_TRUE(chat.isLocalSession());

    chat.completeInterview();
    ASSERT_TRUE(waitUntil([&]() { return !chat.isCompleting(); }));
    EXPECT_FALSE(chat.hasActiveSession());

    // Starting the next interview makes it active again.
    chat.beginSession("interview-2", "backend", "middle", "en", "First question", false);
    EXPECT_TRUE(chat.hasActiveSession());
    EXPECT_FALSE(chat.isLocalSession());
}

TEST_F(ViewModelTest, ChatStaysOnlineAndPreservesDraftWhenTheNetworkDropsMidSession) {
    takeBackendDown();

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-42", "frontend", "junior", "en", "First question", false);
    int sessionChanges = 0;
    QObject::connect(&chat, &ChatViewModel::sessionChanged, &chat, [&]() { ++sessionChanges; });

    chat.sendAnswer("My answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }, 20000));

    EXPECT_FALSE(chat.isLocalSession());
    EXPECT_EQ(sessionChanges, 0);
    EXPECT_EQ(chat.messagesModel()->rowCount(), 1);
    EXPECT_TRUE(chat.hasPendingRetryMessage());
    EXPECT_EQ(chat.lastUnsentAnswer().toStdString(), "My answer");
    EXPECT_FALSE(chat.errorMessage().isEmpty());
}

TEST_F(ViewModelTest, ChatAvatarControlsEmitSignalsAndSyncState) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);

    chat.setAvatarVolume(1.5);
    EXPECT_DOUBLE_EQ(chat.avatarVolume(), 1.0);
    chat.setAvatarVolume(-0.2);
    EXPECT_DOUBLE_EQ(chat.avatarVolume(), 0.0);

    EXPECT_TRUE(chat.avatarMuted());
    chat.toggleAvatarMute();
    EXPECT_FALSE(chat.avatarMuted());
    chat.setAvatarMuted(true);
    EXPECT_TRUE(chat.avatarMuted());

    chat.setAvatarVoice("en-US-AvaNeural");
    EXPECT_EQ(chat.avatarVoice(), QString("en-US-AvaNeural"));
    chat.setAvatarGender("Female");
    EXPECT_EQ(chat.avatarGender(), QString("Female"));
    chat.setAvatarPreset("cyber");
    EXPECT_EQ(chat.avatarPreset(), QString("cyber"));

    chat.toggleAccessory("Glasses");
    chat.toggleAccessory("Tie");
    chat.setAccessoryVisible("Hat", true);
    EXPECT_TRUE(chat.glassesVisible());
    EXPECT_TRUE(chat.tieVisible());
    EXPECT_TRUE(chat.hatVisible());
    EXPECT_FALSE(chat.hornsVisible());
    EXPECT_FALSE(chat.haloVisible());

    QString lastReactEmotion;
    QStringList lastSeq;
    QObject::connect(&chat, &ChatViewModel::avatarReactRequested, &chat,
                     [&](const QString& emo, const QStringList& seq, const QJsonArray&) {
                         lastReactEmotion = emo;
                         lastSeq = seq;
                     });
    chat.triggerTestEmotion("wink");
    EXPECT_EQ(chat.avatarEmotion(), QString("wink"));
    EXPECT_EQ(lastReactEmotion, QString("wink"));
    EXPECT_EQ(lastSeq, (QStringList{QStringLiteral("Wink")}));

    int stops = 0;
    QObject::connect(&chat, &ChatViewModel::avatarSpeechStopRequested, &chat, [&]() { ++stops; });
    chat.stopAvatarSpeech();
    EXPECT_EQ(stops, 1);

    EXPECT_GE(chat.availableVoices().size(), 10);
    EXPECT_GE(chat.availablePresets().size(), 6);
    EXPECT_GE(chat.availableSoundEffects().size(), 5);

    EXPECT_EQ(chat.avatarOutputMode(), QString("voice"));
    chat.toggleAvatarOutputMode();
    EXPECT_EQ(chat.avatarOutputMode(), QString("sound"));
    chat.setAvatarSoundEffect("dialogue_blip_synth.wav");
    EXPECT_EQ(chat.avatarSoundEffect(), QString("dialogue_blip_synth.wav"));
    chat.toggleAvatarOutputMode();
    EXPECT_EQ(chat.avatarOutputMode(), QString("voice"));
}

TEST_F(ViewModelTest, ChatAppliesBackendAvatarEmotionAndUiCommands) {
    serve([](const Request&) {
        models::SendMessageResponse resp;
        resp.message = "Чудова відповідь!";
        resp.questionCount = 2;
        resp.isCompleted = false;
        resp.awaitingNextAction = true;
        resp.lastScore = 91;
        resp.suggestedActions = {"explain_reference", "next_question"};
        resp.emotion = "smile";
        resp.actionsSequence = {"Smile", "Wink"};
        resp.uiCommands = {
            models::AvatarUiCommand{"accessory_on", "Glasses"},
            models::AvatarUiCommand{"set_gender", "Female"}
        };
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-77", "frontend", "junior", "uk", "Поясніть замикання?", false);

    QString spokenText;
    QString spokenEmotion;
    QStringList spokenSeq;
    QJsonArray spokenUi;
    QObject::connect(&chat, &ChatViewModel::avatarSpeakRequested, &chat,
                     [&](const QString& text, const QString& emo, const QStringList& seq, const QJsonArray& ui) {
                         spokenText = text;
                         spokenEmotion = emo;
                         spokenSeq = seq;
                         spokenUi = ui;
                     });

    chat.sendAnswer("Замикання зберігає доступ до лексичного оточення.");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy() && !spokenText.isEmpty(); }));

    EXPECT_EQ(spokenEmotion, QString("smile"));
    EXPECT_EQ(spokenSeq, (QStringList{"Smile", "Wink"}));
    EXPECT_EQ(spokenUi.size(), 2);
    EXPECT_TRUE(chat.glassesVisible());
    EXPECT_EQ(chat.avatarGender(), QString("Female"));
}

TEST_F(ViewModelTest, ChatSpeechLeavesCodeBlocksInTheChatOnly) {
    const QString message = QStringLiteral(
        "useEffect запускає код після рендеру.\n\n"
        "```js\nuseEffect(() => {\n  return () => clearInterval(id);\n}, []);\n```\n\n"
        "Часта помилка — **забути** `cleanup`.");

    EXPECT_EQ(ChatViewModel::speechText(message),
              QString("useEffect запускає код після рендеру. Часта помилка — забути cleanup."));
    // A block cut off midway is not read out either.
    EXPECT_EQ(ChatViewModel::speechText(QStringLiteral("Ось приклад.\n```js\nconst x = 1;")),
              QString("Ось приклад."));
    EXPECT_EQ(ChatViewModel::speechText(QStringLiteral("```\nlet a = 1;\n```")), QString());
}

TEST_F(ViewModelTest, LongRepliesAreSpokenByTwoOrThreeWholeSentences) {
    // Three short sentences fit; the fourth stays in the chat.
    EXPECT_EQ(ChatViewModel::spokenPart(QStringLiteral(
                  "Неконтрольований компонент зберігає значення в DOM. Його читають через ref.current.value. Третє речення. Четверте.")),
              QString("Неконтрольований компонент зберігає значення в DOM. Його читають через ref.current.value. Третє речення."));

    // A third sentence that goes over 300 characters is left out whole, never cut in the middle.
    const QString first = QStringLiteral("Ви визначили важливість оцінки бізнес-втрат та встановлення RPO/RTO.");
    const QString second = QStringLiteral("Однак, вам варто було б розширити цю відповідь і сказати, хто вмикає резервний регіон.");
    const QString third = QStringLiteral(
        "Я чекав від вас більш конкретного обговорення того, як саме ви плануєте маршрутизувати трафік у разі відмови "
        "основного регіону, і які інструменти для цього візьмете.");
    EXPECT_EQ(ChatViewModel::spokenPart(first + " " + second + " " + third), first + " " + second);

    // Two sentences are said even when they are long, so the thought is complete.
    const QString longOne = QStringLiteral("Слово ").repeated(40).trimmed() + ".";
    EXPECT_EQ(ChatViewModel::spokenPart(longOne + " " + longOne + " Кінець."), longOne + " " + longOne);

    // Dots inside words, numbers, operators and abbreviations do not end a sentence.
    EXPECT_EQ(ChatViewModel::spokenPart(QStringLiteral(
                  "У React.js 18.2 є хуки, напр. Suspense, стан і т. д. в одному місці. Оператор ?. Array не змінює. Третє. Четверте.")),
              QString("У React.js 18.2 є хуки, напр. Suspense, стан і т. д. в одному місці. Оператор ?. Array не змінює. Третє."));
    // List numbers are not sentences.
    EXPECT_EQ(ChatViewModel::spokenPart(QStringLiteral("Є три кроки. 1. Рендер. 2. Коміт. 3. Ефекти.")),
              QString("Є три кроки. 1. Рендер. 2. Коміт."));

    // A short reply is spoken whole.
    EXPECT_EQ(ChatViewModel::spokenPart(QStringLiteral("Бал 72. Бракує прикладу з кодом!")),
              QString("Бал 72. Бракує прикладу з кодом!"));
    EXPECT_EQ(ChatViewModel::spokenPart(QStringLiteral("Одне речення без крапки")),
              QString("Одне речення без крапки"));
    EXPECT_EQ(ChatViewModel::spokenPart(QString()), QString());
}

TEST_F(ViewModelTest, ReferenceAndScoreExplanationAreSpokenShort_TheChatKeepsTheFullText) {
    const std::string reference =
        "Неконтрольований компонент зберігає значення в самому DOM.\n\n"
        "```jsx\nconst v = inputRef.current.value;\n```\n\n"
        "Обирайте його для простих форм, а контрольований — коли треба перевіряти ввід.";
    serve([reference](const Request& request) {
        const nlohmann::json reqBody = nlohmann::json::parse(request.body.toStdString());
        const std::string action = reqBody.contains("action") ? reqBody.at("action").get<std::string>() : "";
        models::SendMessageResponse resp;
        resp.questionCount = 1;
        resp.awaitingNextAction = true;
        if (action == "explain_reference") {
            resp.message = reference;
            resp.suggestedActions = {"explain_answer", "next_question"};
        } else if (action == "explain_answer") {
            resp.message = "Бал 72. Бракує прикладу з кодом. Решта відповіді точна.";
            resp.suggestedActions = {"next_question"};
        } else {
            resp.message = "Бракує того, як читати значення поля. Решта правильна.";
            resp.suggestedActions = {"explain_reference", "explain_answer", "next_question"};
        }
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-77", "frontend", "junior", "uk", "First question", false);
    QStringList spoken;
    QObject::connect(&chat, &ChatViewModel::avatarSpeakRequested,
                     [&](const QString& text, const QString&, const QStringList&, const QJsonArray&) { spoken.append(text); });

    chat.sendAnswer("My answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    chat.triggerFollowUpAction("explain_reference");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    chat.triggerFollowUpAction("explain_answer");
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));

    ASSERT_GE(spoken.size(), 3);
    // A reaction is short already and is spoken whole.
    EXPECT_EQ(spoken.at(spoken.size() - 3), QString("Бракує того, як читати значення поля. Решта правильна."));
    EXPECT_EQ(spoken.at(spoken.size() - 2),
              QString("Неконтрольований компонент зберігає значення в самому DOM. "
                      "Обирайте його для простих форм, а контрольований — коли треба перевіряти ввід."));
    EXPECT_EQ(spoken.last(), QString("Бал 72. Бракує прикладу з кодом. Решта відповіді точна."));
    // The chat keeps the whole reference, code included.
    const int rows = chat.messagesModel()->rowCount();
    EXPECT_TRUE(cell(chat.messagesModel(), rows - 3, MessageListModel::ContentRole).contains("inputRef.current.value"));
}

TEST_F(ViewModelTest, DictationFillsTheInputAndSendsNothing) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("session-local", "frontend", "junior", "uk", QString(), true);
    const int rowsBefore = chat.messagesModel()->rowCount();

    EXPECT_EQ(chat.handleDictation(QStringLiteral("  Хук запускає ефект після рендеру. ")),
              QStringLiteral("Хук запускає ефект після рендеру."));
    EXPECT_EQ(chat.messagesModel()->rowCount(), rowsBefore);
    EXPECT_EQ(chat.candidateAnswersCount(), 0);

    EXPECT_EQ(chat.handleDictation(QStringLiteral("Yeah, um.")), QString());
    EXPECT_FALSE(chat.voiceNotice().isEmpty());
    EXPECT_EQ(chat.messagesModel()->rowCount(), rowsBefore);
}

TEST_F(ViewModelTest, VoiceFillerAndNoiseAreNotSpeech) {
    for (const char* noise : {"", "  ", "...", "Е.", "е-е", "Еее, мм…", "Ну, е.", "Гм", "uh", "Um, hmm.", "Мм-м",
                              "Yeah, um.", "Okay.", "OK, uh", "Ну, так.", "Так", "Ага, гм"}) {
        EXPECT_TRUE(ChatViewModel::isFillerSpeech(QString::fromUtf8(noise))) << noise;
    }
    for (const char* words : {"Не знаю", "далі", "useEffect", "Е-е, хук запускає ефект після рендеру",
                              "Так, стан живе в React", "Yeah, um, the hook runs after render", "I don't know"}) {
        EXPECT_FALSE(ChatViewModel::isFillerSpeech(QString::fromUtf8(words))) << words;
    }
}

TEST_F(ViewModelTest, VoiceCommandsAreMatchedOnlyByTheirWords) {
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Далі, будь ласка")), QString("next_question"));
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Наступне питання")), QString("next_question"));
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Next question")), QString("next_question"));
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Покажи еталон")), QString("explain_reference"));
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Поясни мій бал")), QString("explain_answer"));
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Завершити співбесіду")), QString("finish"));
    // Anything else is not a command: no default action.
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("е-е")), QString());
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Ну, я думаю, що це про стан")), QString());
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Не знаю")), QString());
    // «далі» inside a spoken answer is not a command.
    EXPECT_EQ(ChatViewModel::voiceCommand(QStringLiteral("Компонент рендериться, а далі запускається ефект і прибирання")),
              QString());
}

TEST_F(ViewModelTest, VoiceNoiseAfterAnAnswer_DoesNotMoveToTheNextQuestion) {
    QStringList actionsSent;
    serve([&actionsSent](const Request& request) {
        const nlohmann::json reqBody = nlohmann::json::parse(request.body.toStdString());
        const std::string action = reqBody.contains("action") ? reqBody.at("action").get<std::string>() : "";
        actionsSent.append(QString::fromStdString(action.empty() ? std::string("answer") : action));
        models::SendMessageResponse resp;
        resp.questionCount = 1;
        if (action == "next_question") {
            resp.message = "Second question.";
            resp.awaitingNextAction = false;
        } else {
            resp.message = "Бракує прикладу.";
            resp.awaitingNextAction = true;
            resp.suggestedActions = {"explain_reference", "explain_answer", "next_question"};
        }
        return jsonResponse(200, resp);
    });

    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-voice", "frontend", "junior", "uk", "First question", false);
    // Before a score there are no actions, so no buttons and no hint in the subtitles.
    EXPECT_TRUE(chat.voiceCommandWords().isEmpty());

    // Noise instead of an answer is not sent at all.
    EXPECT_EQ(chat.handleVoiceInput(QStringLiteral("Е-е.")), QString());
    EXPECT_TRUE(actionsSent.isEmpty());
    EXPECT_FALSE(chat.voiceNotice().isEmpty());

    EXPECT_EQ(chat.handleVoiceInput(QStringLiteral("Хук запускає ефект після рендеру")), QString());
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    ASSERT_TRUE(chat.awaitingNextAction());
    EXPECT_TRUE(chat.voiceNotice().isEmpty());
    // The hint under the buttons in the subtitles names the same words.
    EXPECT_EQ(chat.voiceCommandWords(), QString::fromUtf8("«далі», «еталон», «поясни бал»"));

    // Noise or unrelated words while the buttons are shown change nothing.
    chat.handleVoiceInput(QStringLiteral("мм"));
    chat.handleVoiceInput(QStringLiteral("Ну, я думаю, що це про стан"));
    QCoreApplication::processEvents();
    EXPECT_EQ(actionsSent, QStringList{"answer"});
    EXPECT_TRUE(chat.awaitingNextAction());
    EXPECT_TRUE(chat.voiceNotice().contains(QString::fromUtf8("далі")));

    // A real command still works.
    chat.handleVoiceInput(QStringLiteral("Далі"));
    ASSERT_TRUE(waitUntil([&]() { return !chat.isBusy(); }));
    EXPECT_EQ(actionsSent, (QStringList{"answer", "next_question"}));
    EXPECT_FALSE(chat.awaitingNextAction());
}

TEST_F(ViewModelTest, MicIsBlockedWhenWindowsDeniesDesktopApps) {
    using devdialogue::services::micConsentAllows;
    EXPECT_TRUE(micConsentAllows("Allow", "Allow", "Allow"));
    EXPECT_TRUE(micConsentAllows("", "", ""));
    // "Let desktop apps access your microphone" off: this app cannot record.
    EXPECT_FALSE(micConsentAllows("Allow", "Deny", "Allow"));
    EXPECT_FALSE(micConsentAllows("Deny", "Allow", "Allow"));
    EXPECT_FALSE(micConsentAllows("Allow", "", "deny"));
}

TEST_F(ViewModelTest, VoiceProblemsAreShownToTheCandidate) {
    NavigationViewModel navigation;
    ChatViewModel chat(interviewService, &navigation);
    chat.beginSession("interview-voice-2", "frontend", "junior", "uk", "First question", false);

    chat.showVoiceNotice(QStringLiteral("no_speech"));
    EXPECT_FALSE(chat.voiceNotice().isEmpty());
    const QString noSpeech = chat.voiceNotice();
    chat.showVoiceNotice(QStringLiteral("error"));
    EXPECT_NE(chat.voiceNotice(), noSpeech);
    EXPECT_FALSE(chat.voiceNotice().isEmpty());
}

TEST_F(ViewModelTest, BackendHardwareRecommenderSelectsAppropriateModelTier) {
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(8, 0), QString("qwen2.5:1.5b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(6, 2), QString("qwen2.5:1.5b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(12, 0), QString("gemma3:4b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(8, 4), QString("gemma3:4b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(16, 4), QString("gemma3:4b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(16, 8), QString("gemma4:e4b"));
    EXPECT_EQ(BackendStatusViewModel::recommendModelForSpecs(24, 0), QString("gemma4:e4b"));
}

TEST_F(ViewModelTest, BackendStatusReadinessPercentTracksApiLlmAndStt) {
    // API offline, nothing ready yet
    EXPECT_EQ(BackendStatusViewModel::computeReadinessPercent(
        false, true, false, false, 0, false, false, false, false, false, 0, false), 10);

    // API online, LLM warming up, STT on disk but not initialized yet -> must NOT reach 100
    const int warming = BackendStatusViewModel::computeReadinessPercent(
        true, true, true, false, 100, false, true, true, false, false, 100, true);
    EXPECT_GT(warming, 50);
    EXPECT_LT(warming, 100);

    // API online, LLM loaded in context, STT still initializing -> must NOT reach 100
    const int sttInit = BackendStatusViewModel::computeReadinessPercent(
        true, true, true, false, 100, true, false, true, false, false, 100, true);
    EXPECT_GT(sttInit, 75);
    EXPECT_LT(sttInit, 100);

    // API online, LLM loaded in context, STT ready & initialized -> 100%
    EXPECT_EQ(BackendStatusViewModel::computeReadinessPercent(
        true, true, true, false, 100, true, false, true, true, false, 100, false), 100);
}
