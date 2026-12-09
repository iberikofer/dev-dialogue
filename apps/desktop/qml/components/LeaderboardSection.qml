pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Leaderboard tab inside AccountView: podium for top 3, animated score
// count-up, pinned "My position", filters, pagination, and a lightweight local
// 5-question timed blitz quiz mini-game.
ColumnLayout {
    id: root

    property bool activeSection: false
    signal openSignInRequested()

    readonly property bool cloudReady: authVM.onlineMode && authVM.isAuthenticated
    readonly property bool animationsRunning: visible && activeSection

    Layout.fillWidth: true
    Layout.maximumWidth: 760
    spacing: 16

    // Refresh automatically when tab becomes visible for a signed-in user.
    onActiveSectionChanged: {
        if (activeSection && cloudReady) {
            leaderboardVM.refresh()
        }
    }

    // ------------------------------------------------------ Cloud / Offline notice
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
                                 "Offline mode: cloud leaderboard is disabled. You can still play the blitz quiz below.")
                        : I18n.t("Увійдіть у свій акаунт, щоб переглядати рейтинг кандидатів та змагатися з іншими.",
                                 "Sign in to your account to view the candidate leaderboard and compare progress.")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            TactileButton {
                visible: authVM.onlineMode && !authVM.isAuthenticated
                variant: "primary"
                text: I18n.t("Увійти", "Sign in")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: root.openSignInRequested()
            }
        }
    }

    // ------------------------------------------------------ Filters + Status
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
                    onClicked: leaderboardVM.refresh()
                }
            }

            RowLayout {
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
                    text: I18n.t("Співбесід: %1 · Найкращий: %2", "Interviews: %1 · Best: %2")
                        .arg(leaderboardVM.myEntry.completedInterviews || 0)
                        .arg(leaderboardVM.myEntry.bestScore || 0)
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
            }

            MonoText {
                text: Number(leaderboardVM.myEntry.averageScore || 0).toFixed(1)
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

            // Subtle Canvas sparkle effect active only while tab is visible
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

                        property real animatedAvg: 0
                        Component.onCompleted: animatedAvg = Number(modelData.averageScore || 0)
                        onModelDataChanged: animatedAvg = Number(modelData.averageScore || 0)
                        Behavior on animatedAvg {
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
                                    name: "trophy"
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
                                text: podiumCard.animatedAvg.toFixed(1)
                                font.pixelSize: Typography.xxl
                                font.weight: Typography.bold
                                color: podiumCard.accentColor
                            }

                            AppText {
                                Layout.fillWidth: true
                                text: I18n.t("%1 інтерв'ю · макс %2", "%1 runs · best %2")
                                    .arg(podiumCard.modelData.completedInterviews || 0)
                                    .arg(podiumCard.modelData.bestScore || 0)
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
                text: I18n.t("Поки що немає учасників за вибраними фільтрами (потрібно мінімум %1 завершена співбесіда та увімкнена участь у профілі).",
                             "No participants match the current filters yet (requires at least %1 completed interview and opt-in enabled in Profile).")
                    .arg(leaderboardVM.minCompletedInterviews)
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

                        AppText {
                            Layout.fillWidth: true
                            text: (rowCard.modelData.nickname || "") + (rowCard.isMe ? I18n.t(" (ви)", " (you)") : "")
                            font.weight: rowCard.isMe ? Typography.semibold : Typography.medium
                            elide: Text.ElideRight
                        }

                        AppText {
                            text: I18n.t("%1 інтерв'ю", "%1 runs").arg(rowCard.modelData.completedInterviews || 0)
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                        }

                        Badge {
                            tone: "neutral"
                            mono: true
                            text: I18n.t("Макс %1", "Best %1").arg(rowCard.modelData.bestScore || 0)
                            fontSize: Typography.tiny
                        }

                        MonoText {
                            Layout.preferredWidth: 46
                            horizontalAlignment: Text.AlignRight
                            text: Number(rowCard.modelData.averageScore || 0).toFixed(1)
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

    // ------------------------------------------------------ Local Blitz Quiz Mini-Game (5 questions, no AI)
    DarkCard {
        Layout.fillWidth: true
        padding: 20

        Timer {
            interval: 1000
            repeat: true
            running: root.animationsRunning && leaderboardVM.blitzActive && !leaderboardVM.blitzCompleted
            onTriggered: leaderboardVM.tickBlitzSecond()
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
                        text: I18n.t("Міні-гра: Бліц-квіз (5 питань на час)", "Mini-game: Timed Blitz Quiz (5 questions)")
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    AppText {
                        text: I18n.t("Локальна розминка з банку питань без ШІ — не впливає на серверний рейтинг.",
                                     "Local warm-up from the question bank without AI — stays local to your profile.")
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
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
                    text: I18n.t("Почати бліц-квіз", "Start blitz quiz")
                    fontSize: Typography.xs
                    implicitHeight: 36
                    onClicked: leaderboardVM.startBlitz()
                }
            }

            ColumnLayout {
                visible: leaderboardVM.blitzActive && !leaderboardVM.blitzCompleted
                Layout.fillWidth: true
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Badge {
                        tone: "blue"
                        mono: true
                        text: I18n.t("Питання %1 з %2", "Question %1 of %2")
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
                    font.pixelSize: Typography.sm
                    font.weight: Typography.medium
                    wrapMode: Text.WordWrap
                }

                Repeater {
                    model: leaderboardVM.currentBlitzQuestion.options || []
                    TactileButton {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        variant: "secondary"
                        text: String(modelData)
                        fontSize: Typography.xs
                        implicitHeight: 42
                        onClicked: leaderboardVM.answerBlitz(index)
                    }
                }
            }

            RowLayout {
                visible: leaderboardVM.blitzCompleted
                Layout.fillWidth: true
                spacing: 12

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Результат бліцу: %1 з %2 за %3 с", "Blitz result: %1 of %2 in %3 s")
                        .arg(leaderboardVM.blitzScore)
                        .arg(leaderboardVM.blitzTotal)
                        .arg(leaderboardVM.blitzElapsedSeconds)
                    font.weight: Typography.semibold
                    color: Theme.emerald400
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
