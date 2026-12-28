#include <gtest/gtest.h>

#include <QSet>
#include <QString>
#include <QTemporaryDir>
#include <QVariantMap>
#include <memory>
#include <ostream>

#include "services/DemoPreparationService.hpp"
#include "services/LocalQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"
#include "viewmodels/LibraryViewModel.hpp"

using namespace devdialogue;
using namespace devdialogue::services;
using namespace devdialogue::viewmodels;

namespace {

inline void PrintTo(const QString& text, std::ostream* out) {
    *out << '"' << text.toStdString() << '"';
}

class LibraryTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(m_dir.isValid()); }

    std::shared_ptr<LocalStore> openStore() const {
        return std::make_shared<LocalStore>(m_dir.filePath(QStringLiteral("state.json")));
    }
    std::unique_ptr<LibraryViewModel> openLibrary() const {
        return std::make_unique<LibraryViewModel>(std::make_shared<DemoPreparationService>(), openStore());
    }

    static QVariantMap section(const LibraryViewModel& vm, const QString& topicId) {
        for (const QVariant& entry : vm.sections()) {
            if (entry.toMap().value(QStringLiteral("topicId")) == topicId) {
                return entry.toMap();
            }
        }
        return {};
    }
    static QVariantMap firstLink(const QVariantMap& section) {
        return section.value(QStringLiteral("links")).toList().value(0).toMap();
    }

    QTemporaryDir m_dir;
};

} // namespace

TEST_F(LibraryTest, ShowsEveryTopicOfTheDirectionWithLinks) {
    auto library = openLibrary();
    EXPECT_EQ(library->direction(), QStringLiteral("frontend"));
    EXPECT_TRUE(library->topicId().isEmpty());
    ASSERT_FALSE(library->topics().isEmpty());
    EXPECT_EQ(library->sections().size(), library->topics().size());

    for (const QVariant& entry : library->sections()) {
        const QVariantMap map = entry.toMap();
        EXPECT_FALSE(map.value(QStringLiteral("title")).toString().isEmpty());
        const QVariantList links = map.value(QStringLiteral("links")).toList();
        ASSERT_FALSE(links.isEmpty()) << map.value(QStringLiteral("topicId")).toString().toStdString();
        for (const QVariant& link : links) {
            EXPECT_TRUE(link.toMap().value(QStringLiteral("url")).toString().startsWith(QStringLiteral("https://")));
            EXPECT_FALSE(library->isBookmarked(link.toMap().value(QStringLiteral("url")).toString()));
        }
    }
}

TEST_F(LibraryTest, LinksComeFromThePreparationCatalog) {
    DemoPreparationService catalog;
    auto library = openLibrary();
    for (const QString& direction : LibraryViewModel::directions()) {
        library->setDirection(direction);
        const auto topics = catalog.getDefinitionsForDirection(direction);
        ASSERT_EQ(library->sections().size(), topics.size()) << direction.toStdString();
        for (const auto& topic : topics) {
            EXPECT_EQ(firstLink(section(*library, topic.id)).value(QStringLiteral("url")).toString(),
                      topic.materialsEn.first().url);
        }
    }
}

TEST_F(LibraryTest, FlashcardLinksJoinTheTopicWithoutRepeats) {
    const auto cards = std::make_shared<LocalQuestionTrainingService>();
    LibraryViewModel library(std::make_shared<DemoPreparationService>(), openStore(), cards);
    library.setUiLanguage(QStringLiteral("uk"));

    for (const QString& direction : LibraryViewModel::directions()) {
        library.setDirection(direction);
        for (const QVariant& entry : library.sections()) {
            const QVariantMap map = entry.toMap();
            QStringList urls;
            for (const QVariant& link : map.value(QStringLiteral("links")).toList()) {
                urls << link.toMap().value(QStringLiteral("url")).toString();
                EXPECT_FALSE(link.toMap().value(QStringLiteral("title")).toString().isEmpty());
            }
            const std::string topicId = map.value(QStringLiteral("topicId")).toString().toStdString();
            EXPECT_EQ(QSet<QString>(urls.cbegin(), urls.cend()).size(), urls.size()) << topicId;
            for (const auto& card : cards->cardsFor(QString(), map.value(QStringLiteral("topicId")).toString())) {
                EXPECT_TRUE(urls.contains(card.resourceUrl)) << topicId;
            }
        }
    }

    // The topic's own material stays first; a flashcard link can be saved too.
    library.setDirection(QStringLiteral("frontend"));
    const QVariantList links = section(library, QStringLiteral("fe-react-core")).value(QStringLiteral("links")).toList();
    ASSERT_GT(links.size(), 1);
    EXPECT_EQ(links.first().toMap().value(QStringLiteral("url")).toString(), QStringLiteral("https://react.dev/learn"));
    library.toggleBookmark(links.last().toMap().value(QStringLiteral("url")).toString());
    library.setSavedOnly(true);
    ASSERT_EQ(library.sections().size(), 1);
}

TEST_F(LibraryTest, SavedLinkSharedByTopicsShowsOnce) {
    LibraryViewModel library(std::make_shared<DemoPreparationService>(), openStore(),
                             std::make_shared<LocalQuestionTrainingService>());
    // Flashcards of both React and state management point here.
    library.toggleBookmark(QStringLiteral("https://react.dev/learn/sharing-state-between-components"));
    library.setSavedOnly(true);
    EXPECT_EQ(library.sections().size(), library.bookmarkCount());
}

