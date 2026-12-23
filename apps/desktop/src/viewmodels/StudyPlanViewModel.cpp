#include "viewmodels/StudyPlanViewModel.hpp"

#include <QPointer>
#include <QUrl>
#include <QUuid>
#include <nlohmann/json.hpp>

#include "network/NetworkEndpoints.hpp"
#include "utils/ExportHelper.hpp"
#include "viewmodels/PreparationViewModel.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

namespace {

QString directionLabel(const QString& dir) {
    if (dir == QLatin1String("frontend")) return QStringLiteral("Frontend");
    if (dir == QLatin1String("backend")) return QStringLiteral("Backend");
    if (dir == QLatin1String("devops")) return QStringLiteral("DevOps");
    if (dir == QLatin1String("qa")) return QStringLiteral("QA");
    if (dir == QLatin1String("pm")) return QStringLiteral("PM");
    return dir;
}

QString levelLabel(const QString& lvl) {
    if (lvl == QLatin1String("junior")) return QStringLiteral("Junior");
    if (lvl == QLatin1String("middle")) return QStringLiteral("Middle");
    if (lvl == QLatin1String("senior")) return QStringLiteral("Senior");
    return lvl;
}

QString priorityLabel(const QString& priority, bool uk) {
    if (priority == QLatin1String("high")) {
        return uk ? QStringLiteral("Високий пріоритет") : QStringLiteral("High priority");
    }
    if (priority == QLatin1String("low")) {
        return uk ? QStringLiteral("Базовий пріоритет") : QStringLiteral("Low priority");
    }
    return uk ? QStringLiteral("Середній пріоритет") : QStringLiteral("Medium priority");
}

} // namespace

StudyPlanViewModel::StudyPlanViewModel(
    std::shared_ptr<services::StudyPlanService> studyPlanService,
    std::shared_ptr<services::AchievementService> achievementService,
    QObject* parent
)
    : QObject(parent),
      m_service(std::move(studyPlanService)),
      m_achievementService(std::move(achievementService)) {
    if (m_service) {
        connect(m_service.get(), &services::StudyPlanService::planChanged, this, &StudyPlanViewModel::rebuild);
    }
    rebuild();
}

void StudyPlanViewModel::setLocalStore(std::shared_ptr<services::LocalStore> store) {
    m_store = std::move(store);
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::storeChanged, this, &StudyPlanViewModel::rebuildStudyPlans);
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            m_selectedPlanId.clear();
            m_creatingPlan = false;
            emit creatingPlanChanged();
            rebuildStudyPlans();
        });
    }
    rebuildStudyPlans();
}

bool StudyPlanViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

void StudyPlanViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    rebuild();
    rebuildStudyPlans();
}

void StudyPlanViewModel::setErrorMessage(const QString& message) {
    if (m_errorMessage != message) {
        m_errorMessage = message;
        emit errorMessageChanged();
    }
}

void StudyPlanViewModel::clearError() {
    setErrorMessage(QString());
}

void StudyPlanViewModel::setSelectedPlanId(const QString& planId) {
    if (m_selectedPlanId == planId) {
        return;
    }
    m_selectedPlanId = planId;
    m_selectedPlan.clear();
    for (const QVariant& entry : m_studyPlans) {
        const QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_selectedPlanId) {
            m_selectedPlan = m;
            break;
        }
    }
    emit selectedPlanChanged();
    resetChatForSelectedPlan();
}

void StudyPlanViewModel::setCreatingPlan(bool creating) {
    if (m_creatingPlan != creating) {
        m_creatingPlan = creating;
        emit creatingPlanChanged();
    }
}

void StudyPlanViewModel::openCreatePlan() {
    setCreatingPlan(true);
}

void StudyPlanViewModel::closeCreatePlan() {
    setCreatingPlan(false);
}

void StudyPlanViewModel::selectPlan(const QString& planId) {
    setCreatingPlan(false);
    setSelectedPlanId(planId);
}

