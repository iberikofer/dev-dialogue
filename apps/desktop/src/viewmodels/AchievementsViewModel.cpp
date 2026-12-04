#include "viewmodels/AchievementsViewModel.hpp"

#include <QDate>
#include <QVariantMap>

namespace devdialogue::viewmodels {

AchievementsViewModel::AchievementsViewModel(
    std::shared_ptr<services::AchievementService> achievementService,
    QObject* parent
)
    : QObject(parent), m_service(std::move(achievementService)) {
    if (m_service) {
        connect(m_service.get(), &services::AchievementService::achievementsChanged,
                this, &AchievementsViewModel::rebuild);
        connect(m_service.get(), &services::AchievementService::achievementUnlocked,
                this, [this](const QString&, const QString& titleEn, const QString& titleUk,
                             const QString&, const QString&) {
                    const QString message = isUk()
                        ? QStringLiteral("Досягнення розблоковано: %1").arg(titleUk)
                        : QStringLiteral("Achievement unlocked: %1").arg(titleEn);
                    emit achievementUnlockedToast(message);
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
        m_unlockedCount = 0;
        m_totalCount = 0;
        m_completionPercent = 0;
        emit achievementsChanged();
        return;
    }

    const bool uk = isUk();
    const auto entries = m_service->entries();
    QVariantList list;
    list.reserve(entries.size());

    for (const auto& entry : entries) {
        QVariantMap map;
        map[QStringLiteral("id")] = entry.def.id;
        map[QStringLiteral("title")] = uk ? entry.def.titleUk : entry.def.titleEn;
        map[QStringLiteral("description")] = uk ? entry.def.descriptionUk : entry.def.descriptionEn;
        map[QStringLiteral("iconName")] = entry.def.iconName;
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
    }

    m_achievements = list;
    m_unlockedCount = m_service->unlockedCount();
    m_totalCount = m_service->totalCount();
    m_completionPercent = (m_totalCount > 0) ? (m_unlockedCount * 100) / m_totalCount : 0;
    emit achievementsChanged();
}

} // namespace devdialogue::viewmodels
