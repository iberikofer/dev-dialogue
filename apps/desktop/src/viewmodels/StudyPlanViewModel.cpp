#include "viewmodels/StudyPlanViewModel.hpp"

#include <QUrl>
#include <QUuid>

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
                    {QStringLiteral("isGap"), q.isGap}
                });
            }
            return out;
        };
        map[QStringLiteral("knownQuestions")] = qToVar(p.knownQuestions);
        map[QStringLiteral("gapQuestions")] = qToVar(p.gapQuestions);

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
        map[QStringLiteral("progressPercent")] = totalT > 0 ? (doneTopics * 100) / totalT : 0;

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
