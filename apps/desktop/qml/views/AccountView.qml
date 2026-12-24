pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Profile: 4 sub-tabs (Profile, Progress, Model, Settings & Shortcuts).
AppPage {
    id: page

    property int activeTab: 0 // Profile mode: 0 = Profile, 1 = Progress, 4 = Achievements | Settings mode: 3 = General & Shortcuts, 2 = Model
    property bool settingsMode: false
    property string listeningAction: ""
    property bool pathCopied: false
    property bool editingManualProfile: false
    property string paragraphDraft: ""
    property bool profileAnalysisSuccessBanner: false
    property bool adaptiveConfirmOpen: false
    property bool pendingAdaptiveMode: false
    property bool adaptiveHighlightActive: false
    property bool suppressTabColorAnim: false

    function resetToTabInstant(tabIdx) {
        suppressTabColorAnim = true
        activeTab = tabIdx
        tabAnimRestoreTimer.restart()
    }

    Timer {
        id: tabAnimRestoreTimer
        interval: 80
        onTriggered: page.suppressTabColorAnim = false
    }

    function pulseAdaptiveSection() {
        adaptiveHighlightActive = true
        adaptivePulseTimer.restart()
    }

    Timer {
        id: adaptivePulseTimer
        interval: 5000
        onTriggered: page.adaptiveHighlightActive = false
    }

    component HelpTip: Rectangle {
        id: helpTip
        property string tipText: ""
        property bool pinnedOpen: false

        implicitWidth: 18
        implicitHeight: 18
        radius: 9
        color: tipMouse.containsMouse || pinnedOpen ? Theme.alpha(Theme.blue500, 0.24) : Theme.zinc800
        border.width: 1
        border.color: tipMouse.containsMouse || pinnedOpen ? Theme.blue400 : Theme.borderStrong

        MonoText {
            anchors.centerIn: parent
            text: "?"
            color: tipMouse.containsMouse || helpTip.pinnedOpen ? Theme.blue200 : Theme.zinc400
            font.pixelSize: Typography.micro
            font.weight: Typography.bold
        }

        MouseArea {
            id: tipMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: helpTip.pinnedOpen = !helpTip.pinnedOpen
            onExited: helpTip.pinnedOpen = false
        }

        AppToolTip {
            visible: tipMouse.containsMouse || helpTip.pinnedOpen
            text: helpTip.tipText
        }
    }

    function startShortcutCapture(actionId) {
        listeningAction = actionId
        settingsVM.recordingShortcut = true
        keyCaptureFocus.forceActiveFocus()
    }

    function stopShortcutCapture() {
        listeningAction = ""
        settingsVM.recordingShortcut = false
    }

    function applyShortcut(actionId, seq) {
        if (actionId === "micTalk") {
            settingsVM.micTalkShortcut = seq
        } else if (actionId === "micMute") {
            settingsVM.micMuteShortcut = seq
        } else if (actionId === "aiMute") {
            settingsVM.aiMuteShortcut = seq
        }
    }

    active: StackLayout.isCurrentItem
    onActiveChanged: {
        if (active) {
            backendVM.refreshLocalModelStatus()
            if (activeTab === 1)
                analyticsVM.refresh()
        } else {
            stopShortcutCapture()
        }
    }
    Component.onCompleted: backendVM.refreshLocalModelStatus()

    title: page.settingsMode
        ? I18n.t("Налаштування", "Settings")
        : I18n.t("Профіль", "Profile")
    subtitle: page.settingsMode
        ? I18n.t("Масштаб, мікрофон, гарячі клавіші та локальна AI-модель.", "Interface scale, microphone, shortcuts, and local AI model.")
        : I18n.t("Обліковий запис, досягнення та прогрес.", "Account, achievements vault, and progress.")
    scrollable: true

    // Hidden focus target while user presses a key to rebind a shortcut.
    Item {
        id: keyCaptureFocus
        visible: false
        focus: page.listeningAction.length > 0
        Keys.onPressed: (event) => {
            if (page.listeningAction.length === 0) {
                return
            }
            event.accepted = true
            if (event.key === Qt.Key_Escape) {
                page.stopShortcutCapture()
                return
            }
            const formatted = settingsVM.formatKeyEvent(event.key, event.modifiers)
            if (formatted.length > 0) {
                page.applyShortcut(page.listeningAction, formatted)
                page.stopShortcutCapture()
            }
        }
    }

    component Section: DarkCard {
        id: section
        default property alias rows: sectionColumn.data
        property string heading
        Layout.preferredWidth: Math.min(page.bodyWidth, 760)
        Layout.maximumWidth: 760
        Layout.alignment: Qt.AlignHCenter
        padding: 24

        ColumnLayout {
            id: sectionColumn
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            MonoText {
                caps: true
                text: section.heading
                font.weight: Typography.semibold
            }
        }
    }

    // ------------------------------------------------------------ Mode-specific Tabs (2 tabs each)
    Rectangle {
        Layout.preferredWidth: Math.min(page.bodyWidth, 760)
        Layout.maximumWidth: 760
        Layout.alignment: Qt.AlignHCenter
        implicitHeight: tabRow.implicitHeight + 10
        radius: Theme.radiusMd
        color: Theme.backgroundCard
        border.width: 1
        border.color: Theme.borderGlass

        RowLayout {
            id: tabRow
            anchors.fill: parent
            anchors.margins: 5
            spacing: 6

            // Profile tabs: Профіль | Прогрес | Досягнення
            TactileButton {
                visible: !page.settingsMode
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                animateColors: !page.suppressTabColorAnim
                variant: page.activeTab === 0 ? "primary" : "ghost"
                iconLeft: "user"
                iconSize: 14
                text: I18n.t("Профіль", "Profile")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: {
                    page.stopShortcutCapture()
                    page.activeTab = 0
                }
            }

            TactileButton {
                visible: !page.settingsMode
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                animateColors: !page.suppressTabColorAnim
                variant: page.activeTab === 1 ? "primary" : "ghost"
                iconLeft: "chart-line"
                iconSize: 14
                text: I18n.t("Прогрес", "Progress")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: {
                    page.stopShortcutCapture()
                    page.activeTab = 1
                    analyticsVM.refresh()
                }
            }

            TactileButton {
                visible: !page.settingsMode
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                animateColors: !page.suppressTabColorAnim
                variant: page.activeTab === 4 ? "primary" : "ghost"
                iconLeft: "medal"
                iconSize: 14
                text: I18n.t("Досягнення", "Achievements")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: {
                    page.stopShortcutCapture()
                    page.activeTab = 4
                    achievementsVM.syncAndRefreshStats()
                }
            }

            // Settings tabs: Загальні та клавіші | Модель
            TactileButton {
                visible: page.settingsMode
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                variant: page.activeTab === 3 ? "primary" : "ghost"
                iconLeft: "sliders-horizontal"
                iconSize: 14
                text: I18n.t("Загальні та клавіші", "General & Shortcuts")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: page.activeTab = 3
            }

            TactileButton {
                visible: page.settingsMode
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                variant: page.activeTab === 2 ? "primary" : "ghost"
                iconLeft: "bot"
                iconSize: 14
                text: I18n.t("Модель", "Model")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: {
                    page.stopShortcutCapture()
                    page.activeTab = 2
                    backendVM.refreshLocalModelStatus()
                }
            }
        }
    }

    // =========================================================================
    // TAB 0: PROFILE, USER INFO, ACHIEVEMENTS VAULT, LANGUAGES & APP
    // =========================================================================
    Section {
        visible: page.activeTab === 0
        heading: I18n.t("Профіль", "Profile")

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            UserAvatar {
                size: 56
                glyphSize: 30
                avatarUrl: settingsVM.avatarUrl
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                RowLayout {
                    spacing: 10
                    AppText {
                        text: settingsVM.isGuest ? I18n.t("Гість", "Guest") : settingsVM.displayName
                        font.pixelSize: Typography.lg
                        font.weight: Typography.semibold
                    }
                    Badge {
                        visible: !settingsVM.isGuest && settingsVM.role === "admin"
                        tone: "blue"
                        mono: true
                        caps: true
                        text: qsTr("Admin")
                        fontSize: Typography.tiny
                    }
                }
                AppText {
                    visible: !settingsVM.isGuest && settingsVM.email !== ""
                    text: settingsVM.email
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }

        // Sign-up / Google sign-in actions governed by onlineMode in app-features.json.
        RowLayout {
            visible: settingsVM.isGuest
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10

            Item {
                Layout.fillWidth: true
                implicitHeight: registerBtn.implicitHeight

                HoverHandler { id: registerHover }

                TactileButton {
                    id: registerBtn
                    anchors.fill: parent
                    variant: authVM.onlineMode ? "primary" : "secondary"
                    iconLeft: "user"
                    iconSize: 14
                    text: I18n.t("Зареєструвати акаунт", "Create account")
                    fontSize: Typography.xs
                    implicitHeight: 38
                    enabled: authVM.onlineMode
                    opacity: enabled ? 1.0 : 0.45
                    onClicked: authVM.isLoginModalOpen = true
                }

                AppToolTip {
                    visible: registerHover.hovered && !authVM.onlineMode
                    text: I18n.t("Офлайн-версія: вхід та реєстрація вимкнені", "Offline build: sign-in and registration are disabled")
                }
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: googleBtn.implicitHeight

                HoverHandler { id: googleHover }

                TactileButton {
                    id: googleBtn
                    anchors.fill: parent
                    variant: "secondary"
                    iconLeft: "mail"
                    iconSize: 14
                    text: I18n.t("Увійти через Google", "Sign in with Google")
                    fontSize: Typography.xs
                    implicitHeight: 38
                    enabled: authVM.onlineMode
                    opacity: enabled ? 1.0 : 0.45
                    onClicked: authVM.isLoginModalOpen = true
                }

                AppToolTip {
                    visible: googleHover.hovered && !authVM.onlineMode
                    text: I18n.t("Офлайн-версія: вхід через Google вимкнений", "Offline build: Google sign-in is disabled")
                }
            }
        }

        // Signed-in cloud profile settings (nickname + leaderboard opt-in + sign out)
        ColumnLayout {
            visible: authVM.isAuthenticated && authVM.onlineMode
            Layout.fillWidth: true
            Layout.topMargin: 8
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.borderFaint
            }

            AppText {
                text: I18n.t("Публічний нікнейм для рейтингу", "Public nickname for leaderboard")
                font.weight: Typography.medium
                font.pixelSize: Typography.xs
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                DarkTextField {
                    id: cloudNicknameField
                    Layout.fillWidth: true
                    leadingIcon: "user"
                    text: authVM.userNickname !== ""
                        ? authVM.userNickname
                        : (validators.isValidNickname(authVM.userFullName) ? authVM.userFullName : "")
                    placeholderText: I18n.t("3–20 символів: латиниця, цифри, _ або - (без пробілів)", "3–20 chars: English letters, digits, _ or - (no spaces)")
                }
                TactileButton {
                    variant: "primary"
                    text: I18n.t("Зберегти", "Save")
                    fontSize: Typography.xs
                    implicitHeight: 36
                    busy: authVM.isProfileSaving
                    enabled: !authVM.isProfileSaving
                    onClicked: {
                        const nick = cloudNicknameField.text.trim()
                        if (nick !== "" && !validators.isValidNickname(nick)) {
                            toast.show(I18n.t("Нікнейм: 3–20 символів — латиниця, цифри, _ або - (без пробілів).", "Nickname must be 3–20 chars: English letters, digits, _ or - (no spaces allowed)."), "error")
                            return
                        }
                        if (leaderboardOptInToggle.checked && nick === "") {
                            toast.show(I18n.t("Вкажіть нікнейм, щоб брати участь у рейтингу.", "Set a nickname before joining the leaderboard."), "error")
                            return
                        }
                        const autoOptIn = authVM.userNickname === "" && !authVM.leaderboardOptIn
                        authVM.saveCloudProfile(nick, (leaderboardOptInToggle.checked || autoOptIn) && nick !== "")
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    AppText {
                        text: I18n.t("Брати участь у таблиці лідерів", "Appear on leaderboard")
                        font.weight: Typography.medium
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: cloudNicknameField.text.trim() === ""
                            ? I18n.t("Спочатку задайте публічний нікнейм.", "Set a public nickname first to enable.")
                            : I18n.t("Показувати лише ваш нікнейм і статистику співбесід (без пошти й ID).", "Shows only your nickname and interview stats (never email or ID).")
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                }
                ToggleSwitch {
                    id: leaderboardOptInToggle
                    checked: authVM.leaderboardOptIn
                    enabled: !authVM.isProfileSaving && cloudNicknameField.text.trim() !== "" && validators.isValidNickname(cloudNicknameField.text.trim())
                    onToggled: {
                        const nick = cloudNicknameField.text.trim()
                        if (nick === "" || !validators.isValidNickname(nick)) {
                            toast.show(I18n.t("Спочатку введіть коректний нікнейм (3–20 символів, без пробілів).", "Enter a valid nickname (3–20 chars, no spaces) first."), "error")
                            return
                        }
                        authVM.saveCloudProfile(nick, !authVM.leaderboardOptIn)
                    }
                }
            }

            Connections {
                target: authVM
                function onCloudProfileSaved(success, message) {
                    if (success) {
                        toast.show(I18n.t("Профіль оновлено.", "Profile updated."), "success")
                    } else if (message === "NICKNAME_TAKEN") {
                        toast.show(I18n.t("Цей нікнейм уже зайнятий. Оберіть інший.", "This nickname is already taken."), "error")
                    } else if (message === "NICKNAME_REQUIRED") {
                        toast.show(I18n.t("Для участі в рейтингу потрібен нікнейм.", "A nickname is required to join the leaderboard."), "error")
                    } else {
                        toast.show(message !== "" ? message : I18n.t("Не вдалося оновити профіль.", "Failed to update profile."), "error")
                    }
                }
            }
        }

        RowLayout {
            visible: !settingsVM.isGuest
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 12

            Item { Layout.fillWidth: true }
            TactileButton {
                variant: "secondary"
                iconLeft: "log-out"
                iconSize: 14
                text: I18n.t("Вийти з акаунта", "Sign out")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: authVM.logout()
            }
        }

        RowLayout {
            visible: !settingsVM.isGuest && authVM.isAdmin
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                AppText { text: qsTr("Admin view"); font.weight: Typography.medium }
                AppText {
                    Layout.fillWidth: true
                    text: qsTr("Shows the question bank in the sidebar. Turn off to use the app as a candidate.")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }
            ToggleSwitch {
                checked: authVM.isAdminViewActive
                onToggled: authVM.toggleAdminView()
            }
        }
    }

    // User Background Info ("Інформація про тебе")
    Section {
        visible: page.activeTab === 0
        heading: I18n.t("Інформація про тебе", "About you")

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            visible: backendVM.hasUserProfile && !page.editingManualProfile

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppText {
                        Layout.fillWidth: true
                        text: backendVM.userProfile.targetRole || I18n.t("Профіль налаштовано", "Profile configured")
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                        elide: Text.ElideRight
                    }
                    Badge {
                        tone: "blue"
                        mono: true
                        text: (backendVM.userProfile.direction || "frontend").toUpperCase()
                        fontSize: Typography.tiny
                    }
                    Badge {
                        tone: "neutral"
                        mono: true
                        text: (backendVM.userProfile.level || "junior").toUpperCase()
                        fontSize: Typography.tiny
                    }
                    Badge {
                        visible: backendVM.adaptiveMode
                        tone: "emerald"
                        dot: true
                        text: I18n.t("Адаптивний режим", "Adaptive mode")
                        fontSize: Typography.tiny
                    }
                }

                AppText {
                    visible: (backendVM.userProfile.editedSummary || "") !== ""
                    Layout.fillWidth: true
                    text: backendVM.userProfile.editedSummary || ""
                    color: Theme.zinc200
                    font.pixelSize: Typography.sm
                    lineHeight: Typography.leadingNormal
                    wrapMode: Text.WordWrap
                }

                AppText {
                    visible: backendVM.userProfile.knownSkills && backendVM.userProfile.knownSkills.length > 0
                    Layout.fillWidth: true
                    text: I18n.t("Знає: ", "Known stack: ") + (backendVM.userProfile.knownSkills ? backendVM.userProfile.knownSkills.join(", ") : "")
                    color: Theme.emerald300
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }

                AppText {
                    visible: backendVM.userProfile.unknownSkills && backendVM.userProfile.unknownSkills.length > 0
                    Layout.fillWidth: true
                    text: I18n.t("Ще не вивчав / не використовує: ", "Unfamiliar with: ") + (backendVM.userProfile.unknownSkills ? backendVM.userProfile.unknownSkills.join(", ") : "")
                    color: Theme.amber300
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }
        }

        RowLayout {
            visible: backendVM.hasUserProfile && !page.editingManualProfile
            Layout.fillWidth: true
            spacing: 10

            TactileButton {
                variant: "secondary"
                iconLeft: "pencil"
                iconSize: 13
                text: I18n.t("Редагувати вручну", "Edit manually")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: {
                    manualRoleField.text = backendVM.userProfile.targetRole || ""
                    manualDirControl.selectedVal = backendVM.userProfile.direction || "frontend"
                    manualLevelControl.selectedVal = backendVM.userProfile.level || "junior"
                    manualKnownField.text = backendVM.userProfile.knownSkills ? backendVM.userProfile.knownSkills.join(", ") : ""
                    manualUnknownField.text = backendVM.userProfile.unknownSkills ? backendVM.userProfile.unknownSkills.join(", ") : ""
                    manualExpField.text = backendVM.userProfile.experienceSummary || ""
                    manualBioArea.text = backendVM.userProfile.editedSummary || ""
                    page.editingManualProfile = true
                }
            }

            TactileButton {
                variant: "ghost"
                iconLeft: "bot"
                iconSize: 13
                text: I18n.t("Оновити через модель", "Update via model")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: rootWindow.openProfileTab(2)
            }
        }

        // Inline manual editor for user profile
        ColumnLayout {
            visible: page.editingManualProfile
            Layout.fillWidth: true
            spacing: 10

            AppText {
                text: I18n.t("Цільова вакансія / роль", "Target role")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            DarkTextField {
                id: manualRoleField
                Layout.fillWidth: true
                appearance: "solid"
                placeholderText: I18n.t("Наприклад: Junior Frontend Developer", "e.g. Junior Frontend Developer")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    id: manualDirControl
                    property string selectedVal: "frontend"
                    Layout.fillWidth: true
                    spacing: 4
                    AppText { text: I18n.t("Напрямок", "Track"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [
                            { value: "frontend", label: "Frontend" },
                            { value: "backend", label: "Backend" },
                            { value: "devops", label: "DevOps" },
                            { value: "qa", label: "QA" },
                            { value: "pm", label: "PM" }
                        ]
                        currentValue: manualDirControl.selectedVal
                        onActivated: (v) => manualDirControl.selectedVal = v
                    }
                }
                ColumnLayout {
                    id: manualLevelControl
                    property string selectedVal: "junior"
                    Layout.preferredWidth: 230
                    spacing: 4
                    AppText { text: I18n.t("Рівень", "Level"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [
                            { value: "junior", label: "Junior" },
                            { value: "middle", label: "Middle" },
                            { value: "senior", label: "Senior" }
                        ]
                        currentValue: manualLevelControl.selectedVal
                        onActivated: (v) => manualLevelControl.selectedVal = v
                    }
                }
            }

            AppText {
                text: I18n.t("Знайомі технології та фреймворки (через кому)", "Known technologies (comma-separated)")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            DarkTextField {
                id: manualKnownField
                Layout.fillWidth: true
                appearance: "solid"
                placeholderText: "TypeScript, React, Next.js, Git"
            }

            AppText {
                text: I18n.t("Технології/бібліотеки, яких ще не знаєш (через кому)", "Unfamiliar technologies/libraries (comma-separated)")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            DarkTextField {
                id: manualUnknownField
                Layout.fillWidth: true
                appearance: "solid"
                placeholderText: "Docker, GraphQL, pandas"
            }

            AppText {
                text: I18n.t("Досвід", "Experience summary")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            DarkTextField {
                id: manualExpField
                Layout.fillWidth: true
                appearance: "solid"
            }

            AppText {
                text: I18n.t("Відредагований опис профілю", "Profile summary")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            DarkTextArea {
                id: manualBioArea
                Layout.fillWidth: true
                implicitHeight: 90
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "ghost"
                    text: I18n.t("Скасувати", "Cancel")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: page.editingManualProfile = false
                }
                TactileButton {
                    variant: "primary"
                    text: I18n.t("Зберегти", "Save")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: {
                        const splitList = (s) => s.split(",").map(x => x.trim()).filter(x => x.length > 0)
                        backendVM.saveManualUserProfile({
                            targetRole: manualRoleField.text,
                            direction: manualDirControl.selectedVal,
                            level: manualLevelControl.selectedVal,
                            knownSkills: splitList(manualKnownField.text),
                            unknownSkills: splitList(manualUnknownField.text),
                            experienceSummary: manualExpField.text,
                            editedSummary: manualBioArea.text
                        })
                        page.editingManualProfile = false
                        toast.show(I18n.t("Профіль збережено", "Profile saved"), "success")
                    }
                }
            }
        }

        // Empty state when user hasn't configured their adaptive profile yet
        RowLayout {
            visible: !backendVM.hasUserProfile && !page.editingManualProfile
            Layout.fillWidth: true
            spacing: 12

            AppText {
                Layout.fillWidth: true
                text: I18n.t(
                    "Розкажіть про себе у вкладці «Модель», і локальний AI сформує ваш профіль кандидата.",
                    "Tell the local model about yourself in the Model tab to generate your candidate profile."
                )
                color: Theme.zinc400
                font.pixelSize: Typography.xs
                wrapMode: Text.WordWrap
            }

            TactileButton {
                variant: "secondary"
                iconLeft: "bot"
                iconSize: 13
                text: I18n.t("Налаштувати", "Configure")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: rootWindow.openProfileTab(2)
            }
        }
    }

    // TAB 4: Achievements Vault (moved into its own Profile sub-tab right of Progress)
    Section {
        visible: page.activeTab === 4
        heading: I18n.t("Сховище досягнень", "Achievements vault")

        RowLayout {
            Layout.fillWidth: true
            AppText {
                Layout.fillWidth: true
                text: achievementsVM.unlockedCount > 0
                    ? I18n.t("Отримано нагород: %1 з %2", "Collected achievements: %1 of %2")
                        .arg(achievementsVM.unlockedCount)
                        .arg(achievementsVM.totalCount)
                    : I18n.t("Тут з'являться ваші отримані нагороди.", "Your unlocked achievements will appear here.")
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            TactileButton {
                variant: "ghost"
                text: I18n.t("Усі досягнення", "View all")
                iconRight: "chevron-right"
                iconSize: 13
                fontSize: Typography.xs
                implicitHeight: 28
                onClicked: rootWindow.openLeaderboardTab("achievements")
            }
        }

        // Compact completion progress bar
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
                Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            }
        }

        GridLayout {
            visible: achievementsVM.unlockedCount > 0
            Layout.fillWidth: true
            columns: page.bodyWidth >= 620 ? 2 : 1
            columnSpacing: 12
            rowSpacing: 12

            Repeater {
                model: achievementsVM.unlockedAchievements

                Rectangle {
                    id: vaultItem
                    required property var modelData
                    readonly property color accent1: modelData.accentPrimary ? modelData.accentPrimary : Theme.amber400

                    Layout.fillWidth: true
                    implicitHeight: Math.max(92, vaultRow.implicitHeight + 28)
                    radius: Theme.radiusMd
                    color: vaultMouse.containsMouse
                        ? Theme.alpha(Theme.zinc800, 0.85)
                        : Qt.tint(Theme.backgroundCard, Theme.alpha(accent1, 0.08))
                    border.width: 1
                    border.color: vaultMouse.containsMouse
                        ? Theme.alpha(accent1, 0.68)
                        : Theme.alpha(accent1, 0.36)
                    Behavior on color { ColorAnimation { duration: 140 } }
                    Behavior on border.color { ColorAnimation { duration: 140 } }

                    RowLayout {
                        id: vaultRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 14
                        spacing: 12

                        Item {
                            id: vaultBadgeSlot
                            Layout.alignment: Qt.AlignVCenter
                            width: 56
                            height: 56
                            readonly property bool isPopped: rootWindow.poppedBadgeId === (vaultItem.modelData.id || "")

                            // Empty recessed dark socket left behind while the badge flies into the inspect modal
                            Rectangle {
                                anchors.centerIn: parent
                                width: 48
                                height: 48
                                radius: 24
                                visible: vaultBadgeSlot.isPopped
                                color: "#0b0b0e"
                                border.width: 1.5
                                border.color: Theme.alpha(accent1, 0.30)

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
                                id: vaultBadge
                                anchors.centerIn: parent
                                visible: !vaultBadgeSlot.isPopped
                                size: vaultMouse.containsMouse ? 56 : 52
                                shape: vaultItem.modelData.shape || "trophy"
                                primaryColor: vaultItem.modelData.accentPrimary || "#fbbf24"
                                secondaryColor: vaultItem.modelData.accentSecondary || "#38bdf8"
                                unlocked: true
                                Behavior on size { NumberAnimation { duration: 120 } }
                            }

                            Connections {
                                target: rootWindow
                                function onBadgeSheenTickChanged() {
                                    if (rootWindow.badgeSheenId === (vaultItem.modelData.id || "")) {
                                        vaultBadge.triggerReturnSheen()
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 4

                            AppText {
                                Layout.fillWidth: true
                                text: vaultItem.modelData.title || ""
                                font.pixelSize: Typography.sm
                                font.weight: Typography.semibold
                                elide: Text.ElideRight
                            }

                            AppText {
                                Layout.fillWidth: true
                                text: vaultItem.modelData.description || ""
                                color: Theme.zinc400
                                font.pixelSize: Typography.xs
                                wrapMode: Text.WordWrap
                            }
                        }

                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 4

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                implicitWidth: vaultDateRow.implicitWidth + 20
                                implicitHeight: Math.max(26, vaultDateRow.implicitHeight + 10)
                                radius: height / 2
                                color: Theme.alpha(Theme.emerald500, 0.16)
                                border.width: 1
                                border.color: Theme.alpha(Theme.emerald400, 0.45)

                                RowLayout {
                                    id: vaultDateRow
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
                                        text: vaultItem.modelData.unlockedDateText !== ""
                                            ? vaultItem.modelData.unlockedDateText
                                            : I18n.t("Отримано", "Unlocked")
                                        color: Theme.emerald300
                                        font.pixelSize: Typography.tiny
                                        font.weight: Typography.semibold
                                    }
                                }
                            }

                            Item {
                                id: vaultRarityItem
                                Layout.alignment: Qt.AlignHCenter
                                implicitWidth: vaultRarityLabel.implicitWidth
                                implicitHeight: vaultRarityLabel.implicitHeight

                                HoverHandler { id: vaultRarityHover }

                                MonoText {
                                    id: vaultRarityLabel
                                    text: vaultItem.modelData.hasRarityData === true
                                        ? I18n.t("%1% користувачів мають", "%1% of users have")
                                            .arg(Number(vaultItem.modelData.rarityPercent || 0).toFixed(1))
                                        : I18n.t("—% користувачів мають", "—% of users have")
                                    font.pixelSize: Typography.micro
                                    color: {
                                        if (vaultItem.modelData.hasRarityData !== true) return Theme.zinc500
                                        const tier = vaultItem.modelData.rarityTier || "common"
                                        if (tier === "epic") return Theme.amber300
                                        if (tier === "rare") return "#c084fc"
                                        if (tier === "uncommon") return Theme.blue300
                                        return Theme.zinc400
                                    }
                                }

                                AppToolTip {
                                    visible: vaultRarityHover.hovered
                                    text: {
                                        const model = vaultItem.modelData
                                        if (model.hasRarityData !== true)
                                            return I18n.t("Відсоток користувачів з'явиться після синхронізації з сервером.",
                                                          "User rarity % will appear once synced with the server.")
                                        const pct = Number(model.rarityPercent || 0).toFixed(1)
                                        const holders = model.holders || []
                                        if (holders.length === 0)
                                            return I18n.t("Є у %1% активних користувачів.\nПоки немає відкритих профілів з цим досягненням.",
                                                          "%1% of active users have this achievement.\nNo public profiles unlocked it yet.").arg(pct)
                                        const lines = holders.slice(0, 12).map(h => "• " + h.nickname + " — " + h.dateText)
                                        const extra = holders.length > 12 ? ("\n" + I18n.t("…та ще %1", "…and %1 more").arg(holders.length - 12)) : ""
                                        return I18n.t("Є у %1% активних користувачів:\n", "%1% of active users have this achievement:\n").arg(pct)
                                            + lines.join("\n") + extra
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: vaultMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: rootWindow.inspectAchievement(vaultItem.modelData, vaultBadge)
                    }
                }
            }
        }
    }

    // Independent UI Language & AI Model Language
    Section {
        visible: page.activeTab === 0
        heading: I18n.t("Мова", "Language")

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 2
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Мова програми", "App language")
                    font.weight: Typography.medium
                }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Інтерфейс, меню та назви розділів", "Interface, navigation and labels")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            SegmentedControl {
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                Layout.fillWidth: false
                Layout.preferredWidth: 220
                Layout.minimumWidth: 220
                brightenAllOnTrayHover: true
                model: [
                    { value: "uk", label: "Українська" },
                    { value: "en", label: "English" }
                ]
                currentValue: settingsVM.uiLanguage
                onActivated: (val) => settingsVM.uiLanguage = val
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.borderFaint
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 2
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Мова моделі", "Model language")
                    font.weight: Typography.medium
                }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Мова запитань, спілкування та коментарів AI", "Language of AI questions, dialogue and feedback")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            SegmentedControl {
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                Layout.fillWidth: false
                Layout.preferredWidth: 220
                Layout.minimumWidth: 220
                brightenAllOnTrayHover: true
                model: [
                    { value: "uk", label: "Українська" },
                    { value: "en", label: "English" }
                ]
                currentValue: settingsVM.modelLanguage
                onActivated: (val) => settingsVM.modelLanguage = val
            }
        }
    }

    Section {
        visible: page.activeTab === 0
        heading: I18n.t("Застосунок", "Application")

        // Model status indicator (named simply "Модель" / "Model")
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Item {
                Layout.fillWidth: true
                implicitHeight: modelRow.implicitHeight
                HoverHandler { id: modelHover }

                RowLayout {
                    id: modelRow
                    spacing: 10

                    PulseDot {
                        size: 9
                        color: backendVM.modelState === "ready"
                            ? Theme.emerald500
                            : (backendVM.modelState === "error"
                                ? Theme.red400
                                : (backendVM.modelState === "missing" ? Theme.amber500 : Theme.blue400))
                        pingColor: backendVM.modelState === "ready" ? Theme.emerald400 : Theme.blue400
                        pinging: backendVM.modelState === "loading" || backendVM.modelState === "checking" || backendVM.modelState === "downloading"
                    }

                    AppText {
                        text: I18n.t("Модель", "Model")
                        font.weight: Typography.medium
                    }

                    MonoText {
                        text: backendVM.modelState === "downloading"
                            ? I18n.t("Завантаження %1%", "Downloading %1%").arg(backendVM.modelDownloadProgress)
                            : (backendVM.modelState === "ready"
                                ? I18n.t("Працює", "Ready")
                                : (backendVM.modelState === "loading"
                                    ? I18n.t("Завантажується в пам'ять...", "Loading into context...")
                                    : (backendVM.modelState === "missing"
                                        ? I18n.t("Не скачана", "Not downloaded")
                                        : (backendVM.modelState === "error"
                                            ? I18n.t("Помилка", "Error")
                                            : I18n.t("Перевірка...", "Checking...")))))
                        color: backendVM.modelState === "ready"
                            ? Theme.emerald400
                            : (backendVM.modelState === "error" ? Theme.red400 : Theme.zinc400)
                        font.pixelSize: Typography.xs
                    }
                }

                AppToolTip {
                    visible: modelHover.hovered
                    text: backendVM.localModelError !== ""
                        ? backendVM.localModelError
                        : I18n.t("Стан моделі: %1", "Model state: %1").arg(backendVM.localModelName)
                }
            }

            TactileButton {
                variant: backendVM.modelState === "missing" ? "primary" : "secondary"
                iconLeft: backendVM.modelState === "missing" ? "arrow-right" : "sliders-horizontal"
                iconSize: 12
                text: backendVM.isDownloadingModel
                    ? (backendVM.modelDownloadProgress + "%")
                    : (backendVM.modelState === "missing"
                        ? I18n.t("Обрати модель", "Choose model")
                        : I18n.t("Керувати", "Manage"))
                fontSize: Typography.xs
                implicitHeight: 30
                leftPadding: 10
                rightPadding: 10
                busy: backendVM.isDownloadingModel || backendVM.modelState === "loading"
                onClicked: rootWindow.openProfileTab(2)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.borderFaint
        }

        // App installation directory row
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                AppText {
                    text: I18n.t("Файли програми", "Program files")
                    font.weight: Typography.medium
                }
                MonoText {
                    Layout.fillWidth: true
                    text: backendVM.appInstallPath
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    elide: Text.ElideMiddle
                    HoverHandler { id: pathHover }
                    AppToolTip {
                        visible: pathHover.hovered
                        text: backendVM.appInstallPath + "\n" + I18n.t("База даних: ", "Database: ") + backendVM.dataStoragePath
                    }
                }
            }

            TactileButton {
                variant: "secondary"
                text: page.pathCopied ? I18n.t("Скопійовано", "Copied") : I18n.t("Копіювати", "Copy")
                fontSize: Typography.xs
                implicitHeight: 30
                leftPadding: 10
                rightPadding: 10
                onClicked: {
                    backendVM.copyAppPath()
                    page.pathCopied = true
                    copyResetTimer.restart()
                }
                Timer {
                    id: copyResetTimer
                    interval: 1800
                    onTriggered: page.pathCopied = false
                }
            }

            TactileButton {
                variant: "secondary"
                iconLeft: "external-link"
                iconSize: 12
                text: I18n.t("Відкрити папку", "Open folder")
                fontSize: Typography.xs
                implicitHeight: 30
                leftPadding: 10
                rightPadding: 10
                onClicked: backendVM.openAppFolder()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.borderFaint
        }

        // App version & GitHub auto-update row
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Item {
                Layout.fillWidth: true
                implicitHeight: verRow.implicitHeight
                HoverHandler { id: verHover }

                RowLayout {
                    id: verRow
                    spacing: 8
                    AppText {
                        text: qsTr("Оновлення")
                        font.weight: Typography.medium
                    }
                    MonoText {
                        text: "v" + Qt.application.version
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                    }
                    Badge {
                        visible: backendVM.updateAvailable
                        tone: "blue"
                        mono: true
                        text: "v" + backendVM.latestVersion
                        fontSize: Typography.tiny
                    }
                    AppText {
                        visible: !backendVM.updateAvailable && backendVM.updateStatusText !== ""
                        text: backendVM.updateStatusText
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                AppToolTip {
                    visible: verHover.hovered
                    text: backendVM.updateStatusText !== ""
                        ? backendVM.updateStatusText
                        : qsTr("Перевірка нових релізів на GitHub")
                }
            }

            TactileButton {
                variant: backendVM.updateAvailable ? "primary" : "secondary"
                iconLeft: backendVM.updateAvailable ? "arrow-right" : "refresh-cw"
                iconSize: 12
                text: backendVM.isUpdating
                    ? (backendVM.updateProgress + "%")
                    : (backendVM.updateAvailable ? qsTr("Оновити") : qsTr("Перевірити"))
                fontSize: Typography.xs
                implicitHeight: 30
                leftPadding: 10
                rightPadding: 10
                busy: backendVM.isUpdating || backendVM.isCheckingUpdates
                enabled: !backendVM.isUpdating && !backendVM.isCheckingUpdates
                onClicked: {
                    if (backendVM.updateAvailable)
                        backendVM.installUpdate()
                    else
                        backendVM.checkForUpdates(false)
                }
            }
        }
    }

    // =========================================================================
    // TAB 1: PROGRESS (MINIMALISTIC REAL-DB STATS + PER-ROLE SCORES)
    // =========================================================================
    RowLayout {
        visible: page.activeTab === 1
        Layout.preferredWidth: Math.min(page.bodyWidth, 760)
        Layout.maximumWidth: 760
        Layout.alignment: Qt.AlignHCenter
        spacing: 14

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Усього інтерв'ю", "Total interviews")
            description: I18n.t("Завершені сесії", "Completed sessions")
            iconName: "history"
            iconColor: Theme.blue400
            value: analyticsVM.totalInterviews
            loading: analyticsVM.loading
            skeletonWidth: 64
        }

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Середній Score", "Average score")
            description: I18n.t("Середня оцінка", "Across all sessions")
            iconName: "trending-up"
            iconColor: Theme.emerald400
            valueColor: Theme.emerald400
            value: analyticsVM.averageScoreText !== "" ? analyticsVM.averageScoreText + "%" : "—"
            loading: analyticsVM.loading
            skeletonWidth: 76
        }

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Найкращий Score", "Best score")
            description: I18n.t("Особистий рекорд", "Personal best")
            iconName: "trophy"
            iconColor: Theme.amber400
            valueColor: Theme.amber400
            value: analyticsVM.bestScoreText !== "" ? analyticsVM.bestScoreText + "%" : "—"
            loading: analyticsVM.loading
            skeletonWidth: 76
        }
    }

    Section {
        visible: page.activeTab === 1
        heading: I18n.t("Статистика по позиціях", "Results by role")

        AppText {
            visible: !analyticsVM.loading && analyticsVM.roleStats.length === 0
            Layout.fillWidth: true
            text: I18n.t("Завершіть перше інтерв'ю, щоб побачити статистику по позиціях.", "Complete your first interview to see per-role statistics.")
            color: Theme.zinc400
            font.pixelSize: Typography.sm
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: analyticsVM.roleStats

            Rectangle {
                id: roleRow
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: roleLayout.implicitHeight + 18
                radius: Theme.radiusMd
                color: Theme.backgroundCard
                border.width: 1
                border.color: Theme.borderFaint

                RowLayout {
                    id: roleLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 12

                    AppText {
                        Layout.fillWidth: true
                        text: roleRow.modelData.roleTitle || ""
                        font.weight: Typography.semibold
                        elide: Text.ElideRight
                    }

                    MonoText {
                        text: I18n.t("Інтерв'ю: %1", "Interviews: %1").arg(roleRow.modelData.count)
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                    }

                    MonoText {
                        visible: roleRow.modelData.averageScoreText !== ""
                        text: I18n.t("Сер.: %1%", "Avg: %1%").arg(roleRow.modelData.averageScoreText)
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                    }

                    Badge {
                        visible: roleRow.modelData.bestScore >= 0
                        tone: "emerald"
                        mono: true
                        text: I18n.t("Макс: %1%", "Best: %1%").arg(roleRow.modelData.bestScore)
                    }
                }
            }
        }
    }

    // =========================================================================
    // TAB 2: MODEL SELECTION, HARDWARE DETECTION & ADAPTIVE PROFILE
    // =========================================================================
    Connections {
        target: backendVM
        function onUserProfileAnalyzed(ok, error) {
            if (ok) {
                page.profileAnalysisSuccessBanner = true
                page.paragraphDraft = ""
                toast.show(
                    I18n.t("Профіль успішно сформовано та збережено", "Profile analyzed and saved"),
                    "success",
                    I18n.t("Переглянути", "View"),
                    () => { page.activeTab = 0 }
                )
            }
        }
    }

    Section {
        id: localModelSection
        visible: page.activeTab === 2
        heading: I18n.t("Локальна модель", "Local Model")

        readonly property bool hasAnyLocalCatalogInstalled: {
            const cat = backendVM.modelCatalog || []
            const list = backendVM.installedModels || []
            for (let i = 0; i < cat.length; ++i) {
                const lowerTag = String(cat[i].model || "").toLowerCase()
                if (!lowerTag) continue
                for (let j = 0; j < list.length; ++j) {
                    const m = String(list[j]).toLowerCase()
                    if (m === lowerTag || m === lowerTag + ":latest")
                        return true
                }
            }
            return false
        }

        // Clear notice when Cloud / Mock provider is active instead of local Ollama
        Rectangle {
            visible: backendVM.aiProvider === "Cloud" || backendVM.aiProvider === "Mock"
            Layout.fillWidth: true
            implicitHeight: providerBannerRow.implicitHeight + 20
            radius: Theme.radiusMd
            color: backendVM.aiProvider === "Cloud"
                ? Theme.alpha(Theme.blue500, 0.10)
                : Theme.alpha(Theme.amber500, 0.10)
            border.width: 1
            border.color: backendVM.aiProvider === "Cloud"
                ? Theme.alpha(Theme.blue400, 0.45)
                : Theme.alpha(Theme.amber400, 0.45)

            RowLayout {
                id: providerBannerRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 12
                spacing: 12

                Icon {
                    name: backendVM.aiProvider === "Cloud" ? "cloud-cog" : "info"
                    size: 18
                    color: backendVM.aiProvider === "Cloud" ? Theme.blue300 : Theme.amber300
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    AppText {
                        Layout.fillWidth: true
                        text: backendVM.aiProvider === "Cloud"
                            ? I18n.t("Зараз активна хмарна модель: %1", "Active cloud model: %1").arg(backendVM.localModelName)
                            : I18n.t("Зараз активний тестовий режим (Mock)", "Active mode: Mock (demo AI)")
                        font.pixelSize: Typography.xs
                        font.weight: Typography.semibold
                        color: backendVM.aiProvider === "Cloud" ? Theme.blue200 : Theme.amber200
                        wrapMode: Text.WordWrap
                    }

                    AppText {
                        Layout.fillWidth: true
                        text: {
                            if (backendVM.aiProvider === "Cloud") {
                                return localModelSection.hasAnyLocalCatalogInstalled
                                    ? I18n.t(
                                        "Локальна модель уже завантажена, але в налаштуваннях обрано хмарний режим — тому локальні картки не підсвічені як активні.",
                                        "A local model is already downloaded, but Cloud mode is selected in settings — so local cards are not highlighted as active."
                                    )
                                    : I18n.t(
                                        "У налаштуваннях обрано хмарний режим (Cloud API). Перемкнутись на локальну Ollama можна в панелі вибору типу моделі.",
                                        "Cloud API mode is currently selected in settings. You can switch to local Ollama in the AI mode settings panel."
                                    )
                            }
                            return I18n.t(
                                "Локальні моделі не використовуються, поки в налаштуваннях обрано тестовий режим (Mock).",
                                "Local models are unused while Mock mode is selected in settings."
                            )
                        }
                        color: Theme.zinc300
                        font.pixelSize: Typography.micro
                        wrapMode: Text.WordWrap
                    }
                }

                TactileButton {
                    variant: "secondary"
                    iconLeft: "sliders-horizontal"
                    iconSize: 12
                    text: I18n.t("Тип моделі", "AI mode")
                    fontSize: Typography.xs
                    implicitHeight: 30
                    onClicked: {
                        if (typeof rootWindow !== "undefined")
                            rootWindow.debugOpen = true
                    }
                }
            }
        }

        // Compact hardware auto-detect bar
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                AppText {
                    text: backendVM.hardwareAnalyzed
                        ? backendVM.hardwareSummary
                        : I18n.t("Підбір моделі під ваш ПК", "Match model to your PC")
                    color: backendVM.hardwareAnalyzed ? Theme.textPrimary : Theme.zinc300
                    font.pixelSize: Typography.xs
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                HelpTip {
                    tipText: I18n.t(
                        "Перевіряє RAM, відеопам'ять (VRAM) та вільне місце на диску, щоб підсвітити оптимальний рівень локальної моделі.",
                        "Checks RAM, GPU VRAM, and free disk space to recommend the best local model tier."
                    )
                }
            }

            TactileButton {
                variant: "secondary"
                iconLeft: "server"
                iconSize: 13
                text: I18n.t("Визначити модель", "Detect model")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: backendVM.detectHardwareAndRecommend()
            }
        }

        AppText {
            visible: backendVM.hardwareDiskWarning !== ""
            Layout.fillWidth: true
            text: backendVM.hardwareDiskWarning
            color: Theme.amber300
            font.pixelSize: Typography.xs
            wrapMode: Text.WordWrap
        }

        AlertBox {
            visible: backendVM.localModelError !== ""
            Layout.fillWidth: true
            text: backendVM.localModelError
        }

        RowLayout {
            visible: backendVM.localModelError !== ""
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            TactileButton {
                variant: "secondary"
                iconLeft: "refresh-cw"
                iconSize: 13
                text: I18n.t("Повторити запуск", "Retry")
                fontSize: Typography.xs
                implicitHeight: 30
                onClicked: backendVM.preloadLocalModel()
            }
        }

        Repeater {
            model: backendVM.modelCatalog

            Rectangle {
                id: modelCard
                required property var modelData
                readonly property string tag: modelData.model || ""
                readonly property bool isInstalled: {
                    const lowerTag = tag.toLowerCase()
                    const list = backendVM.installedModels || []
                    for (let i = 0; i < list.length; ++i) {
                        const m = String(list[i]).toLowerCase()
                        if (m === lowerTag || m === lowerTag + ":latest")
                            return true
                    }
                    return false
                }
                readonly property bool matchesLocalName: {
                    const cur = backendVM.localModelName.toLowerCase()
                    const lowerTag = tag.toLowerCase()
                    return cur === lowerTag || cur === lowerTag + ":latest"
                }
                readonly property bool isActive: backendVM.aiProvider === "Ollama" && isInstalled && (matchesLocalName || (backendVM.installedModels && backendVM.installedModels.length === 1))
                readonly property bool isTrulyReady: isActive && backendVM.modelState === "ready" && !backendVM.isOffline
                readonly property bool isRecommended: backendVM.recommendedModelTag === tag
                readonly property bool isDownloadingThis: backendVM.isDownloadingModel
                    && (backendVM.downloadingModel === tag || (backendVM.downloadingModel === "" && isActive))
                readonly property bool isDeletingThis: backendVM.isDeletingModel && backendVM.deletingModel === tag
                property bool confirmDelete: false
                property bool confirmReinstall: false

                Layout.fillWidth: true
                implicitHeight: modelCardCol.implicitHeight + 28
                radius: Theme.radiusMd
                color: isActive
                    ? Theme.alpha(Theme.blue500, 0.11)
                    : (isRecommended ? Theme.alpha(Theme.blue500, 0.05) : Theme.backgroundCard)
                border.width: isActive ? 1.5 : 1
                border.color: isActive
                    ? Theme.blue400
                    : (isRecommended ? Theme.alpha(Theme.blue400, 0.45) : Theme.borderGlass)

                ColumnLayout {
                    id: modelCardCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                AppText {
                                    text: I18n.t(modelCard.modelData.titleUk, modelCard.modelData.titleEn)
                                    font.pixelSize: Typography.sm
                                    font.weight: Typography.semibold
                                }

                                HelpTip {
                                    tipText: I18n.t(modelCard.modelData.descUk, modelCard.modelData.descEn)
                                        + "\n" + I18n.t("Рекомендовано: ", "Recommended: ")
                                        + I18n.t(modelCard.modelData.reqUk, modelCard.modelData.reqEn)
                                }

                                Badge {
                                    visible: modelCard.isRecommended
                                    tone: "blue"
                                    text: I18n.t("Рекомендовано", "Recommended")
                                    fontSize: Typography.tiny
                                }

                                Item { Layout.fillWidth: true }
                            }

                            MonoText {
                                Layout.fillWidth: true
                                text: modelCard.tag
                                color: Theme.zinc300
                                font.pixelSize: Typography.xs
                                elide: Text.ElideRight
                            }

                            MonoText {
                                Layout.fillWidth: true
                                text: modelCard.modelData.sizeText
                                color: Theme.zinc500
                                font.pixelSize: Typography.micro
                            }
                        }

                        // Action controls vertically centered on the right of the 3-line description
                        RowLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 8

                            Badge {
                                visible: modelCard.isActive && !modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                tone: modelCard.isTrulyReady
                                    ? "emerald"
                                    : (backendVM.isOffline ? "amber" : "blue")
                                dot: true
                                text: modelCard.isTrulyReady
                                    ? I18n.t("Активна", "Active")
                                    : (backendVM.isOffline
                                        ? I18n.t("Підключення…", "Connecting…")
                                        : ((backendVM.modelState === "loading" || backendVM.modelState === "checking")
                                            ? I18n.t("Підготовка…", "Preparing…")
                                            : I18n.t("Обрана", "Selected")))
                                fontSize: Typography.tiny
                            }

                            TactileButton {
                                visible: !modelCard.isInstalled && !modelCard.isActive && !modelCard.isDownloadingThis && !modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                variant: "primary"
                                iconLeft: "arrow-right"
                                iconSize: 12
                                text: I18n.t("Завантажити", "Download")
                                fontSize: Typography.xs
                                implicitHeight: 32
                                enabled: !backendVM.isDownloadingModel && !backendVM.isDeletingModel && !backendVM.isOffline
                                onClicked: {
                                    modelCard.confirmDelete = false
                                    modelCard.confirmReinstall = false
                                    backendVM.downloadLocalModel(modelCard.tag)
                                }
                            }

                            TactileButton {
                                visible: modelCard.isInstalled && !modelCard.isActive && !modelCard.isDownloadingThis && !modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                variant: "secondary"
                                iconLeft: "circle-check"
                                iconSize: 12
                                text: I18n.t("Використовувати", "Use")
                                fontSize: Typography.xs
                                implicitHeight: 30
                                leftPadding: 11
                                rightPadding: 11
                                enabled: !backendVM.isDownloadingModel && !backendVM.isDeletingModel && !backendVM.isOffline
                                onClicked: {
                                    modelCard.confirmDelete = false
                                    modelCard.confirmReinstall = false
                                    backendVM.selectLocalModel(modelCard.tag)
                                }
                            }

                            TactileButton {
                                visible: modelCard.isInstalled && !modelCard.isDownloadingThis && !modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                variant: "secondary"
                                iconLeft: "refresh-cw"
                                iconSize: 12
                                text: I18n.t("Перевстановити", "Reinstall")
                                fontSize: Typography.xs
                                implicitHeight: 30
                                leftPadding: 11
                                rightPadding: 11
                                enabled: !backendVM.isDownloadingModel && !backendVM.isDeletingModel && !backendVM.isOffline
                                onClicked: {
                                    modelCard.confirmDelete = false
                                    modelCard.confirmReinstall = !modelCard.confirmReinstall
                                }
                            }

                            TactileButton {
                                visible: modelCard.isInstalled && !modelCard.isDownloadingThis && !modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                variant: "danger"
                                iconLeft: "trash-2"
                                iconSize: 13
                                text: I18n.t("Видалити", "Delete")
                                fontSize: Typography.xs
                                implicitHeight: 30
                                leftPadding: 11
                                rightPadding: 11
                                enabled: !backendVM.isDownloadingModel && !backendVM.isDeletingModel && !backendVM.isOffline
                                onClicked: {
                                    modelCard.confirmReinstall = false
                                    modelCard.confirmDelete = !modelCard.confirmDelete
                                }
                            }

                            RowLayout {
                                visible: modelCard.isDeletingThis
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 6
                                Spinner { size: 13; color: Theme.rose400 }
                                AppText {
                                    text: I18n.t("Видалення…", "Deleting…")
                                    color: Theme.rose300
                                    font.pixelSize: Typography.xs
                                }
                            }
                        }
                    }

                    // Inline confirmation bar for reinstalling an already downloaded model
                    Rectangle {
                        visible: modelCard.confirmReinstall && modelCard.isInstalled && !modelCard.isDeletingThis && !modelCard.isDownloadingThis
                        Layout.fillWidth: true
                        implicitHeight: confirmReinstallRow.implicitHeight + 14
                        radius: Theme.radiusSm
                        color: Theme.alpha(Theme.amber500, 0.10)
                        border.width: 1
                        border.color: Theme.alpha(Theme.amber400, 0.45)

                        RowLayout {
                            id: confirmReinstallRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 8
                            spacing: 8

                            AppText {
                                Layout.fillWidth: true
                                text: I18n.t(
                                    "Модель %1 (%2) уже встановлена. Перезавантажити файли заново?",
                                    "Model %1 (%2) is already installed. Redownload files?"
                                ).arg(modelCard.tag).arg(modelCard.modelData.sizeText)
                                color: Theme.amber200
                                font.pixelSize: Typography.xs
                                wrapMode: Text.WordWrap
                            }

                            TactileButton {
                                variant: "ghost"
                                text: I18n.t("Скасувати", "Cancel")
                                fontSize: Typography.xs
                                implicitHeight: 28
                                onClicked: modelCard.confirmReinstall = false
                            }

                            TactileButton {
                                variant: "primary"
                                iconLeft: "refresh-cw"
                                iconSize: 12
                                text: I18n.t("Підтвердити", "Confirm")
                                fontSize: Typography.xs
                                implicitHeight: 28
                                onClicked: {
                                    modelCard.confirmReinstall = false
                                    backendVM.downloadLocalModel(modelCard.tag)
                                }
                            }
                        }
                    }

                    // Inline confirmation bar for deleting a downloaded model
                    Rectangle {
                        visible: modelCard.confirmDelete && modelCard.isInstalled && !modelCard.isDeletingThis
                        Layout.fillWidth: true
                        implicitHeight: confirmDelRow.implicitHeight + 14
                        radius: Theme.radiusSm
                        color: Theme.alpha(Theme.rose500, 0.10)
                        border.width: 1
                        border.color: Theme.alpha(Theme.rose400, 0.40)

                        RowLayout {
                            id: confirmDelRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 8
                            spacing: 8

                            AppText {
                                Layout.fillWidth: true
                                text: I18n.t(
                                    "Видалити %1 (%2)? Звільниться місце на диску.",
                                    "Delete %1 (%2)? This will free up disk space."
                                ).arg(modelCard.tag).arg(modelCard.modelData.sizeText)
                                color: Theme.rose200
                                font.pixelSize: Typography.xs
                                wrapMode: Text.WordWrap
                            }

                            TactileButton {
                                variant: "ghost"
                                text: I18n.t("Скасувати", "Cancel")
                                fontSize: Typography.xs
                                implicitHeight: 28
                                onClicked: modelCard.confirmDelete = false
                            }

                            TactileButton {
                                variant: "danger"
                                iconLeft: "trash-2"
                                iconSize: 12
                                text: I18n.t("Підтвердити", "Confirm")
                                fontSize: Typography.xs
                                implicitHeight: 28
                                onClicked: {
                                    modelCard.confirmDelete = false
                                    backendVM.deleteLocalModel(modelCard.tag)
                                }
                            }
                        }
                    }

                    // Download progress bar for this model
                    ColumnLayout {
                        visible: modelCard.isDownloadingThis
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Spinner { size: 14; color: Theme.blue400 }
                            AppText {
                                Layout.fillWidth: true
                                text: I18n.t("Завантажується модель… зачекайте, %1%", "Downloading model… please wait, %1%")
                                    .arg(backendVM.modelDownloadProgress)
                                color: Theme.blue300
                                font.pixelSize: Typography.xs
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 5
                            radius: 3
                            color: Theme.zinc800

                            Rectangle {
                                width: parent.width * Math.max(0.03, backendVM.modelDownloadProgress / 100.0)
                                height: parent.height
                                radius: 3
                                color: Theme.blue500
                                Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                            }
                        }
                    }
                }
            }
        }
    }

    Section {
        id: adaptiveSection
        visible: page.activeTab === 2
        heading: I18n.t("Адаптивний режим", "Adaptive Mode")

        property real pulsePhase: 0.0
        SequentialAnimation on pulsePhase {
            running: page.adaptiveHighlightActive
            loops: Animation.Infinite
            NumberAnimation { from: 0.0; to: 1.0; duration: 480; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.0; duration: 480; easing.type: Easing.InOutSine }
        }
        strokeColor: page.adaptiveHighlightActive
            ? Theme.alpha(Theme.blue400, 0.35 + 0.65 * adaptiveSection.pulsePhase)
            : Theme.borderGlass
        fillColor: page.adaptiveHighlightActive
            ? Qt.tint(Theme.surfaceCard, Theme.alpha(Theme.blue500, 0.05 + 0.10 * adaptiveSection.pulsePhase))
            : Theme.surfaceCard
        Behavior on strokeColor { ColorAnimation { duration: 180 } }

        // Compact mode toggle row with ? help tip
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                AppText {
                    text: I18n.t("Режим програми", "App mode")
                    font.weight: Typography.medium
                }
                HelpTip {
                    tipText: I18n.t(
                        "• Звичайний: програма працює однаково для всіх. Файл профілю (якщо він є) лише зберігається для перегляду.\n• Адаптивний: підлаштовує Щоденний квіз (~80% питань під вашу роль і стек), План навчання / Підготовку (автопідстановка профілю) та Співбесіду (враховує ваш досвід і незнайомі технології при оцінюванні).\n• Перемикання перезапускає програму.\n\nЧому «Адаптивний» може бути недоступний: спочатку опишіть себе в полі нижче й дайте локальній моделі сформувати валідний профіль — одразу після цього перемикач розблокується.",
                        "• Standard: the app works identically for everyone. If a profile file exists, it is only stored for viewing.\n• Adaptive: tailors Daily Quiz (~80% questions match your role & stack), Study Plan / Preparation (auto-fills your saved profile), and Interview (factors your experience & unfamiliar tools into scoring).\n• Switching restarts the app.\n\nWhy Adaptive may be disabled: describe yourself below first and let the local model build a valid profile — the switch unlocks right after."
                    )
                }
                Badge {
                    visible: !backendVM.hasUserProfile
                    tone: "neutral"
                    text: I18n.t("Спершу налаштуйте профіль", "Configure profile first")
                    fontSize: Typography.tiny
                }
            }

            SegmentedControl {
                Layout.preferredWidth: 240
                enabled: backendVM.hasUserProfile
                opacity: enabled ? 1.0 : 0.45
                model: [
                    { value: "standard", label: I18n.t("Звичайний", "Standard") },
                    { value: "adaptive", label: I18n.t("Адаптивний", "Adaptive") }
                ]
                currentValue: backendVM.adaptiveMode ? "adaptive" : "standard"
                onActivated: (val) => {
                    const enableAdaptive = val === "adaptive"
                    if (enableAdaptive !== backendVM.adaptiveMode) {
                        page.pendingAdaptiveMode = enableAdaptive
                        page.adaptiveConfirmOpen = true
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.borderFaint
        }

        // Compact paragraph prompt for local model analysis
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                AppText {
                    text: backendVM.hasUserProfile
                        ? I18n.t("Оновити профіль через модель", "Update profile via model")
                        : I18n.t("Профіль кандидата", "Candidate profile")
                    font.weight: Typography.medium
                }
                HelpTip {
                    tipText: I18n.t(
                        "Напишіть 1 абзац про себе: хто ви, цільова вакансія і рівень, які технології знаєте і з чим ще не працювали. Модель сформує файл у «Профіль → Інформація про тебе».",
                        "Write one paragraph: your target role & level, known frameworks, and tools you haven't used yet. The model will save a structured file under Profile → About you."
                    )
                }
                Item { Layout.fillWidth: true }
                Badge {
                    visible: backendVM.modelState !== "ready"
                    tone: "amber"
                    text: I18n.t("Потрібна активна модель", "Active model required")
                    fontSize: Typography.tiny
                }
            }

            DarkTextArea {
                id: profileParagraphInput
                Layout.fillWidth: true
                implicitHeight: 96
                enabled: backendVM.modelState === "ready" && !backendVM.isAnalyzingProfile
                text: page.paragraphDraft
                onTextChanged: page.paragraphDraft = text
                placeholderText: I18n.t(
                    "Опишіть себе в 1 абзац: роль, рівень, стек і чого ще не знаєте…",
                    "Describe yourself in 1 paragraph: role, level, stack, and unfamiliar tools…"
                )
            }

            AlertBox {
                visible: backendVM.profileError !== ""
                Layout.fillWidth: true
                text: backendVM.profileError
            }

            Rectangle {
                visible: backendVM.isAnalyzingProfile
                Layout.fillWidth: true
                implicitHeight: analyzeRow.implicitHeight + 20
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.blue500, 0.12)
                border.width: 1
                border.color: Theme.alpha(Theme.blue400, 0.45)

                RowLayout {
                    id: analyzeRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 10
                    Spinner { size: 16; color: Theme.blue400 }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t(
                            "Будь ласка, зачекайте — локальна модель аналізує ваш текст і формує файл профілю…",
                            "Please wait — the local model is analyzing your description and creating your profile…"
                        )
                        color: Theme.blue200
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                visible: page.profileAnalysisSuccessBanner && !backendVM.isAnalyzingProfile
                Layout.fillWidth: true
                implicitHeight: successRow.implicitHeight + 18
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.emerald500, 0.12)
                border.width: 1
                border.color: Theme.alpha(Theme.emerald400, 0.45)

                RowLayout {
                    id: successRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 10
                    Icon { name: "circle-check"; size: 16; color: Theme.emerald400 }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t(
                            "Профіль сформовано! Ви можете переглянути його у вкладці «Профіль → Інформація про тебе» та увімкнути Адаптивний режим вище.",
                            "Profile ready! View it under Profile → About you and toggle Adaptive mode above."
                        )
                        color: Theme.emerald300
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                    TactileButton {
                        variant: "secondary"
                        text: I18n.t("Переглянути", "View")
                        fontSize: Typography.xs
                        implicitHeight: 28
                        onClicked: rootWindow.openProfileTab(0)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "primary"
                    iconLeft: "send"
                    iconSize: 14
                    text: backendVM.isAnalyzingProfile
                        ? I18n.t("Аналізую…", "Analyzing…")
                        : I18n.t("Надіслати в модель", "Analyze with model")
                    fontSize: Typography.xs
                    implicitHeight: 36
                    busy: backendVM.isAnalyzingProfile
                    enabled: backendVM.modelState === "ready"
                        && !backendVM.isAnalyzingProfile
                        && page.paragraphDraft.trim().length >= 10
                    onClicked: {
                        page.profileAnalysisSuccessBanner = false
                        backendVM.analyzeUserProfile(page.paragraphDraft, settingsVM.uiLanguage)
                    }
                }
            }
        }
    }

    // =========================================================================
    // TAB 3: SETTINGS (UI SCALE, MIC MODE + CUSTOM SHORTCUTS)
    // =========================================================================
    Section {
        visible: page.activeTab === 3
        heading: I18n.t("Масштаб інтерфейсу (роздільність екрана)", "Interface Scale (Resolution)")

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                AppText {
                    text: I18n.t("Розмір кнопок, тексту та панелей", "Size of buttons, text, and panels")
                    font.weight: Typography.medium
                }
                AppText {
                    text: I18n.t("Застосовується після перезапуску програми (для точної геометрії 3D-аватара).", "Takes effect after restarting the app (keeps 3D avatar geometry exact).")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }

            SelectBox {
                Layout.preferredWidth: 210
                model: [
                    { value: "auto", label: I18n.t("Авто (системний)", "Auto (system)") },
                    { value: "85", label: "85% (1280×720)" },
                    { value: "100", label: "100% (1920×1080)" },
                    { value: "125", label: "125% (2560×1440)" },
                    { value: "150", label: "150% (3840×2160)" }
                ]
                currentValue: settingsVM.uiScaleMode
                onActivated: (val) => settingsVM.uiScaleMode = val
            }
        }

        AlertBox {
            visible: settingsVM.uiScaleRestartRequired
            Layout.fillWidth: true
            tone: "info"
            text: I18n.t(
                "Перезапустіть Dev Dialogue, щоб застосувати новий масштаб інтерфейсу.",
                "Restart Dev Dialogue to apply the new interface scale."
            )
        }
    }

    Section {
        visible: page.activeTab === 3
        heading: I18n.t("Мікрофон", "Microphone")

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            // Hold-to-Talk Mode Card
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: holdRow.implicitHeight + 20
                radius: Theme.radiusMd
                color: settingsVM.micMode === "hold" ? Theme.alpha(Theme.blue500, 0.14) : Theme.backgroundCard
                border.width: 1
                border.color: settingsVM.micMode === "hold" ? Theme.alpha(Theme.blue500, 0.65) : Theme.borderGlass

                MouseArea {
                    id: holdArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: settingsVM.micMode = "hold"
                }

                AppToolTip {
                    visible: holdArea.containsMouse
                    text: qsTr("Натисніть і тримайте клавішу або кнопку, поки говорите. Відпустіть — запис одразу розпізнається й надішлеться.")
                }

                RowLayout {
                    id: holdRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 16
                    anchors.topMargin: 11
                    anchors.bottomMargin: 11
                    spacing: 8
                    Icon { name: "mic"; size: 15; color: settingsVM.micMode === "hold" ? Theme.blue400 : Theme.zinc400 }
                    AppText {
                        Layout.fillWidth: true
                        text: qsTr("Утримання (Push-to-Talk)")
                        font.weight: Typography.semibold
                        font.pixelSize: Typography.sm
                    }
                    Badge {
                        visible: settingsVM.micMode === "hold"
                        tone: "blue"
                        text: qsTr("Активно")
                        fontSize: Typography.tiny
                    }
                }
            }

            // Toggle Mode Card
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: toggleRow.implicitHeight + 20
                radius: Theme.radiusMd
                color: settingsVM.micMode === "toggle" ? Theme.alpha(Theme.emerald500, 0.14) : Theme.backgroundCard
                border.width: 1
                border.color: settingsVM.micMode === "toggle" ? Theme.alpha(Theme.emerald500, 0.65) : Theme.borderGlass

                MouseArea {
                    id: toggleArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: settingsVM.micMode = "toggle"
                }

                AppToolTip {
                    visible: toggleArea.containsMouse
                    text: qsTr("Перше натискання вмикає мікрофон, повторне натискання вимикає його та надсилає відповідь AI-моделі.")
                }

                RowLayout {
                    id: toggleRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 16
                    anchors.topMargin: 11
                    anchors.bottomMargin: 11
                    spacing: 8
                    Icon { name: "mic"; size: 15; color: settingsVM.micMode === "toggle" ? Theme.emerald400 : Theme.zinc400 }
                    AppText {
                        Layout.fillWidth: true
                        text: qsTr("Натиснув — говориш (Toggle)")
                        font.weight: Typography.semibold
                        font.pixelSize: Typography.sm
                    }
                    Badge {
                        visible: settingsVM.micMode === "toggle"
                        tone: "emerald"
                        text: qsTr("Активно")
                        fontSize: Typography.tiny
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            spacing: 12

            Item {
                Layout.fillWidth: true
                implicitHeight: muteLabel.implicitHeight
                HoverHandler { id: muteHover }
                AppText {
                    id: muteLabel
                    text: qsTr("Мут мікрофона")
                    font.weight: Typography.medium
                }
                AppToolTip {
                    visible: muteHover.hovered
                    text: qsTr("Коли увімкнено — мікрофон блокується й не записує голос навіть при натисканні хоткея.")
                }
            }
            ToggleSwitch {
                checked: micService.muted
                onToggled: micService.setMuted(!micService.muted)
            }
        }
    }

    Section {
        visible: page.activeTab === 3
        heading: I18n.t("Гарячі клавіші", "Hotkeys")

        RowLayout {
            visible: page.listeningAction.length > 0
            Layout.fillWidth: true
            AppText {
                Layout.fillWidth: true
                text: qsTr("Натисніть клавішу або комбінацію (Esc — скасувати)")
                color: Theme.blue300
                font.pixelSize: Typography.xs
            }
        }

        Repeater {
            model: [
                {
                    id: "micTalk",
                    icon: "mic",
                    title: qsTr("Мікрофон (говорити)"),
                    desc: settingsVM.micMode === "hold"
                        ? qsTr("Утримання запускає запис (Parakeet STT), відпускання — надсилає.")
                        : qsTr("Натискання перемикає запис увімк./вимк. та надсилає текст."),
                    keys: settingsVM.micTalkShortcut
                },
                {
                    id: "micMute",
                    icon: "mic-off",
                    title: qsTr("Мут мікрофона"),
                    desc: qsTr("Швидко блокує або відновлює мікрофон."),
                    keys: settingsVM.micMuteShortcut
                },
                {
                    id: "aiMute",
                    icon: "bot",
                    title: qsTr("Голос AI"),
                    desc: qsTr("Перемикає озвучення AI-інтерв'юера Владислава."),
                    keys: settingsVM.aiMuteShortcut
                }
            ]

            Rectangle {
                id: bindRow
                required property var modelData
                readonly property bool isListening: page.listeningAction === modelData.id

                Layout.fillWidth: true
                implicitHeight: bindLayout.implicitHeight + 12
                radius: Theme.radiusMd
                color: isListening ? Theme.alpha(Theme.blue500, 0.12) : Theme.backgroundCard
                border.width: 1
                border.color: isListening ? Theme.blue500 : Theme.borderGlass

                HoverHandler { id: bindHover }

                AppToolTip {
                    visible: bindHover.hovered && !bindRow.isListening
                    text: bindRow.modelData.desc
                }

                RowLayout {
                    id: bindLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    spacing: 10

                    Icon {
                        name: bindRow.modelData.icon
                        size: 15
                        color: bindRow.isListening ? Theme.blue400 : Theme.zinc300
                    }

                    AppText {
                        Layout.fillWidth: true
                        text: bindRow.modelData.title
                        font.weight: Typography.medium
                        font.pixelSize: Typography.sm
                    }

                    Rectangle {
                        implicitWidth: Math.max(84, keyLabel.implicitWidth + 20)
                        implicitHeight: 28
                        radius: Theme.radiusXs
                        color: bindRow.isListening ? Theme.alpha(Theme.blue600, 0.25) : Theme.zinc800
                        border.width: 1
                        border.color: bindRow.isListening ? Theme.blue400 : Theme.borderStrong

                        MonoText {
                            id: keyLabel
                            anchors.centerIn: parent
                            text: bindRow.isListening ? qsTr("Натисніть...") : bindRow.modelData.keys
                            color: bindRow.isListening ? Theme.blue300 : Theme.zinc100
                            font.pixelSize: Typography.xs
                        }
                    }

                    TactileButton {
                        variant: bindRow.isListening ? "danger" : "secondary"
                        text: bindRow.isListening ? qsTr("Скасувати") : qsTr("Змінити")
                        fontSize: Typography.xs
                        implicitHeight: 28
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: {
                            if (bindRow.isListening) {
                                page.stopShortcutCapture()
                            } else {
                                page.startShortcutCapture(bindRow.modelData.id)
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            TactileButton {
                variant: "ghost"
                iconLeft: "rotate-ccw"
                iconSize: 12
                text: qsTr("Скинути типові")
                fontSize: Typography.micro
                implicitHeight: 28
                leftPadding: 10
                rightPadding: 10
                onClicked: {
                    page.stopShortcutCapture()
                    settingsVM.resetShortcutsToDefaults()
                }
            }
        }
    }

    Section {
        visible: page.activeTab === 3
        heading: I18n.t("Навігаційні комбінації", "Navigation shortcuts")

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 32
            rowSpacing: 10

            Repeater {
                model: [
                    { keys: "Ctrl+1", action: I18n.t("Головна", "Home") },
                    { keys: "Ctrl+2", action: I18n.t("Нова співбесіда", "New interview") },
                    { keys: "Ctrl+3", action: I18n.t("Тренування", "Practice") },
                    { keys: "Ctrl+4", action: I18n.t("План навчання", "Study plan") },
                    { keys: "Ctrl+5", action: I18n.t("Щоденний квіз", "Daily quiz") },
                    { keys: "Ctrl+6", action: I18n.t("Бібліотека", "Library") },
                    { keys: "Ctrl+7", action: I18n.t("Таблиця лідерів", "Leaderboard") },
                    { keys: "Ctrl+8", action: I18n.t("Налаштування", "Settings") },
                    { keys: "Ctrl+9", action: I18n.t("Поточне інтерв'ю", "Current interview") },
                    { keys: "Ctrl+,", action: I18n.t("Профіль", "Profile") },
                    { keys: "Ctrl+B", action: I18n.t("Згорнути або розгорнути меню", "Collapse or expand the sidebar") },
                    { keys: "Enter", action: I18n.t("Надіслати відповідь", "Send an answer") },
                    { keys: "Shift+Enter", action: I18n.t("Новий рядок у відповіді", "New line in an answer") }
                ]
                RowLayout {
                    id: shortcutRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12
                    Rectangle {
                        implicitWidth: 128
                        implicitHeight: 26
                        radius: Theme.radiusXs
                        color: Theme.backgroundCard
                        border.width: 1
                        border.color: Theme.borderStrong
                        MonoText {
                            anchors.centerIn: parent
                            text: shortcutRow.modelData.keys
                            color: Theme.zinc200
                            font.pixelSize: Typography.tiny
                        }
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: shortcutRow.modelData.action
                        color: Theme.zinc300
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ Footer / Sign out
    ColumnLayout {
        visible: !page.settingsMode && page.activeTab === 0
        Layout.preferredWidth: Math.min(page.bodyWidth, 760)
        Layout.maximumWidth: 760
        Layout.alignment: Qt.AlignHCenter
        spacing: 10

        TactileButton {
            visible: !settingsVM.isGuest
            Layout.fillWidth: true
            variant: "danger"
            text: I18n.t("Вийти", "Sign out")
            iconLeft: "log-out"
            iconSize: 15
            fontSize: Typography.sm
            implicitHeight: 42
            onClicked: authVM.logout()
        }

        MonoText {
            Layout.alignment: Qt.AlignHCenter
            text: "Dev Dialogue v" + Qt.application.version
            color: Theme.textMuted
        }
    }

    // Confirmation dialog before switching Adaptive <-> Standard mode (requires app restart)
    ModalOverlay {
        open: page.adaptiveConfirmOpen
        dialogWidth: 460
        onCloseRequested: page.adaptiveConfirmOpen = false

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 14

            AppText {
                Layout.fillWidth: true
                text: page.pendingAdaptiveMode
                    ? I18n.t("Перемкнути в Адаптивний режим?", "Switch to Adaptive mode?")
                    : I18n.t("Повернутися у Звичайний режим?", "Switch back to Standard mode?")
                font.pixelSize: Typography.lg
                font.weight: Typography.bold
            }

            AppText {
                Layout.fillWidth: true
                text: I18n.t(
                    "Для застосування нового режиму застосунок автоматично перезапуститься.",
                    "Dev Dialogue will automatically restart to apply the selected mode."
                )
                color: Theme.zinc300
                font.pixelSize: Typography.sm
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: modeChangesCol.implicitHeight + 20
                radius: Theme.radiusMd
                color: Theme.backgroundCard
                border.width: 1
                border.color: Theme.borderFaint

                ColumnLayout {
                    id: modeChangesCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 6

                    AppText {
                        Layout.fillWidth: true
                        text: page.pendingAdaptiveMode
                            ? I18n.t("• Щоденний квіз: частіше випадатимуть питання під вашу вакансію і стек.", "• Daily Quiz: strongly favors questions matching your track & stack.")
                            : I18n.t("• Щоденний квіз: рівномірний вибір питань по всіх напрямках.", "• Daily Quiz: balanced question selection across all tracks.")
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: page.pendingAdaptiveMode
                            ? I18n.t("• Підготовка: автоматично використовує ваш збережений AI-профіль.", "• Preparation: automatically uses your saved AI profile.")
                            : I18n.t("• Підготовка: стандартне ручне заповнення навичок і досвіду.", "• Preparation: standard manual skills & experience input.")
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: page.pendingAdaptiveMode
                            ? I18n.t("• Співбесіда: враховує ваш досвід і незнайомі технології при оцінюванні.", "• Interview: factors your background & unfamiliar tools into scoring.")
                            : I18n.t("• Файл профілю залишиться для перегляду, але не впливатиме на програму.", "• Your profile file stays viewable without affecting app behavior.")
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "ghost"
                    text: I18n.t("Скасувати", "Cancel")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: page.adaptiveConfirmOpen = false
                }
                TactileButton {
                    variant: "primary"
                    iconLeft: "refresh-cw"
                    iconSize: 13
                    text: I18n.t("Перезапустити", "Restart")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: {
                        const target = page.pendingAdaptiveMode
                        page.adaptiveConfirmOpen = false
                        toast.show(I18n.t("Перезапуск програми в новому режимі…", "Restarting in the selected mode…"), "info")
                        backendVM.setAdaptiveModeAndRestart(target)
                    }
                }
            }
        }
    }
}
