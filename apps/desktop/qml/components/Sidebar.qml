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
    property int expandedWidth: Theme.sidebarExpanded
    property int collapsedWidth: Theme.sidebarCollapsed
    property int dragWidth: Theme.sidebarExpanded
    readonly property int minExpandedWidth: 216
    readonly property int maxExpandedWidth: 340
    property bool resizing: false
    // Which entry is highlighted: "home", "setup", "session", "admin", "account".
    property string current
    signal navigate(string target)
    signal openModelSettings()
    signal quitRequested()

    readonly property bool showAdmin: authVM.isAdmin && authVM.isAdminViewActive

    implicitWidth: resizing
        ? Math.max(Theme.sidebarCollapsed, Math.min(maxExpandedWidth, dragWidth))
        : (expanded ? Math.max(minExpandedWidth, Math.min(maxExpandedWidth, expandedWidth)) : Math.max(Theme.sidebarCollapsed, Math.min(151, collapsedWidth)))
    width: implicitWidth
    Behavior on width {
        enabled: !sidebar.resizing
        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
    }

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
        case "leaderboard":
        case "achievements": return leaderboardItem
        case "settings": return settingsItem
        case "library": return libraryItem
        case "session": return sessionItem.visible ? sessionItem : null
        case "admin": return adminItem.visible ? adminItem : null
        case "account": return profileRow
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
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.bottomMargin: 4
        Layout.preferredHeight: 16
        caps: true
        color: Theme.textMuted
        font.pixelSize: Typography.micro
        font.weight: Typography.semibold
        elide: Text.ElideRight
        opacity: sidebar.expanded ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 180 : 90; easing.type: Easing.OutCubic } }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 4

        // ------------------------------------------------------ App mark (icon pinned to center x=24 of 48px inner rail)
        Item {
            Layout.fillWidth: true
            implicitHeight: 44
            clip: true

            Image {
                x: sidebar.expanded ? 9 : Math.round((parent.width - width) / 2)
                Behavior on x { enabled: !sidebar.resizing; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                anchors.verticalCenter: parent.verticalCenter
                width: 30
                height: 30
                source: Qt.resolvedUrl("../../resources/app/app-icon.svg")
                sourceSize.width: 60
                sourceSize.height: 60
                smooth: true
            }
            AppText {
                x: 48
                width: Math.max(0, parent.width - 54)
                anchors.verticalCenter: parent.verticalCenter
                text: "Dev Dialogue"
                font.pixelSize: Typography.base
                font.weight: Typography.semibold
                elide: Text.ElideRight
                opacity: sidebar.expanded ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 190 : 100; easing.type: Easing.OutCubic } }
            }
        }

        Separator {}

        // ----------------------------------------------------- Workspace
        GroupLabel { text: I18n.t("Робочий простір", "Workspace") }

        SidebarItem {
            id: homeItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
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
            resizing: sidebar.resizing
            text: I18n.t("Нова співбесіда", "New interview")
            iconName: "circle-plus"
            shortcutHint: "Ctrl+2"
            active: sidebar.current === "setup"
            onClicked: sidebar.navigate("setup")
        }
        SidebarItem {
            id: trainingItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Тренування", "Practice")
            iconName: "refresh-cw"
            shortcutHint: "Ctrl+3"
            active: sidebar.current === "training"
            onClicked: sidebar.navigate("training")
        }
        SidebarItem {
            id: studyPlanItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("План навчання", "Study plan")
            iconName: "circle-check-big"
            shortcutHint: "Ctrl+4"
            badgeCount: studyPlanVM.studyPlansCount > 0
                ? studyPlanVM.studyPlansCount
                : (studyPlanVM.totalCount - studyPlanVM.completedCount)
            active: sidebar.current === "study_plan" || sidebar.current === "preparation"
            onClicked: sidebar.navigate("study_plan")
        }
        SidebarItem {
            id: dailyItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Щоденний квіз", "Daily quiz")
            iconName: "trending-up"
            shortcutHint: "Ctrl+5"
            live: !dailyVM.hasAnsweredToday
            active: sidebar.current === "daily"
            onClicked: sidebar.navigate("daily")
        }
        SidebarItem {
            id: libraryItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Бібліотека", "Library")
            iconName: "library"
            shortcutHint: "Ctrl+6"
            active: sidebar.current === "library"
            onClicked: sidebar.navigate("library")
        }
        SidebarItem {
            id: leaderboardItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Таблиця лідерів", "Leaderboard")
            iconName: "trophy"
            shortcutHint: "Ctrl+7"
            active: sidebar.current === "leaderboard" || sidebar.current === "achievements"
            onClicked: sidebar.navigate("leaderboard")
        }
        SidebarItem {
            id: settingsItem
            Layout.fillWidth: true
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Налаштування", "Settings")
            iconName: "sliders-horizontal"
            shortcutHint: "Ctrl+8"
            active: sidebar.current === "settings"
            onClicked: sidebar.navigate("settings")
        }
        SidebarItem {
            id: sessionItem
            Layout.fillWidth: true
            visible: chatVM.hasActiveSession
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Поточне інтерв'ю", "Current interview")
            iconName: "bot"
            shortcutHint: "Ctrl+9"
            live: true
            badgeCount: chatVM.candidateAnswersCount
            active: sidebar.current === "session"
            onClicked: sidebar.navigate("session")
        }

        // ---------------------------------------------------- Administration
        Separator { visible: sidebar.showAdmin }
        GroupLabel { visible: sidebar.showAdmin; text: I18n.t("Адміністрування", "Administration") }
        SidebarItem {
            id: adminItem
            Layout.fillWidth: true
            visible: sidebar.showAdmin
            expanded: sidebar.expanded
            resizing: sidebar.resizing
            text: I18n.t("Банк питань", "Question bank")
            iconName: "shield-check"
            active: sidebar.current === "admin"
            onClicked: sidebar.navigate("admin")
        }

        Item { Layout.fillHeight: true }

        // ----------------------------------------- Language Switcher (glass SegmentedControl matching active SidebarItem)
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            Layout.bottomMargin: 6
            Layout.leftMargin: 2
            Layout.rightMargin: 2
            clip: false

            SegmentedControl {
                anchors.fill: parent
                glassActive: true
                quietInactiveHover: true
                brightenAllOnTrayHover: true
                opacity: sidebar.expanded ? 1 : 0
                visible: sidebar.expanded
                enabled: sidebar.expanded
                Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 180 : 100; easing.type: Easing.OutCubic } }
                model: [
                    { value: "uk", label: "UA" },
                    { value: "en", label: "EN" }
                ]
                currentValue: settingsVM.uiLanguage
                onActivated: (val) => settingsVM.uiLanguage = val
            }

            AbstractButton {
                id: langCollapsedBtn
                anchors.fill: parent
                visible: !sidebar.expanded
                opacity: sidebar.expanded ? 0 : 1
                enabled: !sidebar.expanded
                Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 90 : 180; easing.type: Easing.OutCubic } }
                hoverEnabled: true
                onClicked: settingsVM.uiLanguage = (settingsVM.uiLanguage === "uk" ? "en" : "uk")
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                AppToolTip {
                    side: "right"
                    delay: 250
                    visible: langCollapsedBtn.hovered && !sidebar.expanded
                    text: I18n.t("Перемкнути мову (UA / EN)", "Switch language (UA / EN)")
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: langCollapsedBtn.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    border.width: 1
                    border.color: langCollapsedBtn.hovered ? Theme.borderStrong : "transparent"
                }
                contentItem: MonoText {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: settingsVM.uiLanguage === "uk" ? "UA" : "EN"
                    color: Theme.blue300
                    font.pixelSize: Typography.micro
                    font.weight: Typography.bold
                }
            }
        }

        // ------------------------------- Readiness indicator ("Готово до роботи") above hr
        AbstractButton {
            id: modelIndicator
            Layout.fillWidth: true
            implicitHeight: backendVM.systemFullyReady ? 28 : 34
            hoverEnabled: true
            onClicked: sidebar.openModelSettings()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: "right"
                delay: 200
                visible: modelIndicator.hovered
                text: {
                    if (backendVM.systemFullyReady)
                        return I18n.t(
                            "Готово до роботи\nІндикатор готовності локального AI-стека:\n• Бекенд (API)\n• Локальна LLM-модель (Ollama)\n• Розпізнавання мовлення (STT Parakeet)\n\nУсе піднято — можна запускати співбесіду.\nКлік відкриває налаштування Моделі.",
                            "Ready to work\nLive local AI-stack status:\n• Backend API\n• Local LLM model (Ollama)\n• Speech-to-text (STT Parakeet)\n\nEverything is up and ready for an interview.\nClick to open Model settings."
                        )
                    if (backendVM.readinessStage === "llm_missing")
                        return I18n.t(
                            "Локальна модель ще не обрана.\nВідстежує: API · LLM (Ollama) · Голос (STT Parakeet).\nКлік відкриває налаштування Моделі.",
                            "Local model not selected yet.\nTracks: API · LLM (Ollama) · Voice (STT Parakeet).\nClick to open Model settings."
                        )
                    if (backendVM.readinessStage === "error")
                        return I18n.t(
                            "Помилка підготовки локальної моделі.\nВідстежує: API · LLM (Ollama) · Голос (STT Parakeet).\nКлік відкриває налаштування Моделі.",
                            "Local model preparation error.\nTracks: API · LLM (Ollama) · Voice (STT Parakeet).\nClick to open Model settings."
                        )
                    return I18n.t(
                        "Підготовка системи · %1%\nВідстежує: API · LLM (Ollama) · Голос (STT Parakeet).\nКлік відкриває налаштування Моделі.",
                        "Preparing system · %1%\nTracks: API · LLM (Ollama) · Voice (STT Parakeet).\nClick to open Model settings."
                    ).arg(backendVM.readinessPercent)
                }
            }

            background: Rectangle {
                radius: Theme.radiusSm
                color: modelIndicator.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
            }
            contentItem: Item {
                clip: true
                PulseDot {
                    id: modelDot
                    x: sidebar.expanded ? 20.5 : Math.round((parent.width - width) / 2)
                    Behavior on x { enabled: !sidebar.resizing; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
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
                    x: 46
                    width: Math.max(0, parent.width - 52)
                    anchors.verticalCenter: modelDot.verticalCenter
                    opacity: sidebar.expanded ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 190 : 100; easing.type: Easing.OutCubic } }
                    elide: Text.ElideRight
                    text: {
                        if (backendVM.systemFullyReady)
                            return I18n.t("Готово до роботи", "Ready to work")
                        const pct = backendVM.readinessPercent
                        switch (backendVM.readinessStage) {
                        case "api":
                            return I18n.t("Запуск системи · %1%", "Starting system · %1%").arg(pct)
                        case "llm_download":
                            return I18n.t("Модель %1% · %2%", "Model %1% · %2%").arg(backendVM.modelDownloadProgress).arg(pct)
                        case "llm_missing":
                            return I18n.t("Обрати модель", "Select model")
                        case "llm_warmup":
                            return I18n.t("Підготовка · %1%", "Preparing · %1%").arg(pct)
                        case "stt_download":
                            return I18n.t("Голос %1% · %2%", "Voice %1% · %2%").arg(backendVM.sttDownloadProgress).arg(pct)
                        case "stt_init":
                            return I18n.t("Підготовка голосу · %1%", "Preparing voice · %1%").arg(pct)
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

        // ------------------------------------------------------- Profile + inline Sign out icon
        Item {
            id: profileRow
            Layout.fillWidth: true
            implicitHeight: 52

            SidebarItem {
                id: accountItem
                anchors.fill: parent
                expanded: sidebar.expanded
                resizing: sidebar.resizing
                text: settingsVM.isGuest ? I18n.t("Гість", "Guest") : settingsVM.displayName
                iconName: "user"
                shortcutHint: "Ctrl+,"
                trailingReserve: (sidebar.expanded && !settingsVM.isGuest) ? 44 : 0
                active: sidebar.current === "account"
                onClicked: sidebar.navigate("account")
            }

            AbstractButton {
                id: signOutIconBtn
                z: 2
                visible: sidebar.expanded && !settingsVM.isGuest
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                hoverEnabled: true
                Accessible.name: I18n.t("Вийти з акаунту", "Sign out")
                onClicked: authVM.logout()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                AppToolTip {
                    side: "top"
                    delay: 200
                    visible: signOutIconBtn.hovered
                    text: I18n.t("Вийти з акаунту", "Sign out")
                }
                background: Rectangle {
                    radius: width / 2
                    color: signOutIconBtn.hovered ? Theme.alpha(Theme.amber400, 0.16) : "transparent"
                    border.width: signOutIconBtn.hovered ? 1 : 0
                    border.color: Theme.alpha(Theme.amber400, 0.35)
                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                }
                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        name: "log-out"
                        size: 15
                        color: signOutIconBtn.hovered ? Theme.amber300 : Theme.zinc400
                    }
                }
            }
        }

        // Sign-out icon row shown directly below the user icon when sidebar is collapsed (icon-only mode)
        AbstractButton {
            id: signOutCollapsedBtn
            Layout.fillWidth: true
            visible: !sidebar.expanded && !settingsVM.isGuest
            implicitHeight: 34
            hoverEnabled: true
            Accessible.name: I18n.t("Вийти з акаунту", "Sign out")
            onClicked: authVM.logout()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: "right"
                delay: 250
                visible: signOutCollapsedBtn.hovered
                text: I18n.t("Вийти з акаунту", "Sign out")
            }
            background: Rectangle {
                radius: height / 2
                color: signOutCollapsedBtn.hovered ? Theme.alpha(Theme.amber400, 0.14) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
            }
            contentItem: Item {
                clip: true
                Icon {
                    x: Math.round((parent.width - width) / 2)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "log-out"
                    size: 16
                    color: signOutCollapsedBtn.hovered ? Theme.amber300 : Theme.textMuted
                }
            }
        }

        // Quit application (distinct power icon + subtle rose hover, clearly separated from account sign-out)
        AbstractButton {
            id: quitAppBtn
            Layout.fillWidth: true
            implicitHeight: 34
            hoverEnabled: true
            Accessible.name: I18n.t("Вийти з застосунку", "Quit app")
            onClicked: sidebar.quitRequested()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: sidebar.expanded ? "top" : "right"
                delay: 300
                visible: quitAppBtn.hovered
                text: I18n.t("Закрити застосунок", "Quit application") + "  ·  Alt+F4"
            }

            background: Rectangle {
                radius: height / 2
                color: quitAppBtn.hovered ? Theme.alpha(Theme.red500, 0.12) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
            }
            contentItem: Item {
                clip: true
                // Centered when collapsed (at any icon-only width); left-pinned when expanded.
                Icon {
                    x: sidebar.expanded ? 16 : Math.round((parent.width - width) / 2)
                    Behavior on x { enabled: !sidebar.resizing; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    anchors.verticalCenter: parent.verticalCenter
                    name: "power"
                    size: 16
                    color: quitAppBtn.hovered ? Theme.red300 : Theme.textMuted
                }
                AppText {
                    x: 46
                    width: Math.max(0, parent.width - 52)
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: sidebar.expanded ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 190 : 100; easing.type: Easing.OutCubic } }
                    text: I18n.t("Вийти з застосунку", "Quit app")
                    color: quitAppBtn.hovered ? Theme.red300 : Theme.textMuted
                    font.pixelSize: Typography.xs
                    elide: Text.ElideRight
                }
            }
        }

        // Collapse / expand (centered icon + label)
        AbstractButton {
            id: collapse
            Layout.fillWidth: true
            implicitHeight: 34
            hoverEnabled: true
            onClicked: {
                if (sidebar.expanded) {
                    sidebar.collapsedWidth = Theme.sidebarCollapsed
                    sidebar.expanded = false
                } else {
                    sidebar.expandedWidth = Theme.sidebarExpanded
                    sidebar.expanded = true
                }
            }
            Accessible.name: sidebar.expanded
                ? I18n.t("Згорнути меню", "Collapse sidebar")
                : I18n.t("Розгорнути меню", "Expand sidebar")
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                side: sidebar.expanded ? "top" : "right"
                delay: 300
                visible: collapse.hovered
                text: (sidebar.expanded
                    ? I18n.t("Згорнути меню", "Collapse sidebar")
                    : I18n.t("Розгорнути меню", "Expand sidebar")) + "  ·  Ctrl+B"
            }

            background: Rectangle {
                radius: height / 2
                color: collapse.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
            }
            contentItem: Item {
                clip: true
                // Centered when collapsed (at any icon-only width); left-pinned when expanded.
                Icon {
                    x: sidebar.expanded ? 16 : Math.round((parent.width - width) / 2)
                    Behavior on x { enabled: !sidebar.resizing; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-right"
                    size: 16
                    color: collapse.hovered ? Theme.zinc200 : Theme.textMuted
                    rotation: sidebar.expanded ? 180 : 0
                    Behavior on rotation { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                }
                AppText {
                    x: 46
                    width: Math.max(0, parent.width - 52)
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: sidebar.expanded ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: sidebar.expanded ? 190 : 100; easing.type: Easing.OutCubic } }
                    text: I18n.t("Згорнути", "Collapse")
                    color: Theme.textMuted
                    font.pixelSize: Typography.xs
                    elide: Text.ElideRight
                }
            }
        }
    }
}
