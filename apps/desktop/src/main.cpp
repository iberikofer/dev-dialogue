#include <QGuiApplication>
#include <QIcon>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSettings>
#include <memory>

#ifdef _WIN32
#include <windows.h>
#endif

#include "core/AppConfig.hpp"
#include "core/Constants.hpp"
#include "network/ApiClient.hpp"
#include "services/AchievementService.hpp"
#include "services/AdminService.hpp"
#include "services/AuthService.hpp"
#include "services/AvatarWebViewHost.hpp"
#include "services/CloudSyncService.hpp"
#include "services/DemoPreparationService.hpp"
#include "services/InterviewService.hpp"
#include "services/LeaderboardService.hpp"
#include "services/LocalQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"
#include "services/MicrophoneService.hpp"
#include "services/QtKeychainSecureStorage.hpp"
#include "services/StudyPlanService.hpp"
#include "viewmodels/AchievementsViewModel.hpp"
#include "viewmodels/AdminViewModel.hpp"
#include "viewmodels/AnalyticsViewModel.hpp"
#include "viewmodels/AuthViewModel.hpp"
#include "viewmodels/BackendStatusViewModel.hpp"
#include "viewmodels/ChatViewModel.hpp"
#include "viewmodels/CloudSyncViewModel.hpp"
#include "viewmodels/DailyQuestionViewModel.hpp"
#include "viewmodels/DashboardViewModel.hpp"
#include "viewmodels/FormValidator.hpp"
#include "viewmodels/LeaderboardViewModel.hpp"
#include "viewmodels/LibraryViewModel.hpp"
#include "viewmodels/NavigationViewModel.hpp"
#include "viewmodels/NotesViewModel.hpp"
#include "viewmodels/PreparationViewModel.hpp"
#include "viewmodels/ReportViewModel.hpp"
#include "viewmodels/SettingsViewModel.hpp"
#include "viewmodels/SetupViewModel.hpp"
#include "viewmodels/StudyPlanViewModel.hpp"
#include "viewmodels/TrainingViewModel.hpp"

namespace {
QPointer<devdialogue::viewmodels::BackendStatusViewModel> g_consoleBackend;
QMutex g_consoleMutex;

void appMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& msg) {
  QString level = QStringLiteral("info");
  switch (type) {
    case QtDebugMsg:
      return;
    case QtInfoMsg:
      level = QStringLiteral("info");
      break;
    case QtWarningMsg:
      level = QStringLiteral("warn");
      break;
    case QtCriticalMsg:
    case QtFatalMsg:
      level = QStringLiteral("error");
      break;
  }

  const QString source = context.category && *context.category
      ? QString::fromUtf8(context.category)
      : QStringLiteral("Qt");

  QMutexLocker locker(&g_consoleMutex);
  if (g_consoleBackend) {
    QMetaObject::invokeMethod(
        g_consoleBackend.data(),
        [backend = g_consoleBackend, level, source, msg]() {
          if (backend) {
            backend->appendConsoleLog(level, source, msg);
          }
        },
        Qt::QueuedConnection);
  }
}
} // namespace

