#include "viewmodels/TrainingViewModel.hpp"

#include <QDateTime>
#include <QPointer>
#include <QUuid>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <random>

#include "network/NetworkEndpoints.hpp"
#include "utils/ExportHelper.hpp"
#include "viewmodels/ViewModelSupport.hpp"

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
    if (lvl == QLatin1String("junior")) return QStringLiteral("Junior");
    if (lvl == QLatin1String("middle")) return QStringLiteral("Middle");
    if (lvl == QLatin1String("senior")) return QStringLiteral("Senior");
    return QStringLiteral("Junior");
}

QString jsonStr(const nlohmann::json& obj, const char* key, const QString& fallback = QString()) {
    if (!obj.is_object() || !obj.contains(key) || !obj[key].is_string()) {
        return fallback;
    }
    return QString::fromStdString(obj[key].get<std::string>()).trimmed();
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
            m_selectedFolderIds.clear();
            rebuildVault();
            updateDeckStats();
        });
        connect(m_store.get(), &services::LocalStore::storeChanged, this, [this]() {
            rebuildVault();
            updateDeckStats();
            if (m_sessionActive) {
                emit sessionChanged();
            }
        });
    }
    rebuildTopics();
    rebuildVault();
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
    rebuildVault();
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

void TrainingViewModel::setQuestionKind(const QString& kind) {
    const QString normalized = kind.trimmed().toLower();
    const QString next = normalized.isEmpty() ? QStringLiteral("any") : normalized;
    if (m_questionKind == next) {
        return;
    }
    m_questionKind = next;
    emit filterChanged();
    updateDeckStats();
}

void TrainingViewModel::setSessionLimit(int limit) {
    const int clamped = limit < 0 ? 0 : limit;
    if (m_sessionLimit == clamped) {
        return;
    }
    m_sessionLimit = clamped;
    emit filterChanged();
    emit deckStatsChanged();
}

void TrainingViewModel::setFolderFilterMode(const QString& mode) {
    const QString norm = mode.trimmed().toLower();
    const QString next = (norm == QLatin1String("only") || norm == QLatin1String("except"))
                             ? norm
                             : QStringLiteral("all");
    if (m_folderFilterMode == next) {
        return;
    }
    m_folderFilterMode = next;
    emit filterChanged();
    updateDeckStats();
}

void TrainingViewModel::toggleSelectedFolder(const QString& folderId) {
    if (folderId.isEmpty()) return;
    if (m_selectedFolderIds.contains(folderId)) {
        m_selectedFolderIds.removeAll(folderId);
    } else {
        m_selectedFolderIds.append(folderId);
    }
    emit filterChanged();
    updateDeckStats();
}

int TrainingViewModel::sessionPlannedCount() const {
    if (m_sessionLimit <= 0) {
        return m_deckTotalCount;
    }
    return std::min(m_deckTotalCount, m_sessionLimit);
}

QVector<models::FlashcardItem> TrainingViewModel::combinedAllCards() const {
    QVector<models::FlashcardItem> all;
    if (m_trainingService) {
        all = m_trainingService->allCards();
    }
    if (m_store) {
        const auto& custom = m_store->customCards();
        for (const auto& c : custom) {
            all.prepend(c);
        }
    }
    return all;
}

QVector<models::FlashcardItem> TrainingViewModel::matchingCardsForFilters() const {
    const QVector<models::FlashcardItem> all = combinedAllCards();
    QVector<models::FlashcardItem> filtered;

    const QString dirNorm = m_direction.trimmed().toLower();
    const QString topicNorm = m_topicId.trimmed().toLower();
    const QString lvlNorm = m_level.trimmed().toLower();
    const QString kindNorm = m_questionKind.trimmed().toLower();

    for (const auto& card : all) {
        if (!dirNorm.isEmpty() && dirNorm != QLatin1String("all") && card.direction != dirNorm) {
            continue;
        }
        if (!topicNorm.isEmpty() && card.topicId != topicNorm) {
            continue;
        }
        if (!lvlNorm.isEmpty() && lvlNorm != QLatin1String("all") && card.level != lvlNorm) {
            continue;
        }
        if (kindNorm == QLatin1String("classic") && card.kind == QLatin1String("cases")) {
            continue;
        }
        if (m_store && !m_selectedFolderIds.isEmpty()) {
            const QStringList cardFolders = m_store->foldersForCard(card.id);
            bool inAny = false;
            for (const QString& fid : m_selectedFolderIds) {
                if (cardFolders.contains(fid)) {
                    inAny = true;
                    break;
                }
            }
            if (m_folderFilterMode == QLatin1String("only") && !inAny) {
                continue;
            }
            if (m_folderFilterMode == QLatin1String("except") && inAny) {
                continue;
            }
        }
        filtered.append(card);
    }
    return filtered;
}

