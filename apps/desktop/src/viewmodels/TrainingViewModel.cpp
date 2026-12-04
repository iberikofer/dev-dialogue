#include "viewmodels/TrainingViewModel.hpp"

#include <QDateTime>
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

} // namespace

TrainingViewModel::TrainingViewModel(
    std::shared_ptr<services::IQuestionTrainingService> trainingService,
    std::shared_ptr<services::LocalStore> store,
    std::shared_ptr<services::AchievementService> achievementService,
    QObject* parent
)
    : QObject(parent),
      m_trainingService(std::move(trainingService)),
      m_store(std::move(store)),
      m_achievementService(std::move(achievementService)) {
    const QStringList dirs = directions();
    if (!dirs.isEmpty()) {
        m_direction = dirs.first();
    }
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            exitSession();
            updateDeckStats();
        });
    }
    rebuildTopics();
    updateDeckStats();
}

bool TrainingViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

QStringList TrainingViewModel::directions() const {
    return m_trainingService ? m_trainingService->supportedDirections() : QStringList{};
}

void TrainingViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    rebuildTopics();
    if (m_sessionActive) {
        emit sessionChanged();
    }
}

void TrainingViewModel::setDirection(const QString& direction) {
    const QString normalized = direction.trimmed().toLower();
    if (normalized.isEmpty() || m_direction == normalized) {
        return;
    }
    m_direction = normalized;
    m_topicId.clear();
    emit filterChanged();
    rebuildTopics();
    updateDeckStats();
}

void TrainingViewModel::setTopicId(const QString& topicId) {
    const QString normalized = topicId.trimmed();
    if (m_topicId == normalized) {
        return;
    }
    m_topicId = normalized;
    emit filterChanged();
    updateDeckStats();
}

void TrainingViewModel::setLevel(const QString& level) {
    const QString normalized = level.trimmed().toLower();
    const QString next = normalized.isEmpty() ? QStringLiteral("all") : normalized;
    if (m_level == next) {
        return;
    }
    m_level = next;
    emit filterChanged();
    updateDeckStats();
}

void TrainingViewModel::rebuildTopics() {
    QVariantList list;
    const bool uk = isUk();
    QVariantMap allOpt;
    allOpt[QStringLiteral("value")] = QString();
    allOpt[QStringLiteral("label")] = uk ? QStringLiteral("Усі теми напряму") : QStringLiteral("All topics in track");
    list.append(allOpt);

    if (m_trainingService) {
        for (const auto& topic : m_trainingService->topicsForDirection(m_direction)) {
            QVariantMap opt;
            opt[QStringLiteral("value")] = topic.id;
            opt[QStringLiteral("label")] = uk ? topic.titleUk : topic.titleEn;
            list.append(opt);
        }
    }
    m_availableTopics = list;
    emit topicsChanged();
}

void TrainingViewModel::updateDeckStats() {
    if (!m_trainingService) {
        m_deckTotalCount = 0;
        m_deckKnownCount = 0;
        emit deckStatsChanged();
        return;
    }

    const QVector<models::FlashcardItem> matching = m_trainingService->cardsFor(m_direction, m_topicId, m_level);
    int known = 0;
    if (m_store) {
        const QSet<QString>& knownSet = m_store->knownCardIds();
        for (const auto& card : matching) {
            if (knownSet.contains(card.id)) {
                known++;
            }
        }
    }
    m_deckTotalCount = static_cast<int>(matching.size());
    m_deckKnownCount = known;
    emit deckStatsChanged();
}

void TrainingViewModel::startSession() {
    if (!m_trainingService) {
        return;
    }
    startWithCards(m_trainingService->cardsFor(m_direction, m_topicId, m_level));
}

void TrainingViewModel::retryHardCards() {
    QVector<models::FlashcardItem> hardCards;
    for (const auto& card : m_sessionCards) {
        if (m_sessionDecisions.contains(card.id) && !m_sessionDecisions.value(card.id)) {
            hardCards.append(card);
        }
    }
    if (hardCards.isEmpty()) {
        return;
    }
    startWithCards(std::move(hardCards));
}

void TrainingViewModel::startWithCards(QVector<models::FlashcardItem> cards) {
    if (cards.isEmpty()) {
        return;
    }

    // Deterministic order for the duration of the session so Back restores the exact card.
    const quint32 seed = static_cast<quint32>(
        (QDateTime::currentMSecsSinceEpoch() & 0xffffffffu) ^ (++m_sessionSeedCounter * 2654435761u)
    );
    std::mt19937 rng(seed);
    std::shuffle(cards.begin(), cards.end(), rng);

    m_sessionCards = std::move(cards);
    m_sessionDecisions.clear();
    m_currentIndex = 0;
    m_answerRevealed = false;
    m_sessionCompleted = false;
    m_sessionActive = true;
    emit sessionChanged();
}

void TrainingViewModel::revealAnswer() {
    if (!m_sessionActive || m_sessionCompleted || m_answerRevealed) {
        return;
    }
    m_answerRevealed = true;
    emit sessionChanged();
}

void TrainingViewModel::markKnown() {
    applyDecision(true);
}

void TrainingViewModel::markForReview() {
    applyDecision(false);
}

