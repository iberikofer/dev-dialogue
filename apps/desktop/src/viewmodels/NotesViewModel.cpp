#include "viewmodels/NotesViewModel.hpp"

#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::viewmodels {

NotesViewModel::NotesViewModel(std::shared_ptr<services::LocalStore> store, QObject* parent)
    : QObject(parent), m_store(std::move(store)) {
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::storeChanged, this, [this]() {
            ++m_revision;
            emit notesChanged();
        });
    }
}

QString NotesViewModel::keyFor(const QString& kind, const QString& id) {
    const QString cleanId = id.trimmed();
    if (cleanId.isEmpty() || (kind != QLatin1String("topic") && kind != QLatin1String("question"))) {
        return QString();
    }
    return kind + QLatin1Char(':') + cleanId;
}

QString NotesViewModel::noteText(const QString& kind, const QString& id) const {
    const QString key = keyFor(kind, id);
    return m_store && !key.isEmpty() ? m_store->note(key).text : QString();
}

QString NotesViewModel::noteDateText(const QString& kind, const QString& id) const {
    const QString key = keyFor(kind, id);
    if (!m_store || key.isEmpty()) {
        return QString();
    }
    const QString iso = m_store->note(key).updatedAtIso;
    return iso.isEmpty() ? QString() : support::formatDateTime(iso.toStdString());
}

bool NotesViewModel::saveNote(const QString& kind, const QString& id, const QString& text) {
    const QString key = keyFor(kind, id);
    if (!m_store || key.isEmpty()) {
        return false;
    }
    m_store->setNote(key, text.trimmed(), QString::fromStdString(support::nowIso()));
    return true;
}

void NotesViewModel::deleteNote(const QString& kind, const QString& id) {
    const QString key = keyFor(kind, id);
    if (m_store && !key.isEmpty()) {
        m_store->removeNote(key);
    }
}

} // namespace devdialogue::viewmodels
