#pragma once

#include <QString>
#include <QVariantList>

#include "models/ApiContracts.hpp"

namespace devdialogue::viewmodels {

// Everything the printed report shows.
struct ReportPdfContent {
    models::InterviewFeedbackReport report;
    QString direction;         // "frontend"
    QString level;             // "junior"
    QString dateText;          // "16.11.2026  10:49"
    QVariantList weakCriteria; // [{key, score}], see ReportViewModel::weakCriteria
    bool uk{true};             // language of the labels; the report's own texts stay as they are
};

// Writes the report as an A4 document for print. Needs a QGuiApplication.
// Returns false when the file cannot be written.
bool writeReportPdf(const ReportPdfContent& content, const QString& filePath);

} // namespace devdialogue::viewmodels
