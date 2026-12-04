#include "viewmodels/StudyPlanViewModel.hpp"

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
    const QString titleEn = topicMap.value(QStringLiteral("titleEn")).toString().trimmed();
    const QString titleUk = topicMap.value(QStringLiteral("titleUk")).toString().trimmed();
    const QString fallbackTitle = !title.isEmpty() ? title : (!titleEn.isEmpty() ? titleEn : titleUk);
    if (topicId.isEmpty() || fallbackTitle.isEmpty()) {
        return false;
    }

    models::StudyPlanItem item;
    item.id = topicId;
    item.topicId = topicId;
    item.direction = direction.trimmed().toLower().isEmpty() ? QStringLiteral("frontend")
                                                             : direction.trimmed().toLower();
    item.titleEn = !titleEn.isEmpty() ? titleEn : fallbackTitle;
    item.titleUk = !titleUk.isEmpty() ? titleUk : fallbackTitle;
    const QString cat = topicMap.value(QStringLiteral("category")).toString().trimmed();
    const QString catEn = topicMap.value(QStringLiteral("categoryEn")).toString().trimmed();
    const QString catUk = topicMap.value(QStringLiteral("categoryUk")).toString().trimmed();
    const QString fallbackCat = !cat.isEmpty() ? cat : (!catEn.isEmpty() ? catEn : catUk);
    item.categoryEn = !catEn.isEmpty() ? catEn : fallbackCat;
    item.categoryUk = !catUk.isEmpty() ? catUk : fallbackCat;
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
