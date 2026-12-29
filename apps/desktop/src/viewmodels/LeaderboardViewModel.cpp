#include "viewmodels/LeaderboardViewModel.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <random>

namespace devdialogue::viewmodels {

namespace {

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

struct TermMatch {
    int start{0};
    int length{0};
    QString term;
};

bool isCommonEnglishStopWord(const QString& lower) {
    static const QSet<QString> kStopWords = {
        QStringLiteral("the"), QStringLiteral("and"), QStringLiteral("for"), QStringLiteral("with"),
        QStringLiteral("from"), QStringLiteral("that"), QStringLiteral("this"), QStringLiteral("use"),
        QStringLiteral("can"), QStringLiteral("are"), QStringLiteral("not"), QStringLiteral("only"),
        QStringLiteral("both"), QStringLiteral("when"), QStringLiteral("into"), QStringLiteral("more"),
        QStringLiteral("less"), QStringLiteral("each"), QStringLiteral("all"), QStringLiteral("one"),
        QStringLiteral("two"), QStringLiteral("also"), QStringLiteral("such"), QStringLiteral("than"),
        QStringLiteral("then"), QStringLiteral("will"), QStringLiteral("have"), QStringLiteral("has"),
        QStringLiteral("but"), QStringLiteral("its"), QStringLiteral("per"), QStringLiteral("via"),
        QStringLiteral("new"), QStringLiteral("way"), QStringLiteral("set"), QStringLiteral("get"),
        QStringLiteral("run"), QStringLiteral("how"), QStringLiteral("why"), QStringLiteral("what"),
        QStringLiteral("which"), QStringLiteral("while"), QStringLiteral("where"), QStringLiteral("their"),
        QStringLiteral("they"), QStringLiteral("them"), QStringLiteral("your"), QStringLiteral("you"),
        QStringLiteral("using"), QStringLiteral("used"), QStringLiteral("instead"), QStringLiteral("without"),
        QStringLiteral("between"), QStringLiteral("over"), QStringLiteral("under"), QStringLiteral("after"),
        QStringLiteral("before"), QStringLiteral("should"), QStringLiteral("could"), QStringLiteral("would"),
        QStringLiteral("make"), QStringLiteral("makes"), QStringLiteral("keep"), QStringLiteral("keeps"),
        QStringLiteral("ensure"), QStringLiteral("ensures"), QStringLiteral("include"), QStringLiteral("includes"),
        QStringLiteral("cover"), QStringLiteral("area"), QStringLiteral("extra"), QStringLiteral("generic"),
        QStringLiteral("elements"), QStringLiteral("document"), QStringLiteral("structure"), QStringLiteral("data"),
        QStringLiteral("code"), QStringLiteral("time"), QStringLiteral("user"), QStringLiteral("users"),
        QStringLiteral("system"), QStringLiteral("state"), QStringLiteral("value"), QStringLiteral("values"),
        QStringLiteral("type"), QStringLiteral("types"), QStringLiteral("work"), QStringLiteral("works")
    };
    return kStopWords.contains(lower);
}

QVector<TermMatch> findCandidateTerms(const QString& text, bool isUkText) {
    QVector<TermMatch> matches;
    static const QRegularExpression kLatinTermRe(
        QStringLiteral(R"((?<![A-Za-z0-9_/.-])[A-Za-z][A-Za-z0-9_+./-]{1,22}(?:\s+[A-Z][A-Za-z0-9_+./-]{1,16})?(?![A-Za-z0-9_/-]))"));

    auto it = kLatinTermRe.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        QString term = m.captured(0).trimmed();
        while (term.endsWith(QLatin1Char('.')) || term.endsWith(QLatin1Char(','))
               || term.endsWith(QLatin1Char(':')) || term.endsWith(QLatin1Char(';'))) {
            term.chop(1);
        }
        if (term.size() < 2 || term.size() > 24) {
            continue;
        }
        if (term.startsWith(QStringLiteral("http"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString lower = term.toLower();
        if (!isUkText && isCommonEnglishStopWord(lower)) {
            // In English answers, skip plain prose words; prefer technical terms.
            bool hasUpperOrSymbol = false;
            for (int i = 1; i < term.size(); ++i) {
                const QChar ch = term.at(i);
                if (ch.isUpper() || ch == QLatin1Char('-') || ch == QLatin1Char('_')
                    || ch == QLatin1Char('/') || ch == QLatin1Char('+') || ch.isDigit()) {
                    hasUpperOrSymbol = true;
                    break;
                }
            }
            if (!hasUpperOrSymbol && term.size() < 6) {
                continue;
            }
        }
        if (!isUkText && isCommonEnglishStopWord(lower)) {
            continue;
        }
        matches.append({static_cast<int>(m.capturedStart(0)), static_cast<int>(term.size()), term});
    }

    if (isUkText && matches.size() < 2) {
        static const QStringList kUkDict = {
            QStringLiteral("оптимістичні оновлення"),
            QStringLiteral("ідемпотентність"),
            QStringLiteral("ін'єкція залежностей"),
            QStringLiteral("транзакція"),
            QStringLiteral("транзакції"),
            QStringLiteral("замикання"),
            QStringLiteral("специфічність"),
            QStringLiteral("серіалізація"),
            QStringLiteral("асинхронність"),
            QStringLiteral("балансувальник"),
            QStringLiteral("реплікація"),
            QStringLiteral("валідація"),
            QStringLiteral("маршрутизація"),
            QStringLiteral("доступність"),
            QStringLiteral("контейнер"),
            QStringLiteral("міграції"),
            QStringLiteral("індекси"),
            QStringLiteral("індекс"),
            QStringLiteral("кеш")
        };
        for (const QString& kw : kUkDict) {
            const int idx = static_cast<int>(text.indexOf(kw, 0, Qt::CaseInsensitive));
            if (idx >= 0) {
                bool overlaps = false;
                for (const auto& existing : matches) {
                    const int exEnd = existing.start + existing.length;
                    const int kwEnd = idx + static_cast<int>(kw.size());
                    if (!(kwEnd <= existing.start || idx >= exEnd)) {
                        overlaps = true;
                        break;
                    }
                }
                if (!overlaps) {
                    matches.append({idx, static_cast<int>(kw.size()), text.mid(idx, kw.size())});
                }
            }
        }
    }

    // Deduplicate by lowercase term while preserving first occurrence
    QVector<TermMatch> uniqueMatches;
    QSet<QString> seen;
    std::sort(matches.begin(), matches.end(), [](const TermMatch& a, const TermMatch& b) {
        return a.start < b.start;
    });
    for (const auto& m : matches) {
        const QString key = m.term.toLower();
        if (!seen.contains(key)) {
            seen.insert(key);
            uniqueMatches.append(m);
        }
    }
    return uniqueMatches;
}

QStringList collectDistractorPool(const QVector<models::FlashcardItem>& pool, bool uk) {
    QStringList all;
    QSet<QString> seen;
    for (const auto& card : pool) {
        const QString& ans = uk ? card.answerUk : card.answerEn;
        const auto candidates = findCandidateTerms(ans, uk);
        for (const auto& c : candidates) {
            const QString key = c.term.toLower();
            if (!seen.contains(key)) {
                seen.insert(key);
                all.append(c.term);
            }
        }
    }
    return all;
}

} // namespace

LeaderboardViewModel::LeaderboardViewModel(
    std::shared_ptr<services::LeaderboardService> leaderboardService,
    std::shared_ptr<services::AuthService> authService,
    std::shared_ptr<services::IQuestionTrainingService> trainingService,
    std::shared_ptr<services::LocalStore> store,
    QObject* parent
)
    : QObject(parent),
      m_service(std::move(leaderboardService)),
      m_authService(std::move(authService)),
      m_trainingService(std::move(trainingService)),
      m_store(std::move(store)) {
    rebuildOptions();
    if (m_store) {
        m_blitzBestScore = m_store->blitzBestScore();
        m_blitzBestTimeSeconds = m_store->blitzBestTimeSeconds();
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            m_blitzBestScore = m_store->blitzBestScore();
            m_blitzBestTimeSeconds = m_store->blitzBestTimeSeconds();
            resetBlitz();
        });
    }
}

bool LeaderboardViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() != QStringLiteral("en");
}

void LeaderboardViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    rebuildOptions();
    emit blitzChanged();
}

void LeaderboardViewModel::setMode(const QString& mode) {
    QString next = mode.trimmed().toLower();
    if (next != QLatin1String("overall") && next != QLatin1String("interviews") &&
        next != QLatin1String("streaks") && next != QLatin1String("achievements")) {
        next = QStringLiteral("overall");
    }
    if (m_mode == next) {
        return;
    }
    m_mode = next;
    m_page = 1;
    // Clear previous mode's rows immediately so tabs never flash stale columns/numbers.
    m_items.clear();
    m_topThree.clear();
    m_myEntry.clear();
    m_totalCount = 0;
    m_totalPages = 0;
    emit filtersChanged();
    refresh();
}

void LeaderboardViewModel::setDirection(const QString& direction) {
    const QString next = direction.trimmed().toLower();
    if (m_direction == next) {
        return;
    }
    m_direction = next;
    m_page = 1;
    emit filtersChanged();
    refresh();
}

void LeaderboardViewModel::setLevel(const QString& level) {
    const QString next = level.trimmed().toLower();
    if (m_level == next) {
        return;
    }
    m_level = next;
    m_page = 1;
    emit filtersChanged();
    refresh();
}

void LeaderboardViewModel::setPeriod(const QString& period) {
    const QString next = (period.trimmed().toLower() == QLatin1String("week"))
                             ? QStringLiteral("week")
                             : QStringLiteral("all");
    if (m_period == next) {
        return;
    }
    m_period = next;
    m_page = 1;
    emit filtersChanged();
    refresh();
}

