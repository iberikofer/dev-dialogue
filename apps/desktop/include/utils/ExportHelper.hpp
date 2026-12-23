#pragma once

#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTextDocument>
#include <QTextStream>

#include "models/StudyPlanModels.hpp"

namespace devdialogue::utils {

inline QString exportTargetDirectory() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    if (dir.isEmpty()) {
        dir = QDir::homePath();
    }
    QDir().mkpath(dir);
    return dir;
}

inline QString safeSlug(const QString& raw, const QString& fallback = QStringLiteral("item")) {
    QString s = raw.trimmed().toLower();
    static const QRegularExpression nonAlnum(QStringLiteral(R"([^a-z0-9\p{L}]+)"));
    s.replace(nonAlnum, QStringLiteral("-"));
    s.remove(QRegularExpression(QStringLiteral(R"(^-+|-+$)")));
    if (s.size() > 36) {
        s = s.left(36);
    }
    return s.isEmpty() ? fallback : s;
}

inline QString uniqueExportPath(const QString& prefix, const QString& slug, const QString& ext) {
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    return QDir(exportTargetDirectory())
        .filePath(QStringLiteral("%1-%2-%3.%4").arg(prefix, slug, stamp, ext));
}

inline QString exportStudyPlanMarkdown(
    const models::StudyPlanBlock& plan,
    int progressPct,
    bool isUk) {
    const QString path = uniqueExportPath(
        QStringLiteral("DevDialogue-Plan"),
        safeSlug(plan.title, QStringLiteral("study-plan")),
        QStringLiteral("md"));

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return QString();
    }

    QTextStream out(&file);
    out << "# " << (isUk ? QStringLiteral("План навчання: ") : QStringLiteral("Study Plan: "))
        << plan.title << "\n\n";
    out << "- **" << (isUk ? QStringLiteral("Напрям") : QStringLiteral("Track")) << ":** "
        << plan.direction.toUpper() << "\n";
    out << "- **" << (isUk ? QStringLiteral("Рівень") : QStringLiteral("Level")) << ":** "
        << plan.level << "\n";
    out << "- **" << (isUk ? QStringLiteral("Прогрес") : QStringLiteral("Progress")) << ":** "
        << progressPct << "%\n\n";

    if (!plan.description.trimmed().isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Короткий огляд") : QStringLiteral("Overview")) << "\n";
        out << plan.description.trimmed() << "\n\n";
    }

    if (!plan.sessions.isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Сесії флеш-карток") : QStringLiteral("Flashcard sessions")) << "\n";
        for (const auto& s : plan.sessions) {
            out << "- [" << (s.completed ? "x" : " ") << "] **" << s.name << "** ("
                << s.cardCount << (isUk ? QStringLiteral(" карток") : QStringLiteral(" cards"))
                << ", +" << s.progressWeight << "%)\n";
        }
        out << "\n";
    }

    if (!plan.gapQuestions.isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Питання, яких ще не знаю") : QStringLiteral("Gap questions"))
            << " (" << plan.gapQuestions.size() << ")\n\n";
        for (const auto& q : plan.gapQuestions) {
            out << "### [" << q.tag << "] " << q.question << "\n";
            if (!q.answer.trimmed().isEmpty()) {
                out << q.answer.trimmed() << "\n";
            }
            out << "\n";
        }
    }

    if (!plan.knownQuestions.isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Питання, які маю знати") : QStringLiteral("Self-check questions"))
            << " (" << plan.knownQuestions.size() << ")\n\n";
        for (const auto& q : plan.knownQuestions) {
            out << "### [" << q.tag << "] " << q.question << "\n";
            if (!q.answer.trimmed().isEmpty()) {
                out << q.answer.trimmed() << "\n";
            }
            out << "\n";
        }
    }

    if (!plan.topics.isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Матеріали з Бібліотеки") : QStringLiteral("Library materials")) << "\n";
        for (const auto& t : plan.topics) {
            const QString tTitle = isUk && !t.titleUk.isEmpty() ? t.titleUk : t.titleEn;
            out << "- **" << tTitle << "**\n";
            for (const auto& m : t.materials) {
                out << "  - [" << m.title << "](" << m.url << ")\n";
            }
        }
        out << "\n";
    }

    if (!plan.notes.trimmed().isEmpty()) {
        out << "## " << (isUk ? QStringLiteral("Особисті нотатки") : QStringLiteral("Personal notes")) << "\n";
        out << plan.notes.trimmed() << "\n";
    }

    file.close();
    return path;
}