void StudyPlanViewModel::rebuildStudyPlans() {
    m_studyPlans.clear();
    if (!m_store) {
        m_selectedPlanId.clear();
        m_selectedPlan.clear();
        emit studyPlansChanged();
        emit selectedPlanChanged();
        return;
    }

    const bool uk = isUk();
    const auto& rawPlans = m_store->studyPlans();
    for (const auto& p : rawPlans) {
        QVariantMap map;
        map[QStringLiteral("id")] = p.id;
        map[QStringLiteral("title")] = p.title;
        map[QStringLiteral("description")] = p.description;
        map[QStringLiteral("direction")] = p.direction;
        map[QStringLiteral("directionTitle")] = directionLabel(p.direction);
        map[QStringLiteral("level")] = p.level;
        map[QStringLiteral("levelTitle")] = levelLabel(p.level);
        map[QStringLiteral("analysisSource")] = p.analysisSource;
        map[QStringLiteral("aiParagraphRaw")] = p.aiParagraphRaw;
        map[QStringLiteral("aiParagraphHtml")] = PreparationViewModel::renderInteractiveParagraphHtml(
            p.aiParagraphRaw, p.gapQuestions, p.knownQuestions);
        map[QStringLiteral("missingFrameworks")] = p.missingFrameworks;
        map[QStringLiteral("folderId")] = p.folderId;
        map[QStringLiteral("flashcardCount")] = static_cast<int>(p.flashcardIds.size());
        map[QStringLiteral("createdDateText")] = support::formatDateTime(p.createdAtIso.toStdString());

        auto qToVar = [](const QVector<models::PlanQuestionItem>& list) {
            QVariantList out;
            for (const auto& q : list) {
                out.append(QVariantMap{
                    {QStringLiteral("id"), q.id},
                    {QStringLiteral("topicId"), q.topicId},
                    {QStringLiteral("tag"), q.tag},
                    {QStringLiteral("question"), q.question},
                    {QStringLiteral("answer"), q.answer},
                    {QStringLiteral("isGap"), q.isGap},
                    {QStringLiteral("pinnedToPrompt"), q.pinnedToPrompt}
                });
            }
            return out;
        };
        map[QStringLiteral("knownQuestions")] = qToVar(p.knownQuestions);
        map[QStringLiteral("gapQuestions")] = qToVar(p.gapQuestions);
        int pinnedGaps = 0;
        for (const auto& g : p.gapQuestions) {
            if (g.pinnedToPrompt) ++pinnedGaps;
        }
        map[QStringLiteral("pinnedGapCount")] = pinnedGaps;
        map[QStringLiteral("notes")] = p.notes;
        map[QStringLiteral("interviewCompleted")] = p.interviewCompleted;

        // Sessions (synthesize 3 sessions for older saved plans)
        QVariantList sessList;
        if (!p.sessions.isEmpty()) {
            for (const auto& s : p.sessions) {
                sessList.append(QVariantMap{
                    {QStringLiteral("id"), s.id},
                    {QStringLiteral("name"), s.name},
                    {QStringLiteral("cardCount"), s.cardCount},
                    {QStringLiteral("progressWeight"), s.progressWeight},
                    {QStringLiteral("completed"), s.completed},
                    {QStringLiteral("cardIds"), s.cardIds}
                });
            }
        } else {
            const int cnt = std::max(3, static_cast<int>(p.flashcardIds.size()));
            const QStringList names = uk
                ? QStringList{QStringLiteral("Сесія 1 · Прогалини"), QStringLiteral("Сесія 2 · Практика"), QStringLiteral("Сесія 3 · Закріплення")}
                : QStringList{QStringLiteral("Session 1 · Gaps"), QStringLiteral("Session 2 · Practice"), QStringLiteral("Session 3 · Review")};
            for (int i = 0; i < 3; ++i) {
                sessList.append(QVariantMap{
                    {QStringLiteral("id"), QStringLiteral("sess-%1-%2").arg(p.id).arg(i + 1)},
                    {QStringLiteral("name"), names.at(i)},
                    {QStringLiteral("cardCount"), std::max(3, cnt / 3)},
                    {QStringLiteral("progressWeight"), 20},
                    {QStringLiteral("completed"), false},
                    {QStringLiteral("cardIds"), p.flashcardIds}
                });
            }
        }
        map[QStringLiteral("sessions")] = sessList;

        QVariantList topicList;
        int doneTopics = 0;
        for (const auto& t : p.topics) {
            if (t.completed) ++doneTopics;
            QVariantList mats;
            for (const auto& mat : t.materials) {
                mats.append(QVariantMap{{QStringLiteral("title"), mat.title}, {QStringLiteral("url"), mat.url}});
            }
            topicList.append(QVariantMap{
                {QStringLiteral("id"), t.id},
                {QStringLiteral("topicId"), t.topicId},
                {QStringLiteral("title"), uk ? (!t.titleUk.isEmpty() ? t.titleUk : t.titleEn)
                                             : (!t.titleEn.isEmpty() ? t.titleEn : t.titleUk)},
                {QStringLiteral("category"), uk ? (!t.categoryUk.isEmpty() ? t.categoryUk : t.categoryEn)
                                                : (!t.categoryEn.isEmpty() ? t.categoryEn : t.categoryUk)},
                {QStringLiteral("priority"), t.priority},
                {QStringLiteral("priorityText"), priorityLabel(t.priority, uk)},
                {QStringLiteral("completed"), t.completed},
                {QStringLiteral("isManual"), t.isManual},
                {QStringLiteral("materials"), mats}
            });
        }
        const int totalT = static_cast<int>(p.topics.size());
        map[QStringLiteral("topics")] = topicList;
        map[QStringLiteral("totalTopics")] = totalT;
        map[QStringLiteral("completedTopics")] = doneTopics;
        map[QStringLiteral("progressPercent")] = computePlanProgress(p);

        m_studyPlans.append(map);
    }

    // Keep selected plan valid or auto-select the newest plan
    bool found = false;
    m_selectedPlan.clear();
    for (const QVariant& entry : m_studyPlans) {
        const QVariantMap m = entry.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_selectedPlanId) {
            m_selectedPlan = m;
            found = true;
            break;
        }
    }
    if (!found && !m_studyPlans.isEmpty()) {
        m_selectedPlan = m_studyPlans.first().toMap();
        m_selectedPlanId = m_selectedPlan.value(QStringLiteral("id")).toString();
    } else if (!found) {
        m_selectedPlanId.clear();
    }

    emit studyPlansChanged();
    emit selectedPlanChanged();
    if (m_chatMessages.isEmpty() && !m_selectedPlanId.isEmpty()) {
        resetChatForSelectedPlan();
    }
}

