#include "viewmodels/BackendStatusViewModel.hpp"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QDateTime>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>
#include <algorithm>
#include <functional>
#include <memory>
#include <variant>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi.h>
#endif

#include "network/NetworkEndpoints.hpp"

namespace devdialogue::viewmodels {

namespace {

// ApiClient reports only changes of the online flag, not the end of a health
// check, so the "Checking..." state is shown for a fixed moment.
constexpr int CheckingIndicatorMs = 1500;

bool isTcpPortOpen(const QString& host, quint16 port, int timeoutMs = 150) {
    QTcpSocket probe;
    probe.connectToHost(host, port);
    const bool connected = probe.waitForConnected(timeoutMs);
    if (connected) {
        probe.disconnectFromHost();
    }
    return connected;
}

// Non-blocking TCP probe so UI animations never freeze when checking localhost ports.
void probeTcpPortAsync(QObject* context, const QString& host, quint16 port, int timeoutMs,
                       std::function<void(bool open)> onDone) {
    if (!context) {
        return;
    }
    auto* sock = new QTcpSocket(context);
    auto* timer = new QTimer(sock);
    timer->setSingleShot(true);
    auto finished = std::make_shared<bool>(false);
    auto complete = [sock, timer, finished, onDone = std::move(onDone)](bool open) {
        if (*finished) {
            return;
        }
        *finished = true;
        timer->stop();
        sock->abort();
        sock->deleteLater();
        onDone(open);
    };
    QObject::connect(sock, &QTcpSocket::connected, context, [complete]() { complete(true); });
    QObject::connect(sock, &QTcpSocket::errorOccurred, context, [complete](QAbstractSocket::SocketError) { complete(false); });
    QObject::connect(timer, &QTimer::timeout, context, [complete]() { complete(false); });
    timer->start(timeoutMs);
    sock->connectToHost(host, port);
}

QString findOllamaBinaryPath() {
    const QString localAppData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStringList candidates = {
        localAppData + QStringLiteral("/Programs/Ollama/ollama.exe"),
        QDir::homePath() + QStringLiteral("/AppData/Local/Programs/Ollama/ollama.exe"),
        QStringLiteral("C:/Program Files/Ollama/ollama.exe")
    };
    for (const QString& c : candidates) {
        if (QFileInfo::exists(c)) {
            return c;
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("ollama"));
}

void disableOllamaAutoStart() {
#ifdef Q_OS_WIN
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                     QSettings::NativeFormat);
    if (runKey.contains(QStringLiteral("Ollama"))) {
        runKey.remove(QStringLiteral("Ollama"));
    }
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        const QString startupLnk = QDir(appData).filePath(
            QStringLiteral("Microsoft/Windows/Start Menu/Programs/Startup/Ollama.lnk"));
        if (QFile::exists(startupLnk)) {
            QFile::remove(startupLnk);
        }
    }
#endif
}

} // namespace

BackendStatusViewModel::BackendStatusViewModel(std::shared_ptr<network::ApiClient> apiClient, QObject* parent)
    : QObject(parent), m_apiClient(std::move(apiClient)) {
    if (!m_apiClient) {
        return;
    }

    connect(m_apiClient.get(), &network::ApiClient::onlineStatusChanged, this, [this](bool online) {
        setChecking(false);
        emit statusChanged();
        emit localModelChanged();
        if (online) {
            refreshDbMode();
            refreshLocalModelStatus();
            loadUserProfile();
        }
    });

    m_modelPollTimer.setInterval(1000);
    connect(&m_modelPollTimer, &QTimer::timeout, this, &BackendStatusViewModel::refreshLocalModelStatus);

    loadPersistedModelConfig();
    loadUserProfile();
    disableOllamaAutoStart();

    {
        QSettings settings(QStringLiteral("DevDialogue"), QStringLiteral("DevDialogue"));
        m_skippedUpdateVersion = settings.value(QStringLiteral("updates/skippedVersion")).toString().trimmed();
    }

    m_backendBootTimer.setInterval(250);
    connect(&m_backendBootTimer, &QTimer::timeout, this, [this]() {
        if (!m_apiClient) {
            m_backendBootTimer.stop();
            return;
        }
        if (m_apiClient->isOnline()) {
            m_backendBootTimer.stop();
            refreshDbMode();
            refreshLocalModelStatus();
            return;
        }
        ++m_backendBootAttempts;
        m_apiClient->performHealthCheck();
        if (m_backendBootAttempts >= 48) {
            m_backendBootTimer.stop();
        }
    });

    // Learn the real state right after start-up instead of waiting for the
    // first periodic heartbeat.
    QTimer::singleShot(0, this, [this]() { m_apiClient->performHealthCheck(); });
}

BackendStatusViewModel::~BackendStatusViewModel() {
    // Unload active Ollama models and shut down Ollama processes cleanly on exit.
    disableOllamaAutoStart();
    unloadLocalModelSync();

    // waitForFinished() runs the finished handler, which clears m_localBackendProcess.
    if (QProcess* proc = m_localBackendProcess) {
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(1200)) {
                proc->kill();
                proc->waitForFinished(500);
            }
        }
        proc->deleteLater();
        m_localBackendProcess = nullptr;
    }

#ifdef Q_OS_WIN
    const QStringList ollamaImages = {
        QStringLiteral("ollama app.exe"),
        QStringLiteral("ollama.exe"),
        QStringLiteral("ollama_llama_server.exe")
    };
    for (const QString& imageName : ollamaImages) {
        QProcess killer;
        killer.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            args->flags |= CREATE_NO_WINDOW;
        });
        killer.start(QStringLiteral("taskkill"),
                     {QStringLiteral("/F"), QStringLiteral("/T"), QStringLiteral("/IM"), imageName});
        killer.waitForFinished(1500);
    }
#endif
}

QString BackendStatusViewModel::modelState() const {
    if (m_isDownloadingModel) {
        return QStringLiteral("downloading");
    }
    if (!m_localModelChecked) {
        return QStringLiteral("checking");
    }
    if (!m_localModelRequired) {
        return QStringLiteral("ready");
    }
    if (!m_localModelReady) {
        return !m_localModelError.isEmpty() ? QStringLiteral("error") : QStringLiteral("missing");
    }
    if (isOffline()) {
        return QStringLiteral("loading");
    }
    if (m_modelLoadedInContext) {
        return QStringLiteral("ready");
    }
    if (m_isLoadingModel || m_modelPollTimer.isActive()) {
        return QStringLiteral("loading");
    }
    if (!m_localModelError.isEmpty()) {
        return QStringLiteral("error");
    }
    return QStringLiteral("idle");
}

int BackendStatusViewModel::computeReadinessPercent(bool apiOnline,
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
                                                    bool sttInitializing) {
    int pct = apiOnline ? 25 : 10;

    if (!localModelRequired) {
        pct += 40;
    } else if (modelLoadedInContext) {
        pct += 40;
    } else if (isDownloadingModel) {
        pct += static_cast<int>(std::round(std::clamp(modelDownloadProgress, 0, 100) * 0.30));
    } else if (modelDownloaded && isLoadingModel) {
        pct += 25;
    } else if (modelDownloaded) {
        pct += 15;
    }

    if (!localModelRequired || (sttReady && sttInitialized)) {
        pct += 30;
    } else if (sttDownloading) {
        pct += static_cast<int>(std::round(std::clamp(sttDownloadProgress, 0, 100) * 0.20));
    } else if (sttReady && sttInitializing) {
        pct += 22;
    } else if (sttReady) {
        pct += 15;
    }

    const bool fullyReady = apiOnline && (!localModelRequired || (modelDownloaded && modelLoadedInContext && sttReady && sttInitialized));
    if (fullyReady) {
        return 100;
    }
    return std::clamp(pct, 5, 95);
}

int BackendStatusViewModel::readinessPercent() const {
    return computeReadinessPercent(
        !isOffline(),
        m_localModelRequired,
        m_localModelReady,
        m_isDownloadingModel,
        m_modelDownloadProgress,
        m_modelLoadedInContext,
        m_isLoadingModel,
        m_sttModelReady,
        m_sttModelInitialized,
        m_sttDownloading,
        m_sttDownloadProgress,
        m_sttInitializing);
}

QString BackendStatusViewModel::readinessStage() const {
    if (systemFullyReady()) {
        return QStringLiteral("ready");
    }
    if (m_isDownloadingModel) {
        return QStringLiteral("llm_download");
    }
    if (m_localModelChecked && m_localModelRequired && !m_localModelReady && !m_sttDownloading) {
        return !m_localModelError.isEmpty() ? QStringLiteral("error") : QStringLiteral("llm_missing");
    }
    if (isOffline()) {
        return QStringLiteral("api");
    }
    if (m_localModelRequired && !m_modelLoadedInContext) {
        return (!m_localModelError.isEmpty() && !m_isLoadingModel)
            ? QStringLiteral("error")
            : QStringLiteral("llm_warmup");
    }
    if (m_localModelRequired && m_sttDownloading) {
        return QStringLiteral("stt_download");
    }
    if (m_localModelRequired && !m_sttModelInitialized) {
        return (!m_sttError.isEmpty() && !m_sttInitializing)
            ? QStringLiteral("error")
            : QStringLiteral("stt_init");
    }
    return QStringLiteral("api");
}

void BackendStatusViewModel::loadPersistedModelConfig() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) {
        base = QDir::homePath();
    }
    const QString cfgPath = QDir(base).filePath(QStringLiteral("DevDialogue/data/local_model_config.json"));
    QFile file(cfgPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    try {
        const QByteArray raw = file.readAll();
        const auto j = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        const QString savedModel = QString::fromStdString(j.value("ollamaModel", "")).trimmed();
        if (!savedModel.isEmpty()) {
            m_localModelName = savedModel;
        }
    } catch (...) {
    }
}

void BackendStatusViewModel::evictOtherOllamaModels(const QStringList& otherModels) {
    if (otherModels.isEmpty() || !m_apiClient) {
        return;
    }
    for (const QString& modelToEvict : otherModels) {
        if (modelToEvict.trimmed().isEmpty()) {
            continue;
        }
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/generate")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        const nlohmann::json payload = {
            {"model", modelToEvict.toStdString()},
            {"prompt", ""},
            {"keep_alive", 0},
            {"stream", false}
        };
        m_apiClient->executeRawRequest(
            req, "POST", QByteArray::fromStdString(payload.dump()), 2000,
            [](int, const QByteArray&, const QString&) {});
    }
}

QVariantList BackendStatusViewModel::modelCatalog() const {
    QVariantList list;

    auto makeTier = [](const QString& model,
                       const QString& tierKey,
                       const QString& titleUk,
                       const QString& titleEn,
                       const QString& sizeText,
                       const QString& reqUk,
                       const QString& reqEn,
                       const QString& descUk,
                       const QString& descEn) {
        QVariantMap m;
        m[QStringLiteral("model")] = model;
        m[QStringLiteral("tier")] = tierKey;
        m[QStringLiteral("titleUk")] = titleUk;
        m[QStringLiteral("titleEn")] = titleEn;
        m[QStringLiteral("sizeText")] = sizeText;
        m[QStringLiteral("reqUk")] = reqUk;
        m[QStringLiteral("reqEn")] = reqEn;
        m[QStringLiteral("descUk")] = descUk;
        m[QStringLiteral("descEn")] = descEn;
        return m;
    };

    list.append(makeTier(
        QStringLiteral("qwen2.5:1.5b"),
        QStringLiteral("lite"),
        QStringLiteral("Легка (Швидкий CPU)"),
        QStringLiteral("Lite (Fast CPU)"),
        QStringLiteral("~1.0 GB"),
        QStringLiteral("6–8 GB RAM · CPU"),
        QStringLiteral("6–8 GB RAM · CPU"),
        QStringLiteral("Швидка модель для слабких ПК та ноутбуків. Стабільний JSON для квізу і базових співбесід."),
        QStringLiteral("Fast model for entry-level laptops and CPUs. Reliable JSON for daily quizzes and interviews.")));

    list.append(makeTier(
        QStringLiteral("gemma3:4b"),
        QStringLiteral("balanced"),
        QStringLiteral("Збалансована"),
        QStringLiteral("Balanced"),
        QStringLiteral("~3.3 GB"),
        QStringLiteral("12–16 GB RAM або 4–6 GB VRAM"),
        QStringLiteral("12–16 GB RAM or 4–6 GB VRAM"),
        QStringLiteral("Золота середина: сильна українська та англійська, якісна оцінка Junior / Middle."),
        QStringLiteral("Best balance of speed and depth with strong Ukrainian/English evaluation for Junior & Middle.")));

    list.append(makeTier(
        QStringLiteral("gemma4:e4b"),
        QStringLiteral("pro"),
        QStringLiteral("Максимальна (Найвища якість)"),
        QStringLiteral("Pro (Max Quality)"),
        QStringLiteral("~5.5 GB"),
        QStringLiteral("16+ GB RAM або 8+ GB VRAM"),
        QStringLiteral("16+ GB RAM or 8+ GB VRAM"),
        QStringLiteral("Флагманська модель: найглибший технічний розбір та фідбек (включно з Senior)."),
        QStringLiteral("Flagship local model for the deepest technical feedback across Junior, Middle, and Senior.")));

    return list;
}