QVector<models::FlashcardItem> TrainingViewModel::rawCardsForBox(const QString& boxId) const {
    const QVector<models::FlashcardItem> all = combinedAllCards();
    QVector<models::FlashcardItem> out;
    const QSet<QString> knownSet = m_store ? m_store->knownCardIds() : QSet<QString>{};
    const QSet<QString> reviewSet = m_store ? m_store->reviewCardIds() : QSet<QString>{};

    for (const auto& card : all) {
        if (boxId == QLatin1String("sys-all")) {
            out.append(card);
        } else if (boxId == QLatin1String("sys-known")) {
            if (knownSet.contains(card.id)) out.append(card);
        } else if (boxId == QLatin1String("sys-review")) {
            if (reviewSet.contains(card.id)) out.append(card);
        } else if (boxId == QLatin1String("sys-unseen")) {
            if (!knownSet.contains(card.id) && !reviewSet.contains(card.id)) out.append(card);
        } else if (boxId == QLatin1String("sys-ai")) {
            if (card.isCustom) out.append(card);
        } else if (boxId.startsWith(QLatin1String("stack:"))) {
            const QString dir = boxId.mid(6);
            if (card.direction == dir) out.append(card);
        } else if (m_store) {
            if (m_store->foldersForCard(card.id).contains(boxId)) out.append(card);
        }
    }
    return out;
}

QVariantMap TrainingViewModel::cardToVariant(const models::FlashcardItem& card) const {
    const bool uk = isUk();
    const bool known = m_store && m_store->knownCardIds().contains(card.id);
    const bool review = m_store && m_store->reviewCardIds().contains(card.id);
    const QString status = known ? QStringLiteral("known")
                                 : (review ? QStringLiteral("review") : QStringLiteral("unseen"));

    QString caseQ = uk ? (!card.caseQuestionUk.isEmpty() ? card.caseQuestionUk : card.caseQuestionEn)
                       : (!card.caseQuestionEn.isEmpty() ? card.caseQuestionEn : card.caseQuestionUk);
    if (caseQ.isEmpty() && m_store) {
        caseQ = m_store->cachedCaseQuestion(card.id, uk);
    }

    const QString baseQ = uk ? (!card.questionUk.isEmpty() ? card.questionUk : card.questionEn)
                             : (!card.questionEn.isEmpty() ? card.questionEn : card.questionUk);
    const bool showCase = (m_questionKind == QLatin1String("cases") || m_questionKind == QLatin1String("transform"))
                          && !caseQ.isEmpty();

    QVariantMap m;
    m[QStringLiteral("id")] = card.id;
    m[QStringLiteral("direction")] = card.direction;
    m[QStringLiteral("directionTitle")] = directionLabel(card.direction, uk);
    m[QStringLiteral("topicId")] = card.topicId;
    m[QStringLiteral("topicTitle")] = uk ? card.topicTitleUk : card.topicTitleEn;
    m[QStringLiteral("level")] = card.level;
    m[QStringLiteral("levelLabel")] = levelLabel(card.level);
    m[QStringLiteral("question")] = showCase ? caseQ : baseQ;
    m[QStringLiteral("baseQuestion")] = baseQ;
    m[QStringLiteral("caseQuestion")] = caseQ;
    m[QStringLiteral("showingCase")] = showCase;
    m[QStringLiteral("answer")] = uk ? (!card.answerUk.isEmpty() ? card.answerUk : card.answerEn)
                                     : (!card.answerEn.isEmpty() ? card.answerEn : card.answerUk);
    m[QStringLiteral("resourceTitle")] = uk ? card.resourceTitleUk : card.resourceTitleEn;
    m[QStringLiteral("resourceUrl")] = card.resourceUrl;
    m[QStringLiteral("kind")] = card.kind;
    m[QStringLiteral("isCustom")] = card.isCustom;
    m[QStringLiteral("isKnown")] = known;
    m[QStringLiteral("status")] = status;
    m[QStringLiteral("folders")] = m_store ? m_store->foldersForCard(card.id) : QStringList{};
    m[QStringLiteral("note")] = m_store ? m_store->note(QStringLiteral("question:") + card.id).text : QString();
    return m;
}

