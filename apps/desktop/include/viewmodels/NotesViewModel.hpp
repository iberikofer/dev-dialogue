#pragma once

#include <QObject>
#include <QString>
#include <memory>

#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

// The user's own notes to topics and questions. A note belongs to a kind
// ("topic" or "question") and an id (topic id or flashcard id), so the same
// note shows up wherever that topic or question appears.
class NotesViewModel : public QObject {
    Q_OBJECT
    // Changes whenever any note changes; bind to it to re-read noteText().
    Q_PROPERTY(int revision READ revision NOTIFY notesChanged)

public:
    explicit NotesViewModel(std::shared_ptr<services::LocalStore> store, QObject* parent = nullptr);

    int revision() const { return m_revision; }

    Q_INVOKABLE QString noteText(const QString& kind, const QString& id) const;
    // "04.12.2026  18:02" of the last change, or empty.
    Q_INVOKABLE QString noteDateText(const QString& kind, const QString& id) const;
    // Saves the note; blank text deletes it. False for an unknown kind or empty id.
    Q_INVOKABLE bool saveNote(const QString& kind, const QString& id, const QString& text);
    Q_INVOKABLE void deleteNote(const QString& kind, const QString& id);

    static QString keyFor(const QString& kind, const QString& id);

signals:
    void notesChanged();

private:
    std::shared_ptr<services::LocalStore> m_store;
    int m_revision{0};
};

} // namespace devdialogue::viewmodels
