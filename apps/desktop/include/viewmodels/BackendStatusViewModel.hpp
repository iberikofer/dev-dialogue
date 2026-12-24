#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "network/ApiClient.hpp"

namespace devdialogue::viewmodels {

// Backend connectivity state for the sidebar indicator and the account
// page. The online flag itself is owned by ApiClient; this class adds the
// on-demand check and its "checking" state.
class BackendStatusViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isOffline READ isOffline NOTIFY statusChanged)
    Q_PROPERTY(bool isChecking READ isChecking NOTIFY checkingChanged)
    Q_PROPERTY(bool useSqlite READ useSqlite NOTIFY dbModeChanged)
    Q_PROPERTY(bool isSwitchingDb READ isSwitchingDb NOTIFY dbSwitchingChanged)
    Q_PROPERTY(QString databaseProvider READ databaseProvider NOTIFY dbModeChanged)
    Q_PROPERTY(bool isDebugLoading READ isDebugLoading NOTIFY debugInfoChanged)
    Q_PROPERTY(QVariantMap debugDatabase READ debugDatabase NOTIFY debugInfoChanged)
    Q_PROPERTY(QVariantMap debugAi READ debugAi NOTIFY debugInfoChanged)
    Q_PROPERTY(QVariantList debugQuestionsPool READ debugQuestionsPool NOTIFY debugInfoChanged)
    Q_PROPERTY(QVariantList debugTrace READ debugTrace NOTIFY debugInfoChanged)
    Q_PROPERTY(QVariantList consoleLogs READ consoleLogs NOTIFY consoleLogsChanged)
    Q_PROPERTY(int consoleErrorCount READ consoleErrorCount NOTIFY consoleLogsChanged)
    Q_PROPERTY(QString aiProvider READ aiProvider NOTIFY localModelChanged)
    Q_PROPERTY(bool localModelRequired READ localModelRequired NOTIFY localModelChanged)
    Q_PROPERTY(bool bypassLocalModels READ bypassLocalModels NOTIFY localModelChanged)
    Q_PROPERTY(bool hasCloudApiKey READ hasCloudApiKey NOTIFY localModelChanged)
    Q_PROPERTY(bool isSwitchingAi READ isSwitchingAi NOTIFY aiSwitchingChanged)
    Q_PROPERTY(bool localModelReady READ localModelReady NOTIFY localModelChanged)
    Q_PROPERTY(bool localModelChecked READ localModelChecked NOTIFY localModelChanged)
    Q_PROPERTY(bool modelLoadedInContext READ modelLoadedInContext NOTIFY localModelChanged)
    Q_PROPERTY(bool isLoadingModel READ isLoadingModel NOTIFY localModelChanged)
    Q_PROPERTY(QString modelState READ modelState NOTIFY localModelChanged)
    Q_PROPERTY(bool isDownloadingModel READ isDownloadingModel NOTIFY localModelChanged)
    Q_PROPERTY(int modelDownloadProgress READ modelDownloadProgress NOTIFY localModelChanged)
    Q_PROPERTY(QString downloadingModel READ downloadingModel NOTIFY localModelChanged)
    Q_PROPERTY(bool isDeletingModel READ isDeletingModel NOTIFY localModelChanged)
    Q_PROPERTY(QString deletingModel READ deletingModel NOTIFY localModelChanged)
    Q_PROPERTY(QString localModelName READ localModelName NOTIFY localModelChanged)
    Q_PROPERTY(QStringList installedModels READ installedModels NOTIFY localModelChanged)
    Q_PROPERTY(QVariantList modelCatalog READ modelCatalog CONSTANT)
    Q_PROPERTY(QString localModelStatus READ localModelStatus NOTIFY localModelChanged)
    Q_PROPERTY(QString localModelError READ localModelError NOTIFY localModelChanged)

    // Hardware detection & model recommendation
    Q_PROPERTY(bool hardwareAnalyzed READ hardwareAnalyzed NOTIFY hardwareInfoChanged)
    Q_PROPERTY(QString hardwareSummary READ hardwareSummary NOTIFY hardwareInfoChanged)
    Q_PROPERTY(QString recommendedModelTag READ recommendedModelTag NOTIFY hardwareInfoChanged)
    Q_PROPERTY(QString hardwareDiskWarning READ hardwareDiskWarning NOTIFY hardwareInfoChanged)
    Q_PROPERTY(int ramGb READ ramGb NOTIFY hardwareInfoChanged)
    Q_PROPERTY(int vramGb READ vramGb NOTIFY hardwareInfoChanged)
    Q_PROPERTY(int freeDiskGb READ freeDiskGb NOTIFY hardwareInfoChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY hardwareInfoChanged)

    // Adaptive user profile & mode switch
    Q_PROPERTY(bool hasUserProfile READ hasUserProfile NOTIFY userProfileChanged)
    Q_PROPERTY(bool adaptiveMode READ adaptiveMode NOTIFY userProfileChanged)
    Q_PROPERTY(bool isAnalyzingProfile READ isAnalyzingProfile NOTIFY userProfileChanged)
    Q_PROPERTY(QString profileError READ profileError NOTIFY userProfileChanged)
    Q_PROPERTY(QVariantMap userProfile READ userProfile NOTIFY userProfileChanged)
    Q_PROPERTY(bool ollamaRunning READ ollamaRunning NOTIFY localModelChanged)
    Q_PROPERTY(bool avatarServerReady READ avatarServerReady NOTIFY localModelChanged)
    Q_PROPERTY(bool avatarHttp8080Running READ avatarHttp8080Running NOTIFY localModelChanged)
    Q_PROPERTY(bool avatarTts8085Running READ avatarTts8085Running NOTIFY localModelChanged)
    Q_PROPERTY(bool rhubarbAvailable READ rhubarbAvailable NOTIFY localModelChanged)
    Q_PROPERTY(QString avatarStatusText READ avatarStatusText NOTIFY localModelChanged)
    Q_PROPERTY(bool sttModelReady READ sttModelReady NOTIFY localModelChanged)
    Q_PROPERTY(bool sttModelInitialized READ sttModelInitialized NOTIFY localModelChanged)
    Q_PROPERTY(bool sttDownloading READ sttDownloading NOTIFY localModelChanged)
    Q_PROPERTY(int sttDownloadProgress READ sttDownloadProgress NOTIFY localModelChanged)
    Q_PROPERTY(bool sttInitializing READ sttInitializing NOTIFY localModelChanged)
    Q_PROPERTY(QString sttError READ sttError NOTIFY localModelChanged)
    Q_PROPERTY(QString sttModelName READ sttModelName NOTIFY localModelChanged)
    Q_PROPERTY(int readinessPercent READ readinessPercent NOTIFY localModelChanged)
    Q_PROPERTY(QString readinessStage READ readinessStage NOTIFY localModelChanged)
    Q_PROPERTY(bool systemFullyReady READ systemFullyReady NOTIFY localModelChanged)
    Q_PROPERTY(bool allServicesReady READ allServicesReady NOTIFY localModelChanged)
    Q_PROPERTY(bool isManagingServices READ isManagingServices NOTIFY localModelChanged)
    Q_PROPERTY(QString servicesActionText READ servicesActionText NOTIFY localModelChanged)
    Q_PROPERTY(QString currentCommit READ currentCommit CONSTANT)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateStateChanged)
    Q_PROPERTY(QString skippedUpdateVersion READ skippedUpdateVersion NOTIFY updateStateChanged)
    Q_PROPERTY(bool isCheckingUpdates READ isCheckingUpdates NOTIFY updateStateChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateStateChanged)
    Q_PROPERTY(QString latestCommit READ latestCommit NOTIFY updateStateChanged)
    Q_PROPERTY(bool isUpdating READ isUpdating NOTIFY updateStateChanged)
    Q_PROPERTY(int updateProgress READ updateProgress NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateStatusText READ updateStatusText NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateStage READ updateStage NOTIFY updateStateChanged)
    Q_PROPERTY(QString appInstallPath READ appInstallPath CONSTANT)
    Q_PROPERTY(QString dataStoragePath READ dataStoragePath CONSTANT)