int main(int argc, char *argv[]) {
  using namespace devdialogue;

  // Apply persisted UI scale before QGuiApplication initializes DPI scaling.
  {
    QSettings preSettings(QStringLiteral("DevDialogue"), QStringLiteral("DevDialogue"));
    const QString scaleMode = preSettings.value(QStringLiteral("app/uiScaleMode"), QStringLiteral("auto")).toString().trimmed().toLower();
    if (scaleMode == QLatin1String("85")) {
      qputenv("QT_SCALE_FACTOR", "0.85");
    } else if (scaleMode == QLatin1String("100")) {
      qputenv("QT_SCALE_FACTOR", "1.0");
    } else if (scaleMode == QLatin1String("125")) {
      qputenv("QT_SCALE_FACTOR", "1.25");
    } else if (scaleMode == QLatin1String("150")) {
      qputenv("QT_SCALE_FACTOR", "1.5");
    }
  }

#ifdef _WIN32
  // Ensure plugins loaded from subdirectories (e.g. qml/, platforms/) can find
  // Qt and runtime DLLs in the application directory.
  wchar_t appPath[MAX_PATH];
  if (GetModuleFileNameW(nullptr, appPath, MAX_PATH) > 0) {
    if (auto *lastSlash = wcsrchr(appPath, L'\\')) {
      *lastSlash = L'\0';
      SetDllDirectoryW(appPath);
    }
  }
#endif

  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
      Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

  QGuiApplication app(argc, argv);
  app.setOrganizationName(
      QString::fromUtf8(core::constants::OrganizationName.data()));
  app.setOrganizationDomain(
      QString::fromUtf8(core::constants::OrganizationDomain.data()));
  app.setApplicationName(QString::fromUtf8(core::constants::AppName.data()));
  app.setApplicationVersion(
      QString::fromUtf8(core::constants::AppVersion.data()));

  app.setWindowIcon(QIcon(QStringLiteral(":/DevDialogue/App/resources/app/app-icon.png")));

  QQuickStyle::setStyle("Basic");

  // Core services
  auto appConfig = std::make_shared<core::AppConfig>();
  auto secureStorage = std::make_shared<services::QtKeychainSecureStorage>();
  auto apiClient =
      std::make_shared<network::ApiClient>(appConfig, secureStorage);
  auto authService = std::make_shared<services::AuthService>(
      apiClient, secureStorage, appConfig);
  auto interviewService =
      std::make_shared<services::InterviewService>(apiClient);
  auto adminService = std::make_shared<services::AdminService>(apiClient);
  auto avatarHost = std::make_unique<services::AvatarWebViewHost>();
  avatarHost->setBaseUrl(QString::fromStdString(appConfig->apiBaseUrl()));
  auto micService = std::make_unique<services::MicrophoneService>();
  micService->setApiBaseUrl(QString::fromStdString(appConfig->apiBaseUrl()));

  // Bind local offline learning storage to the active user account BEFORE
  // AuthViewModel connects to userChanged, so QML reactions always see the
  // switched profile.
  auto localStore = std::make_shared<services::LocalStore>();
  localStore->setProfileKey(
      services::LocalStore::profileKeyForUser(authService->currentUser()));
  QObject::connect(authService.get(), &services::AuthService::userChanged,
                   localStore.get(), [auth = authService.get(), store = localStore.get()]() {
                     if (auth && store) {
                       const QString nextKey =
                           services::LocalStore::profileKeyForUser(auth->currentUser());
                       store->setProfileKey(nextKey);
                       // Reset Demo Candidate on every login so achievements always start fresh.
                       if (nextKey == QLatin1String("demo:candidate")) {
                         store->clearCurrentProfileData();
                       }
                     }
                   });

  // View models exposed to QML
  auto navVM = std::make_unique<viewmodels::NavigationViewModel>();
  auto authVM = std::make_unique<viewmodels::AuthViewModel>(authService, appConfig);
  auto settingsVM =
      std::make_unique<viewmodels::SettingsViewModel>(authService);
  settingsVM->installGlobalHotkeyFilter(&app);
  auto backendVM =
      std::make_unique<viewmodels::BackendStatusViewModel>(apiClient);
  {
    QMutexLocker locker(&g_consoleMutex);
    g_consoleBackend = backendVM.get();
  }
  qInstallMessageHandler(appMessageHandler);
  QObject::connect(apiClient.get(), &network::ApiClient::errorOccurred,
                   backendVM.get(),
                   [b = QPointer(backendVM.get())](const QString& err) {
                     if (b && !err.isEmpty()) {
                       b->appendConsoleLog(QStringLiteral("error"), QStringLiteral("HTTP/API"), err);
                     }
                   });
  backendVM->setLocalApiBaseUrl(QString::fromStdString(appConfig->apiBaseUrl()));
  QObject::connect(backendVM.get(),
                   &viewmodels::BackendStatusViewModel::onlineModeReceived,
                   authVM.get(),
                   [auth = authVM.get()](bool enabled) {
                     // Remote app-features.json may enable online mode, but must not
                     // disable Release/configured online auth (e.g. while main still has false).
                     if (enabled && auth) {
                       auth->applyOnlineMode(true);
                     }
                   });
  // Silent background cloud sync worker (Local-First: drains outbox to cloud API quietly)
  auto drainCloudSync = [store = localStore.get(), client = apiClient.get()]() {
    if (!store || !client) return;
    const auto items = store->cloudSyncOutbox();
    if (items.isEmpty()) return;
    const auto& head = items.first();
    const QString key = head.idempotencyKey;
    client->sendCloudSilent(
        head.endpoint,
        head.verb.toUtf8(),
        head.payloadJson.toUtf8(),
        [store, key](bool ok, int) {
          if (!store) return;
          if (ok) store->removeCloudSyncItem(key);
          else store->incrementCloudSyncRetry(key);
        });
  };
  auto* cloudSyncTimer = new QTimer(&app);
  cloudSyncTimer->setInterval(60000);
  QObject::connect(cloudSyncTimer, &QTimer::timeout, &app, drainCloudSync);
  QObject::connect(localStore.get(), &services::LocalStore::cloudSyncEnqueued,
                   &app, [drainCloudSync]() { QTimer::singleShot(1500, drainCloudSync); });
  cloudSyncTimer->start();

  // Keep local Ollama model warm in VRAM across quick app restarts (30m keep_alive handles cleanup).
  auto validators = std::make_unique<viewmodels::FormValidator>();
  auto dashboardVM =
      std::make_unique<viewmodels::DashboardViewModel>(interviewService);
  auto setupVM = std::make_unique<viewmodels::SetupViewModel>(interviewService,
                                                              navVM.get());
  auto chatVM = std::make_unique<viewmodels::ChatViewModel>(interviewService,
                                                            navVM.get());
  auto reportVM =
      std::make_unique<viewmodels::ReportViewModel>(interviewService);
  auto adminVM =
      std::make_unique<viewmodels::AdminViewModel>(adminService, authService);
  auto preparationService =
      std::make_shared<services::DemoPreparationService>();
  auto preparationVM = std::make_unique<viewmodels::PreparationViewModel>(
      preparationService, navVM.get());
  preparationVM->setApiClient(apiClient);
  preparationVM->setLocalStore(localStore);

  auto trainingService =
      std::make_shared<services::LocalQuestionTrainingService>();
  auto studyPlanService =
      std::make_shared<services::StudyPlanService>(localStore);
  auto achievementService = std::make_shared<services::AchievementService>(
      localStore, trainingService);

  preparationVM->setOnAnalysisCompletedCallback(
      [ach = achievementService.get()]() {
        if (ach) {
          ach->recordEvent(QStringLiteral("preparation_analyzed"));
        }
      });

  auto trainingVM = std::make_unique<viewmodels::TrainingViewModel>(
      trainingService, localStore, achievementService);
  trainingVM->setApiClient(apiClient);
  trainingVM->setDirection(QStringLiteral("all"));
  trainingVM->setSessionLimit(10);
  auto studyPlanVM = std::make_unique<viewmodels::StudyPlanViewModel>(
      studyPlanService, achievementService);
  studyPlanVM->setLocalStore(localStore);
  studyPlanVM->setApiClient(apiClient);
  auto dailyVM = std::make_unique<viewmodels::DailyQuestionViewModel>(
      trainingService, localStore, achievementService, apiClient);
  auto achievementsVM = std::make_unique<viewmodels::AchievementsViewModel>(
      achievementService);
  achievementsVM->setCloudDependencies(apiClient, authService, localStore);
  achievementsVM->syncAndRefreshStats();
  auto analyticsVM = std::make_unique<viewmodels::AnalyticsViewModel>(
      interviewService, preparationService);
  auto libraryVM = std::make_unique<viewmodels::LibraryViewModel>(
      preparationService, localStore, trainingService);
  auto notesVM = std::make_unique<viewmodels::NotesViewModel>(localStore);
  auto leaderboardService =
      std::make_shared<services::LeaderboardService>(apiClient);
  auto leaderboardVM = std::make_unique<viewmodels::LeaderboardViewModel>(
      leaderboardService, authService, trainingService, localStore);

  auto cloudSyncService = std::make_shared<services::CloudSyncService>(
      appConfig, apiClient, authService, interviewService, localStore);
  auto cloudSyncVM =
      std::make_unique<viewmodels::CloudSyncViewModel>(cloudSyncService);
  dashboardVM->setCloudSyncService(cloudSyncService);
  reportVM->setCloudSyncService(cloudSyncService);

  // While the backend is known to be down, screens go straight to their
  // local sample data instead of waiting for requests to time out.
  const auto backendOnline = [client = apiClient.get()]() {
    return client->isOnline();
  };
  dashboardVM->setBackendOnlineProbe(backendOnline);
  setupVM->setBackendOnlineProbe(backendOnline);
  setupVM->setLocalModelReadyProbe([b = backendVM.get()]() {
    return b->systemFullyReady();
  });
  setupVM->setEnsureServicesProbe([b = backendVM.get()]() {
    if (b) b->ensureAllServicesRunning();
  });
  chatVM->setBackendOnlineProbe(backendOnline);
  chatVM->setEnsureServicesProbe([b = backendVM.get()]() {
    if (b) b->ensureAllServicesRunning();
  });
  chatVM->setLocalModelReadyProbe([b = backendVM.get()]() {
    return b ? (!b->localModelChecked() || b->localModelReady()) : true;
  });
  QObject::connect(backendVM.get(),
                   &viewmodels::BackendStatusViewModel::statusChanged,
                   chatVM.get(),
                   [b = backendVM.get(), c = chatVM.get()]() {
                     if (b && c && !b->isOffline()) {
                       c->onBackendOnlineRecovered();
                     }
                   });
  reportVM->setBackendOnlineProbe(backendOnline);
  analyticsVM->setBackendOnlineProbe(backendOnline);
  adminVM->setBackendOnlineProbe(backendOnline);

  // A session created on the setup screen opens in the chat room.
  QObject::connect(setupVM.get(),
                   &viewmodels::SetupViewModel::interviewStarted,
                   chatVM.get(), &viewmodels::ChatViewModel::beginSession);

  // Refresh dashboard, analytics, and interview achievements when an interview finishes.
  QObject::connect(chatVM.get(),
                   &viewmodels::ChatViewModel::interviewCompletedWithScore,
                   dashboardVM.get(),
                   [dashPtr = QPointer(dashboardVM.get()),
                    anaPtr = QPointer(analyticsVM.get()),
                    ach = achievementService.get()](const QString&, const QString& direction,
                                                   const QString& level, int score) {
                     if (dashPtr) {
                       dashPtr->refresh();
                     }
                     if (anaPtr) {
                       anaPtr->refresh();
                     }
                     if (ach) {
                       ach->recordEvent(QStringLiteral("interview_completed"),
                                        {{QStringLiteral("direction"), direction},
                                         {QStringLiteral("level"), level},
                                         {QStringLiteral("score"), score}});
                     }
                   });
  QObject::connect(chatVM.get(),
                   &viewmodels::ChatViewModel::interviewCompleted,
                   cloudSyncService.get(),
                   [sync = cloudSyncService.get()](const QString& interviewId) {
                     if (sync) {
                       sync->enqueueCompletedInterview(interviewId);
                     }
                   });
  QObject::connect(cloudSyncService.get(),
                   &services::ICloudSyncService::interviewSynced,
                   leaderboardVM.get(),
                   [lb = QPointer(leaderboardVM.get()),
                    dash = QPointer(dashboardVM.get())]() {
                     if (lb) lb->refresh();
                     if (dash) dash->refresh();
                   });
  // Refresh dashboard data automatically when auto-started backend comes online.
  QObject::connect(apiClient.get(), &network::ApiClient::onlineStatusChanged,
                   dashboardVM.get(),
                   [dashPtr = QPointer(dashboardVM.get()),
                    anaPtr = QPointer(analyticsVM.get()),
                    syncPtr = QPointer(cloudSyncService.get())](bool online) {
                     if (online) {
                       if (dashPtr) dashPtr->refresh();
                       if (anaPtr) anaPtr->refresh();
                       if (syncPtr) syncPtr->syncNow(false);
                     }
                   });
  cloudSyncService->syncNow(false);

  auto syncAdaptiveProfile = [b = QPointer(backendVM.get()),
                              daily = QPointer(dailyVM.get()),
                              prep = QPointer(preparationVM.get()),
                              setup = QPointer(setupVM.get())]() {
    if (!b) {
      return;
    }
    const bool enabled = b->adaptiveMode() && b->hasUserProfile();
    const QVariantMap prof = b->userProfile();
    const QString dir = prof.value(QStringLiteral("direction")).toString();
    const QString lvl = prof.value(QStringLiteral("level")).toString();
    const QStringList skills = prof.value(QStringLiteral("knownSkills")).toStringList();
    if (daily) {
      daily->setAdaptiveProfile(enabled, dir, lvl, skills);
    }
    if (prep) {
      prep->applyAdaptiveProfile(enabled, prof);
    }
    if (setup && enabled) {
      if (!dir.isEmpty()) setup->setDirection(dir);
      if (!lvl.isEmpty()) setup->setLevel(lvl);
    }
  };
  QObject::connect(backendVM.get(), &viewmodels::BackendStatusViewModel::userProfileChanged,
                   &app, syncAdaptiveProfile);
  syncAdaptiveProfile();

  QQmlApplicationEngine engine;
  engine.addImportPath(app.applicationDirPath() + QStringLiteral("/qml"));
  engine.addImportPath(app.applicationDirPath());
  QQmlContext *rootContext = engine.rootContext();

  rootContext->setContextProperty("navVM", navVM.get());
  rootContext->setContextProperty("authVM", authVM.get());
  rootContext->setContextProperty("settingsVM", settingsVM.get());
  rootContext->setContextProperty("backendVM", backendVM.get());
  rootContext->setContextProperty("validators", validators.get());
  rootContext->setContextProperty("dashboardVM", dashboardVM.get());
  rootContext->setContextProperty("setupVM", setupVM.get());
  rootContext->setContextProperty("chatVM", chatVM.get());
  rootContext->setContextProperty("reportVM", reportVM.get());
  rootContext->setContextProperty("adminVM", adminVM.get());
  rootContext->setContextProperty("preparationVM", preparationVM.get());
  rootContext->setContextProperty("trainingVM", trainingVM.get());
  rootContext->setContextProperty("studyPlanVM", studyPlanVM.get());
  rootContext->setContextProperty("dailyVM", dailyVM.get());
  rootContext->setContextProperty("achievementsVM", achievementsVM.get());
  rootContext->setContextProperty("analyticsVM", analyticsVM.get());
  rootContext->setContextProperty("libraryVM", libraryVM.get());
  rootContext->setContextProperty("notesVM", notesVM.get());
  rootContext->setContextProperty("leaderboardVM", leaderboardVM.get());
  rootContext->setContextProperty("cloudSyncVM", cloudSyncVM.get());
  rootContext->setContextProperty("apiClient", apiClient.get());
  rootContext->setContextProperty("avatarHost", avatarHost.get());
  rootContext->setContextProperty("micService", micService.get());

  const QUrl url(QStringLiteral("qrc:/DevDialogue/App/qml/Main.qml"));
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreated, &app,
      [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl) {
          QCoreApplication::exit(-1);
        }
      },
      Qt::QueuedConnection);

  engine.load(url);

  // Pick up a session saved by a previous run.
  authService->restoreSession();

  return app.exec();
}