QString BackendStatusViewModel::appInstallPath() const {
    return QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
}

QString BackendStatusViewModel::dataStoragePath() const {
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) {
        base = QDir::homePath();
    }
    return QDir::toNativeSeparators(QDir(base).filePath(QStringLiteral("DevDialogue/data")));
}

void BackendStatusViewModel::openAppFolder() const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(QCoreApplication::applicationDirPath()));
}

void BackendStatusViewModel::copyAppPath() const {
    if (QClipboard* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(appInstallPath());
    }
}

void BackendStatusViewModel::preloadLocalModel() {
    if (!m_localModelRequired || m_isDownloadingModel || m_modelLoadedInContext || m_isLoadingModel) {
        return;
    }
    m_isLoadingModel = true;
    m_localModelError.clear();
    emit localModelChanged();

    if (m_apiClient && m_apiClient->isOnline() && isLocalApi()) {
        QPointer<BackendStatusViewModel> self(this);
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthLocalModelPreload,
            nlohmann::json::object(),
            [self](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                    self->applyStatusJson(*json);
                } else {
                    self->m_isLoadingModel = false;
                    self->emit localModelChanged();
                }
                if (!self->m_modelPollTimer.isActive() && self->m_localModelReady && !self->m_modelLoadedInContext) {
                    self->m_modelPollTimer.start();
                }
            });
        return;
    }

    // Fallback direct preload to Ollama if API is still warming up.
    QPointer<BackendStatusViewModel> self(this);
    const QString targetModel = m_localModelName;
    probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 11434, 150, [self, targetModel](bool open) {
        if (!self) {
            return;
        }
        if (!open) {
            self->m_isLoadingModel = false;
            self->m_preloadAttempted = false;
            emit self->localModelChanged();
            return;
        }
        if (!self->m_apiClient) {
            self->m_isLoadingModel = false;
            self->m_preloadAttempted = false;
            emit self->localModelChanged();
            return;
        }
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/generate")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        const nlohmann::json payload = {
            {"model", targetModel.toStdString()},
            {"prompt", ""},
            {"keep_alive", "30m"},
            {"stream", false},
            {"options", {{"num_ctx", 4096}}}
        };
        self->m_apiClient->executeRawRequest(
            req, "POST", QByteArray::fromStdString(payload.dump()), 60000,
            [self](int statusCode, const QByteArray&, const QString& netErr) {
                if (!self) {
                    return;
                }
                self->m_isLoadingModel = false;
                if (netErr.isEmpty() && statusCode >= 200 && statusCode < 300) {
                    self->m_modelLoadedInContext = true;
                    self->m_localModelError.clear();
                } else {
                    self->m_preloadAttempted = false;
                    if (!netErr.isEmpty()) {
                        self->m_localModelError = netErr;
                    }
                }
                emit self->localModelChanged();
            });
    });
}

void BackendStatusViewModel::unloadLocalModelSync() {
    if (!m_localModelRequired || !QCoreApplication::instance()) {
        return;
    }
    if (!isTcpPortOpen(QStringLiteral("127.0.0.1"), 11434, 100)) {
        return;
    }

    QSet<QString> modelsToUnload;
    if (!m_localModelName.trimmed().isEmpty()) {
        modelsToUnload.insert(m_localModelName.trimmed());
    }

    QNetworkAccessManager nam;
    // Query /api/ps so any running Ollama model is cleanly unloaded on exit.
    {
        QNetworkRequest psReq(QUrl(QStringLiteral("http://127.0.0.1:11434/api/ps")));
        QEventLoop psLoop;
        QTimer psTimeout;
        psTimeout.setSingleShot(true);
        QNetworkReply* psReply = nam.get(psReq);
        QObject::connect(psReply, &QNetworkReply::finished, &psLoop, &QEventLoop::quit);
        QObject::connect(&psTimeout, &QTimer::timeout, &psLoop, &QEventLoop::quit);
        psTimeout.start(700);
        psLoop.exec();
        if (psReply->isFinished() && psReply->error() == QNetworkReply::NoError) {
            const QByteArray psBytes = psReply->readAll();
            try {
                const auto parsed = nlohmann::json::parse(psBytes.constData(), psBytes.constData() + psBytes.size());
                if (parsed.contains("models") && parsed["models"].is_array()) {
                    for (const auto& item : parsed["models"]) {
                        const QString n = QString::fromStdString(item.value("name", "")).trimmed();
                        const QString m = QString::fromStdString(item.value("model", "")).trimmed();
                        if (!n.isEmpty()) modelsToUnload.insert(n);
                        else if (!m.isEmpty()) modelsToUnload.insert(m);
                    }
                }
            } catch (...) {
            }
        } else if (psReply->isRunning()) {
            psReply->abort();
        }
        psReply->deleteLater();
    }

    for (const QString& targetModel : modelsToUnload) {
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/generate")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        const nlohmann::json payload = {
            {"model", targetModel.toStdString()},
            {"prompt", ""},
            {"keep_alive", 0},
            {"stream", false}
        };

        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QNetworkReply* reply = nam.post(req, QByteArray::fromStdString(payload.dump()));
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        timeout.start(1200);
        loop.exec();
        if (reply->isRunning()) {
            reply->abort();
        }
        reply->deleteLater();
    }
    m_modelLoadedInContext = false;
}

bool BackendStatusViewModel::isLocalApi() const {
    const QUrl parsed = QUrl::fromUserInput(m_localApiBaseUrl);
    const QString host = parsed.host().toLower();
    return host == QLatin1String("localhost") || host == QLatin1String("127.0.0.1");
}

void BackendStatusViewModel::setLocalApiBaseUrl(const QString& url) {
    if (!url.trimmed().isEmpty()) {
        m_localApiBaseUrl = url.trimmed();
    }
}

void BackendStatusViewModel::ensureLocalBackendRunning() {
    if (m_localBackendProcess && m_localBackendProcess->state() != QProcess::NotRunning) {
        return;
    }

    const QUrl parsed = QUrl::fromUserInput(m_localApiBaseUrl);
    const QString host = parsed.host().toLower();
    if (host != QLatin1String("localhost") && host != QLatin1String("127.0.0.1")) {
        return;
    }

    const quint16 port = static_cast<quint16>(parsed.port(5238));
    QTcpSocket probe;
    probe.connectToHost(host, port);
    if (probe.waitForConnected(150)) {
        probe.disconnectFromHost();
        if (m_apiClient) {
            m_apiClient->performHealthCheck();
        }
        return;
    }

    // Locate apps/api (or deployed ./api) relative to the executable.
    QString apiDir;
    QString apiExe;
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir probeDir(appDir);
    for (int i = 0; i < 6; ++i) {
        const QString deployedApi = probeDir.filePath(QStringLiteral("api/DevDialogue.Api.exe"));
        if (QFileInfo::exists(deployedApi)) {
            apiDir = QFileInfo(deployedApi).absolutePath();
            apiExe = deployedApi;
            break;
        }
        const QString repoApi = probeDir.filePath(QStringLiteral("apps/api"));
        if (QFileInfo::exists(repoApi + QStringLiteral("/DevDialogue.Api.csproj"))) {
            apiDir = QDir(repoApi).absolutePath();
            const QString debugExe = apiDir + QStringLiteral("/bin/Debug/net9.0/DevDialogue.Api.exe");
            const QString releaseExe = apiDir + QStringLiteral("/bin/Release/net9.0/DevDialogue.Api.exe");
            if (QFileInfo::exists(debugExe)) {
                apiExe = debugExe;
            } else if (QFileInfo::exists(releaseExe)) {
                apiExe = releaseExe;
            }
            break;
        }
        if (!probeDir.cdUp()) {
            break;
        }
    }

    if (apiDir.isEmpty()) {
        return;
    }

    const QString listenUrl = QStringLiteral("http://%1:%2").arg(host).arg(port);
    auto* proc = new QProcess(this);
    m_localBackendProcess = proc;
    proc->setWorkingDirectory(apiDir);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("ASPNETCORE_ENVIRONMENT"), QStringLiteral("Development"));
    env.insert(QStringLiteral("Database__Provider"), QStringLiteral("Sqlite"));
    const bool hasLocalOverride = QFileInfo::exists(apiDir + QStringLiteral("/appsettings.Local.json"));
    if (!hasLocalOverride && env.value(QStringLiteral("AI__Provider")).isEmpty()) {
        env.insert(QStringLiteral("AI__Provider"), QStringLiteral("Ollama"));
    }
    if (!hasLocalOverride && env.value(QStringLiteral("AI__OllamaUrl")).isEmpty()) {
        env.insert(QStringLiteral("AI__OllamaUrl"), QStringLiteral("http://127.0.0.1:11434"));
    }
    if (!hasLocalOverride && env.value(QStringLiteral("AI__OllamaModel")).isEmpty()) {
        env.insert(QStringLiteral("AI__OllamaModel"), QStringLiteral("gemma4:e4b"));
    }
    proc->setProcessEnvironment(env);

#ifdef Q_OS_WIN
    proc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif

    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        if (m_localBackendProcess == proc) {
            m_localBackendProcess = nullptr;
        }
        proc->deleteLater();
    });

    if (!apiExe.isEmpty()) {
        proc->start(apiExe, {QStringLiteral("--urls"), listenUrl});
    } else {
        proc->start(QStringLiteral("dotnet"),
                    {QStringLiteral("run"), QStringLiteral("--no-build"), QStringLiteral("--urls"), listenUrl});
    }

    if (proc->waitForStarted(3000)) {
        m_backendBootAttempts = 0;
        m_backendBootTimer.start();
    } else {
        m_localBackendProcess = nullptr;
        proc->deleteLater();
    }

    // Parallel T=0 boot: start Ollama and begin direct VRAM preload concurrently with .NET API boot.
    startOllamaProcessIfInstalled();
    QTimer::singleShot(150, this, [this]() {
        if (m_localModelRequired && !m_modelLoadedInContext && !m_isLoadingModel && !m_isDownloadingModel) {
            preloadLocalModel();
        }
    });
}

bool BackendStatusViewModel::isOffline() const {
    return m_apiClient && !m_apiClient->isOnline();
}

void BackendStatusViewModel::checkHealth() {
    checkAllServices();
}

void BackendStatusViewModel::setManagingServices(bool managing, const QString& actionText) {
    if (m_isManagingServices != managing || m_servicesActionText != actionText) {
        m_isManagingServices = managing;
        m_servicesActionText = actionText;
        emit localModelChanged();
    }
}

void BackendStatusViewModel::startOllamaProcessIfInstalled() {
    QPointer<BackendStatusViewModel> self(this);
    probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 11434, 140, [self](bool open) {
        if (!self) {
            return;
        }
        if (open) {
            self->m_ollamaRunning = true;
            return;
        }
        const QString ollamaExe = findOllamaBinaryPath();
        if (ollamaExe.isEmpty()) {
            return;
        }
        auto* proc = new QProcess(self.data());
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("OLLAMA_ORIGINS"), QStringLiteral("*"));
        env.insert(QStringLiteral("OLLAMA_FLASH_ATTENTION"), QStringLiteral("1"));
        env.insert(QStringLiteral("OLLAMA_KV_CACHE_TYPE"), QStringLiteral("q8_0"));
        env.insert(QStringLiteral("OLLAMA_KEEP_ALIVE"), QStringLiteral("30m"));
        proc->setProcessEnvironment(env);
#ifdef Q_OS_WIN
        proc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            args->flags |= CREATE_NO_WINDOW;
        });
