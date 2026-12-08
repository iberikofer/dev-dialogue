#include "viewmodels/DailyQuestionViewModel.hpp"

#include <QDateTime>
#include <QPointer>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <random>
#include <variant>

#include "network/NetworkEndpoints.hpp"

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
    if (lvl == QLatin1String("junior")) return QStringLiteral("Junior");
    if (lvl == QLatin1String("middle")) return QStringLiteral("Middle");
    if (lvl == QLatin1String("senior")) return QStringLiteral("Senior");
    return QStringLiteral("Junior");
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
    std::shared_ptr<network::ApiClient> apiClient,
    QObject* parent
)
    : QObject(parent),
      m_trainingService(std::move(trainingService)),
      m_store(std::move(store)),
      m_achievementService(std::move(achievementService)),
      m_apiClient(std::move(apiClient)) {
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

bool DailyQuestionViewModel::isModelUk() const {
    return m_modelLanguage.trimmed().toLower() != QStringLiteral("en");
}

void DailyQuestionViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    emit stateChanged();
    emit quizChanged();
}

void DailyQuestionViewModel::setModelLanguage(const QString& language) {
    const QString normalized = (language.trimmed().toLower() == QLatin1String("en"))
        ? QStringLiteral("en")
        : QStringLiteral("uk");
    if (m_modelLanguage == normalized) {
        return;
    }
    m_modelLanguage = normalized;
    emit modelLanguageChanged();
    emit quizChanged();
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

QVariantMap DailyQuestionViewModel::cardToMap(const models::FlashcardItem& item, bool useUkText) const {
    QVariantMap map;
    if (item.id.isEmpty()) {
        return map;
    }
    map[QStringLiteral("id")] = item.id;
    map[QStringLiteral("direction")] = item.direction;
    map[QStringLiteral("directionTitle")] = directionLabel(item.direction, useUkText);
    map[QStringLiteral("topicId")] = item.topicId;
    map[QStringLiteral("topicTitle")] = useUkText ? item.topicTitleUk : item.topicTitleEn;
    map[QStringLiteral("level")] = item.level;
    map[QStringLiteral("levelTitle")] = levelLabel(item.level);
    map[QStringLiteral("question")] = useUkText ? item.questionUk : item.questionEn;
    map[QStringLiteral("answer")] = useUkText ? item.answerUk : item.answerEn;
    map[QStringLiteral("resourceTitle")] = useUkText ? item.resourceTitleUk : item.resourceTitleEn;
    map[QStringLiteral("resourceUrl")] = item.resourceUrl;
    return map;
}

QVariantMap DailyQuestionViewModel::card() const {
    return cardToMap(m_todayCard, isUk());
}

QVariantMap DailyQuestionViewModel::currentQuestion() const {
    if (m_quizIndex < 0 || m_quizIndex >= m_quizDeck.size()) {
        return {};
    }
    return cardToMap(m_quizDeck.at(m_quizIndex), isModelUk());
}

void DailyQuestionViewModel::setAdaptiveProfile(
    bool enabled,
    const QString& direction,
    const QString& level,
    const QStringList& knownSkills
) {
    m_adaptiveEnabled = enabled;
    m_adaptiveDirection = direction.trimmed().toLower();
    m_adaptiveLevel = level.trimmed().toLower();
    m_adaptiveKnownSkills = knownSkills;
}

QVector<models::FlashcardItem> DailyQuestionViewModel::buildWeightedQuizDeck(
    const QVector<models::FlashcardItem>& allCards,
    bool adaptiveEnabled,
    const QString& targetDirection,
    const QString& targetLevel,
    const QStringList& knownSkills,
    quint32 seed
) {
    QVector<models::FlashcardItem> deck = allCards;
    if (deck.isEmpty()) {
        return deck;
    }

    const quint32 effectiveSeed = seed != 0
        ? seed
        : static_cast<quint32>(QDateTime::currentMSecsSinceEpoch() & 0xffffffffu);
    std::mt19937 rng(effectiveSeed);

    const QString normDir = targetDirection.trimmed().toLower();
    const QString normLevel = targetLevel.trimmed().toLower();
    if (!adaptiveEnabled || normDir.isEmpty()) {
        std::shuffle(deck.begin(), deck.end(), rng);
        return deck;
    }

    QVector<models::FlashcardItem> matchedPrimary;
    QVector<models::FlashcardItem> matchedSecondary;
    QVector<models::FlashcardItem> generalPool;

    QStringList loweredSkills;
    for (const QString& s : knownSkills) {
        const QString t = s.trimmed().toLower();
        if (t.size() >= 2) {
            loweredSkills.append(t);
        }
    }

    for (const auto& card : allCards) {
        const bool sameDir = card.direction.trimmed().toLower() == normDir;
        if (sameDir) {
            const bool sameLevel = normLevel.isEmpty() || card.level.trimmed().toLower() == normLevel;
            bool skillHit = false;
            const QString hay = (card.questionEn + QLatin1Char(' ') + card.questionUk
                                 + QLatin1Char(' ') + card.topicTitleEn + QLatin1Char(' ') + card.topicTitleUk).toLower();
            for (const QString& sk : loweredSkills) {
                if (hay.contains(sk)) {
                    skillHit = true;
                    break;
                }
            }
            if (sameLevel || skillHit) {
                matchedPrimary.append(card);
            } else {
                matchedSecondary.append(card);
            }
        } else {
            generalPool.append(card);
        }
    }

    std::shuffle(matchedPrimary.begin(), matchedPrimary.end(), rng);
    std::shuffle(matchedSecondary.begin(), matchedSecondary.end(), rng);
    std::shuffle(generalPool.begin(), generalPool.end(), rng);

    QVector<models::FlashcardItem> preferred;
    preferred.reserve(matchedPrimary.size() + matchedSecondary.size());
    preferred.append(matchedPrimary);
    preferred.append(matchedSecondary);

    if (preferred.isEmpty()) {
        std::shuffle(deck.begin(), deck.end(), rng);
        return deck;
    }

    // Interleave ~4 preferred (target track/level/skills) cards per 1 general card (~80% adaptive focus).
    QVector<models::FlashcardItem> weighted;
    weighted.reserve(allCards.size());
    qsizetype pIdx = 0;
    qsizetype gIdx = 0;
    const qsizetype generalCap = std::max<qsizetype>(1, preferred.size() / 4);
    qsizetype generalUsed = 0;

    while (pIdx < preferred.size()) {
        for (int k = 0; k < 4 && pIdx < preferred.size(); ++k) {
            weighted.append(preferred.at(pIdx++));
        }
        if (gIdx < generalPool.size() && generalUsed < generalCap) {
            weighted.append(generalPool.at(gIdx++));
            ++generalUsed;
        }
    }
    while (gIdx < generalPool.size()) {
        weighted.append(generalPool.at(gIdx++));
    }
    return weighted;
}

void DailyQuestionViewModel::startQuiz() {
    m_quizError.clear();
    m_quizResults.clear();
    m_quizSubmissions.clear();
    m_quizAverageScore = 0;
    m_quizIndex = 0;

    if (m_trainingService) {
        const quint32 seed = static_cast<quint32>(
            (QDateTime::currentMSecsSinceEpoch() & 0xffffffffu) ^ (++m_quizSeedCounter * 2654435761u)
        );
        m_quizDeck = buildWeightedQuizDeck(
            m_trainingService->allCards(),
            m_adaptiveEnabled,
            m_adaptiveDirection,
            m_adaptiveLevel,
            m_adaptiveKnownSkills,
            seed
        );
    } else {
        m_quizDeck.clear();
    }

    if (m_quizDeck.isEmpty()) {
        m_quizPhase = QStringLiteral("idle");
        m_quizError = isUk() ? QStringLiteral("Немає доступних питань для квізу.")
                             : QStringLiteral("No quiz questions available.");
    } else {
        m_quizPhase = QStringLiteral("active");
    }
    emit quizChanged();
}

void DailyQuestionViewModel::submitQuizAnswer(const QString& answerText) {
    if (m_quizPhase != QLatin1String("active") || m_quizIndex < 0 || m_quizIndex >= m_quizDeck.size()) {
        return;
    }
    const QString trimmed = answerText.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    m_quizSubmissions.append({m_quizDeck.at(m_quizIndex), trimmed});
    if (m_quizIndex + 1 < m_quizDeck.size()) {
        m_quizIndex += 1;
    } else {
        m_quizIndex = 0;
    }

    emit answerSubmitted();
    emit quizChanged();
}

void DailyQuestionViewModel::finishQuiz() {
    if (m_quizPhase != QLatin1String("active") || m_quizSubmissions.isEmpty()) {
        return;
    }

    m_quizError.clear();
    m_quizPhase = QStringLiteral("evaluating");
    emit quizChanged();

    const bool modelUk = isModelUk();
    const bool uiUk = isUk();
    const auto submissions = m_quizSubmissions;

    auto applyEvaluations = [this, submissions, modelUk](int avgScore, const QHash<QString, QPair<int, QString>>& evalById) {
        QVariantList resultList;
        int sumScore = 0;
        for (int i = 0; i < submissions.size(); ++i) {
            const auto& sub = submissions.at(i);
            const auto pair = evalById.value(sub.card.id, {0, modelUk ? QStringLiteral("Оцінка недоступна.") : QStringLiteral("Evaluation unavailable.")});
            sumScore += pair.first;

            QVariantMap row;
            row[QStringLiteral("id")] = sub.card.id;
            row[QStringLiteral("direction")] = sub.card.direction;
            row[QStringLiteral("directionTitle")] = directionLabel(sub.card.direction, modelUk);
            row[QStringLiteral("level")] = sub.card.level;
            row[QStringLiteral("levelTitle")] = levelLabel(sub.card.level);
            row[QStringLiteral("topicTitle")] = modelUk ? sub.card.topicTitleUk : sub.card.topicTitleEn;
            row[QStringLiteral("question")] = modelUk ? sub.card.questionUk : sub.card.questionEn;
            row[QStringLiteral("expectedAnswer")] = modelUk ? sub.card.answerUk : sub.card.answerEn;
            row[QStringLiteral("userAnswer")] = sub.userAnswer;
            row[QStringLiteral("score")] = pair.first;
            row[QStringLiteral("comment")] = pair.second;
            resultList.append(row);
        }

        m_quizResults = resultList;
        m_quizAverageScore = avgScore >= 0
            ? avgScore
            : (submissions.isEmpty() ? 0 : static_cast<int>(std::round(static_cast<double>(sumScore) / static_cast<double>(submissions.size()))));
        m_quizPhase = QStringLiteral("results");

        // Record daily streak when quiz finishes (even if answered earlier today, emit updated state).
        if (!m_hasAnsweredToday) {
            markTodayResult(m_quizAverageScore >= 60);
        } else if (m_achievementService) {
            m_achievementService->recordEvent(QStringLiteral("daily_answered"));
        }

        emit quizChanged();
    };

    if (!m_apiClient) {
        QHash<QString, QPair<int, QString>> fallback;
        for (const auto& sub : submissions) {
            fallback.insert(sub.card.id, {70, modelUk ? QStringLiteral("Локальна оцінка без активного API.") : QStringLiteral("Local evaluation without active API.")});
        }
        applyEvaluations(70, fallback);
        return;
    }

    nlohmann::json itemsJson = nlohmann::json::array();
    for (const auto& sub : submissions) {
        const QString qText = modelUk ? sub.card.questionUk : sub.card.questionEn;
        const QString expText = modelUk ? sub.card.answerUk : sub.card.answerEn;
        const QString topicText = modelUk ? sub.card.topicTitleUk : sub.card.topicTitleEn;
        itemsJson.push_back({
            {"id", sub.card.id.toStdString()},
            {"direction", sub.card.direction.toStdString()},
            {"level", sub.card.level.toStdString()},
            {"topic", topicText.toStdString()},
            {"question", qText.toStdString()},
            {"expectedAnswer", expText.toStdString()},
            {"userAnswer", sub.userAnswer.toStdString()}
        });
    }

    nlohmann::json body = {
        {"language", modelUk ? "uk" : "en"},
        {"items", itemsJson}
    };

    QPointer<DailyQuestionViewModel> self(this);
    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::QuizEvaluate,
        body,
        [self, submissions, modelUk, uiUk, applyEvaluations](const std::variant<nlohmann::json, models::ApiError>& res) {
            if (!self) {
                return;
            }
            if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                QHash<QString, QPair<int, QString>> evalById;
                const int avg = json->value("averageScore", -1);
                if (json->contains("items") && json->at("items").is_array()) {
                    for (const auto& it : json->at("items")) {
                        const QString id = QString::fromStdString(it.value("id", ""));
                        const int score = std::clamp(it.value("score", 0), 0, 100);
                        const QString comment = QString::fromStdString(it.value("comment", ""));
                        if (!id.isEmpty()) {
                            evalById.insert(id, {score, comment});
                        }
                    }
                }
                applyEvaluations(avg, evalById);
                return;
            }

            self->m_quizError = uiUk
                ? QStringLiteral("Не вдалося звернутися до локальної моделі. Перевірте її стан.")
                : QStringLiteral("Could not reach the local model. Please check its status.");
            self->m_quizPhase = QStringLiteral("active");
            emit self->quizChanged();
        });
}

void DailyQuestionViewModel::resetQuiz() {
    m_quizPhase = QStringLiteral("idle");
    m_quizDeck.clear();
    m_quizIndex = 0;
    m_quizSubmissions.clear();
    m_quizResults.clear();
    m_quizAverageScore = 0;
    m_quizError.clear();
    emit quizChanged();
}

} // namespace devdialogue::viewmodels
