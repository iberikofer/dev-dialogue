#include "viewmodels/AchievementsViewModel.hpp"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QVariantMap>

#include "network/NetworkEndpoints.hpp"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace devdialogue::viewmodels {

namespace {

#ifdef Q_OS_WIN
QString extractBundledSound(const QString& fileName) {
    const QString qrcPath = QStringLiteral(":/DevDialogue/App/resources/sounds/") + fileName;
    QFile src(qrcPath);
    if (!src.exists()) {
        return QString();
    }
    const QString dirPath = QDir::tempPath() + QStringLiteral("/devdialogue_sounds");
    QDir().mkpath(dirPath);
    const QString outPath = dirPath + QLatin1Char('/') + fileName;

    const QFileInfo srcInfo(qrcPath);
    const QFileInfo dstInfo(outPath);
    if (!dstInfo.exists() || dstInfo.size() != srcInfo.size()) {
        if (!src.open(QIODevice::ReadOnly)) {
            return QString();
        }
        const QByteArray data = src.readAll();
        src.close();
        QFile dst(outPath);
        if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return QString();
        }
        dst.write(data);
        dst.close();
    }
    return QDir::toNativeSeparators(outPath);
}

bool openMp3Alias(const QString& alias, const QString& nativePath) {
    if (nativePath.isEmpty()) {
        return false;
    }
    const QString openCmd = QStringLiteral("open \"%1\" type mpegvideo alias %2").arg(nativePath, alias);
    return mciSendStringW(reinterpret_cast<LPCWSTR>(openCmd.utf16()), nullptr, 0, nullptr) == 0;
}

void playMp3Alias(const QString& alias, const QString& nativePath) {
    if (nativePath.isEmpty()) {
        return;
    }
    // Fast path: reuse pre-opened handle for zero-latency playback!
    const QString playCmd = QStringLiteral("play %1 from 0").arg(alias);
    if (mciSendStringW(reinterpret_cast<LPCWSTR>(playCmd.utf16()), nullptr, 0, nullptr) == 0) {
        return;
    }
    if (openMp3Alias(alias, nativePath)) {
        mciSendStringW(reinterpret_cast<LPCWSTR>(playCmd.utf16()), nullptr, 0, nullptr);
    }
}

void stopMp3Alias(const QString& alias) {
    const QString stopCmd = QStringLiteral("stop %1").arg(alias);
    mciSendStringW(reinterpret_cast<LPCWSTR>(stopCmd.utf16()), nullptr, 0, nullptr);
}

void closeMp3Alias(const QString& alias) {
    const QString closeCmd = QStringLiteral("close %1").arg(alias);
    mciSendStringW(reinterpret_cast<LPCWSTR>(closeCmd.utf16()), nullptr, 0, nullptr);
}
#endif

struct AchievementVisual {
    const char* shape;
    const char* primary;
    const char* secondary;
};

AchievementVisual visualForId(const QString& id) {
    if (id == QLatin1String("explorer"))           return {"compass", "#38bdf8", "#818cf8"};
    if (id == QLatin1String("first_card"))         return {"bolt",    "#fbbf24", "#f97316"};
    if (id == QLatin1String("ten_cards"))          return {"flame",   "#fb7185", "#f59e0b"};
    if (id == QLatin1String("deck_master"))        return {"gem",     "#2dd4bf", "#06b6d4"};
    if (id == QLatin1String("polymath"))           return {"star",    "#c084fc", "#60a5fa"};
    if (id == QLatin1String("prep_analyzer"))      return {"book",    "#34d399", "#3b82f6"};
    if (id == QLatin1String("plan_builder"))       return {"shield",  "#60a5fa", "#a78bfa"};
    if (id == QLatin1String("plan_finisher"))      return {"medal",   "#f472b6", "#fbbf24"};
    if (id == QLatin1String("daily_habit"))        return {"star",    "#4ade80", "#10b981"};
    if (id == QLatin1String("streak_3"))           return {"flame",   "#facc15", "#ef4444"};
    if (id == QLatin1String("first_interview"))    return {"trophy",  "#38bdf8", "#22d3ee"};
    if (id == QLatin1String("interview_veteran"))  return {"crown",   "#fbbf24", "#ec4899"};
    if (id == QLatin1String("high_scorer"))        return {"gem",     "#a855f7", "#38bdf8"};
    if (id == QLatin1String("track_challenger"))   return {"shield",  "#fb923c", "#f43f5e"};
    return {"trophy", "#fbbf24", "#38bdf8"};
}

