pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Leaderboard screen section: 4-tab switcher (Overall / Interviews / Streaks / Achievements).
// On the Achievements tab, renders the full wide 2-column catalog of all achievements
// with live "% of users have" rarity and a hover list of who unlocked each badge and when.
ColumnLayout {
    id: root

    property bool activeSection: false
    signal openSignInRequested()

    readonly property bool cloudReady: authVM.onlineMode && (authVM.hasCloudSession || authVM.isMockUser)
    readonly property bool animationsRunning: visible && activeSection
    readonly property string mode: leaderboardVM.mode
    readonly property bool isAchievementsMode: mode === "achievements"
    readonly property bool showInterviewFilters: mode === "overall" || mode === "interviews"

    function formatDays(n) {
        const v = Math.abs(Math.floor(n || 0))
        if (settingsVM.uiLanguage !== "uk") {
            return v + (v === 1 ? " day" : " days")
        }
        const mod100 = v % 100
        const mod10 = v % 10
        if (mod100 >= 11 && mod100 <= 14) return v + " днів"
        if (mod10 === 1) return v + " день"
        if (mod10 >= 2 && mod10 <= 4) return v + " дня"
        return v + " днів"
    }

    function formatPrimaryScore(entry) {
        if (!entry) return "0"
        if (root.mode === "streaks") {
            return root.formatDays(entry.bestStreak || 0)
        }
        const val = (root.mode === "interviews")
            ? Number(entry.averageScore || 0)
            : Number(entry.primaryScore || entry.averageScore || 0)
        return val.toFixed(1)
    }

    function primaryNumericValue(entry) {
        if (!entry) return 0
        if (root.mode === "streaks") return Number(entry.bestStreak || 0)
        if (root.mode === "interviews") return Number(entry.averageScore || 0)
        return Number(entry.primaryScore || entry.averageScore || 0)
    }

    function entrySubtitle(entry) {
        if (!entry) return ""
        const runs = entry.completedInterviews || 0
        const ach = entry.achievementsCount || 0
        const totalAch = leaderboardVM.totalAchievements || 14
        const bestStr = entry.bestStreak || 0
        const curStr = entry.currentStreak || 0
        const ans = entry.quizTotalAnswers || 0

        if (root.mode === "streaks") {
            return I18n.t("Поточна: %1 · Відповідей: %2", "Current: %1 · Answers: %2")
                .arg(root.formatDays(curStr)).arg(ans)
        }
        if (root.mode === "overall") {
            return I18n.t("%1 інтерв'ю пройдено · серія %4 · %2/%3 досягнень", "%1 interviews passed · streak %4 · %2/%3 achievements")
                .arg(runs).arg(ach).arg(totalAch).arg(root.formatDays(bestStr))
        }
        return I18n.t("Пройдено співбесід: %1 · Найкращий: %2", "Passed interviews: %1 · Best: %2")
            .arg(runs).arg(entry.bestScore || 0)
    }

    function entryBadgeText(entry) {
        if (!entry) return ""
        if (root.mode === "streaks") {
            return I18n.t("Серія %1", "Streak %1").arg(entry.bestStreak || 0)
        }
        if (root.mode === "overall") {
            const totalAch = leaderboardVM.totalAchievements || 14
            return (entry.completedInterviews || 0) > 0
                ? I18n.t("Макс %1", "Best %1").arg(entry.bestScore || 0)
                : ((entry.achievementsCount || 0) + "/" + totalAch)
        }
        return I18n.t("Макс %1", "Best %1").arg(entry.bestScore || 0)
    }

    function modeDescription() {
        switch (root.mode) {
        case "interviews":
            return I18n.t("Рейтинг за середнім балом пройдених співбесід (50%+).",
                          "Ranked by average score of passed interviews (50%+).")
        case "streaks":
            return I18n.t("Рейтинг за найдовшою серією співбесід та щоденного квізу.",
                          "Ranked by longest interview & Daily Quiz streak.")
        case "achievements":
            return I18n.t("Усі досягнення спільноти: наводь курсор на відсоток, щоб побачити хто й коли отримав кожне.",
                          "All community achievements: hover over the percentage to see who unlocked each one and when.")
        default:
            return I18n.t("Загальний рейтинг: 70% бал співбесід + 30% рідкість досягнень.",
                          "Combined score: 70% interview average + 30% achievement rarity.")
        }
    }

    function emptyMessage() {
        switch (root.mode) {
        case "streaks":
            return I18n.t("Поки що немає учасників із серіями у щоденному квізі (потрібна увімкнена участь у профілі).",
                          "No participants with Daily Quiz streaks yet (requires leaderboard opt-in in Profile).")
        case "overall":
            return I18n.t("Поки що немає учасників за вибраними фільтрами (пройдіть співбесіду або відкрийте досягнення й увімкніть участь у профілі).",
                          "No participants match the current filters yet (complete an interview or unlock a badge and opt in via Profile).")
        default:
            return I18n.t("Поки що немає учасників за вибраними фільтрами (потрібно мінімум %1 завершена співбесіда та увімкнена участь у профілі).",
                          "No participants match the current filters yet (requires at least %1 completed interview and opt-in enabled in Profile).")
                .arg(leaderboardVM.minCompletedInterviews)
        }
    }

    function holdersTooltipText(model) {
        if (!model || model.hasRarityData !== true) {
            return I18n.t("Відсоток користувачів з'явиться після синхронізації з сервером.",
                          "User rarity % will appear once synced with the server.")
        }
        const pct = Number(model.rarityPercent || 0).toFixed(1)
        const holders = model.holders || []
        if (holders.length === 0) {
            return I18n.t("Є у %1% активних користувачів.\nПоки немає відкритих профілів з цим досягненням.",
                          "%1% of active users have this achievement.\nNo public profiles unlocked it yet.").arg(pct)
        }
        const lines = holders.slice(0, 15).map(h => "• " + h.nickname + " — " + h.dateText)
        const extra = holders.length > 15
            ? ("\n" + I18n.t("…та ще %1", "…and %1 more").arg(holders.length - 15))
            : ""
        return I18n.t("Є у %1% активних користувачів:\n", "%1% of active users have this achievement:\n").arg(pct)
            + lines.join("\n") + extra
    }

    Layout.fillWidth: true
    Layout.maximumWidth: root.isAchievementsMode ? 1060 : 860
    spacing: 16

    // Refresh stats & rankings automatically when tab becomes visible.
    onActiveSectionChanged: {
        if (activeSection) {
            achievementsVM.syncAndRefreshStats()
            if (cloudReady && !isAchievementsMode) {
                leaderboardVM.refresh()
            }
        }
    }
    onModeChanged: {
        if (activeSection) {
            achievementsVM.syncAndRefreshStats()
            if (cloudReady && !isAchievementsMode) {
                leaderboardVM.refresh()
            }
        }
    }

    // ------------------------------------------------------ Always-visible Mode Tabs + Filters + Status
    DarkCard {
        Layout.fillWidth: true
        padding: 18

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Icon {
                    name: root.isAchievementsMode ? "medal" : "trophy"
                    size: 18
                    color: Theme.amber400
                }
                AppText {
                    Layout.fillWidth: true
                    text: root.isAchievementsMode
                        ? I18n.t("Досягнення", "Achievements")
                        : I18n.t("Таблиця лідерів", "Leaderboard")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                Badge {
                    visible: root.isAchievementsMode
                    tone: "amber"
                    text: I18n.t("%1 / %2 відкрито", "%1 / %2 unlocked")
                        .arg(achievementsVM.unlockedCount)
                        .arg(achievementsVM.totalCount)
                    fontSize: Typography.tiny
                }
                Badge {
                    visible: !root.isAchievementsMode && root.cloudReady && leaderboardVM.totalCount > 0
                    tone: "neutral"
                    text: I18n.t("%1 учасників", "%1 participants").arg(leaderboardVM.totalCount)
                    fontSize: Typography.tiny
                }
                TactileButton {
                    visible: root.isAchievementsMode
                    variant: "secondary"
                    iconLeft: "chevron-left"
                    iconSize: 13
                    text: I18n.t("Мої досягнення", "My achievements")
                    fontSize: Typography.xs
                    implicitHeight: 32
                    onClicked: {
                        if (typeof rootWindow !== "undefined")
                            rootWindow.openProfileTab(4)
                    }
                }
                TactileButton {
                    visible: root.cloudReady || root.isAchievementsMode
                    variant: "secondary"
                    iconLeft: "refresh-cw"
                    iconSize: 13
                    text: I18n.t("Оновити", "Refresh")
                    fontSize: Typography.xs
                    implicitHeight: 32
                    busy: !root.isAchievementsMode && leaderboardVM.isRefreshing
                    enabled: root.isAchievementsMode || !leaderboardVM.isRefreshing
                    onClicked: {
                        achievementsVM.syncAndRefreshStats()
                        if (!root.isAchievementsMode && root.cloudReady) {
                            leaderboardVM.refresh()
                        }
                        if (typeof toast !== "undefined") {
                            toast.show(I18n.t("Оновлюємо дані…", "Refreshing…"), "info")
                        }
                    }
                }
            }

            // Requested tab order: Overall — Interviews — Streaks — Achievements
            SegmentedControl {
                Layout.fillWidth: true
                glassActive: true
                model: [
                    { value: "overall",      label: I18n.t("Загальний", "Overall") },
                    { value: "interviews",   label: I18n.t("Співбесіди", "Interviews") },
                    { value: "streaks",      label: I18n.t("Серії", "Streaks") },
                    { value: "achievements", label: I18n.t("Досягнення", "Achievements") }
                ]
                currentValue: leaderboardVM.mode
                onActivated: (value) => leaderboardVM.mode = value
            }

            AppText {
                Layout.fillWidth: true
                text: root.modeDescription()
                color: Theme.zinc400
                font.pixelSize: Typography.tiny
                wrapMode: Text.WordWrap
            }

            RowLayout {
                visible: root.cloudReady && root.showInterviewFilters
                Layout.fillWidth: true
                spacing: 10

                SelectBox {
                    Layout.fillWidth: true
                    model: leaderboardVM.directionOptions
                    currentIndex: Math.max(0, indexOfValue(leaderboardVM.direction))
                    onActivated: (idx) => {
                        const opt = leaderboardVM.directionOptions[idx]
                        if (opt) leaderboardVM.direction = opt.value
                    }
                }

                SelectBox {
                    Layout.fillWidth: true
                    model: leaderboardVM.levelOptions
                    currentIndex: Math.max(0, indexOfValue(leaderboardVM.level))
                    onActivated: (idx) => {
                        const opt = leaderboardVM.levelOptions[idx]
                        if (opt) leaderboardVM.level = opt.value
                    }
                }

                SegmentedControl {
                    Layout.preferredWidth: 190
                    model: [
                        { value: "all", label: I18n.t("Весь час", "All time") },
                        { value: "week", label: I18n.t("Тиждень", "Week") }
                    ]
                    currentValue: leaderboardVM.period
                    onActivated: (value) => leaderboardVM.period = value
                }
            }

            AlertBox {
                visible: !root.isAchievementsMode && apiClient.isWakingUp
                Layout.fillWidth: true
                tone: "info"
                text: I18n.t("Сервер прокидається після паузи, зачекайте кілька секунд…",
                             "Server is waking up, please wait a few seconds…")
            }

            AlertBox {
                visible: !root.isAchievementsMode && leaderboardVM.errorMessage !== "" && !leaderboardVM.isLoading
                Layout.fillWidth: true
                text: leaderboardVM.errorMessage === "AUTH_REQUIRED"
                    ? I18n.t("Сесія недійсна або завершилася. Увійдіть повторно.", "Session expired. Please sign in again.")
                    : (leaderboardVM.errorMessage === "SERVER_UPDATE_REQUIRED"
                        ? I18n.t("Перегляд рейтингу у демо-режимі стане доступним після оновлення сервера.", "Read-only leaderboard preview in Demo mode will be available once the server updates.")
                        : I18n.t("Не вдалося завантажити рейтинг: %1", "Failed to load leaderboard: %1").arg(leaderboardVM.errorMessage))
            }
        }
    }

    // ====================================================== ACHIEVEMENTS TAB: Full Wide Catalog
    DarkCard {
        visible: root.isAchievementsMode
        Layout.fillWidth: true
        padding: 18

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 18

            ProgressRing {
                size: 48
                thickness: 5
                value: achievementsVM.totalCount > 0 ? achievementsVM.unlockedCount / achievementsVM.totalCount : 0
                progressColor: Theme.amber400
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Відкрито %1 із %2 досягнень", "Unlocked %1 of %2 achievements")
                            .arg(achievementsVM.unlockedCount)
                            .arg(achievementsVM.totalCount)
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    MonoText {
                        text: achievementsVM.completionPercent + "%"
                        color: Theme.amber400
                        font.weight: Typography.semibold
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: Theme.zinc800

                    Rectangle {
                        width: parent.width * (achievementsVM.completionPercent / 100.0)
                        height: parent.height
                        radius: 3
                        color: Theme.amber400
                        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }
    }

    GridLayout {
        visible: root.isAchievementsMode
        Layout.fillWidth: true
        columns: root.width >= 760 ? 2 : 1
        columnSpacing: 14
        rowSpacing: 14

        Repeater {
            model: achievementsVM.achievements

            Rectangle {
                id: badgeCard
                required property var modelData
                readonly property bool isUnlocked: modelData.unlocked === true
                readonly property color accent1: isUnlocked && modelData.accentPrimary
                    ? modelData.accentPrimary : Theme.amber400

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 112
                implicitHeight: Math.max(112, cardRow.implicitHeight + 36)
                radius: Theme.radiusLg
                clip: true
                opacity: isUnlocked ? 1.0 : 0.78
                color: cardMouse.containsMouse
                    ? Theme.alpha(Theme.zinc800, 0.85)
                    : (isUnlocked ? Qt.tint(Theme.zinc900, Theme.alpha(accent1, 0.08)) : Theme.surfaceCard)
                border.width: 1
                border.color: cardMouse.containsMouse
                    ? Theme.alpha(isUnlocked ? accent1 : Theme.blue400, 0.68)
                    : (isUnlocked ? Theme.alpha(accent1, 0.42) : Theme.borderGlass)

                Behavior on color { ColorAnimation { duration: 140 } }
                Behavior on border.color { ColorAnimation { duration: 140 } }

                Rectangle {
                    visible: badgeCard.isUnlocked
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 2
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 0.5; color: badgeCard.accent1 }
                        GradientStop { position: 1.0; color: "transparent" }
                    }
                    opacity: cardMouse.containsMouse ? 0.9 : 0.45
                }

                RowLayout {
                    id: cardRow
                    z: 2
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 18
                    spacing: 14

                    Item {
                        id: gridBadgeSlot
                        Layout.alignment: Qt.AlignVCenter
                        width: 56
                        height: 56
                        readonly property bool isPopped: rootWindow.poppedBadgeId === (badgeCard.modelData.id || "")

                        // Empty recessed dark socket left behind while the badge flies into the inspect modal
                        Rectangle {
                            anchors.centerIn: parent
                            width: 48
                            height: 48
                            radius: 24
                            visible: gridBadgeSlot.isPopped
                            color: "#0b0b0e"
                            border.width: 1.5
                            border.color: Theme.alpha(badgeCard.accent1, 0.30)

                            Rectangle {
                                anchors.centerIn: parent
                                width: 34
                                height: 34
                                radius: 17
                                color: "transparent"
                                border.width: 1
                                border.color: Qt.rgba(1, 1, 1, 0.06)
                            }
                        }

                        AchievementBadge3D {
                            id: gridBadge
                            anchors.centerIn: parent
                            visible: !gridBadgeSlot.isPopped
                            size: 54
                            scale: cardMouse.containsMouse ? 1.08 : 1.0
                            Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                            shape: badgeCard.modelData.shape || "trophy"
                            primaryColor: badgeCard.modelData.accentPrimary || "#fbbf24"
                            secondaryColor: badgeCard.modelData.accentSecondary || "#38bdf8"
                            unlocked: badgeCard.isUnlocked
                        }

                        Connections {
                            target: rootWindow
                            function onBadgeSheenTickChanged() {
                                if (rootWindow.badgeSheenId === (badgeCard.modelData.id || "")) {
                                    gridBadge.triggerReturnSheen()
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 6

                        AppText {
                            Layout.fillWidth: true
                            text: badgeCard.modelData.title || ""
                            font.pixelSize: Typography.base
                            font.weight: Typography.semibold
                            elide: Text.ElideRight
                        }

                        AppText {
                            Layout.fillWidth: true
                            text: badgeCard.modelData.description || ""
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                            lineHeight: Typography.leadingNormal
                            wrapMode: Text.WordWrap
                        }

                        Rectangle {
                            visible: !badgeCard.isUnlocked && badgeCard.modelData.targetCount > 1
                            Layout.fillWidth: true
                            implicitHeight: 4
                            radius: 2
                            color: Theme.zinc800

                            Rectangle {
                                readonly property real ratio: badgeCard.modelData.targetCount > 0
                                    ? Math.min(1.0, badgeCard.modelData.currentCount / badgeCard.modelData.targetCount)
                                    : 0.0
                                width: parent.width * ratio
                                height: parent.height
                                radius: 2
                                color: Theme.blue400
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 5

                        Rectangle {
                            visible: badgeCard.isUnlocked
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: gridDateRow.implicitWidth + 20
                            implicitHeight: Math.max(26, gridDateRow.implicitHeight + 10)
                            radius: height / 2
                            color: Theme.alpha(Theme.emerald500, 0.16)
                            border.width: 1
                            border.color: Theme.alpha(Theme.emerald400, 0.45)

                            RowLayout {
                                id: gridDateRow
                                anchors.centerIn: parent
                                spacing: 5
                                Icon {
                                    Layout.alignment: Qt.AlignVCenter
                                    name: "check"
                                    size: 11
                                    color: Theme.emerald300
                                }
                                MonoText {
                                    Layout.alignment: Qt.AlignVCenter
                                    verticalAlignment: Text.AlignVCenter
                                    text: badgeCard.modelData.unlockedDateText !== ""
                                        ? badgeCard.modelData.unlockedDateText
                                        : I18n.t("Отримано", "Unlocked")
                                    color: Theme.emerald300
                                    font.pixelSize: Typography.tiny
                                    font.weight: Typography.semibold
                                }
                            }
                        }

                        Badge {
                            visible: !badgeCard.isUnlocked
                            Layout.alignment: Qt.AlignHCenter
                            tone: "neutral"
                            text: badgeCard.modelData.currentCount + " / " + badgeCard.modelData.targetCount
                        }

                        // Rarity % pill — hover shows exactly WHO unlocked it and WHEN!
                        Item {
                            id: gridRarityItem
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: gridRarityPill.implicitWidth
                            implicitHeight: gridRarityPill.implicitHeight

                            Rectangle {
                                id: gridRarityPill
                                implicitWidth: gridRarityLabel.implicitWidth + 14
                                implicitHeight: gridRarityLabel.implicitHeight + 6
                                radius: height / 2
                                color: gridRarityMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                                border.width: gridRarityMouse.containsMouse ? 1 : 0
                                border.color: Theme.borderStrong

                                MonoText {
                                    id: gridRarityLabel
                                    anchors.centerIn: parent
                                    text: badgeCard.modelData.hasRarityData === true
                                        ? I18n.t("%1% користувачів мають", "%1% of users have")
                                            .arg(Number(badgeCard.modelData.rarityPercent || 0).toFixed(1))
                                        : I18n.t("—% користувачів мають", "—% of users have")
                                    font.pixelSize: Typography.micro
                                    color: {
                                        if (badgeCard.modelData.hasRarityData !== true) return Theme.zinc500
                                        const tier = badgeCard.modelData.rarityTier || "common"
                                        if (tier === "epic") return Theme.amber300
                                        if (tier === "rare") return "#c084fc"
                                        if (tier === "uncommon") return Theme.blue300
                                        return Theme.zinc400
                                    }
                                }
                            }

                            MouseArea {
                                id: gridRarityMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.NoButton
                                propagateComposedEvents: true
                                cursorShape: Qt.PointingHandCursor
                            }

                            AppToolTip {
                                side: "top"
                                delay: 120
                                visible: gridRarityMouse.containsMouse
                                text: root.holdersTooltipText(badgeCard.modelData)
                            }
                        }
                    }
                }

                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rootWindow.inspectAchievement(badgeCard.modelData, gridBadge)
                }
            }
        }
    }

    // ====================================================== RANKING TABS (Overall / Interviews / Streaks)
    DarkCard {
        visible: !root.isAchievementsMode && !root.cloudReady
        Layout.fillWidth: true
        padding: 20

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Icon { name: "trophy"; size: 22; color: Theme.amber400 }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                AppText {
                    text: I18n.t("Хмарна таблиця лідерів", "Cloud Leaderboard")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                AppText {
                    Layout.fillWidth: true
                    text: !authVM.onlineMode
                        ? I18n.t("Офлайн-режим: хмарний рейтинг вимкнено. Ви можете тренуватися в міні-грі нижче.",
                                 "Offline mode: cloud leaderboard is disabled. You can still play the Term Debug puzzle below.")
                        : (authVM.isMockUser
                            ? I18n.t("Демо-акаунт: хмарна таблиця лідерів потребує реального входу. Увійдіть у свій акаунт, щоб переглядати рейтинг.",
                                     "Demo account: cloud leaderboard requires a real sign-in. Sign in to view the candidate leaderboard.")
                            : I18n.t("Увійдіть у свій акаунт, щоб переглядати рейтинг кандидатів та змагатися з іншими.",
                                     "Sign in to your account to view the candidate leaderboard and compare progress."))
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            TactileButton {
                visible: authVM.onlineMode && !authVM.hasCloudSession
                variant: "primary"
                text: I18n.t("Увійти", "Sign in")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: root.openSignInRequested()
            }
        }
    }

    // Subtle info notice in Demo mode (read-only view, demo account never enters rankings/stats)
    AlertBox {
        visible: !root.isAchievementsMode && authVM.onlineMode && authVM.isMockUser
        Layout.fillWidth: true
        tone: "info"
        text: I18n.t(
            "Демо-режим: ви переглядаєте реальний рейтинг у режимі лише читання (демо-акаунт не додається в таблицю й не впливає на статистику).",
            "Demo mode: viewing the live public leaderboard in read-only mode (demo accounts are excluded from all rankings and statistics)."
        )
    }

    // Opt-in reminder banner for signed-in users without nickname/opt-in
    DarkCard {
        visible: !root.isAchievementsMode && authVM.onlineMode && authVM.hasCloudSession && (!authVM.leaderboardOptIn || authVM.userNickname === "")
        Layout.fillWidth: true
        padding: 16
        fillColor: Theme.alpha(Theme.amber500, 0.08)
        strokeColor: Theme.alpha(Theme.amber400, 0.40)

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            Icon { name: "user"; size: 18; color: Theme.amber300 }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                AppText {
                    text: I18n.t("Вас ще немає в таблиці лідерів", "You're not on the leaderboard yet")
                    font.weight: Typography.semibold
                    font.pixelSize: Typography.sm
                }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Задайте публічний нікнейм та увімкніть участь у профілі, щоб відображатися в рейтингу.",
                                 "Set a public nickname and enable participation in Profile to appear in rankings.")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            TactileButton {
                variant: "secondary"
                text: I18n.t("У профіль", "Open Profile")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: {
                    if (typeof rootWindow !== "undefined")
                        rootWindow.openProfileTab(0)
                }
            }
        }
    }

    // Pinned "My position"
    DarkCard {
        visible: !root.isAchievementsMode && root.cloudReady && leaderboardVM.hasMyEntry
        Layout.fillWidth: true
        padding: 16
        fillColor: Theme.alpha(Theme.blue500, 0.10)
        strokeColor: Theme.alpha(Theme.blue400, 0.35)

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            Badge {
                tone: "blue"
                mono: true
                text: "#" + (leaderboardVM.myEntry.rank || "-")
                fontSize: Typography.sm
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                AppText {
                    text: I18n.t("Моє місце · %1", "My position · %1").arg(leaderboardVM.myEntry.nickname || "")
                    font.weight: Typography.semibold
                }
                AppText {
                    text: root.entrySubtitle(leaderboardVM.myEntry)
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            MonoText {
                text: root.formatPrimaryScore(leaderboardVM.myEntry)
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
                color: Theme.blue400
            }
        }
    }

    // Top-3 Podium + Lightweight Sparkles
    DarkCard {
        visible: !root.isAchievementsMode && root.cloudReady && leaderboardVM.topThree.length > 0 && !leaderboardVM.isLoading
        Layout.fillWidth: true
        padding: 20

        Item {
            id: podiumContainer
            anchors.left: parent.left
            anchors.right: parent.right
            implicitHeight: podiumLayout.implicitHeight

            Canvas {
                id: sparkleCanvas
                anchors.fill: parent
                visible: root.animationsRunning
                property real phase: 0

                NumberAnimation on phase {
                    from: 0
                    to: Math.PI * 2
                    duration: 4200
                    loops: Animation.Infinite
                    running: sparkleCanvas.visible
                }
                onPhaseChanged: {
                    if (visible) requestPaint()
                }
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    const dots = 12
                    for (let i = 0; i < dots; i++) {
                        const px = (width * ((i * 37 + 19) % 100)) / 100
                        const py = (height * ((i * 53 + 11) % 100)) / 100
                        const alpha = 0.08 + 0.14 * (0.5 + 0.5 * Math.sin(phase + i * 0.9))
                        ctx.fillStyle = i % 2 === 0
                            ? "rgba(250, 204, 21, " + alpha + ")"
                            : "rgba(96, 165, 250, " + alpha + ")"
                        ctx.beginPath()
                        ctx.arc(px, py, (i % 3) + 1.5, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }
            }

            ColumnLayout {
                id: podiumLayout
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                // Row 1: Full-width #1 champion card with generous inner padding
                Rectangle {
                    id: top1Card
                    readonly property var entry: leaderboardVM.topThree.length > 0 ? leaderboardVM.topThree[0] : null
                    property real animatedVal: 0
                    visible: entry !== null
                    onEntryChanged: animatedVal = root.primaryNumericValue(entry)
                    Component.onCompleted: animatedVal = root.primaryNumericValue(entry)
                    Behavior on animatedVal {
                        NumberAnimation { duration: 650; easing.type: Easing.OutCubic }
                    }

                    Layout.fillWidth: true
                    implicitHeight: top1Col.implicitHeight + 44
                    radius: Theme.radiusLg
                    color: Theme.alpha(Theme.amber400, 0.13)
                    border.width: 1
                    border.color: Theme.alpha(Theme.amber400, 0.48)

                    ColumnLayout {
                        id: top1Col
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 22
                        anchors.rightMargin: 22
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Badge {
                                tone: "amber"
                                mono: true
                                text: "#1"
                                fontSize: Typography.sm
                            }
                            Item { Layout.fillWidth: true }
                            Icon {
                                name: root.mode === "streaks" ? "trending-up" : "trophy"
                                size: 22
                                color: Theme.amber400
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                AppText {
                                    Layout.fillWidth: true
                                    text: top1Card.entry ? (top1Card.entry.nickname || "") : ""
                                    font.pixelSize: Typography.lg
                                    font.weight: Typography.bold
                                    elide: Text.ElideRight
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: root.entrySubtitle(top1Card.entry)
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                    elide: Text.ElideRight
                                }
                            }

                            MonoText {
                                text: (root.mode === "streaks")
                                    ? root.formatDays(Math.round(top1Card.animatedVal))
                                    : top1Card.animatedVal.toFixed(1)
                                font.pixelSize: 34
                                font.weight: Typography.bold
                                color: Theme.amber400
                            }
                        }
                    }
                }

                // Row 2: #2 and #3 sharing width 50/50
                RowLayout {
                    visible: leaderboardVM.topThree.length > 1
                    Layout.fillWidth: true
                    spacing: 12

                    Repeater {
                        model: leaderboardVM.topThree.slice(1, 3)

                        Rectangle {
                            id: podiumCard
                            required property var modelData
                            required property int index

                            readonly property int rankNum: modelData.rank || (index + 2)
                            readonly property color accentColor: rankNum === 2 ? Theme.zinc300 : "#fb923c"

                            property real animatedVal: 0
                            Component.onCompleted: animatedVal = root.primaryNumericValue(modelData)
                            onModelDataChanged: animatedVal = root.primaryNumericValue(modelData)
                            Behavior on animatedVal {
                                NumberAnimation { duration: 650; easing.type: Easing.OutCubic }
                            }

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: podiumCol.implicitHeight + 28
                            radius: Theme.radiusMd
                            color: Theme.alpha(accentColor, 0.07)
                            border.width: 1
                            border.color: Theme.alpha(accentColor, 0.28)

                            ColumnLayout {
                                id: podiumCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 14
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    Badge {
                                        tone: "neutral"
                                        mono: true
                                        text: "#" + podiumCard.rankNum
                                        fontSize: Typography.xs
                                    }
                                    Item { Layout.fillWidth: true }
                                    Icon {
                                        name: root.mode === "streaks" ? "trending-up" : "trophy"
                                        size: 15
                                        color: podiumCard.accentColor
                                    }
                                }

                                AppText {
                                    Layout.fillWidth: true
                                    text: podiumCard.modelData.nickname || ""
                                    font.pixelSize: Typography.sm
                                    font.weight: Typography.semibold
                                    elide: Text.ElideRight
                                }

                                MonoText {
                                    text: (root.mode === "streaks")
                                        ? root.formatDays(Math.round(podiumCard.animatedVal))
                                        : podiumCard.animatedVal.toFixed(1)
                                    font.pixelSize: Typography.xxl
                                    font.weight: Typography.bold
                                    color: podiumCard.accentColor
                                }

                                AppText {
                                    Layout.fillWidth: true
                                    text: root.entrySubtitle(podiumCard.modelData)
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.tiny
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Loading / Empty / List + Pagination
    DarkCard {
        visible: !root.isAchievementsMode && root.cloudReady
                 && (leaderboardVM.isLoading || leaderboardVM.items.length > 0 || leaderboardVM.errorMessage === "")
        Layout.fillWidth: true
        padding: 18

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 10

            RowLayout {
                visible: leaderboardVM.isLoading
                Layout.alignment: Qt.AlignHCenter
                spacing: 10
                Spinner { size: 20; color: Theme.blue400 }
                AppText {
                    text: I18n.t("Завантаження рейтингу…", "Loading leaderboard…")
                    color: Theme.zinc400
                }
            }

            AppText {
                visible: !leaderboardVM.isLoading && leaderboardVM.items.length === 0 && leaderboardVM.errorMessage === ""
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.emptyMessage()
                color: Theme.zinc400
                font.pixelSize: Typography.xs
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: !leaderboardVM.isLoading ? leaderboardVM.items : []

                Rectangle {
                    id: rowCard
                    required property var modelData
                    readonly property bool isMe: authVM.userNickname !== "" && modelData.nickname === authVM.userNickname

                    Layout.fillWidth: true
                    implicitHeight: rowLayout.implicitHeight + 16
                    radius: Theme.radiusSm
                    color: isMe ? Theme.alpha(Theme.blue500, 0.14) : Theme.alpha(Theme.zinc950, 0.55)
                    border.width: 1
                    border.color: isMe ? Theme.alpha(Theme.blue400, 0.4) : Theme.borderFaint

                    RowLayout {
                        id: rowLayout
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 10
                        spacing: 10

                        MonoText {
                            Layout.preferredWidth: 38
                            text: "#" + (rowCard.modelData.rank || 0)
                            color: rowCard.modelData.rank <= 3 ? Theme.amber400 : Theme.zinc400
                            font.weight: Typography.semibold
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            AppText {
                                Layout.fillWidth: true
                                text: (rowCard.modelData.nickname || "") + (rowCard.isMe ? I18n.t(" (ви)", " (you)") : "")
                                font.weight: rowCard.isMe ? Typography.semibold : Typography.medium
                                elide: Text.ElideRight
                            }
                            AppText {
                                Layout.fillWidth: true
                                text: root.entrySubtitle(rowCard.modelData)
                                color: Theme.zinc400
                                font.pixelSize: Typography.tiny
                                elide: Text.ElideRight
                            }
                        }

                        Badge {
                            tone: "neutral"
                            mono: true
                            text: root.entryBadgeText(rowCard.modelData)
                            fontSize: Typography.tiny
                        }

                        MonoText {
                            Layout.preferredWidth: 68
                            horizontalAlignment: Text.AlignRight
                            text: root.formatPrimaryScore(rowCard.modelData)
                            font.weight: Typography.bold
                            color: Theme.zinc100
                        }
                    }
                }
            }

            RowLayout {
                visible: !leaderboardVM.isLoading && leaderboardVM.totalPages > 1
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 10

                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Назад", "Previous")
                    fontSize: Typography.xs
                    implicitHeight: 32
                    enabled: leaderboardVM.page > 1
                    onClicked: leaderboardVM.goToPage(leaderboardVM.page - 1)
                }

                AppText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: I18n.t("Сторінка %1 з %2", "Page %1 of %2")
                        .arg(leaderboardVM.page)
                        .arg(leaderboardVM.totalPages)
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }

                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Далі", "Next")
                    fontSize: Typography.xs
                    implicitHeight: 32
                    enabled: leaderboardVM.page < leaderboardVM.totalPages
                    onClicked: leaderboardVM.goToPage(leaderboardVM.page + 1)
                }
            }
        }
    }

    // ------------------------------------------------------ Local "Term Debug" Word-Puzzle Mini-Game
    DarkCard {
        visible: !root.isAchievementsMode
        Layout.fillWidth: true
        padding: 20

        Timer {
            interval: 1000
            repeat: true
            running: root.animationsRunning && leaderboardVM.blitzActive && !leaderboardVM.blitzCompleted
            onTriggered: leaderboardVM.tickBlitzSecond()
        }

        Timer {
            id: puzzleAdvanceTimer
            interval: leaderboardVM.puzzleFeedback === "correct" ? 750 : 1400
            repeat: false
            running: root.animationsRunning
                     && leaderboardVM.blitzActive
                     && !leaderboardVM.blitzCompleted
                     && leaderboardVM.puzzleFeedback !== ""
            onTriggered: leaderboardVM.advancePuzzleRound()
        }

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Icon { name: "clock"; size: 18; color: Theme.emerald400 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    AppText {
                        text: I18n.t("Міні-гра: Дебаг термінів (5 завдань на час)",
                                     "Mini-game: Term Debug Puzzle (5 rounds)")
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                        wrapMode: Text.WordWrap
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Заповніть пропущені технічні терміни в еталонній відповіді — локально, без ШІ.",
                                     "Patch the missing technical terms in the reference answer — stays local to your profile.")
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                }
                Badge {
                    visible: leaderboardVM.blitzBestScore > 0
                    tone: "emerald"
                    mono: true
                    text: I18n.t("Рекорд: %1/5 (%2с)", "Best: %1/5 (%2s)")
                        .arg(leaderboardVM.blitzBestScore)
                        .arg(leaderboardVM.blitzBestTimeSeconds)
                    fontSize: Typography.tiny
                }
            }

            RowLayout {
                visible: !leaderboardVM.blitzActive && !leaderboardVM.blitzCompleted
                Layout.fillWidth: true
                TactileButton {
                    variant: "primary"
                    iconLeft: "arrow-right"
                    text: I18n.t("Почати дебаг термінів", "Start Term Debug")
                    fontSize: Typography.xs
                    implicitHeight: 36
                    onClicked: leaderboardVM.startBlitz()
                }
            }

            ColumnLayout {
                visible: leaderboardVM.blitzActive && !leaderboardVM.blitzCompleted
                Layout.fillWidth: true
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    Badge {
                        tone: "blue"
                        mono: true
                        text: I18n.t("Завдання %1 з %2", "Round %1 of %2")
                            .arg(leaderboardVM.blitzIndex + 1)
                            .arg(leaderboardVM.blitzTotal)
                        fontSize: Typography.tiny
                    }
                    Item { Layout.fillWidth: true }
                    MonoText {
                        text: leaderboardVM.blitzElapsedSeconds + "s"
                        color: Theme.emerald400
                        font.weight: Typography.semibold
                    }
                }

                AppText {
                    Layout.fillWidth: true
                    text: leaderboardVM.currentBlitzQuestion.prompt || ""
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: sentenceFlow.implicitHeight + 24
                    radius: Theme.radiusMd
                    color: Theme.zinc900
                    border.width: 1
                    border.color: leaderboardVM.puzzleFeedback === "correct"
                                      ? Theme.emerald500
                                      : (leaderboardVM.puzzleFeedback === "wrong" ? Theme.red500 : Theme.zinc800)

                    Flow {
                        id: sentenceFlow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 6

                        Repeater {
                            model: leaderboardVM.currentBlitzQuestion.tokens || []
                            delegate: Loader {
                                required property var modelData
                                readonly property string tok: String(modelData)
                                readonly property bool isSlot: tok.indexOf("__SLOT_") === 0
                                readonly property int slotIdx: isSlot ? parseInt(tok.slice(7, tok.length - 2)) : -1

                                sourceComponent: isSlot ? slotComponent : wordComponent

                                Component {
                                    id: wordComponent
                                    AppText {
                                        height: 28
                                        verticalAlignment: Text.AlignVCenter
                                        text: tok
                                        font.pixelSize: Typography.sm
                                        color: Theme.zinc200
                                    }
                                }

                                Component {
                                    id: slotComponent
                                    Rectangle {
                                        readonly property string placed: (slotIdx >= 0 && slotIdx < leaderboardVM.puzzleSelectedSlots.length)
                                                                             ? String(leaderboardVM.puzzleSelectedSlots[slotIdx])
                                                                             : ""
                                        readonly property bool filled: placed.length > 0

                                        implicitWidth: Math.max(82, slotLabel.implicitWidth + 20)
                                        height: 28
                                        radius: Theme.radiusSm
                                        color: {
                                            if (leaderboardVM.puzzleFeedback === "correct") return Qt.rgba(0.06, 0.72, 0.50, 0.20)
                                            if (leaderboardVM.puzzleFeedback === "wrong") return Qt.rgba(0.94, 0.27, 0.27, 0.20)
                                            return filled ? Qt.rgba(0.23, 0.51, 0.96, 0.22) : Theme.zinc800
                                        }
                                        border.width: 1
                                        border.color: {
                                            if (leaderboardVM.puzzleFeedback === "correct") return Theme.emerald400
                                            if (leaderboardVM.puzzleFeedback === "wrong") return Theme.red400
                                            return filled ? Theme.blue400 : Theme.zinc600
                                        }

                                        MonoText {
                                            id: slotLabel
                                            anchors.centerIn: parent
                                            text: filled ? placed : ("[" + (slotIdx + 1) + "]")
                                            font.pixelSize: Typography.xs
                                            font.weight: Typography.semibold
                                            color: filled ? Theme.zinc50 : Theme.zinc400
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            enabled: filled && leaderboardVM.puzzleFeedback === ""
                                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: leaderboardVM.clearPuzzleSlot(slotIdx)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                AppText {
                    visible: leaderboardVM.puzzleFeedback === "wrong"
                    Layout.fillWidth: true
                    text: I18n.t("Правильно: ", "Expected: ")
                          + ((leaderboardVM.currentBlitzQuestion.correctTerms || []).join("  •  "))
                    color: Theme.emerald400
                    font.pixelSize: Typography.xs
                    font.weight: Typography.medium
                    wrapMode: Text.WordWrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: leaderboardVM.currentBlitzQuestion.tagPool || []
                        delegate: Rectangle {
                            required property var modelData
                            readonly property string tagText: String(modelData)
                            readonly property bool usedInSlot: leaderboardVM.puzzleSelectedSlots.indexOf(tagText) >= 0

                            implicitWidth: tagLabel.implicitWidth + 24
                            implicitHeight: 34
                            radius: Theme.radiusMd
                            opacity: usedInSlot ? 0.35 : 1.0
                            color: tagMouse.containsMouse && !usedInSlot ? Theme.zinc700 : Theme.zinc800
                            border.width: 1
                            border.color: tagMouse.containsMouse && !usedInSlot ? Theme.blue400 : Theme.zinc700

                            Behavior on opacity { NumberAnimation { duration: 120 } }

                            MonoText {
                                id: tagLabel
                                anchors.centerIn: parent
                                text: tagText
                                font.pixelSize: Typography.xs
                                font.weight: Typography.medium
                                color: Theme.zinc100
                            }

                            MouseArea {
                                id: tagMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !usedInSlot && leaderboardVM.puzzleFeedback === ""
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: leaderboardVM.placePuzzleTag(tagText)
                            }
                        }
                    }
                }
            }

            RowLayout {
                visible: leaderboardVM.blitzCompleted
                Layout.fillWidth: true
                spacing: 12

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Результат: %1 з %2 за %3 с", "Result: %1 of %2 in %3 s")
                        .arg(leaderboardVM.blitzScore)
                        .arg(leaderboardVM.blitzTotal)
                        .arg(leaderboardVM.blitzElapsedSeconds)
                    font.weight: Typography.semibold
                    color: Theme.emerald400
                    wrapMode: Text.WordWrap
                }
                TactileButton {
                    variant: "secondary"
                    iconLeft: "rotate-ccw"
                    text: I18n.t("Зіграти ще", "Play again")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: leaderboardVM.startBlitz()
                }
            }
        }
    }
}
