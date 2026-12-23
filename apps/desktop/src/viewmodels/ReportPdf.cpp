#include "viewmodels/ReportPdf.hpp"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTextOption>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "viewmodels/ReportTips.hpp"

namespace devdialogue::viewmodels {

namespace {

// ------------------------------------------------------------------- Texts

QString durationText(int seconds, bool uk) {
    if (seconds <= 0) {
        return QStringLiteral("—");
    }
    const QString sec = uk ? QString::fromUtf8("%1 с") : QStringLiteral("%1s");
    const QString min = uk ? QString::fromUtf8("%1 хв") : QStringLiteral("%1m");
    if (seconds < 60) {
        return sec.arg(seconds);
    }
    const int rest = seconds % 60;
    const QString minutes = min.arg(seconds / 60);
    return rest == 0 ? minutes : minutes + QLatin1Char(' ') + sec.arg(rest);
}

QString trackLabel(const QString& direction, bool uk) {
    if (direction == QLatin1String("frontend")) return uk ? QString::fromUtf8("Фронтенд") : QStringLiteral("Frontend");
    if (direction == QLatin1String("backend")) return uk ? QString::fromUtf8("Бекенд") : QStringLiteral("Backend");
    if (direction == QLatin1String("devops")) return QStringLiteral("DevOps");
    if (direction == QLatin1String("qa")) return QStringLiteral("QA");
    if (direction == QLatin1String("pm")) return QStringLiteral("PM");
    return uk ? QString::fromUtf8("Технічна співбесіда") : QStringLiteral("Technical interview");
}

QString levelLabel(const QString& level, bool uk) {
    if (level == QLatin1String("junior")) return uk ? QString::fromUtf8("Джуніор") : QStringLiteral("Junior");
    if (level == QLatin1String("middle")) return uk ? QString::fromUtf8("Мідл") : QStringLiteral("Middle");
    if (level == QLatin1String("senior")) return uk ? QString::fromUtf8("Сеньйор") : QStringLiteral("Senior");
    return level;
}

QString questionCount(int n, bool uk) {
    if (!uk) {
        return n == 1 ? QStringLiteral("1 question") : QStringLiteral("%1 questions").arg(n);
    }
    const bool few = (n % 10 >= 1 && n % 10 <= 4) && !(n % 100 >= 11 && n % 100 <= 14);
    return QString::fromUtf8(few ? "%1 питання" : "%1 питань").arg(n);
}

// ------------------------------------------------------------------- Style

// Four sizes for the whole document: title, section heading, text, small print.
constexpr qreal TitlePt = 24;
constexpr qreal HeadingPt = 13;
constexpr qreal TextPt = 10;
constexpr qreal SmallPt = 8.5;

QFont font(qreal pointSize, QFont::Weight weight = QFont::Normal) {
    QFont result(QStringLiteral("Segoe UI"));
    result.setPointSizeF(pointSize);
    result.setWeight(weight);
    return result;
}

const QColor Ink(0x1F, 0x29, 0x37);
const QColor Muted(0x5B, 0x64, 0x72);
const QColor Hairline(0xD5, 0xDA, 0xE1);
const QColor Track(0xE6, 0xE9, 0xED);
const QColor Link(0x1D, 0x4F, 0x91);

// One scale for every score in the document.
QColor scoreColor(int score) {
    if (score >= 75) return QColor(0x2E, 0x7D, 0x5B);
    if (score >= 50) return QColor(0x9C, 0x6A, 0x10);
    return QColor(0xB0, 0x44, 0x3A);
}

// ------------------------------------------------------------------ Layout

// A horizontal strip of the document that never splits. Strips marked `keep` stay on one page with the next one.
// A gap has nothing to read: it is dropped at the top of a page.
struct Strip {
    qreal height{0};
    std::function<void(QPainter&, qreal y)> draw;
    bool keep{false};
    bool gap{false};
    std::function<void(QPainter&, qreal y)> drawOnTop; // also drawn when the strip opens a page
};

class ReportDocument {
public:
    explicit ReportDocument(const ReportPdfContent& content, QPdfWriter& writer)
        : m_content(content), m_writer(writer), m_tips(reportTips(content.uk)) {
        m_left = mm(19);
        m_width = writer.width() - 2 * m_left;
        m_top = mm(19);
        m_bottom = writer.height() - mm(22);
        // Four columns: labels stand in the first one, text takes the other three.
        m_gutter = mm(6);
        m_column = (m_width - 3 * m_gutter) / 4;
        m_textX = m_left + m_column + m_gutter;
        m_textWidth = m_width - m_column - m_gutter;
    }

