#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <memory>

#include "models/TrainingModels.hpp"
#include "network/ApiClient.hpp"
#include "services/AchievementService.hpp"
#include "services/IQuestionTrainingService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class TrainingViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString direction READ direction WRITE setDirection NOTIFY filterChanged)
    Q_PROPERTY(QString topicId READ topicId WRITE setTopicId NOTIFY filterChanged)
    Q_PROPERTY(QString level READ level WRITE setLevel NOTIFY filterChanged)
    Q_PROPERTY(QString questionKind READ questionKind WRITE setQuestionKind NOTIFY filterChanged)
    Q_PROPERTY(int sessionLimit READ sessionLimit WRITE setSessionLimit NOTIFY filterChanged)
    Q_PROPERTY(QString folderFilterMode READ folderFilterMode WRITE setFolderFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QStringList selectedFolderIds READ selectedFolderIds NOTIFY filterChanged)

    Q_PROPERTY(QStringList directions READ directions CONSTANT)
    Q_PROPERTY(QVariantList availableTopics READ availableTopics NOTIFY topicsChanged)
    Q_PROPERTY(int deckTotalCount READ deckTotalCount NOTIFY deckStatsChanged)
    Q_PROPERTY(int deckKnownCount READ deckKnownCount NOTIFY deckStatsChanged)
    Q_PROPERTY(int sessionPlannedCount READ sessionPlannedCount NOTIFY deckStatsChanged)

    // Global bank & 3D vault stats
    Q_PROPERTY(int totalBankCount READ totalBankCount NOTIFY vaultChanged)
    Q_PROPERTY(int customBankCount READ customBankCount NOTIFY vaultChanged)
    Q_PROPERTY(int knownBankCount READ knownBankCount NOTIFY vaultChanged)
    Q_PROPERTY(int reviewBankCount READ reviewBankCount NOTIFY vaultChanged)
    Q_PROPERTY(int unseenBankCount READ unseenBankCount NOTIFY vaultChanged)
    Q_PROPERTY(QVariantList systemBoxes READ systemBoxes NOTIFY vaultChanged)
    Q_PROPERTY(QVariantList stackBoxes READ stackBoxes NOTIFY vaultChanged)
    Q_PROPERTY(QVariantList customFolders READ customFolders NOTIFY vaultChanged)

    // AI generation state
    Q_PROPERTY(bool isGeneratingCards READ isGeneratingCards NOTIFY generationChanged)
    Q_PROPERTY(QString generationError READ generationError NOTIFY generationChanged)
    Q_PROPERTY(QVariantList generatedDraftCards READ generatedDraftCards NOTIFY generationChanged)
    Q_PROPERTY(bool isTransformingCase READ isTransformingCase NOTIFY sessionChanged)

    Q_PROPERTY(bool sessionActive READ sessionActive NOTIFY sessionChanged)
    Q_PROPERTY(bool sessionCompleted READ sessionCompleted NOTIFY sessionChanged)
    Q_PROPERTY(bool answerRevealed READ answerRevealed NOTIFY sessionChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY sessionChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY sessionChanged)
    Q_PROPERTY(int knownInSessionCount READ knownInSessionCount NOTIFY sessionChanged)
    Q_PROPERTY(int reviewInSessionCount READ reviewInSessionCount NOTIFY sessionChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY sessionChanged)
    Q_PROPERTY(int hardCardsCount READ hardCardsCount NOTIFY sessionChanged)
    Q_PROPERTY(QVariantMap currentCard READ currentCard NOTIFY sessionChanged)
    Q_PROPERTY(QVariantList reviewMaterials READ reviewMaterials NOTIFY sessionChanged)

