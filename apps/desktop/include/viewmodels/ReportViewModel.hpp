#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "services/DemoPreparationService.hpp"
#include "services/ICloudSyncService.hpp"
#include "services/InterviewService.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

// Performance report of a finished interview (port of the data side of the
// web PerformanceReport.tsx).
class ReportViewModel : public QObject, public support::BackendAware {
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasReport READ hasReport NOTIFY reportChanged)
    Q_PROPERTY(bool isDemoData READ isDemoData NOTIFY reportChanged)
    Q_PROPERTY(bool isUnsyncedDraft READ isUnsyncedDraft NOTIFY reportChanged)
    Q_PROPERTY(int score READ score NOTIFY reportChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY reportChanged)
    Q_PROPERTY(QStringList strengths READ strengths NOTIFY reportChanged)
    Q_PROPERTY(QStringList weaknesses READ weaknesses NOTIFY reportChanged)
    // Each entry: { topic, resource }
    Q_PROPERTY(QVariantList recommendations READ recommendations NOTIFY reportChanged)
    // Each entry: { question, score, comment, responseSeconds, userAnswer, accuracy, completeness, terminology, clarity, hasCriteria }
    Q_PROPERTY(QVariantList questionScores READ questionScores NOTIFY reportChanged)
    // Up to two criteria whose average over the scored answers is below 75, weakest first:
    // [{key: "completeness", score: 55}]. Drives the "how to answer" tips.
    Q_PROPERTY(QVariantList weakCriteria READ weakCriteria NOTIFY reportChanged)
    // Library topics this interview went badly on: [{ id, titleUk, titleEn }], weakest first.
    Q_PROPERTY(QVariantList weakTopics READ weakTopics NOTIFY reportChanged)
    // The advice of the "Tips" block (see ReportTips.hpp), shared with the PDF.
    Q_PROPERTY(QVariantMap tips READ tips NOTIFY uiLanguageChanged)
    Q_PROPERTY(int averageResponseSeconds READ averageResponseSeconds NOTIFY reportChanged)
    Q_PROPERTY(int totalDurationSeconds READ totalDurationSeconds NOTIFY reportChanged)
    Q_PROPERTY(QString timingAnalysis READ timingAnalysis NOTIFY reportChanged)
    Q_PROPERTY(QString lastExportPath READ lastExportPath NOTIFY exportChanged)
    Q_PROPERTY(QString exportError READ exportError NOTIFY exportChanged)
    // Which interview the report is about: "frontend", "junior", "16.11.2026  10:49".
    Q_PROPERTY(QString direction READ direction NOTIFY reportChanged)
    Q_PROPERTY(QString level READ level NOTIFY reportChanged)
    Q_PROPERTY(QString dateText READ dateText NOTIFY reportChanged)
    // The interview ran in adaptive mode (questions and level followed the profile).
    Q_PROPERTY(bool adaptiveMode READ adaptiveMode NOTIFY reportChanged)
    // Why the report of a server interview could not be loaded; empty otherwise.
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY reportChanged)
    // Language of the sample report shown when the backend is unreachable.
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY syncStateChanged)
    Q_PROPERTY(QString syncError READ syncError NOTIFY syncStateChanged)

public:
    explicit ReportViewModel(std::shared_ptr<services::InterviewService> interviewService,
                             QObject* parent = nullptr);

    bool loading() const { return m_loading; }
    bool hasReport() const { return m_hasReport; }
    bool isDemoData() const { return m_isDemoData; }
    bool isUnsyncedDraft() const { return m_isUnsyncedDraft; }
    int score() const { return m_report.score; }
    QString summary() const { return QString::fromStdString(m_report.summary); }
    QStringList strengths() const;
    QStringList weaknesses() const;
    QVariantList recommendations() const;
    QVariantList questionScores() const;
    QVariantList weakCriteria() const;
    QVariantList weakTopics() const;
    QVariantMap tips() const;
    int averageResponseSeconds() const { return m_report.averageResponseSeconds; }
    int totalDurationSeconds() const { return m_report.totalDurationSeconds; }
    QString timingAnalysis() const { return QString::fromStdString(m_report.timingAnalysis); }
    QString lastExportPath() const { return m_lastExportPath; }
    QString exportError() const { return m_exportError; }
    QString direction() const { return m_direction; }
    QString level() const { return m_level; }
    bool adaptiveMode() const { return m_adaptiveMode; }
    QString dateText() const { return m_dateText; }
    QString errorMessage() const { return m_errorMessage; }
    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);
    QString syncStatus() const;
    QString syncError() const;
    void setCloudSyncService(std::shared_ptr<services::ICloudSyncService> cloudSyncService);

    // Loads the feedback of the given interview. Demo and offline interviews
    // come from the demo history; an interview the server has not evaluated
    // yet is scored from its transcript. A server interview that cannot be
    // fetched sets errorMessage instead of showing a report.
    Q_INVOKABLE void load(const QString& interviewId);
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE QString exportPdf(const QString& targetPath = QString());
    Q_INVOKABLE void openLastPdf() const;

signals:
    void loadingChanged();
    void reportChanged();
    void uiLanguageChanged();
    void syncStateChanged();
    void exportChanged();
    void pdfExported(const QString& filePath);
    void pdfExportFailed(const QString& error);

private:
    void setLoading(bool value);
    void apply(const models::InterviewFeedbackReport& report, bool isDemo, bool isUnsyncedDraft = false);
    void applyDemo(const QString& interviewId);
    void fail(const QString& message);
    void setContext(const models::InterviewSummary& interview);

    std::shared_ptr<services::InterviewService> m_interviewService;
    std::shared_ptr<services::ICloudSyncService> m_cloudSyncService;
    services::DemoPreparationService m_topicCatalog;
    models::InterviewFeedbackReport m_report;
    QString m_uiLanguage{QStringLiteral("en")};
    QString m_interviewId;
    QString m_direction;
    QString m_level;
    QString m_dateText;
    bool m_adaptiveMode{false};
    QString m_errorMessage;
    QString m_lastExportPath;
    QString m_exportError;
    int m_generation{0};
    bool m_loading{false};
    bool m_hasReport{false};
    bool m_isDemoData{false};
    bool m_isUnsyncedDraft{false};
    // A sample report of the demo history follows the interface language.
    bool m_followsUiLanguage{false};
};

} // namespace devdialogue::viewmodels