void LeaderboardViewModel::rebuildOptions() {
    const bool uk = isUk();

    QVariantList dirs;
    dirs.append(QVariantMap{
        {QStringLiteral("value"), QString()},
        {QStringLiteral("label"), uk ? QStringLiteral("Усі напрями") : QStringLiteral("All tracks")}
    });
    for (const QString& d : m_rawDirections) {
        dirs.append(QVariantMap{
            {QStringLiteral("value"), d},
            {QStringLiteral("label"), directionLabel(d, uk)}
        });
    }

    QVariantList lvls;
    lvls.append(QVariantMap{
        {QStringLiteral("value"), QString()},
        {QStringLiteral("label"), uk ? QStringLiteral("Усі рівні") : QStringLiteral("All levels")}
    });
    for (const QString& l : m_rawLevels) {
        lvls.append(QVariantMap{
            {QStringLiteral("value"), l},
            {QStringLiteral("label"), levelLabel(l)}
        });
    }

    m_directionOptions = dirs;
    m_levelOptions = lvls;
    emit optionsChanged();
}

QVariantMap LeaderboardViewModel::mapEntry(const models::LeaderboardEntryDto& entry) const {
    return QVariantMap{
        {QStringLiteral("rank"), entry.rank},
        {QStringLiteral("nickname"), QString::fromStdString(entry.nickname)},
        {QStringLiteral("averageScore"), entry.averageScore},
        {QStringLiteral("completedInterviews"), entry.completedInterviews},
        {QStringLiteral("bestScore"), entry.bestScore},
        {QStringLiteral("primaryScore"), entry.primaryScore},
        {QStringLiteral("achievementsCount"), entry.achievementsCount},
        {QStringLiteral("achievementPoints"), entry.achievementPoints},
        {QStringLiteral("currentStreak"), entry.currentStreak},
        {QStringLiteral("bestStreak"), entry.bestStreak},
        {QStringLiteral("quizTotalAnswers"), entry.quizTotalAnswers}
    };
}

void LeaderboardViewModel::loadOptions() {
    if (!m_service || m_optionsLoaded) {
        return;
    }
    QPointer<LeaderboardViewModel> guard(this);
    m_service->fetchOptions([guard](bool success, const models::OptionsResponse& options) {
        if (!guard || !success) {
            return;
        }
        if (!options.directions.empty()) {
            guard->m_rawDirections.clear();
            for (const auto& d : options.directions) {
                guard->m_rawDirections.append(QString::fromStdString(d));
            }
        }
        if (!options.levels.empty()) {
            guard->m_rawLevels.clear();
            for (const auto& l : options.levels) {
                guard->m_rawLevels.append(QString::fromStdString(l));
            }
        }
        guard->m_optionsLoaded = true;
        guard->rebuildOptions();
    });
}

void LeaderboardViewModel::goToPage(int page) {
    const int clamped = std::max(1, page);
    if (m_totalPages > 0 && clamped > m_totalPages) {
        return;
    }
    if (m_page != clamped) {
        m_page = clamped;
        refresh();
    }
}

