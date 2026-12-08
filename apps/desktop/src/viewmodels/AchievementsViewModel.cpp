#include "viewmodels/AchievementsViewModel.hpp"

#include <QDate>
#include <QVariantMap>

namespace devdialogue::viewmodels {

namespace {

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
                    emit achievementUnlockedBanner(banner);
                });
    }
    rebuild();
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

void AchievementsViewModel::rebuild() {
    if (!m_service) {
        m_achievements.clear();
        m_unlockedAchievements.clear();
        m_unlockedCount = 0;
        m_totalCount = 0;
        m_completionPercent = 0;
        emit achievementsChanged();
        return;
    }

    const bool uk = isUk();
    const auto entries = m_service->entries();
    QVariantList list;
    QVariantList unlockedList;
    list.reserve(entries.size());

    for (const auto& entry : entries) {
        const auto vis = visualForId(entry.def.id);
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
    emit achievementsChanged();
}

} // namespace devdialogue::viewmodels