void TrainingViewModel::rebuildTopics() {
    QVariantList list;
    const bool uk = isUk();
    QVariantMap allOpt;
    allOpt[QStringLiteral("value")] = QString();
    allOpt[QStringLiteral("label")] = uk ? QStringLiteral("Усі теми напряму") : QStringLiteral("All topics in track");
    list.append(allOpt);

    if (m_trainingService && m_direction != QLatin1String("all")) {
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

void TrainingViewModel::rebuildVault() {
    const bool uk = isUk();
    const QVector<models::FlashcardItem> all = combinedAllCards();
    const QSet<QString> knownSet = m_store ? m_store->knownCardIds() : QSet<QString>{};
    const QSet<QString> reviewSet = m_store ? m_store->reviewCardIds() : QSet<QString>{};

    int total = static_cast<int>(all.size());
    int custom = 0;
    int known = 0;
    int review = 0;
    int unseen = 0;

    for (const auto& card : all) {
        if (card.isCustom) ++custom;
        if (knownSet.contains(card.id)) ++known;
        else if (reviewSet.contains(card.id)) ++review;
        else ++unseen;
    }

    m_totalBankCount = total;
    m_customBankCount = custom;
    m_knownBankCount = known;
    m_reviewBankCount = review;
    m_unseenBankCount = unseen;

    m_systemBoxes = {
        QVariantMap{
            {QStringLiteral("id"), QStringLiteral("sys-all")},
            {QStringLiteral("name"), uk ? QStringLiteral("Усі картки") : QStringLiteral("All cards")},
            {QStringLiteral("color"), QStringLiteral("#3b82f6")},
            {QStringLiteral("count"), total},
            {QStringLiteral("description"), uk ? QStringLiteral("Повний банк карток включно зі створеними ШІ.")
                                               : QStringLiteral("Complete card bank including AI-generated cards.")},
            {QStringLiteral("isSystem"), true}
        },
        QVariantMap{
            {QStringLiteral("id"), QStringLiteral("sys-known")},
            {QStringLiteral("name"), uk ? QStringLiteral("Вивчені") : QStringLiteral("Known")},
            {QStringLiteral("color"), QStringLiteral("#10b981")},
            {QStringLiteral("count"), known},
            {QStringLiteral("description"), uk ? QStringLiteral("Усі картки, які ви вже впевнено знаєте та вирішили.")
                                               : QStringLiteral("Cards you have already mastered.")},
            {QStringLiteral("isSystem"), true}
        },
        QVariantMap{
            {QStringLiteral("id"), QStringLiteral("sys-review")},
            {QStringLiteral("name"), uk ? QStringLiteral("Не знаю") : QStringLiteral("Needs review")},
            {QStringLiteral("color"), QStringLiteral("#ef4444")},
            {QStringLiteral("count"), review},
            {QStringLiteral("description"), uk ? QStringLiteral("Складні картки, які варто повторити ще раз.")
                                               : QStringLiteral("Difficult cards queued for review.")},
            {QStringLiteral("isSystem"), true}
        },
        QVariantMap{
            {QStringLiteral("id"), QStringLiteral("sys-unseen")},
            {QStringLiteral("name"), uk ? QStringLiteral("Нові") : QStringLiteral("Unseen")},
            {QStringLiteral("color"), QStringLiteral("#3b82f6")},
            {QStringLiteral("count"), unseen},
            {QStringLiteral("description"), uk ? QStringLiteral("Картки, які ще жодного разу не зустрічалися.")
                                               : QStringLiteral("Cards you have not seen yet.")},
            {QStringLiteral("isSystem"), true}
        },
        QVariantMap{
            {QStringLiteral("id"), QStringLiteral("sys-ai")},
            {QStringLiteral("name"), uk ? QStringLiteral("Створені ШІ") : QStringLiteral("AI-created")},
            {QStringLiteral("color"), QStringLiteral("#3b82f6")},
            {QStringLiteral("count"), custom},
            {QStringLiteral("description"), uk ? QStringLiteral("Ваші власні картки, збережені у профілі назавжди.")
                                               : QStringLiteral("Your custom cards persisted across updates.")},
            {QStringLiteral("isSystem"), true}
        }
    };

    m_stackBoxes.clear();
    const QList<QPair<QString, QString>> stacks = {
        {QStringLiteral("frontend"), QStringLiteral("Frontend")},
        {QStringLiteral("backend"), QStringLiteral("Backend")},
        {QStringLiteral("devops"), QStringLiteral("DevOps")},
        {QStringLiteral("qa"), QStringLiteral("QA")},
        {QStringLiteral("pm"), QStringLiteral("PM")}
    };
    for (const auto& pair : stacks) {
        int c = 0;
        for (const auto& card : all) {
            if (card.direction == pair.first) ++c;
        }
        m_stackBoxes.append(QVariantMap{
            {QStringLiteral("id"), QStringLiteral("stack:") + pair.first},
            {QStringLiteral("name"), pair.second},
            {QStringLiteral("color"), QStringLiteral("#3b82f6")},
            {QStringLiteral("count"), c},
            {QStringLiteral("description"), uk ? QStringLiteral("Усі картки напряму %1.").arg(pair.second)
                                               : QStringLiteral("All %1 track cards.").arg(pair.second)},
            {QStringLiteral("isSystem"), true}
        });
    }

    QVariantList folderList;
    if (m_store) {
        for (const auto& f : m_store->customFolders()) {
            int cnt = 0;
            for (const auto& card : all) {
                if (m_store->foldersForCard(card.id).contains(f.id)) {
                    ++cnt;
                }
            }
            folderList.append(QVariantMap{
                {QStringLiteral("id"), f.id},
                {QStringLiteral("name"), f.name},
                {QStringLiteral("color"), f.color.isEmpty() ? QStringLiteral("#06b6d4") : f.color},
                {QStringLiteral("count"), cnt},
                {QStringLiteral("description"), !f.description.isEmpty()
                                                   ? f.description
                                                   : (uk ? QStringLiteral("Власна папка з відібраними картками.")
                                                         : QStringLiteral("Custom folder with selected flashcards."))},
                {QStringLiteral("isSystem"), false}
            });
        }
    }
    m_customFolders = folderList;
    emit vaultChanged();
}

void TrainingViewModel::updateDeckStats() {
    if (!m_trainingService) {
        m_deckTotalCount = 0;
        m_deckKnownCount = 0;
        emit deckStatsChanged();
        return;
    }

    const QVector<models::FlashcardItem> matching = matchingCardsForFilters();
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
    QVector<models::FlashcardItem> cards = matchingCardsForFilters();
    if (cards.isEmpty()) {
        return;
    }
    const quint32 seed = static_cast<quint32>(
        (QDateTime::currentMSecsSinceEpoch() & 0xffffffffu) ^ (++m_sessionSeedCounter * 2654435761u)
    );
    std::mt19937 rng(seed);
    std::shuffle(cards.begin(), cards.end(), rng);
    if (m_sessionLimit > 0 && cards.size() > m_sessionLimit) {
        cards.resize(m_sessionLimit);
    }
    startWithCards(std::move(cards));
}

void TrainingViewModel::startSessionForBox(const QString& boxId) {
    QVector<models::FlashcardItem> cards = rawCardsForBox(boxId);
    if (cards.isEmpty()) return;
    startWithCards(std::move(cards));
}

void TrainingViewModel::startSessionForFolder(const QString& folderId) {
    startSessionForBox(folderId);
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
    m_isTransformingCase = false;
    emit sessionChanged();
    maybeTransformCurrentCardToCase();
}

void TrainingViewModel::maybeTransformCurrentCardToCase() {
    if (!m_sessionActive || m_sessionCompleted || m_currentIndex < 0 || m_currentIndex >= m_sessionCards.size()) {
        return;
    }
    if (m_questionKind != QLatin1String("transform") && m_questionKind != QLatin1String("cases")) {
        return;
    }
    const auto& card = m_sessionCards.at(m_currentIndex);
    const bool uk = isUk();
    const QString existing = uk ? (!card.caseQuestionUk.isEmpty() ? card.caseQuestionUk : card.caseQuestionEn)
                                : (!card.caseQuestionEn.isEmpty() ? card.caseQuestionEn : card.caseQuestionUk);
    if (!existing.isEmpty() || (m_store && !m_store->cachedCaseQuestion(card.id, uk).isEmpty())) {
        return;
    }
    if (!m_apiClient || !m_apiClient->isOnline()) {
        return;
    }

    const uint64_t reqId = ++m_caseRequestId;
    m_isTransformingCase = true;
    emit sessionChanged();

    QPointer<TrainingViewModel> self(this);
    const QString cardId = card.id;
    const QString baseQ = uk ? card.questionUk : card.questionEn;
    const QString baseA = uk ? card.answerUk : card.answerEn;
    nlohmann::json body = {
        {"question", baseQ.toStdString()},
        {"answer", baseA.toStdString()},
        {"direction", card.direction.toStdString()},
        {"level", card.level.toStdString()},
        {"language", uk ? "uk" : "en"}
    };
    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::TrainingCaseFromQuestion,
        body,
        [self, reqId, cardId, uk](const std::variant<nlohmann::json, models::ApiError>& res) {
            if (!self || self->m_caseRequestId != reqId) return;
            self->m_isTransformingCase = false;
            if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                const QString caseQ = jsonStr(*json, "caseQuestion");
                if (!caseQ.isEmpty() && self->m_store) {
                    self->m_store->updateCardCaseQuestion(cardId, uk ? caseQ : QString(), uk ? QString() : caseQ);
                }
            }
            self->emit sessionChanged();
        });
}

