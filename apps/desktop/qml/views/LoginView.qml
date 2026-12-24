pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Split Sign-In / Sign-Up screen:
// - Left panel: DEV DIALOGUE brand mark, description, presentation & GitHub links
// - Right panel: auth form card with full smooth form morph transition, language switcher, offline & demo access
Item {
    id: view

    signal notify(string message, string tone)

    property bool blobMotionAllowed: true
    property string mode: "signin"          // Drives the SegmentedControl immediately
    property string displayMode: "signin"   // Swaps mid-fade so the whole form morphs smoothly
    property string pendingMode: "signin"
    property string localError
    property string successMessage
    readonly property bool signUp: displayMode === "signup"
    readonly property string rawErrorText: localError !== "" ? localError : authVM.errorMessage
    readonly property string errorText: localizeError(rawErrorText)
    readonly property string resolvedSuccessText: {
        if (successMessage !== "") return successMessage
        if (authVM.successMessage.startsWith("CONFIRM_EMAIL:")) {
            const addr = authVM.successMessage.slice(14)
            return I18n.t(
                "Реєстрація успішна! Перевірте пошту " + addr + " і підтвердіть адресу перед входом.",
                "Registration successful! Check " + addr + " and confirm your email before signing in."
            )
        }
        return authVM.successMessage
    }

    function localizeError(raw) {
        if (!raw || raw === "") return ""
        const lower = raw.toLowerCase()
        if (raw === "AUTH_NOT_CONFIGURED")
            return I18n.t("Хмарна автентифікація не налаштована (відсутній ключ Supabase).", "Cloud authentication is not configured (missing Supabase anon key).")
        if (lower.includes("invalid login credentials") || lower.includes("invalid_grant"))
            return I18n.t("Неправильна електронна пошта або пароль.", "Invalid email or password.")
        if (lower.includes("already registered") || lower.includes("user already exists"))
            return I18n.t("Користувач із такою поштою вже зареєстрований.", "An account with this email is already registered.")
        if (lower.includes("email not confirmed"))
            return I18n.t("Підтвердіть електронну пошту за посиланням у листі перед входом.", "Please confirm your email address before signing in.")
        if (lower.includes("timeout") || lower.includes("timed out") || apiClient.isWakingUp)
            return I18n.t("Сервер прокидається або відповідає занадто довго. Спробуйте ще раз за кілька секунд.", "Server is waking up or timed out. Please try again in a few seconds.")
        if (lower.includes("host") || lower.includes("network") || lower.includes("connection") || lower.includes("refused"))
            return I18n.t("Немає з'єднання із сервером. Перевірте мережу або увійдіть в офлайн-режим.", "No network connection to server. Check your connection or work offline.")
        return raw
    }

    function resetMessages() {
        localError = ""
        successMessage = ""
    }
    function switchMode(newMode) {
        if (mode === newMode) return
        mode = newMode
        pendingMode = newMode
        resetMessages()
        modeSwapAnim.restart()
    }
    function submit() {
        resetMessages()
        const email = emailField.text.trim()
        const password = passwordField.text
        if (email === "" || password === "") {
            localError = I18n.t("Введіть електронну пошту та пароль.", "Enter your email and password.")
            return
        }
        if (!validators.isValidEmail(email)) {
            localError = I18n.t("Введіть коректну електронну пошту.", "Please enter a valid email address.")
            return
        }
        if (signUp) {
            const nickname = nicknameField.text.trim()
            if (!validators.isValidNickname(nickname)) {
                localError = I18n.t(
                    "Нікнейм: 3–20 символів — латиниця, цифри, _ або - (без пробілів).",
                    "Nickname must be 3–20 characters: English letters, digits, _ or - (no spaces allowed)."
                )
                return
            }
            const pwdErr = validators.passwordError(password, settingsVM.uiLanguage === "uk")
            if (pwdErr !== "") {
                localError = pwdErr
                return
            }
            if (password !== confirmField.text) {
                localError = I18n.t("Паролі не збігаються.", "Passwords do not match.")
                return
            }
            authVM.registerUser(email, password, nickname)
        } else {
            authVM.loginWithEmail(email, password)
        }
    }
    function demoLogin(role) {
        resetMessages()
        authVM.mockLogin(role)
    }

    onVisibleChanged: {
        if (visible) {
            resetMessages()
            passwordField.text = ""
            confirmField.text = ""
            entryAnim.restart()
            emailField.forceActiveFocus()
        }
    }

    Connections {
        target: authVM
        function onAuthStateChanged() {
            if (authVM.isAuthenticated)
                navVM.navigateToDashboard()
        }
    }

    Rectangle { anchors.fill: parent; color: Theme.zinc950 }

    GlowBlob {
        id: ambientBlob
        width: 720
        height: 520
        x: (view.width - width) / 2
        y: (view.height - height) / 2 - 40
        color: Theme.blue600
        strength: 0.18

        property real vx: 250.0
        property real vy: 195.0
        property bool motionStarted: false

        function resetToCenter() {
            ambientBlob.motionStarted = false
            ambientBlob.x = (view.width - ambientBlob.width) / 2
            ambientBlob.y = (view.height - ambientBlob.height) / 2 - 40
            const dirX = Math.random() < 0.5 ? 1 : -1
            const dirY = Math.random() < 0.5 ? 1 : -1
            ambientBlob.vx = dirX * (220 + Math.random() * 80)
            ambientBlob.vy = dirY * (170 + Math.random() * 70)
        }

        Component.onCompleted: resetToCenter()

        Connections {
            target: view
            function onVisibleChanged() {
                if (view.visible) {
                    ambientBlob.resetToCenter()
                    if (view.blobMotionAllowed)
                        blobStartDelay.restart()
                } else {
                    blobStartDelay.stop()
                    ambientBlob.motionStarted = false
                }
            }
            function onBlobMotionAllowedChanged() {
                if (view.blobMotionAllowed && view.visible) {
                    ambientBlob.resetToCenter()
                    blobStartDelay.restart()
                } else {
                    blobStartDelay.stop()
                    ambientBlob.motionStarted = false
                }
            }
        }

        Timer {
            id: blobStartDelay
            interval: 450
            repeat: false
            running: view.visible && view.blobMotionAllowed && !ambientBlob.motionStarted
            onTriggered: {
                ambientBlob.x = (view.width - ambientBlob.width) / 2
                ambientBlob.y = (view.height - ambientBlob.height) / 2 - 40
                ambientBlob.motionStarted = true
            }
        }

        Timer {
            interval: 16
            repeat: true
            running: view.visible && view.blobMotionAllowed && ambientBlob.motionStarted && view.width > 0 && view.height > 0
            onTriggered: {
                const dt = 0.016
                const minX = -ambientBlob.width * 0.42
                const maxX = view.width - ambientBlob.width * 0.58
                const minY = -ambientBlob.height * 0.42
                const maxY = view.height - ambientBlob.height * 0.58

                let nx = ambientBlob.x + ambientBlob.vx * dt
                let ny = ambientBlob.y + ambientBlob.vy * dt

                if (nx <= minX) {
                    nx = minX
                    ambientBlob.vx = Math.abs(ambientBlob.vx) * (0.94 + Math.random() * 0.12)
                    ambientBlob.vy += (Math.random() - 0.5) * 32
                } else if (nx >= maxX) {
                    nx = maxX
                    ambientBlob.vx = -Math.abs(ambientBlob.vx) * (0.94 + Math.random() * 0.12)
                    ambientBlob.vy += (Math.random() - 0.5) * 32
                }

                if (ny <= minY) {
                    ny = minY
                    ambientBlob.vy = Math.abs(ambientBlob.vy) * (0.94 + Math.random() * 0.12)
                    ambientBlob.vx += (Math.random() - 0.5) * 32
                } else if (ny >= maxY) {
                    ny = maxY
                    ambientBlob.vy = -Math.abs(ambientBlob.vy) * (0.94 + Math.random() * 0.12)
                    ambientBlob.vx += (Math.random() - 0.5) * 32
                }

                // Keep DVD bounce brisk and lively
                const clampSpeed = (v, minS, maxS) => {
                    const s = v < 0 ? -1 : 1
                    const m = Math.max(minS, Math.min(maxS, Math.abs(v)))
                    return s * m
                }
                ambientBlob.vx = clampSpeed(ambientBlob.vx, 200, 320)
                ambientBlob.vy = clampSpeed(ambientBlob.vy, 155, 255)

                ambientBlob.x = nx
                ambientBlob.y = ny
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
    }

    // Top-right Language Switcher
    SegmentedControl {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 22
        anchors.rightMargin: 28
        z: 10
        width: 116
        height: 40
        glassActive: true
        quietInactiveHover: true
        brightenAllOnTrayHover: true
        model: [
            { value: "uk", label: "UA" },
            { value: "en", label: "EN" }
        ]
        currentValue: settingsVM.uiLanguage
        onActivated: (val) => settingsVM.uiLanguage = val
    }

    property real formOffsetY: 0
    property real entryOffsetY: 0

    ParallelAnimation {
        id: entryAnim
        NumberAnimation { target: splitRow; property: "opacity"; from: 0; to: 1; duration: 280; easing.type: Easing.OutCubic }
        NumberAnimation { target: view; property: "entryOffsetY"; from: 12; to: 0; duration: 300; easing.type: Easing.OutCubic }
    }

    // Full-form smooth morph: fade/slide out -> swap fields/title/submit -> card height animates smoothly -> fade/slide in
    SequentialAnimation {
        id: modeSwapAnim
        ParallelAnimation {
            NumberAnimation { target: morphBody; property: "opacity"; to: 0.0; duration: 120; easing.type: Easing.InCubic }
            NumberAnimation { target: view; property: "formOffsetY"; to: -8; duration: 120; easing.type: Easing.InCubic }
        }
        ScriptAction {
            script: {
                view.displayMode = view.pendingMode
                view.formOffsetY = 8
            }
        }
        ParallelAnimation {
            NumberAnimation { target: morphBody; property: "opacity"; to: 1.0; duration: 210; easing.type: Easing.OutCubic }
            NumberAnimation { target: view; property: "formOffsetY"; to: 0; duration: 210; easing.type: Easing.OutCubic }
        }
    }

    component ShowcaseLinkCard: AbstractButton {
        id: linkCard
        property string linkTitle: ""
        property string linkDesc: ""
        property string linkUrl: ""
        property string iconName: "globe"

        Layout.fillWidth: true
        implicitHeight: linkCol.implicitHeight + 28
        hoverEnabled: true
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        onClicked: Qt.openUrlExternally(linkCard.linkUrl)

        background: Rectangle {
            radius: Theme.radiusLg
            color: linkCard.hovered ? Theme.alpha(Theme.zinc800, 0.55) : Theme.alpha(Theme.zinc900, 0.65)
            border.width: 1
            border.color: linkCard.hovered ? Theme.alpha(Theme.blue500, 0.45) : Theme.borderGlass
            Behavior on color { ColorAnimation { duration: 150 } }
            Behavior on border.color { ColorAnimation { duration: 150 } }
        }
        contentItem: RowLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                Layout.alignment: Qt.AlignTop
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.blue500, 0.14)
                border.width: 1
                border.color: Theme.alpha(Theme.blue500, 0.3)
                Icon {
                    anchors.centerIn: parent
                    name: linkCard.iconName
                    size: 18
                    color: Theme.blue300
                }
            }

            ColumnLayout {
                id: linkCol
                Layout.fillWidth: true
                Layout.minimumWidth: 100
                spacing: 3
                AppText {
                    Layout.fillWidth: true
                    text: linkCard.linkTitle
                    font.pixelSize: Typography.sm
                    font.weight: Typography.semibold
                    wrapMode: Text.WordWrap
                }
                AppText {
                    Layout.fillWidth: true
                    text: linkCard.linkDesc
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                    lineHeight: 1.3
                }
                MonoText {
                    Layout.fillWidth: true
                    text: linkCard.linkUrl
                    color: Theme.blue400
                    font.pixelSize: Typography.micro
                    elide: Text.ElideRight
                }
            }

            Icon {
                Layout.alignment: Qt.AlignVCenter
                name: "chevron-right"
                size: 15
                color: linkCard.hovered ? Theme.blue300 : Theme.zinc500
            }
        }
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, splitRow.implicitHeight + 96)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThemedScrollBar {}

        // Explicit side-by-side layout (prevents right form card from stretching over the left column)
        Item {
            id: splitRow
            width: Math.min(scroller.width - 64, 1020)
            implicitHeight: Math.max(leftCol.implicitHeight, rightCol.implicitHeight)
            height: implicitHeight
            x: Math.round((scroller.width - width) / 2)
            y: Math.max(48, Math.round((scroller.contentHeight - height) / 2)) + view.entryOffsetY

            readonly property int rightWidth: Math.min(420, Math.max(360, Math.round(width * 0.43)))
            readonly property int gap: width >= 880 ? 52 : 32

            // ---------------------------------------------- LEFT: Brand & Links
            ColumnLayout {
                id: leftCol
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(240, splitRow.width - splitRow.rightWidth - splitRow.gap)
                spacing: 20

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 20
                    Image {
                        Layout.preferredWidth: 76
                        Layout.preferredHeight: 76
                        source: Qt.resolvedUrl("../../resources/app/app-icon.svg")
                        sourceSize.width: 152
                        sourceSize.height: 152
                        smooth: true
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: "DEV DIALOGUE"
                        font.pixelSize: 40
                        font.weight: Font.Black
                        font.letterSpacing: 2.0
                        color: Theme.zinc100
                        wrapMode: Text.WordWrap
                    }
                }

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t(
                        "Інтерактивний тренажер технічних співбесід із ШІ-інтерв'юером, 3D-аватаром, голосовим розпізнаванням, планами навчання та детальною аналітикою прогресу.",
                        "Interactive technical interview trainer with an AI interviewer, 3D avatar, voice recognition, personalized study plans, and detailed progress analytics."
                    )
                    color: Theme.zinc300
                    font.pixelSize: Typography.base
                    lineHeight: 1.5
                    wrapMode: Text.WordWrap
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    spacing: 12

                    ShowcaseLinkCard {
                        iconName: "sparkles"
                        linkTitle: I18n.t("Презентація проєкту (Web)", "Project Presentation (Web)")
                        linkDesc: I18n.t(
                            "Дізнайтесь більше про можливості Dev Dialogue, архітектуру тренувань, треки підготовки та веб-версію симулятора.",
                            "Explore Dev Dialogue features, interview architecture, preparation tracks, and the live web overview."
                        )
                        linkUrl: "https://dev-dialogue-web.onrender.com/"
                    }

                    ShowcaseLinkCard {
                        iconName: "code-xml"
                        linkTitle: I18n.t("Вихідний код на GitHub", "Source Code on GitHub")
                        linkDesc: I18n.t(
                            "Відкритий репозиторій проєкту: Qt 6 / QML десктоп, ASP.NET Core API, Next.js веб-додаток, історія змін та релізи.",
                            "Open repository containing the Qt 6 / QML desktop client, ASP.NET Core API, Next.js web app, changelog, and releases."
                        )
                        linkUrl: "https://github.com/iberikofer/dev-dialogue"
                    }
                }
            }

            // ---------------------------------------------- RIGHT: Auth Card (fixed width)
            ColumnLayout {
                id: rightCol
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: splitRow.rightWidth
                spacing: 0

                Rectangle {
                    id: authCard
                    Layout.fillWidth: true
                    implicitHeight: cardInner.implicitHeight + 56
                    Behavior on implicitHeight {
                        NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                    }
                    radius: Theme.radiusXl
                    color: "#0e0e11"
                    border.width: 1
                    border.color: Theme.borderGlass
                    clip: true

                    ColumnLayout {
                        id: cardInner
                        x: 28
                        y: 28
                        width: parent.width - 56
                        spacing: 0

                        // Mode toggle stays anchored smoothly while the entire form below/above morphs
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: headerMorph.implicitHeight

                            ColumnLayout {
                                id: headerMorph
                                anchors.left: parent.left
                                anchors.right: parent.right
                                y: view.formOffsetY
                                opacity: morphBody.opacity
                                spacing: 0

                                AppText {
                                    Layout.fillWidth: true
                                    text: view.signUp ? I18n.t("Створення акаунта", "Create an account")
                                                      : I18n.t("З поверненням", "Welcome back")
                                    font.pixelSize: Typography.xl
                                    font.weight: Typography.bold
                                }
                                AppText {
                                    Layout.topMargin: 6
                                    Layout.fillWidth: true
                                    text: view.signUp ? I18n.t("Ваші результати й історія зберігаються у хмарному акаунті.", "Your scores and history are kept with your account.")
                                                      : I18n.t("Увійдіть, щоб продовжити з місця зупинки.", "Continue where you left off.")
                                    color: Theme.zinc400
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }

                        SegmentedControl {
                            Layout.topMargin: 18
                            Layout.fillWidth: true
                            model: [
                                { value: "signin", label: I18n.t("Вхід", "Sign in") },
                                { value: "signup", label: I18n.t("Реєстрація", "Sign up") }
                            ]
                            currentValue: view.mode
                            onActivated: (value) => view.switchMode(value)
                        }

                        AlertBox {
                            visible: view.errorText !== ""
                            Layout.topMargin: 16
                            Layout.fillWidth: true
                            text: view.errorText
                        }
                        AlertBox {
                            visible: view.resolvedSuccessText !== ""
                            Layout.topMargin: 16
                            Layout.fillWidth: true
                            tone: "success"
                            text: view.resolvedSuccessText
                        }

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: morphBody.implicitHeight

                            ColumnLayout {
                                id: morphBody
                                anchors.left: parent.left
                                anchors.right: parent.right
                                y: view.formOffsetY
                                spacing: 0

                                component FieldLabel: AppText {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 14
                                    Layout.bottomMargin: 5
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                    font.weight: Typography.medium
                                }

                                FieldLabel { visible: view.signUp; text: I18n.t("Нікнейм (профіль і рейтинг)", "Nickname (profile & leaderboard)") }
                                DarkTextField {
                                    id: nicknameField
                                    visible: view.signUp
                                    Layout.fillWidth: true
                                    leadingIcon: "user"
                                    placeholderText: I18n.t("3–20 символів: латиниця, цифри, _ або - (без пробілів)", "3–20 chars: English letters, digits, _ or - (no spaces)")
                                    onAccepted: emailField.forceActiveFocus()
                                }

                                FieldLabel { text: I18n.t("Електронна пошта", "Email") }
                                DarkTextField {
                                    id: emailField
                                    Layout.fillWidth: true
                                    leadingIcon: "mail"
                                    placeholderText: "you@example.com"
                                    inputMethodHints: Qt.ImhEmailCharactersOnly
                                    onAccepted: passwordField.forceActiveFocus()
                                }

                                FieldLabel { text: I18n.t("Пароль", "Password") }
                                DarkTextField {
                                    id: passwordField
                                    Layout.fillWidth: true
                                    leadingIcon: "lock"
                                    password: true
                                    placeholderText: view.signUp ? I18n.t("8–72 символи, літери та цифри", "8–72 characters, letters and digits") : ""
                                    onAccepted: view.signUp ? confirmField.forceActiveFocus() : view.submit()
                                }

                                FieldLabel { visible: view.signUp; text: I18n.t("Підтвердження пароля", "Confirm password") }
                                DarkTextField {
                                    id: confirmField
                                    visible: view.signUp
                                    Layout.fillWidth: true
                                    leadingIcon: "lock"
                                    password: true
                                    onAccepted: view.submit()
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 14
                                    spacing: 10
                                    AppText {
                                        Layout.fillWidth: true
                                        text: I18n.t("Запам'ятати мене на цьому пристрої", "Remember me on this device")
                                        color: Theme.zinc300
                                        font.pixelSize: Typography.xs
                                    }
                                    ToggleSwitch {
                                        checked: authVM.rememberMe
                                        onToggled: authVM.rememberMe = !authVM.rememberMe
                                    }
                                }

                                TactileButton {
                                    Layout.topMargin: 18
                                    Layout.fillWidth: true
                                    text: view.signUp ? I18n.t("Зареєструватися", "Create account")
                                                      : I18n.t("Увійти", "Sign in")
                                    implicitHeight: 42
                                    busy: authVM.isBusy
                                    enabled: !authVM.isBusy
                                    onClicked: view.submit()
                                }
                            }
                        }
                    }
                }

                // ------------------------------------- Quick Access: Offline + Demo Admin / Candidate
                TactileButton {
                    id: offlineBtn
                    Layout.topMargin: 14
                    Layout.fillWidth: true
                    variant: "secondary"
                    iconLeft: "user"
                    iconSize: 14
                    text: I18n.t("Працювати офлайн", "Work offline")
                    fontSize: Typography.xs
                    implicitHeight: 38
                    onClicked: {
                        view.resetMessages()
                        authVM.enterOfflineMode()
                    }
                    AppToolTip {
                        visible: offlineBtn.hovered
                        delay: 250
                        width: 320
                        text: I18n.t(
                            "Локальний режим без акаунта та хмарної синхронізації. Усі співбесіди, історія й налаштування зберігаються лише на цьому комп'ютері. Підходить тим, хто хоче одразу потренуватися без реєстрації й інтернет-синхронізації.",
                            "Local mode without an account or cloud sync. All interviews, history, and settings stay only on this device. Best if you want to practice right away without signing up or syncing online."
                        )
                    }
                }

                RowLayout {
                    Layout.topMargin: 10
                    Layout.fillWidth: true
                    spacing: 10

                    TactileButton {
                        id: demoAdminBtn
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        variant: "secondary"
                        text: I18n.t("Демо-адмін", "Demo admin")
                        iconLeft: "shield-check"
                        fontSize: Typography.xs
                        implicitHeight: 38
                        onClicked: view.demoLogin("admin")
                        AppToolTip {
                            visible: demoAdminBtn.hovered
                            delay: 250
                            width: 300
                            text: I18n.t(
                                "Локальний тестовий профіль із роллю адміністратора (відкриває вкладку «Банк питань»). Підходить розробникам, тестувальникам або викладачам, які хочуть переглянути інструменти керування питаннями без хмарного адмін-акаунта.",
                                "Local test profile with Administrator role (unlocks the Question Bank tab). Best for developers, testers, or reviewers who want to explore question management locally without a cloud admin account."
                            )
                        }
                    }

                    TactileButton {
                        id: demoUserBtn
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        variant: "secondary"
                        text: I18n.t("Демо-кандидат", "Demo candidate")
                        iconLeft: "user-check"
                        fontSize: Typography.xs
                        implicitHeight: 38
                        onClicked: view.demoLogin("candidate")
                        AppToolTip {
                            visible: demoUserBtn.hovered
                            delay: 250
                            width: 300
                            text: I18n.t(
                                "Локальний тестовий профіль звичайного кандидата (без адмін-прав і без хмарної реєстрації). Підходить для швидкого знайомства з інтерфейсом, співбесідами, тренуваннями й прогресом.",
                                "Local test profile as a regular candidate (no admin rights or cloud registration). Best for quickly trying out the UI, interviews, practice drills, and progress tracking."
                            )
                        }
                    }
                }
            }
        }
    }
}
