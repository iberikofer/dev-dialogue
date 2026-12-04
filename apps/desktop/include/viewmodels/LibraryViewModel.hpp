#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <memory>

#include "services/DemoPreparationService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

// Library: the study materials of every preparation topic, by direction and
// topic, with bookmarks kept in the local store.
class LibraryViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString direction READ direction WRITE setDirection NOTIFY filterChanged)
    // Empty: all topics of the direction.
    Q_PROPERTY(QString topicId READ topicId WRITE setTopicId NOTIFY filterChanged)
    // Bookmarked links of every direction instead of the catalog.
    Q_PROPERTY(bool savedOnly READ savedOnly WRITE setSavedOnly NOTIFY filterChanged)
    // [{ id, title, category, linkCount }] of the current direction.
    Q_PROPERTY(QVariantList topics READ topics NOTIFY contentChanged)
    // [{ topicId, title, category, directionTitle, links: [{ title, url, bookmarked }] }]
    Q_PROPERTY(QVariantList sections READ sections NOTIFY contentChanged)
    Q_PROPERTY(int bookmarkCount READ bookmarkCount NOTIFY contentChanged)

public:
    LibraryViewModel(std::shared_ptr<services::DemoPreparationService> catalog,
                     std::shared_ptr<services::LocalStore> store,
                     QObject* parent = nullptr);

    static QStringList directions();

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);
    QString direction() const { return m_direction; }
    void setDirection(const QString& direction);
    QString topicId() const { return m_topicId; }
    void setTopicId(const QString& topicId);
    bool savedOnly() const { return m_savedOnly; }
    void setSavedOnly(bool savedOnly);

    QVariantList topics() const { return m_topics; }
    QVariantList sections() const { return m_sections; }
    int bookmarkCount() const;

    Q_INVOKABLE void toggleBookmark(const QString& url);

signals:
    void uiLanguageChanged();
    void filterChanged();
    void contentChanged();

private:
    void rebuild();
    bool isUk() const;

    std::shared_ptr<services::DemoPreparationService> m_catalog;
    std::shared_ptr<services::LocalStore> m_store;

    QString m_uiLanguage{QStringLiteral("en")};
    QString m_direction{QStringLiteral("frontend")};
    QString m_topicId;
    bool m_savedOnly{false};
    QVariantList m_topics;
    QVariantList m_sections;
};

} // namespace devdialogue::viewmodels