void TrainingViewModel::revealAnswer() {
    if (!m_sessionActive || m_sessionCompleted || m_answerRevealed) {
        return;
    }
    m_answerRevealed = true;
    emit sessionChanged();
}

void TrainingViewModel::toggleFlip() {
    if (!m_sessionActive || m_sessionCompleted) {
        return;
    }
    m_answerRevealed = !m_answerRevealed;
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
    rebuildVault();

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
    m_isTransformingCase = false;
    emit sessionChanged();
    maybeTransformCurrentCardToCase();
}

void TrainingViewModel::previousCard() {
    if (!canGoBack()) {
        return;
    }
    m_currentIndex -= 1;
    m_answerRevealed = false;
    m_isTransformingCase = false;
    emit sessionChanged();
    maybeTransformCurrentCardToCase();
}

void TrainingViewModel::exitSession() {
    if (!m_sessionActive) {
        return;
    }
    m_sessionActive = false;
    m_sessionCompleted = false;
    m_answerRevealed = false;
    m_isTransformingCase = false;
    m_currentIndex = 0;
    m_sessionCards.clear();
    m_sessionDecisions.clear();
    emit sessionChanged();
}

void TrainingViewModel::resetKnownForCurrentDeck() {
    if (!m_store || !m_trainingService) {
        return;
    }
    QSet<QString> ids;
    for (const auto& card : matchingCardsForFilters()) {
        ids.insert(card.id);
    }
    m_store->resetKnownCards(ids);
    updateDeckStats();
    rebuildVault();
    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("known_cards_changed"));
    }
}