public:
    explicit BackendStatusViewModel(std::shared_ptr<network::ApiClient> apiClient, QObject* parent = nullptr);
    ~BackendStatusViewModel() override;

    void setLocalApiBaseUrl(const QString& url);
    Q_INVOKABLE void ensureLocalBackendRunning();
    Q_INVOKABLE void ensureAllServicesRunning();
    Q_INVOKABLE void checkAllServices();
    Q_INVOKABLE void restartAllServices();
    Q_INVOKABLE void restartApiBackend();
    Q_INVOKABLE void restartAvatarServers();
    Q_INVOKABLE void restartLocalModels();

    bool isOffline() const;
    bool isChecking() const { return m_isChecking; }
    bool useSqlite() const { return m_useSqlite; }
    bool isSwitchingDb() const { return m_isSwitchingDb; }
    QString databaseProvider() const { return m_databaseProvider; }
    bool isDebugLoading() const { return m_isDebugLoading; }
    QVariantMap debugDatabase() const { return m_debugDatabase; }
    QVariantMap debugAi() const { return m_debugAi; }
    QVariantList debugQuestionsPool() const { return m_debugQuestionsPool; }
    QVariantList debugTrace() const { return m_debugTrace; }
    QVariantList consoleLogs() const { return m_consoleLogs; }
    int consoleErrorCount() const { return m_consoleErrorCount; }
    QString aiProvider() const { return m_aiProvider; }
    bool localModelRequired() const { return m_localModelRequired; }
    bool bypassLocalModels() const { return m_bypassLocalModels; }
    bool hasCloudApiKey() const { return m_hasCloudApiKey; }
    bool isSwitchingAi() const { return m_isSwitchingAi; }
    bool localModelReady() const { return m_localModelReady; }
    bool localModelChecked() const { return m_localModelChecked; }
    bool modelLoadedInContext() const { return m_modelLoadedInContext; }
    bool isLoadingModel() const { return m_isLoadingModel; }
    QString modelState() const;
    bool isDownloadingModel() const { return m_isDownloadingModel; }
    int modelDownloadProgress() const { return m_modelDownloadProgress; }
    QString downloadingModel() const { return m_downloadingModel; }
    bool isDeletingModel() const { return m_isDeletingModel; }
    QString deletingModel() const { return m_deletingModel; }
    QString localModelName() const { return m_localModelName; }
    QStringList installedModels() const { return m_installedModels; }
    QVariantList modelCatalog() const;
    QString localModelStatus() const { return m_localModelStatus; }
    QString localModelError() const { return m_localModelError; }

    bool hardwareAnalyzed() const { return m_hardwareAnalyzed; }
    QString hardwareSummary() const { return m_hardwareSummary; }
    QString recommendedModelTag() const { return m_recommendedModelTag; }
    QString hardwareDiskWarning() const { return m_hardwareDiskWarning; }
    int ramGb() const { return m_ramGb; }
    int vramGb() const { return m_vramGb; }
    int freeDiskGb() const { return m_freeDiskGb; }
    QString gpuName() const { return m_gpuName; }

    bool hasUserProfile() const { return m_hasUserProfile; }
    bool adaptiveMode() const { return m_adaptiveMode; }
    bool isAnalyzingProfile() const { return m_isAnalyzingProfile; }
    QString profileError() const { return m_profileError; }
    QVariantMap userProfile() const { return m_userProfile; }
    bool ollamaRunning() const { return m_ollamaRunning; }
    bool avatarServerReady() const { return m_avatarServerReady; }
    bool avatarHttp8080Running() const { return m_avatarHttp8080Running; }
    bool avatarTts8085Running() const { return m_avatarTts8085Running; }
    bool rhubarbAvailable() const { return m_rhubarbAvailable; }
    QString avatarStatusText() const { return m_avatarStatusText; }
    bool sttModelReady() const { return m_sttModelReady; }
    bool sttModelInitialized() const { return m_sttModelInitialized; }
    bool sttDownloading() const { return m_sttDownloading; }
    int sttDownloadProgress() const { return m_sttDownloadProgress; }
    bool sttInitializing() const { return m_sttInitializing; }
    QString sttError() const { return m_sttError; }
    QString sttModelName() const { return m_sttModelName; }
    int readinessPercent() const;
    QString readinessStage() const;
    bool systemFullyReady() const {
        // Local-First fast boot: Whisper STT warms up in the background without blocking
        // interviews, flashcards, or study plans once local API + Ollama model are ready.
        return !isOffline()
            && (!m_localModelRequired || (m_localModelReady && m_modelLoadedInContext));
    }
    bool allServicesReady() const {
        return systemFullyReady() && m_avatarServerReady;
    }
    bool isManagingServices() const { return m_isManagingServices || m_isChecking; }
    QString servicesActionText() const { return m_servicesActionText; }

    Q_INVOKABLE void checkHealth();
    Q_INVOKABLE void refreshDbMode();
    Q_INVOKABLE void toggleDatabaseMode();
    Q_INVOKABLE void refreshDebugInfo();
    Q_INVOKABLE void switchAiMode(const QString& provider, bool bypassLocalModels);
    Q_INVOKABLE void toggleBypassLocalModels();
    Q_INVOKABLE void refreshLocalModelStatus();
    Q_INVOKABLE void downloadLocalModel(const QString& modelName = QString());
    Q_INVOKABLE void selectLocalModel(const QString& modelName);
    Q_INVOKABLE void deleteLocalModel(const QString& modelName);
    Q_INVOKABLE void preloadLocalModel();
    Q_INVOKABLE void unloadLocalModelSync();
    Q_INVOKABLE void detectHardwareAndRecommend();
    Q_INVOKABLE void loadUserProfile();
    Q_INVOKABLE void analyzeUserProfile(const QString& paragraph, const QString& language = QStringLiteral("uk"));
    Q_INVOKABLE void saveManualUserProfile(const QVariantMap& fields);
    Q_INVOKABLE void setAdaptiveModeAndRestart(bool enabled);
    Q_INVOKABLE void checkForUpdates(bool silent = true);
    Q_INVOKABLE void skipUpdateVersion(const QString& version);
    Q_INVOKABLE void installUpdate();
    Q_INVOKABLE void appendConsoleLog(const QString& level, const QString& source, const QString& message);
    Q_INVOKABLE void clearConsoleLogs();
    Q_INVOKABLE void copyConsoleLogs() const;
    Q_INVOKABLE void refreshFeatureFlags();
    Q_INVOKABLE void openAppFolder() const;
    Q_INVOKABLE void copyAppPath() const;

    bool isLocalApi() const;
    static QString recommendModelForSpecs(int ramGb, int vramGb);
    static bool isRemoteVersionNewer(const QString& remoteVersion, const QString& localVersion);
    static int computeReadinessPercent(bool apiOnline,
                                       bool localModelRequired,
                                       bool modelDownloaded,
                                       bool isDownloadingModel,
                                       int modelDownloadProgress,
                                       bool modelLoadedInContext,
                                       bool isLoadingModel,
                                       bool sttReady,
                                       bool sttInitialized,
                                       bool sttDownloading,
                                       int sttDownloadProgress,
                                       bool sttInitializing);

    QString currentCommit() const;
    bool updateAvailable() const { return m_updateAvailable; }
    QString skippedUpdateVersion() const { return m_skippedUpdateVersion; }
    bool isCheckingUpdates() const { return m_isCheckingUpdates; }
    QString latestVersion() const { return m_latestVersion; }
    QString latestCommit() const { return m_latestCommit; }
    bool isUpdating() const { return m_isUpdating; }
    int updateProgress() const { return m_updateProgress; }
    QString updateStatusText() const { return m_updateStatusText; }
    QString updateStage() const { return m_updateStage; }
    QString appInstallPath() const;
    QString dataStoragePath() const;