#endif
        connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
        proc->start(ollamaExe, {QStringLiteral("serve")});
    });
}

void BackendStatusViewModel::start3DServersLocallyIfPresent() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir probeDir(appDir);
    QString avatarDir;
    for (int i = 0; i < 6; ++i) {
        const QString candidate = probeDir.filePath(QStringLiteral("3D Face Import"));
        if (QFileInfo::exists(candidate + QStringLiteral("/model.html"))) {
            avatarDir = QDir(candidate).absolutePath();
            break;
        }
        if (!probeDir.cdUp()) {
            break;
        }
    }
    if (avatarDir.isEmpty()) {
        return;
    }

    QString pythonExe = avatarDir + QStringLiteral("/.venv/Scripts/python.exe");
    if (!QFileInfo::exists(pythonExe)) {
        pythonExe = QStringLiteral("B:/PROJECTS/models/3dface/.venv/Scripts/python.exe");
    }
    if (!QFileInfo::exists(pythonExe)) {
        pythonExe = QStandardPaths::findExecutable(QStringLiteral("python"));
    }
    if (pythonExe.isEmpty()) {
        return;
    }

    QPointer<BackendStatusViewModel> self(this);
    probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 8080, 120, [self, avatarDir, pythonExe](bool open) {
        if (!self || open) {
            return;
        }
        auto* httpProc = new QProcess(self.data());
        httpProc->setWorkingDirectory(avatarDir);
#ifdef Q_OS_WIN
        httpProc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            args->flags |= CREATE_NO_WINDOW;
        });
#endif
        connect(httpProc, &QProcess::finished, httpProc, &QObject::deleteLater);
        httpProc->start(pythonExe, {QStringLiteral("-m"), QStringLiteral("http.server"), QStringLiteral("8080")});
    });

    const QString ttsScript = avatarDir + QStringLiteral("/tools/tts_backend.py");
    if (QFileInfo::exists(ttsScript)) {
        probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 8085, 120, [self, avatarDir, pythonExe, ttsScript](bool open) {
            if (!self || open) {
                return;
            }
            auto* ttsProc = new QProcess(self.data());
            ttsProc->setWorkingDirectory(avatarDir);
#ifdef Q_OS_WIN
            ttsProc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
                args->flags |= CREATE_NO_WINDOW;
            });
#endif
            connect(ttsProc, &QProcess::finished, ttsProc, &QObject::deleteLater);
            ttsProc->start(pythonExe, {ttsScript, QStringLiteral("8085")});
        });
    }
}

void BackendStatusViewModel::ensureAllServicesRunning() {
    setManagingServices(true, tr("Перевірка та запуск Backend, 3D-серверів і моделей..."));
    ensureLocalBackendRunning();
    if (m_localModelRequired && isLocalApi()) {
        startOllamaProcessIfInstalled();
    }
    if (isLocalApi()) {
        start3DServersLocallyIfPresent();
    }

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthServicesEnsure,
            nlohmann::json::object(),
            [self](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                    self->applyStatusJson(*json);
                } else {
                    self->refreshLocalModelStatus();
                }
                self->setManagingServices(false);
            });
    } else {
        if (m_apiClient) {
            m_apiClient->performHealthCheck();
        }
        refreshLocalModelStatus();
        QTimer::singleShot(1400, this, [this]() {
            refreshLocalModelStatus();
            setManagingServices(false);
        });
    }
}

void BackendStatusViewModel::checkAllServices() {
    if (!m_apiClient) {
        return;
    }
    setChecking(true);
    setManagingServices(true, tr("Перевірка стану серверів, 3D-моделі та AI-моделей..."));
    m_apiClient->performHealthCheck();
    refreshDbMode();
    refreshLocalModelStatus();
    QTimer::singleShot(CheckingIndicatorMs, this, [this]() {
        setChecking(false);
        setManagingServices(false);
    });
}

void BackendStatusViewModel::restartApiBackend() {
    setManagingServices(true, tr("Перезапуск основного API Backend (:5238)..."));
    if (m_localBackendProcess && m_localBackendProcess->state() != QProcess::NotRunning) {
        // waitForFinished() runs the finished handler, which clears m_localBackendProcess.
        QProcess* proc = m_localBackendProcess;
        proc->terminate();
        if (!proc->waitForFinished(800)) {
            proc->kill();
            proc->waitForFinished(400);
        }
        proc->deleteLater();
        m_localBackendProcess = nullptr;
    }
#ifdef Q_OS_WIN
    QProcess::execute(QStringLiteral("taskkill"), {QStringLiteral("/F"), QStringLiteral("/IM"), QStringLiteral("DevDialogue.Api.exe")});
#endif
    QTimer::singleShot(350, this, [this]() {
        ensureLocalBackendRunning();
        QTimer::singleShot(1600, this, [this]() {
            if (m_apiClient) {
                m_apiClient->performHealthCheck();
            }
            refreshLocalModelStatus();
            emit avatarReloadRequested();
            setManagingServices(false);
        });
    });
}

void BackendStatusViewModel::restartAvatarServers() {
    setManagingServices(true, tr("Перезапуск серверів 3D-моделі (:8080 / :8085 / WebView2)..."));
    start3DServersLocallyIfPresent();
    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body{{"target", "avatar"}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthServicesRestart,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                    self->applyStatusJson(*json);
                }
                emit self->avatarReloadRequested();
                self->setManagingServices(false);
            });
    } else {
        emit avatarReloadRequested();
        QTimer::singleShot(800, this, [this]() {
            refreshLocalModelStatus();
            setManagingServices(false);
        });
    }
}

void BackendStatusViewModel::restartLocalModels() {
    setManagingServices(true, tr("Перезапуск Ollama (:11434 · %1) та Parakeet STT...").arg(m_localModelName));
    startOllamaProcessIfInstalled();
    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body{{"target", "models"}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthServicesRestart,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                    self->applyStatusJson(*json);
                }
                self->setManagingServices(false);
            });
    } else {
        QTimer::singleShot(1000, this, [this]() {
            checkDirectOllamaStatus();
            setManagingServices(false);
        });
    }
}

void BackendStatusViewModel::restartAllServices() {
    setManagingServices(true, tr("Повний перезапуск Backend, 3D-серверів та локальних моделей..."));
    ensureLocalBackendRunning();
    startOllamaProcessIfInstalled();
    start3DServersLocallyIfPresent();

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body{{"target", "all"}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthServicesRestart,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                    self->applyStatusJson(*json);
                } else {
                    self->refreshLocalModelStatus();
                }
                emit self->avatarReloadRequested();
                self->setManagingServices(false);
            });
    } else {
        restartApiBackend();
    }
}

void BackendStatusViewModel::refreshDbMode() {
    if (!m_apiClient || !m_apiClient->isOnline()) {
        return;
    }
    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->get<models::DbModeStatus>(
        network::endpoints::api::HealthDbMode,
        [self](const std::variant<models::DbModeStatus, models::ApiError>& result) {
            if (!self) {
                return;
            }
            if (const auto* status = std::get_if<models::DbModeStatus>(&result)) {
                QString provider = QString::fromStdString(status->database);
                if (!status->cipher.empty()) {
                    provider += QStringLiteral(" (") + QString::fromStdString(status->cipher) + QStringLiteral(")");
                }
                self->applyDbMode(status->useSqlite, provider);
            }
        });
}

void BackendStatusViewModel::toggleDatabaseMode() {
    if (!m_apiClient || !m_apiClient->isOnline() || m_isSwitchingDb) {
        return;
    }
    setSwitchingDb(true);
    models::DbModeSwitchRequest req;
    req.provider = m_useSqlite ? "default" : "sqlite";

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->post<models::DbModeSwitchRequest, models::DbModeStatus>(
        network::endpoints::api::HealthDbMode,
        req,
        [self](const std::variant<models::DbModeStatus, models::ApiError>& result) {
            if (!self) {
                return;
            }
            self->setSwitchingDb(false);
            if (std::holds_alternative<models::DbModeStatus>(result)) {
                self->refreshDbMode();
            }
        });
}

void BackendStatusViewModel::setChecking(bool checking) {
    if (m_isChecking != checking) {
        m_isChecking = checking;
        emit checkingChanged();
    }
}

void BackendStatusViewModel::setSwitchingDb(bool switching) {
    if (m_isSwitchingDb != switching) {
        m_isSwitchingDb = switching;
        emit dbSwitchingChanged();
    }
}

void BackendStatusViewModel::applyDbMode(bool useSqlite, const QString& provider) {
    if (m_useSqlite != useSqlite || m_databaseProvider != provider) {
        m_useSqlite = useSqlite;
        m_databaseProvider = provider;
        emit dbModeChanged();
    }
}

void BackendStatusViewModel::refreshDebugInfo() {
    if (!m_apiClient) {
        return;
    }
    m_isDebugLoading = true;
    emit debugInfoChanged();

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->get<nlohmann::json>(
        network::endpoints::api::HealthDebugInfo,
        [self](const std::variant<nlohmann::json, models::ApiError>& result) {
            if (!self) {
                return;
            }
            self->m_isDebugLoading = false;
            if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                QVariantMap dbMap;
                if (json->contains("database") && json->at("database").is_object()) {
                    const auto& db = json->at("database");
                    dbMap["mode"] = QString::fromStdString(db.value("mode", ""));
                    dbMap["provider"] = QString::fromStdString(db.value("provider", ""));
                    dbMap["useSqlite"] = db.value("useSqlite", false);
                    dbMap["encrypted"] = db.value("encrypted", false);
                    dbMap["canConnect"] = db.value("canConnect", false);
                    dbMap["cipher"] = db.contains("cipher") && !db.at("cipher").is_null()
                        ? QString::fromStdString(db.at("cipher").get<std::string>())
                        : QString();
                    dbMap["sqliteFile"] = QString::fromStdString(db.value("sqliteFile", ""));
                    if (db.contains("counts") && db.at("counts").is_object()) {
                        const auto& counts = db.at("counts");
                        dbMap["usersCount"] = counts.value("users", 0);
                        dbMap["interviewsCount"] = counts.value("interviews", 0);
                        dbMap["questionsCount"] = counts.value("questions_bank", 0);
                    }
                }
                self->m_debugDatabase = dbMap;

                QVariantMap aiMap;
                if (json->contains("ai") && json->at("ai").is_object()) {
                    const auto& ai = json->at("ai");
                    aiMap["provider"] = QString::fromStdString(ai.value("provider", ""));
                    aiMap["model"] = QString::fromStdString(ai.value("model", ""));
                    aiMap["baseUrl"] = QString::fromStdString(ai.value("baseUrl", ""));
                    aiMap["hasApiKey"] = ai.value("hasApiKey", false);
                    aiMap["bypassLocalModels"] = ai.value("bypassLocalModels", false);
                    aiMap["ollamaUrl"] = QString::fromStdString(ai.value("ollamaUrl", ""));
                }
                self->m_debugAi = aiMap;

                QVariantList poolList;
                if (json->contains("questionsPool") && json->at("questionsPool").is_array()) {
                    for (const auto& item : json->at("questionsPool")) {
                        QVariantMap q;
                        q["direction"] = QString::fromStdString(item.value("direction", ""));
                        q["level"] = QString::fromStdString(item.value("level", ""));
                        q["topic"] = QString::fromStdString(item.value("topic", ""));
                        q["questionText"] = QString::fromStdString(item.value("questionText", ""));
                        q["hasExpectedAnswer"] = item.value("hasExpectedAnswer", false);
                        poolList.append(q);
                    }
                }
                self->m_debugQuestionsPool = poolList;

                QVariantList traceList;
                if (json->contains("recentTrace") && json->at("recentTrace").is_array()) {
                    for (const auto& t : json->at("recentTrace")) {
                        QVariantMap entry;
                        entry["timestamp"] = QString::fromStdString(t.value("timestamp", ""));
                        entry["stage"] = QString::fromStdString(t.value("stage", ""));
                        entry["detail"] = QString::fromStdString(t.value("detail", ""));
                        traceList.append(entry);
                    }
                }
                self->m_debugTrace = traceList;
            }
            emit self->debugInfoChanged();
        });
}