    void build() {
        header();
        overview();
        questions();
        advice();
    }

    void paint(QPainter& painter) {
        const auto pages = paginate();
        for (std::size_t i = 0; i < pages.size(); ++i) {
            if (i > 0) {
                m_writer.newPage();
            }
            if (!pages[i].empty() && pages[i].front().first->drawOnTop) {
                pages[i].front().first->drawOnTop(painter, pages[i].front().second);
            }
            for (const auto& [strip, y] : pages[i]) {
                if (strip->draw) {
                    strip->draw(painter, y);
                }
            }
            footer(painter, static_cast<int>(i) + 1, static_cast<int>(pages.size()));
        }
    }

private:
    struct Line {
        std::shared_ptr<QTextLayout> layout; // null for an empty line
        int index{0};
        qreal height{0};
    };

    qreal mm(qreal value) const { return value * m_writer.logicalDpiX() / 25.4; }
    QString t(const char* uk, const char* en) const { return QString::fromUtf8(m_content.uk ? uk : en); }
    qreal lineHeight(const QFont& f) const { return QFontMetricsF(f, &m_writer).lineSpacing() * 1.06; }

    // ----------------------------------------------------------- Text lines

    // A line neither starts with a dash nor ends between the marks and the word of "!important" or "--color".
    static QString withoutBadBreaks(QString text) {
        static const QRegularExpression codeMark(QStringLiteral("(!|--)(?=[A-Za-z])"));
        return text.replace(QString::fromUtf8(" —"), QString::fromUtf8("\u00A0—"))
            .replace(codeMark, QString::fromUtf8("\\1\u2060"));
    }

    std::vector<Line> wrap(const QString& source, const QFont& f, qreal width, const QString& href = {}) const {
        const QString text = withoutBadBreaks(source);
        std::vector<Line> lines;
        const qreal height = lineHeight(f);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        for (const QString& paragraph : text.trimmed().split(QLatin1Char('\n'))) {
            if (paragraph.trimmed().isEmpty()) {
                // Several blank lines in a row are one pause.
                if (!lines.empty() && lines.back().layout) {
                    lines.push_back({nullptr, 0, height / 2});
                }
                continue;
            }
            auto layout = std::make_shared<QTextLayout>(paragraph, f, &m_writer);
            layout->setTextOption(option);
            if (!href.isEmpty()) {
                QTextCharFormat link;
                link.setAnchor(true);
                link.setAnchorHref(href);
                layout->setFormats({{0, static_cast<int>(paragraph.size()), link}});
            }
            layout->beginLayout();
            for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
                line.setLineWidth(width);
            }
            layout->endLayout();
            for (int i = 0; i < layout->lineCount(); ++i) {
                lines.push_back({layout, i, height});
            }
        }
        return lines;
    }

    static void drawLine(QPainter& painter, const Line& line, qreal x, qreal y, const QColor& color) {
        if (!line.layout) {
            return;
        }
        const QTextLine textLine = line.layout->lineAt(line.index);
        painter.setPen(color);
        textLine.draw(&painter, QPointF(x, y + (line.height - textLine.height()) / 2) - textLine.position());
    }

    static qreal heightOf(const std::vector<Line>& lines) {
        qreal sum = 0;
        for (const Line& line : lines) {
            sum += line.height;
        }
        return sum;
    }

    // Text on one baseline with the line box [y, y + height].
    void drawText(QPainter& painter, const QString& text, const QFont& f, const QColor& color, qreal x, qreal y,
                  qreal height, bool right = false) const {
        const QFontMetricsF metrics(f, &m_writer);
        painter.setFont(f);
        painter.setPen(color);
        const qreal baseline = y + (height - metrics.height()) / 2 + metrics.ascent();
        painter.drawText(QPointF(right ? x - metrics.horizontalAdvance(text) : x, baseline), text);
    }