// Curated fallback difficulty points matching apps/api/Controllers/AchievementsController.cs
int fallbackPointsForId(const QString& id) {
    if (id == QLatin1String("interview_veteran") || id == QLatin1String("high_scorer"))
        return 50;
    if (id == QLatin1String("deck_master") || id == QLatin1String("polymath")
        || id == QLatin1String("plan_finisher") || id == QLatin1String("streak_3")
        || id == QLatin1String("track_challenger"))
        return 35;
    if (id == QLatin1String("ten_cards") || id == QLatin1String("plan_builder")
        || id == QLatin1String("first_interview"))
        return 20;
    return 10;
}

QString tierForPoints(int pts) {
    if (pts >= 50) return QStringLiteral("epic");
    if (pts >= 35) return QStringLiteral("rare");
    if (pts >= 20) return QStringLiteral("uncommon");
    return QStringLiteral("common");
}

} // namespace

AchievementsViewModel::AchievementsViewModel(
    std::shared_ptr<services::AchievementService> achievementService,
    QObject* parent
)
    : QObject(parent), m_service(std::move(achievementService)) {
    if (m_service) {
        connect(m_service.get(), &services::AchievementService::achievementsChanged,
                this, &AchievementsViewModel::rebuild);
        connect(m_service.get(), &services::AchievementService::achievementUnlocked,
                this, [this](const QString& id, const QString& titleEn, const QString& titleUk,
                             const QString& descEn, const QString& descUk) {
                    const QString message = isUk()
                        ? QStringLiteral("Досягнення розблоковано: %1").arg(titleUk)
                        : QStringLiteral("Achievement unlocked: %1").arg(titleEn);
                    emit achievementUnlockedToast(message);

                    const auto vis = visualForId(id);
                    const int pts = m_rarityPoints.contains(id) ? m_rarityPoints.value(id) : fallbackPointsForId(id);
                    const QString tier = m_rarityTiers.contains(id) ? m_rarityTiers.value(id) : tierForPoints(pts);
                    QVariantMap banner;
                    banner[QStringLiteral("id")] = id;
                    banner[QStringLiteral("title")] = isUk() ? titleUk : titleEn;
                    banner[QStringLiteral("description")] = isUk() ? descUk : descEn;
                    banner[QStringLiteral("shape")] = QString::fromLatin1(vis.shape);
                    banner[QStringLiteral("accentPrimary")] = QString::fromLatin1(vis.primary);
                    banner[QStringLiteral("accentSecondary")] = QString::fromLatin1(vis.secondary);
                    banner[QStringLiteral("unlocked")] = true;
                    banner[QStringLiteral("unlockedDateText")] = QDate::currentDate().toString(QStringLiteral("dd.MM.yyyy"));
                    banner[QStringLiteral("currentCount")] = 1;
                    banner[QStringLiteral("targetCount")] = 1;
                    banner[QStringLiteral("hasRarityData")] = (m_totalActiveUsers > 0 && m_rarityPercentages.contains(id));
                    banner[QStringLiteral("rarityPercent")] = m_rarityPercentages.value(id, -1.0);
                    banner[QStringLiteral("rarityPoints")] = pts;
                    banner[QStringLiteral("rarityTier")] = tier;
                    emit achievementUnlockedBanner(banner);

                    syncAndRefreshStats();
                });
    }
    rebuild();
}