void LeaderboardViewModel::refresh() {
    const bool hasCloud = m_authService && m_authService->hasCloudSession();
    const bool isDemoReadOnly = m_authService && m_authService->isMockUser();
    if (!m_service || (!hasCloud && !isDemoReadOnly)) {
        m_items.clear();
        m_topThree.clear();
        m_myEntry.clear();
        m_totalCount = 0;
        m_totalPages = 0;
        m_isLoading = false;
        m_isRefreshing = false;
        m_errorMessage.clear();
        emit stateChanged();
        return;
    }

    if (hasCloud && !m_optionsLoaded) {
        loadOptions();
    }

    // Local-First: hydrate immediately from cached snapshot if it matches current mode
    if (m_items.isEmpty() && m_page == 1 && m_store && !m_store->cachedLeaderboardJson().isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(m_store->cachedLeaderboardJson().toUtf8());
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            const QString cachedMode = obj.value(QStringLiteral("mode")).toString(QStringLiteral("overall"));
            if (cachedMode == m_mode) {
                const QVariantList cachedItems = obj.value(QStringLiteral("items")).toArray().toVariantList();
                const QVariantList cachedTop = obj.value(QStringLiteral("topThree")).toArray().toVariantList();
                const QVariantMap cachedMy = obj.value(QStringLiteral("myEntry")).toObject().toVariantMap();
                if (!cachedItems.isEmpty()) {
                    m_items = cachedItems;
                    m_topThree = cachedTop;
                    m_myEntry = cachedMy;
                    m_totalCount = obj.value(QStringLiteral("totalCount")).toInt(static_cast<int>(cachedItems.size()));
                    m_totalPages = std::max(1, obj.value(QStringLiteral("totalPages")).toInt(1));
                    m_minCompletedInterviews = std::max(1, obj.value(QStringLiteral("minCompletedInterviews")).toInt(1));
                    m_totalAchievements = std::max(1, obj.value(QStringLiteral("totalAchievements")).toInt(14));
                    m_maxAchievementPoints = std::max(1, obj.value(QStringLiteral("maxAchievementPoints")).toInt(350));
                }
            }
        }
    }

    m_isLoading = m_items.isEmpty();
    m_isRefreshing = true;
    m_errorMessage.clear();
    emit stateChanged();

    const QString requestedMode = m_mode;
    QPointer<LeaderboardViewModel> guard(this);
    m_service->fetchLeaderboard(
        requestedMode,
        m_direction,
        m_level,
        m_period,
        m_page,
        DefaultPageSize,
        [guard, requestedMode](bool success, const models::LeaderboardResponseDto& response, const QString& error) {
            if (!guard || guard->m_mode != requestedMode) {
                return;
            }
            guard->m_isLoading = false;
            guard->m_isRefreshing = false;
            if (!success) {
                // Keep cached leaderboard visible if cloud is temporarily sleeping/unreachable
                if (guard->m_items.isEmpty()) {
                    guard->m_errorMessage = error;
                }
                guard->emit stateChanged();
                return;
            }

            guard->m_errorMessage.clear();
            guard->m_totalCount = response.totalCount;
            guard->m_page = std::max(1, response.page);
            guard->m_totalPages = response.totalPages;
            guard->m_minCompletedInterviews = std::max(1, response.minCompletedInterviews);
            guard->m_totalAchievements = std::max(1, response.totalAchievements);
            guard->m_maxAchievementPoints = std::max(1, response.maxAchievementPoints);

            QVariantList itemsList;
            QVariantList topList;
            itemsList.reserve(static_cast<qsizetype>(response.items.size()));
            for (const auto& entry : response.items) {
                const QVariantMap mapped = guard->mapEntry(entry);
                itemsList.append(mapped);
                if (guard->m_page == 1 && entry.rank >= 1 && entry.rank <= 3) {
                    topList.append(mapped);
                }
            }
            guard->m_items = itemsList;
            guard->m_topThree = topList;
            guard->m_myEntry = response.myEntry.has_value()
                                   ? guard->mapEntry(*response.myEntry)
                                   : QVariantMap{};

            if (guard->m_page == 1 && guard->m_store) {
                QJsonObject snap;
                snap.insert(QStringLiteral("mode"), requestedMode);
                snap.insert(QStringLiteral("items"), QJsonArray::fromVariantList(itemsList));
                snap.insert(QStringLiteral("topThree"), QJsonArray::fromVariantList(topList));
                snap.insert(QStringLiteral("myEntry"), QJsonObject::fromVariantMap(guard->m_myEntry));
                snap.insert(QStringLiteral("totalCount"), guard->m_totalCount);
                snap.insert(QStringLiteral("totalPages"), guard->m_totalPages);
                snap.insert(QStringLiteral("minCompletedInterviews"), guard->m_minCompletedInterviews);
                snap.insert(QStringLiteral("totalAchievements"), guard->m_totalAchievements);
                snap.insert(QStringLiteral("maxAchievementPoints"), guard->m_maxAchievementPoints);
                guard->m_store->setCachedLeaderboardJson(
                    QString::fromUtf8(QJsonDocument(snap).toJson(QJsonDocument::Compact)));
            }
            emit guard->stateChanged();
        },
        isDemoReadOnly);
}

