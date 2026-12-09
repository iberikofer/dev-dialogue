#include "viewmodels/LeaderboardViewModel.hpp"

#include <QPointer>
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

QString conciseSnippet(const QString& text) {
    QString clean = text.simplified();
    if (clean.size() > 110) {
        clean = clean.left(107).trimmed() + QStringLiteral("...");
    }
    return clean;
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
        {QStringLiteral("bestScore"), entry.bestScore}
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
    if (!m_service || !m_authService || !m_authService->isAuthenticated()) {
        m_items.clear();
        m_topThree.clear();
        m_myEntry.clear();
        m_totalCount = 0;
        m_totalPages = 0;
        m_isLoading = false;
        m_errorMessage.clear();
        emit stateChanged();
        return;
    }

    if (!m_optionsLoaded) {
        loadOptions();
    }

    m_isLoading = true;
    m_errorMessage.clear();
    emit stateChanged();

    QPointer<LeaderboardViewModel> guard(this);
    m_service->fetchLeaderboard(
        m_direction,
        m_level,
        m_period,
        m_page,
        DefaultPageSize,
        [guard](bool success, const models::LeaderboardResponseDto& response, const QString& error) {
            if (!guard) {
                return;
            }
            guard->m_isLoading = false;
            if (!success) {
                guard->m_errorMessage = error;
                guard->m_items.clear();
                guard->m_topThree.clear();
                guard->m_myEntry.clear();
                guard->emit stateChanged();
                return;
            }

            guard->m_errorMessage.clear();
            guard->m_totalCount = response.totalCount;
            guard->m_page = std::max(1, response.page);
            guard->m_totalPages = response.totalPages;
            guard->m_minCompletedInterviews = std::max(1, response.minCompletedInterviews);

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
            emit guard->stateChanged();
        });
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

    const int count = std::min(BlitzQuestionCount, static_cast<int>(pool.size()));
    m_blitzItems.clear();
    m_blitzItems.reserve(count);

    for (int i = 0; i < count; ++i) {
        const auto& target = pool.at(i);
        QVector<int> distractorIndices;
        for (int j = 0; j < pool.size(); ++j) {
            if (j != i) {
                distractorIndices.append(j);
            }
        }
        std::shuffle(distractorIndices.begin(), distractorIndices.end(), rng);

        struct ChoicePair {
            QString en;
            QString uk;
            bool isCorrect{false};
        };
        QVector<ChoicePair> choices;
        choices.append({conciseSnippet(target.answerEn), conciseSnippet(target.answerUk), true});
        for (int k = 0; k < 3 && k < distractorIndices.size(); ++k) {
            const auto& d = pool.at(distractorIndices.at(k));
            choices.append({conciseSnippet(d.answerEn), conciseSnippet(d.answerUk), false});
        }
        std::shuffle(choices.begin(), choices.end(), rng);

        BlitzItem item;
        item.promptEn = target.questionEn;
        item.promptUk = target.questionUk;
        for (int c = 0; c < choices.size(); ++c) {
            item.optionsEn.append(choices.at(c).en);
            item.optionsUk.append(choices.at(c).uk);
            if (choices.at(c).isCorrect) {
                item.correctIndex = c;
            }
        }
        m_blitzItems.append(std::move(item));
    }

    m_blitzActive = true;
    m_blitzCompleted = false;
    m_blitzIndex = 0;
    m_blitzScore = 0;
    m_blitzElapsedSeconds = 0;
    emit blitzChanged();
}

void LeaderboardViewModel::answerBlitz(int optionIndex) {
    if (!m_blitzActive || m_blitzCompleted || m_blitzIndex < 0 || m_blitzIndex >= m_blitzItems.size()) {
        return;
    }
    if (optionIndex == m_blitzItems.at(m_blitzIndex).correctIndex) {
        m_blitzScore++;
    }
    if (m_blitzIndex + 1 >= m_blitzItems.size()) {
        m_blitzCompleted = true;
        m_blitzActive = false;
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
    }
    emit blitzChanged();
}

void LeaderboardViewModel::tickBlitzSecond() {
    if (m_blitzActive && !m_blitzCompleted) {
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
    emit blitzChanged();
}

QVariantMap LeaderboardViewModel::currentBlitzQuestion() const {
    if (!m_blitzActive || m_blitzCompleted || m_blitzIndex < 0 || m_blitzIndex >= m_blitzItems.size()) {
        return {};
    }
    const auto& item = m_blitzItems.at(m_blitzIndex);
    const bool uk = isUk();
    return QVariantMap{
        {QStringLiteral("prompt"), uk ? item.promptUk : item.promptEn},
        {QStringLiteral("options"), uk ? item.optionsUk : item.optionsEn}
    };
}

} // namespace devdialogue::viewmodels
