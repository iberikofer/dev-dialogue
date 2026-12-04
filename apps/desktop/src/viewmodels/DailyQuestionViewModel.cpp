#include "viewmodels/DailyQuestionViewModel.hpp"

#include <QSet>
#include <algorithm>

namespace devdialogue::viewmodels {

namespace {

constexpr qint64 MaxStreakHistoryDays = 365;

QString directionLabel(const QString& dir, bool uk) {
    if (dir == QLatin1String("frontend")) return QStringLiteral("Frontend");
    if (dir == QLatin1String("backend")) return QStringLiteral("Backend");
    if (dir == QLatin1String("devops")) return QStringLiteral("DevOps");
    if (dir == QLatin1String("qa")) return uk ? QStringLiteral("QA / Тестування") : QStringLiteral("QA");
    if (dir == QLatin1String("pm")) return uk ? QStringLiteral("PM / Менеджмент") : QStringLiteral("PM");
    return dir;
}

QString levelLabel(const QString& lvl) {
    if (lvl == QLatin1String("trainee")) return QStringLiteral("Trainee");
    if (lvl == QLatin1String("junior")) return QStringLiteral("Junior");
    if (lvl == QLatin1String("middle")) return QStringLiteral("Middle");
    if (lvl == QLatin1String("senior")) return QStringLiteral("Senior");
    return lvl;
}

quint64 hashCalendarDate(const QDate& date) {
    quint64 x = static_cast<quint64>(date.year()) * 10000ULL +
                static_cast<quint64>(date.month()) * 100ULL +
                static_cast<quint64>(date.day());
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

} // namespace

DailyQuestionViewModel::DailyQuestionViewModel(
    std::shared_ptr<services::IQuestionTrainingService> trainingService,
    std::shared_ptr<services::LocalStore> store,
    std::shared_ptr<services::AchievementService> achievementService,
    QObject* parent
)
    : QObject(parent),
      m_trainingService(std::move(trainingService)),
      m_store(std::move(store)),
      m_achievementService(std::move(achievementService)) {
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            m_activeDate = QDate();
            m_answerRevealed = false;
            if (!m_userAnswerText.isEmpty()) {
                m_userAnswerText.clear();
                emit userAnswerTextChanged();
            }
            refreshForToday();
        });
    }
    refreshForToday();
}

QDate DailyQuestionViewModel::today() const {
    return m_dateProvider ? m_dateProvider() : QDate::currentDate();
}

void DailyQuestionViewModel::setDateProvider(std::function<QDate()> provider) {
    m_dateProvider = std::move(provider);
    refreshForToday();
}

bool DailyQuestionViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

void DailyQuestionViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    emit stateChanged();
}

void DailyQuestionViewModel::setUserAnswerText(const QString& text) {
    if (m_userAnswerText != text) {
        m_userAnswerText = text;
        emit userAnswerTextChanged();
    }
}

models::FlashcardItem DailyQuestionViewModel::pickCardForDate(const QDate& date) const {
    if (!m_trainingService) {
        return {};
    }
    const QVector<models::FlashcardItem> cards = m_trainingService->allCards();
    if (cards.isEmpty()) {
        return {};
    }
    const quint64 idx = hashCalendarDate(date) % static_cast<quint64>(cards.size());
    return cards.at(static_cast<qsizetype>(idx));
}

int DailyQuestionViewModel::computeEffectiveStreak(
    const models::DailyQuestionState& state,
    const QDate& today
) const {
    if (!today.isValid() || state.lastAnsweredDate.isEmpty()) {
        return 0;
    }
    const QDate lastDate = QDate::fromString(state.lastAnsweredDate, Qt::ISODate);
    if (!lastDate.isValid()) {
        return 0;
    }

    const qint64 daysDiff = lastDate.daysTo(today);
    if (daysDiff == 0 || daysDiff == 1) {
        return std::max(0, state.streakCount);
    }
    if (daysDiff > 1) {
        // User skipped at least one full local calendar day.
        return 0;
    }

    // System clock was moved backward after an answer on a later date:
    // compute consecutive answered days ending on `today` (or yesterday) safely without breaking stored data.
    QSet<QDate> answeredDates;
    for (const QString& iso : state.historyDates) {
        const QDate d = QDate::fromString(iso, Qt::ISODate);
        if (d.isValid()) {
            answeredDates.insert(d);
        }
    }

    int count = 0;
    QDate cursor = answeredDates.contains(today) ? today : today.addDays(-1);
    while (answeredDates.contains(cursor) && count < MaxStreakHistoryDays) {
        count++;
        cursor = cursor.addDays(-1);
    }
    return count;
}