void StudyPlanViewModel::setApiClient(std::shared_ptr<network::ApiClient> apiClient) {
    m_apiClient = std::move(apiClient);
}

int StudyPlanViewModel::computePlanProgress(const models::StudyPlanBlock& p) const {
    int pct = 0;
    for (const auto& s : p.sessions) {
        if (s.completed) pct += s.progressWeight;
    }
    if (p.interviewCompleted) pct += 40;
    if (pct > 0) return std::min(100, pct);
    const int totalT = static_cast<int>(p.topics.size());
    if (totalT == 0) return 0;
    int doneT = 0;
    for (const auto& t : p.topics) {
        if (t.completed) ++doneT;
    }
    return (doneT * 100) / totalT;
}

void StudyPlanViewModel::resetChatForSelectedPlan() {
    m_chatMessages.clear();
    const bool uk = isUk();
    m_chatMessages.append(QVariantMap{
        {QStringLiteral("role"), QStringLiteral("ai")},
        {QStringLiteral("text"), uk
            ? QStringLiteral("Пораджу щодо плану або відредагую його наживо: можу додати питання, перенести вивчене чи створити нову сесію карток.")
            : QStringLiteral("Ask about your plan or request live edits: I can add gap questions, mark items known, or create a new flashcard session.")},
        {QStringLiteral("action"), QString()}
    });
    emit chatMessagesChanged();
}

void StudyPlanViewModel::updatePlanNotes(const QString& planId, const QString& notes) {
    if (!m_store || planId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            if (p.notes == notes) return;
            p.notes = notes;
            p.updatedAtIso = QString::fromStdString(support::nowIso());
            m_store->upsertStudyPlan(p);
            return;
        }
    }
}

void StudyPlanViewModel::toggleGapPinned(const QString& planId, const QString& questionId) {
    if (!m_store || planId.isEmpty() || questionId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            for (auto& g : p.gapQuestions) {
                if (g.id == questionId) {
                    g.pinnedToPrompt = !g.pinnedToPrompt;
                    p.updatedAtIso = QString::fromStdString(support::nowIso());
                    m_store->upsertStudyPlan(p);
                    return;
                }
            }
        }
    }
}

void StudyPlanViewModel::setAllGapsPinned(const QString& planId, bool pinned) {
    if (!m_store || planId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            for (auto& g : p.gapQuestions) {
                g.pinnedToPrompt = pinned;
            }
            p.updatedAtIso = QString::fromStdString(support::nowIso());
            m_store->upsertStudyPlan(p);
            return;
        }
    }
}

void StudyPlanViewModel::markGapAsKnown(const QString& planId, const QString& questionId) {
    if (!m_store || planId.isEmpty() || questionId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            for (int i = 0; i < p.gapQuestions.size(); ++i) {
                if (p.gapQuestions.at(i).id == questionId) {
                    auto moved = p.gapQuestions.takeAt(i);
                    moved.isGap = false;
                    moved.pinnedToPrompt = false;
                    p.knownQuestions.prepend(moved);
                    p.updatedAtIso = QString::fromStdString(support::nowIso());
                    m_lastEditedId = moved.id;
                    emit lastEditedIdChanged();
                    m_store->upsertStudyPlan(p);
                    return;
                }
            }
        }
    }
}