public:
    TrainingViewModel(
        std::shared_ptr<services::IQuestionTrainingService> trainingService,
        std::shared_ptr<services::LocalStore> store,
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~TrainingViewModel() override = default;

    void setApiClient(std::shared_ptr<network::ApiClient> apiClient) { m_apiClient = std::move(apiClient); }

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QString direction() const { return m_direction; }
    void setDirection(const QString& direction);

    QString topicId() const { return m_topicId; }
    void setTopicId(const QString& topicId);

    QString level() const { return m_level; }
    void setLevel(const QString& level);

    QString questionKind() const { return m_questionKind; }
    void setQuestionKind(const QString& kind);

    int sessionLimit() const { return m_sessionLimit; }
    void setSessionLimit(int limit);

    QString folderFilterMode() const { return m_folderFilterMode; }
    void setFolderFilterMode(const QString& mode);

    QStringList selectedFolderIds() const { return m_selectedFolderIds; }

    QStringList directions() const;
    QVariantList availableTopics() const { return m_availableTopics; }
    int deckTotalCount() const { return m_deckTotalCount; }
    int deckKnownCount() const { return m_deckKnownCount; }
    int sessionPlannedCount() const;

    int totalBankCount() const { return m_totalBankCount; }
    int customBankCount() const { return m_customBankCount; }
    int knownBankCount() const { return m_knownBankCount; }
    int reviewBankCount() const { return m_reviewBankCount; }
    int unseenBankCount() const { return m_unseenBankCount; }
    QVariantList systemBoxes() const { return m_systemBoxes; }
    QVariantList stackBoxes() const { return m_stackBoxes; }
    QVariantList customFolders() const { return m_customFolders; }

    bool isGeneratingCards() const { return m_isGeneratingCards; }
    QString generationError() const { return m_generationError; }
    QVariantList generatedDraftCards() const { return m_generatedDraftCards; }
    bool isTransformingCase() const { return m_isTransformingCase; }

    bool sessionActive() const { return m_sessionActive; }
    bool sessionCompleted() const { return m_sessionCompleted; }
    bool answerRevealed() const { return m_answerRevealed; }
    int currentIndex() const { return m_currentIndex; }
    int totalCount() const { return static_cast<int>(m_sessionCards.size()); }
    int knownInSessionCount() const;
    int reviewInSessionCount() const;
    bool canGoBack() const { return m_sessionActive && !m_sessionCompleted && m_currentIndex > 0; }
    int hardCardsCount() const { return reviewInSessionCount(); }
    QVariantMap currentCard() const;
    QVariantList reviewMaterials() const;

    Q_INVOKABLE void startSession();
    Q_INVOKABLE void startSessionForBox(const QString& boxId);
    Q_INVOKABLE void startSessionForFolder(const QString& folderId);
    Q_INVOKABLE void retryHardCards();
    Q_INVOKABLE void revealAnswer();
    Q_INVOKABLE void toggleFlip();
    Q_INVOKABLE void markKnown();
    Q_INVOKABLE void markForReview();
    Q_INVOKABLE void previousCard();
    Q_INVOKABLE void exitSession();
    Q_INVOKABLE void resetKnownForCurrentDeck();

    // Folders & 3D Vault helpers
    Q_INVOKABLE void toggleSelectedFolder(const QString& folderId);
    Q_INVOKABLE QVariantList cardsForBox(const QString& boxId) const;
    Q_INVOKABLE QVariantList allCatalogCards(const QString& directionFilter,
                                             const QString& levelFilter,
                                             const QString& statusFilter,
                                             const QString& searchText) const;
    Q_INVOKABLE bool createFolder(const QString& name, const QString& color, const QString& description = QString());
    Q_INVOKABLE void deleteFolder(const QString& folderId);
    Q_INVOKABLE void toggleCardInFolder(const QString& cardId, const QString& folderId);
    Q_INVOKABLE void setCardStatusDirect(const QString& cardId, const QString& status);
    Q_INVOKABLE void saveCardNote(const QString& cardId, const QString& text);
    Q_INVOKABLE void deleteCustomCard(const QString& cardId);
    Q_INVOKABLE QString exportCardPng(const QString& cardId) const;
    Q_INVOKABLE QString exportCardPdf(const QString& cardId) const;

    // AI generation
    Q_INVOKABLE void generateAiCards(const QString& direction,
                                     const QString& level,
                                     const QString& topic,
                                     const QString& kind,
                                     int count);
    Q_INVOKABLE int saveGeneratedDraftCards(const QVariantList& selectedIndexes, const QString& folderId = QString());
    Q_INVOKABLE void clearGeneratedDraft();

signals:
    void uiLanguageChanged();
    void filterChanged();
    void topicsChanged();
    void deckStatsChanged();
    void vaultChanged();
    void generationChanged();
    void sessionChanged();

private:
    QVector<models::FlashcardItem> combinedAllCards() const;
    QVector<models::FlashcardItem> matchingCardsForFilters() const;
    QVector<models::FlashcardItem> rawCardsForBox(const QString& boxId) const;
    QVariantMap cardToVariant(const models::FlashcardItem& card) const;
    void rebuildTopics();
    void updateDeckStats();
    void rebuildVault();
    void startWithCards(QVector<models::FlashcardItem> cards);
    void maybeTransformCurrentCardToCase();
    void applyDecision(bool known);
    bool isUk() const;

    std::shared_ptr<services::IQuestionTrainingService> m_trainingService;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<services::AchievementService> m_achievementService;
    std::shared_ptr<network::ApiClient> m_apiClient;

    QString m_uiLanguage{QStringLiteral("en")};
    QString m_direction{QStringLiteral("frontend")};
    QString m_topicId;
    QString m_level{QStringLiteral("all")};
    QString m_questionKind{QStringLiteral("any")};
    int m_sessionLimit{0};
    QString m_folderFilterMode{QStringLiteral("all")};
    QStringList m_selectedFolderIds;

    QVariantList m_availableTopics;
    int m_deckTotalCount{0};
    int m_deckKnownCount{0};

    int m_totalBankCount{0};
    int m_customBankCount{0};
    int m_knownBankCount{0};
    int m_reviewBankCount{0};
    int m_unseenBankCount{0};
    QVariantList m_systemBoxes;
    QVariantList m_stackBoxes;
    QVariantList m_customFolders;

    bool m_isGeneratingCards{false};
    QString m_generationError;
    QVector<models::FlashcardItem> m_draftItems;
    QVariantList m_generatedDraftCards;
    bool m_isTransformingCase{false};
    uint64_t m_caseRequestId{0};

    bool m_sessionActive{false};
    bool m_sessionCompleted{false};
    bool m_answerRevealed{false};
    int m_currentIndex{0};
    quint64 m_sessionSeedCounter{0};

    QVector<models::FlashcardItem> m_sessionCards;
    QHash<QString, bool> m_sessionDecisions; // card id -> known (true) / review (false)
};

} // namespace devdialogue::viewmodels
