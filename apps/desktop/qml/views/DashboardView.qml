pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Home: today's numbers and the interview history. The history table fills
// the window and scrolls on its own.
AppPage {
    id: page

    active: StackLayout.isCurrentItem

    // Load real interview history from the local database whenever the page is active.
    readonly property bool live: active
    onLiveChanged: if (live) dashboardVM.refresh()
    Connections {
        target: backendVM
        function onStatusChanged() {
            if (page.active)
                dashboardVM.refresh()
        }
    }

    title: settingsVM.isGuest
        ? I18n.t("Вітаємо в Dev Dialogue", "Welcome to Dev Dialogue")
        : I18n.t("Вітаємо, %1", "Welcome back, %1").arg(settingsVM.displayName)
    subtitle: I18n.t("Огляд вашої практики та історія співбесід.", "Your interview practice at a glance.")
    badgeText: ""

    actions: [
        TactileButton {
            id: newInterviewButton
            text: I18n.t("Нова співбесіда", "New interview")
            iconLeft: "circle-plus"
            implicitHeight: 40
            glow: true
            onClicked: navVM.navigateToSetup()
            AppToolTip {
                visible: newInterviewButton.hovered
                text: "Ctrl+N"
            }
        }
    ]

    readonly property int rowHeight: 52
    // Column widths as fractions of the table width.
    readonly property var columns: [0.22, 0.18, 0.15, 0.17, 0.12, 0.16]
    function columnWidth(index, tableWidth) {
        return Math.floor((tableWidth - 48) * columns[index])
    }

    // ------------------------------------------------------------ KPI tiles
    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Пройдено співбесід", "Interviews completed")
            description: I18n.t("Усього завершених сесій", "Total evaluated sessions")
            iconName: "history"
            iconColor: Theme.blue400
            value: dashboardVM.totalInterviews
            loading: dashboardVM.loading
            skeletonWidth: 80
        }
        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Середній бал", "Average score")
            description: I18n.t("Середня оцінка по завершених сесіях", "Across all evaluated sessions")
            iconName: "trending-up"
            iconColor: Theme.emerald400
            valueColor: Theme.emerald400
            value: dashboardVM.averageScoreText !== "" ? dashboardVM.averageScoreText + "%" : "—"
            loading: dashboardVM.loading
            skeletonWidth: 96
        }
    }

    // ------------------------------------------------------- History table
    Rectangle {
        id: table
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: Theme.radiusLg
        color: Theme.surfaceCard
        border.width: 1
        border.color: Theme.borderGlass
        clip: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                Layout.preferredHeight: 56

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Історія співбесід", "Interview history")
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                }
                Badge {
                    visible: cloudSyncVM.hasPendingOrFailed
                    tone: cloudSyncVM.failedCount > 0 ? "red" : "amber"
                    text: cloudSyncVM.failedCount > 0
                        ? I18n.t("Помилка синхр.: %1", "Sync failed: %1").arg(cloudSyncVM.failedCount)
                        : I18n.t("Очікує синхр.: %1", "Pending sync: %1").arg(cloudSyncVM.pendingCount)
                }
                TactileButton {
                    visible: cloudSyncVM.hasPendingOrFailed || cloudSyncVM.syncing
                    variant: "secondary"
                    implicitHeight: 30
                    iconLeft: "refresh-cw"
                    iconSize: 13
                    enabled: !cloudSyncVM.syncing
                    text: cloudSyncVM.syncing
                        ? I18n.t("Синхронізація...", "Syncing...")
                        : I18n.t("Синхронізувати", "Sync")
                    onClicked: cloudSyncVM.syncNow()
                }
                MonoText {
                    visible: !dashboardVM.loading
                    text: I18n.t("Усього: %1", "Total: %1").arg(dashboardVM.interviewCount)
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderGlass }

            // Loading
            ColumnLayout {
                visible: dashboardVM.loading
                Layout.fillWidth: true
                Layout.margins: 24
                spacing: 24
                Repeater {
                    model: 4
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        Skeleton { Layout.preferredWidth: 112; Layout.preferredHeight: 14; radius: 4 }
                        Item { Layout.fillWidth: true }
                        Skeleton { Layout.preferredWidth: 96; Layout.preferredHeight: 14; radius: 4 }
                        Item { Layout.fillWidth: true }
                        Skeleton { Layout.preferredWidth: 64; Layout.preferredHeight: 14; radius: 4 }
                        Item { Layout.fillWidth: true }
                        Skeleton { Layout.preferredWidth: 80; Layout.preferredHeight: 14; radius: 4 }
                    }
                }
                Item { Layout.fillHeight: true }
            }

            // Empty: a direct way to start
            ColumnLayout {
                visible: !dashboardVM.loading && dashboardVM.interviewCount === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // fillWidth lets the column span the table so its content centres.
                Item { Layout.fillWidth: true; Layout.fillHeight: true }
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "history"
                    size: 32
                    color: Theme.zinc600
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("Ще немає співбесід", "No interviews yet")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("Тут зберігатимуться ваші завершені сесії та оцінки.", "Finished interviews and their scores will appear here.")
                    color: Theme.zinc400
                }
                TactileButton {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    text: I18n.t("Почати першу співбесіду", "Start your first interview")
                    iconLeft: "circle-plus"
                    onClicked: navVM.navigateToSetup()
                }
                Item { Layout.fillHeight: true }
            }

            // Column headers
            Rectangle {
                visible: !dashboardVM.loading && dashboardVM.interviewCount > 0
                Layout.fillWidth: true
                implicitHeight: 40
                color: Theme.alpha(Theme.zinc950, 0.6)

                Row {
                    x: 24
                    height: parent.height
                    Repeater {
                        model: [I18n.t("Дата", "Date"), I18n.t("Напрямок", "Track"), I18n.t("Рівень", "Level"), I18n.t("Статус", "Status"), I18n.t("Бал", "Score"), ""]
                        AppText {
                            required property string modelData
                            required property int index
                            width: page.columnWidth(index, table.width)
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                            text: modelData
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                            font.weight: Typography.semibold
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: Typography.tracking(Typography.xs, Typography.trackingWider)
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderGlass }
            }

            // Rows: the whole row opens the report or resumes the session.
            ListView {
                id: rows
                visible: !dashboardVM.loading && dashboardVM.interviewCount > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dashboardVM.interviews
                ScrollBar.vertical: ThemedScrollBar {}

                delegate: AbstractButton {
                    id: row
                    required property int index
                    required property string interviewId
                    required property string dateText
                    required property string direction
                    required property string level
                    required property bool isCompleted
                    required property bool hasScore
                    required property int score
                    required property string syncStatus
                    required property string syncError
                    required property string status
                    // Finished before any answer: nothing to resume and no report.
                    readonly property bool isAbandoned: status === "abandoned"

                    width: rows.width
                    height: page.rowHeight
                    hoverEnabled: !row.isAbandoned
                    HoverHandler { cursorShape: row.isAbandoned ? Qt.ArrowCursor : Qt.PointingHandCursor }
                    onClicked: {
                        if (row.isAbandoned) {
                            return
                        }
                        if (row.isCompleted) {
                            navVM.navigateToReport(row.interviewId)
                        } else {
                            backendVM.ensureAllServicesRunning()
                            if (!avatarHost.ready)
                                avatarHost.reload()
                            chatVM.openSession(row.interviewId)
                            navVM.navigateToChat(row.interviewId)
                        }
                    }

                    background: Rectangle {
                        color: row.hovered ? Theme.alpha(Theme.zinc800, 0.35) : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                        Rectangle {
                            visible: row.index > 0
                            width: parent.width
                            height: 1
                            color: Theme.borderFaint
                        }
                    }

                    contentItem: Row {
                        leftPadding: 24

                        MonoText {
                            width: page.columnWidth(0, table.width)
                            height: row.height
                            verticalAlignment: Text.AlignVCenter
                            text: row.dateText
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: page.columnWidth(1, table.width)
                            height: row.height
                            verticalAlignment: Text.AlignVCenter
                            text: row.direction === "qa" || row.direction === "pm" ? row.direction.toUpperCase() : row.direction
                            font.weight: Typography.medium
                            font.capitalization: row.direction === "qa" || row.direction === "pm" ? Font.MixedCase : Font.Capitalize
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: page.columnWidth(2, table.width)
                            height: row.height
                            verticalAlignment: Text.AlignVCenter
                            text: row.level
                            color: Theme.zinc300
                            font.capitalization: Font.Capitalize
                            elide: Text.ElideRight
                        }
                        Item {
                            width: page.columnWidth(3, table.width)
                            height: row.height
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                Badge {
                                    tone: row.isCompleted ? "emerald" : (row.isAbandoned ? "neutral" : "blue")
                                    text: row.isCompleted ? I18n.t("Завершено", "Completed") : (row.isAbandoned ? I18n.t("Перервано", "Ended early") : I18n.t("Триває", "In progress"))
                                }
                                Badge {
                                    visible: row.syncStatus !== ""
                                    tone: row.syncStatus === "synced" ? "emerald"
                                        : (row.syncStatus === "failed" ? "red" : "amber")
                                    text: row.syncStatus === "synced"
                                        ? I18n.t("Хмара", "Synced")
                                        : (row.syncStatus === "failed"
                                            ? I18n.t("Помилка", "Failed")
                                            : I18n.t("Очікує", "Pending"))
                                    AppToolTip {
                                        visible: parent.hovered && row.syncError !== ""
                                        text: row.syncError
                                    }
                                }
                            }
                        }
                        MonoText {
                            width: page.columnWidth(4, table.width)
                            height: row.height
                            verticalAlignment: Text.AlignVCenter
                            text: row.hasScore ? row.score + "%" : "—"
                            color: row.hasScore ? Theme.scoreColor(row.score) : Theme.textMuted
                            font.pixelSize: Typography.sm
                            font.weight: Typography.bold
                        }
                        Item {
                            width: page.columnWidth(5, table.width)
                            height: row.height
                            Row {
                                visible: !row.isAbandoned
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                opacity: row.hovered ? 1 : 0.7
                                AppText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: row.isCompleted ? I18n.t("Відкрити звіт", "Open report") : I18n.t("Продовжити", "Resume")
                                    color: Theme.blue400
                                    font.pixelSize: Typography.xs
                                    font.weight: Typography.semibold
                                }
                                Icon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "chevron-right"
                                    size: 14
                                    color: Theme.blue400
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
