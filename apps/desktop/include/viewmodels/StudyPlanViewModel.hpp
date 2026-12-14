#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "network/ApiClient.hpp"
#include "services/AchievementService.hpp"
#include "services/LocalStore.hpp"
#include "services/StudyPlanService.hpp"

namespace devdialogue::viewmodels {

class StudyPlanViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY planChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY planChanged)
    Q_PROPERTY(int completedCount READ completedCount NOTIFY planChanged)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY planChanged)
    Q_PROPERTY(QString preferredDirection READ preferredDirection NOTIFY planChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

    // Unified Study Plan Hub blocks
    Q_PROPERTY(QVariantList studyPlans READ studyPlans NOTIFY studyPlansChanged)
    Q_PROPERTY(int studyPlansCount READ studyPlansCount NOTIFY studyPlansChanged)
    Q_PROPERTY(QString selectedPlanId READ selectedPlanId WRITE setSelectedPlanId NOTIFY selectedPlanChanged)
    Q_PROPERTY(QVariantMap selectedPlan READ selectedPlan NOTIFY selectedPlanChanged)
    Q_PROPERTY(bool creatingPlan READ creatingPlan WRITE setCreatingPlan NOTIFY creatingPlanChanged)
    Q_PROPERTY(QVariantList chatMessages READ chatMessages NOTIFY chatMessagesChanged)
    Q_PROPERTY(bool chatBusy READ chatBusy NOTIFY chatBusyChanged)
    Q_PROPERTY(QString lastEditedId READ lastEditedId NOTIFY lastEditedIdChanged)

public:
    StudyPlanViewModel(
        std::shared_ptr<services::StudyPlanService> studyPlanService,
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~StudyPlanViewModel() override = default;

    void setLocalStore(std::shared_ptr<services::LocalStore> store);
    void setApiClient(std::shared_ptr<network::ApiClient> apiClient);

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QVariantList items() const { return m_items; }
    int totalCount() const { return m_totalCount; }
    int completedCount() const { return m_completedCount; }
    int progressPercent() const { return m_progressPercent; }
    QString preferredDirection() const { return m_preferredDirection; }
    QString errorMessage() const { return m_errorMessage; }

    QVariantList studyPlans() const { return m_studyPlans; }
    int studyPlansCount() const { return static_cast<int>(m_studyPlans.size()); }
    QString selectedPlanId() const { return m_selectedPlanId; }
    void setSelectedPlanId(const QString& planId);
    QVariantMap selectedPlan() const { return m_selectedPlan; }
    bool creatingPlan() const { return m_creatingPlan; }
    void setCreatingPlan(bool creating);
    QVariantList chatMessages() const { return m_chatMessages; }
    bool chatBusy() const { return m_chatBusy; }
    QString lastEditedId() const { return m_lastEditedId; }

    Q_INVOKABLE bool addFromPreparationTopic(const QVariantMap& topicMap, const QString& direction);
    Q_INVOKABLE bool containsTopic(const QString& topicId) const;
    Q_INVOKABLE bool addManualTopic(const QString& title, const QString& url, const QString& direction);
    Q_INVOKABLE void toggleCompleted(const QString& id);
    Q_INVOKABLE void removeItem(const QString& id);
    Q_INVOKABLE void clearError();

    // Study Plan Hub block actions
    Q_INVOKABLE void openCreatePlan();
    Q_INVOKABLE void closeCreatePlan();
    Q_INVOKABLE void selectPlan(const QString& planId);
    Q_INVOKABLE void updatePlanMeta(const QString& planId, const QString& title, const QString& description);
    Q_INVOKABLE void togglePlanTopicCompleted(const QString& planId, const QString& topicId);
    Q_INVOKABLE bool addManualTopicToPlan(const QString& planId, const QString& title, const QString& url);
    Q_INVOKABLE void removePlanTopic(const QString& planId, const QString& topicId);
    Q_INVOKABLE void deleteStudyPlan(const QString& planId);
    Q_INVOKABLE void updatePlanNotes(const QString& planId, const QString& notes);
    Q_INVOKABLE void toggleGapPinned(const QString& planId, const QString& questionId);
    Q_INVOKABLE void setAllGapsPinned(const QString& planId, bool pinned);
    Q_INVOKABLE void markGapAsKnown(const QString& planId, const QString& questionId);
    Q_INVOKABLE void markSessionCompleted(const QString& planId, const QString& sessionId);
    Q_INVOKABLE void markInterviewCompleted(const QString& planId);
    Q_INVOKABLE QString buildInterviewPrompt(const QString& planId) const;
    Q_INVOKABLE void sendChatMessage(const QString& text);
    Q_INVOKABLE QString exportPlanMarkdown(const QString& planId) const;
    Q_INVOKABLE QString exportPlanPdf(const QString& planId) const;
    Q_INVOKABLE QString exportPlanCardPng(const QString& planId, const QString& questionId) const;
    Q_INVOKABLE QString exportPlanCardPdf(const QString& planId, const QString& questionId) const;

signals:
    void uiLanguageChanged();
    void planChanged();
    void errorMessageChanged();
    void studyPlansChanged();
    void selectedPlanChanged();
    void creatingPlanChanged();
    void chatMessagesChanged();
    void chatBusyChanged();
    void lastEditedIdChanged();

private:
    void rebuild();
    void rebuildStudyPlans();
    void resetChatForSelectedPlan();
    int computePlanProgress(const models::StudyPlanBlock& p) const;
    void setErrorMessage(const QString& message);
    bool isUk() const;

    std::shared_ptr<services::StudyPlanService> m_service;
    std::shared_ptr<services::AchievementService> m_achievementService;
    std::shared_ptr<services::LocalStore> m_store;
    std::shared_ptr<network::ApiClient> m_apiClient;

    QString m_uiLanguage{QStringLiteral("en")};
    QVariantList m_items;
    int m_totalCount{0};
    int m_completedCount{0};
    int m_progressPercent{0};
    QString m_preferredDirection{QStringLiteral("frontend")};
    QString m_errorMessage;

    QVariantList m_studyPlans;
    QString m_selectedPlanId;
    QVariantMap m_selectedPlan;
    bool m_creatingPlan{false};
    QVariantList m_chatMessages;
    bool m_chatBusy{false};
    QString m_lastEditedId;
};

} // namespace devdialogue::viewmodels
