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
    // Starts in fullscreen by default; persisted locally so the last state is restored on relaunch.
    // F11 switches between fullscreen and maximized windowed mode.
    visibility: isFullscreen ? Window.FullScreen : Window.Maximized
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
    property bool targetFullscreenState: false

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
    property bool settingsOpen: false
    property bool debugOpen: false
    property bool localModelWarningOpen: false
    property bool localModelWarningDismissed: false
    property bool updateToastShown: false
    property bool profilePromptToastShown: false
    property var inspectedAchievement: null
    property var inspectedAchievementTarget: null
    readonly property string poppedBadgeId: inspectedAchievement ? (inspectedAchievement.id || "") : ""
    property string badgeSheenId: ""
    property int badgeSheenTick: 0

    function triggerBadgeReturnSheen(achId) {
        if (!achId || achId === "") return
        badgeSheenId = achId
        badgeSheenTick += 1
    }

    readonly property bool canShowModelToasts: (authVM.isAuthenticated || authVM.isOfflineGuest) && !authVM.isLoginModalOpen

    function notify(message, tone, actionLabel, onAction, options) {
        toast.show(message, tone, actionLabel, onAction, options)
    }

    function dismissModelToasts() {
        toast.dismissByKey("local_model_missing")
        toast.dismissByKey("adaptive_profile_prompt")
        toast.dismissByKey("local_model_error")
        toast.dismissByKey("local_model_ready")
    }

    function showLocalModelMissingToast() {
        if (!rootWindow.canShowModelToasts)
            return
        toast.show(
            I18n.t("Локальна модель ще не завантажена — оберіть та завантажте модель", "Local model not downloaded yet — choose & download a model"),
            "warning",
            I18n.t("Обрати модель", "Select model"),
            () => rootWindow.openProfileTab(2),
            { persistent: true, dedupeKey: "local_model_missing" }
        )
    }

    function showAdaptiveProfilePromptToast() {
        if (!rootWindow.canShowModelToasts || backendVM.hasUserProfile || rootWindow.profilePromptToastShown)
            return
        rootWindow.profilePromptToastShown = true
        toast.show(
            I18n.t("Модель готова — налаштуйте адаптивний профіль", "Model ready — configure your adaptive profile"),
            "info",
            I18n.t("Налаштувати", "Configure"),
            () => {
                rootWindow.openProfileTab(2)
                accountView.pulseAdaptiveSection()
            },
            { persistent: true, dedupeKey: "adaptive_profile_prompt" }
        )
    }

    function syncModelToastsForCurrentState() {
        if (!rootWindow.canShowModelToasts || !backendVM.localModelRequired)
            return
        if (backendVM.modelState === "missing") {
            rootWindow.showLocalModelMissingToast()
        } else if (backendVM.modelState === "ready") {
            rootWindow.showAdaptiveProfilePromptToast()
        } else if (backendVM.modelState === "error") {
            toast.show(
                backendVM.localModelError !== ""
                    ? I18n.t("Помилка моделі: %1", "Model error: %1").arg(backendVM.localModelError)
                    : I18n.t("Не вдалося запустити модель", "Failed to load model"),
                "error",
                I18n.t("Налаштувати", "Settings"),
                () => rootWindow.openProfileTab(2),
                { persistent: true, dedupeKey: "local_model_error" }
            )
        }
    }

    // Re-remind every 5 minutes if the user dismissed the toast and still has no model.
    Timer {
        id: localModelReminderTimer
        interval: 5 * 60 * 1000
        repeat: true
        running: backendVM.modelState === "missing"
            && backendVM.localModelRequired
            && !backendVM.isDownloadingModel
            && rootWindow.canShowModelToasts
        onTriggered: rootWindow.showLocalModelMissingToast()
    }

    function inspectAchievement(ach, sourceItem) {
        if (sourceItem && typeof sourceItem.mapToItem === "function") {
            const p = sourceItem.mapToItem(achievementInspectModal, sourceItem.width / 2, sourceItem.height / 2)
            rootWindow.inspectedAchievementTarget = {
                cx: p.x,
                cy: p.y,
                size: Math.min(sourceItem.width, sourceItem.height)
            }
        } else {
            rootWindow.inspectedAchievementTarget = null
        }
        rootWindow.inspectedAchievement = ach
    }

    function openProfileTab(tabIndex) {
        if (tabIndex === 2 || tabIndex === 3) {
            accountView.settingsMode = true
            accountView.activeTab = tabIndex
            accountOpen = false
            settingsOpen = true
        } else {
            accountView.settingsMode = false
            accountView.activeTab = tabIndex
            settingsOpen = false
            accountOpen = true
        }
    }
    readonly property bool hideSidebarForChat: pageIndex === 3
        && chatRoomView.chatOpen
        && !accountOpen
        && !settingsOpen
    readonly property bool avatarSurfaceActive: pageIndex === 3
        && !localModelWarningOpen
        && !backendVM.isUpdating
        && !isFullscreenTransitioning
        && (!backendVM.isOffline || avatarHost.ready)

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
    readonly property int pageIndex: (accountOpen || settingsOpen) ? (pages.count - 1)
        : (navVM.currentViewIndex === 0 ? 1 : navVM.currentViewIndex)

    readonly property string sidebarSection: {
        if (settingsOpen) return "settings"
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
        case 11: return "leaderboard"
        case 12: return "library"
        default: return ""
        }
    }

    function openLeaderboardTab(mode) {
        if (mode && mode !== "")
            leaderboardVM.mode = mode
        go("leaderboard")
    }

    function go(target) {
        if (target === "account") {
            accountView.settingsMode = false
            if (accountView.activeTab !== 0 && accountView.activeTab !== 1)
                accountView.resetToTabInstant(0)
            settingsOpen = false
            accountOpen = true
            return
        }
        if (target === "settings") {
            accountView.settingsMode = true
            if (accountView.activeTab !== 2 && accountView.activeTab !== 3)
                accountView.activeTab = 3
            accountOpen = false
            settingsOpen = true
            return
        }
        accountOpen = false
        settingsOpen = false
        switch (target) {
        case "home": navVM.navigateToDashboard(); break
        case "setup": navVM.navigateToSetup(); break
        case "preparation":
            studyPlanVM.openCreatePlan()
            navVM.navigateToStudyPlan()
            break
        case "training": navVM.navigateToTraining(); break
        case "study_plan": navVM.navigateToStudyPlan(); break
        case "daily": navVM.navigateToDailyQuestion(); break
        case "achievements":
            leaderboardVM.mode = "achievements"
            navVM.navigateToAnalytics()
            break
        case "leaderboard": navVM.navigateToAnalytics(); break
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
            rootWindow.settingsOpen = false
            if (rootWindow.sidebarSection !== "")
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
            if (!authVM.isAdmin && navVM.currentViewIndex === 5)
                navVM.navigateToDashboard()
            if (authVM.isAuthenticated || authVM.isOfflineGuest) {
                rootWindow.accountOpen = false
                rootWindow.settingsOpen = false
                navVM.navigateToDashboard()
                Qt.callLater(() => {
                    rootWindow.syncModelToastsForCurrentState()
                    backendVM.refreshLocalModelStatus()
                    if (rootWindow.sidebarSection !== "")
                        achievementsVM.recordTabVisited(rootWindow.sidebarSection)
                })
            } else {
                rootWindow.accountOpen = false
                rootWindow.settingsOpen = false
                rootWindow.profilePromptToastShown = false
                rootWindow.dismissModelToasts()
                Qt.callLater(() => backendVM.refreshLocalModelStatus())
            }
        }
        function onErrorOccurred(error) {
            if (error !== "" && !authVM.isLoginModalOpen)
                toast.show(error, "info")
        }
    }

    // Window size, fullscreen state, and sidebar state survive restarts.
    Settings {
        category: "window"
        property alias isFullscreen: rootWindow.isFullscreen
        property alias windowedWidth: rootWindow.windowedWidth
        property alias windowedHeight: rootWindow.windowedHeight
        property alias sidebarExpanded: sidebar.expanded
        property alias sidebarWidth: sidebar.expandedWidth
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

    // Smooth language switch state (avoids freezing the UI with 10 simultaneous VM rebuilds)
    property real langContentOpacity: 1.0
    property string pendingUiLanguage: ""
    property var langVmQueue: []

    function applyVmLanguage(vmName, lang) {
        switch (vmName) {
        case "report": reportVM.uiLanguage = lang; break
        case "admin": adminVM.uiLanguage = lang; break
        case "preparation": preparationVM.uiLanguage = lang; break
        case "training": trainingVM.uiLanguage = lang; break
        case "study_plan": studyPlanVM.uiLanguage = lang; break
        case "daily": dailyVM.uiLanguage = lang; break
        case "achievements": achievementsVM.uiLanguage = lang; break
        case "analytics": analyticsVM.uiLanguage = lang; break
        case "library": libraryVM.uiLanguage = lang; break
        case "leaderboard": leaderboardVM.uiLanguage = lang; break
        }
    }

    function applyAllVmLanguagesNow(lang) {
        const all = ["report", "admin", "preparation", "training", "study_plan",
                     "daily", "achievements", "analytics", "library", "leaderboard"]
        for (let i = 0; i < all.length; ++i)
            applyVmLanguage(all[i], lang)
    }

    function scheduleLanguageTransition(lang) {
        const normalized = (lang === "en") ? "en" : "uk"
        if (I18n.language === normalized && pendingUiLanguage === "")
            return
        pendingUiLanguage = normalized
        langVmSyncTimer.stop()
        langFadeAnim.restart()
    }

    Timer {
        id: langVmSyncTimer
        interval: 22
        repeat: true
        onTriggered: {
            if (rootWindow.langVmQueue.length === 0) {
                stop()
                return
            }
            const next = rootWindow.langVmQueue.shift()
            rootWindow.applyVmLanguage(next, I18n.language)
        }
    }

    SequentialAnimation {
        id: langFadeAnim
        // Smooth fade-out (skipped on WebView2 interview screen so native video surface never flashes)
        NumberAnimation {
            target: rootWindow
            property: "langContentOpacity"
            to: (rootWindow.pageIndex === 3 && !rootWindow.accountOpen && !rootWindow.settingsOpen) ? 1.0 : 0.08
            duration: 240
            easing.type: Easing.InOutSine
        }
        ScriptAction {
            script: {
                const target = rootWindow.pendingUiLanguage
                if (target !== "") {
                    I18n.setLanguage(target)
                    // Update the currently visible tab's ViewModel first so it looks instant when fading back in.
                    const all = ["report", "admin", "preparation", "training", "study_plan",
                                 "daily", "achievements", "analytics", "library", "leaderboard"]
                    const priority = rootWindow.accountOpen
                        ? (accountView.activeTab === 1 ? "analytics" : "achievements")
                        : (rootWindow.sidebarSection === "home" ? "analytics" : rootWindow.sidebarSection)
                    const rest = []
                    let priorityMatched = false
                    for (let i = 0; i < all.length; ++i) {
                        if (all[i] === priority) {
                            priorityMatched = true
                            rootWindow.applyVmLanguage(all[i], target)
                        } else {
                            rest.push(all[i])
                        }
                    }
                    if (!priorityMatched && rest.length > 0)
                        rootWindow.applyVmLanguage(rest.shift(), target)
                    rootWindow.langVmQueue = rest
                    langVmSyncTimer.restart()
                    rootWindow.pendingUiLanguage = ""
                }
            }
        }
        NumberAnimation {
            target: rootWindow
            property: "langContentOpacity"
            to: 1.0
            duration: 380
            easing.type: Easing.InOutSine
        }
    }

    Binding { target: dailyVM; property: "modelLanguage"; value: settingsVM.modelLanguage }

    function syncAvatarVoiceForModelLanguage(lang) {
        const isEn = (lang || "").toLowerCase().startsWith("en")
        const isFemale = chatVM.avatarGender === "Female"
        const currentVoice = chatVM.avatarVoice || ""
        if (isEn && currentVoice.startsWith("uk-")) {
            chatVM.setAvatarVoice(isFemale ? "en-US-AvaNeural" : "en-US-AndrewNeural")
        } else if (!isEn && currentVoice.startsWith("en-")) {
            chatVM.setAvatarVoice(isFemale ? "uk-UA-PolinaNeural" : "uk-UA-OstapNeural")
        }
    }

    Connections {
        target: settingsVM
        function onLanguageSettingsChanged() {
            rootWindow.scheduleLanguageTransition(settingsVM.uiLanguage)
            setupVM.language = settingsVM.modelLanguage
            rootWindow.syncAvatarVoiceForModelLanguage(settingsVM.modelLanguage)
        }
    }

    Connections {
        target: achievementsVM
        function onAchievementUnlockedToast(message) {
            if (message !== "" && rootWindow.pageIndex === 3)
                toast.show(message, "success")
        }
        function onAchievementUnlockedBanner(achievement) {
            // Avoid interrupting an active interview mid-sentence: show compact banner
            // whose click launches the full celebration modal. Everywhere else, celebrate immediately!
            if (rootWindow.pageIndex === 3 || authVM.isLoginModalOpen) {
                achievementBanner.show(achievement)
            } else {
                achievementInspectModal.openWithCelebration(achievement)
            }
        }
    }

    Component.onCompleted: {
        I18n.setLanguage(settingsVM.uiLanguage)
        applyAllVmLanguagesNow(settingsVM.uiLanguage)
        setupVM.language = settingsVM.modelLanguage
        restoreDevAvatarSettings()
        rootWindow.syncAvatarVoiceForModelLanguage(settingsVM.modelLanguage)
        if (navVM.currentViewIndex === 0)
            navVM.navigateToDashboard()
        backendVM.ensureAllServicesRunning()
        backendVM.refreshLocalModelStatus()
        backendVM.checkForUpdates(true)
        backendVM.refreshFeatureFlags()
        avatarHost.attachToWindow(rootWindow, "")
        if (rootWindow.sidebarSection !== "")
            achievementsVM.recordTabVisited(rootWindow.sidebarSection)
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
                backendVM.refreshLocalModelStatus()
                if (!avatarHost.ready)
                    avatarHost.reload()
            }
        }
        function onAvatarReloadRequested() {
            avatarHost.reload()
        }
        function onUpdateStateChanged() {
            if (backendVM.updateAvailable && !rootWindow.updateToastShown && !backendVM.isUpdating) {
                rootWindow.updateToastShown = true
                const targetVersion = backendVM.latestVersion
                toast.show(
                    I18n.t("Доступна нова версія v%1", "New version v%1 is available").arg(targetVersion),
                    "info",
                    I18n.t("Оновити", "Update"),
                    () => backendVM.installUpdate(),
                    {
                        persistent: true,
                        dedupeKey: "app_update",
                        secondaryActionLabel: I18n.t("Пропустити цю версію", "Skip this version"),
                        onSecondaryAction: () => backendVM.skipUpdateVersion(targetVersion)
                    }
                )
            }
        }
        function onModelStateTransitioned(state, detail) {
            if (!rootWindow.canShowModelToasts)
                return
            if (state === "ready") {
                toast.dismissByKey("local_model_missing")
                toast.dismissByKey("local_model_error")
                toast.show(
                    I18n.t("Модель %1 завантажено і готово до роботи", "Model %1 loaded and ready").arg(detail),
                    "success",
                    "",
                    null,
                    { dedupeKey: "local_model_ready" }
                )
                Qt.callLater(() => rootWindow.showAdaptiveProfilePromptToast())
            } else if (state === "missing") {
                rootWindow.showLocalModelMissingToast()
            } else if (state === "error") {
                toast.show(detail !== ""
                           ? I18n.t("Помилка моделі: %1", "Model error: %1").arg(detail)
                           : I18n.t("Не вдалося запустити модель", "Failed to load model"),
                           "error",
                           I18n.t("Налаштувати", "Settings"),
                           () => rootWindow.openProfileTab(2),
                           { persistent: true, dedupeKey: "local_model_error" })
            }
        }
        function onLocalModelChanged() {
            if (backendVM.localModelReady && !backendVM.isOffline) {
                rootWindow.localModelWarningDismissed = false
                rootWindow.localModelWarningOpen = false
            }
        }
    }

    Connections {
        target: setupVM
        function onLocalModelRequired() {
            rootWindow.openProfileTab(2)
            toast.show(I18n.t("Оберіть та завантажте локальну модель перед початком співбесіди", "Select and download a local model before starting an interview"), "info")
        }
    }

    Connections {
        target: chatVM
        function onLocalModelRequired() {
            rootWindow.openProfileTab(2)
            toast.show(I18n.t("Оберіть та завантажте локальну модель", "Select and download a local model"), "info")
        }
    }

    Connections {
        target: reportVM
        function onPdfExported(filePath) {
            toast.show(I18n.t("PDF збережено: %1", "PDF report saved: %1").arg(filePath), "success", I18n.t("Відкрити", "Open"),
                       () => reportVM.openLastPdf())
        }
        function onPdfExportFailed(error) {
            toast.show(error, "error")
        }
    }

    // ---------------------------------------------------------- Shortcuts
    Shortcut {
        sequence: "Ctrl+1"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("home")
    }
    Shortcut {
        sequence: "Ctrl+2"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("setup")
    }
    Shortcut {
        sequences: ["Ctrl+P"]
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("preparation")
    }
    Shortcut {
        sequence: "Ctrl+3"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("training")
    }
    Shortcut {
        sequence: "Ctrl+4"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("study_plan")
    }
    Shortcut {
        sequence: "Ctrl+5"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("daily")
    }
    Shortcut {
        sequence: "Ctrl+6"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("library")
    }
    Shortcut {
        sequence: "Ctrl+7"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("leaderboard")
    }
    Shortcut {
        sequence: "Ctrl+8"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("settings")
    }
    Shortcut {
        sequence: "Ctrl+9"
        enabled: !authVM.isLoginModalOpen && chatVM.hasActiveSession
        onActivated: rootWindow.go("session")
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: !authVM.isLoginModalOpen
        onActivated: rootWindow.go("account")
    }
    Shortcut {
        sequence: "Ctrl+B"
        enabled: !authVM.isLoginModalOpen
        onActivated: sidebar.expanded = !sidebar.expanded
    }
    Shortcut {
        sequence: "F11"
        onActivated: rootWindow.toggleFullscreen()
    }
    Shortcut {
        sequence: "F12"
        onActivated: rootWindow.debugOpen = !rootWindow.debugOpen
    }
    Shortcut {
        sequence: "Ctrl+D"
        onActivated: rootWindow.debugOpen = !rootWindow.debugOpen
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
            visible: !authVM.requiresAuth

            Sidebar {
                id: sidebar
                visible: !rootWindow.hideSidebarForChat
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                opacity: rootWindow.langContentOpacity
                current: rootWindow.sidebarSection
                onNavigate: (target) => rootWindow.go(target)
                onOpenModelSettings: rootWindow.openProfileTab(2)
                onQuitRequested: rootWindow.confirmExitOpen = true
            }

            // Centered resize handle sitting right inside the gap between Sidebar and contentPanel.
            // Tracks cursor 1:1 continuously across [collapsed..max] with zero jump; labels fade
            // smoothly at 152px, and releasing gently settles into the nearest clean resting width.
            MouseArea {
                id: sidebarResizeHandle
                visible: !rootWindow.hideSidebarForChat
                anchors.left: sidebar.right
                anchors.right: contentPanel.left
                anchors.top: shell.top
                anchors.bottom: shell.bottom
                z: 10
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                property real startX: 0
                property int startW: Theme.sidebarExpanded

                function finishDrag() {
                    if (sidebar.dragWidth < 152) {
                        sidebar.collapsedWidth = Math.max(Theme.sidebarCollapsed, Math.min(151, sidebar.dragWidth))
                        sidebar.expanded = false
                    } else {
                        sidebar.expandedWidth = Math.max(sidebar.minExpandedWidth, Math.min(sidebar.maxExpandedWidth, sidebar.dragWidth))
                        sidebar.expanded = true
                    }
                    sidebar.resizing = false
                }

                onPressed: (mouse) => {
                    sidebar.resizing = true
                    startX = mapToGlobal(mouse.x, 0).x
                    startW = Math.round(sidebar.width)
                    sidebar.dragWidth = startW
                }
                onPositionChanged: (mouse) => {
                    if (pressed) {
                        const dx = mapToGlobal(mouse.x, 0).x - startX
                        const rawW = Math.max(Theme.sidebarCollapsed, Math.min(sidebar.maxExpandedWidth, Math.round(startW + dx)))
                        sidebar.dragWidth = rawW
                        sidebar.expanded = (rawW >= 152)
                    }
                }
                onReleased: finishDrag()
                onCanceled: finishDrag()

                Rectangle {
                    id: resizePill
                    anchors.centerIn: parent
                    width: sidebarResizeHandle.containsMouse || sidebarResizeHandle.pressed ? 4 : 3
                    height: sidebarResizeHandle.pressed ? 84 : (sidebarResizeHandle.containsMouse ? 60 : 32)
                    radius: width / 2
                    color: sidebarResizeHandle.pressed
                        ? Theme.blue400
                        : (sidebarResizeHandle.containsMouse ? Theme.blue500 : Qt.rgba(1, 1, 1, 0.0))
                    Behavior on width { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 140 } }

                    SoftGlow {
                        anchors.fill: parent
                        visible: sidebarResizeHandle.containsMouse || sidebarResizeHandle.pressed
                        color: Theme.blue400
                        radius: resizePill.radius
                        blur: 10
                        offsetY: 0
                        strength: sidebarResizeHandle.pressed ? 0.9 : 0.55
                    }
                }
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
                    opacity: rootWindow.langContentOpacity
                    currentIndex: rootWindow.pageIndex

                    Item {}              // 0: Landing, not used in the app
                    DashboardView {}     // 1
                    SetupView {}         // 2
                    ChatRoomView {
                        id: chatRoomView
                        avatarAllowed: rootWindow.avatarSurfaceActive
                        sidebarExpanded: sidebar.expanded
                    }      // 3
                    ReportView {}        // 4
                    AdminView {}         // 5
                    PreparationView {}     // 6
                    TrainingView {}        // 7
                    StudyPlanView {}       // 8
                    DailyQuestionView {}   // 9
                    AchievementsView {}    // 10
                    LeaderboardView {}     // 11: standalone Leaderboard + mini-game
                    LibraryView {}         // 12
                    AccountView { id: accountView } // 13: local page, see accountOpen
                }
            }
        }

        LoginView {
            id: loginView
            readonly property bool shouldShow: authVM.requiresAuth || (authVM.authEnabled && authVM.isLoginModalOpen)
            blobMotionAllowed: !splashOverlay.visible
            anchors.fill: parent
            opacity: shouldShow ? 1.0 : 0.0
            scale: shouldShow ? 1.0 : 1.03
            enabled: shouldShow
            visible: opacity > 0.01
            Behavior on opacity { NumberAnimation { duration: 340; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 360; easing.type: Easing.OutCubic } }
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
    property bool confirmExitOpen: false
    property bool exitConfirmed: false
    onClosing: (close) => {
        if (!exitConfirmed && !closeAfterDeletes) {
            close.accepted = false
            confirmExitOpen = true
            return
        }
        if (!closeAfterDeletes && adminVM.sendPendingDeletes()) {
            close.accepted = false
            closeAfterDeletes = true
            closeAnyway.start()
        }
    }
    Timer {
        id: closeAnyway
        interval: 4000
        onTriggered: {
            rootWindow.exitConfirmed = true
            rootWindow.close()
        }
    }

    // Exit confirmation modal (triggered by Quit button, window close, or Alt+F4).
    ModalOverlay {
        open: rootWindow.confirmExitOpen
        dialogWidth: 440
        closeOnBackdrop: true
        onCloseRequested: rootWindow.confirmExitOpen = false

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Rectangle {
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: Theme.radiusMd
                    color: Theme.alpha(Theme.red500, 0.14)
                    border.width: 1
                    border.color: Theme.alpha(Theme.red500, 0.3)
                    Icon {
                        anchors.centerIn: parent
                        name: "power"
                        size: 18
                        color: Theme.red300
                    }
                }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Вийти з Dev Dialogue?", "Exit Dev Dialogue?")
                    font.pixelSize: Typography.lg
                    font.weight: Typography.bold
                }
            }

            AppText {
                Layout.fillWidth: true
                text: I18n.t(
                    "Локальні сервіси та фонові моделі буде зупинено. Незбережені зміни в поточній сесії можуть бути втрачені.",
                    "Local services and background models will be stopped. Any unsaved changes in your current session may be lost."
                )
                color: Theme.zinc300
                font.pixelSize: Typography.sm
                lineHeight: Typography.leadingRelaxed
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Скасувати", "Cancel")
                    onClicked: rootWindow.confirmExitOpen = false
                }
                TactileButton {
                    variant: "danger"
                    text: I18n.t("Вийти", "Exit")
                    onClicked: {
                        rootWindow.confirmExitOpen = false
                        rootWindow.exitConfirmed = true
                        rootWindow.close()
                    }
                }
            }
        }
    }

    LocalModelOverlay {
        open: rootWindow.localModelWarningOpen
        onCloseRequested: {
            rootWindow.localModelWarningDismissed = true
            rootWindow.localModelWarningOpen = false
        }
    }

    // Update warning modal: warns user to wait a few minutes and not close during update.
    ModalOverlay {
        open: backendVM.isUpdating
        dialogWidth: 460
        closeOnBackdrop: false

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Spinner { size: 22 }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Оновлення Dev Dialogue", "Updating Dev Dialogue")
                    font.pixelSize: Typography.lg
                    font.weight: Typography.bold
                }
            }

            AppText {
                Layout.fillWidth: true
                text: I18n.t(
                    "Зачекайте, це може зайняти декілька хвилин. Не закривайте програму та не вимикайте комп'ютер — після завершення застосунок запуститься автоматично. Усі ваші дані та історія будуть збережені.",
                    "Please wait, this may take a few minutes. Do not close the app or turn off your computer — Dev Dialogue will relaunch automatically once complete. All your data and history will be preserved."
                )
                color: Theme.zinc300
                font.pixelSize: Typography.sm
                lineHeight: Typography.leadingRelaxed
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: backendVM.updateStatusText !== ""
                            ? backendVM.updateStatusText
                            : I18n.t("Підготовка оновлення...", "Preparing update...")
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        elide: Text.ElideRight
                    }
                    MonoText {
                        text: backendVM.updateProgress + "%"
                        color: Theme.blue300
                        font.pixelSize: Typography.xs
                        font.weight: Typography.semibold
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: Theme.zinc800

                    Rectangle {
                        width: parent.width * Math.max(0.03, backendVM.updateProgress / 100.0)
                        height: parent.height
                        radius: 3
                        color: Theme.blue500
                        Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }
    }

    AchievementUnlockBanner {
        id: achievementBanner
        onInspectRequested: (ach) => achievementInspectModal.openWithCelebration(ach)
    }

    AchievementInspectModal {
        id: achievementInspectModal
        achievement: rootWindow.inspectedAchievement
        returnTarget: rootWindow.inspectedAchievementTarget
        onCloseRequested: {
            const returnedId = rootWindow.inspectedAchievement ? (rootWindow.inspectedAchievement.id || "") : ""
            rootWindow.inspectedAchievement = null
            rootWindow.inspectedAchievementTarget = null
            if (returnedId !== "")
                rootWindow.triggerBadgeReturnSheen(returnedId)
        }
    }

    SplashOverlay {
        id: splashOverlay
        anchors.fill: parent
    }

    DebugOverlay {
        id: debugInspector
        transientParent: rootWindow
        open: rootWindow.debugOpen
        dockRight: rootWindow.pageIndex === 3
        onCloseRequested: rootWindow.debugOpen = false
        onAiSettingsChosen: (provider, bypass) => {
            devSettings.aiProvider = provider
            devSettings.bypassLocalModels = bypass
            devSettings.hasSavedAiMode = true
        }
    }
}