void TrainingViewModel::applyDecision(bool known) {
    if (!m_sessionActive || m_sessionCompleted || m_currentIndex < 0 || m_currentIndex >= m_sessionCards.size()) {
        return;
    }

    const QString cardId = m_sessionCards.at(m_currentIndex).id;
    const bool wasAlreadyAnsweredInSession = m_sessionDecisions.contains(cardId);
    m_sessionDecisions.insert(cardId, known);

    if (m_store) {
        m_store->setCardKnown(cardId, known);
    }
    updateDeckStats();

    if (m_achievementService) {
        if (!wasAlreadyAnsweredInSession) {
            m_achievementService->recordEvent(QStringLiteral("flashcard_reviewed"), {{QStringLiteral("count"), 1}});
        } else {
            m_achievementService->recordEvent(QStringLiteral("known_cards_changed"));
        }
    }

    if (m_currentIndex + 1 >= m_sessionCards.size()) {
        m_sessionCompleted = true;
        m_answerRevealed = false;
    } else {
        m_currentIndex += 1;
        m_answerRevealed = false;
    }
    emit sessionChanged();
}

void TrainingViewModel::previousCard() {
    if (!canGoBack()) {
        return;
    }
    m_currentIndex -= 1;
    m_answerRevealed = false;
    emit sessionChanged();
}

void TrainingViewModel::exitSession() {
    if (!m_sessionActive) {
        return;
    }
    m_sessionActive = false;
    m_sessionCompleted = false;
    m_answerRevealed = false;
    m_currentIndex = 0;
    m_sessionCards.clear();
    m_sessionDecisions.clear();
    emit sessionChanged();
}

void TrainingViewModel::resetKnownForCurrentDeck() {
    if (!m_trainingService || !m_store) {
        return;
    }
    QSet<QString> ids;
    for (const auto& card : m_trainingService->cardsFor(m_direction, m_topicId, m_level)) {
        ids.insert(card.id);
    }
    m_store->resetKnownCards(ids);
    updateDeckStats();
    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("known_cards_changed"));
    }
    if (m_sessionActive) {
        emit sessionChanged();
    }
}

int TrainingViewModel::knownInSessionCount() const {
    int count = 0;
    for (auto it = m_sessionDecisions.cbegin(); it != m_sessionDecisions.cend(); ++it) {
        if (it.value()) {
            count++;
        }
    }
    return count;
}

int TrainingViewModel::reviewInSessionCount() const {
    int count = 0;
    for (auto it = m_sessionDecisions.cbegin(); it != m_sessionDecisions.cend(); ++it) {
        if (!it.value()) {
            count++;
        }
    }
    return count;
}

QVariantMap TrainingViewModel::currentCard() const {
    QVariantMap map;
    if (!m_sessionActive || m_currentIndex < 0 || m_currentIndex >= m_sessionCards.size()) {
        return map;
    }

    const bool uk = isUk();
    const auto& card = m_sessionCards.at(m_currentIndex);
    map[QStringLiteral("id")] = card.id;
    map[QStringLiteral("direction")] = card.direction;
    map[QStringLiteral("directionTitle")] = directionLabel(card.direction, uk);
    map[QStringLiteral("topicId")] = card.topicId;
    map[QStringLiteral("topicTitle")] = uk ? card.topicTitleUk : card.topicTitleEn;
    map[QStringLiteral("level")] = card.level;
    map[QStringLiteral("levelTitle")] = levelLabel(card.level);
    map[QStringLiteral("question")] = uk ? card.questionUk : card.questionEn;
    map[QStringLiteral("answer")] = uk ? card.answerUk : card.answerEn;
    map[QStringLiteral("resourceTitle")] = uk ? card.resourceTitleUk : card.resourceTitleEn;
    map[QStringLiteral("resourceUrl")] = card.resourceUrl;
    map[QStringLiteral("isKnown")] = m_store ? m_store->knownCardIds().contains(card.id) : false;
    return map;
}

QVariantList TrainingViewModel::reviewMaterials() const {
    struct GroupedMaterial {
        QString title;
        QString url;
        QString topicTitle;
        QStringList questions;
    };

    QVector<GroupedMaterial> grouped;
    QHash<QString, int> urlToIndex;
    const bool uk = isUk();

    for (const auto& card : m_sessionCards) {
        if (!m_sessionDecisions.contains(card.id) || m_sessionDecisions.value(card.id)) {
            continue;
        }
        if (card.resourceUrl.trimmed().isEmpty()) {
            continue;
        }

        const QString questionText = uk ? card.questionUk : card.questionEn;
        auto it = urlToIndex.constFind(card.resourceUrl);
        if (it == urlToIndex.constEnd()) {
            GroupedMaterial entry;
            entry.title = uk ? card.resourceTitleUk : card.resourceTitleEn;
            entry.url = card.resourceUrl;
            entry.topicTitle = uk ? card.topicTitleUk : card.topicTitleEn;
            entry.questions.append(QStringLiteral("• ") + questionText);
            urlToIndex.insert(card.resourceUrl, static_cast<int>(grouped.size()));
            grouped.append(std::move(entry));
        } else {
            grouped[it.value()].questions.append(QStringLiteral("• ") + questionText);
        }
    }

    QVariantList result;
    result.reserve(grouped.size());
    for (const auto& entry : grouped) {
        QVariantMap map;
        map[QStringLiteral("title")] = entry.title.isEmpty() ? entry.url : entry.title;
        map[QStringLiteral("url")] = entry.url;
        map[QStringLiteral("topicTitle")] = entry.topicTitle;
        map[QStringLiteral("questionsSummary")] = entry.questions.join(QStringLiteral("\n"));
        result.append(map);
    }
    return result;
}

} // namespace devdialogue::viewmodels
