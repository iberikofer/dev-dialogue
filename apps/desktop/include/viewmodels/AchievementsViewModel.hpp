#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "network/ApiClient.hpp"
#include "services/AchievementService.hpp"
#include "services/AuthService.hpp"
#include "services/LocalStore.hpp"

namespace devdialogue::viewmodels {

class AchievementsViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QVariantList achievements READ achievements NOTIFY achievementsChanged)
    Q_PROPERTY(QVariantList unlockedAchievements READ unlockedAchievements NOTIFY achievementsChanged)
    Q_PROPERTY(int unlockedCount READ unlockedCount NOTIFY achievementsChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY achievementsChanged)
    Q_PROPERTY(int completionPercent READ completionPercent NOTIFY achievementsChanged)
    Q_PROPERTY(int totalActiveUsers READ totalActiveUsers NOTIFY achievementsChanged)
    Q_PROPERTY(int totalAchievementPoints READ totalAchievementPoints NOTIFY achievementsChanged)
    Q_PROPERTY(int maxAchievementPoints READ maxAchievementPoints NOTIFY achievementsChanged)

public:
    explicit AchievementsViewModel(
        std::shared_ptr<services::AchievementService> achievementService,
        QObject* parent = nullptr
    );
    ~AchievementsViewModel() override;

    void setCloudDependencies(
        std::shared_ptr<network::ApiClient> apiClient,
        std::shared_ptr<services::AuthService> authService,
        std::shared_ptr<services::LocalStore> store
    );

    QString uiLanguage() const { return m_uiLanguage; }
    void setUiLanguage(const QString& language);

    QVariantList achievements() const { return m_achievements; }
    QVariantList unlockedAchievements() const { return m_unlockedAchievements; }
    int unlockedCount() const { return m_unlockedCount; }
    int totalCount() const { return m_totalCount; }
    int completionPercent() const { return m_completionPercent; }
    int totalActiveUsers() const { return m_totalActiveUsers; }
    int totalAchievementPoints() const { return m_totalAchievementPoints; }
    int maxAchievementPoints() const { return m_maxAchievementPoints; }

    Q_INVOKABLE void recordTabVisited(const QString& tabKey);
    Q_INVOKABLE void syncAndRefreshStats();
    Q_INVOKABLE void warmUpSounds();
    Q_INVOKABLE void playLoadingSound();
    Q_INVOKABLE void playConfettiPopSound();
    Q_INVOKABLE void stopSounds();

signals:
    void uiLanguageChanged();
    void achievementsChanged();
    void achievementUnlockedToast(const QString& message);
    void achievementUnlockedBanner(const QVariantMap& achievement);

private:
    void applyStatsJson(const QByteArray& jsonBytes, bool persistToCache);
    void rebuild();
    bool isUk() const;

    std::shared_ptr<services::AchievementService> m_service;
    std::shared_ptr<network::ApiClient> m_apiClient;
    std::shared_ptr<services::AuthService> m_authService;
    std::shared_ptr<services::LocalStore> m_store;

    QString m_uiLanguage{QStringLiteral("en")};
    QVariantList m_achievements;
    QVariantList m_unlockedAchievements;
    int m_unlockedCount{0};
    int m_totalCount{0};
    int m_completionPercent{0};

    int m_totalActiveUsers{0};
    int m_totalAchievementPoints{0};
    int m_maxAchievementPoints{350};
    QHash<QString, double> m_rarityPercentages;
    QHash<QString, int> m_rarityPoints;
    QHash<QString, QString> m_rarityTiers;
    QHash<QString, QVariantList> m_rarityHolders;
    bool m_syncInFlight{false};
    bool m_soundPlaying{false};
};

} // namespace devdialogue::viewmodels
