#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <memory>

#include "services/DemoPreparationService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

// Library: the study materials of every preparation topic, by direction and
// topic, joined by the links of its flashcards. Bookmarks are kept in the
// local store.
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
    // [{ topicId, title, category, directionTitle, links: [{ title, url }] }]
    Q_PROPERTY(QVariantList sections READ sections NOTIFY contentChanged)
    Q_PROPERTY(int bookmarkCount READ bookmarkCount NOTIFY bookmarksChanged)

public:
    LibraryViewModel(std::shared_ptr<services::DemoPreparationService> catalog,
                     std::shared_ptr<services::LocalStore> store,
                     std::shared_ptr<services::IQuestionTrainingService> flashcards = nullptr,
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

    // Bind to bookmarkCount as well to follow changes.
    Q_INVOKABLE bool isBookmarked(const QString& url) const;
    Q_INVOKABLE void toggleBookmark(const QString& url);

signals:
    void uiLanguageChanged();
    void filterChanged();
    void contentChanged();
    void bookmarksChanged();

private:
    // Announces the lists only when they differ: a rebuilt page drops a note
    // that is still being typed.
    void rebuild();
    // Materials of the topic, then the flashcard links it does not have yet.
    QVector<models::StudyMaterial> materialsOf(const services::DemoPreparationService::TopicDefinition& topic) const;
    bool isUk() const;

    std::shared_ptr<services::DemoPreparationService> m_catalog;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<services::IQuestionTrainingService> m_flashcards;

    QString m_uiLanguage{QStringLiteral("en")};
    QString m_direction{QStringLiteral("frontend")};
    QString m_topicId;
    bool m_savedOnly{false};
    QVariantList m_topics;
    QVariantList m_sections;
};

} // namespace devdialogue::viewmodels
