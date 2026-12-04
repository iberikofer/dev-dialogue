#include <gtest/gtest.h>

#include <QFile>
#include <QString>
#include <QTemporaryDir>
#include <memory>
#include <ostream>

#include "services/LocalStore.hpp"
#include "viewmodels/NotesViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::services;
using namespace devdialogue::viewmodels;

namespace {

inline void PrintTo(const QString& text, std::ostream* out) {
    *out << '"' << text.toStdString() << '"';
}

class NotesTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(m_dir.isValid()); }

    QString path() const { return m_dir.filePath(QStringLiteral("state.json")); }
    std::shared_ptr<LocalStore> openStore() const { return std::make_shared<LocalStore>(path()); }

    QTemporaryDir m_dir;
};

const QString Topic = QStringLiteral("topic");
const QString Question = QStringLiteral("question");

} // namespace

TEST_F(NotesTest, NoteIsSavedAndSurvivesRestart) {
    {
        NotesViewModel notes(openStore());
        EXPECT_TRUE(notes.noteText(Topic, QStringLiteral("fe-react-core")).isEmpty());
        EXPECT_TRUE(notes.saveNote(Topic, QStringLiteral("fe-react-core"), QStringLiteral("  Re-read the hooks rules.\n")));
        EXPECT_EQ(notes.noteText(Topic, QStringLiteral("fe-react-core")), QStringLiteral("Re-read the hooks rules."));
        EXPECT_FALSE(notes.noteDateText(Topic, QStringLiteral("fe-react-core")).isEmpty());
    }
    NotesViewModel reopened(openStore());
    EXPECT_EQ(reopened.noteText(Topic, QStringLiteral("fe-react-core")), QStringLiteral("Re-read the hooks rules."));
}

TEST_F(NotesTest, EditReplacesAndDeleteRemoves) {
    NotesViewModel notes(openStore());
    notes.saveNote(Question, QStringLiteral("fe-01"), QStringLiteral("first"));
    notes.saveNote(Question, QStringLiteral("fe-01"), QStringLiteral("Багаторядкова\nнотатка"));
    EXPECT_EQ(notes.noteText(Question, QStringLiteral("fe-01")), QStringLiteral("Багаторядкова\nнотатка"));
    EXPECT_EQ(NotesViewModel(openStore()).noteText(Question, QStringLiteral("fe-01")),
              QStringLiteral("Багаторядкова\nнотатка"));

    notes.deleteNote(Question, QStringLiteral("fe-01"));
    EXPECT_TRUE(notes.noteText(Question, QStringLiteral("fe-01")).isEmpty());
    EXPECT_TRUE(openStore()->notes().isEmpty());
}

TEST_F(NotesTest, BlankTextDeletesTheNote) {
    NotesViewModel notes(openStore());
    notes.saveNote(Topic, QStringLiteral("be-sql-db"), QStringLiteral("indexes"));
    EXPECT_TRUE(notes.saveNote(Topic, QStringLiteral("be-sql-db"), QStringLiteral(" \n\t ")));
    EXPECT_TRUE(notes.noteText(Topic, QStringLiteral("be-sql-db")).isEmpty());
    EXPECT_TRUE(openStore()->notes().isEmpty());
}

TEST_F(NotesTest, TopicAndQuestionNotesAreSeparate) {
    NotesViewModel notes(openStore());
    notes.saveNote(Topic, QStringLiteral("x"), QStringLiteral("topic note"));
    notes.saveNote(Question, QStringLiteral("x"), QStringLiteral("question note"));
    EXPECT_EQ(notes.noteText(Topic, QStringLiteral("x")), QStringLiteral("topic note"));
    EXPECT_EQ(notes.noteText(Question, QStringLiteral("x")), QStringLiteral("question note"));
    notes.deleteNote(Topic, QStringLiteral("x"));
    EXPECT_EQ(notes.noteText(Question, QStringLiteral("x")), QStringLiteral("question note"));
}

TEST_F(NotesTest, UnknownKindOrEmptyIdIsRejected) {
    NotesViewModel notes(openStore());
    EXPECT_FALSE(notes.saveNote(QStringLiteral("card"), QStringLiteral("fe-01"), QStringLiteral("text")));
    EXPECT_FALSE(notes.saveNote(Topic, QStringLiteral("  "), QStringLiteral("text")));
    EXPECT_TRUE(openStore()->notes().isEmpty());
    EXPECT_FALSE(QFile::exists(path()));
}

TEST_F(NotesTest, ChangesAreAnnounced) {
    NotesViewModel notes(openStore());
    int changes = 0;
    QObject::connect(&notes, &NotesViewModel::notesChanged, [&changes]() { ++changes; });
    const int before = notes.revision();
    notes.saveNote(Topic, QStringLiteral("a"), QStringLiteral("one"));
    notes.saveNote(Topic, QStringLiteral("a"), QStringLiteral("one"));  // same text: no change
    notes.deleteNote(Topic, QStringLiteral("a"));
    notes.deleteNote(Topic, QStringLiteral("a"));  // already gone
    EXPECT_EQ(changes, 2);
    EXPECT_EQ(notes.revision(), before + 2);
}

TEST_F(NotesTest, BrokenNoteEntriesAreSkipped) {
    QFile file(path());
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(R"({"schemaVersion": 1, "notes": {
        "topic:a": {"text": "kept", "updatedAt": "2026-12-04T10:00:00Z"},
        "topic:b": {"text": "   "},
        "topic:c": "not an object",
        "topic:d": {"updatedAt": "2026-12-04T10:00:00Z"}
    }})");
    file.close();

    auto store = openStore();
    ASSERT_EQ(store->notes().size(), 1);
    EXPECT_EQ(store->note(QStringLiteral("topic:a")).text, QStringLiteral("kept"));
    EXPECT_EQ(store->note(QStringLiteral("topic:a")).updatedAtIso, QStringLiteral("2026-12-04T10:00:00Z"));
}