void DailyQuestionViewModel::refreshForToday() {
    const QDate today = this->today();
    const bool dateChanged = (m_activeDate != today);
    m_activeDate = today;
    m_todayDateText = today.toString(QStringLiteral("dd.MM.yyyy"));
    m_todayCard = pickCardForDate(today);

    const QString todayIso = today.toString(Qt::ISODate);
    if (m_store) {
        const models::DailyQuestionState& state = m_store->dailyState();
        m_hasAnsweredToday = state.historyDates.contains(todayIso) || state.lastAnsweredDate == todayIso;
        m_answeredKnownToday = m_hasAnsweredToday && (state.lastAnsweredDate == todayIso) ? state.lastAnsweredKnown : false;
        m_effectiveStreak = computeEffectiveStreak(state, today);
        m_bestStreak = state.bestStreak;
        m_totalAnsweredDays = static_cast<int>(state.historyDates.size());
    } else {
        m_hasAnsweredToday = false;
        m_answeredKnownToday = false;
        m_effectiveStreak = 0;
        m_bestStreak = 0;
        m_totalAnsweredDays = 0;
    }

    if (m_hasAnsweredToday) {
        m_answerRevealed = true;
    } else if (dateChanged) {
        m_answerRevealed = false;
        if (!m_userAnswerText.isEmpty()) {
            m_userAnswerText.clear();
            emit userAnswerTextChanged();
        }
    }

    emit stateChanged();
}

void DailyQuestionViewModel::submitAnswerAndReveal() {
    refreshForToday();
    if (!m_answerRevealed) {
        m_answerRevealed = true;
        emit stateChanged();
    }
}

void DailyQuestionViewModel::markTodayResult(bool known) {
    refreshForToday();
    if (m_hasAnsweredToday || !m_store) {
        return;
    }

    const QDate today = this->today();
    const QString todayIso = today.toString(Qt::ISODate);
    models::DailyQuestionState state = m_store->dailyState();

    if (state.historyDates.contains(todayIso) || state.lastAnsweredDate == todayIso) {
        return;
    }

    state.historyDates.append(todayIso);
    if (state.historyDates.size() > MaxStreakHistoryDays) {
        state.historyDates.removeFirst();
    }

    const QDate lastDate = QDate::fromString(state.lastAnsweredDate, Qt::ISODate);
    if (!lastDate.isValid() || lastDate < today) {
        if (lastDate.isValid() && lastDate.daysTo(today) == 1) {
            state.streakCount = std::max(0, state.streakCount) + 1;
        } else {
            state.streakCount = 1;
        }
        state.lastAnsweredDate = todayIso;
        state.lastAnsweredKnown = known;
    }
    state.bestStreak = std::max(state.bestStreak, state.streakCount);

    m_store->setDailyState(state);

    m_hasAnsweredToday = true;
    m_answeredKnownToday = known;
    m_answerRevealed = true;
    m_effectiveStreak = computeEffectiveStreak(state, today);
    m_bestStreak = state.bestStreak;
    m_totalAnsweredDays = static_cast<int>(state.historyDates.size());

    emit stateChanged();

    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("daily_answered"));
    }
}

QVariantMap DailyQuestionViewModel::card() const {
    QVariantMap map;
    if (m_todayCard.id.isEmpty()) {
        return map;
    }
    const bool uk = isUk();
    map[QStringLiteral("id")] = m_todayCard.id;
    map[QStringLiteral("direction")] = m_todayCard.direction;
    map[QStringLiteral("directionTitle")] = directionLabel(m_todayCard.direction, uk);
    map[QStringLiteral("topicId")] = m_todayCard.topicId;
    map[QStringLiteral("topicTitle")] = uk ? m_todayCard.topicTitleUk : m_todayCard.topicTitleEn;
    map[QStringLiteral("level")] = m_todayCard.level;
    map[QStringLiteral("levelTitle")] = levelLabel(m_todayCard.level);
    map[QStringLiteral("question")] = uk ? m_todayCard.questionUk : m_todayCard.questionEn;
    map[QStringLiteral("answer")] = uk ? m_todayCard.answerUk : m_todayCard.answerEn;
    map[QStringLiteral("resourceTitle")] = uk ? m_todayCard.resourceTitleUk : m_todayCard.resourceTitleEn;
    map[QStringLiteral("resourceUrl")] = m_todayCard.resourceUrl;
    return map;
}

} // namespace devdialogue::viewmodels