TEST_F(LibraryTest, StoreChangesDoNotRebuildAnUnchangedPage) {
    const auto store = openStore();
    LibraryViewModel library(std::make_shared<DemoPreparationService>(), store);
    int rebuilt = 0;
    int bookmarks = 0;
    QObject::connect(&library, &LibraryViewModel::contentChanged, [&rebuilt]() { ++rebuilt; });
    QObject::connect(&library, &LibraryViewModel::bookmarksChanged, [&bookmarks]() { ++bookmarks; });

    // A rebuilt page would drop a note that is still being typed.
    library.toggleBookmark(QStringLiteral("https://react.dev/learn"));
    store->setNote(QStringLiteral("topic:fe-js-ts"), QStringLiteral("closures"), QStringLiteral("2026-12-28T10:00:00Z"));
    EXPECT_EQ(rebuilt, 0);
    EXPECT_GE(bookmarks, 1);

    library.setSavedOnly(true);
    EXPECT_EQ(rebuilt, 1);
}

TEST_F(LibraryTest, AnotherProfileStartsWithAFreshPage) {
    const auto store = openStore();
    LibraryViewModel library(std::make_shared<DemoPreparationService>(), store);
    const auto topicCount = library.sections().size();
    QVector<qsizetype> shown;
    QObject::connect(&library, &LibraryViewModel::contentChanged, [&]() { shown.append(library.sections().size()); });

    // The page empties first: this closes the editors, so that a note one user
    // was typing cannot be saved to the next user's profile.
    store->setProfileKey(QStringLiteral("someone-else"));
    EXPECT_EQ(shown, (QVector<qsizetype>{0, topicCount}));
}

TEST_F(LibraryTest, TopicFilterAndDirectionChange) {
    auto library = openLibrary();
    library->setTopicId(QStringLiteral("fe-react-core"));
    ASSERT_EQ(library->sections().size(), 1);
    EXPECT_EQ(library->sections().first().toMap().value(QStringLiteral("topicId")).toString(),
              QStringLiteral("fe-react-core"));

    library->setDirection(QStringLiteral("Backend"));
    EXPECT_EQ(library->direction(), QStringLiteral("backend"));
    EXPECT_TRUE(library->topicId().isEmpty());
    EXPECT_GT(library->sections().size(), 1);
    EXPECT_FALSE(section(*library, QStringLiteral("be-sql-db")).isEmpty());

    library->setDirection(QStringLiteral("marketing"));
    EXPECT_EQ(library->direction(), QStringLiteral("backend"));
}

TEST_F(LibraryTest, TitlesFollowTheLanguage) {
    auto library = openLibrary();
    library->setUiLanguage(QStringLiteral("uk"));
    const QVariantMap react = section(*library, QStringLiteral("fe-react-core"));
    EXPECT_EQ(react.value(QStringLiteral("title")).toString(),
              QStringLiteral("React: хуки, стан та життєвий цикл компонентів"));
    EXPECT_EQ(firstLink(react).value(QStringLiteral("title")).toString(), QStringLiteral("Офіційний посібник React"));
}

TEST_F(LibraryTest, BookmarkToggleAndSavedView) {
    auto library = openLibrary();
    const QString reactUrl = firstLink(section(*library, QStringLiteral("fe-react-core"))).value(QStringLiteral("url")).toString();
    library->toggleBookmark(reactUrl);
    EXPECT_EQ(library->bookmarkCount(), 1);
    EXPECT_TRUE(library->isBookmarked(reactUrl));

    library->setDirection(QStringLiteral("backend"));
    const QString sqlUrl = firstLink(section(*library, QStringLiteral("be-sql-db"))).value(QStringLiteral("url")).toString();
    library->toggleBookmark(sqlUrl);

    // The saved view lists bookmarks of every direction, whatever is selected.
    library->setSavedOnly(true);
    ASSERT_EQ(library->sections().size(), 2);
    EXPECT_FALSE(section(*library, QStringLiteral("fe-react-core")).isEmpty());
    EXPECT_FALSE(section(*library, QStringLiteral("be-sql-db")).isEmpty());
    EXPECT_EQ(section(*library, QStringLiteral("be-sql-db")).value(QStringLiteral("directionTitle")).toString(),
              QStringLiteral("Backend"));

    library->toggleBookmark(reactUrl);
    EXPECT_EQ(library->bookmarkCount(), 1);
    ASSERT_EQ(library->sections().size(), 1);

    library->toggleBookmark(sqlUrl);
    EXPECT_TRUE(library->sections().isEmpty());
}

TEST_F(LibraryTest, BookmarksSurviveRestart) {
    QString url;
    {
        auto library = openLibrary();
        url = firstLink(section(*library, QStringLiteral("fe-js-ts"))).value(QStringLiteral("url")).toString();
        library->toggleBookmark(url);
    }
    auto reopened = openLibrary();
    EXPECT_EQ(reopened->bookmarkCount(), 1);
    EXPECT_TRUE(reopened->isBookmarked(firstLink(section(*reopened, QStringLiteral("fe-js-ts"))).value(QStringLiteral("url")).toString()));
    EXPECT_TRUE(openStore()->isBookmarked(url));
}

TEST_F(LibraryTest, StoreIgnoresEmptyAndRepeatedBookmarks) {
    auto store = openStore();
    int changes = 0;
    QObject::connect(store.get(), &LocalStore::storeChanged, [&changes]() { ++changes; });
    store->setBookmarked(QString(), true);
    store->setBookmarked(QStringLiteral("https://react.dev/learn"), true);
    store->setBookmarked(QStringLiteral("https://react.dev/learn"), true);
    store->setBookmarked(QStringLiteral("https://example.com"), false);
    EXPECT_EQ(changes, 1);
    EXPECT_EQ(openStore()->bookmarkedUrls().size(), 1);
}