QVariantList TrainingViewModel::cardsForBox(const QString& boxId) const {
    const QVector<models::FlashcardItem> list = rawCardsForBox(boxId);
    QVariantList out;
    out.reserve(list.size());
    for (const auto& card : list) {
        out.append(cardToVariant(card));
    }
    return out;
}

bool TrainingViewModel::createFolder(const QString& name, const QString& color, const QString& description) {
    if (!m_store) return false;
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) return false;
    models::CustomFlashcardFolder f;
    f.id = QStringLiteral("folder-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
    f.name = cleanName;
    f.color = color.trimmed().isEmpty() ? QStringLiteral("#06b6d4") : color.trimmed();
    f.description = description.trimmed();
    f.createdAtIso = QString::fromStdString(support::nowIso());
    m_store->upsertCustomFolder(f);
    rebuildVault();
    return true;
}

void TrainingViewModel::deleteFolder(const QString& folderId) {
    if (!m_store || folderId.isEmpty()) return;
    m_selectedFolderIds.removeAll(folderId);
    m_store->removeCustomFolder(folderId);
    emit filterChanged();
    rebuildVault();
    updateDeckStats();
}

void TrainingViewModel::toggleCardInFolder(const QString& cardId, const QString& folderId) {
    if (!m_store || cardId.isEmpty() || folderId.isEmpty()) return;
    const bool currentlyIn = m_store->foldersForCard(cardId).contains(folderId);
    m_store->setCardInFolder(cardId, folderId, !currentlyIn);
    rebuildVault();
    updateDeckStats();
    if (m_sessionActive) {
        emit sessionChanged();
    }
}

