#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "services/AchievementService.hpp"

namespace devdialogue::viewmodels {

class AchievementsViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QVariantList achievements READ achievements NOTIFY achievementsChanged)
    Q_PROPERTY(QVariantList unlockedAchievements READ unlockedAchievements NOTIFY achievementsChanged)
    Q_PROPERTY(int unlockedCount READ unlockedCount NOTIFY achievementsChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY achievementsChanged)
    Q_PROPERTY(int completionPercent READ completionPercent NOTIFY achievementsChanged)

public:
    explicit AchievementsViewModel(
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~AchievementsViewModel() override = default;

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QVariantList achievements() const { return m_achievements; }
    QVariantList unlockedAchievements() const { return m_unlockedAchievements; }
    int unlockedCount() const { return m_unlockedCount; }
    int totalCount() const { return m_totalCount; }
    int completionPercent() const { return m_completionPercent; }

    Q_INVOKABLE void recordTabVisited(const QString& tabKey);

signals:
    void uiLanguageChanged();
    void achievementsChanged();
    void achievementUnlockedToast(const QString& message);
    void achievementUnlockedBanner(const QVariantMap& achievement);

private:
    void rebuild();
    bool isUk() const;

    std::shared_ptr<services::AchievementService> m_service;
    QString m_uiLanguage{QStringLiteral("en")};
    QVariantList m_achievements;
    QVariantList m_unlockedAchievements;
    int m_unlockedCount{0};
    int m_totalCount{0};
    int m_completionPercent{0};
};

} // namespace devdialogue::viewmodels