void StudyPlanViewModel::markSessionCompleted(const QString& planId, const QString& sessionId) {
    if (!m_store || planId.isEmpty() || sessionId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            if (p.sessions.isEmpty()) {
                const bool uk = isUk();
                const QStringList names = uk
                    ? QStringList{QStringLiteral("Сесія 1 · Прогалини"), QStringLiteral("Сесія 2 · Практика"), QStringLiteral("Сесія 3 · Закріплення")}
                    : QStringList{QStringLiteral("Session 1 · Gaps"), QStringLiteral("Session 2 · Practice"), QStringLiteral("Session 3 · Review")};
                for (int i = 0; i < 3; ++i) {
                    models::StudyPlanSession s;
                    s.id = QStringLiteral("sess-%1-%2").arg(p.id).arg(i + 1);
                    s.name = names.at(i);
                    s.cardCount = std::max(3, static_cast<int>(p.flashcardIds.size()) / 3);
                    s.progressWeight = 20;
                    s.cardIds = p.flashcardIds;
                    p.sessions.append(s);
                }
            }
            for (auto& s : p.sessions) {
                if (s.id == sessionId) {
                    s.completed = true;
                    p.updatedAtIso = QString::fromStdString(support::nowIso());
                    m_lastEditedId = s.id;
                    emit lastEditedIdChanged();
                    m_store->upsertStudyPlan(p);
                    if (m_achievementService) {
                        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
                    }
                    return;
                }
            }
        }
    }
}

void StudyPlanViewModel::markInterviewCompleted(const QString& planId) {
    if (!m_store || planId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            p.interviewCompleted = true;
            p.updatedAtIso = QString::fromStdString(support::nowIso());
            m_store->upsertStudyPlan(p);
            return;
        }
    }
}

QString StudyPlanViewModel::buildInterviewPrompt(const QString& planId) const {
    if (!m_store || planId.isEmpty()) return QString();
    const bool uk = isUk();
    for (const auto& p : m_store->studyPlans()) {
        if (p.id != planId) continue;
        QString prompt = uk
            ? QStringLiteral("Співбесіда розпочата з плану навчання «%1» (%2 · %3).\n%4")
                  .arg(p.title, directionLabel(p.direction), levelLabel(p.level), p.description)
            : QStringLiteral("Interview started from study plan \"%1\" (%2 · %3).\n%4")
                  .arg(p.title, directionLabel(p.direction), levelLabel(p.level), p.description);
        QStringList chosen;
        int idx = 1;
        for (const auto& g : p.gapQuestions) {
            if (g.pinnedToPrompt) {
                chosen.append(QStringLiteral("%1. [%2] %3").arg(idx++).arg(g.tag, g.question));
            }
        }
        if (!chosen.isEmpty()) {
            prompt += uk
                ? QStringLiteral("\n\nОбов'язково перевір наступні питання з прогалин кандидата:\n")
                : QStringLiteral("\n\nFocus on these selected gap questions:\n");
            prompt += chosen.join(QStringLiteral("\n"));
        }
        return prompt;
    }
    return QString();
}