void TrainingViewModel::setCardStatusDirect(const QString& cardId, const QString& status) {
    if (!m_store || cardId.isEmpty()) return;
    if (status == QLatin1String("known")) {
        m_store->setCardKnown(cardId, true);
    } else if (status == QLatin1String("review")) {
        m_store->setCardKnown(cardId, false);
    } else {
        m_store->resetKnownCards({cardId});
    }
    rebuildVault();
    updateDeckStats();
}

void TrainingViewModel::deleteCustomCard(const QString& cardId) {
    if (!m_store || cardId.isEmpty()) return;
    m_store->removeCustomCard(cardId);
    rebuildVault();
    updateDeckStats();
}

void TrainingViewModel::saveCardNote(const QString& cardId, const QString& text) {
    if (!m_store || cardId.isEmpty()) return;
    m_store->setNote(QStringLiteral("question:") + cardId, text.trimmed(), QString::fromStdString(support::nowIso()));
    rebuildVault();
}

QVariantList TrainingViewModel::allCatalogCards(
    const QString& directionFilter,
    const QString& levelFilter,
    const QString& statusFilter,
    const QString& searchText) const {
    const QVector<models::FlashcardItem> all = combinedAllCards();
    const QString dirF = directionFilter.trimmed().toLower();
    const QString lvlF = levelFilter.trimmed().toLower();
    const QString stF = statusFilter.trimmed().toLower();
    const QString query = searchText.trimmed().toLower();

    QVariantList out;
    for (const auto& card : all) {
        if (!dirF.isEmpty() && dirF != QLatin1String("all") && card.direction != dirF) continue;
        if (!lvlF.isEmpty() && lvlF != QLatin1String("all") && card.level != lvlF) continue;
        const QVariantMap vm = cardToVariant(card);
        if (!stF.isEmpty() && stF != QLatin1String("all") && vm.value(QStringLiteral("status")).toString() != stF) continue;
        if (!query.isEmpty()) {
            const QString hay = (vm.value(QStringLiteral("question")).toString() + QLatin1Char(' ')
                                 + vm.value(QStringLiteral("answer")).toString() + QLatin1Char(' ')
                                 + vm.value(QStringLiteral("topicTitle")).toString()).toLower();
            if (!hay.contains(query)) continue;
        }
        out.append(vm);
    }
    return out;
}

QString TrainingViewModel::exportCardPng(const QString& cardId) const {
    for (const auto& card : combinedAllCards()) {
        if (card.id != cardId) continue;
        const QVariantMap vm = cardToVariant(card);
        const QString status = vm.value(QStringLiteral("status")).toString();
        const QString accent = status == QLatin1String("known")
            ? QStringLiteral("#10b981")
            : (status == QLatin1String("review") ? QStringLiteral("#ef4444") : QStringLiteral("#3b82f6"));
        const QString meta = vm.value(QStringLiteral("directionTitle")).toString()
            + QStringLiteral(" / ") + vm.value(QStringLiteral("levelLabel")).toString();
        return utils::exportCardPng(
            vm.value(QStringLiteral("directionTitle")).toString(),
            meta,
            vm.value(QStringLiteral("question")).toString(),
            vm.value(QStringLiteral("answer")).toString(),
            accent,
            QStringLiteral("Dev Dialogue · ") + (isUk() ? QStringLiteral("Тренування") : QStringLiteral("Training")));
    }
    return QString();
}