void BackendStatusViewModel::switchAiMode(const QString& provider, bool bypassLocalModels) {
    if (!m_apiClient || !m_apiClient->isOnline() || m_isSwitchingAi) {
        return;
    }
    m_isSwitchingAi = true;
    emit aiSwitchingChanged();

    nlohmann::json body{
        {"bypassLocalModels", bypassLocalModels}
    };
    if (!provider.trimmed().isEmpty()) {
        body["provider"] = provider.trimmed().toStdString();
    }

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::HealthAiMode,
        body,
        [self](const std::variant<nlohmann::json, models::ApiError>& result) {
            if (!self) {
                return;
            }
            self->m_isSwitchingAi = false;
            emit self->aiSwitchingChanged();
            if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                self->applyStatusJson(*json);
                self->refreshDebugInfo();
            }
        });
}

void BackendStatusViewModel::toggleBypassLocalModels() {
    switchAiMode(QString(), !m_bypassLocalModels);
}

void BackendStatusViewModel::applyStatusJson(const nlohmann::json& json) {
    const QString provider = QString::fromStdString(json.value("aiProvider", "Ollama"));
    const bool required = json.value("required", true);
    const bool bypassLocal = json.value("bypassLocalModels", false);
    const bool hasCloudKey = json.value("hasCloudApiKey", false);
    const bool downloaded = json.value("modelDownloaded", false);
    const bool downloading = json.value("isDownloading", false);
    const int progress = json.value("downloadProgress", downloaded ? 100 : 0);
    const QString model = QString::fromStdString(json.value("model", "gemma4:e4b"));
    const QString downloadingModel = QString::fromStdString(json.value("downloadingModel", ""));
    const QString status = QString::fromStdString(json.value("statusText", ""));
    const QString error = QString::fromStdString(json.value("error", ""));

    QStringList installedList;
    if (json.contains("installedModels") && json["installedModels"].is_array()) {
        for (const auto& item : json["installedModels"]) {
            if (item.is_string()) {
                const QString m = QString::fromStdString(item.get<std::string>()).trimmed();
                if (!m.isEmpty()) {
                    installedList.append(m);
                }
            }
        }
    }
    if (downloaded && !installedList.contains(model, Qt::CaseInsensitive)) {
        installedList.append(model);
    }
    // Always merge with Ollama manifests on disk so switching accounts or transient API restarts
    // never flip an already-downloaded model back to "Download".
    for (const QString& tag : {QStringLiteral("qwen2.5:1.5b"), QStringLiteral("gemma3:4b"), QStringLiteral("gemma4:e4b")}) {
        const QStringList parts = tag.split(QLatin1Char(':'));
        const QString repo = parts.value(0);
        const QString tagPart = parts.size() > 1 ? parts.value(1) : QStringLiteral("latest");
        const QString manifestPath = QDir::homePath()
            + QStringLiteral("/.ollama/models/manifests/registry.ollama.ai/library/")
            + repo + QLatin1Char('/') + tagPart;
        if (QFileInfo::exists(manifestPath) && !installedList.contains(tag, Qt::CaseInsensitive)) {
            installedList.append(tag);
        }
    }
    m_installedModels = installedList;
    if (!installedList.isEmpty() && !installedList.contains(m_localModelName, Qt::CaseInsensitive)
        && !installedList.contains(model, Qt::CaseInsensitive)) {
        m_localModelName = installedList.first();
    }
    m_downloadingModel = downloading ? downloadingModel : QString();

    m_aiProvider = provider;
    m_localModelRequired = required;
    m_bypassLocalModels = bypassLocal;
    m_hasCloudApiKey = hasCloudKey;

    // Never call blocking isTcpPortOpen() inside json.value() default arguments —
    // C++ evaluates default arguments eagerly even when the key exists, freezing the UI thread!
    if (json.contains("ollamaRunning") && json["ollamaRunning"].is_boolean()) {
        m_ollamaRunning = json["ollamaRunning"].get<bool>();
    } else {
        QPointer<BackendStatusViewModel> self(this);
        probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 11434, 150, [self](bool open) {
            if (self && self->m_ollamaRunning != open) {
                self->m_ollamaRunning = open;
                emit self->localModelChanged();
            }
        });
    }
    m_modelLoadedInContext = json.value("modelLoadedInContext", false);
    m_isLoadingModel = json.value("isLoadingModel", false);
    if (!required) {
        m_modelLoadedInContext = true;
        m_isLoadingModel = false;
    }
    if (!error.isEmpty()) {
        m_preloadAttempted = false;
    }

    m_avatarServerReady = json.value("avatarServerReady", true);
    if (json.contains("avatarHttp8080Running") && json["avatarHttp8080Running"].is_boolean()) {
        m_avatarHttp8080Running = json["avatarHttp8080Running"].get<bool>();
    } else {
        QPointer<BackendStatusViewModel> self(this);
        probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 8080, 150, [self](bool open) {
            if (self && self->m_avatarHttp8080Running != open) {
                self->m_avatarHttp8080Running = open;
                emit self->localModelChanged();
            }
        });
    }
    if (json.contains("avatarTts8085Running") && json["avatarTts8085Running"].is_boolean()) {
        m_avatarTts8085Running = json["avatarTts8085Running"].get<bool>();
    } else {
        QPointer<BackendStatusViewModel> self(this);
        probeTcpPortAsync(this, QStringLiteral("127.0.0.1"), 8085, 150, [self](bool open) {
            if (self && self->m_avatarTts8085Running != open) {
                self->m_avatarTts8085Running = open;
                emit self->localModelChanged();
            }
        });
    }
    m_rhubarbAvailable = json.value("rhubarbAvailable", true);
    if (json.contains("avatarStatusText") && json["avatarStatusText"].is_string()) {
        m_avatarStatusText = QString::fromStdString(json.value("avatarStatusText", ""));
    }
    m_sttModelReady = json.value("sttModelReady", false);
    m_sttModelInitialized = json.value("sttModelInitialized", false);
    m_sttDownloading = json.value("sttDownloading", false);
    m_sttDownloadProgress = json.value("sttDownloadProgress", m_sttModelReady ? 100 : 0);
    m_sttInitializing = json.value("sttInitializing", false);
    m_sttError = QString::fromStdString(json.value("sttError", ""));
    if (json.contains("sttModelName") && json["sttModelName"].is_string()) {
        m_sttModelName = QString::fromStdString(json.value("sttModelName", "parakeet-tdt-0.6b-v3"));
    }

    const bool localApi = isLocalApi();
    if (!localApi) {
        m_sttModelReady = true;
        m_sttModelInitialized = true;
        m_sttDownloading = false;
        m_sttInitializing = false;
        m_sttError.clear();
    }

    const bool ready = !required || downloaded;
    applyLocalModelState(ready, true, downloading, progress, model, status, error);
    if (localApi && ready && !downloading && !m_modelLoadedInContext && !m_isLoadingModel && !m_preloadAttempted && error.isEmpty()) {
        if (!m_ollamaRunning) {
            startOllamaProcessIfInstalled();
        }
        m_preloadAttempted = true;
        preloadLocalModel();
    }
    const bool sttStillPreparing = localApi && required && (!m_sttModelInitialized) && m_sttError.isEmpty();
    if (downloading || (localApi && (m_sttDownloading || m_sttInitializing || sttStillPreparing))
        || (localApi && ready && !m_modelLoadedInContext && m_isLoadingModel)) {
        if (!m_modelPollTimer.isActive()) {
            m_modelPollTimer.start();
        }
    } else {
        m_modelPollTimer.stop();
    }
}

void BackendStatusViewModel::refreshLocalModelStatus() {
    if (!m_apiClient) {
        return;
    }

    if (!m_apiClient->isOnline()) {
        if (isLocalApi()) {
            checkDirectOllamaStatus();
        } else {
            m_localModelRequired = false;
            m_modelLoadedInContext = true;
            m_sttModelReady = true;
            m_sttModelInitialized = true;
            applyLocalModelState(true, true, false, 100, m_localModelName, tr("Ready"), QString());
        }
        return;
    }

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->get<nlohmann::json>(
        network::endpoints::api::HealthLocalModel,
        [self](const std::variant<nlohmann::json, models::ApiError>& result) {
            if (!self) {
                return;
            }
            if (const auto* json = std::get_if<nlohmann::json>(&result)) {
                self->applyStatusJson(*json);
                return;
            }
            if (self->isLocalApi()) {
                self->checkDirectOllamaStatus();
            } else {
                // Remote API handles AI/STT on the server; never block interviews on local Ollama.
                self->m_localModelRequired = false;
                self->m_modelLoadedInContext = true;
                self->m_sttModelReady = true;
                self->m_sttModelInitialized = true;
                self->applyLocalModelState(true, true, false, 100, self->m_localModelName, tr("Ready"), QString());
            }
        });
}

void BackendStatusViewModel::downloadLocalModel(const QString& modelName) {
    if (m_isDownloadingModel) {
        return;
    }

    const QString targetModel = modelName.trimmed().isEmpty() ? m_localModelName : modelName.trimmed();
    m_downloadingModel = targetModel;
    m_preloadAttempted = false;
    m_localModelError.clear();

    if (m_apiClient && m_apiClient->isOnline()) {
        applyLocalModelState(m_localModelReady, true, true, 2, m_localModelName,
                             tr("Завантаження %1...").arg(targetModel), QString());
        if (!m_modelPollTimer.isActive()) {
            m_modelPollTimer.start();
        }
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json reqBody = {{"model", targetModel.toStdString()}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthLocalModelDownload,
            reqBody,
            [self, targetModel](const std::variant<nlohmann::json, models::ApiError>& result) {
                if (!self) {
                    return;
                }
                if (const auto* err = std::get_if<models::ApiError>(&result)) {
                    self->m_modelPollTimer.stop();
                    self->m_downloadingModel.clear();
                    self->applyLocalModelState(false, true, false, 0, self->m_localModelName,
                                               tr("Помилка завантаження"), QString::fromStdString(err->message));
                    return;
                }
                self->refreshLocalModelStatus();
            });
        return;
    }

    // Fallback when API backend is offline: run scripts/install-local-model.ps1 or ollama pull locally.
    if (m_localDownloadProcess) {
        return;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList scriptCandidates = {
        appDir + QStringLiteral("/install-local-model.ps1"),
        appDir + QStringLiteral("/../../scripts/install-local-model.ps1"),
        appDir + QStringLiteral("/../../../scripts/install-local-model.ps1")
    };
    QString scriptPath;
    for (const QString& candidate : scriptCandidates) {
        if (QFileInfo::exists(candidate)) {
            scriptPath = QFileInfo(candidate).canonicalFilePath();
            break;
        }
    }

    m_localDownloadProcess = new QProcess(this);
    QPointer<BackendStatusViewModel> self(this);
    connect(m_localDownloadProcess, &QProcess::finished, this,
            [self, targetModel](int exitCode, QProcess::ExitStatus status) {
                if (!self) {
                    return;
                }
                if (self->m_localDownloadProcess) {
                    self->m_localDownloadProcess->deleteLater();
                    self->m_localDownloadProcess = nullptr;
                }
                self->m_downloadingModel.clear();
                if (status != QProcess::NormalExit || exitCode != 0) {
                    self->applyLocalModelState(false, true, false, 0, self->m_localModelName,
                                               tr("Помилка завантаження"),
                                               tr("Local model installer exited with code %1.").arg(exitCode));
                } else {
                    self->m_localModelName = targetModel;
                    if (!self->m_installedModels.contains(targetModel, Qt::CaseInsensitive)) {
                        self->m_installedModels.append(targetModel);
                    }
                    self->checkDirectOllamaStatus();
                }
            });

    applyLocalModelState(false, true, true, 10, m_localModelName,
                         tr("Завантаження %1...").arg(targetModel), QString());

    if (!scriptPath.isEmpty()) {
        m_localDownloadProcess->start(QStringLiteral("powershell.exe"),
                                      {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"),
                                       QStringLiteral("Bypass"), QStringLiteral("-File"), scriptPath,
                                       QStringLiteral("-Model"), targetModel});
    } else {
        m_localDownloadProcess->start(QStringLiteral("ollama"), {QStringLiteral("pull"), targetModel});
    }

    if (!m_localDownloadProcess->waitForStarted(3000)) {
        m_localDownloadProcess->deleteLater();
        m_localDownloadProcess = nullptr;
        m_downloadingModel.clear();
        applyLocalModelState(false, true, false, 0, m_localModelName,
                             tr("Помилка завантаження"),
                             tr("Could not launch PowerShell or Ollama installer."));
    }
}

void BackendStatusViewModel::selectLocalModel(const QString& modelName) {
    const QString trimmed = modelName.trimmed();
    if (trimmed.isEmpty() || m_isDownloadingModel) {
        return;
    }

    m_localModelName = trimmed;
    m_modelLoadedInContext = false;
    m_isLoadingModel = true;
    m_preloadAttempted = true;
    m_localModelError.clear();
    m_lastAnnouncedModelState = QStringLiteral("loading");
    emit localModelChanged();

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body = {{"model", trimmed.toStdString()}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthLocalModelSelect,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& res) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                    self->applyStatusJson(*json);
                } else if (const auto* err = std::get_if<models::ApiError>(&res)) {
                    self->m_isLoadingModel = false;
                    self->m_preloadAttempted = false;
                    self->m_localModelError = QString::fromStdString(err->message);
                    self->emit localModelChanged();
                }
                if (!self->m_modelPollTimer.isActive() && !self->m_modelLoadedInContext) {
                    self->m_modelPollTimer.start();
                }
            });
        return;
    }

    preloadLocalModel();
    if (!m_modelPollTimer.isActive()) {
        m_modelPollTimer.start();
    }
}

