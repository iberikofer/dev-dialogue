#include "services/StudyPlanService.hpp"

#include <QUrl>
#include <QUuid>
#include <algorithm>

#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::services {

namespace {

QString normalizeHttpUrl(const QString& rawUrl, bool& ok) {
    const QString trimmed = rawUrl.trimmed();
    if (trimmed.isEmpty()) {
        ok = true;
        return QString();
    }

    QString candidate = trimmed;
    if (!candidate.contains(QStringLiteral("://"))) {
        candidate.prepend(QStringLiteral("https://"));
    }

    const QUrl url(candidate, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty()) {
        ok = false;
        return QString();
    }
    const QString scheme = url.scheme().toLower();
    if (scheme != QStringLiteral("https") && scheme != QStringLiteral("http")) {
        ok = false;
        return QString();
    }
    ok = true;
    return url.toString();
}

} // namespace

StudyPlanService::StudyPlanService(std::shared_ptr<LocalStore> store, QObject* parent)
    : QObject(parent), m_store(std::move(store)) {
    if (m_store) {
        connect(m_store.get(), &LocalStore::profileChanged, this, &StudyPlanService::planChanged);
    }
}

QVector<models::StudyPlanItem> StudyPlanService::items() const {
    return m_store ? m_store->studyPlanItems() : QVector<models::StudyPlanItem>{};
}

bool StudyPlanService::containsTopic(const QString& topicId) const {
    if (!m_store || topicId.trimmed().isEmpty()) {
        return false;
    }
    const QString normalized = topicId.trimmed();
    for (const auto& item : m_store->studyPlanItems()) {
        if (item.topicId == normalized || item.id == normalized) {
            return true;
        }
    }
    return false;
}

int StudyPlanService::totalCount() const {
    return m_store ? static_cast<int>(m_store->studyPlanItems().size()) : 0;
}

int StudyPlanService::completedCount() const {
    if (!m_store) {
        return 0;
    }
    int count = 0;
    for (const auto& item : m_store->studyPlanItems()) {
        if (item.completed) {
            count++;
        }
    }
    return count;
}

int StudyPlanService::progressPercent() const {
    const int total = totalCount();
    if (total <= 0) {
        return 0;
    }
    return (completedCount() * 100) / total;
}

bool StudyPlanService::addTopic(const models::StudyPlanItem& item) {
    if (!m_store) {
        return false;
    }
    const QString dedupKey = !item.topicId.trimmed().isEmpty() ? item.topicId.trimmed() : item.id.trimmed();
    if (dedupKey.isEmpty() || containsTopic(dedupKey)) {
        return false;
    }

    QVector<models::StudyPlanItem> current = m_store->studyPlanItems();
    models::StudyPlanItem copy = item;
    if (copy.id.isEmpty()) {
        copy.id = dedupKey;
    }
    if (copy.addedAtIso.isEmpty()) {
        copy.addedAtIso = QString::fromStdString(viewmodels::support::nowIso());
    }
    current.prepend(copy);
    m_store->setStudyPlanItems(current);
    emit planChanged();
    return true;
}

bool StudyPlanService::addManualTopic(const QString& title, const QString& url, const QString& direction) {
    if (!m_store) {
        return false;
    }
    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty()) {
        return false;
    }

    bool urlOk = true;
    const QString normalizedUrl = normalizeHttpUrl(url, urlOk);
    if (!urlOk) {
        return false;
    }

    QVector<models::StudyPlanItem> current = m_store->studyPlanItems();

    // Prevent exact duplicate manual title within the same track
    const QString cleanDir = direction.trimmed().toLower().isEmpty()
                                 ? QStringLiteral("frontend")
                                 : direction.trimmed().toLower();
    for (const auto& existing : current) {
        if (existing.isManual && existing.direction == cleanDir &&
            existing.titleEn.compare(cleanTitle, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }

    models::StudyPlanItem item;
    item.id = QStringLiteral("manual-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.topicId = item.id;
    item.direction = cleanDir;
    item.titleEn = cleanTitle;
    item.titleUk = cleanTitle;
    item.categoryEn = QStringLiteral("Custom");
    item.categoryUk = QStringLiteral("Власна тема");
    item.priority = QStringLiteral("medium");
    item.isManual = true;
    item.completed = false;
    item.addedAtIso = QString::fromStdString(viewmodels::support::nowIso());

    if (!normalizedUrl.isEmpty()) {
        item.materials.append({normalizedUrl, normalizedUrl});
    }

    current.prepend(item);
    m_store->setStudyPlanItems(current);
    emit planChanged();
    return true;
}

void StudyPlanService::toggleCompleted(const QString& id) {
    if (!m_store || id.isEmpty()) {
        return;
    }
    QVector<models::StudyPlanItem> current = m_store->studyPlanItems();
    bool changed = false;
    for (auto& item : current) {
        if (item.id == id) {
            item.completed = !item.completed;
            item.completedAtIso = item.completed
                                      ? QString::fromStdString(viewmodels::support::nowIso())
                                      : QString();
            changed = true;
            break;
        }
    }
    if (changed) {
        m_store->setStudyPlanItems(current);
        emit planChanged();
    }
}

void StudyPlanService::removeItem(const QString& id) {
    if (!m_store || id.isEmpty()) {
        return;
    }
    QVector<models::StudyPlanItem> current = m_store->studyPlanItems();
    const auto oldSize = current.size();
    current.erase(
        std::remove_if(current.begin(), current.end(), [&id](const models::StudyPlanItem& item) {
            return item.id == id;
        }),
        current.end()
    );
    if (current.size() != oldSize) {
        m_store->setStudyPlanItems(current);
        emit planChanged();
    }
}

} // namespace devdialogue::services