signals:
    void statusChanged();
    void checkingChanged();
    void dbModeChanged();
    void dbSwitchingChanged();
    void aiSwitchingChanged();
    void debugInfoChanged();
    void consoleLogsChanged();
    void localModelChanged();
    void hardwareInfoChanged();
    void userProfileChanged();
    void userProfileAnalyzed(bool ok, const QString& error);
    void modelStateTransitioned(const QString& state, const QString& detail);
    void avatarReloadRequested();
    void updateStateChanged();
    void onlineModeReceived(bool onlineMode);
    void featureFlagsReceived(bool authEnabled, bool registrationEnabled, bool googleAuthEnabled);

private:
    void setChecking(bool checking);
    void setSwitchingDb(bool switching);
    void setManagingServices(bool managing, const QString& actionText = QString());
    void applyDbMode(bool useSqlite, const QString& provider);
    void applyUserProfileJson(const nlohmann::json& j, bool persistLocal);
    bool persistUserProfileLocal(const QVariantMap& profileMap);
    QString userProfileFilePath() const;
    void loadPersistedModelConfig();
    void evictOtherOllamaModels(const QStringList& otherModels);
    void checkDirectOllamaStatus();
    void applyStatusJson(const nlohmann::json& json);
    void applyLocalModelState(bool ready, bool checked, bool downloading, int progress,
                              const QString& modelName, const QString& status, const QString& error);
    void checkForUpdatesViaReleasesApi(bool silent);
    void applyUpdateCheckResult(const QString& remoteVersion, const QString& remoteCommit,
                                const QString& installerUrl, const QString& sha256, bool silent);
    void startOllamaProcessIfInstalled();
    void start3DServersLocallyIfPresent();

    std::shared_ptr<network::ApiClient> m_apiClient;
    QTimer m_modelPollTimer;
    QTimer m_backendBootTimer;
    QProcess* m_localDownloadProcess{nullptr};
    QProcess* m_localBackendProcess{nullptr};
    QString m_localApiBaseUrl{QStringLiteral("http://localhost:5238")};
    int m_backendBootAttempts{0};
    bool m_isChecking{false};
    bool m_useSqlite{false};
    bool m_isSwitchingDb{false};
    bool m_isSwitchingAi{false};
    bool m_isDebugLoading{false};
    QString m_databaseProvider;
    QVariantMap m_debugDatabase;
    QVariantMap m_debugAi;
    QVariantList m_debugQuestionsPool;
    QVariantList m_debugTrace;
    QVariantList m_consoleLogs;
    int m_consoleErrorCount{0};
    QString m_aiProvider{QStringLiteral("Ollama")};
    bool m_localModelRequired{true};
    bool m_bypassLocalModels{false};
    bool m_hasCloudApiKey{false};
    bool m_localModelReady{false};
    bool m_localModelChecked{false};
    bool m_modelLoadedInContext{false};
    bool m_isLoadingModel{false};
    bool m_preloadAttempted{false};
    QString m_lastAnnouncedModelState;
    bool m_isDownloadingModel{false};
    int m_modelDownloadProgress{0};
    QString m_downloadingModel;
    bool m_isDeletingModel{false};
    QString m_deletingModel;
    QString m_localModelName{QStringLiteral("gemma4:e4b")};
    QStringList m_installedModels;
    QString m_localModelStatus;
    QString m_localModelError;

    bool m_hardwareAnalyzed{false};
    QString m_hardwareSummary;
    QString m_recommendedModelTag;
    QString m_hardwareDiskWarning;
    int m_ramGb{0};
    int m_vramGb{0};
    int m_freeDiskGb{0};
    QString m_gpuName;

    bool m_hasUserProfile{false};
    bool m_adaptiveMode{false};
    bool m_isAnalyzingProfile{false};
    QString m_profileError;
    QVariantMap m_userProfile;
    bool m_ollamaRunning{false};
    bool m_avatarServerReady{false};
    bool m_avatarHttp8080Running{false};
    bool m_avatarTts8085Running{false};
    bool m_rhubarbAvailable{false};
    QString m_avatarStatusText;
    bool m_sttModelReady{false};
    bool m_sttModelInitialized{false};
    bool m_sttDownloading{false};
    int m_sttDownloadProgress{0};
    bool m_sttInitializing{false};
    QString m_sttError;
    QString m_sttModelName{QStringLiteral("parakeet-tdt-0.6b-v3")};
    bool m_isManagingServices{false};
    QString m_servicesActionText;
    bool m_updateAvailable{false};
    QString m_skippedUpdateVersion;
    bool m_isCheckingUpdates{false};
    QString m_latestVersion;
    QString m_latestCommit;
    QString m_latestInstallerUrl;
    QString m_latestInstallerSha256;
    bool m_isUpdating{false};
    int m_updateProgress{0};
    QString m_updateStatusText;
    QString m_updateStage;
};

} // namespace devdialogue::viewmodels
