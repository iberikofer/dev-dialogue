pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Leaderboard screen section: 4-tab switcher (Overall / Interviews / Streaks / Achievements),
// top-3 podium, animated score count-up, pinned "My position", filters, pagination,
// and the local 5-round timed "Term Debug" mini-game.
ColumnLayout {
    id: root

    property bool activeSection: false
    signal openSignInRequested()

    readonly property bool cloudReady: authVM.onlineMode && authVM.hasCloudSession
    readonly property bool animationsRunning: visible && activeSection
    readonly property string mode: leaderboardVM.mode
    readonly property bool showInterviewFilters: mode === "overall" || mode === "interviews"

    function formatPrimaryScore(entry) {
        if (!entry) return "0"
        if (root.mode === "streaks") {
            return String(entry.bestStreak || 0) + I18n.t(" дн", " d")
        }
        if (root.mode === "achievements") {
            return String(entry.achievementPoints || 0)
        }
        const val = (root.mode === "interviews")
            ? Number(entry.averageScore || 0)
            : Number(entry.primaryScore || entry.averageScore || 0)
        return val.toFixed(1)
    }

    function primaryNumericValue(entry) {
        if (!entry) return 0
        if (root.mode === "streaks") return Number(entry.bestStreak || 0)
        if (root.mode === "achievements") return Number(entry.achievementPoints || 0)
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
            return I18n.t("Поточна: %1 дн · Відповідей: %2", "Current: %1 d · Answers: %2")
                .arg(curStr).arg(ans)
        }
        if (root.mode === "achievements") {
            return I18n.t("Відкрито %1 з %2 досягнень", "Unlocked %1 of %2 achievements")
                .arg(ach).arg(totalAch)
        }
        if (root.mode === "overall") {
            return I18n.t("%1 інтерв'ю · %2/%3 ачівок · стрік %4", "%1 runs · %2/%3 badges · streak %4")
                .arg(runs).arg(ach).arg(totalAch).arg(bestStr)
        }
        return I18n.t("Співбесід: %1 · Найкращий: %2", "Interviews: %1 · Best: %2")
            .arg(runs).arg(entry.bestScore || 0)
    }

    function entryBadgeText(entry) {
        if (!entry) return ""
        if (root.mode === "streaks") {
            return I18n.t("Серія %1", "Streak %1").arg(entry.bestStreak || 0)
        }
        if (root.mode === "achievements") {
            return (entry.achievementsCount || 0) + "/" + (leaderboardVM.totalAchievements || 14)
        }
        if (root.mode === "overall") {
            return (entry.completedInterviews || 0) > 0
                ? I18n.t("Макс %1", "Best %1").arg(entry.bestScore || 0)
                : ((entry.achievementPoints || 0) + I18n.t(" очк", " pts"))
        }
        return I18n.t("Макс %1", "Best %1").arg(entry.bestScore || 0)
    }

    function primaryUnitSuffix() {
        if (root.mode === "achievements") return I18n.t(" очк", " pts")
        return ""
    }

    function modeDescription() {
        switch (root.mode) {
        case "interviews":
            return I18n.t("Рейтинг за середнім балом пройдених співбесід (50%+).",
                          "Ranked by average score of passed interviews (50%+).")
        case "streaks":
            return I18n.t("Рейтинг за найдовшою серією у щоденному квізі.",
                          "Ranked by longest Daily Quiz streak.")
        case "achievements":
            return I18n.t("Рейтинг за очками рідкості відкритих досягнень (рідкісні дають більше балів).",
                          "Ranked by rarity-weighted achievement points (rarer badges score higher).")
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
        case "achievements":
            return I18n.t("Поки що немає учасників із синхронізованими досягненнями (потрібна увімкнена участь у профілі).",
                          "No participants with synced achievements yet (requires leaderboard opt-in in Profile).")
        case "overall":
            return I18n.t("Поки що немає учасників за вибраними фільтрами (пройдіть співбесіду або відкрийте ачівку й увімкніть участь у профілі).",
                          "No participants match the current filters yet (complete an interview or unlock a badge and opt in via Profile).")
        default:
            return I18n.t("Поки що немає учасників за вибраними фільтрами (потрібно мінімум %1 завершена співбесіда та увімкнена участь у профілі).",
                          "No participants match the current filters yet (requires at least %1 completed interview and opt-in enabled in Profile).")
                .arg(leaderboardVM.minCompletedInterviews)
        }
    }

    Layout.fillWidth: true
    Layout.maximumWidth: 760
    spacing: 16

    // Refresh automatically when tab becomes visible for a signed-in cloud user.
    onActiveSectionChanged: {
        if (activeSection && cloudReady) {
            achievementsVM.syncAndRefreshStats()
            leaderboardVM.refresh()
        }
    }

    // ------------------------------------------------------ Cloud / Offline / Demo notice
    DarkCard {
        visible: !root.cloudReady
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

    // ------------------------------------------------------ Mode Tabs + Filters + Status
    DarkCard {
        visible: root.cloudReady
        Layout.fillWidth: true
        padding: 18

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Icon { name: "trophy"; size: 18; color: Theme.amber400 }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Таблиця лідерів", "Leaderboard")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                Badge {
                    visible: leaderboardVM.totalCount > 0
                    tone: "neutral"
                    text: I18n.t("%1 учасників", "%1 participants").arg(leaderboardVM.totalCount)
                    fontSize: Typography.tiny
                }
                TactileButton {
                    variant: "secondary"
                    iconLeft: "refresh-cw"
                    iconSize: 13
                    text: I18n.t("Оновити", "Refresh")
                    fontSize: Typography.xs
                    implicitHeight: 32
                    busy: leaderboardVM.isLoading
                    enabled: !leaderboardVM.isLoading
                    onClicked: {
                        achievementsVM.syncAndRefreshStats()
                        leaderboardVM.refresh()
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
                    { value: "achievements", label: I18n.t("Ачівки", "Achievements") }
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
                visible: root.showInterviewFilters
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
                visible: apiClient.isWakingUp
                Layout.fillWidth: true
                tone: "info"
                text: I18n.t("Сервер прокидається після паузи, зачекайте кілька секунд…",
                             "Server is waking up, please wait a few seconds…")
            }

            AlertBox {
                visible: leaderboardVM.errorMessage !== "" && !leaderboardVM.isLoading
                Layout.fillWidth: true
                text: leaderboardVM.errorMessage === "AUTH_REQUIRED"
                    ? I18n.t("Сесія недійсна або завершилася. Увійдіть повторно.", "Session expired. Please sign in again.")
                    : I18n.t("Не вдалося завантажити рейтинг: %1", "Failed to load leaderboard: %1").arg(leaderboardVM.errorMessage)
            }
        }
    }

    // ------------------------------------------------------ Opt-in reminder banner for signed-in users without nickname/opt-in
    DarkCard {
        visible: root.cloudReady && (!authVM.leaderboardOptIn || authVM.userNickname === "")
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

    // ------------------------------------------------------ Pinned "My position"
    DarkCard {
        visible: root.cloudReady && leaderboardVM.hasMyEntry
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
                text: root.formatPrimaryScore(leaderboardVM.myEntry) + root.primaryUnitSuffix()
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
                color: Theme.blue400
            }
        }
    }

    // ------------------------------------------------------ Top-3 Podium + Lightweight Sparkles
    DarkCard {
        visible: root.cloudReady && leaderboardVM.topThree.length > 0 && !leaderboardVM.isLoading
        Layout.fillWidth: true
        padding: 20

        Item {
            id: podiumContainer
            anchors.left: parent.left
            anchors.right: parent.right
            implicitHeight: podiumRow.implicitHeight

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

            RowLayout {
                id: podiumRow
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                Repeater {
                    model: leaderboardVM.topThree

                    Rectangle {
                        id: podiumCard
                        required property var modelData
                        required property int index

                        readonly property int rankNum: modelData.rank || (index + 1)
                        readonly property color accentColor: rankNum === 1
                            ? Theme.amber400
                            : (rankNum === 2 ? Theme.zinc300 : "#fb923c")

                        property real animatedVal: 0
                        Component.onCompleted: animatedVal = root.primaryNumericValue(modelData)
                        onModelDataChanged: animatedVal = root.primaryNumericValue(modelData)
                        Behavior on animatedVal {
                            NumberAnimation { duration: 650; easing.type: Easing.OutCubic }
                        }

                        opacity: root.animationsRunning ? 1.0 : 0.9
                        Behavior on opacity {
                            NumberAnimation { duration: 300 }
                        }

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: podiumCol.implicitHeight + 24
                        radius: Theme.radiusMd
                        color: Theme.alpha(accentColor, rankNum === 1 ? 0.12 : 0.06)
                        border.width: 1
                        border.color: Theme.alpha(accentColor, rankNum === 1 ? 0.45 : 0.25)

                        ColumnLayout {
                            id: podiumCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Badge {
                                    tone: podiumCard.rankNum === 1 ? "amber" : "neutral"
                                    mono: true
                                    text: "#" + podiumCard.rankNum
                                    fontSize: Typography.xs
                                }
                                Item { Layout.fillWidth: true }
                                Icon {
                                    name: root.mode === "streaks"
                                        ? "trending-up"
                                        : (root.mode === "achievements" ? "medal" : "trophy")
                                    size: podiumCard.rankNum === 1 ? 18 : 14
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
                                    ? (Math.round(podiumCard.animatedVal) + I18n.t(" дн", " d"))
                                    : (root.mode === "achievements"
                                        ? (Math.round(podiumCard.animatedVal) + I18n.t(" очк", " pts"))
                                        : podiumCard.animatedVal.toFixed(1))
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

    // ------------------------------------------------------ Loading / Empty / List + Pagination
    DarkCard {
        visible: root.cloudReady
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
                            text: root.formatPrimaryScore(rowCard.modelData) + root.primaryUnitSuffix()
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