void BackendStatusViewModel::deleteLocalModel(const QString& modelName) {
    const QString trimmed = modelName.trimmed();
    if (trimmed.isEmpty() || m_isDownloadingModel || m_isDeletingModel) {
        return;
    }

    m_isDeletingModel = true;
    m_deletingModel = trimmed;
    m_localModelError.clear();
    emit localModelChanged();

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body = {{"model", trimmed.toStdString()}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::HealthLocalModelDelete,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& res) {
                if (!self) {
                    return;
                }
                self->m_isDeletingModel = false;
                self->m_deletingModel.clear();
                if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                    self->applyStatusJson(*json);
                } else if (const auto* err = std::get_if<models::ApiError>(&res)) {
                    self->m_localModelError = QString::fromStdString(err->message);
                    self->emit localModelChanged();
                }
                self->detectHardwareAndRecommend();
            });
        return;
    }

    // Offline fallback: run `ollama rm <model>` directly
    QPointer<BackendStatusViewModel> self(this);
    auto* proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [self, proc, trimmed](int exitCode, QProcess::ExitStatus) {
        proc->deleteLater();
        if (!self) {
            return;
        }
        self->m_isDeletingModel = false;
        self->m_deletingModel.clear();
        if (exitCode == 0) {
            self->m_installedModels.removeAll(trimmed);
            if (self->m_localModelName.compare(trimmed, Qt::CaseInsensitive) == 0) {
                self->m_localModelReady = false;
                self->m_modelLoadedInContext = false;
                if (!self->m_installedModels.isEmpty()) {
                    self->m_localModelName = self->m_installedModels.first();
                    self->m_localModelReady = true;
                }
            }
        } else {
            self->m_localModelError = tr("Не вдалося видалити модель %1.").arg(trimmed);
        }
        self->emit localModelChanged();
        self->detectHardwareAndRecommend();
    });
    proc->start(QStringLiteral("ollama"), {QStringLiteral("rm"), trimmed});
}

QString BackendStatusViewModel::recommendModelForSpecs(int ramGb, int vramGb) {
    if ((ramGb >= 16 && vramGb >= 8) || ramGb >= 24) {
        return QStringLiteral("gemma4:e4b");
    }
    if (ramGb >= 10 || vramGb >= 4) {
        return QStringLiteral("gemma3:4b");
    }
    return QStringLiteral("qwen2.5:1.5b");
}

void BackendStatusViewModel::detectHardwareAndRecommend() {
    int ramGb = 8;
    int vramGb = 0;
    QString gpuName;

#ifdef Q_OS_WIN
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        const double gb = static_cast<double>(mem.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
        ramGb = std::max(1, static_cast<int>(std::round(gb)));
    }

    using CreateDXGIFactory1Fn = HRESULT (WINAPI*)(REFIID, void**);
    HMODULE dxgiMod = GetModuleHandleW(L"dxgi.dll");
    if (!dxgiMod) {
        dxgiMod = LoadLibraryW(L"dxgi.dll");
    }
    if (dxgiMod) {
        const auto createFactory = reinterpret_cast<CreateDXGIFactory1Fn>(
            reinterpret_cast<void*>(GetProcAddress(dxgiMod, "CreateDXGIFactory1")));
        static const GUID kIidIDXGIFactory1 = {
            0x770aae78, 0xf26f, 0x4dba, {0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87}
        };
        if (createFactory) {
            IDXGIFactory1* factory = nullptr;
            if (SUCCEEDED(createFactory(kIidIDXGIFactory1, reinterpret_cast<void**>(&factory))) && factory) {
                SIZE_T bestVramBytes = 0;
                QString bestGpu;
                IDXGIAdapter1* adapter = nullptr;
                for (UINT idx = 0; factory->EnumAdapters1(idx, &adapter) != DXGI_ERROR_NOT_FOUND; ++idx) {
                    if (!adapter) {
                        continue;
                    }
                    DXGI_ADAPTER_DESC1 desc{};
                    if (SUCCEEDED(adapter->GetDesc1(&desc))) {
                        const bool isSoftware = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
                        const QString name = QString::fromWCharArray(desc.Description).trimmed();
                        if (!isSoftware && desc.DedicatedVideoMemory >= bestVramBytes) {
                            bestVramBytes = desc.DedicatedVideoMemory;
                            bestGpu = name;
                        }
                    }
                    adapter->Release();
                    adapter = nullptr;
                }
                factory->Release();
                if (!bestGpu.isEmpty()) {
                    gpuName = bestGpu;
                    vramGb = static_cast<int>(std::round(static_cast<double>(bestVramBytes) / (1024.0 * 1024.0 * 1024.0)));
                }
            }
        }
    }
#endif

    const QStorageInfo storage(QDir::homePath());
    const int freeDiskGb = storage.isValid()
        ? static_cast<int>(std::max<qint64>(0, storage.bytesAvailable() / (1024LL * 1024LL * 1024LL)))
        : 0;

    m_ramGb = ramGb;
    m_vramGb = vramGb;
    m_freeDiskGb = freeDiskGb;
    m_gpuName = gpuName;
    m_recommendedModelTag = recommendModelForSpecs(ramGb, vramGb);
    m_hardwareAnalyzed = true;

    QString gpuLabel = gpuName.isEmpty()
        ? QStringLiteral("Integrated / CPU")
        : (vramGb > 0 ? QStringLiteral("%1 (%2 GB VRAM)").arg(gpuName).arg(vramGb) : gpuName);
    m_hardwareSummary = QStringLiteral("%1 GB RAM · %2 · %3 GB %4")
        .arg(ramGb)
        .arg(gpuLabel)
        .arg(freeDiskGb)
        .arg(QStringLiteral("вільно / free"));

    if (freeDiskGb > 0 && freeDiskGb < 7) {
        m_hardwareDiskWarning = tr("Мало вільного місця (%1 GB). Рекомендуємо легку модель qwen2.5:1.5b (~1.0 GB).").arg(freeDiskGb);
    } else {
        m_hardwareDiskWarning.clear();
    }

    emit hardwareInfoChanged();
}

QString BackendStatusViewModel::userProfileFilePath() const {
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) {
        base = QDir::homePath();
    }
    return QDir(base).filePath(QStringLiteral("DevDialogue/data/user_profile.json"));
}

bool BackendStatusViewModel::persistUserProfileLocal(const QVariantMap& profileMap) {
    const QString path = userProfileFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    auto toJsonArray = [](const QStringList& items) {
        nlohmann::json arr = nlohmann::json::array();
        for (const QString& s : items) {
            if (!s.trimmed().isEmpty()) {
                arr.push_back(s.trimmed().toStdString());
            }
        }
        return arr;
    };

    const nlohmann::json doc = {
        {"hasProfile", profileMap.value(QStringLiteral("hasProfile")).toBool()},
        {"adaptiveMode", profileMap.value(QStringLiteral("adaptiveMode")).toBool()},
        {"rawParagraph", profileMap.value(QStringLiteral("rawParagraph")).toString().toStdString()},
        {"targetRole", profileMap.value(QStringLiteral("targetRole")).toString().toStdString()},
        {"direction", profileMap.value(QStringLiteral("direction")).toString().toStdString()},
        {"level", profileMap.value(QStringLiteral("level")).toString().toStdString()},
        {"knownSkills", toJsonArray(profileMap.value(QStringLiteral("knownSkills")).toStringList())},
        {"unknownSkills", toJsonArray(profileMap.value(QStringLiteral("unknownSkills")).toStringList())},
        {"experienceSummary", profileMap.value(QStringLiteral("experienceSummary")).toString().toStdString()},
        {"editedSummary", profileMap.value(QStringLiteral("editedSummary")).toString().toStdString()},
        {"updatedAtUtc", profileMap.value(QStringLiteral("updatedAtUtc")).toString().toStdString()}
    };

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QByteArray bytes = QByteArray::fromStdString(doc.dump(2));
    return file.write(bytes) == bytes.size();
}

void BackendStatusViewModel::applyUserProfileJson(const nlohmann::json& j, bool persistLocal) {
    if (!j.is_object()) {
        return;
    }
    QVariantMap map;
    const bool hasProf = j.value("hasProfile", false);
    const bool adaptive = j.value("adaptiveMode", false) && hasProf;

    auto readStrList = [&](const char* key) {
        QStringList out;
        if (j.contains(key) && j[key].is_array()) {
            for (const auto& el : j[key]) {
                if (el.is_string()) {
                    const QString val = QString::fromStdString(el.get<std::string>()).trimmed();
                    if (!val.isEmpty()) {
                        out.append(val);
                    }
                }
            }
        }
        return out;
    };

    map[QStringLiteral("hasProfile")] = hasProf;
    map[QStringLiteral("adaptiveMode")] = adaptive;
    map[QStringLiteral("rawParagraph")] = QString::fromStdString(j.value("rawParagraph", ""));
    map[QStringLiteral("targetRole")] = QString::fromStdString(j.value("targetRole", ""));
    map[QStringLiteral("direction")] = QString::fromStdString(j.value("direction", "frontend"));
    map[QStringLiteral("level")] = QString::fromStdString(j.value("level", "junior"));
    map[QStringLiteral("knownSkills")] = readStrList("knownSkills");
    map[QStringLiteral("unknownSkills")] = readStrList("unknownSkills");
    map[QStringLiteral("experienceSummary")] = QString::fromStdString(j.value("experienceSummary", ""));
    map[QStringLiteral("editedSummary")] = QString::fromStdString(j.value("editedSummary", ""));
    map[QStringLiteral("updatedAtUtc")] = QString::fromStdString(j.value("updatedAtUtc", ""));

    m_hasUserProfile = hasProf;
    m_adaptiveMode = adaptive;
    m_userProfile = map;

    if (persistLocal) {
        persistUserProfileLocal(map);
    }
    emit userProfileChanged();
}

void BackendStatusViewModel::loadUserProfile() {
    QFile file(userProfileFilePath());
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = file.readAll();
        try {
            const auto parsed = nlohmann::json::parse(bytes.constData(), bytes.constData() + bytes.size());
            applyUserProfileJson(parsed, false);
        } catch (...) {
        }
    }

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        m_apiClient->get<nlohmann::json>(
            network::endpoints::api::Profile,
            [self](const std::variant<nlohmann::json, models::ApiError>& res) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                    self->applyUserProfileJson(*json, true);
                }
            });
    }
}