QString TrainingViewModel::exportCardPdf(const QString& cardId) const {
    for (const auto& card : combinedAllCards()) {
        if (card.id != cardId) continue;
        const QVariantMap vm = cardToVariant(card);
        const QString status = vm.value(QStringLiteral("status")).toString();
        const QString accent = status == QLatin1String("known")
            ? QStringLiteral("#10b981")
            : (status == QLatin1String("review") ? QStringLiteral("#ef4444") : QStringLiteral("#3b82f6"));
        const QString meta = vm.value(QStringLiteral("directionTitle")).toString()
            + QStringLiteral(" / ") + vm.value(QStringLiteral("levelLabel")).toString();
        return utils::exportCardPdf(
            vm.value(QStringLiteral("directionTitle")).toString(),
            meta,
            vm.value(QStringLiteral("question")).toString(),
            vm.value(QStringLiteral("answer")).toString(),
            accent,
            QStringLiteral("Dev Dialogue · ") + (isUk() ? QStringLiteral("Тренування") : QStringLiteral("Training")));
    }
    return QString();
}

void TrainingViewModel::generateAiCards(
    const QString& direction,
    const QString& level,
    const QString& topic,
    const QString& kind,
    int count) {
    if (m_isGeneratingCards) return;

    const bool uk = isUk();
    if (!m_apiClient || !m_apiClient->isOnline()) {
        m_generationError = uk
            ? QStringLiteral("Локальна AI-модель зараз недоступна. Перевірте статус моделі у «Профіль → Модель».")
            : QStringLiteral("Local AI model is unavailable. Check model status in Profile → Model.");
        emit generationChanged();
        return;
    }

    const int clampedCount = std::clamp(count, 1, 20);
    const QString cleanDir = direction.trimmed().toLower().isEmpty() || direction == QLatin1String("all")
                                 ? QStringLiteral("backend")
                                 : direction.trimmed().toLower();
    const QString cleanLvl = level.trimmed().toLower().isEmpty() ? QStringLiteral("middle") : level.trimmed().toLower();
    const QString cleanKind = kind.trimmed().toLower().isEmpty() ? QStringLiteral("any") : kind.trimmed().toLower();

    nlohmann::json sampleQs = nlohmann::json::array();
    if (cleanKind == QLatin1String("transform") && m_trainingService) {
        auto pool = m_trainingService->cardsFor(cleanDir, QString(), cleanLvl);
        if (pool.isEmpty()) pool = m_trainingService->allCards();
        for (int i = 0; i < std::min<int>(clampedCount, static_cast<int>(pool.size())); ++i) {
            sampleQs.push_back((uk ? pool.at(i).questionUk : pool.at(i).questionEn).toStdString());
        }
    }

    m_isGeneratingCards = true;
    m_generationError.clear();
    m_draftItems.clear();
    m_generatedDraftCards.clear();
    emit generationChanged();

    nlohmann::json body = {
        {"direction", cleanDir.toStdString()},
        {"level", cleanLvl.toStdString()},
        {"topic", topic.trimmed().toStdString()},
        {"kind", cleanKind.toStdString()},
        {"count", clampedCount},
        {"language", uk ? "uk" : "en"},
        {"sampleQuestions", sampleQs}
    };

    QPointer<TrainingViewModel> self(this);
    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::TrainingGenerate,
        body,
        [self, cleanDir, cleanLvl, topic, uk](const std::variant<nlohmann::json, models::ApiError>& res) {
            if (!self) return;
            self->m_isGeneratingCards = false;
            if (const auto* err = std::get_if<models::ApiError>(&res)) {
                self->m_generationError = QString::fromStdString(err->message);
                self->emit generationChanged();
                return;
            }
            const auto& json = std::get<nlohmann::json>(res);
            if (!json.contains("cards") || !json["cards"].is_array() || json["cards"].empty()) {
                self->m_generationError = uk
                    ? QStringLiteral("Модель не повернула жодної картки. Спробуйте ще раз.")
                    : QStringLiteral("Model did not return any cards. Please try again.");
                self->emit generationChanged();
                return;
            }

            QVector<models::FlashcardItem> parsed;
            QVariantList preview;
            for (const auto& entry : json["cards"]) {
                const QString q = jsonStr(entry, "question");
                const QString a = jsonStr(entry, "answer");
                if (q.isEmpty() || a.isEmpty()) continue;
                models::FlashcardItem item;
                item.id = QStringLiteral("ai-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
                item.direction = jsonStr(entry, "direction", cleanDir);
                item.topicTitleUk = topic.trimmed().isEmpty() ? directionLabel(item.direction, true) : topic.trimmed();
                item.topicTitleEn = topic.trimmed().isEmpty() ? directionLabel(item.direction, false) : topic.trimmed();
                item.level = jsonStr(entry, "level", cleanLvl == QLatin1String("all") ? QStringLiteral("middle") : cleanLvl);
                item.questionUk = q;
                item.questionEn = q;
                item.answerUk = a;
                item.answerEn = a;
                const QString caseQ = jsonStr(entry, "caseQuestion");
                item.caseQuestionUk = caseQ;
                item.caseQuestionEn = caseQ;
                item.kind = jsonStr(entry, "kind", QStringLiteral("classic"));
                item.isCustom = true;
                parsed.append(item);
                preview.append(QVariantMap{
                    {QStringLiteral("id"), item.id},
                    {QStringLiteral("question"), q},
                    {QStringLiteral("answer"), a},
                    {QStringLiteral("level"), levelLabel(item.level)},
                    {QStringLiteral("kind"), item.kind}
                });
            }
            self->m_draftItems = parsed;
            self->m_generatedDraftCards = preview;
            self->emit generationChanged();
        });
}

