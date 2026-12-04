import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Application window. Signed out it shows the sign-in screen; signed in it
// is a sidebar plus the current screen in a rounded content panel. A short
// intro plays on start-up while the saved session is restored.
ApplicationWindow {
    id: rootWindow

    visible: true
    flags: Qt.Window
    visibility: isFullscreen ? Window.FullScreen : Window.Windowed
    width: windowedWidth
    height: windowedHeight
    minimumWidth: 1024
    minimumHeight: 680
    title: "Dev Dialogue"
    color: Theme.zinc950
    font.family: Theme.fontSans

    property bool isFullscreen: true
    property int windowedWidth: 1280
    property int windowedHeight: 820
    property bool isFullscreenTransitioning: false
    property bool targetFullscreenState: true

    function toggleFullscreen() {
        if (fullscreenTransition.running)
            return
        targetFullscreenState = !isFullscreen
        fullscreenTransition.restart()
    }

    SequentialAnimation {
        id: fullscreenTransition

        ScriptAction {
            script: rootWindow.isFullscreenTransitioning = true
        }
        ParallelAnimation {
            NumberAnimation {
                target: windowStage
                property: "scale"
                to: rootWindow.targetFullscreenState ? 0.985 : 1.015
                duration: 70
                easing.type: Easing.OutCubic
            }
        }
        ScriptAction {
            script: {
                rootWindow.isFullscreen = rootWindow.targetFullscreenState
                if (!rootWindow.isFullscreen) {
                    rootWindow.width = rootWindow.windowedWidth
                    rootWindow.height = rootWindow.windowedHeight
                }
                windowStage.scale = rootWindow.targetFullscreenState ? 0.98 : 1.015
            }
        }
        PauseAnimation {
            duration: 20
        }
        ParallelAnimation {
            NumberAnimation {
                target: windowStage
                property: "scale"
                to: 1.0
                duration: 140
                easing.type: Easing.OutCubic
            }
        }
        ScriptAction {
            script: rootWindow.isFullscreenTransitioning = false
        }
    }

    onWidthChanged: {
        if (!isFullscreen && visibility === Window.Windowed && width >= minimumWidth)
            windowedWidth = width
    }
    onHeightChanged: {
        if (!isFullscreen && visibility === Window.Windowed && height >= minimumHeight)
            windowedHeight = height
    }

    // The account page is not part of NavigationViewModel; it is a local
    // overlay page that closes whenever the view model navigates.
    property bool accountOpen: false
    property bool debugOpen: false
    property bool localModelWarningOpen: false
    property bool localModelWarningDismissed: false
    property bool updateToastShown: false
    readonly property bool hideSidebarForChat: authVM.isAuthenticated
        && pageIndex === 3
        && chatRoomView.chatOpen
        && !accountOpen
    readonly property bool avatarSurfaceActive: authVM.isAuthenticated
        && pageIndex === 3
        && !localModelWarningOpen
        && !isFullscreenTransitioning
        && (!backendVM.isOffline || avatarHost.ready)

    function toggleDebug() {
        debugOpen = !debugOpen
    }

    function openServicesManager() {
        backendVM.checkAllServices()
        localModelWarningDismissed = false
        localModelWarningOpen = true
    }

    function syncAvatarPreferences() {
        avatarHost.setVolume(chatVM.avatarVolume)
        avatarHost.setMuted(chatVM.avatarMuted)
        avatarHost.setOutputMode(chatVM.avatarOutputMode)
        avatarHost.setSoundEffect(chatVM.avatarSoundEffect)
        avatarHost.setVoice(chatVM.avatarVoice)
        avatarHost.setGender(chatVM.avatarGender)
        avatarHost.setPreset(chatVM.avatarPreset)
        avatarHost.setAccessory("Hat", chatVM.hatVisible)
        avatarHost.setAccessory("Glasses", chatVM.glassesVisible)
        avatarHost.setAccessory("Tie", chatVM.tieVisible)
        avatarHost.setAccessory("Horns", chatVM.hornsVisible)
        avatarHost.setAccessory("Halo", chatVM.haloVisible)
    }

    // Stack index per NavigationViewModel::ViewIndex. Landing (0) has no
    // screen in the app and shows Home.
    readonly property int pageIndex: accountOpen ? (pages.count - 1)
        : (navVM.currentViewIndex === 0 ? 1 : navVM.currentViewIndex)

    readonly property string sidebarSection: {
        if (accountOpen) return "account"
        switch (pageIndex) {
        case 1: return "home"
        case 2: return "setup"
        case 3: return "session"
        case 4: return "home"
        case 5: return "admin"
        case 6: return "preparation"
        case 7: return "training"
        case 8: return "study_plan"
        case 9: return "daily"
        case 10: return "achievements"
        case 11: return "progress"
        case 12: return "library"
        default: return ""
        }
    }

    function go(target) {
        accountOpen = target === "account"
        switch (target) {
        case "home": navVM.navigateToDashboard(); break
        case "setup": navVM.navigateToSetup(); break
        case "preparation": navVM.navigateToPreparation(); break
        case "training": navVM.navigateToTraining(); break
        case "study_plan": navVM.navigateToStudyPlan(); break
        case "daily": navVM.navigateToDailyQuestion(); break
        case "achievements": navVM.navigateToAchievements(); break
        case "progress": navVM.navigateToAnalytics(); break
        case "library": navVM.navigateToLibrary(); break
        case "session":
            if (chatVM.hasActiveSession) {
                backendVM.ensureAllServicesRunning()
                if (!avatarHost.ready)
                    avatarHost.reload()
                navVM.navigateToChat(chatVM.interviewId)
            }
            break
        case "admin":
            if (authVM.isAdmin && authVM.isAdminViewActive)
                navVM.navigateToAdmin()
            break
        }
    }

    Connections {
        target: navVM
        function onCurrentViewIndexChanged() {
            rootWindow.accountOpen = false
            if (authVM.isAuthenticated && rootWindow.sidebarSection !== "")
                achievementsVM.recordTabVisited(rootWindow.sidebarSection)
        }
    }

    // Leaving the admin view (or losing the role) must not leave the
    // question bank on screen.
    Connections {
        target: authVM
        function onAdminViewChanged() {
            if (!authVM.isAdminViewActive && navVM.currentViewIndex === 5)
                navVM.navigateToDashboard()
        }
        function onAuthStateChanged() {
            if (!authVM.isAuthenticated) {
                rootWindow.accountOpen = false
                rootWindow.localModelWarningOpen = false
                navVM.navigateToDashboard()
            } else {
                if (!authVM.isAdmin && navVM.currentViewIndex === 5)
                    navVM.navigateToDashboard()
                backendVM.refreshLocalModelStatus()
                if (rootWindow.sidebarSection !== "")
                    achievementsVM.recordTabVisited(rootWindow.sidebarSection)
            }
        }
        function onErrorOccurred(error) {
            if (error !== "" && authVM.isAuthenticated)
                toast.show(error, "info")
        }
    }

    // Window mode, size and sidebar state survive restarts.
    Settings {
        category: "window"
        property alias isFullscreen: rootWindow.isFullscreen
        property alias windowedWidth: rootWindow.windowedWidth
        property alias windowedHeight: rootWindow.windowedHeight
        property alias sidebarExpanded: sidebar.expanded
    }

    property bool appliedSavedDevAiMode: false
    property bool devSettingsLoaded: false

    // F12 Dev Inspector & 3D Avatar studio settings survive restarts and rebuilds.
    Settings {
        id: devSettings
        category: "dev"
        property string aiProvider: ""
        property bool bypassLocalModels: false
        property bool hasSavedAiMode: false
        property string avatarOutputMode: "voice"
        property string avatarSoundEffect: "dialogue_blip_soft.wav"
        property string avatarVoice: "uk-UA-OstapNeural"
        property string avatarGender: "Male"
        property string avatarPreset: "realistic"
        property real avatarVolume: 0.85
        property bool avatarMuted: false
        property bool hatVisible: false
        property bool glassesVisible: false
        property bool tieVisible: false
        property bool hornsVisible: false
        property bool haloVisible: false
    }

    function restoreDevAvatarSettings() {
        chatVM.setAvatarOutputMode(devSettings.avatarOutputMode)
        chatVM.setAvatarSoundEffect(devSettings.avatarSoundEffect)
        chatVM.setAvatarVoice(devSettings.avatarVoice)
        chatVM.setAvatarGender(devSettings.avatarGender)
        chatVM.setAvatarPreset(devSettings.avatarPreset)
        chatVM.setAvatarVolume(devSettings.avatarVolume)
        chatVM.setAvatarMuted(devSettings.avatarMuted)
        chatVM.setAccessoryVisible("Hat", devSettings.hatVisible)
        chatVM.setAccessoryVisible("Glasses", devSettings.glassesVisible)
        chatVM.setAccessoryVisible("Tie", devSettings.tieVisible)
        chatVM.setAccessoryVisible("Horns", devSettings.hornsVisible)
        chatVM.setAccessoryVisible("Halo", devSettings.haloVisible)
        devSettingsLoaded = true
    }

    // Sample content shown without a backend follows the interface language.
    Binding { target: reportVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: adminVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: preparationVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: trainingVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: studyPlanVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: dailyVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: achievementsVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: analyticsVM; property: "uiLanguage"; value: I18n.language }
    Binding { target: libraryVM; property: "uiLanguage"; value: I18n.language }

    Connections {
        target: achievementsVM
        function onAchievementUnlockedToast(message) {
            if (authVM.isAuthenticated && message !== "")
                toast.show(message, "success")
        }
    }

    Component.onCompleted: {
        restoreDevAvatarSettings()
        if (navVM.currentViewIndex === 0)
            navVM.navigateToDashboard()
        backendVM.ensureAllServicesRunning()
        backendVM.checkForUpdates(true)
        avatarHost.attachToWindow(rootWindow, "")
        if (!backendVM.isOffline && devSettings.hasSavedAiMode && !rootWindow.appliedSavedDevAiMode && devSettings.aiProvider !== "") {
            rootWindow.appliedSavedDevAiMode = true
            backendVM.switchAiMode(devSettings.aiProvider, devSettings.bypassLocalModels)
        }
    }

    Connections {
        target: avatarHost
        function onReadyChanged() {
            if (avatarHost.ready)
                rootWindow.syncAvatarPreferences()
        }
    }

    Connections {
        target: chatVM
        function onBusyChanged() {
            if (!chatVM.isBusy && authVM.isAuthenticated && !backendVM.isOffline)
                backendVM.refreshDebugInfo()
        }
        function onSessionChanged() {
            if (chatVM.hasActiveSession && authVM.isAuthenticated && !backendVM.isOffline)
                backendVM.refreshDebugInfo()
        }
        function onAvatarSpeakRequested(text, emotion, actionsSequence, uiCommands) {
            avatarHost.speak(text, emotion, actionsSequence, uiCommands, chatVM.avatarVoice, chatVM.avatarGender)
        }
        function onAvatarReactRequested(emotion, actionsSequence, uiCommands) {
            avatarHost.react(emotion, actionsSequence, uiCommands, chatVM.avatarGender)
        }
        function onAvatarSpeechStopRequested() {
            avatarHost.stopSpeech()
        }
        function onAvatarVolumeChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarVolume = chatVM.avatarVolume
            avatarHost.setVolume(chatVM.avatarVolume)
        }
        function onAvatarMutedChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarMuted = chatVM.avatarMuted
            avatarHost.setMuted(chatVM.avatarMuted)
        }
        function onAvatarOutputModeChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarOutputMode = chatVM.avatarOutputMode
            avatarHost.setOutputMode(chatVM.avatarOutputMode)
        }
        function onAvatarSoundEffectChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarSoundEffect = chatVM.avatarSoundEffect
            avatarHost.setSoundEffect(chatVM.avatarSoundEffect)
        }
        function onAvatarVoiceChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarVoice = chatVM.avatarVoice
            avatarHost.setVoice(chatVM.avatarVoice)
        }
        function onAvatarGenderChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarGender = chatVM.avatarGender
            avatarHost.setGender(chatVM.avatarGender)
        }
        function onAvatarPresetChanged() {
            if (rootWindow.devSettingsLoaded) devSettings.avatarPreset = chatVM.avatarPreset
            avatarHost.setPreset(chatVM.avatarPreset)
        }
        function onAvatarWardrobeChanged() {
            if (rootWindow.devSettingsLoaded) {
                devSettings.hatVisible = chatVM.hatVisible
                devSettings.glassesVisible = chatVM.glassesVisible
                devSettings.tieVisible = chatVM.tieVisible
                devSettings.hornsVisible = chatVM.hornsVisible
                devSettings.haloVisible = chatVM.haloVisible
            }
            avatarHost.setAccessory("Hat", chatVM.hatVisible)
            avatarHost.setAccessory("Glasses", chatVM.glassesVisible)
            avatarHost.setAccessory("Tie", chatVM.tieVisible)
            avatarHost.setAccessory("Horns", chatVM.hornsVisible)
            avatarHost.setAccessory("Halo", chatVM.haloVisible)
        }
    }

    Connections {
        target: backendVM
        function onStatusChanged() {
            if (!backendVM.isOffline) {
                if (devSettings.hasSavedAiMode && !rootWindow.appliedSavedDevAiMode && devSettings.aiProvider !== "") {
                    rootWindow.appliedSavedDevAiMode = true
                    backendVM.switchAiMode(devSettings.aiProvider, devSettings.bypassLocalModels)
                } else {
                    backendVM.refreshLocalModelStatus()
                }
                if (!avatarHost.ready)
                    avatarHost.reload()
            } else {
                rootWindow.appliedSavedDevAiMode = false
            }
        }
        function onAvatarReloadRequested() {
            avatarHost.reload()
        }
        function onUpdateStateChanged() {
            if (backendVM.updateAvailable && !rootWindow.updateToastShown && !backendVM.isUpdating) {
                rootWindow.updateToastShown = true
                toast.show(
                    qsTr("Вийшла нова версія %1 (%2) — потрібно оновитись").arg(backendVM.latestVersion).arg(backendVM.latestCommit),
                    "info",
                    qsTr("Оновити"),
                    () => backendVM.installUpdate()
                )
            }
        }
        function onLocalModelChanged() {
            if (backendVM.localModelReady && !backendVM.isOffline) {
                // Keep manual dialog open if user opened it explicitly, only auto-clear warning flag
                rootWindow.localModelWarningDismissed = false
            } else if (authVM.isAuthenticated && backendVM.localModelChecked && !backendVM.localModelReady && !rootWindow.localModelWarningDismissed) {
                rootWindow.localModelWarningOpen = true
            }
        }
    }

    Connections {
        target: setupVM
        function onLocalModelRequired() {
            rootWindow.localModelWarningDismissed = false
            rootWindow.localModelWarningOpen = true
        }
    }

    Connections {
        target: chatVM
        function onLocalModelRequired() {
            rootWindow.localModelWarningDismissed = false
            rootWindow.localModelWarningOpen = true
        }
    }

    Connections {
        target: reportVM
        function onPdfExported(filePath) {
            toast.show(qsTr("PDF report saved: %1").arg(filePath), "success", qsTr("Open"),
                       () => reportVM.openLastPdf())
        }
        function onPdfExportFailed(error) {
            toast.show(error, "error")
        }
    }

    // ---------------------------------------------------------- Shortcuts
    Shortcut {
        sequence: "Ctrl+1"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("home")
    }
    Shortcut {
        sequences: ["Ctrl+N", "Ctrl+2"]
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("setup")
    }
    Shortcut {
        sequences: ["Ctrl+P"]
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("preparation")
    }
    Shortcut {
        sequence: "Ctrl+4"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("training")
    }
    Shortcut {
        sequence: "Ctrl+5"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("study_plan")
    }
    Shortcut {
        sequence: "Ctrl+6"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("daily")
    }
    Shortcut {
        sequence: "Ctrl+7"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("achievements")
    }
    Shortcut {
        sequence: "Ctrl+8"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("progress")
    }
    Shortcut {
        sequence: "Ctrl+9"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("library")
    }
    Shortcut {
        sequence: "Ctrl+3"
        enabled: authVM.isAuthenticated && chatVM.hasActiveSession
        onActivated: rootWindow.go("session")
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: authVM.isAuthenticated
        onActivated: rootWindow.go("account")
    }
    Shortcut {
        sequence: "Ctrl+B"
        enabled: authVM.isAuthenticated
        onActivated: sidebar.expanded = !sidebar.expanded
    }
    Shortcut {
        sequences: ["F12", "Ctrl+D"]
        onActivated: rootWindow.toggleDebug()
    }
    Shortcut {
        sequence: "F11"
        onActivated: rootWindow.toggleFullscreen()
    }
    Shortcut {
        sequence: "Delete"
        // Allow Delete to work normally when typing inside a text field or text area
        enabled: !(rootWindow.activeFocusItem && (rootWindow.activeFocusItem.cursorVisible !== undefined))
        onActivated: rootWindow.toggleDebug()
    }

    Item {
        id: windowStage
        anchors.fill: parent
        transformOrigin: Item.Center

        // ---------------------------------------------------------- Backdrop
        GlowBlob {
            width: 900
            height: 520
            x: parent.width * 0.55 - width / 2
            y: -300
            color: Theme.blue600
            strength: 0.10
        }

        // ------------------------------------------------------------- Shell
        Item {
            id: shell
            anchors.fill: parent
            anchors.margins: Theme.windowGap
            visible: authVM.isAuthenticated

            Sidebar {
                id: sidebar
                visible: !rootWindow.hideSidebarForChat
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                current: rootWindow.sidebarSection
                onNavigate: (target) => rootWindow.go(target)
                onOpenServicesRequested: rootWindow.openServicesManager()
            }

            Rectangle {
                id: contentPanel
                anchors.left: rootWindow.hideSidebarForChat ? shell.left : sidebar.right
                anchors.leftMargin: rootWindow.hideSidebarForChat ? 0 : Theme.windowGap
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                radius: Theme.radiusXl
                color: "#0e0e11"
                border.width: 1
                border.color: Theme.borderGlass
                clip: true

                StackLayout {
                    id: pages
                    anchors.fill: parent
                    anchors.margins: 1
                    currentIndex: rootWindow.pageIndex

                    Item {}              // 0: Landing, not used in the app
                    DashboardView {}     // 1
                    SetupView {}         // 2
                    ChatRoomView {
                        id: chatRoomView
                        avatarAllowed: rootWindow.avatarSurfaceActive
                        sidebarExpanded: sidebar.expanded
                        onDebugRequested: rootWindow.toggleDebug()
                    }      // 3
                    ReportView {}        // 4
                    AdminView {}         // 5
                    PreparationView {}     // 6
                    TrainingView {}        // 7
                    StudyPlanView {}       // 8
                    DailyQuestionView {}   // 9
                    AchievementsView {}    // 10
                    AnalyticsView {}       // 11
                    LibraryView {}         // 12
                    AccountView {}         // 13: local page, see accountOpen
                }
            }
        }

        LoginView {
            anchors.fill: parent
            visible: !authVM.isAuthenticated
            onNotify: (message, tone) => toast.show(message, tone)
        }
    }

    Toast {
        id: toast
        z: 2000
    }
    Connections {
        target: adminVM
        function onQuestionDeleted(topic) {
            toast.show(qsTr("Question \u201c%1\u201d deleted").arg(topic), "info", qsTr("Undo"),
                       () => adminVM.undoDelete())
        }
        function onQuestionDeleteFailed(topic, reason) {
            toast.show(reason !== ""
                       ? qsTr("\u201c%1\u201d was not deleted: %2").arg(topic).arg(reason)
                       : qsTr("\u201c%1\u201d was not deleted: the server could not be reached.").arg(topic),
                       "error")
        }
        function onDeletesSettled() {
            if (rootWindow.closeAfterDeletes)
                rootWindow.close()
        }
    }

    // A question deleted moments ago is still inside its undo window and the
    // server does not know yet. Closing sends the delete and waits for the
    // answer (a few seconds at most) so the question does not come back.
    property bool closeAfterDeletes: false
    onClosing: (close) => {
        if (!closeAfterDeletes && adminVM.sendPendingDeletes()) {
            close.accepted = false
            closeAfterDeletes = true
            closeAnyway.start()
        }
    }
    Timer {
        id: closeAnyway
        interval: 4000
        onTriggered: rootWindow.close()
    }

    LocalModelOverlay {
        open: rootWindow.localModelWarningOpen
        onCloseRequested: {
            rootWindow.localModelWarningDismissed = true
            rootWindow.localModelWarningOpen = false
        }
    }

    DebugOverlay {
        transientParent: rootWindow
        open: rootWindow.debugOpen
        dockRight: rootWindow.pageIndex === 3
        onCloseRequested: rootWindow.debugOpen = false
        onAiSettingsChosen: (provider, bypassLocalModels) => {
            devSettings.aiProvider = provider
            devSettings.bypassLocalModels = bypassLocalModels
            devSettings.hasSavedAiMode = true
            rootWindow.appliedSavedDevAiMode = true
        }
    }

    SplashOverlay {
        anchors.fill: parent
    }

    SystemMonitorWindow {}
}
