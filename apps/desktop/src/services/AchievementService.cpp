#include "services/AchievementService.hpp"

#include <QDate>
#include <QSet>
#include <algorithm>

namespace devdialogue::services {

namespace {

constexpr int RequiredWorkspaceTabsCount = 7;

} // namespace

AchievementService::AchievementService(
    std::shared_ptr<LocalStore> store,
    std::shared_ptr<IQuestionTrainingService> trainingService,
    QObject* parent
)
    : QObject(parent),
      m_store(std::move(store)),
      m_trainingService(std::move(trainingService)) {
    if (m_store) {
        connect(m_store.get(), &LocalStore::profileChanged, this, [this]() {
            evaluateAll();
            emit achievementsChanged();
        });
    }
    evaluateAll();
}

const QVector<models::AchievementDefinition>& AchievementService::catalog() {
    static const QVector<models::AchievementDefinition> defs = {
        {
            QStringLiteral("explorer"),
            QStringLiteral("Workspace Explorer"), QStringLiteral("Дослідник застосунку"),
            QStringLiteral("Open 7 different sections of the app."),
            QStringLiteral("Відкрити 7 різних розділів застосунку."),
            QStringLiteral("layout-dashboard"),
            RequiredWorkspaceTabsCount
        },
        {
            QStringLiteral("first_card"),
            QStringLiteral("First Flashcard"), QStringLiteral("Перша картка"),
            QStringLiteral("Complete your first flashcard review in Practice."),
            QStringLiteral("Пройти першу картку у вкладці «Тренування питань»."),
            QStringLiteral("refresh-cw"),
            1
        },
        {
            QStringLiteral("ten_cards"),
            QStringLiteral("Steady Pace"), QStringLiteral("Впевнений темп"),
            QStringLiteral("Complete 10 flashcard reviews across training sessions."),
            QStringLiteral("Пройти 10 карток під час тренувань питань."),
            QStringLiteral("rotate-ccw"),
            10
        },
        {
            QStringLiteral("deck_master"),
            QStringLiteral("Deck Master"), QStringLiteral("Знавець колоди"),
            QStringLiteral("Mark 20 flashcards as Known."),
            QStringLiteral("Позначити 20 флешкарток статусом «Знаю»."),
            QStringLiteral("circle-check"),
            20
        },
        {
            QStringLiteral("polymath"),
            QStringLiteral("Broad Horizon"), QStringLiteral("Широкий кругозір"),
            QStringLiteral("Mark at least one known card in 3 different tracks."),
            QStringLiteral("Позначити «Знаю» щонайменше в 3 різних напрямах."),
            QStringLiteral("code-xml"),
            3
        },
        {
            QStringLiteral("prep_analyzer"),
            QStringLiteral("Self-Assessment"), QStringLiteral("Аналіз профілю"),
            QStringLiteral("Analyze your profile in the Preparation tab."),
            QStringLiteral("Виконати аналіз навичок у вкладці «Підготовка»."),
            QStringLiteral("book-open"),
            1
        },
        {
            QStringLiteral("plan_builder"),
            QStringLiteral("Architect of Growth"), QStringLiteral("Архітектор навчання"),
            QStringLiteral("Have at least 3 topics in your Study plan."),
            QStringLiteral("Додати щонайменше 3 теми до «Плану навчання»."),
            QStringLiteral("circle-check-big"),
            3
        },
        {
            QStringLiteral("plan_finisher"),
            QStringLiteral("Goal Achiever"), QStringLiteral("Підкорювач цілей"),
            QStringLiteral("Mark 3 topics as learned in your Study plan."),
            QStringLiteral("Позначити вивченими 3 теми у «Плані навчання»."),
            QStringLiteral("shield-check"),
            3
        },
        {
            QStringLiteral("daily_habit"),
            QStringLiteral("Daily Habit"), QStringLiteral("Щоденна звичка"),
            QStringLiteral("Answer a Daily question for the first time."),
            QStringLiteral("Відповісти вперше на «Питання дня»."),
            QStringLiteral("trending-up"),
            1
        },
        {
            QStringLiteral("streak_3"),
            QStringLiteral("Three-Day Streak"), QStringLiteral("Серія 3 дні"),
            QStringLiteral("Reach a 3-day streak in Daily question."),
            QStringLiteral("Досягти серії з 3 днів поспіль у «Щоденному квізі»."),
            QStringLiteral("trophy"),
            3
        },
        {
            QStringLiteral("first_interview"),
            QStringLiteral("First Interview"), QStringLiteral("Перша співбесіда"),
            QStringLiteral("Complete your first technical interview."),
            QStringLiteral("Завершити першу технічну співбесіду."),
            QStringLiteral("bot"),
            1
        },
        {
            QStringLiteral("interview_veteran"),
            QStringLiteral("Interview Veteran"), QStringLiteral("Досвідчений кандидат"),
            QStringLiteral("Complete 5 technical interviews."),
            QStringLiteral("Пройти 5 технічних співбесід."),
            QStringLiteral("trophy"),
            5
        },
        {
            QStringLiteral("high_scorer"),
            QStringLiteral("High Achiever"), QStringLiteral("Високий результат"),
            QStringLiteral("Score 85% or higher on an interview."),
            QStringLiteral("Отримати 85% або вище на співбесіді."),
            QStringLiteral("shield-check"),
            85
        },
        {
            QStringLiteral("track_challenger"),
            QStringLiteral("Multi-Track Challenger"), QStringLiteral("Універсальний боєць"),
            QStringLiteral("Complete interviews in 2 different tracks."),
            QStringLiteral("Пройти співбесіди щонайменше у 2 різних напрямах."),
            QStringLiteral("briefcase"),
            2
        }
    };
    return defs;
}

int AchievementService::computeMetricForRule(const QString& id) const {
    if (!m_store) {
        return 0;
    }

    if (id == QStringLiteral("explorer")) {
        return static_cast<int>(m_store->visitedTabs().size());
    }
    if (id == QStringLiteral("first_card") || id == QStringLiteral("ten_cards")) {
        return m_store->reviewedCardsCount();
    }
    if (id == QStringLiteral("deck_master")) {
        return static_cast<int>(m_store->knownCardIds().size());
    }
    if (id == QStringLiteral("polymath")) {
        if (!m_trainingService) {
            return 0;
        }
        const QSet<QString>& known = m_store->knownCardIds();
        QSet<QString> dirs;
        for (const auto& card : m_trainingService->allCards()) {
            if (known.contains(card.id)) {
                dirs.insert(card.direction);
            }
        }
        return static_cast<int>(dirs.size());
    }
    if (id == QStringLiteral("prep_analyzer")) {
        return m_store->preparationAnalyzedCount();
    }
    if (id == QStringLiteral("plan_builder")) {
        return static_cast<int>(m_store->studyPlanItems().size());
    }
    if (id == QStringLiteral("plan_finisher")) {
        int done = 0;
        for (const auto& item : m_store->studyPlanItems()) {
            if (item.completed) {
                done++;
            }
        }
        return done;
    }
    if (id == QStringLiteral("daily_habit")) {
        return static_cast<int>(m_store->dailyState().historyDates.size());
    }
    if (id == QStringLiteral("streak_3")) {
        const auto& daily = m_store->dailyState();
        return std::max(daily.streakCount, daily.bestStreak);
    }
    if (id == QStringLiteral("first_interview") || id == QStringLiteral("interview_veteran")) {
        return m_store->completedInterviewsCount();
    }
    if (id == QStringLiteral("high_scorer")) {
        return m_store->bestInterviewScore();
    }
    if (id == QStringLiteral("track_challenger")) {
        return static_cast<int>(m_store->completedInterviewDirections().size());
    }
    return 0;
}

void AchievementService::evaluateAll() {
    if (!m_store) {
        return;
    }

    const QString todayIso = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
    for (const auto& def : catalog()) {
        if (m_store->isAchievementUnlocked(def.id)) {
            continue;
        }
        const int metric = computeMetricForRule(def.id);
        if (metric >= def.targetCount) {
            m_store->markAchievementUnlocked(def.id, todayIso);
            emit achievementUnlocked(
                def.id,
                def.titleEn,
                def.titleUk,
                def.descriptionEn,
                def.descriptionUk
            );
        }
    }
}

void AchievementService::recordEvent(const QString& eventName, const QVariantMap& payload) {
    if (!m_store) {
        return;
    }

    if (eventName == QStringLiteral("tab_visited")) {
        const QString tabKey = payload.value(QStringLiteral("tab")).toString().trimmed();
        m_store->markTabVisited(tabKey);
    } else if (eventName == QStringLiteral("flashcard_reviewed")) {
        const int delta = std::max(1, payload.value(QStringLiteral("count"), 1).toInt());
        m_store->incrementReviewedCardsCount(delta);
    } else if (eventName == QStringLiteral("preparation_analyzed")) {
        m_store->incrementPreparationAnalyzedCount();
    } else if (eventName == QStringLiteral("interview_completed")) {
        const QString direction = payload.value(QStringLiteral("direction")).toString();
        const int score = payload.value(QStringLiteral("score"), -1).toInt();
        m_store->recordCompletedInterview(direction, score);
    }

    evaluateAll();
    emit achievementsChanged();
}

QVector<AchievementService::AchievementEntry> AchievementService::entries() const {
    QVector<AchievementEntry> out;
    const auto& defs = catalog();
    out.reserve(defs.size());

    for (const auto& def : defs) {
        AchievementEntry entry;
        entry.def = def;
        entry.unlocked = m_store && m_store->isAchievementUnlocked(def.id);
        entry.unlockedDate = m_store ? m_store->achievementUnlockedDate(def.id) : QString();
        entry.currentCount = entry.unlocked
                                 ? def.targetCount
                                 : std::min(computeMetricForRule(def.id), def.targetCount);
        out.append(std::move(entry));
    }
    return out;
}

int AchievementService::unlockedCount() const {
    if (!m_store) {
        return 0;
    }
    int count = 0;
    for (const auto& def : catalog()) {
        if (m_store->isAchievementUnlocked(def.id)) {
            count++;
        }
    }
    return count;
}

int AchievementService::totalCount() const {
    return static_cast<int>(catalog().size());
}

} // namespace devdialogue::services
