#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "services/AchievementService.hpp"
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

public:
    StudyPlanViewModel(
        std::shared_ptr<services::StudyPlanService> studyPlanService,
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~StudyPlanViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QVariantList items() const { return m_items; }
    int totalCount() const { return m_totalCount; }
    int completedCount() const { return m_completedCount; }
    int progressPercent() const { return m_progressPercent; }
    QString preferredDirection() const { return m_preferredDirection; }
    QString errorMessage() const { return m_errorMessage; }

    Q_INVOKABLE bool addFromPreparationTopic(const QVariantMap& topicMap, const QString& direction);
    Q_INVOKABLE bool containsTopic(const QString& topicId) const;
    Q_INVOKABLE bool addManualTopic(const QString& title, const QString& url, const QString& direction);
    Q_INVOKABLE void toggleCompleted(const QString& id);
    Q_INVOKABLE void removeItem(const QString& id);
    Q_INVOKABLE void clearError();

signals:
    void uiLanguageChanged();
    void planChanged();
    void errorMessageChanged();

private:
    void rebuild();
    void setErrorMessage(const QString& message);
    bool isUk() const;

    std::shared_ptr<services::StudyPlanService> m_service;
    std::shared_ptr<services::AchievementService> m_achievementService;

    QString m_uiLanguage{QStringLiteral("en")};
    QVariantList m_items;
    int m_totalCount{0};
    int m_completedCount{0};
    int m_progressPercent{0};
    QString m_preferredDirection{QStringLiteral("frontend")};
    QString m_errorMessage;
};

} // namespace devdialogue::viewmodels