    // "95 / 100" that ends at `right`; every score in the document looks like this. Returns its left edge.
    qreal drawScore(QPainter& painter, int score, qreal numberPt, qreal restPt, qreal right, qreal baseline) const {
        const QFont restFont = font(restPt);
        const QFont numberFont = font(numberPt, QFont::DemiBold);
        const QString rest = QStringLiteral(" / 100");
        const QString number = QString::number(score);
        const qreal restX = right - QFontMetricsF(restFont, &m_writer).horizontalAdvance(rest);
        const qreal numberX = restX - QFontMetricsF(numberFont, &m_writer).horizontalAdvance(number);
        painter.setFont(restFont);
        painter.setPen(Muted);
        painter.drawText(QPointF(restX, baseline), rest);
        painter.setFont(numberFont);
        painter.setPen(scoreColor(score));
        painter.drawText(QPointF(numberX, baseline), number);
        return numberX;
    }

    void drawRule(QPainter& painter, qreal y) const {
        painter.fillRect(QRectF(m_left, y, m_width, mm(0.25)), Hairline);
    }

    // --------------------------------------------------------------- Strips

    void add(qreal height, std::function<void(QPainter&, qreal)> draw, bool keep = false) {
        m_strips.push_back({height, std::move(draw), keep, false, {}});
    }

    void gap(qreal height, bool keep = false, bool rule = false) {
        std::function<void(QPainter&, qreal)> draw;
        if (rule) {
            draw = [this, height](QPainter& painter, qreal y) { drawRule(painter, y + height / 2); };
        }
        m_strips.push_back({height, std::move(draw), keep, true, {}});
    }

    void heading(const QString& text) {
        gap(mm(11), true);
        const QFont f = font(HeadingPt, QFont::DemiBold);
        const qreal height = lineHeight(f);
        add(height, [=, this](QPainter& painter, qreal y) { drawText(painter, text, f, Ink, m_left, y, height); }, true);
        gap(mm(4), true);
    }

    // A label in the first column and text beside it. A paragraph leaves no single line alone on a page.
    void row(const QString& label, std::vector<Line> lines, qreal indent = 0, const QColor& color = Ink,
             const QString& bullet = {}, bool whole = false) {
        if (lines.empty()) {
            return;
        }
        const auto labelLines = wrap(label, font(TextPt), m_column);
        const std::size_t count = lines.size();
        const qreal missing = heightOf(labelLines) - heightOf(lines);
        for (std::size_t i = 0; i < count; ++i) {
            const Line line = lines[i];
            const bool first = i == 0;
            const bool keep = i + 1 < count && (whole || i < 2 || i + 2 == count);
            add(line.height + (i + 1 == count ? std::max<qreal>(0, missing) : 0),
                [=, this](QPainter& painter, qreal y) {
                    if (first) {
                        qreal labelY = y;
                        for (const Line& labelLine : labelLines) {
                            drawLine(painter, labelLine, m_left, labelY, Muted);
                            labelY += labelLine.height;
                        }
                        if (!bullet.isEmpty()) {
                            drawText(painter, bullet, font(TextPt), Muted, m_textX, y, line.height);
                        }
                    }
                    drawLine(painter, line, m_textX + indent, y, color);
                },
                keep);
        }
    }

    void textRow(const QString& label, const QString& text) {
        const auto lines = wrap(text, font(TextPt), m_textWidth);
        const auto continued = wrap(label + t(" (продовження)", " (continued)"), font(TextPt), m_column);
        const std::size_t start = m_strips.size();
        row(label, lines);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            Strip& strip = m_strips[start + i];
            strip.gap = !lines[i].layout;
            if (i > 0) {
                strip.drawOnTop = [=, this](QPainter& painter, qreal y) {
                    for (const Line& line : continued) {
                        drawLine(painter, line, m_left, y, Muted);
                        y += line.height;
                    }
                };
            }
        }
    }