void StudyPlanViewModel::sendChatMessage(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || m_chatBusy || !m_store || m_selectedPlanId.isEmpty()) return;

    m_chatMessages.append(QVariantMap{
        {QStringLiteral("role"), QStringLiteral("user")},
        {QStringLiteral("text"), trimmed},
        {QStringLiteral("action"), QString()}
    });
    emit chatMessagesChanged();

    models::StudyPlanBlock currentPlan;
    bool found = false;
    for (const auto& p : m_store->studyPlans()) {
        if (p.id == m_selectedPlanId) {
            currentPlan = p;
            found = true;
            break;
        }
    }
    if (!found) return;

    if (!m_apiClient || !m_apiClient->isOnline()) {
        m_chatMessages.append(QVariantMap{
            {QStringLiteral("role"), QStringLiteral("ai")},
            {QStringLiteral("text"), isUk()
                ? QStringLiteral("Локальна модель ще не готова. Зачекайте завершення підготовки.")
                : QStringLiteral("Local model is not ready yet. Please wait for preparation to finish.")},
            {QStringLiteral("action"), QString()}
        });
        emit chatMessagesChanged();
        return;
    }

    m_chatBusy = true;
    emit chatBusyChanged();

    nlohmann::json gapArr = nlohmann::json::array();
    for (const auto& g : currentPlan.gapQuestions) {
        gapArr.push_back({{"id", g.id.toStdString()}, {"tag", g.tag.toStdString()}, {"question", g.question.toStdString()}});
    }
    nlohmann::json knownArr = nlohmann::json::array();
    for (const auto& k : currentPlan.knownQuestions) {
        knownArr.push_back({{"id", k.id.toStdString()}, {"tag", k.tag.toStdString()}, {"question", k.question.toStdString()}});
    }
    nlohmann::json sessArr = nlohmann::json::array();
    for (const auto& s : currentPlan.sessions) {
        sessArr.push_back(s.name.toStdString());
    }
    nlohmann::json histArr = nlohmann::json::array();
    for (int i = std::max(0, static_cast<int>(m_chatMessages.size()) - 7); i < m_chatMessages.size() - 1; ++i) {
        const auto m = m_chatMessages.at(i).toMap();
        histArr.push_back({
            {"role", m.value(QStringLiteral("role")).toString().toStdString()},
            {"text", m.value(QStringLiteral("text")).toString().toStdString()}
        });
    }

    nlohmann::json reqBody = {
        {"planTitle", currentPlan.title.toStdString()},
        {"direction", currentPlan.direction.toStdString()},
        {"level", currentPlan.level.toStdString()},
        {"language", isUk() ? "uk" : "en"},
        {"summary", currentPlan.description.toStdString()},
        {"gapQuestions", gapArr},
        {"knownQuestions", knownArr},
        {"sessionNames", sessArr},
        {"history", histArr},
        {"userMessage", trimmed.toStdString()}
    };

    const QString planId = currentPlan.id;
    QPointer<StudyPlanViewModel> guard(this);
    m_apiClient->post<nlohmann::json, nlohmann::json>(
        network::endpoints::api::StudyPlanChat,
        reqBody,
        [guard, planId](const std::variant<nlohmann::json, models::ApiError>& res) {
            if (!guard) return;
            guard->m_chatBusy = false;
            emit guard->chatBusyChanged();

            if (const auto* json = std::get_if<nlohmann::json>(&res)) {
                QString reply;
                if (json->contains("reply") && (*json)["reply"].is_string()) {
                    reply = QString::fromStdString((*json)["reply"].get<std::string>()).trimmed();
                }
                QStringList actionBadges;

                if (guard->m_store && json->contains("actions") && (*json)["actions"].is_array() && !(*json)["actions"].empty()) {
                    for (auto p : guard->m_store->studyPlans()) {
                        if (p.id != planId) continue;
                        bool mutated = false;
                        for (const auto& act : (*json)["actions"]) {
                            if (!act.is_object() || !act.contains("type") || !act["type"].is_string()) continue;
                            const QString type = QString::fromStdString(act["type"].get<std::string>()).toLower();
                            auto getS = [&](const char* k) -> QString {
                                return act.contains(k) && act[k].is_string()
                                    ? QString::fromStdString(act[k].get<std::string>()).trimmed()
                                    : QString();
                            };
                            if (type == QLatin1String("add_gap_question")) {
                                const QString q = getS("question");
                                if (!q.isEmpty()) {
                                    models::PlanQuestionItem item;
                                    item.id = QStringLiteral("gap-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
                                    item.tag = getS("tag").isEmpty() ? p.direction.toUpper() : getS("tag");
                                    item.question = q;
                                    item.answer = getS("answer");
                                    item.isGap = true;
                                    item.pinnedToPrompt = true;
                                    p.gapQuestions.prepend(item);
                                    guard->m_lastEditedId = item.id;
                                    actionBadges.append(guard->isUk() ? QStringLiteral("Додано в «Не знаю»") : QStringLiteral("Added to Gaps"));
                                    mutated = true;
                                }
                            } else if (type == QLatin1String("mark_known")) {
                                const QString tid = getS("targetId");
                                for (int i = 0; i < p.gapQuestions.size(); ++i) {
                                    if (p.gapQuestions.at(i).id == tid) {
                                        auto moved = p.gapQuestions.takeAt(i);
                                        moved.isGap = false;
                                        moved.pinnedToPrompt = false;
                                        p.knownQuestions.prepend(moved);
                                        guard->m_lastEditedId = moved.id;
                                        actionBadges.append(moved.tag + QStringLiteral(" → ") + (guard->isUk() ? QStringLiteral("Маю знати") : QStringLiteral("Known")));
                                        mutated = true;
                                        break;
                                    }
                                }
                            } else if (type == QLatin1String("remove_question")) {
                                const QString tid = getS("targetId");
                                for (int i = 0; i < p.gapQuestions.size(); ++i) {
                                    if (p.gapQuestions.at(i).id == tid) {
                                        p.gapQuestions.removeAt(i);
                                        actionBadges.append(guard->isUk() ? QStringLiteral("Видалено питання") : QStringLiteral("Removed question"));
                                        mutated = true;
                                        break;
                                    }
                                }
                            } else if (type == QLatin1String("update_summary")) {
                                const QString sum = getS("summary");
                                if (!sum.isEmpty()) {
                                    p.description = sum;
                                    actionBadges.append(guard->isUk() ? QStringLiteral("Оновлено опис") : QStringLiteral("Summary updated"));
                                    mutated = true;
                                }
                            } else if (type == QLatin1String("add_session")) {
                                models::StudyPlanSession s;
                                s.id = QStringLiteral("sess-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
                                s.name = getS("sessionName").isEmpty()
                                    ? (guard->isUk() ? QStringLiteral("Додаткова сесія") : QStringLiteral("Extra session"))
                                    : getS("sessionName");
                                s.cardCount = act.contains("cards") && act["cards"].is_number_integer()
                                    ? std::clamp(act["cards"].get<int>(), 3, 15) : 5;
                                s.progressWeight = 15;
                                s.cardIds = p.flashcardIds;
                                p.sessions.append(s);
                                guard->m_lastEditedId = s.id;
                                actionBadges.append(s.name);
                                mutated = true;
                            }
                        }
                        if (mutated) {
                            p.updatedAtIso = QString::fromStdString(support::nowIso());
                            guard->m_store->upsertStudyPlan(p);
                            emit guard->lastEditedIdChanged();
                        }
                        break;
                    }
                }

                guard->m_chatMessages.append(QVariantMap{
                    {QStringLiteral("role"), QStringLiteral("ai")},
                    {QStringLiteral("text"), reply.isEmpty()
                        ? (guard->isUk() ? QStringLiteral("План оновлено.") : QStringLiteral("Study plan updated."))
                        : reply},
                    {QStringLiteral("action"), actionBadges.join(QStringLiteral(" · "))}
                });
                emit guard->chatMessagesChanged();
            } else {
                guard->m_chatMessages.append(QVariantMap{
                    {QStringLiteral("role"), QStringLiteral("ai")},
                    {QStringLiteral("text"), guard->isUk()
                        ? QStringLiteral("Не вдалося отримати відповідь від моделі. Спробуйте ще раз.")
                        : QStringLiteral("Could not get a response from the model. Please try again.")},
                    {QStringLiteral("action"), QString()}
                });
                emit guard->chatMessagesChanged();
            }
        });
}

QString StudyPlanViewModel::exportPlanMarkdown(const QString& planId) const {
    if (!m_store || planId.isEmpty()) return QString();
    for (const auto& p : m_store->studyPlans()) {
        if (p.id == planId) {
            return utils::exportStudyPlanMarkdown(p, computePlanProgress(p), isUk());
        }
    }
    return QString();
}

QString StudyPlanViewModel::exportPlanPdf(const QString& planId) const {
    if (!m_store || planId.isEmpty()) return QString();
    for (const auto& p : m_store->studyPlans()) {
        if (p.id == planId) {
            return utils::exportStudyPlanPdf(p, computePlanProgress(p), isUk());
        }
    }
    return QString();
}

QString StudyPlanViewModel::exportPlanCardPng(const QString& planId, const QString& questionId) const {
    if (!m_store || planId.isEmpty() || questionId.isEmpty()) return QString();
    for (const auto& p : m_store->studyPlans()) {
        if (p.id != planId) continue;
        for (const auto& g : p.gapQuestions) {
            if (g.id == questionId) {
                return utils::exportCardPng(
                    g.tag,
                    g.tag + QStringLiteral(" · ") + directionLabel(p.direction) + QStringLiteral(" / ") + levelLabel(p.level),
                    g.question, g.answer, QStringLiteral("#ef4444"),
                    QStringLiteral("Dev Dialogue · ") + p.title);
            }
        }
        for (const auto& k : p.knownQuestions) {
            if (k.id == questionId) {
                return utils::exportCardPng(
                    k.tag,
                    k.tag + QStringLiteral(" · ") + directionLabel(p.direction) + QStringLiteral(" / ") + levelLabel(p.level),
                    k.question, k.answer, QStringLiteral("#10b981"),
                    QStringLiteral("Dev Dialogue · ") + p.title);
            }
        }
    }
    return QString();
}

QString StudyPlanViewModel::exportPlanCardPdf(const QString& planId, const QString& questionId) const {
    if (!m_store || planId.isEmpty() || questionId.isEmpty()) return QString();
    for (const auto& p : m_store->studyPlans()) {
        if (p.id != planId) continue;
        for (const auto& g : p.gapQuestions) {
            if (g.id == questionId) {
                return utils::exportCardPdf(
                    g.tag,
                    g.tag + QStringLiteral(" · ") + directionLabel(p.direction) + QStringLiteral(" / ") + levelLabel(p.level),
                    g.question, g.answer, QStringLiteral("#ef4444"),
                    QStringLiteral("Dev Dialogue · ") + p.title);
            }
        }
        for (const auto& k : p.knownQuestions) {
            if (k.id == questionId) {
                return utils::exportCardPdf(
                    k.tag,
                    k.tag + QStringLiteral(" · ") + directionLabel(p.direction) + QStringLiteral(" / ") + levelLabel(p.level),
                    k.question, k.answer, QStringLiteral("#10b981"),
                    QStringLiteral("Dev Dialogue · ") + p.title);
            }
        }
    }
    return QString();
}

void StudyPlanViewModel::updatePlanMeta(const QString& planId, const QString& title, const QString& description) {
    if (!m_store || planId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            const QString cleanTitle = title.trimmed();
            if (!cleanTitle.isEmpty()) p.title = cleanTitle;
            p.description = description.trimmed();
            p.updatedAtIso = QString::fromStdString(support::nowIso());
            m_store->upsertStudyPlan(p);
            return;
        }
    }
}