void BackendStatusViewModel::analyzeUserProfile(const QString& paragraph, const QString& language) {
    if (m_isAnalyzingProfile) {
        return;
    }
    const QString trimmed = paragraph.trimmed();
    const QString langNorm = language.trimmed().isEmpty() ? QStringLiteral("uk") : language.trimmed().toLower();
    const bool isUk = (langNorm != QLatin1String("en"));

    auto failProfileValidation = [this](const QString& msg) {
        m_profileError = msg;
        emit userProfileChanged();
        emit userProfileAnalyzed(false, m_profileError);
    };

    if (trimmed.length() < 20) {
        failProfileValidation(isUk
            ? tr("Опишіть себе детальніше (щонайменше 20 символів, 3+ слова): цільову роль, рівень та стек.")
            : tr("Please describe yourself in more detail (at least 20 characters, 3+ words): target role, level, and stack."));
        return;
    }

    const QStringList words = trimmed.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (words.size() < 3) {
        failProfileValidation(isUk
            ? tr("Додайте нормальний опис (щонайменше 3 слова): роль, рівень і технології.")
            : tr("Please enter a meaningful description (at least 3 words): role, level, and technologies."));
        return;
    }

    // Heuristic gibberish check (catches keyboard mash like "фщшпіщвптшішптв").
    int letterCount = 0;
    int vowelCount = 0;
    bool hasGibberishToken = false;
    static const QString kVowels = QStringLiteral("aeiouyаеєиіїоуюяёыэAEIOUYАЕЄИІЇОУЮЯЁЫЭ");
    static const QRegularExpression kRepeatedRun(QStringLiteral("(.)\\1{4,}"));
    for (const QString& w : words) {
        if (kRepeatedRun.match(w).hasMatch()) {
            hasGibberishToken = true;
            break;
        }
        int tokenLetters = 0;
        int tokenVowels = 0;
        for (const QChar ch : w) {
            if (ch.isLetter()) {
                ++tokenLetters;
                ++letterCount;
                if (kVowels.contains(ch)) {
                    ++tokenVowels;
                    ++vowelCount;
                }
            }
        }
        if (tokenLetters >= 12 && tokenVowels == 0) {
            hasGibberishToken = true;
            break;
        }
    }
    const double vowelRatio = letterCount > 0 ? static_cast<double>(vowelCount) / letterCount : 0.0;
    if (letterCount < 10 || vowelRatio < 0.14 || hasGibberishToken) {
        failProfileValidation(isUk
            ? tr("Текст схожий на випадковий набір символів. Напишіть 1 зрозумілий абзац: хто ви, який стек знаєте і яку роль шукаєте.")
            : tr("This text looks like random characters. Please write 1 clear paragraph about your role, level, and tech stack."));
        return;
    }

    m_isAnalyzingProfile = true;
    m_profileError.clear();
    emit userProfileChanged();

    QPointer<BackendStatusViewModel> self(this);
    auto runDirectOllamaFallback = [self, trimmed, isUk]() {
        if (!self) {
            return;
        }
        if (!isTcpPortOpen(QStringLiteral("127.0.0.1"), 11434, 250)) {
            self->m_isAnalyzingProfile = false;
            self->m_profileError = isUk
                ? tr("Локальна модель (Ollama) зараз недоступна. Перевірте, що модель активна.")
                : tr("Local model (Ollama) is currently unavailable. Make sure a model is active.");
            emit self->userProfileChanged();
            emit self->userProfileAnalyzed(false, self->m_profileError);
            return;
        }

        const QString systemPrompt = isUk
            ? QStringLiteral(
                "Ти — технічний кар'єрний аналітик. Проаналізуй короткий абзац кандидата про себе та поверни структуровану версію профілю.\n"
                "Якщо текст є беззмістовним набором літер, спамом, жартом або не описує навички/досвід/цільову роль кандидата, НЕ вигадуй профіль — поверни ТІЛЬКИ:\n"
                "{\"invalid\":true,\"reason\":\"Коротке пояснення українською, що потрібно написати про себе.\"}\n"
                "Інакше обов'язково поверни ТІЛЬКИ JSON із полями:\n"
                "{\"targetRole\":\"...\",\"direction\":\"frontend|backend|devops|qa|pm\",\"level\":\"junior|middle|senior\","
                "\"knownSkills\":[\"...\"],\"unknownSkills\":[\"...\"],\"experienceSummary\":\"...\",\"editedSummary\":\"2-4 речення українською\"}")
            : QStringLiteral(
                "You are a technical career analyst. Analyze the candidate's short paragraph.\n"
                "If the text is gibberish, random characters, spam, or unrelated to the candidate's skills/role/experience, do NOT invent a profile — return ONLY:\n"
                "{\"invalid\":true,\"reason\":\"Short explanation of what to write instead.\"}\n"
                "Otherwise return ONLY JSON:\n"
                "{\"targetRole\":\"...\",\"direction\":\"frontend|backend|devops|qa|pm\",\"level\":\"junior|middle|senior\","
                "\"knownSkills\":[\"...\"],\"unknownSkills\":[\"...\"],\"experienceSummary\":\"...\",\"editedSummary\":\"2-4 sentences in English\"}");

        const nlohmann::json ollamaPayload = {
            {"model", self->m_localModelName.toStdString()},
            {"messages", nlohmann::json::array({
                {{"role", "system"}, {"content", systemPrompt.toStdString()}},
                {{"role", "user"}, {"content", trimmed.toStdString()}}
            })},
            {"format", "json"},
            {"think", false},
            {"stream", false},
            {"keep_alive", "30m"},
            {"options", {{"temperature", 0.2}, {"num_predict", 420}, {"num_ctx", 4096}}}
        };

        auto* nam = new QNetworkAccessManager(self.data());
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/chat")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QNetworkReply* reply = nam->post(req, QByteArray::fromStdString(ollamaPayload.dump()));
        QObject::connect(reply, &QNetworkReply::finished, self.data(), [self, reply, nam, trimmed, isUk]() {
            const auto netErr = reply->error();
            const QString errStr = reply->errorString();
            const QByteArray bytes = reply->readAll();
            reply->deleteLater();
            nam->deleteLater();
            if (!self) {
                return;
            }
            self->m_isAnalyzingProfile = false;
            if (netErr != QNetworkReply::NoError) {
                self->m_profileError = isUk
                    ? tr("Не вдалося звернутися до локальної моделі: %1").arg(errStr)
                    : tr("Could not reach local model: %1").arg(errStr);
                emit self->userProfileChanged();
                emit self->userProfileAnalyzed(false, self->m_profileError);
                return;
            }

            try {
                const auto respJson = nlohmann::json::parse(bytes.constData(), bytes.constData() + bytes.size());
                std::string content;
                if (respJson.contains("message") && respJson["message"].is_object()) {
                    content = respJson["message"].value("content", "");
                } else if (respJson.contains("response") && respJson["response"].is_string()) {
                    content = respJson.value("response", "");
                }
                const auto start = content.find('{');
                const auto end = content.rfind('}');
                if (start == std::string::npos || end == std::string::npos || end <= start) {
                    throw std::runtime_error("Invalid JSON from local model");
                }
                auto parsed = nlohmann::json::parse(content.substr(start, end - start + 1));
                if (parsed.value("invalid", false)) {
                    const QString reason = QString::fromStdString(parsed.value("reason", "")).trimmed();
                    self->m_profileError = reason.isEmpty()
                        ? (isUk
                            ? tr("Не вдалося розпізнати опис кандидата. Напишіть 1 абзац про свою роль, рівень і стек.")
                            : tr("Could not recognize a candidate description. Please write 1 paragraph about your role, level, and stack."))
                        : reason;
                    emit self->userProfileChanged();
                    emit self->userProfileAnalyzed(false, self->m_profileError);
                    return;
                }
                parsed["hasProfile"] = true;
                parsed["adaptiveMode"] = self->m_adaptiveMode;
                parsed["rawParagraph"] = trimmed.toStdString();
                parsed["updatedAtUtc"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();
                self->m_profileError.clear();
                self->applyUserProfileJson(parsed, true);
                emit self->userProfileAnalyzed(true, QString());
            } catch (const std::exception&) {
                self->m_profileError = isUk
                    ? tr("Модель повернула некоректний формат профілю. Спробуйте ще раз.")
                    : tr("Model returned an invalid profile format. Please try again.");
                emit self->userProfileChanged();
                emit self->userProfileAnalyzed(false, self->m_profileError);
            }
        });
    };

    if (!m_apiClient) {
        runDirectOllamaFallback();
        return;
    }

    if (!m_apiClient->isOnline()) {
        ensureLocalBackendRunning();
        m_apiClient->performHealthCheck();
    }

    nlohmann::json body = {
        {"paragraph", trimmed.toStdString()},
        {"language", langNorm.toStdString()}
    };

    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::ProfileAnalyze,
        body,
        [self, runDirectOllamaFallback](const std::variant<nlohmann::json, models::ApiError>& res) {
            if (!self) {
                return;
            }
            if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                self->m_isAnalyzingProfile = false;
                self->m_profileError.clear();
                self->applyUserProfileJson(*json, true);
                emit self->userProfileAnalyzed(true, QString());
                return;
            }
            // Fallback directly to local Ollama when API server is unavailable or still warming up.
            runDirectOllamaFallback();
        });
}

void BackendStatusViewModel::saveManualUserProfile(const QVariantMap& fields) {
    QVariantMap merged = m_userProfile;
    merged[QStringLiteral("hasProfile")] = true;
    merged[QStringLiteral("adaptiveMode")] = m_adaptiveMode;
    merged[QStringLiteral("targetRole")] = fields.value(QStringLiteral("targetRole")).toString().trimmed();
    merged[QStringLiteral("direction")] = fields.value(QStringLiteral("direction")).toString().trimmed().toLower();
    merged[QStringLiteral("level")] = fields.value(QStringLiteral("level")).toString().trimmed().toLower();
    merged[QStringLiteral("knownSkills")] = fields.value(QStringLiteral("knownSkills")).toStringList();
    merged[QStringLiteral("unknownSkills")] = fields.value(QStringLiteral("unknownSkills")).toStringList();
    merged[QStringLiteral("experienceSummary")] = fields.value(QStringLiteral("experienceSummary")).toString().trimmed();
    merged[QStringLiteral("editedSummary")] = fields.value(QStringLiteral("editedSummary")).toString().trimmed();
    merged[QStringLiteral("updatedAtUtc")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    m_hasUserProfile = true;
    m_userProfile = merged;
    persistUserProfileLocal(merged);
    emit userProfileChanged();

    if (m_apiClient && m_apiClient->isOnline()) {
        auto toArr = [](const QStringList& list) {
            nlohmann::json arr = nlohmann::json::array();
            for (const QString& item : list) {
                if (!item.trimmed().isEmpty()) {
                    arr.push_back(item.trimmed().toStdString());
                }
            }
            return arr;
        };
        nlohmann::json body = {
            {"hasProfile", true},
            {"adaptiveMode", m_adaptiveMode},
            {"rawParagraph", merged.value(QStringLiteral("rawParagraph")).toString().toStdString()},
            {"targetRole", merged.value(QStringLiteral("targetRole")).toString().toStdString()},
            {"direction", merged.value(QStringLiteral("direction")).toString().toStdString()},
            {"level", merged.value(QStringLiteral("level")).toString().toStdString()},
            {"knownSkills", toArr(merged.value(QStringLiteral("knownSkills")).toStringList())},
            {"unknownSkills", toArr(merged.value(QStringLiteral("unknownSkills")).toStringList())},
            {"experienceSummary", merged.value(QStringLiteral("experienceSummary")).toString().toStdString()},
            {"editedSummary", merged.value(QStringLiteral("editedSummary")).toString().toStdString()},
            {"updatedAtUtc", merged.value(QStringLiteral("updatedAtUtc")).toString().toStdString()}
        };
        QPointer<BackendStatusViewModel> self(this);
        m_apiClient->put<nlohmann::json, nlohmann::json>(
            network::endpoints::api::Profile,
            body,
            [self](const std::variant<nlohmann::json, models::ApiError>& res) {
                if (!self) {
                    return;
                }
                if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                    self->applyUserProfileJson(*json, true);
                }
            });
    }
}

