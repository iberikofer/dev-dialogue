pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Home: KPI statistics (with "Include archived" toggle), interview history,
// dedicated Archive view, and Delete confirmation modal (with 10s safety lock on completed interviews).
AppPage {
    id: page

    active: StackLayout.isCurrentItem

    property bool deleteModalOpen: false
    property string pendingDeleteId: ""
    property bool pendingDeleteCompleted: false
    property string pendingDeleteTitle: ""
    property int deleteCountdown: 0

    // Smoothly animated numeric KPI counters (prevents abrupt jumps when toggling archive or refreshing)
    property real animatedTotal: dashboardVM.totalInterviews
    Behavior on animatedTotal {
        NumberAnimation { duration: 420; easing.type: Easing.OutCubic }
    }
    property real animatedAvgScore: dashboardVM.averageScore
    Behavior on animatedAvgScore {
        NumberAnimation { duration: 460; easing.type: Easing.OutCubic }
    }
    readonly property string formattedAnimatedAvg: {
        if (dashboardVM.averageScore <= 0 && animatedAvgScore < 0.05) return "—"
        const v = Math.round(animatedAvgScore * 10) / 10
        const s = (Math.abs(v - Math.round(v)) < 0.05) ? String(Math.round(v)) : v.toFixed(1)
        return s + "%"
    }

    Connections {
        target: dashboardVM
        function onArchiveStateChanged() {
            tableSwapAnim.restart()
        }
    }

    SequentialAnimation {
        id: tableSwapAnim
        ParallelAnimation {
            NumberAnimation { target: table; property: "opacity"; to: 0.35; duration: 110; easing.type: Easing.InCubic }
        }
        ParallelAnimation {
            NumberAnimation { target: table; property: "opacity"; to: 1.0; duration: 240; easing.type: Easing.OutCubic }
        }
    }

    function openDeleteModal(id, isCompleted, direction, level, dateText) {
        pendingDeleteId = id
        pendingDeleteCompleted = isCompleted
        const dirText = (direction === "qa" || direction === "pm") ? direction.toUpperCase() : direction
        pendingDeleteTitle = dirText + " · " + level + " · " + dateText
        deleteCountdown = isCompleted ? 10 : 0
        deleteModalOpen = true
        if (isCompleted) {
            deleteLockTimer.restart()
        } else {
            deleteLockTimer.stop()
        }
    }

    function closeDeleteModal() {
        deleteLockTimer.stop()
        deleteModalOpen = false
        pendingDeleteId = ""
        deleteCountdown = 0
    }

    Timer {
        id: deleteLockTimer
        interval: 1000
        repeat: true
        onTriggered: {
            if (page.deleteCountdown > 0) {
                page.deleteCountdown -= 1
            } else {
                deleteLockTimer.stop()
            }
        }
    }

    Connections {
        target: dashboardVM
        function onActionCompleted(message, tone) {
            if (!rootWindow || !rootWindow.notify) return
            if (message.indexOf("архіву") >= 0 && message.indexOf("відновлено") < 0) {
                rootWindow.notify(
                    message,
                    tone,
                    I18n.t("Відкрити архів", "Open archive"),
                    () => { dashboardVM.showingArchived = true },
                    { persistent: true, dedupeKey: "interview_archived" }
                )
            } else {
                rootWindow.notify(message, tone)
            }
        }
    }

    readonly property bool live: active
    onLiveChanged: if (live) dashboardVM.refresh()
    Connections {
        target: backendVM
        function onStatusChanged() {
            if (page.active)
                dashboardVM.refresh()
        }
    }

    title: dashboardVM.showingArchived
        ? I18n.t("Архів співбесід", "Archived interviews")
        : (settingsVM.isGuest
            ? I18n.t("Вітаємо в Dev Dialogue", "Welcome to Dev Dialogue")
            : I18n.t("Вітаємо, %1", "Welcome back, %1").arg(settingsVM.displayName))
    subtitle: dashboardVM.showingArchived
        ? I18n.t("Перегляд, відновлення та видалення архівованих сесій.", "Browse, restore, or delete archived sessions.")
        : I18n.t("Огляд вашої практики та історія співбесід.", "Your interview practice at a glance.")
    badgeText: ""

    actions: [
        TactileButton {
            id: archiveToggleBtn
            variant: dashboardVM.showingArchived ? "primary" : "secondary"
            iconLeft: dashboardVM.showingArchived ? "chevron-left" : "history"
            implicitHeight: 38
            text: dashboardVM.showingArchived
                ? I18n.t("До історії", "Back to history")
                : (dashboardVM.archivedCount > 0
                    ? I18n.t("Архів (%1)", "Archive (%1)").arg(dashboardVM.archivedCount)
                    : I18n.t("Архів", "Archive"))
            onClicked: dashboardVM.showingArchived = !dashboardVM.showingArchived
        },
        TactileButton {
            id: newInterviewButton
            visible: !dashboardVM.showingArchived
            text: I18n.t("Нова співбесіда", "New interview")
            iconLeft: "circle-plus"
            implicitHeight: 40
            glow: true
            onClicked: navVM.navigateToSetup()
            AppToolTip {
                visible: newInterviewButton.hovered
                text: "Ctrl+2"
            }
        }
    ]

    readonly property int rowHeight: 54
    readonly property var columns: [0.19, 0.14, 0.11, 0.18, 0.09, 0.29]
    function columnWidth(index, tableWidth) {
        return Math.floor((tableWidth - 48) * columns[index])
    }

    // Reminder banner inside Archive view
    AlertBox {
        visible: opacity > 0.02
        opacity: dashboardVM.showingArchived ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Layout.fillWidth: true
        Layout.preferredHeight: dashboardVM.showingArchived ? implicitHeight : 0
        Behavior on Layout.preferredHeight { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        clip: true
        tone: "info"
        text: I18n.t(
            "Архівовані співбесіди за замовчуванням враховуються у статистиці та середньому балі. Ви можете вимкнути це перемикачем «Враховувати архівні» нижче.",
            "Archived interviews are included in your statistics and average score by default. You can toggle this with the \"Include archived\" checkbox below."
        )
    }

    // ------------------------------------------------------------ KPI tiles + Archive Stats Checkbox
    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Пройдено співбесід", "Interviews completed")
            description: dashboardVM.includeArchivedInStats
                ? I18n.t("Усього завершених сесій (з архівом)", "All evaluated sessions (incl. archive)")
                : I18n.t("Завершені сесії без архіву", "Evaluated sessions (excl. archive)")
            iconName: "history"
            iconColor: Theme.blue400
            value: String(Math.round(page.animatedTotal))
            loading: dashboardVM.loading
            skeletonWidth: 80
        }
        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Середній бал", "Average score")
            description: dashboardVM.includeArchivedInStats
                ? I18n.t("Середня оцінка (з архівом)", "Average across sessions (incl. archive)")
                : I18n.t("Середня оцінка (без архіву)", "Average across sessions (excl. archive)")
            iconName: "trending-up"
            iconColor: Theme.emerald400
            valueColor: Theme.emerald400
            value: page.formattedAnimatedAvg
            loading: dashboardVM.loading
            skeletonWidth: 96
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        CheckBox {
            id: includeArchivedCheck
            checked: dashboardVM.includeArchivedInStats
            hoverEnabled: true
            padding: 6
            leftPadding: 8
            rightPadding: 10
            text: I18n.t("Враховувати архівні у статистиці", "Include archived interviews in statistics")
            onToggled: dashboardVM.includeArchivedInStats = includeArchivedCheck.checked
            HoverHandler { cursorShape: Qt.PointingHandCursor }

            background: Rectangle {
                radius: Theme.radiusSm
                color: includeArchivedCheck.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
            }

            indicator: Rectangle {
                implicitWidth: 18
                implicitHeight: 18
                x: includeArchivedCheck.leftPadding
                y: parent.height / 2 - height / 2
                radius: 4
                color: includeArchivedCheck.checked
                    ? (includeArchivedCheck.hovered ? Theme.blue500 : Theme.primary)
                    : (includeArchivedCheck.hovered ? Theme.zinc800 : Theme.zinc900)
                border.width: 1
                border.color: includeArchivedCheck.checked
                    ? (includeArchivedCheck.hovered ? Theme.blue300 : Theme.blue400)
                    : (includeArchivedCheck.hovered ? Theme.zinc500 : Theme.borderStrong)
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }
                Icon {
                    anchors.centerIn: parent
                    visible: includeArchivedCheck.checked
                    name: "check"
                    size: 13
                    color: "#ffffff"
                }
            }
            contentItem: AppText {
                text: includeArchivedCheck.text
                color: includeArchivedCheck.hovered ? Theme.zinc100 : Theme.zinc300
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                font.pixelSize: Typography.xs
                leftPadding: includeArchivedCheck.indicator.width + includeArchivedCheck.spacing
                verticalAlignment: Text.AlignVCenter
            }
        }

        Item { Layout.fillWidth: true }
    }

    // ------------------------------------------------------- History / Archive table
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
                    text: dashboardVM.showingArchived
                        ? I18n.t("Архів", "Archive")
                        : I18n.t("Історія співбесід", "Interview history")
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                }
                Badge {
                    visible: !dashboardVM.showingArchived && cloudSyncVM.hasPendingOrFailed
                    tone: cloudSyncVM.failedCount > 0 ? "red" : "amber"
                    text: cloudSyncVM.failedCount > 0
                        ? I18n.t("Помилка синхр.: %1", "Sync failed: %1").arg(cloudSyncVM.failedCount)
                        : I18n.t("Очікує синхр.: %1", "Pending sync: %1").arg(cloudSyncVM.pendingCount)
                }
                TactileButton {
                    visible: !dashboardVM.showingArchived && (cloudSyncVM.hasPendingOrFailed || cloudSyncVM.syncing)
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

            // Empty
            ColumnLayout {
                visible: !dashboardVM.loading && dashboardVM.interviewCount === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                Item { Layout.fillWidth: true; Layout.fillHeight: true }
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "history"
                    size: 32
                    color: Theme.zinc600
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: dashboardVM.showingArchived
                        ? I18n.t("Архів порожній", "Archive is empty")
                        : I18n.t("Ще немає співбесід", "No interviews yet")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: dashboardVM.showingArchived
                        ? I18n.t("Тут з'являться співбесіди, які ви перенесете в архів.", "Interviews you archive will appear here.")
                        : I18n.t("Тут зберігатимуться ваші завершені сесії та оцінки.", "Finished interviews and their scores will appear here.")
                    color: Theme.zinc400
                }
                TactileButton {
                    visible: !dashboardVM.showingArchived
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
                        model: [I18n.t("Дата", "Date"), I18n.t("Напрямок", "Track"), I18n.t("Рівень", "Level"), I18n.t("Статус", "Status"), I18n.t("Бал", "Score"), I18n.t("Дії", "Actions")]
                        AppText {
                            required property string modelData
                            required property int index
                            width: page.columnWidth(index, table.width)
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: index === 5 ? Text.AlignRight : Text.AlignLeft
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

            // Rows
            ListView {
                id: rows
                visible: !dashboardVM.loading && dashboardVM.interviewCount > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dashboardVM.interviews
                ScrollBar.vertical: ThemedScrollBar {}

                delegate: Rectangle {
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
                    readonly property bool isAbandoned: status === "abandoned"

                    width: rows.width
                    height: page.rowHeight
                    color: rowArea.containsMouse ? Theme.alpha(Theme.zinc800, 0.35) : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }

                    Rectangle {
                        visible: row.index > 0
                        width: parent.width
                        height: 1
                        color: Theme.borderFaint
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: row.isAbandoned ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: {
                            if (row.isAbandoned) return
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
                    }

                    Row {
                        x: 24
                        height: row.height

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
                                    tone: row.isCompleted ? (row.hasScore && row.score < 50 ? "amber" : "emerald") : (row.isAbandoned ? "neutral" : "blue")
                                    text: row.isCompleted
                                        ? (row.hasScore && row.score < 50
                                            ? I18n.t("Потребує практики", "Needs practice")
                                            : (row.hasScore && row.score >= 85
                                                ? I18n.t("Сильний результат", "Strong")
                                                : (row.hasScore && row.score >= 70
                                                    ? I18n.t("Впевнений результат", "Good")
                                                    : I18n.t("Пройдено", "Passed"))))
                                        : (row.isAbandoned ? I18n.t("Перервано", "Ended early") : I18n.t("Триває", "In progress"))
                                }
                                Badge {
                                    visible: row.syncStatus !== ""
                                    tone: row.syncStatus === "synced" ? "emerald"
                                        : (row.syncStatus === "failed" ? "red"
                                            : (row.syncStatus === "not_eligible" ? "neutral" : "amber"))
                                    text: row.syncStatus === "synced"
                                        ? I18n.t("Хмара", "Synced")
                                        : (row.syncStatus === "failed"
                                            ? I18n.t("Помилка", "Failed")
                                            : (row.syncStatus === "not_eligible"
                                                ? I18n.t("Без синхр.", "Not eligible")
                                                : I18n.t("Очікує", "Pending")))
                                    HoverHandler { id: syncBadgeHover }
                                    AppToolTip {
                                        visible: syncBadgeHover.hovered && row.syncError !== ""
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
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6

                                TactileButton {
                                    id: rowArchiveBtn
                                    variant: "secondary"
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    leftPadding: 0
                                    rightPadding: 0
                                    iconLeft: dashboardVM.showingArchived ? "rotate-ccw" : "archive"
                                    iconSize: 15
                                    Accessible.name: dashboardVM.showingArchived
                                        ? I18n.t("Розархівувати", "Unarchive")
                                        : I18n.t("Архівувати", "Archive")
                                    onClicked: {
                                        if (dashboardVM.showingArchived)
                                            dashboardVM.unarchiveInterview(row.interviewId)
                                        else
                                            dashboardVM.archiveInterview(row.interviewId)
                                    }
                                    AppToolTip {
                                        visible: rowArchiveBtn.hovered
                                        text: dashboardVM.showingArchived
                                            ? I18n.t("Розархівувати", "Unarchive")
                                            : I18n.t("Архівувати", "Archive")
                                    }
                                }

                                TactileButton {
                                    id: rowDeleteBtn
                                    variant: "danger"
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    leftPadding: 0
                                    rightPadding: 0
                                    iconLeft: "trash-2"
                                    iconSize: 15
                                    Accessible.name: I18n.t("Видалити", "Delete")
                                    onClicked: page.openDeleteModal(row.interviewId, row.isCompleted, row.direction, row.level, row.dateText)
                                    AppToolTip {
                                        visible: rowDeleteBtn.hovered
                                        text: I18n.t("Видалити", "Delete")
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // --------------------------------------------------------- Delete Confirmation Modal
    ModalOverlay {
        open: page.deleteModalOpen
        dialogWidth: 480
        onCloseRequested: page.closeDeleteModal()

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Rectangle {
                    implicitWidth: 40
                    implicitHeight: 40
                    radius: Theme.radiusMd
                    color: Theme.alpha(Theme.red500, 0.16)
                    border.width: 1
                    border.color: Theme.alpha(Theme.red500, 0.35)
                    Icon {
                        anchors.centerIn: parent
                        name: "circle-alert"
                        size: 20
                        color: Theme.red400
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    AppText {
                        text: page.pendingDeleteCompleted
                            ? I18n.t("Видалити завершену співбесіду?", "Delete completed interview?")
                            : I18n.t("Видалити співбесіду?", "Delete interview?")
                        font.pixelSize: Typography.lg
                        font.weight: Typography.bold
                    }
                    MonoText {
                        text: page.pendingDeleteTitle
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                    }
                }
            }

            AlertBox {
                Layout.fillWidth: true
                tone: page.pendingDeleteCompleted ? "error" : "info"
                text: page.pendingDeleteCompleted
                    ? I18n.t(
                        "Увага! Ця співбесіда вже завершена. Видалення назавжди зітре її з історії, змінить вашу статистику, середній бал і позицію в таблиці лідерів. Якщо хочете лише прибрати її зі списку — краще перенесіть в архів.",
                        "Warning! This interview is completed. Deleting it permanently removes it from history and affects your statistics, average score, and Leaderboard position. If you only want to hide it from Home, archive it instead."
                    )
                    : I18n.t(
                        "Співбесіду буде видалено назавжди без можливості відновлення.",
                        "This interview will be permanently deleted and cannot be recovered."
                    )
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8

                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Скасувати", "Cancel")
                    implicitHeight: 38
                    onClicked: page.closeDeleteModal()
                }

                Item { Layout.fillWidth: true }

                TactileButton {
                    visible: page.pendingDeleteCompleted && !dashboardVM.showingArchived
                    variant: "secondary"
                    text: I18n.t("В архів", "Archive instead")
                    implicitHeight: 38
                    onClicked: {
                        const id = page.pendingDeleteId
                        page.closeDeleteModal()
                        dashboardVM.archiveInterview(id)
                    }
                }

                TactileButton {
                    variant: "danger"
                    implicitHeight: 38
                    enabled: page.deleteCountdown <= 0
                    text: page.deleteCountdown > 0
                        ? I18n.t("Видалити (%1с)", "Delete (%1s)").arg(page.deleteCountdown)
                        : I18n.t("Видалити назавжди", "Delete permanently")
                    onClicked: {
                        const id = page.pendingDeleteId
                        page.closeDeleteModal()
                        dashboardVM.deleteInterview(id)
                    }
                }
            }
        }
    }
}