void StudyPlanViewModel::togglePlanTopicCompleted(const QString& planId, const QString& topicId) {
    if (!m_store || planId.isEmpty() || topicId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            for (auto& t : p.topics) {
                if (t.id == topicId) {
                    t.completed = !t.completed;
                    t.completedAtIso = t.completed ? QString::fromStdString(support::nowIso()) : QString();
                    p.updatedAtIso = QString::fromStdString(support::nowIso());
                    m_store->upsertStudyPlan(p);
                    if (m_achievementService) {
                        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
                    }
                    return;
                }
            }
        }
    }
}

bool StudyPlanViewModel::addManualTopicToPlan(const QString& planId, const QString& title, const QString& url) {
    clearError();
    if (!m_store || planId.isEmpty()) return false;
    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty()) {
        setErrorMessage(isUk() ? QStringLiteral("Введіть назву теми.") : QStringLiteral("Please enter a topic title."));
        return false;
    }

    QString normalizedUrl = url.trimmed();
    if (!normalizedUrl.isEmpty()) {
        if (!normalizedUrl.contains(QStringLiteral("://"))) {
            normalizedUrl.prepend(QStringLiteral("https://"));
        }
        const QUrl parsed(normalizedUrl, QUrl::StrictMode);
        if (!parsed.isValid() || parsed.host().isEmpty()) {
            setErrorMessage(isUk() ? QStringLiteral("Некоректне посилання (http/https).")
                                   : QStringLiteral("Invalid link URL (http/https)."));
            return false;
        }
        normalizedUrl = parsed.toString();
    }

    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            models::StudyPlanItem item;
            item.id = QStringLiteral("manual-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
            item.topicId = item.id;
            item.direction = p.direction;
            item.titleUk = cleanTitle;
            item.titleEn = cleanTitle;
            item.categoryUk = QStringLiteral("Власна тема");
            item.categoryEn = QStringLiteral("Custom");
            item.priority = QStringLiteral("medium");
            item.isManual = true;
            item.completed = false;
            item.addedAtIso = QString::fromStdString(support::nowIso());
            if (!normalizedUrl.isEmpty()) {
                item.materials.append({cleanTitle, normalizedUrl});
            }
            p.topics.prepend(item);
            p.updatedAtIso = item.addedAtIso;
            m_store->upsertStudyPlan(p);
            if (m_achievementService) {
                m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
            }
            return true;
        }
    }
    return false;
}