void BackendStatusViewModel::setAdaptiveModeAndRestart(bool enabled) {
    if (enabled && !m_hasUserProfile) {
        m_profileError = tr("Спочатку налаштуйте профіль через локальну модель.");
        emit userProfileChanged();
        return;
    }

    m_adaptiveMode = enabled;
    m_userProfile[QStringLiteral("adaptiveMode")] = enabled;
    persistUserProfileLocal(m_userProfile);
    emit userProfileChanged();

    auto triggerRestart = [this]() {
        unloadLocalModelSync();
        if (m_localBackendProcess && m_localBackendProcess->state() != QProcess::NotRunning) {
            m_localBackendProcess->terminate();
            if (!m_localBackendProcess->waitForFinished(1000)) {
                m_localBackendProcess->kill();
                m_localBackendProcess->waitForFinished(400);
            }
        }
        const QString exe = QCoreApplication::applicationFilePath();
        const QStringList args = QCoreApplication::arguments().mid(1);
        QProcess::startDetached(exe, args);
        QTimer::singleShot(250, qApp, &QCoreApplication::quit);
    };

    if (m_apiClient && m_apiClient->isOnline()) {
        QPointer<BackendStatusViewModel> self(this);
        nlohmann::json body = {{"enabled", enabled}};
        m_apiClient->post<nlohmann::json, nlohmann::json>(
            network::endpoints::api::ProfileAdaptiveMode,
            body,
            [self, triggerRestart](const std::variant<nlohmann::json, models::ApiError>&) {
                if (!self) {
                    return;
                }
                triggerRestart();
            });
        return;
    }

    triggerRestart();
}

void BackendStatusViewModel::checkDirectOllamaStatus() {
    auto hasManifestOnDisk = [](const QString& modelName) {
        const QStringList parts = modelName.split(QLatin1Char(':'));
        const QString repo = parts.value(0);
        const QString tag = parts.size() > 1 ? parts.value(1) : QStringLiteral("latest");
        const QString manifestPath = QDir::homePath()
            + QStringLiteral("/.ollama/models/manifests/registry.ollama.ai/library/")
            + repo + QLatin1Char('/') + tag;
        return QFileInfo::exists(manifestPath);
    };

    if (!m_apiClient) {
        const bool onDisk = hasManifestOnDisk(m_localModelName);
        applyLocalModelState(onDisk, true, false, onDisk ? 100 : 0, m_localModelName,
                             onDisk ? tr("Ready") : tr("Model not downloaded"), QString());
        return;
    }

    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/tags")));
    QPointer<BackendStatusViewModel> self(this);
    const QString targetModel = m_localModelName;
    m_apiClient->executeRawRequest(
        req, "GET", QByteArray(), 1500,
        [self, targetModel, hasManifestOnDisk](int statusCode, const QByteArray& data, const QString& netErr) {
            if (!self) {
                return;
            }
            bool found = false;
            if (netErr.isEmpty() && statusCode >= 200 && statusCode < 300) {
                self->m_ollamaRunning = true;
                QStringList installedList;
                try {
                    const auto parsed = nlohmann::json::parse(data.constData(), data.constData() + data.size());
                    if (parsed.contains("models") && parsed["models"].is_array()) {
                        for (const auto& item : parsed["models"]) {
                            const QString n = QString::fromStdString(item.value("name", "")).trimmed();
                            const QString m = QString::fromStdString(item.value("model", "")).trimmed();
                            if (!n.isEmpty() && !installedList.contains(n, Qt::CaseInsensitive)) {
                                installedList.append(n);
                            }
                            if (!m.isEmpty() && !installedList.contains(m, Qt::CaseInsensitive)) {
                                installedList.append(m);
                            }
                            if (n.compare(targetModel, Qt::CaseInsensitive) == 0
                                || m.compare(targetModel, Qt::CaseInsensitive) == 0) {
                                found = true;
                            }
                        }
                    }
                } catch (...) {
                }
                // Also union with known catalog manifests on disk in case Ollama hasn't indexed yet.
                for (const QString& tag : {QStringLiteral("qwen2.5:1.5b"), QStringLiteral("gemma3:4b"), QStringLiteral("gemma4:e4b")}) {
                    if (hasManifestOnDisk(tag) && !installedList.contains(tag, Qt::CaseInsensitive)) {
                        installedList.append(tag);
                    }
                }
                self->m_installedModels = installedList;
            } else {
                self->m_ollamaRunning = false;
                found = hasManifestOnDisk(targetModel);
                QStringList diskList;
                for (const QString& tag : {QStringLiteral("qwen2.5:1.5b"), QStringLiteral("gemma3:4b"), QStringLiteral("gemma4:e4b")}) {
                    if (hasManifestOnDisk(tag)) {
                        diskList.append(tag);
                    }
                }
                self->m_installedModels = diskList;
            }

            // Probe avatar helper ports asynchronously so UI animations never stall.
            probeTcpPortAsync(self.data(), QStringLiteral("127.0.0.1"), 8080, 150, [self](bool open) {
                if (!self) return;
                const bool prevReady = self->m_avatarServerReady;
                self->m_avatarHttp8080Running = open;
                self->m_avatarServerReady = self->m_avatarHttp8080Running || self->m_avatarTts8085Running || !self->isOffline();
                if (self->m_avatarServerReady != prevReady) {
                    emit self->localModelChanged();
                }
            });
            probeTcpPortAsync(self.data(), QStringLiteral("127.0.0.1"), 8085, 150, [self](bool open) {
                if (!self) return;
                const bool prevReady = self->m_avatarServerReady;
                self->m_avatarTts8085Running = open;
                self->m_avatarServerReady = self->m_avatarHttp8080Running || self->m_avatarTts8085Running || !self->isOffline();
                if (self->m_avatarServerReady != prevReady) {
                    emit self->localModelChanged();
                }
            });
            if (!self->isLocalApi()) {
                // Remote API mode does not run a local ASP.NET Parakeet STT service.
                self->m_sttModelReady = true;
                self->m_sttModelInitialized = true;
            }

            if (!found || !self->m_ollamaRunning) {
                self->m_modelLoadedInContext = false;
                self->applyLocalModelState(found, true, self->m_isDownloadingModel,
                                           found ? 100 : self->m_modelDownloadProgress,
                                           targetModel,
                                           found ? tr("Ready") : tr("Model not downloaded"),
                                           QString());
                return;
            }

            // Also verify whether the model is currently loaded in Ollama RAM/VRAM via /api/ps.
            QNetworkRequest psReq(QUrl(QStringLiteral("http://127.0.0.1:11434/api/ps")));
            self->m_apiClient->executeRawRequest(
                psReq, "GET", QByteArray(), 1200,
                [self, targetModel](int psCode, const QByteArray& psData, const QString& psErr) {
                    if (!self) {
                        return;
                    }
                    bool inContext = false;
                    QStringList otherLoadedModels;
                    if (psErr.isEmpty() && psCode >= 200 && psCode < 300) {
                        try {
                            const auto parsedPs = nlohmann::json::parse(psData.constData(), psData.constData() + psData.size());
                            if (parsedPs.contains("models") && parsedPs["models"].is_array()) {
                                for (const auto& item : parsedPs["models"]) {
                                    const QString name = QString::fromStdString(item.value("name", "")).trimmed();
                                    const QString model = QString::fromStdString(item.value("model", "")).trimmed();
                                    const QString loaded = !name.isEmpty() ? name : model;
                                    if (name.compare(targetModel, Qt::CaseInsensitive) == 0
                                        || model.compare(targetModel, Qt::CaseInsensitive) == 0) {
                                        inContext = true;
                                    } else if (!loaded.isEmpty() && !otherLoadedModels.contains(loaded, Qt::CaseInsensitive)) {
                                        otherLoadedModels.append(loaded);
                                    }
                                }
                            }
                        } catch (...) {
                        }
                    }
                    if (!otherLoadedModels.isEmpty()) {
                        self->evictOtherOllamaModels(otherLoadedModels);
                    }
                    self->m_modelLoadedInContext = inContext;
                    if (!inContext && !self->m_isLoadingModel && !self->m_preloadAttempted) {
                        self->m_preloadAttempted = true;
                        self->preloadLocalModel();
                    }
                    self->applyLocalModelState(true, true, self->m_isDownloadingModel,
                                               100,
                                               targetModel,
                                               inContext ? tr("Ready") : tr("Loading model into context..."),
                                               QString());
                });
        });
}

void BackendStatusViewModel::applyLocalModelState(bool ready, bool checked, bool downloading, int progress,
                                                  const QString& modelName, const QString& status, const QString& error) {
    m_localModelReady = ready;
    m_localModelChecked = checked;
    m_isDownloadingModel = downloading;
    m_modelDownloadProgress = progress;
    if (!modelName.isEmpty()) {
        m_localModelName = modelName;
    }
    m_localModelStatus = status;
    m_localModelError = error;

    const QString nextState = modelState();
    if (nextState != m_lastAnnouncedModelState && nextState != QStringLiteral("checking")) {
        const bool wasStartupLoading = (m_lastAnnouncedModelState == QStringLiteral("loading")
                                        || m_lastAnnouncedModelState == QStringLiteral("downloading")
                                        || m_lastAnnouncedModelState.isEmpty());
        m_lastAnnouncedModelState = nextState;
        if (nextState == QStringLiteral("ready") && wasStartupLoading) {
            emit modelStateTransitioned(nextState, m_localModelName);
        } else if (nextState == QStringLiteral("missing") || nextState == QStringLiteral("error")) {
            emit modelStateTransitioned(nextState, m_localModelError);
        }
    }

    emit localModelChanged();
}

QString BackendStatusViewModel::currentCommit() const {
#ifdef DEVDIALOGUE_GIT_COMMIT
    return QStringLiteral(DEVDIALOGUE_GIT_COMMIT);
#else
    return QStringLiteral("dev");
#endif
}

bool BackendStatusViewModel::isRemoteVersionNewer(const QString& remoteVersion, const QString& localVersion) {
    auto normalize = [](QString v) {
        v = v.trimmed();
        if (v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
            v.remove(0, 1);
        }
        const qsizetype dashIdx = v.indexOf(QLatin1Char('-'));
        if (dashIdx >= 0) {
            v = v.left(dashIdx);
        }
        return QVersionNumber::fromString(v);
    };

    const QVersionNumber remoteVer = normalize(remoteVersion);
    const QVersionNumber localVer = normalize(localVersion);
    if (remoteVer.isNull()) {
        return false;
    }
    if (localVer.isNull()) {
        return true;
    }
    return QVersionNumber::compare(remoteVer, localVer) > 0;
}

void BackendStatusViewModel::skipUpdateVersion(const QString& version) {
    const QString cleaned = version.trimmed();
    if (cleaned.isEmpty()) {
        return;
    }
    m_skippedUpdateVersion = cleaned;
    QSettings settings(QStringLiteral("DevDialogue"), QStringLiteral("DevDialogue"));
    settings.setValue(QStringLiteral("updates/skippedVersion"), m_skippedUpdateVersion);
    if (m_latestVersion.compare(m_skippedUpdateVersion, Qt::CaseInsensitive) == 0) {
        m_updateAvailable = false;
    }
    emit updateStateChanged();
}

void BackendStatusViewModel::appendConsoleLog(const QString& level, const QString& source, const QString& message) {
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    // Suppress expected 403 responses from admin-only health endpoints when signed in as a candidate/guest.
    if (trimmed.contains(QLatin1String("HTTP 403"))
        && (trimmed.contains(QLatin1String("/api/health/debug-info"))
            || trimmed.contains(QLatin1String("/api/health/db-mode")))) {
        return;
    }
    const QString lvl = level.trimmed().toLower().isEmpty() ? QStringLiteral("info") : level.trimmed().toLower();
    QVariantMap entry;
    entry.insert(QStringLiteral("time"), QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
    entry.insert(QStringLiteral("level"), lvl);
    entry.insert(QStringLiteral("source"), source.trimmed().isEmpty() ? QStringLiteral("App") : source.trimmed());
    entry.insert(QStringLiteral("message"), trimmed);
    m_consoleLogs.prepend(entry);
    constexpr int MaxLogs = 300;
    while (m_consoleLogs.size() > MaxLogs) {
        m_consoleLogs.removeLast();
    }
    if (lvl == QLatin1String("error") || lvl == QLatin1String("warning") || lvl == QLatin1String("warn")) {
        int count = 0;
        for (const auto& item : m_consoleLogs) {
            const QString l = item.toMap().value(QStringLiteral("level")).toString();
            if (l == QLatin1String("error") || l == QLatin1String("warning") || l == QLatin1String("warn")) {
                ++count;
            }
        }
        m_consoleErrorCount = count;
    }
    emit consoleLogsChanged();
}

void BackendStatusViewModel::clearConsoleLogs() {
    m_consoleLogs.clear();
    m_consoleErrorCount = 0;
    emit consoleLogsChanged();
}

void BackendStatusViewModel::copyConsoleLogs() const {
    QStringList lines;
    lines.reserve(m_consoleLogs.size());
    for (const auto& item : m_consoleLogs) {
        const QVariantMap m = item.toMap();
        lines.append(QStringLiteral("[%1] [%2] [%3] %4")
                         .arg(m.value(QStringLiteral("time")).toString(),
                              m.value(QStringLiteral("level")).toString().toUpper(),
                              m.value(QStringLiteral("source")).toString(),
                              m.value(QStringLiteral("message")).toString()));
    }
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(lines.join(QLatin1Char('\n')));
    }
}