inline QString exportStudyPlanPdf(
    const models::StudyPlanBlock& plan,
    int progressPct,
    bool isUk) {
    const QString path = uniqueExportPath(
        QStringLiteral("DevDialogue-Plan"),
        safeSlug(plan.title, QStringLiteral("study-plan")),
        QStringLiteral("pdf"));

    QString html;
    html += QStringLiteral(
        "<html><head><style>"
        "body { font-family: 'Segoe UI', Arial, sans-serif; color: #18181b; font-size: 11pt; }"
        "h1 { font-size: 18pt; margin-bottom: 4px; color: #09090b; }"
        "h2 { font-size: 13pt; margin-top: 16px; margin-bottom: 8px; padding-bottom: 3px; border-bottom: 1px solid #d4d4d8; color: #1e3a8a; }"
        ".meta { color: #52525b; font-size: 10pt; margin-bottom: 12px; }"
        ".card { border: 1px solid #e4e4e7; padding: 8px 10px; margin-bottom: 8px; }"
        ".tag { font-size: 9pt; font-weight: bold; color: #2563eb; text-transform: uppercase; }"
        ".q { font-weight: bold; margin: 3px 0 4px 0; }"
        ".a { color: #3f3f46; font-size: 10pt; }"
        ".notes { background: #f4f4f5; padding: 10px; white-space: pre-wrap; font-size: 10pt; }"
        "</style></head><body>");

    html += QStringLiteral("<h1>%1</h1>").arg(plan.title.toHtmlEscaped());
    html += QStringLiteral("<div class='meta'>%1 &middot; %2 &middot; %3: %4%</div>")
                .arg(plan.direction.toUpper().toHtmlEscaped(),
                     plan.level.toHtmlEscaped(),
                     isUk ? QStringLiteral("Прогрес") : QStringLiteral("Progress"))
                .arg(progressPct);

    if (!plan.description.trimmed().isEmpty()) {
        html += QStringLiteral("<p>%1</p>").arg(plan.description.trimmed().toHtmlEscaped());
    }

    if (!plan.gapQuestions.isEmpty()) {
        html += QStringLiteral("<h2>%1 (%2)</h2>")
                    .arg(isUk ? QStringLiteral("Питання, яких ще не знаю") : QStringLiteral("Gap questions"))
                    .arg(plan.gapQuestions.size());
        for (const auto& q : plan.gapQuestions) {
            html += QStringLiteral("<div class='card'><div class='tag'>%1</div><div class='q'>%2</div><div class='a'>%3</div></div>")
                        .arg(q.tag.toHtmlEscaped(), q.question.toHtmlEscaped(), q.answer.toHtmlEscaped());
        }
    }

    if (!plan.knownQuestions.isEmpty()) {
        html += QStringLiteral("<h2>%1 (%2)</h2>")
                    .arg(isUk ? QStringLiteral("Питання, які маю знати") : QStringLiteral("Self-check questions"))
                    .arg(plan.knownQuestions.size());
        for (const auto& q : plan.knownQuestions) {
            html += QStringLiteral("<div class='card'><div class='tag'>%1</div><div class='q'>%2</div><div class='a'>%3</div></div>")
                        .arg(q.tag.toHtmlEscaped(), q.question.toHtmlEscaped(), q.answer.toHtmlEscaped());
        }
    }

    if (!plan.notes.trimmed().isEmpty()) {
        html += QStringLiteral("<h2>%1</h2><div class='notes'>%2</div>")
                    .arg(isUk ? QStringLiteral("Особисті нотатки") : QStringLiteral("Personal notes"),
                         plan.notes.trimmed().toHtmlEscaped());
    }

    html += QStringLiteral("</body></html>");

    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(120);
    writer.setPageMargins(QMarginsF(14, 14, 14, 14), QPageLayout::Millimeter);

    QTextDocument doc;
    doc.setHtml(html);
    doc.setPageSize(QSizeF(writer.width(), writer.height()));
    doc.print(&writer);

    return QFile::exists(path) ? path : QString();
}