void StudyPlanViewModel::removePlanTopic(const QString& planId, const QString& topicId) {
    if (!m_store || planId.isEmpty() || topicId.isEmpty()) return;
    for (auto p : m_store->studyPlans()) {
        if (p.id == planId) {
            for (int i = 0; i < p.topics.size(); ++i) {
                if (p.topics.at(i).id == topicId) {
                    p.topics.removeAt(i);
                    p.updatedAtIso = QString::fromStdString(support::nowIso());
                    m_store->upsertStudyPlan(p);
                    return;
                }
            }
        }
    }
}

void StudyPlanViewModel::deleteStudyPlan(const QString& planId) {
    if (!m_store || planId.isEmpty()) return;
    m_store->removeStudyPlan(planId);
}

void StudyPlanViewModel::rebuild() {
    if (!m_service) {
        m_items.clear();
        m_totalCount = 0;
        m_completedCount = 0;
        m_progressPercent = 0;
        emit planChanged();
        return;
    }

    const bool uk = isUk();
    const QVector<models::StudyPlanItem> rawItems = m_service->items();
    QVariantList list;
    list.reserve(rawItems.size());

    QString firstIncompleteDir;
    QString firstDir;

    for (const auto& item : rawItems) {
        if (firstDir.isEmpty() && !item.direction.isEmpty()) {
            firstDir = item.direction;
        }
        if (!item.completed && firstIncompleteDir.isEmpty() && !item.direction.isEmpty()) {
            firstIncompleteDir = item.direction;
        }

        QVariantMap map;
        map[QStringLiteral("id")] = item.id;
        map[QStringLiteral("topicId")] = item.topicId;
        map[QStringLiteral("direction")] = item.direction;
        map[QStringLiteral("directionTitle")] = directionLabel(item.direction);
        map[QStringLiteral("title")] = uk
                                           ? (!item.titleUk.isEmpty() ? item.titleUk : item.titleEn)
                                           : (!item.titleEn.isEmpty() ? item.titleEn : item.titleUk);
        map[QStringLiteral("category")] = uk
                                              ? (!item.categoryUk.isEmpty() ? item.categoryUk : item.categoryEn)
                                              : (!item.categoryEn.isEmpty() ? item.categoryEn : item.categoryUk);
        map[QStringLiteral("priority")] = item.priority;
        map[QStringLiteral("priorityText")] = priorityLabel(item.priority, uk);
        map[QStringLiteral("isManual")] = item.isManual;
        map[QStringLiteral("completed")] = item.completed;
        map[QStringLiteral("addedDateText")] = support::formatDateTime(item.addedAtIso.toStdString());

        QVariantList matList;
        for (const auto& mat : item.materials) {
            QVariantMap m;
            m[QStringLiteral("title")] = mat.title;
            m[QStringLiteral("url")] = mat.url;
            matList.append(m);
        }
        map[QStringLiteral("materials")] = matList;
        list.append(map);
    }

    m_items = list;
    m_totalCount = m_service->totalCount();
    m_completedCount = m_service->completedCount();
    m_progressPercent = m_service->progressPercent();
    m_preferredDirection = !firstIncompleteDir.isEmpty()
                               ? firstIncompleteDir
                               : (!firstDir.isEmpty() ? firstDir : QStringLiteral("frontend"));
    emit planChanged();
}

