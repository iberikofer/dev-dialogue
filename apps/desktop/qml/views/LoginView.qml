pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Sign-in screen shown while nobody is signed in: a compact sign-in
// window with the email form and the demo access.
Item {
    id: view

    // Messages that should outlive the screen (shown as a toast).
    signal notify(string message, string tone)

    property string mode: "signin"
    property string localError
    property string successMessage
    readonly property bool signUp: mode === "signup"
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
        mode = newMode
        resetMessages()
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
                localError = I18n.t("Нікнейм: 3–20 символів (латиниця, цифри, _ або -).", "Nickname must be 3–20 characters: English letters, digits, _ or -.")
                return
            }
            if (!validators.isValidPassword(password)) {
                localError = I18n.t("Пароль має містити 8–72 символи, літери та цифри.", "Password must be 8 to 72 characters and contain letters and digits.")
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
        if (role === "admin" && !authVM.isAdmin)
            view.notify(I18n.t("Ви увійшли в гостьовий режим кандидата.", "Signed in as a guest candidate."), "info")
    }

    onVisibleChanged: {
        if (visible) {
            resetMessages()
            passwordField.text = ""
            confirmField.text = ""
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

    // Input under the screen must not react while it is shown.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
    }

    // A sign-in window, not a landing page: the app mark, one form and the
    // demo access, centred in the window. Scrolls if the window is short.
    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, column.implicitHeight + 96)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThemedScrollBar {}

        ColumnLayout {
            id: column
            width: 400
            x: (scroller.width - width) / 2
            y: Math.max(48, (scroller.contentHeight - implicitHeight) / 2)
            spacing: 0

            // -------------------------------------------------- App mark
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 12
                Image {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    source: Qt.resolvedUrl("../../resources/app/app-icon.svg")
                    sourceSize.width: 80
                    sourceSize.height: 80
                    smooth: true
                }
                AppText {
                    text: "Dev Dialogue"
                    font.pixelSize: Typography.xl
                    font.weight: Typography.semibold
                }
            }
            AppText {
                Layout.topMargin: 8
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: I18n.t("Симулятор технічної співбесіди з ШІ-інтерв'юером", "Technical interview practice with an AI interviewer")
                color: Theme.zinc400
                wrapMode: Text.WordWrap
            }

            // ------------------------------------------------------ Form
            Rectangle {
                Layout.topMargin: 28
                Layout.fillWidth: true
                implicitHeight: form.implicitHeight + 64
                radius: Theme.radiusXl
                color: "#0e0e11"
                border.width: 1
                border.color: Theme.borderGlass

                ColumnLayout {
                    id: form
                    x: 32
                    y: 32
                    width: parent.width - 64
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

                    SegmentedControl {
                        Layout.topMargin: 20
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
                        Layout.topMargin: 20
                        Layout.fillWidth: true
                        text: view.errorText
                    }
                    AlertBox {
                        visible: view.resolvedSuccessText !== ""
                        Layout.topMargin: 20
                        Layout.fillWidth: true
                        tone: "success"
                        text: view.resolvedSuccessText
                    }

                    component FieldLabel: AppText {
                        Layout.fillWidth: true
                        Layout.topMargin: 18
                        Layout.bottomMargin: 6
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        font.weight: Typography.medium
                    }

                    FieldLabel { visible: view.signUp; text: I18n.t("Ім'я", "Display name") }
                    DarkTextField {
                        id: nicknameField
                        visible: view.signUp
                        Layout.fillWidth: true
                        leadingIcon: "user"
                        placeholderText: I18n.t("3–20 символів: латиниця, цифри, _ або -", "3–20 characters: English letters, digits, _ or -")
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
                        Layout.topMargin: 16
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
                        Layout.topMargin: 20
                        Layout.fillWidth: true
                        text: view.signUp ? I18n.t("Зареєструватися", "Create account")
                                          : I18n.t("Увійти", "Sign in")
                        implicitHeight: 44
                        busy: authVM.isBusy
                        enabled: !authVM.isBusy
                        onClicked: view.submit()
                    }
                }
            }

            // ----------------------------------------------- Offline mode
            TactileButton {
                Layout.topMargin: 16
                Layout.alignment: Qt.AlignHCenter
                variant: "ghost"
                iconLeft: "user"
                iconSize: 14
                text: I18n.t("Працювати офлайн (без хмарної синхронізації)", "Work offline (without cloud sync)")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: {
                    view.resetMessages()
                    authVM.enterOfflineMode()
                }
            }

            // ----------------------------------------------- Demo access (Debug only)
            AppText {
                visible: authVM.demoAccessEnabled
                Layout.topMargin: 14
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: I18n.t("Немає акаунту? Продовжити без реєстрації:", "No account? Continue without signing in:")
                color: Theme.textMuted
                font.pixelSize: Typography.xs
            }
            RowLayout {
                visible: authVM.demoAccessEnabled
                Layout.topMargin: 10
                Layout.fillWidth: true
                spacing: 10

                TactileButton {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    variant: "secondary"
                    text: I18n.t("Гостьовий режим", "Guest mode")
                    iconLeft: "user-check"
                    fontSize: Typography.xs
                    implicitHeight: 38
                    onClicked: view.demoLogin("candidate")
                }
                TactileButton {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    variant: "secondary"
                    text: I18n.t("Режим адміністратора", "Administrator")
                    iconLeft: "shield-check"
                    fontSize: Typography.xs
                    implicitHeight: 38
                    onClicked: view.demoLogin("admin")
                }
            }
        }
    }
}
