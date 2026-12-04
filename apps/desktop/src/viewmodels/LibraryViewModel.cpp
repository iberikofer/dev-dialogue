#include "viewmodels/LibraryViewModel.hpp"

#include <QVariantMap>

namespace devdialogue::viewmodels {

namespace {

QString directionTitle(const QString& direction) {
    if (direction == QLatin1String("frontend")) return QStringLiteral("Frontend");
    if (direction == QLatin1String("backend")) return QStringLiteral("Backend");
    if (direction == QLatin1String("devops")) return QStringLiteral("DevOps");
    if (direction == QLatin1String("qa")) return QStringLiteral("QA");
    if (direction == QLatin1String("pm")) return QStringLiteral("PM");
    return direction;
}

} // namespace

LibraryViewModel::LibraryViewModel(std::shared_ptr<services::DemoPreparationService> catalog,
                                   std::shared_ptr<services::LocalStore> store,
                                   QObject* parent)
    : QObject(parent), m_catalog(std::move(catalog)), m_store(std::move(store)) {
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::storeChanged, this, &LibraryViewModel::rebuild);
    }
    rebuild();
}

QStringList LibraryViewModel::directions() {
    return {QStringLiteral("frontend"), QStringLiteral("backend"), QStringLiteral("devops"),
            QStringLiteral("qa"), QStringLiteral("pm")};
}

bool LibraryViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

void LibraryViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    rebuild();
}

void LibraryViewModel::setDirection(const QString& direction) {
    const QString clean = direction.trimmed().toLower();
    if (!directions().contains(clean) || m_direction == clean) {
        return;
    }
    m_direction = clean;
    m_topicId.clear();
    emit filterChanged();
    rebuild();
}

void LibraryViewModel::setTopicId(const QString& topicId) {
    if (m_topicId == topicId) {
        return;
    }
    m_topicId = topicId;
    emit filterChanged();
    rebuild();
}

void LibraryViewModel::setSavedOnly(bool savedOnly) {
    if (m_savedOnly == savedOnly) {
        return;
    }
    m_savedOnly = savedOnly;
    emit filterChanged();
    rebuild();
}

int LibraryViewModel::bookmarkCount() const {
    return m_store ? static_cast<int>(m_store->bookmarkedUrls().size()) : 0;
}

void LibraryViewModel::toggleBookmark(const QString& url) {
    if (m_store && !url.isEmpty()) {
        m_store->setBookmarked(url, !m_store->isBookmarked(url));
    }
}

void LibraryViewModel::rebuild() {
    m_topics.clear();
    m_sections.clear();
    if (!m_catalog) {
        emit contentChanged();
        return;
    }
    const bool uk = isUk();

    const auto sectionFor = [this, uk](const QString& direction,
                                       const services::DemoPreparationService::TopicDefinition& topic) {
        QVariantList links;
        for (const auto& material : uk ? topic.materialsUk : topic.materialsEn) {
            const bool bookmarked = m_store && m_store->isBookmarked(material.url);
            if (m_savedOnly && !bookmarked) {
                continue;
            }
            QVariantMap link;
            link[QStringLiteral("title")] = material.title;
            link[QStringLiteral("url")] = material.url;
            link[QStringLiteral("bookmarked")] = bookmarked;
            links.append(link);
        }
        QVariantMap section;
        section[QStringLiteral("topicId")] = topic.id;
        section[QStringLiteral("title")] = uk ? topic.titleUk : topic.titleEn;
        section[QStringLiteral("category")] = uk ? topic.categoryUk : topic.categoryEn;
        section[QStringLiteral("directionTitle")] = directionTitle(direction);
        section[QStringLiteral("links")] = links;
        return section;
    };

    for (const auto& topic : m_catalog->getDefinitionsForDirection(m_direction)) {
        QVariantMap entry;
        entry[QStringLiteral("id")] = topic.id;
        entry[QStringLiteral("title")] = uk ? topic.titleUk : topic.titleEn;
        entry[QStringLiteral("category")] = uk ? topic.categoryUk : topic.categoryEn;
        entry[QStringLiteral("linkCount")] = static_cast<int>((uk ? topic.materialsUk : topic.materialsEn).size());
        m_topics.append(entry);
    }

    if (m_savedOnly) {
        for (const QString& direction : directions()) {
            for (const auto& topic : m_catalog->getDefinitionsForDirection(direction)) {
                const QVariantMap section = sectionFor(direction, topic);
                if (!section.value(QStringLiteral("links")).toList().isEmpty()) {
                    m_sections.append(section);
                }
            }
        }
    } else {
        for (const auto& topic : m_catalog->getDefinitionsForDirection(m_direction)) {
            if (m_topicId.isEmpty() || topic.id == m_topicId) {
                m_sections.append(sectionFor(m_direction, topic));
            }
        }
    }
    emit contentChanged();
}

} // namespace devdialogue::viewmodels