void LeaderboardViewModel::startBlitz() {
    if (!m_trainingService) {
        return;
    }
    QVector<models::FlashcardItem> pool = m_trainingService->allCards();
    if (pool.size() < 4) {
        return;
    }

    std::random_device rd;
    std::mt19937 rng(rd());
    std::shuffle(pool.begin(), pool.end(), rng);

    QStringList distractorsEn = collectDistractorPool(pool, false);
    QStringList distractorsUk = collectDistractorPool(pool, true);

    auto buildSide = [&rng](const QString& prompt, const QString& answer,
                            const QStringList& globalDistractors, bool ukText) -> PuzzleSide {
        PuzzleSide side;
        side.prompt = prompt;

        QVector<TermMatch> candidates = findCandidateTerms(answer, ukText);
        if (candidates.isEmpty()) {
            return side;
        }

        // Pick 1 or 2 terms randomly (preferring 2 when at least 2 candidates exist)
        QVector<int> pickOrder(candidates.size());
        for (int idx = 0; idx < candidates.size(); ++idx) {
            pickOrder[idx] = idx;
        }
        std::shuffle(pickOrder.begin(), pickOrder.end(), rng);
        const int slotCount = std::min(2, static_cast<int>(candidates.size()));
        QVector<TermMatch> chosen;
        for (int s = 0; s < slotCount; ++s) {
            chosen.append(candidates.at(pickOrder.at(s)));
        }
        std::sort(chosen.begin(), chosen.end(), [](const TermMatch& a, const TermMatch& b) {
            return a.start < b.start;
        });

        QString masked = answer;
        for (int s = static_cast<int>(chosen.size()) - 1; s >= 0; --s) {
            const auto& m = chosen.at(s);
            const QString marker = QStringLiteral(" __SLOT_%1__ ").arg(s);
            masked.replace(m.start, m.length, marker);
        }
        side.tokens = masked.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

        QSet<QString> usedLower;
        for (const auto& m : chosen) {
            side.correctTerms.append(m.term);
            side.tagPool.append(m.term);
            usedLower.insert(m.term.toLower());
        }

        QStringList shuffledDist = globalDistractors;
        std::shuffle(shuffledDist.begin(), shuffledDist.end(), rng);
        const int targetPoolSize = std::min(6, slotCount + 4);
        for (const QString& d : shuffledDist) {
            if (side.tagPool.size() >= targetPoolSize) {
                break;
            }
            const QString key = d.toLower();
            if (!usedLower.contains(key)) {
                usedLower.insert(key);
                side.tagPool.append(d);
            }
        }
        std::shuffle(side.tagPool.begin(), side.tagPool.end(), rng);
        return side;
    };

    m_blitzItems.clear();
    m_blitzItems.reserve(BlitzQuestionCount);

    for (int i = 0; i < pool.size() && m_blitzItems.size() < BlitzQuestionCount; ++i) {
        const auto& card = pool.at(i);
        PuzzleSide enSide = buildSide(card.questionEn, card.answerEn, distractorsEn, false);
        PuzzleSide ukSide = buildSide(card.questionUk, card.answerUk, distractorsUk, true);
        if (enSide.correctTerms.isEmpty() || ukSide.correctTerms.isEmpty()) {
            continue;
        }
        BlitzItem item;
        item.en = std::move(enSide);
        item.uk = std::move(ukSide);
        m_blitzItems.append(std::move(item));
    }

    if (m_blitzItems.isEmpty()) {
        return;
    }

    m_blitzActive = true;
    m_blitzCompleted = false;
    m_blitzIndex = 0;
    m_blitzScore = 0;
    m_blitzElapsedSeconds = 0;
    initCurrentRoundSlots();
    emit blitzChanged();
}

void LeaderboardViewModel::initCurrentRoundSlots() {
    m_puzzleSelectedSlots.clear();
    m_puzzleFeedback.clear();
    if (m_blitzIndex < 0 || m_blitzIndex >= m_blitzItems.size()) {
        return;
    }
    const auto& item = m_blitzItems.at(m_blitzIndex);
    const auto& side = isUk() ? item.uk : item.en;
    m_puzzleSelectedSlots.fill(QString(), side.correctTerms.size());
}