    // Everything added since `start` stays on one page.
    void keepWhole(std::size_t start) {
        for (std::size_t i = start; i + 1 < m_strips.size(); ++i) {
            m_strips[i].keep = true;
        }
    }

    void listRow(const QString& label, const QStringList& items) {
        const qreal indent = mm(4);
        for (qsizetype i = 0; i < items.size(); ++i) {
            if (i > 0) {
                gap(mm(1.4));
            }
            row(i == 0 ? label : QString(), wrap(items[i], font(TextPt), m_textWidth - indent), indent, Ink,
                QStringLiteral("•"), true);
        }
    }

    // ------------------------------------------------------------- Sections

    void header() {
        const QFont titleFont = font(TitlePt, QFont::DemiBold);
        const QFont metaFont = font(TextPt);
        const qreal titleH = lineHeight(titleFont);
        const qreal metaH = lineHeight(metaFont);

        QStringList metaParts{trackLabel(m_content.direction, m_content.uk), levelLabel(m_content.level, m_content.uk),
                              QString(m_content.dateText).replace(QLatin1String("  "), QLatin1String(", "))};
        metaParts.removeAll(QString());
        const QString separator = QStringLiteral("  ·  ");
        const QString meta = metaParts.join(separator);
        const auto& report = m_content.report;
        const QString facts =
            QStringList{questionCount(static_cast<int>(report.questionScores.size()), m_content.uk),
                        t("середній час відповіді ", "average answer ") +
                            durationText(report.averageResponseSeconds, m_content.uk),
                        t("тривалість ", "total time ") + durationText(report.totalDurationSeconds, m_content.uk)}
                .join(separator);
        const QString title = t("Звіт про співбесіду", "Interview report");

        add(titleH, [=, this](QPainter& painter, qreal y) {
            const QFontMetricsF metrics(titleFont, &m_writer);
            const qreal baseline = y + (titleH - metrics.height()) / 2 + metrics.ascent();
            drawText(painter, title, titleFont, Ink, m_left, y, titleH);
            drawScore(painter, m_content.report.score, TitlePt, HeadingPt, m_left + m_width, baseline);
        }, true);
        gap(mm(1.5), true);
        for (const QString& text : {meta, facts}) {
            add(metaH, [=, this](QPainter& painter, qreal y) {
                drawText(painter, text, metaFont, Muted, m_left, y, metaH);
            }, true);
        }
        gap(mm(9), true, true);
    }

    void overview() {
        const auto& report = m_content.report;
        const QString summary = QString::fromStdString(report.summary);
        const QString pace = QString::fromStdString(report.timingAnalysis);
        const auto toList = [](const std::vector<std::string>& items) {
            QStringList list;
            for (const std::string& item : items) {
                list.append(QString::fromStdString(item));
            }
            return list;
        };
        textRow(t("Підсумок", "Summary"), summary);
        if (!pace.isEmpty()) {
            gap(RowGap());
            textRow(t("Темп відповідей", "Pace"), pace);
        }
        if (!report.strengths.empty()) {
            gap(RowGap());
            listRow(t("Сильні сторони", "Strengths"), toList(report.strengths));
        }
        if (!report.weaknesses.empty()) {
            gap(RowGap());
            listRow(t("Що покращити", "Areas to improve"), toList(report.weaknesses));
        }
    }

    qreal RowGap() const { return mm(4); }

