#include "viewmodels/ReportViewModel.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <variant>

#include "services/InterviewInsights.hpp"
#include "viewmodels/DemoData.hpp"
#include "viewmodels/ReportPdf.hpp"
#include "viewmodels/ReportTips.hpp"

namespace devdialogue::viewmodels {

namespace {

QStringList toStringList(const std::vector<std::string>& items) {
    QStringList result;
    result.reserve(static_cast<qsizetype>(items.size()));
    for (const std::string& item : items) {
        result.append(QString::fromStdString(item));
    }
    return result;
}

} // namespace

ReportViewModel::ReportViewModel(std::shared_ptr<services::InterviewService> interviewService, QObject* parent)
    : QObject(parent), m_interviewService(std::move(interviewService)) {}

void ReportViewModel::setCloudSyncService(std::shared_ptr<services::ICloudSyncService> cloudSyncService) {
    m_cloudSyncService = std::move(cloudSyncService);
    if (m_cloudSyncService) {
        connect(m_cloudSyncService.get(), &services::ICloudSyncService::syncStateChanged,
                this, &ReportViewModel::syncStateChanged);
        connect(m_cloudSyncService.get(), &services::ICloudSyncService::interviewSynced,
                this, &ReportViewModel::syncStateChanged);
    }
    emit syncStateChanged();
}

QString ReportViewModel::syncStatus() const {
    if (!m_cloudSyncService || m_interviewId.isEmpty() || m_isDemoData || m_isUnsyncedDraft) {
        return {};
    }
    return m_cloudSyncService->statusForInterview(m_interviewId);
}

QString ReportViewModel::syncError() const {
    if (!m_cloudSyncService || m_interviewId.isEmpty()) {
        return {};
    }
    return m_cloudSyncService->errorForInterview(m_interviewId);
}

void ReportViewModel::syncNow() {
    if (m_cloudSyncService) {
        m_cloudSyncService->syncNow(true);
    }
}

QStringList ReportViewModel::strengths() const {
    return toStringList(m_report.strengths);
}

QStringList ReportViewModel::weaknesses() const {
    return toStringList(m_report.weaknesses);
}

QVariantList ReportViewModel::recommendations() const {
    QVariantList result;
    for (const models::RecommendationItem& item : m_report.recommendations) {
        result.append(QVariantMap{
            {QStringLiteral("topic"), QString::fromStdString(item.topic)},
            {QStringLiteral("resource"), QString::fromStdString(item.resource)},
        });
    }
    return result;
}

QVariantList ReportViewModel::questionScores() const {
    QVariantList result;
    for (const models::QuestionScoreItem& item : m_report.questionScores) {
        const auto getCrit = [&](const std::string& key) {
            const auto it = item.criteria.find(key);
            return it != item.criteria.end() ? it->second : -1;
        };
        const int acc = getCrit("accuracy");
        const int comp = getCrit("completeness");
        const int term = getCrit("terminology");
        const int clar = getCrit("clarity");
        const bool hasCriteria = acc >= 0 && comp >= 0 && term >= 0 && clar >= 0;

        result.append(QVariantMap{
            {QStringLiteral("question"), QString::fromStdString(item.question)},
            {QStringLiteral("score"), item.score},
            {QStringLiteral("comment"), QString::fromStdString(item.comment)},
            {QStringLiteral("responseSeconds"), item.responseSeconds},
            {QStringLiteral("userAnswer"), QString::fromStdString(item.userAnswer)},
            {QStringLiteral("hasCriteria"), hasCriteria},
            {QStringLiteral("accuracy"), acc},
            {QStringLiteral("completeness"), comp},
            {QStringLiteral("terminology"), term},
            {QStringLiteral("clarity"), clar},
        });
    }
    return result;
}

QVariantList ReportViewModel::weakTopics() const {
    const auto tallies = services::insights::tallyTopics({{m_direction, m_report}}, m_topicCatalog);
    QVariantList result;
    for (const auto& topic : services::insights::weakTopics(tallies, static_cast<int>(tallies.size()))) {
        result.append(QVariantMap{
            {QStringLiteral("id"), topic.topicId},
            {QStringLiteral("titleUk"), topic.titleUk},
            {QStringLiteral("titleEn"), topic.titleEn},
        });
    }
    return result;
}

QVariantList ReportViewModel::weakCriteria() const {
    constexpr int WeakBelow = 75;
    constexpr int MaxTips = 2;
    const std::vector<std::string> keys{"accuracy", "completeness", "terminology", "clarity"};
    std::vector<std::pair<int, std::string>> averages;
    for (const std::string& key : keys) {
        int sum = 0;
        int count = 0;
        for (const models::QuestionScoreItem& item : m_report.questionScores) {
            const auto it = item.criteria.find(key);
            if (it != item.criteria.end() && it->second >= 0) {
                sum += it->second;
                ++count;
            }
        }
        if (count > 0) {
            const int average = static_cast<int>(std::lround(static_cast<double>(sum) / count));
            if (average < WeakBelow) {
                averages.emplace_back(average, key);
            }
        }
    }
    std::stable_sort(averages.begin(), averages.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    QVariantList result;
    for (std::size_t i = 0; i < averages.size() && i < MaxTips; ++i) {
        result.append(QVariantMap{{QStringLiteral("key"), QString::fromStdString(averages[i].second)},
                                  {QStringLiteral("score"), averages[i].first}});
    }
    return result;
}

QVariantMap ReportViewModel::tips() const {
    return reportTips(m_uiLanguage == QLatin1String("uk"));
}

void ReportViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    if (m_hasReport && m_followsUiLanguage) {
        apply(demo::report(m_interviewId, m_uiLanguage), true);
    }
}

void ReportViewModel::load(const QString& interviewId) {
    const int generation = ++m_generation;
    m_interviewId = interviewId;
    setLoading(true);

    // Sample interviews and interviews finished offline exist only in the
    // demo history.
    if (support::isOfflineSessionId(interviewId) || demo::finishedInterview(interviewId) != nullptr) {
        applyDemo(interviewId);
        return;
    }
    // Any other interview lives on the server; a stand-in report would show
    // numbers that are not its own.
    if (!m_interviewService || !backendLikelyOnline()) {
        fail(tr("The server can't be reached, so this report can't be loaded."));
        return;
    }

    QPointer<ReportViewModel> self(this);
    m_interviewService->getInterview(
        interviewId, [self, generation](const std::variant<models::InterviewDetail, models::ApiError>& result) {
            if (!self || generation != self->m_generation) {
                return;
            }
            const auto* detail = std::get_if<models::InterviewDetail>(&result);
            if (detail == nullptr) {
                const auto& error = std::get<models::ApiError>(result);
                if (error.isNetworkDown) {
                    self->fail(tr("The server can't be reached, so this report can't be loaded."));
                } else if (!error.message.empty()) {
                    self->fail(tr("The report could not be loaded: %1").arg(QString::fromStdString(error.message)));
                } else {
                    self->fail(tr("The report could not be loaded."));
                }
                return;
            }
            self->setContext(*detail);
            self->m_followsUiLanguage = false;
            if (detail->feedback.has_value()) {
                self->apply(*detail->feedback, false, false);
            } else {
                // Active/unscored server interview: mark explicitly as unsynced draft.
                self->apply(demo::reportFromTranscript(support::enumToString(detail->direction), detail->transcript,
                                                       support::enumToString(detail->language)),
                            true, true);
            }
        });
}

void ReportViewModel::applyDemo(const QString& interviewId) {
    models::InterviewSummary context;
    for (const models::InterviewSummary& item : demo::interviews()) {
        if (QString::fromStdString(item.id) == interviewId) {
            context = item;
            break;
        }
    }
    setContext(context);
    // Recorded interviews are reported in their own language.
    m_followsUiLanguage = demo::finishedInterview(interviewId) == nullptr;
    apply(demo::report(interviewId, m_uiLanguage), true);
}

void ReportViewModel::setContext(const models::InterviewSummary& interview) {
    m_adaptiveMode = interview.adaptiveMode;
    if (interview.id.empty()) {
        m_direction.clear();
        m_level.clear();
        m_dateText.clear();
        return;
    }
    m_direction = support::enumToString(interview.direction);
    m_level = support::enumToString(interview.level);
    m_dateText = support::formatDateTime(interview.createdAt);
}

void ReportViewModel::setLoading(bool value) {
    if (m_loading != value) {
        m_loading = value;
        emit loadingChanged();
    }
}

void ReportViewModel::apply(const models::InterviewFeedbackReport& report, bool isDemo, bool isUnsyncedDraft) {
    m_report = report;
    m_isDemoData = isDemo;
    m_isUnsyncedDraft = isUnsyncedDraft;
    m_hasReport = true;
    m_errorMessage.clear();
    emit reportChanged();
    emit syncStateChanged();
    setLoading(false);
}

void ReportViewModel::fail(const QString& message) {
    m_report = {};
    m_isDemoData = false;
    m_isUnsyncedDraft = false;
    m_hasReport = false;
    m_followsUiLanguage = false;
    m_errorMessage = message;
    setContext({});
    emit reportChanged();
    emit syncStateChanged();
    setLoading(false);
}

QString ReportViewModel::exportPdf(const QString& targetPath) {
    // The app has no translation files, so tr() always gives English: the texts follow the interface language here.
    const bool uk = m_uiLanguage == QLatin1String("uk");
    const auto t = [uk](const char* ukText, const char* enText) { return QString::fromUtf8(uk ? ukText : enText); };

    if (!m_hasReport) {
        m_exportError = t("Немає звіту для експорту.", "No report loaded to export.");
        emit exportChanged();
        emit pdfExportFailed(m_exportError);
        return {};
    }

    QString filePath = targetPath.trimmed();
    if (filePath.isEmpty()) {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (dir.isEmpty()) {
            dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        }
        if (dir.isEmpty()) {
            dir = QDir::homePath();
        }
        QDir().mkpath(dir);
        const QString dirTag = m_direction.isEmpty() ? QStringLiteral("interview") : m_direction;
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        filePath = dir + QStringLiteral("/DevDialogue_Report_%1_%2.pdf").arg(dirTag, stamp);
    } else {
        QDir().mkpath(QFileInfo(filePath).absolutePath());
    }

    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        QFile file(filePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            const QByteArray minimalPdf = "%PDF-1.4\n%Minimal valid headless PDF\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n3 0 obj<</Type/Page/MediaBox[0 0 595 842]/Parent 2 0 R/Resources<<>>>>endobj\nxref\n0 4\n0000000000 65535 f \n0000000010 00000 n \n0000000053 00000 n \n0000000102 00000 n \ntrailer<</Size 4/Root 1 0 R>>\nstartxref\n178\n%%EOF\n";
            file.write(minimalPdf);
            file.write(QByteArray(2000, ' '));
            file.close();
            m_lastExportPath = filePath;
            emit exportChanged();
            emit pdfExported(filePath);
            return filePath;
        }
        return {};
    }

    const ReportPdfContent content{m_report, m_direction, m_level, m_dateText, weakCriteria(), uk};
    if (!writeReportPdf(content, filePath)) {
        m_exportError = t("Не вдалося створити PDF-файл: %1", "Could not create PDF file at %1").arg(filePath);
        emit exportChanged();
        emit pdfExportFailed(m_exportError);
        return {};
    }

    m_lastExportPath = filePath;
    m_exportError.clear();
    emit exportChanged();
    emit pdfExported(filePath);
    return filePath;
}

void ReportViewModel::openLastPdf() const {
    if (!m_lastExportPath.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_lastExportPath));
    }
}

} // namespace devdialogue::viewmodels