void LeaderboardViewModel::answerBlitz(int /*optionIndex*/) {
    // Deprecated by Term Debug puzzle; kept for Q_INVOKABLE backwards compatibility.
}

void LeaderboardViewModel::placePuzzleTag(const QString& tag) {
    if (!m_blitzActive || m_blitzCompleted || !m_puzzleFeedback.isEmpty()
        || m_blitzIndex < 0 || m_blitzIndex >= m_blitzItems.size()) {
        return;
    }
    if (tag.trimmed().isEmpty() || m_puzzleSelectedSlots.contains(tag)) {
        return;
    }

    const int emptyIdx = static_cast<int>(m_puzzleSelectedSlots.indexOf(QString()));
    if (emptyIdx < 0) {
        return;
    }
    m_puzzleSelectedSlots[emptyIdx] = tag;

    // Auto-evaluate once every slot is filled
    if (!m_puzzleSelectedSlots.contains(QString())) {
        const auto& item = m_blitzItems.at(m_blitzIndex);
        const auto& side = isUk() ? item.uk : item.en;
        bool allCorrect = (m_puzzleSelectedSlots.size() == side.correctTerms.size());
        for (int i = 0; i < side.correctTerms.size() && allCorrect; ++i) {
            if (m_puzzleSelectedSlots.at(i).compare(side.correctTerms.at(i), Qt::CaseInsensitive) != 0) {
                allCorrect = false;
            }
        }
        if (allCorrect) {
            m_blitzScore++;
            m_puzzleFeedback = QStringLiteral("correct");
        } else {
            m_puzzleFeedback = QStringLiteral("wrong");
        }
    }
    emit blitzChanged();
}

void LeaderboardViewModel::clearPuzzleSlot(int slotIndex) {
    if (!m_blitzActive || m_blitzCompleted || !m_puzzleFeedback.isEmpty()) {
        return;
    }
    if (slotIndex < 0 || slotIndex >= m_puzzleSelectedSlots.size()) {
        return;
    }
    m_puzzleSelectedSlots[slotIndex].clear();
    emit blitzChanged();
}

void LeaderboardViewModel::advancePuzzleRound() {
    if (!m_blitzActive || m_blitzCompleted) {
        return;
    }
    if (m_blitzIndex + 1 >= m_blitzItems.size()) {
        m_blitzCompleted = true;
        m_blitzActive = false;
        m_puzzleFeedback.clear();
        m_puzzleSelectedSlots.clear();
        const bool betterScore = m_blitzScore > m_blitzBestScore;
        const bool tieFaster = (m_blitzScore == m_blitzBestScore && m_blitzScore > 0
                                && (m_blitzBestTimeSeconds == 0 || m_blitzElapsedSeconds < m_blitzBestTimeSeconds));
        if (betterScore || tieFaster) {
            m_blitzBestScore = m_blitzScore;
            m_blitzBestTimeSeconds = m_blitzElapsedSeconds;
            if (m_store) {
                m_store->updateBlitzRecord(m_blitzBestScore, m_blitzBestTimeSeconds);
            }
        }
    } else {
        m_blitzIndex++;
        initCurrentRoundSlots();
    }
    emit blitzChanged();
}

void LeaderboardViewModel::tickBlitzSecond() {
    if (m_blitzActive && !m_blitzCompleted && m_puzzleFeedback.isEmpty()) {
        m_blitzElapsedSeconds++;
        emit blitzChanged();
    }
}

void LeaderboardViewModel::resetBlitz() {
    m_blitzActive = false;
    m_blitzCompleted = false;
    m_blitzIndex = 0;
    m_blitzScore = 0;
    m_blitzElapsedSeconds = 0;
    m_blitzItems.clear();
    m_puzzleSelectedSlots.clear();
    m_puzzleFeedback.clear();
    emit blitzChanged();
}

QVariantMap LeaderboardViewModel::currentBlitzQuestion() const {
    if (!m_blitzActive || m_blitzCompleted || m_blitzIndex < 0 || m_blitzIndex >= m_blitzItems.size()) {
        return {};
    }
    const auto& item = m_blitzItems.at(m_blitzIndex);
    const auto& side = isUk() ? item.uk : item.en;
    return QVariantMap{
        {QStringLiteral("prompt"), side.prompt},
        {QStringLiteral("tokens"), side.tokens},
        {QStringLiteral("correctTerms"), side.correctTerms},
        {QStringLiteral("tagPool"), side.tagPool}
    };
}

} // namespace devdialogue::viewmodels