    void questions() {
        const auto& items = m_content.report.questionScores;
        if (items.empty()) {
            return;
        }
        heading(t("Розбір питань", "Question breakdown"));
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i > 0) {
                gap(mm(9), true, true);
            }
            const std::size_t start = m_strips.size();
            question(static_cast<int>(i) + 1, items[i]);
            // A short card stays whole; one longer than a third of a page flows on to the next.
            qreal height = 0;
            for (std::size_t s = start; s < m_strips.size(); ++s) {
                height += m_strips[s].height;
            }
            if (height <= (m_bottom - m_top) / 3) {
                keepWhole(start);
            }
        }
    }

    void question(int number, const models::QuestionScoreItem& item) {
        const QFont titleFont = font(TextPt, QFont::DemiBold);
        const auto title = wrap(QStringLiteral("%1. %2").arg(number).arg(QString::fromStdString(item.question)), titleFont,
                                m_width - mm(48));
        for (std::size_t i = 0; i < title.size(); ++i) {
            const Line line = title[i];
            add(line.height, [=, this, score = item.score, seconds = item.responseSeconds](QPainter& painter, qreal y) {
                drawLine(painter, line, m_left, y, Ink);
                if (i > 0) {
                    return;
                }
                const QFontMetricsF metrics(titleFont, &m_writer);
                const qreal baseline = y + (line.height - metrics.height()) / 2 + metrics.ascent();
                drawScore(painter, score, TextPt, TextPt, m_left + m_width, baseline);
                if (seconds > 0) {
                    drawText(painter, durationText(seconds, m_content.uk), font(TextPt), Muted,
                             m_left + m_width - mm(22), y, line.height, true);
                }
            }, true);
        }
        criteria(item);
        const QString answer = QString::fromStdString(item.userAnswer);
        const QString comment = QString::fromStdString(item.comment);
        if (!answer.trimmed().isEmpty()) {
            gap(RowGap(), true);
            textRow(t("Ваша відповідь", "Your answer"), answer);
        }
        if (!comment.trimmed().isEmpty()) {
            gap(RowGap(), answer.trimmed().isEmpty());
            textRow(t("Коментар інтерв'юера", "Interviewer's comment"), comment);
        }
    }

    // Four thin bars with their numbers, one in each column.
    void criteria(const models::QuestionScoreItem& item) {
        struct Bar { QString name; int value; };
        std::vector<Bar> bars;
        const QVariantMap texts = m_tips.value(QStringLiteral("criteria")).toMap();
        for (const char* key : {"accuracy", "completeness", "terminology", "clarity"}) {
            const auto found = item.criteria.find(key);
            if (found == item.criteria.end() || found->second < 0) {
                return;
            }
            bars.push_back({texts.value(QLatin1String(key)).toMap().value(QStringLiteral("name")).toString(),
                            std::clamp(found->second, 0, 100)});
        }
        const QFont nameFont = font(SmallPt);
        const QFont numberFont = font(SmallPt, QFont::DemiBold);
        const qreal textH = lineHeight(nameFont);
        const qreal barH = mm(0.9);
        gap(mm(2.5), true);
        add(textH + mm(0.8) + barH, [=, this](QPainter& painter, qreal y) {
            qreal x = m_left;
            for (const Bar& bar : bars) {
                drawText(painter, bar.name, nameFont, Muted, x, y, textH);
                drawText(painter, QString::number(bar.value), numberFont, Ink, x + m_column, y, textH, true);
                const QRectF track(x, y + textH + mm(0.8), m_column, barH);
                painter.fillRect(track, Track);
                painter.fillRect(QRectF(track.x(), track.y(), track.width() * bar.value / 100.0, barH), scoreColor(bar.value));
                x += m_column + m_gutter;
            }
        }, true);
    }

    void advice() {
        const QVariantMap titles = m_tips.value(QStringLiteral("titles")).toMap();
        const auto titleOf = [&](const char* key) { return titles.value(QLatin1String(key)).toString(); };
        heading(t("Поради", "Tips"));

        // Each part of the tips stays on one page.
        bool first = true;
        std::size_t start = m_strips.size();
        const auto nextRow = [&]() {
            keepWhole(start);
            if (!first) {
                gap(mm(6));
            }
            first = false;
            start = m_strips.size();
        };

        const auto& topics = m_content.report.recommendations;
        for (std::size_t i = 0; i < topics.size(); ++i) {
            if (i == 0) {
                nextRow();
            } else {
                gap(mm(2));
            }
            const QString url = QString::fromStdString(topics[i].resource);
            row(i == 0 ? titleOf("study") : QString(),
                wrap(QString::fromStdString(topics[i].topic), font(TextPt), m_textWidth, url), 0, Ink, {}, true);
            m_strips.back().keep = true;
            row({}, wrap(url, font(SmallPt), m_textWidth, url), 0, Link, {}, true);
        }

        const QVariantMap criteriaTips = m_tips.value(QStringLiteral("criteria")).toMap();
        for (qsizetype i = 0; i < m_content.weakCriteria.size(); ++i) {
            if (i == 0) {
                nextRow();
            } else {
                gap(mm(2));
            }
            const QVariantMap weak = m_content.weakCriteria[i].toMap();
            const QVariantMap tip = criteriaTips.value(weak.value(QStringLiteral("key")).toString()).toMap();
            const int score = weak.value(QStringLiteral("score")).toInt();
            const QString name = tip.value(QStringLiteral("name")).toString();
            const QFont nameFont = font(TextPt, QFont::DemiBold);
            const qreal scoreRight = m_textX + m_textWidth;
            row(i == 0 ? titleOf("answer") : QString(), wrap(name, nameFont, m_textWidth - mm(30)), 0, Ink, {}, true);
            Strip& nameStrip = m_strips.back();
            nameStrip.keep = true;
            nameStrip.draw = [this, base = nameStrip.draw, nameFont, score, scoreRight](QPainter& painter, qreal y) {
                base(painter, y);
                const QFontMetricsF metrics(nameFont, &m_writer);
                const qreal baseline = y + (lineHeight(nameFont) - metrics.height()) / 2 + metrics.ascent();
                drawScore(painter, score, TextPt, TextPt, scoreRight, baseline);
            };
            row({}, wrap(tip.value(QStringLiteral("tip")).toString(), font(TextPt), m_textWidth), 0, Ink, {}, true);
        }

        for (const char* key : {"behaviour", "preparation"}) {
            nextRow();
            listRow(titleOf(key), m_tips.value(QLatin1String(key)).toStringList());
        }
        keepWhole(start);
    }

    // ---------------------------------------------------------------- Pages

    using Page = std::vector<std::pair<const Strip*, qreal>>;

    std::vector<Page> paginate() const {
        std::vector<Page> pages(1);
        qreal y = m_top;
        const auto newPage = [&]() {
            pages.emplace_back();
            y = m_top;
        };
        for (std::size_t i = 0; i < m_strips.size();) {
            std::size_t end = i;
            qreal height = m_strips[i].height;
            while (m_strips[end].keep && end + 1 < m_strips.size()) {
                height += m_strips[++end].height;
            }
            if (y + height > m_bottom && !pages.back().empty()) {
                newPage();
            }
            for (; i <= end; ++i) {
                const Strip& strip = m_strips[i];
                if (strip.gap && pages.back().empty()) {
                    continue;
                }
                // Only a chain longer than a page gets here.
                if (y + strip.height > m_bottom && !pages.back().empty() && !strip.gap) {
                    newPage();
                }
                pages.back().emplace_back(&strip, y);
                y += strip.height;
            }
        }
        return pages;
    }

    void footer(QPainter& painter, int number, int total) const {
        const QFont f = font(SmallPt);
        const qreal height = lineHeight(f);
        const qreal y = m_writer.height() - mm(13) - height;
        drawText(painter, QStringLiteral("Dev Dialogue"), f, Muted, m_left, y, height);
        drawText(painter, t("Сторінка %1 з %2", "Page %1 of %2").arg(number).arg(total), f, Muted, m_left + m_width, y,
                 height, true);
    }

    const ReportPdfContent& m_content;
    QPdfWriter& m_writer;
    QVariantMap m_tips;
    qreal m_left{0};
    qreal m_width{0};
    qreal m_top{0};
    qreal m_bottom{0};
    qreal m_gutter{0};
    qreal m_column{0};
    qreal m_textX{0};
    qreal m_textWidth{0};
    std::vector<Strip> m_strips;
};

} // namespace

bool writeReportPdf(const ReportPdfContent& content, const QString& filePath) {
    QPdfWriter writer(filePath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(300);
    writer.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
    writer.setTitle(QString::fromUtf8(content.uk ? "Звіт про співбесіду" : "Interview report"));
    writer.setCreator(QStringLiteral("Dev Dialogue"));

    QPainter painter(&writer);
    if (!painter.isActive()) {
        return false;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    ReportDocument document(content, writer);
    document.build();
    document.paint(painter);
    return painter.end();
}

} // namespace devdialogue::viewmodels