void BackendStatusViewModel::applyUpdateCheckResult(const QString& remoteVersion, const QString& remoteCommit,
                                                    const QString& installerUrl, const QString& sha256,
                                                    bool silent) {
    const QString localVersion = QCoreApplication::applicationVersion();
    const QString localCommit = currentCommit().trimmed().toLower();
    const QString cleanRemoteCommit = remoteCommit.trimmed().toLower();
    const bool sameCommit = !localCommit.isEmpty() && !cleanRemoteCommit.isEmpty()
        && localCommit != QLatin1String("unknown")
        && (cleanRemoteCommit.startsWith(localCommit) || localCommit.startsWith(cleanRemoteCommit));
    const bool newerVersion = !sameCommit && isRemoteVersionNewer(remoteVersion, localVersion);
    const bool skipped = !m_skippedUpdateVersion.isEmpty()
        && remoteVersion.compare(m_skippedUpdateVersion, Qt::CaseInsensitive) == 0;

    m_isCheckingUpdates = false;
    m_latestVersion = remoteVersion;
    m_latestCommit = remoteCommit;
    m_latestInstallerUrl = installerUrl;
    m_latestInstallerSha256 = sha256;
    m_updateAvailable = !installerUrl.isEmpty() && newerVersion && !skipped;
    m_updateStatusText = m_updateAvailable
        ? tr("Доступне оновлення v%1").arg(remoteVersion)
        : (sameCommit
               ? (silent ? QString() : tr("Встановлена актуальна версія (коміт %1)").arg(localCommit))
               : (silent ? QString() : tr("Встановлена актуальна версія (v%1)").arg(localVersion)));
    emit updateStateChanged();
}

void BackendStatusViewModel::checkForUpdatesViaReleasesApi(bool silent) {
    if (!m_apiClient) {
        m_isCheckingUpdates = false;
        emit updateStateChanged();
        return;
    }

    QNetworkRequest req(QUrl(QStringLiteral(
        "https://api.github.com/repos/iberikofer/dev-dialogue/releases/latest")));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "DevDialogue-Desktop");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->executeRawRequest(
        req, "GET", QByteArray(), 8000,
        [self, silent](int statusCode, const QByteArray& data, const QString& netErr) {
            if (!self) {
                return;
            }
            if (!netErr.isEmpty() || statusCode < 200 || statusCode >= 300) {
                self->m_isCheckingUpdates = false;
                if (!silent) {
                    self->m_updateStatusText = tr("Не вдалося перевірити оновлення.");
                }
                emit self->updateStateChanged();
                return;
            }
            try {
                const auto j = nlohmann::json::parse(data.constData(), data.constData() + data.size());
                QString tag = QString::fromStdString(j.value("tag_name", "")).trimmed();
                if (tag.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
                    tag.remove(0, 1);
                }
                QString installerUrl;
                if (j.contains("assets") && j["assets"].is_array()) {
                    for (const auto& asset : j["assets"]) {
                        const QString name = QString::fromStdString(asset.value("name", ""));
                        const QString url = QString::fromStdString(asset.value("browser_download_url", ""));
                        if (name.compare(QStringLiteral("DevDialogue-Setup-x64.exe"), Qt::CaseInsensitive) == 0) {
                            installerUrl = url;
                            break;
                        }
                        if (installerUrl.isEmpty() && name.startsWith(QStringLiteral("DevDialogue-Setup-"), Qt::CaseInsensitive) &&
                            name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
                            installerUrl = url;
                        }
                    }
                }
                self->applyUpdateCheckResult(tag, QString(), installerUrl, QString(), silent);
            } catch (...) {
                self->m_isCheckingUpdates = false;
                if (!silent) {
                    self->m_updateStatusText = tr("Помилка формату відповіді GitHub.");
                }
                emit self->updateStateChanged();
            }
        });
}

void BackendStatusViewModel::checkForUpdates(bool silent) {
    if (!m_apiClient || m_isUpdating || m_isCheckingUpdates) {
        return;
    }

#if !defined(DEVDIALOGUE_PACKAGED_RELEASE) || !DEVDIALOGUE_PACKAGED_RELEASE
    // Never auto-prompt local developer builds (v1.0.0) to downgrade to an older GitHub Release.
    if (silent) {
        m_isCheckingUpdates = false;
        m_updateAvailable = false;
        emit updateStateChanged();
        return;
    }
#endif

    m_isCheckingUpdates = true;
    if (!silent) {
        m_updateStatusText = tr("Перевірка оновлень на GitHub...");
    }
    emit updateStateChanged();

    const QUrl manifestUrl(QStringLiteral(
        "https://github.com/iberikofer/dev-dialogue/releases/latest/download/latest.json"));
    QNetworkRequest req(manifestUrl);
    req.setRawHeader("User-Agent", "DevDialogue-Desktop");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    QPointer<BackendStatusViewModel> self(this);
    m_apiClient->executeRawRequest(
        req, "GET", QByteArray(), 8000,
        [self, silent](int statusCode, const QByteArray& data, const QString& netErr) {
            if (!self) {
                return;
            }
            if (!netErr.isEmpty() || statusCode < 200 || statusCode >= 300) {
                self->checkForUpdatesViaReleasesApi(silent);
                return;
            }
            try {
                const auto j = nlohmann::json::parse(data.constData(), data.constData() + data.size());
                const QString remoteVersion = QString::fromStdString(j.value("version", "")).trimmed();
                const QString remoteCommit = QString::fromStdString(j.value("commit", "")).trimmed();
                const QString installerUrl = QString::fromStdString(j.value("installerUrl", "")).trimmed();
                const QString sha256 = QString::fromStdString(j.value("sha256", "")).trimmed();

                if (remoteVersion.isEmpty() || installerUrl.isEmpty()) {
                    self->checkForUpdatesViaReleasesApi(silent);
                    return;
                }
                self->applyUpdateCheckResult(remoteVersion, remoteCommit, installerUrl, sha256, silent);
            } catch (...) {
                self->checkForUpdatesViaReleasesApi(silent);
            }
        });
}

void BackendStatusViewModel::refreshFeatureFlags() {
    // Online/offline mode is controlled by build-time configuration, config.json, and environment variables.
}

void BackendStatusViewModel::installUpdate() {
    if (m_isUpdating || m_latestInstallerUrl.isEmpty()) {
        return;
    }

    const QString safeVersion = m_latestVersion.isEmpty() ? QStringLiteral("latest") : m_latestVersion;
    const QString tempInstaller = QDir::tempPath() + QStringLiteral("/DevDialogue-Setup-%1-x64.exe").arg(safeVersion);
    auto outFile = std::make_shared<QFile>(tempInstaller);
    if (!outFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_updateStatusText = tr("Не вдалося створити тимчасовий файл оновлення.");
        emit updateStateChanged();
        return;
    }

    m_isUpdating = true;
    m_updateProgress = 0;
    m_updateStage = QStringLiteral("downloading");
    m_updateStatusText = tr("Завантаження оновлення v%1...").arg(safeVersion);
    emit updateStateChanged();

    auto* nam = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(m_latestInstallerUrl)};
    req.setRawHeader("User-Agent", "DevDialogue-Desktop");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply* reply = nam->get(req);
    auto hasher = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    auto writeFailed = std::make_shared<bool>(false);
    QPointer<BackendStatusViewModel> self(this);

    connect(reply, &QNetworkReply::readyRead, this, [reply, outFile, hasher, writeFailed]() {
        if (*writeFailed) {
            return;
        }
        const QByteArray chunk = reply->readAll();
        if (!chunk.isEmpty()) {
            hasher->addData(chunk);
            if (outFile->write(chunk) != chunk.size()) {
                *writeFailed = true;
                reply->abort();
            }
        }
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [self](qint64 received, qint64 total) {
        if (!self || total <= 0) {
            return;
        }
        self->m_updateProgress = static_cast<int>(std::clamp((received * 100) / total, qint64(0), qint64(100)));
        self->m_updateStatusText = tr("Завантаження оновлення: %1%").arg(self->m_updateProgress);
        emit self->updateStateChanged();
    });

    connect(reply, &QNetworkReply::finished, this, [self, reply, nam, outFile, hasher, writeFailed, tempInstaller]() {
        const QByteArray remaining = reply->readAll();
        if (!remaining.isEmpty() && !*writeFailed) {
            hasher->addData(remaining);
            if (outFile->write(remaining) != remaining.size()) {
                *writeFailed = true;
            }
        }
        outFile->flush();
        outFile->close();

        const auto netError = reply->error();
        const QString errString = reply->errorString();
        reply->deleteLater();
        nam->deleteLater();

        if (!self) {
            return;
        }
        if (*writeFailed || netError != QNetworkReply::NoError) {
            QFile::remove(tempInstaller);
            self->m_isUpdating = false;
            self->m_updateStatusText = *writeFailed
                ? tr("Не вдалося зберегти інсталятор на диск.")
                : tr("Помилка завантаження: %1").arg(errString);
            emit self->updateStateChanged();
            return;
        }

        if (!self->m_latestInstallerSha256.isEmpty()) {
            self->m_updateStage = QStringLiteral("verifying");
            self->m_updateStatusText = tr("Перевірка цілісності файлу оновлення...");
            emit self->updateStateChanged();
            const QString actualHash = QString::fromLatin1(hasher->result().toHex());
            if (actualHash.compare(self->m_latestInstallerSha256, Qt::CaseInsensitive) != 0) {
                QFile::remove(tempInstaller);
                self->m_isUpdating = false;
                self->m_updateStage.clear();
                self->m_updateStatusText = tr("Помилка перевірки SHA-256 хешу оновлення.");
                emit self->updateStateChanged();
                return;
            }
        }

        self->m_updateStage = QStringLiteral("installing");
        self->m_updateStatusText = tr("Встановлення оновлення та автоматичний перезапуск...");
        emit self->updateStateChanged();

        self->unloadLocalModelSync();

        // Gracefully stop the local API backend so database handles flush cleanly
        // before the installer updates program binaries. User data lives in %LocalAppData%.
        if (self->m_localBackendProcess && self->m_localBackendProcess->state() != QProcess::NotRunning) {
            self->m_localBackendProcess->terminate();
            if (!self->m_localBackendProcess->waitForFinished(1200)) {
                self->m_localBackendProcess->kill();
                self->m_localBackendProcess->waitForFinished(500);
            }
        }

        QStringList installerArgs = {
            QStringLiteral("/SILENT"),
            QStringLiteral("/CLOSEAPPLICATIONS"),
            QStringLiteral("/RESTARTAPPLICATIONS"),
            QStringLiteral("/AUTOSTART=1")
        };

        // If launched from an installed copy, preserve its exact installation directory.
        const QString appDir = QCoreApplication::applicationDirPath();
        if (QFileInfo::exists(QDir(appDir).filePath(QStringLiteral("unins000.exe")))) {
            installerArgs.append(QStringLiteral("/DIR=%1").arg(QDir::toNativeSeparators(appDir)));
        }

        if (!QProcess::startDetached(tempInstaller, installerArgs)) {
            self->m_isUpdating = false;
            self->m_updateStatusText = tr("Не вдалося запустити інсталятор оновлення.");
            emit self->updateStateChanged();
            return;
        }

        QCoreApplication::quit();
    });
}

} // namespace devdialogue::viewmodels