int TrainingViewModel::saveGeneratedDraftCards(const QVariantList& selectedIndexes, const QString& folderId) {
    if (!m_store || m_draftItems.isEmpty()) return 0;

    QVector<models::FlashcardItem> toSave;
    if (selectedIndexes.isEmpty()) {
        toSave = m_draftItems;
    } else {
        for (const QVariant& v : selectedIndexes) {
            const int idx = v.toInt();
            if (idx >= 0 && idx < m_draftItems.size()) {
                toSave.append(m_draftItems.at(idx));
            }
        }
    }

    if (toSave.isEmpty()) return 0;
    m_store->addCustomCards(toSave);
    if (!folderId.trimmed().isEmpty()) {
        for (const auto& c : toSave) {
            m_store->setCardInFolder(c.id, folderId.trimmed(), true);
        }
    }
    const int savedCount = static_cast<int>(toSave.size());
    clearGeneratedDraft();
    rebuildVault();
    updateDeckStats();
    return savedCount;
}

void TrainingViewModel::clearGeneratedDraft() {
    m_draftItems.clear();
    m_generatedDraftCards.clear();
    m_generationError.clear();
    emit generationChanged();
}

int TrainingViewModel::knownInSessionCount() const {
    int count = 0;
    for (auto it = m_sessionDecisions.cbegin(); it != m_sessionDecisions.cend(); ++it) {
        if (it.value()) count++;
    }
    return count;
}

int TrainingViewModel::reviewInSessionCount() const {
    int count = 0;
    for (auto it = m_sessionDecisions.cbegin(); it != m_sessionDecisions.cend(); ++it) {
        if (!it.value()) count++;
    }
    return count;
}

QVariantMap TrainingViewModel::currentCard() const {
    if (!m_sessionActive || m_sessionCompleted || m_currentIndex < 0 || m_currentIndex >= m_sessionCards.size()) {
        return {};
    }
    return cardToVariant(m_sessionCards.at(m_currentIndex));
}

QVariantList TrainingViewModel::reviewMaterials() const {
    QVariantList result;
    QSet<QString> seenUrls;
    const bool uk = isUk();

    for (const auto& card : m_sessionCards) {
        if (!m_sessionDecisions.contains(card.id) || m_sessionDecisions.value(card.id)) {
            continue;
        }
        if (card.resourceUrl.isEmpty() || seenUrls.contains(card.resourceUrl)) {
            continue;
        }
        seenUrls.insert(card.resourceUrl);

        QVariantMap map;
        map[QStringLiteral("title")] = uk ? card.resourceTitleUk : card.resourceTitleEn;
        map[QStringLiteral("url")] = card.resourceUrl;
        map[QStringLiteral("topicTitle")] = uk ? card.topicTitleUk : card.topicTitleEn;
        result.append(map);
    }
    return result;
}

} // namespace devdialogue::viewmodels