void AchievementsViewModel::setCloudDependencies(
    std::shared_ptr<network::ApiClient> apiClient,
    std::shared_ptr<services::AuthService> authService,
    std::shared_ptr<services::LocalStore> store
) {
    m_apiClient = std::move(apiClient);
    m_authService = std::move(authService);
    m_store = std::move(store);

    if (m_store && !m_store->cachedAchievementStatsJson().isEmpty()) {
        applyStatsJson(m_store->cachedAchievementStatsJson().toUtf8(), false);
    }

    if (m_authService) {
        connect(m_authService.get(), &services::AuthService::userChanged, this, [this]() {
            syncAndRefreshStats();
        });
    }
    if (m_store) {
        connect(m_store.get(), &services::LocalStore::profileChanged, this, [this]() {
            if (!m_store->cachedAchievementStatsJson().isEmpty()) {
                applyStatsJson(m_store->cachedAchievementStatsJson().toUtf8(), false);
            }
            rebuild();
        });
    }
}

void AchievementsViewModel::applyStatsJson(const QByteArray& jsonBytes, bool persistToCache) {
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    m_totalActiveUsers = obj.value(QStringLiteral("totalActiveUsers")).toInt(0);
    m_maxAchievementPoints = std::max(1, obj.value(QStringLiteral("maxPossiblePoints")).toInt(350));

    m_rarityPercentages.clear();
    const QJsonObject pcts = obj.value(QStringLiteral("percentages")).toObject();
    for (auto it = pcts.begin(); it != pcts.end(); ++it) {
        m_rarityPercentages.insert(it.key().toLower(), it.value().toDouble(0.0));
    }

    m_rarityPoints.clear();
    const QJsonObject pts = obj.value(QStringLiteral("points")).toObject();
    for (auto it = pts.begin(); it != pts.end(); ++it) {
        m_rarityPoints.insert(it.key().toLower(), it.value().toInt(10));
    }

    m_rarityTiers.clear();
    const QJsonObject tiers = obj.value(QStringLiteral("tiers")).toObject();
    for (auto it = tiers.begin(); it != tiers.end(); ++it) {
        m_rarityTiers.insert(it.key().toLower(), it.value().toString(QStringLiteral("common")));
    }

    m_rarityHolders.clear();
    const QJsonArray itemsArr = obj.value(QStringLiteral("items")).toArray();
    for (const auto& itemVal : itemsArr) {
        if (!itemVal.isObject()) continue;
        const QJsonObject itemObj = itemVal.toObject();
        const QString idKey = itemObj.value(QStringLiteral("id")).toString().toLower();
        if (idKey.isEmpty()) continue;

        QVariantList holdersList;
        const QJsonArray holdersArr = itemObj.value(QStringLiteral("holders")).toArray();
        for (const auto& hVal : holdersArr) {
            if (!hVal.isObject()) continue;
            const QJsonObject hObj = hVal.toObject();
            const QString nick = hObj.value(QStringLiteral("nickname")).toString().trimmed();
            if (nick.isEmpty()) continue;
            const QString rawDate = hObj.value(QStringLiteral("unlockedAt")).toString();
            const QDate parsed = QDate::fromString(rawDate.left(10), Qt::ISODate);
            const QString dateText = parsed.isValid()
                ? parsed.toString(QStringLiteral("dd.MM.yyyy"))
                : rawDate;
            holdersList.append(QVariantMap{
                {QStringLiteral("nickname"), nick},
                {QStringLiteral("dateText"), dateText}
            });
        }
        m_rarityHolders.insert(idKey, holdersList);
    }

    if (persistToCache && m_store) {
        m_store->setCachedAchievementStatsJson(QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
    }
    rebuild();
}

void AchievementsViewModel::syncAndRefreshStats() {
    if (!m_apiClient || m_syncInFlight) {
        return;
    }

    QPointer<AchievementsViewModel> guard(this);
    const bool hasCloud = m_authService && m_authService->hasCloudSession();

    if (hasCloud && m_store) {
        QJsonArray unlockedIds;
        QJsonObject unlockedDates;
        const auto unlockedMap = m_store->unlockedAchievements();
        for (auto it = unlockedMap.cbegin(); it != unlockedMap.cend(); ++it) {
            unlockedIds.append(it.key());
            if (!it.value().isEmpty()) {
                unlockedDates.insert(it.key(), it.value());
            }
        }

        const auto& daily = m_store->dailyState();
        QJsonObject payload;
        payload.insert(QStringLiteral("unlockedIds"), unlockedIds);
        payload.insert(QStringLiteral("unlockedDates"), unlockedDates);
        payload.insert(QStringLiteral("currentStreak"), daily.streakCount);
        payload.insert(QStringLiteral("bestStreak"), daily.bestStreak);
        payload.insert(QStringLiteral("totalQuizAnswers"), static_cast<int>(daily.historyDates.size()));
        if (!daily.lastAnsweredDate.isEmpty()) {
            payload.insert(QStringLiteral("lastAnsweredDate"), daily.lastAnsweredDate);
        }

        m_syncInFlight = true;
        m_apiClient->sendCloudSilentWithBody(
            network::endpoints::api::AchievementsSync,
            "POST",
            QJsonDocument(payload).toJson(QJsonDocument::Compact),
            true,
            [guard](bool ok, int, const QByteArray& body) {
                if (!guard) return;
                guard->m_syncInFlight = false;
                if (ok && !body.isEmpty()) {
                    guard->applyStatsJson(body, true);
                }
            });
    } else {
        m_syncInFlight = true;
        m_apiClient->sendCloudSilentWithBody(
            network::endpoints::api::AchievementsStats,
            "GET",
            QByteArray(),
            false,
            [guard](bool ok, int, const QByteArray& body) {
                if (!guard) return;
                guard->m_syncInFlight = false;
                if (ok && !body.isEmpty()) {
                    guard->applyStatsJson(body, true);
                }
            });
    }
}

bool AchievementsViewModel::isUk() const {
    return m_uiLanguage.trimmed().toLower() == QStringLiteral("uk");
}

void AchievementsViewModel::setUiLanguage(const QString& language) {
    if (m_uiLanguage == language) {
        return;
    }
    m_uiLanguage = language;
    emit uiLanguageChanged();
    rebuild();
}

void AchievementsViewModel::recordTabVisited(const QString& tabKey) {
    if (m_service) {
        m_service->recordEvent(QStringLiteral("tab_visited"), {{QStringLiteral("tab"), tabKey}});
    }
}

AchievementsViewModel::~AchievementsViewModel() {
#ifdef Q_OS_WIN
    closeMp3Alias(QStringLiteral("devdlg_ach_load"));
    closeMp3Alias(QStringLiteral("devdlg_ach_pop"));
#endif
}

void AchievementsViewModel::warmUpSounds() {
#ifdef Q_OS_WIN
    const QString loadPath = extractBundledSound(QStringLiteral("achievement-loading.mp3"));
    const QString popPath = extractBundledSound(QStringLiteral("confetti-pop.mp3"));
    // Keep both MCI handles pre-opened so loading & confetti pop start with zero open latency!
    openMp3Alias(QStringLiteral("devdlg_ach_load"), loadPath);
    openMp3Alias(QStringLiteral("devdlg_ach_pop"), popPath);
#endif
}

void AchievementsViewModel::playLoadingSound() {
#ifdef Q_OS_WIN
    m_soundPlaying = true;
    playMp3Alias(QStringLiteral("devdlg_ach_load"),
                 extractBundledSound(QStringLiteral("achievement-loading.mp3")));
#endif
}

void AchievementsViewModel::playConfettiPopSound() {
#ifdef Q_OS_WIN
    m_soundPlaying = true;
    playMp3Alias(QStringLiteral("devdlg_ach_pop"),
                 extractBundledSound(QStringLiteral("confetti-pop.mp3")));
#endif
}

void AchievementsViewModel::stopSounds() {
#ifdef Q_OS_WIN
    if (!m_soundPlaying) {
        return;
    }
    m_soundPlaying = false;
    stopMp3Alias(QStringLiteral("devdlg_ach_load"));
    stopMp3Alias(QStringLiteral("devdlg_ach_pop"));
#endif
}

void AchievementsViewModel::rebuild() {
    if (!m_service) {
        m_achievements.clear();
        m_unlockedAchievements.clear();
        m_unlockedCount = 0;
        m_totalCount = 0;
        m_completionPercent = 0;
        m_totalAchievementPoints = 0;
        emit achievementsChanged();
        return;
    }

    const bool uk = isUk();
    const auto entries = m_service->entries();
    QVariantList list;
    QVariantList unlockedList;
    list.reserve(entries.size());

    int earnedPoints = 0;
    int possiblePoints = 0;

    for (const auto& entry : entries) {
        const auto vis = visualForId(entry.def.id);
        const QString idKey = entry.def.id.toLower();
        const bool hasRarity = (m_totalActiveUsers > 0 && m_rarityPercentages.contains(idKey));
        const int pts = m_rarityPoints.contains(idKey)
                            ? m_rarityPoints.value(idKey)
                            : fallbackPointsForId(idKey);
        const QString tier = m_rarityTiers.contains(idKey)
                                 ? m_rarityTiers.value(idKey)
                                 : tierForPoints(pts);
        possiblePoints += pts;
        if (entry.unlocked) {
            earnedPoints += pts;
        }

        QVariantMap map;
        map[QStringLiteral("id")] = entry.def.id;
        map[QStringLiteral("title")] = uk ? entry.def.titleUk : entry.def.titleEn;
        map[QStringLiteral("description")] = uk ? entry.def.descriptionUk : entry.def.descriptionEn;
        map[QStringLiteral("iconName")] = entry.def.iconName;
        map[QStringLiteral("shape")] = QString::fromLatin1(vis.shape);
        map[QStringLiteral("accentPrimary")] = QString::fromLatin1(vis.primary);
        map[QStringLiteral("accentSecondary")] = QString::fromLatin1(vis.secondary);
        map[QStringLiteral("unlocked")] = entry.unlocked;
        map[QStringLiteral("currentCount")] = entry.currentCount;
        map[QStringLiteral("targetCount")] = entry.def.targetCount;
        map[QStringLiteral("hasRarityData")] = hasRarity;
        map[QStringLiteral("rarityPercent")] = hasRarity ? m_rarityPercentages.value(idKey) : -1.0;
        map[QStringLiteral("rarityPoints")] = pts;
        map[QStringLiteral("rarityTier")] = tier;
        const QVariantList holders = m_rarityHolders.value(idKey);
        map[QStringLiteral("holders")] = holders;
        map[QStringLiteral("holdersCount")] = static_cast<int>(holders.size());

        QString dateDisplay;
        if (entry.unlocked && !entry.unlockedDate.isEmpty()) {
            const QDate parsed = QDate::fromString(entry.unlockedDate, Qt::ISODate);
            dateDisplay = parsed.isValid()
                              ? parsed.toString(QStringLiteral("dd.MM.yyyy"))
                              : entry.unlockedDate;
        }
        map[QStringLiteral("unlockedDateText")] = dateDisplay;
        list.append(map);
        if (entry.unlocked) {
            unlockedList.append(map);
        }
    }

    m_achievements = list;
    m_unlockedAchievements = unlockedList;
    m_unlockedCount = m_service->unlockedCount();
    m_totalCount = m_service->totalCount();
    m_completionPercent = (m_totalCount > 0) ? (m_unlockedCount * 100) / m_totalCount : 0;
    m_totalAchievementPoints = earnedPoints;
    m_maxAchievementPoints = std::max(1, possiblePoints);
    emit achievementsChanged();
}

} // namespace devdialogue::viewmodels
