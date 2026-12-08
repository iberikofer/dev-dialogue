pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Application sidebar: a floating glass panel that is either a narrow icon
// rail or an expanded list. Every entry leads to a working screen; entries
// that need a role or a running session only appear when they apply.
Rectangle {
    id: sidebar

    property bool expanded: true
    // Which entry is highlighted: "home", "setup", "session", "admin", "account".
    property string current
    signal navigate(string target)
    signal openModelSettings()

    readonly property bool showAdmin: authVM.isAdmin && authVM.isAdminViewActive

    implicitWidth: expanded ? Theme.sidebarExpanded : Theme.sidebarCollapsed
    width: implicitWidth
    Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    radius: Theme.radiusXl
    border.width: 1
    border.color: Theme.borderGlass
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#17171b" }
        GradientStop { position: 1.0; color: "#101013" }
    }
    clip: true

    // Indicator bar on the panel edge next to the active entry.
    Rectangle {
        id: indicator
        x: 0
        width: 3
        height: 20
        radius: 2
        color: Theme.blue400
        visible: sidebar.activeItem !== null
        // Entries are direct children of the column, which sits 12px in.
        y: sidebar.activeItem ? 12 + sidebar.activeItem.y + (sidebar.activeItem.height - height) / 2 : 0
        Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        SoftGlow {
            anchors.fill: parent
            color: Theme.blue400
            radius: 2
            blur: 10
            offsetY: 0
            strength: 0.9
        }
    }
    property Item activeItem: {
        switch (current) {
        case "home": return homeItem
        case "setup": return setupItem
        case "preparation": return preparationItem
        case "training": return trainingItem
        case "study_plan": return studyPlanItem
        case "daily": return dailyItem
        case "achievements": return achievementsItem
        case "library": return libraryItem
        case "session": return sessionItem.visible ? sessionItem : null
        case "admin": return adminItem.visible ? adminItem : null
        case "account": return accountItem
        default: return null
        }
    }

    component Separator: Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 10
        Layout.bottomMargin: 10
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        implicitHeight: 1
        color: Theme.borderFaint
    }
    component GroupLabel: MonoText {
        Layout.leftMargin: 14
        Layout.bottomMargin: 6
        visible: sidebar.expanded
        caps: true
        color: Theme.textMuted
        font.pixelSize: Typography.micro
        font.weight: Typography.semibold
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 4

        // ------------------------------------------------------ App mark
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            spacing: 10

            Image {
                Layout.leftMargin: sidebar.expanded ? 8 : (sidebar.width - 24 - width) / 2
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                source: Qt.resolvedUrl("../../resources/app/app-icon.svg")
                sourceSize.width: 60
                sourceSize.height: 60
                smooth: true
            }
            AppText {
                Layout.fillWidth: true
                visible: sidebar.expanded
                text: "Dev Dialogue"
                font.pixelSize: Typography.base
                font.weight: Typography.semibold
                elide: Text.ElideRight
            }
        }

        // Top-left honest system readiness indicator right under Dev Dialogue
        AbstractButton {
            id: modelIndicator
            Layout.fillWidth: true
            implicitHeight: backendVM.systemFullyReady ? 28 : 34
            hoverEnabled: true
            onClicked: sidebar.openModelSettings()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: sidebar.expanded ? "bottom" : "right"
                delay: 200
                visible: modelIndicator.hovered
                text: {
                    const apiMark = !backendVM.isOffline ? "✓" : "…"
                    const llmMark = backendVM.modelLoadedInContext ? "✓" : (backendVM.isDownloadingModel ? backendVM.modelDownloadProgress + "%" : "…")
                    const sttMark = (backendVM.sttModelReady && backendVM.sttModelInitialized)
                        ? "✓"
                        : (backendVM.sttDownloading ? backendVM.sttDownloadProgress + "%" : "…")
                    const avatarMark = backendVM.avatarServerReady ? "✓" : "…"
                    const header = backendVM.systemFullyReady
                        ? I18n.t("Готово до роботи (100%). Клік — налаштування моделі", "Ready to work (100%). Click for model settings")
                        : I18n.t("Підготовка системи: %1%. Клік — налаштування моделі", "Preparing system: %1%. Click for model settings").arg(backendVM.readinessPercent)
                    return header
                        + "\n" + apiMark + " API (" + (!backendVM.isOffline ? "online" : I18n.t("запуск", "starting")) + ")"
                        + "\n" + llmMark + " " + I18n.t("Модель", "Model") + " (" + backendVM.localModelName + ")"
                        + "\n" + sttMark + " " + I18n.t("Голос (Parakeet STT)", "Voice (Parakeet STT)")
                        + "\n" + avatarMark + " 3D-" + I18n.t("аватар", "avatar")
                }
            }

            background: Rectangle {
                radius: Theme.radiusSm
                color: modelIndicator.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
            }
            contentItem: Item {
                PulseDot {
                    id: modelDot
                    x: sidebar.expanded ? 14 : (parent.width - width) / 2
                    y: backendVM.systemFullyReady ? (parent.height - height) / 2 : 9
                    size: 7
                    color: backendVM.systemFullyReady
                        ? Theme.emerald500
                        : (backendVM.readinessStage === "error"
                            ? Theme.red400
                            : (backendVM.readinessStage === "llm_missing" ? Theme.amber500 : Theme.blue400))
                    pingColor: backendVM.systemFullyReady ? Theme.emerald400 : Theme.blue400
                    pinging: !backendVM.systemFullyReady
                        && backendVM.readinessStage !== "llm_missing"
                        && backendVM.readinessStage !== "error"
                }
                MonoText {
                    id: readinessLabelText
                    anchors.left: modelDot.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: modelDot.verticalCenter
                    visible: sidebar.expanded
                    elide: Text.ElideRight
                    text: {
                        if (backendVM.systemFullyReady)
                            return I18n.t("Готово до роботи", "Ready")
                        const pct = backendVM.readinessPercent
                        switch (backendVM.readinessStage) {
                        case "api":
                            return I18n.t("Запуск API · %1%", "Starting API · %1%").arg(pct)
                        case "llm_download":
                            return I18n.t("Модель %1% · %2%", "Model %1% · %2%").arg(backendVM.modelDownloadProgress).arg(pct)
                        case "llm_missing":
                            return I18n.t("Обрати модель", "Select model")
                        case "llm_warmup":
                            return I18n.t("Прогрів AI · %1%", "Warming AI · %1%").arg(pct)
                        case "stt_download":
                            return I18n.t("Голос STT %1% · %2%", "Voice STT %1% · %2%").arg(backendVM.sttDownloadProgress).arg(pct)
                        case "stt_init":
                            return I18n.t("Запуск STT · %1%", "Starting STT · %1%").arg(pct)
                        case "error":
                            return I18n.t("Помилка моделі", "Model error")
                        default:
                            return I18n.t("Підготовка · %1%", "Preparing · %1%").arg(pct)
                        }
                    }
                    color: backendVM.systemFullyReady
                        ? Theme.emerald400
                        : (backendVM.readinessStage === "error"
                            ? Theme.red400
                            : (backendVM.readinessStage === "llm_missing" ? Theme.amber300 : Theme.blue300))
                    font.pixelSize: Typography.micro
                }

                // Slim 2px progress bar while preparing (< 100%)
                Rectangle {
                    visible: sidebar.expanded && !backendVM.systemFullyReady
                        && backendVM.readinessStage !== "llm_missing"
                        && backendVM.readinessStage !== "error"
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    height: 2
                    radius: 1
                    color: Qt.rgba(1, 1, 1, 0.08)

                    Rectangle {
                        width: parent.width * Math.max(0.05, Math.min(1.0, backendVM.readinessPercent / 100.0))
                        height: parent.height
                        radius: 1
                        color: Theme.blue400
                        Behavior on width { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }

        Separator {}

        // ----------------------------------------------------- Workspace
        GroupLabel { text: I18n.t("Робочий простір", "Workspace") }

        SidebarItem {
            id: homeItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Головна", "Home")
            iconName: "layout-dashboard"
            shortcutHint: "Ctrl+1"
            active: sidebar.current === "home"
            onClicked: sidebar.navigate("home")
        }
        SidebarItem {
            id: setupItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Нова співбесіда", "New interview")
            iconName: "circle-plus"
            shortcutHint: "Ctrl+N"
            active: sidebar.current === "setup"
            onClicked: sidebar.navigate("setup")
        }
        SidebarItem {
            id: preparationItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Підготовка", "Preparation")
            iconName: "book-open"
            shortcutHint: "Ctrl+P"
            active: sidebar.current === "preparation"
            onClicked: sidebar.navigate("preparation")
        }
        SidebarItem {
            id: trainingItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Тренування", "Practice")
            iconName: "refresh-cw"
            shortcutHint: "Ctrl+4"
            active: sidebar.current === "training"
            onClicked: sidebar.navigate("training")
        }
        SidebarItem {
            id: studyPlanItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("План навчання", "Study plan")
            iconName: "circle-check-big"
            shortcutHint: "Ctrl+5"
            badgeCount: studyPlanVM.totalCount - studyPlanVM.completedCount
            active: sidebar.current === "study_plan"
            onClicked: sidebar.navigate("study_plan")
        }
        SidebarItem {
            id: dailyItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Щоденний квіз", "Daily quiz")
            iconName: "trending-up"
            shortcutHint: "Ctrl+6"
            live: !dailyVM.hasAnsweredToday
            active: sidebar.current === "daily"
            onClicked: sidebar.navigate("daily")
        }
        SidebarItem {
            id: achievementsItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Досягнення", "Achievements")
            iconName: "trophy"
            shortcutHint: "Ctrl+7"
            active: sidebar.current === "achievements"
            onClicked: sidebar.navigate("achievements")
        }
        SidebarItem {
            id: libraryItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            text: I18n.t("Бібліотека", "Library")
            iconName: "library"
            shortcutHint: "Ctrl+9"
            active: sidebar.current === "library"
            onClicked: sidebar.navigate("library")
        }
        SidebarItem {
            id: sessionItem
            Layout.fillWidth: true
            visible: chatVM.hasActiveSession
            expanded: sidebar.expanded
            text: I18n.t("Поточне інтерв'ю", "Current interview")
            iconName: "bot"
            shortcutHint: "Ctrl+3"
            live: true
            badgeCount: chatVM.candidateAnswersCount
            active: sidebar.current === "session"
            onClicked: sidebar.navigate("session")
        }

        // ---------------------------------------------------- Administration
        Separator { visible: sidebar.showAdmin }
        GroupLabel { visible: sidebar.showAdmin && sidebar.expanded; text: qsTr("Administration") }
        SidebarItem {
            id: adminItem
            Layout.fillWidth: true
            visible: sidebar.showAdmin
            expanded: sidebar.expanded
            text: qsTr("Question bank")
            iconName: "shield-check"
            active: sidebar.current === "admin"
            onClicked: sidebar.navigate("admin")
        }

        Item { Layout.fillHeight: true }

        Separator {}

        // ------------------------------------------------------- Profile
        SidebarItem {
            id: accountItem
            Layout.fillWidth: true
            implicitHeight: 52
            expanded: sidebar.expanded
            text: settingsVM.isGuest ? I18n.t("Гість", "Guest") : settingsVM.displayName
            iconName: "user"
            shortcutHint: "Ctrl+,"
            active: sidebar.current === "account"
            onClicked: sidebar.navigate("account")
        }

        // Collapse / expand
        AbstractButton {
            id: collapse
            Layout.fillWidth: true
            implicitHeight: 32
            hoverEnabled: true
            onClicked: sidebar.expanded = !sidebar.expanded
            Accessible.name: sidebar.expanded ? qsTr("Collapse sidebar") : qsTr("Expand sidebar")
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: sidebar.expanded ? "top" : "right"
                delay: 300
                visible: collapse.hovered
                text: (sidebar.expanded ? qsTr("Collapse sidebar") : qsTr("Expand sidebar")) + "  ·  Ctrl+B"
            }

            background: Rectangle {
                radius: height / 2
                color: collapse.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
            }
            contentItem: Item {
                Icon {
                    x: sidebar.expanded ? 16 : (parent.width - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-right"
                    size: 16
                    color: collapse.hovered ? Theme.zinc200 : Theme.textMuted
                    rotation: sidebar.expanded ? 180 : 0
                    Behavior on rotation { NumberAnimation { duration: 220 } }
                }
                AppText {
                    x: 44
                    anchors.verticalCenter: parent.verticalCenter
                    visible: sidebar.expanded
                    text: qsTr("Collapse")
                    color: Theme.textMuted
                    font.pixelSize: Typography.xs
                }
            }
        }
    }
}