inline QString exportCardPng(
    const QString& tag,
    const QString& metaLine,
    const QString& question,
    const QString& answer,
    const QString& statusColorHex,
    const QString& footerLabel) {
    const QString path = uniqueExportPath(
        QStringLiteral("DevDialogue-Card"),
        safeSlug(tag, QStringLiteral("card")),
        QStringLiteral("png"));

    constexpr int W = 1040;
    constexpr int H = 620;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(QStringLiteral("#090b10")));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QColor accent(statusColorHex.isEmpty() ? QStringLiteral("#3b82f6") : statusColorHex);

    // Card shell
    QPainterPath cardPath;
    cardPath.addRoundedRect(QRectF(36, 36, W - 72, H - 72), 20, 20);
    p.fillPath(cardPath, QColor(QStringLiteral("#131722")));
    p.setPen(QPen(QColor(255, 255, 255, 34), 1.5));
    p.drawPath(cardPath);

    // Top status bar
    p.save();
    p.setClipPath(cardPath);
    p.fillRect(QRectF(36, 36, W - 72, 6), accent);
    p.restore();

    // Status dot + meta
    p.setBrush(accent);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(76, 86), 5.5, 5.5);

    QFont metaFont(QStringLiteral("Segoe UI"), 13, QFont::Bold);
    p.setFont(metaFont);
    p.setPen(QColor(QStringLiteral("#9ca3af")));
    p.drawText(QRectF(94, 70, W - 160, 32), Qt::AlignVCenter | Qt::AlignLeft, metaLine.toUpper());

    // Question
    QFont qFont(QStringLiteral("Segoe UI"), 20, QFont::Bold);
    p.setFont(qFont);
    p.setPen(QColor(QStringLiteral("#f4f4f5")));
    const QRectF qRect(70, 120, W - 140, 150);
    QRectF qUsed;
    p.drawText(qRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, question, &qUsed);

    // Divider
    const qreal divY = std::min<qreal>(300.0, qUsed.bottom() + 22.0);
    p.setPen(QPen(QColor(255, 255, 255, 24), 1));
    p.drawLine(QPointF(70, divY), QPointF(W - 70, divY));

    // Answer heading
    QFont lblFont(QStringLiteral("Segoe UI"), 11, QFont::Bold);
    p.setFont(lblFont);
    p.setPen(QColor(QStringLiteral("#60a5fa")));
    p.drawText(QRectF(70, divY + 14, W - 140, 24), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ВІДПОВІДЬ"));

    // Answer body
    QFont aFont(QStringLiteral("Segoe UI"), 15, QFont::Normal);
    p.setFont(aFont);
    p.setPen(QColor(QStringLiteral("#d4d4d8")));
    const QRectF aRect(70, divY + 46, W - 140, H - 70 - (divY + 56));
    p.drawText(aRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, answer);

    // Footer
    QFont fFont(QStringLiteral("Segoe UI"), 11, QFont::Medium);
    p.setFont(fFont);
    p.setPen(QColor(QStringLiteral("#6b7280")));
    p.drawText(QRectF(70, H - 76, W - 140, 24), Qt::AlignLeft | Qt::AlignVCenter, footerLabel);

    p.end();
    return img.save(path, "PNG") ? path : QString();
}

inline QString exportCardPdf(
    const QString& tag,
    const QString& metaLine,
    const QString& question,
    const QString& answer,
    const QString& statusColorHex,
    const QString& footerLabel) {
    const QString path = uniqueExportPath(
        QStringLiteral("DevDialogue-Card"),
        safeSlug(tag, QStringLiteral("card")),
        QStringLiteral("pdf"));

    const QString accent = statusColorHex.isEmpty() ? QStringLiteral("#3b82f6") : statusColorHex;
    const QString html = QStringLiteral(
        "<html><head><style>"
        "body { font-family: 'Segoe UI', Arial, sans-serif; color: #18181b; padding: 12px; }"
        ".card { border: 1px solid #d4d4d8; border-left: 5px solid %1; padding: 18px 20px; }"
        ".meta { font-size: 9.5pt; font-weight: bold; color: #52525b; text-transform: uppercase; margin-bottom: 10px; }"
        ".q { font-size: 14pt; font-weight: bold; margin-bottom: 14px; color: #09090b; }"
        ".lbl { font-size: 9pt; font-weight: bold; color: #2563eb; text-transform: uppercase; margin-bottom: 6px; }"
        ".a { font-size: 11.5pt; color: #27272a; line-height: 1.5; }"
        ".foot { margin-top: 16px; font-size: 9pt; color: #71717a; }"
        "</style></head><body>"
        "<div class='card'>"
        "<div class='meta'>%2</div>"
        "<div class='q'>%3</div>"
        "<div class='lbl'>Відповідь</div>"
        "<div class='a'>%4</div>"
        "<div class='foot'>%5</div>"
        "</div></body></html>")
        .arg(accent.toHtmlEscaped(),
             metaLine.toHtmlEscaped(),
             question.toHtmlEscaped(),
             answer.toHtmlEscaped(),
             footerLabel.toHtmlEscaped());

    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A5));
    writer.setPageOrientation(QPageLayout::Landscape);
    writer.setResolution(120);
    writer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);

    QTextDocument doc;
    doc.setHtml(html);
    doc.setPageSize(QSizeF(writer.width(), writer.height()));
    doc.print(&writer);

    return QFile::exists(path) ? path : QString();
}

} // namespace devdialogue::utils
