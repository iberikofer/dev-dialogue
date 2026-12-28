#include "viewmodels/LibraryViewModel.hpp"

#include <QSet>
#include <QVariantMap>
#include <algorithm>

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
                                   std::shared_ptr<services::IQuestionTrainingService> flashcards,
                                   QObject* parent)
    : QObject(parent), m_catalog(std::move(catalog)), m_store(std::move(store)), m_flashcards(std::move(flashcards)) {
    if (m_store) {
        // Empties the page first, so that a note still being typed goes away with its profile.
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            m_sections.clear();
            emit contentChanged();
            rebuild();
        });
        connect(m_store.get(), &services::LocalStore::storeChanged, this, [this]() {
            emit bookmarksChanged();
            rebuild();
        });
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

bool LibraryViewModel::isBookmarked(const QString& url) const {
    return m_store && m_store->isBookmarked(url);
}

void LibraryViewModel::toggleBookmark(const QString& url) {
    if (m_store && !url.isEmpty()) {
        m_store->setBookmarked(url, !m_store->isBookmarked(url));
    }
}

QVector<models::StudyMaterial> LibraryViewModel::materialsOf(
    const services::DemoPreparationService::TopicDefinition& topic) const {
    const bool uk = isUk();
    QVector<models::StudyMaterial> materials = uk ? topic.materialsUk : topic.materialsEn;
    if (!m_flashcards) {
        return materials;
    }
    for (const auto& card : m_flashcards->cardsFor(QString(), topic.id)) {
        const bool known = std::any_of(materials.cbegin(), materials.cend(),
                                       [&card](const auto& material) { return material.url == card.resourceUrl; });
        if (!card.resourceUrl.isEmpty() && !known) {
            materials.append({uk ? card.resourceTitleUk : card.resourceTitleEn, card.resourceUrl});
        }
    }
    return materials;
}

void LibraryViewModel::rebuild() {
    if (!m_catalog) {
        return;
    }
    const bool uk = isUk();
    QVariantList topics;
    QVariantList sections;
    QSet<QString> savedUrls;  // a saved link that several topics share shows once

    const auto sectionFor = [this, uk, &savedUrls](const QString& direction,
                                                   const services::DemoPreparationService::TopicDefinition& topic) {
        QVariantList links;
        for (const auto& material : materialsOf(topic)) {
            if (m_savedOnly) {
                if (!isBookmarked(material.url) || savedUrls.contains(material.url)) {
                    continue;
                }
                savedUrls.insert(material.url);
            }
            QVariantMap link;
            link[QStringLiteral("title")] = material.title;
            link[QStringLiteral("url")] = material.url;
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
        entry[QStringLiteral("linkCount")] = static_cast<int>(materialsOf(topic).size());
        topics.append(entry);
    }

    if (m_savedOnly) {
        for (const QString& direction : directions()) {
            for (const auto& topic : m_catalog->getDefinitionsForDirection(direction)) {
                const QVariantMap section = sectionFor(direction, topic);
                if (!section.value(QStringLiteral("links")).toList().isEmpty()) {
                    sections.append(section);
                }
            }
        }
    } else {
        for (const auto& topic : m_catalog->getDefinitionsForDirection(m_direction)) {
            if (m_topicId.isEmpty() || topic.id == m_topicId) {
                sections.append(sectionFor(m_direction, topic));
            }
        }
    }
    if (topics != m_topics || sections != m_sections) {
        m_topics = topics;
        m_sections = sections;
        emit contentChanged();
    }
}

} // namespace devdialogue::viewmodels