bool StudyPlanViewModel::containsTopic(const QString& topicId) const {
    return m_service && m_service->containsTopic(topicId);
}

bool StudyPlanViewModel::addFromPreparationTopic(const QVariantMap& topicMap, const QString& direction) {
    if (!m_service) {
        return false;
    }

    const QString topicId = topicMap.value(QStringLiteral("id")).toString().trimmed();
    const QString title = topicMap.value(QStringLiteral("title")).toString().trimmed();
    if (topicId.isEmpty() || title.isEmpty()) {
        return false;
    }

    models::StudyPlanItem item;
    item.id = topicId;
    item.topicId = topicId;
    item.direction = direction.trimmed().toLower().isEmpty() ? QStringLiteral("frontend")
                                                             : direction.trimmed().toLower();
    const auto textOr = [&topicMap](const char* key, const QString& fallback) {
        const QString value = topicMap.value(QLatin1String(key)).toString().trimmed();
        return value.isEmpty() ? fallback : value;
    };
    const QString cat = topicMap.value(QStringLiteral("category")).toString().trimmed();
    item.titleEn = textOr("titleEn", title);
    item.titleUk = textOr("titleUk", title);
    item.categoryEn = textOr("categoryEn", cat);
    item.categoryUk = textOr("categoryUk", cat);
    item.priority = topicMap.value(QStringLiteral("priority"), QStringLiteral("medium")).toString();
    item.isManual = false;
    item.completed = false;

    const QVariantList rawMats = topicMap.value(QStringLiteral("materials")).toList();
    for (const QVariant& entry : rawMats) {
        const QVariantMap m = entry.toMap();
        const QString matUrl = m.value(QStringLiteral("url")).toString().trimmed();
        const QString matTitle = m.value(QStringLiteral("title")).toString().trimmed();
        if (!matUrl.isEmpty()) {
            item.materials.append({matTitle.isEmpty() ? matUrl : matTitle, matUrl});
        }
    }

    const bool added = m_service->addTopic(item);
    if (added && m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
    }
    return added;
}

bool StudyPlanViewModel::addManualTopic(const QString& title, const QString& url, const QString& direction) {
    clearError();
    if (!m_service) {
        return false;
    }

    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty()) {
        setErrorMessage(isUk()
                            ? QStringLiteral("Введіть назву теми для вивчення.")
                            : QStringLiteral("Please enter a topic title."));
        return false;
    }

    if (!m_service->addManualTopic(cleanTitle, url, direction)) {
        setErrorMessage(isUk()
                            ? QStringLiteral("Перевірте коректність посилання (http/https) або відсутність дубліката теми.")
                            : QStringLiteral("Check that the URL is valid (http/https) and the topic is not duplicated."));
        return false;
    }

    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
    }
    return true;
}

void StudyPlanViewModel::toggleCompleted(const QString& id) {
    if (!m_service) {
        return;
    }
    m_service->toggleCompleted(id);
    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
    }
}

void StudyPlanViewModel::removeItem(const QString& id) {
    if (!m_service) {
        return;
    }
    m_service->removeItem(id);
    if (m_achievementService) {
        m_achievementService->recordEvent(QStringLiteral("study_plan_changed"));
    }
}

} // namespace devdialogue::viewmodels
