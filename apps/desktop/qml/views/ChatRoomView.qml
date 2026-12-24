pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import DevDialogue.App

// Zoom-style Interview Room:
// - When Chat is closed: Sidebar visible on left; 50/50 Zoom tiles (Vladyslav + You).
// - When Chat is opened: Sidebar hides (Main.qml), Chat Drawer opens on the LEFT
//   for maximum space, and BOTH Tiles (Vladyslav + your icon) stay visible.
AppPage {
    id: page

    property bool active_: StackLayout.isCurrentItem
    property bool avatarAllowed: true
    property bool sidebarExpanded: true
    property bool chatOpen: true
    property int chatDrawerWidth: 390
    property int reviewQuestionIndex: -1   // -1 = live current question, >= 0 = read-only review
    property bool aiTurnActive: false
    property bool devicePromptShownThisRun: false

    function syncTurnHighlight() {
        const wantAi = chatVM.isBusy || (chatVM.messagesModel.count > 0 && !chatVM.subtitleFromCandidate && !chatVM.awaitingNextAction)
        if (wantAi !== page.aiTurnActive) {
            turnHighlightTimer.restart()
        }
    }

    Timer {
        id: turnHighlightTimer
        interval: 500
        onTriggered: {
            page.aiTurnActive = chatVM.isBusy || (chatVM.messagesModel.count > 0 && !chatVM.subtitleFromCandidate && !chatVM.awaitingNextAction)
        }
    }

    onActive_Changed: {
        if (active_) {
            chatOpen = true
            reviewQuestionIndex = -1
        }
    }

    // Escape switches from active Chat back to the Sidebar.
    Shortcut {
        sequence: "Escape"
        enabled: page.active_ && page.chatOpen && !deviceSettings.open
        onActivated: page.chatOpen = false
    }
    // Which mic started the recording: "input" (chat field) dictates into the answer box,
    // "send" (panel or shortcut with the chat closed) sends the answer at once.
    property string micTarget: "send"
    // Last voice result for the panel status: what was recognised, or what went wrong. Clears after a few seconds.
    property string voiceResult: ""
    property bool voiceResultIsProblem: false

    // The candidate's own line stays in the subtitles until the interviewer's reply is there,
    // and at least four seconds, so a quick reply does not wipe it before it can be read.
    property string heldAnswer: ""

    function updateHeldAnswer() {
        if (chatVM.subtitleFromCandidate && chatVM.subtitleText !== "") {
            if (heldAnswer !== chatVM.subtitleText) {
                heldAnswer = chatVM.subtitleText
                heldAnswerTimer.restart()
            }
            return
        }
        if (!heldAnswerTimer.running && chatVM.subtitleText !== "") {
            heldAnswer = ""
        }
    }

    Timer {
        id: heldAnswerTimer
        interval: 4000
        onTriggered: page.updateHeldAnswer()
    }

    Connections {
        target: chatVM
        function onMessagesChanged() {
            page.updateHeldAnswer()
            page.syncTurnHighlight()
        }
        function onBusyChanged() { page.syncTurnHighlight() }
        function onActionStateChanged() { page.syncTurnHighlight() }
    }

    function showVoiceResult(text, problem) {
        voiceResult = text
        voiceResultIsProblem = problem
        voiceResultTimer.restart()
    }

    Timer {
        id: voiceResultTimer
        interval: 6000
        onTriggered: page.voiceResult = ""
    }

    function syncAvatarViewport() {
        if (!avatarAllowed || !active_ || deviceSettings.open || menuCoversAvatar()
                || avatarSlot.width <= 10 || avatarSlot.height <= 10) {
            avatarHost.setViewport(0, 0, 0, 0, false)
            return
        }
        const pt = avatarSlot.mapToItem(null, 0, 0)
        avatarHost.setViewport(pt.x, pt.y, avatarSlot.width, avatarSlot.height, true)
    }

    // The avatar is a native window drawn above QML, so it would hide the «⋮» menu where they overlap.
    function menuCoversAvatar() {
        if (!moreMenu.visible) {
            return false
        }
        const m = moreBtn.mapToItem(null, moreMenu.x, moreMenu.y)
        const a = avatarSlot.mapToItem(null, 0, 0)
        return m.x < a.x + avatarSlot.width && m.x + moreMenu.width > a.x
            && m.y < a.y + avatarSlot.height && m.y + moreMenu.height > a.y
    }

    // The microphone service reports a status code; the text follows the interface language.
    function micStatus() {
        switch (micService.statusCode) {
        case "muted": return I18n.t("Мікрофон вимкнено", "Microphone muted")
        case "unavailable": return I18n.t("Мікрофон недоступний", "Microphone unavailable")
        case "blocked": return I18n.t("Мікрофон заблоковано в налаштуваннях конфіденційності Windows", "Microphone blocked in Windows Privacy Settings")
        case "permission": return I18n.t("Потрібен дозвіл на мікрофон", "Microphone permission required")
        case "listening": return I18n.t("Слухаю…", "Listening...")
        case "too_short": return I18n.t("Запис закороткий", "Recording too short")
        case "transcribing": return I18n.t("Розпізнаю мову…", "Transcribing…")
        case "stt_error": return I18n.t("Помилка розпізнавання мови", "Speech recognition error")
        case "no_speech": return I18n.t("Слів не чути", "No speech detected")
        default: return micService.statusText
        }
    }

    function handleMicPress(target) {
        if (micService.transcribing || chatVM.isBusy || chatVM.isCompleting) {
            return
        }
        if (!micService.permissionGranted || !micService.osPermissionAllowed) {
            deviceSettings.pendingAction = "mic"
            deviceSettings.open = true
            return
        }
        if (micService.muted) {
            return
        }
        if (settingsVM.micMode === "toggle") {
            if (micService.recording) {
                micService.stopAndTranscribe()
            } else {
                page.micTarget = target
                chatVM.stopAvatarSpeech()
                micService.startRecording()
            }
            return
        }
        if (!micService.recording) {
            page.micTarget = target
            chatVM.stopAvatarSpeech()
            micService.startRecording()
        }
    }

    function handleMicRelease() {
        if (settingsVM.micMode === "hold" && micService.recording) {
            micService.stopAndTranscribe()
        }
    }

    function activeSoundShortName() {
        const list = chatVM.availableSoundEffects
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === chatVM.avatarSoundEffect)
                return list[i].label
        }
        return "Sound"
    }

    onChatOpenChanged: {
        Qt.callLater(syncAvatarViewport)
        avatarSyncRetry.restart()
        if (chatOpen && !chatVM.awaitingNextAction) {
            Qt.callLater(() => {
                avatarHost.focusHostWindow()
                input.area.forceActiveFocus()
            })
        }
    }
    onAvatarAllowedChanged: {
        Qt.callLater(syncAvatarViewport)
        avatarSyncRetry.restart()
    }
    onSidebarExpandedChanged: {
        Qt.callLater(syncAvatarViewport)
        avatarSyncRetry.restart()
    }
    onWidthChanged: Qt.callLater(syncAvatarViewport)
    onHeightChanged: Qt.callLater(syncAvatarViewport)

    Timer {
        id: avatarSyncRetry
        interval: 220
        onTriggered: page.syncAvatarViewport()
    }

    Connections {
        target: avatarHost
        function onReadyChanged() {
            Qt.callLater(page.syncAvatarViewport)
            avatarSyncRetry.restart()
        }
        function onAvailableChanged() {
            Qt.callLater(page.syncAvatarViewport)
            avatarSyncRetry.restart()
        }
    }

    active: active_
    onActiveChanged: {
        if (!active) {
            micService.cancelRecording()
            micService.stopMicTest()
        }
        if (active && chatOpen && !chatVM.awaitingNextAction) {
            input.area.forceActiveFocus()
        }
        if (active && !page.devicePromptShownThisRun &&
                (!micService.permissionGranted || !micService.osPermissionAllowed)) {
            page.devicePromptShownThisRun = true
            Qt.callLater(() => {
                deviceSettings.pendingAction = ""
                deviceSettings.open = true
            })
        }
        if (active && !avatarHost.ready) {
            avatarHost.reload()
        }
        Qt.callLater(syncAvatarViewport)
        if (active) {
            avatarSyncRetry.restart()
        }
    }

    Connections {
        target: settingsVM
        function onMicTalkPressed() {
            if (page.active_ && !deviceSettings.open) {
                // The shortcut dictates into the field while the chat is open, and answers at once while it is closed.
                page.handleMicPress(page.chatOpen && input.enabled ? "input" : "send")
            }
        }
        function onMicTalkReleased() {
            if (settingsVM.micMode === "hold") {
                page.handleMicRelease()
            }
        }
        function onMicMuteTriggered() {
            if (page.active_) {
                micService.toggleMuted()
            }
        }
        function onAiMuteTriggered() {
            if (page.active_) {
                chatVM.toggleAvatarMute()
            }
        }
    }

    Connections {
        target: micService
        function onPermissionRequired() {
            deviceSettings.pendingAction = "mic"
            deviceSettings.open = true
        }
        function onTranscriptionReady(text) {
            chatVM.stopAvatarSpeech()
            if (chatVM.isFillerSpeech(text)) {
                page.showVoiceResult(chatVM.sessionLanguage === "uk" ? "Слів не чути" : "No words heard", true)
            } else {
                page.showVoiceResult((chatVM.sessionLanguage === "uk" ? "Розпізнано: " : "Heard: ") + text.trim(), false)
            }
            if (page.micTarget === "input" && input.enabled) {
                // Dictation: the text lands in the field and waits for the candidate to fix and send it.
                const dictated = chatVM.handleDictation(text)
                if (dictated.length > 0) {
                    const before = input.text.trim()
                    input.text = before.length > 0 ? before + " " + dictated : dictated
                    input.area.cursorPosition = input.text.length
                    input.area.forceActiveFocus()
                }
                return
            }
            // Fillers and noise are not sent; after a score only a command runs an action.
            // A sent answer shows in the subtitles, so the chat opens only for text left in the input or a notice.
            const forInput = chatVM.handleVoiceInput(text)
            if (forInput.length > 0) {
                page.chatOpen = true
                input.text = forInput
            } else if (chatVM.voiceNotice !== "") {
                page.chatOpen = true
            }
        }
        function onNoSpeechDetected() {
            page.showVoiceResult(chatVM.sessionLanguage === "uk" ? "Слів не чути" : "No words heard", true)
            // The panel status says it; the chat opens only when its field was the one dictating.
            if (page.micTarget === "input") {
                page.chatOpen = true
            }
            chatVM.showVoiceNotice("no_speech")
        }
        function onStatusChanged() {
            if (micService.statusCode === "too_short") {
                page.showVoiceResult(chatVM.sessionLanguage === "uk" ? "Запис закороткий: тримайте кнопку, поки говорите" : "Too short: hold the button while you speak", true)
            }
        }
        function onTranscriptionError(err) {
            console.warn("STT error:", err)
            page.showVoiceResult(chatVM.sessionLanguage === "uk" ? "Не вдалося розпізнати мову" : "Speech recognition failed", true)
            if (page.micTarget === "input") {
                page.chatOpen = true
            }
            chatVM.showVoiceNotice("error")
        }
    }

    title: I18n.t("Співбесіда", "Interview")
    subtitle: I18n.t("Відповідей: %1  ·  Час: %2", "Answers: %1  ·  Time: %2").arg(chatVM.candidateAnswersCount).arg(chatVM.elapsedText)
    badgeText: ""
    bodyPadding: 20
    bodySpacing: 12

    headerExtra: [
        Badge {
            tone: "blue"
            mono: true
            caps: true
            text: chatVM.currentDirection
            fontSize: Typography.tiny
            fontWeight: Typography.semibold
        },
        Badge {
            tone: "neutral"
            mono: true
            text: chatVM.currentLevel.charAt(0).toUpperCase() + chatVM.currentLevel.slice(1)
            fontSize: Typography.tiny
        },
        // Demo mode never runs silently: without a model the replies are templates, and the candidate should know.
        Badge {
            visible: backendVM.aiProvider === "Mock" || chatVM.isLocalSession
            tone: "amber"
            text: chatVM.sessionLanguage === "uk" ? "Демо-режим" : "Demo mode"
            fontSize: Typography.tiny
            fontWeight: Typography.semibold
            Accessible.name: chatVM.sessionLanguage === "uk"
                ? "Демо-режим: відповіді без моделі, за шаблонами"
                : "Demo mode: replies without a model, from templates"
        }
    ]

    actions: [
        Item {
            implicitWidth: finishButton.implicitWidth
            implicitHeight: finishButton.implicitHeight
            HoverHandler { id: finishHover }
            TactileButton {
                id: finishButton
                anchors.fill: parent
                variant: "success"
                text: chatVM.isCompleting ? I18n.t("Формуємо звіт...", "Generating...") : I18n.t("Завершити і звіт", "Finish & report")
                iconLeft: chatVM.isCompleting ? "" : "circle-check-big"
                busy: chatVM.isCompleting
                fontSize: Typography.xs
                leftPadding: 14
                rightPadding: 14
                implicitHeight: 38
                enabled: !chatVM.isCompleting && !chatVM.isBusy && chatVM.candidateAnswersCount > 0
                opacity: enabled || chatVM.isCompleting ? 1.0 : 0.4
                onClicked: chatVM.completeInterview()
            }
            AppToolTip {
                delay: 300
                visible: finishHover.hovered && chatVM.candidateAnswersCount === 0
                text: I18n.t("Спершу дайте відповідь хоча б на одне питання", "Answer at least one question first")
            }
        }
    ]

    function send() {
        const answer = input.text.trim()
        if (answer.length === 0 || chatVM.isBusy || chatVM.isCompleting)
            return
        chatVM.sendAnswer(answer)
        input.text = ""
    }

    Connections {
        target: chatVM
        function onRestoreDraftRequested(text) {
            if (input.text.trim().length === 0) {
                input.text = text
            }
        }
    }

    RowLayout {
        visible: chatVM.errorMessage !== ""
        Layout.fillWidth: true
        spacing: 10

        AlertBox {
            Layout.fillWidth: true
            text: chatVM.errorMessage
        }

        TactileButton {
            visible: chatVM.hasUnsyncedCompletion || chatVM.hasPendingRetryMessage
            variant: "primary"
            iconLeft: "refresh-cw"
            iconSize: 14
            implicitHeight: 36
            enabled: !chatVM.isBusy && !chatVM.isCompleting
            text: chatVM.hasUnsyncedCompletion
                ? I18n.t("Повторити завершення", "Retry completion")
                : I18n.t("Повторити", "Retry")
            onClicked: {
                if (chatVM.hasUnsyncedCompletion) {
                    chatVM.completeInterview()
                } else if (chatVM.hasPendingRetryMessage) {
                    chatVM.retryLastMessage()
                }
            }
        }
    }

    // --------------------------------------------------------- Main Split: Left Chat Drawer + Right Zoom Stage
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 14

        // LEFT (Replaces Sidebar when opened): Resizable Meeting Chat Drawer
        Rectangle {
            id: chatDrawer
            visible: page.chatOpen
            Layout.preferredWidth: Math.min(Math.max(300, page.chatDrawerWidth), Math.max(340, Math.round(page.width * 0.50)))
            Layout.minimumWidth: 300
            Layout.fillHeight: true
            radius: Theme.radiusLg
            color: "#0b0d12"
            border.width: page.aiTurnActive ? 1 : 1.5
            border.color: page.aiTurnActive ? Theme.borderGlass : Theme.alpha(Theme.emerald500, 0.55)
            Behavior on border.color { ColorAnimation { duration: 350; easing.type: Easing.InOutCubic } }
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                // Drawer Header with N/5 review arrows
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    PulseDot {
                        color: chatVM.isBusy ? Theme.blue400 : Theme.emerald500
                        pingColor: Theme.blue400
                        pinging: chatVM.isBusy
                    }

                    readonly property int liveNumber: chatVM.questionNumber >= 0
                        ? chatVM.questionNumber
                        : Math.min(chatVM.totalQuestions, chatVM.candidateAnswersCount + (chatVM.awaitingNextAction ? 0 : 1))

                    AbstractButton {
                        id: prevQBtn
                        implicitWidth: 24
                        implicitHeight: 24
                        hoverEnabled: true
                        enabled: (page.reviewQuestionIndex < 0 ? parent.liveNumber : page.reviewQuestionIndex) > 1
                        onClicked: {
                            const current = page.reviewQuestionIndex < 0 ? parent.liveNumber : page.reviewQuestionIndex
                            page.reviewQuestionIndex = Math.max(1, current - 1)
                        }
                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: prevQBtn.hovered && prevQBtn.enabled ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                        }
                        contentItem: Icon {
                            anchors.centerIn: parent
                            name: "chevron-left"
                            size: 14
                            color: prevQBtn.enabled ? Theme.zinc200 : Theme.zinc600
                        }
                        AppToolTip {
                            visible: prevQBtn.hovered && prevQBtn.enabled
                            text: I18n.t("Попереднє питання", "Previous question")
                        }
                    }

                    MonoText {
                        readonly property int shownNum: page.reviewQuestionIndex >= 0
                            ? page.reviewQuestionIndex
                            : parent.liveNumber
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        caps: true
                        text: shownNum === 0
                            ? (chatVM.sessionLanguage === "uk" ? "Знайомство" : "Intro")
                            : (page.reviewQuestionIndex >= 0
                                ? I18n.t("Огляд %1/%2", "Review %1/%2").arg(shownNum).arg(chatVM.totalQuestions)
                                : I18n.t("Питання %1/%2", "Question %1/%2").arg(shownNum).arg(chatVM.totalQuestions))
                        color: page.reviewQuestionIndex >= 0 ? Theme.amber300 : Theme.zinc200
                        font.pixelSize: Typography.xs
                        font.weight: Typography.semibold
                    }

                    AbstractButton {
                        id: nextQBtn
                        implicitWidth: 24
                        implicitHeight: 24
                        hoverEnabled: true
                        enabled: page.reviewQuestionIndex >= 0
                        onClicked: {
                            if (page.reviewQuestionIndex + 1 >= parent.liveNumber)
                                page.reviewQuestionIndex = -1
                            else
                                page.reviewQuestionIndex = page.reviewQuestionIndex + 1
                        }
                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: nextQBtn.hovered && nextQBtn.enabled ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                        }
                        contentItem: Icon {
                            anchors.centerIn: parent
                            name: "chevron-right"
                            size: 14
                            color: nextQBtn.enabled ? Theme.zinc200 : Theme.zinc600
                        }
                        AppToolTip {
                            visible: nextQBtn.hovered && nextQBtn.enabled
                            text: I18n.t("Наступне питання", "Next question")
                        }
                    }
                }

                // Read-only review banner when viewing an earlier question
                AlertBox {
                    visible: page.reviewQuestionIndex >= 0
                    Layout.fillWidth: true
                    tone: "info"
                    text: I18n.t(
                        "Режим перегляду питання %1. Натисніть «→», щоб повернутися до поточного.",
                        "Viewing question %1 (read-only). Click → to return to the current question."
                    ).arg(page.reviewQuestionIndex)
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderFaint
                }

                // Current Question / Answer / Evaluation Thread (resets automatically on Next Question)
                ListView {
                    id: transcript
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 12
                    boundsBehavior: Flickable.StopAtBounds
                    model: chatVM.messagesModel
                    ScrollBar.vertical: ThemedScrollBar {}

                    property int animatedRow: -1
                    function scrollToEnd() {
                        Qt.callLater(transcript.positionViewAtEnd)
                    }
                    onCountChanged: scrollToEnd()

                    Connections {
                        target: chatVM.messagesModel
                        function onModelReset() {
                            transcript.animatedRow = -1
                        }
                        function onRowsInserted(parent, first, last) {
                            transcript.animatedRow = last
                        }
                    }

                    header: Item { width: 1; height: 4 }

                    delegate: Item {
                        id: entry
                        required property int index
                        required property string role
                        required property string content
                        required property string timeText

                        width: transcript.width - 8
                        height: bubble.implicitHeight
                        onHeightChanged: {
                            if (entry.index === transcript.count - 1) {
                                transcript.scrollToEnd()
                            }
                        }

                        MessageBubble {
                            id: bubble
                            width: parent.width
                            senderRole: entry.role
                            content: entry.content
                            timestamp: entry.timeText
                            animateTyping: entry.role !== "user" && entry.index === transcript.animatedRow
                            onIsTypingChanged: {
                                if (!isTyping && transcript.animatedRow === entry.index) {
                                    transcript.animatedRow = -1
                                }
                            }
                        }
                    }

                    footer: Item {
                        width: transcript.width - 8
                        height: chatVM.isBusy ? thinking.implicitHeight + 12 : 4
                        onHeightChanged: transcript.scrollToEnd()

                        RowLayout {
                            id: thinking
                            visible: chatVM.isBusy
                            y: 8
                            spacing: 10

                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                implicitWidth: 28
                                implicitHeight: 28
                                radius: Theme.radiusMd
                                color: Theme.backgroundCard
                                border.width: 1
                                border.color: Theme.borderGlass
                                Icon { anchors.centerIn: parent; name: "bot"; size: 14; color: Theme.sky300 }
                            }
                            Rectangle {
                                implicitWidth: dots.implicitWidth + 28
                                implicitHeight: 34
                                radius: Theme.radiusLg
                                color: Theme.alpha(Theme.zinc800, 0.85)
                                border.width: 1
                                border.color: Theme.borderGlass

                                Row {
                                    id: dots
                                    anchors.centerIn: parent
                                    spacing: 5
                                    Repeater {
                                        model: 3
                                        Rectangle {
                                            id: dot
                                            required property int index
                                            width: 6
                                            height: 6
                                            radius: 3
                                            color: Theme.zinc400
                                            SequentialAnimation on opacity {
                                                running: chatVM.isBusy
                                                loops: Animation.Infinite
                                                PauseAnimation { duration: dot.index * 160 }
                                                NumberAnimation { from: 0.3; to: 1; duration: 320 }
                                                NumberAnimation { from: 1; to: 0.3; duration: 320 }
                                                PauseAnimation { duration: (2 - dot.index) * 160 }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // What happened to the last voice input (nothing heard, not a command, an error).
                RowLayout {
                    visible: chatVM.voiceNotice.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Icon { Layout.alignment: Qt.AlignTop; name: "mic"; size: 14; color: Theme.amber400 }
                    Text {
                        Layout.fillWidth: true
                        text: chatVM.voiceNotice
                        color: Theme.amber400
                        font.pixelSize: Typography.xs
                        wrapMode: Text.Wrap
                    }
                }

                // Answer Input Box (Type Answer -> Send -> AI Reaction + Face + Voice/Sounds)
                Item {
                    visible: !chatVM.awaitingNextAction
                    Layout.fillWidth: true
                    implicitHeight: 96
                    Layout.preferredHeight: 96

                    Connections {
                        target: input.area
                        function onActiveFocusChanged() {
                            if (input.area.activeFocus) {
                                avatarHost.focusHostWindow()
                            }
                        }
                    }

                    DarkTextArea {
                        id: input
                        anchors.fill: parent
                        trailingSpace: 92
                        enabled: page.reviewQuestionIndex < 0 && !chatVM.isCompleting && !chatVM.awaitingNextAction && !micService.transcribing
                        placeholderText: micService.muted
                            ? (chatVM.sessionLanguage === "uk"
                                ? "Мікрофон у муті (%1 — увімкнути)".arg(settingsVM.micMuteShortcut)
                                : qsTr("Microphone muted (%1 to unmute)").arg(settingsVM.micMuteShortcut))
                            : (micService.recording
                                ? (settingsVM.micMode === "toggle"
                                    ? (chatVM.sessionLanguage === "uk" ? "Говоріть… Натисніть ще раз (%1), щоб надіслати".arg(settingsVM.micTalkShortcut) : qsTr("Speaking… Click again (%1) to send").arg(settingsVM.micTalkShortcut))
                                    : (page.micTarget === "input"
                                        ? (chatVM.sessionLanguage === "uk" ? "Говоріть… Відпустіть — текст з'явиться тут" : qsTr("Speaking… Release to put the text here"))
                                        : (chatVM.sessionLanguage === "uk" ? "Говоріть у мікрофон… Відпустіть щоб надіслати" : qsTr("Speaking… Release to send"))))
                                : (micService.transcribing
                                    ? (chatVM.sessionLanguage === "uk" ? "Розпізнаю мову…" : qsTr("Transcribing…"))
                                    : (micService.statusText.length > 0
                                        ? page.micStatus()
                                        : (settingsVM.micMode === "toggle"
                                            ? (chatVM.sessionLanguage === "uk" ? "Впишіть відповідь або натисніть мікрофон (%1)…".arg(settingsVM.micTalkShortcut) : qsTr("Type answer or click mic (%1)…").arg(settingsVM.micTalkShortcut))
                                            : (chatVM.sessionLanguage === "uk" ? "Впишіть відповідь або затисніть мікрофон (%1)…".arg(settingsVM.micTalkShortcut) : qsTr("Type answer or hold mic (%1)…").arg(settingsVM.micTalkShortcut))))))
                        onSubmitted: page.send()
                    }

                    MouseArea {
                        anchors.fill: parent
                        anchors.rightMargin: 96
                        acceptedButtons: Qt.LeftButton
                        onPressed: (mouse) => {
                            avatarHost.focusHostWindow()
                            input.area.forceActiveFocus()
                            mouse.accepted = false
                        }
                    }

                    TactileButton {
                        id: inlineMicBtn
                        variant: micService.recording ? "danger" : (micService.transcribing ? "soft" : "secondary")
                        busy: micService.transcribing
                        iconLeft: (micService.muted || !micService.permissionGranted || !micService.osPermissionAllowed) ? "mic-off" : "mic"
                        iconSize: 16
                        implicitWidth: 38
                        implicitHeight: 38
                        leftPadding: 0
                        rightPadding: 0
                        down: inlineMicHold.pressed
                        opacity: micService.muted ? 0.55 : 1.0
                        anchors.right: sendButton.left
                        anchors.bottom: parent.bottom
                        anchors.rightMargin: 6
                        anchors.bottomMargin: 10
                        enabled: !chatVM.isBusy && !chatVM.isCompleting && !micService.transcribing

                        MouseArea {
                            id: inlineMicHold
                            anchors.fill: parent
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: parent.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onPressed: page.handleMicPress("input")
                            onReleased: page.handleMicRelease()
                            onCanceled: page.handleMicRelease()
                        }

                        AppToolTip {
                            visible: inlineMicHold.containsMouse
                            text: micService.muted
                                ? (chatVM.sessionLanguage === "uk" ? "Мікрофон у муті (%1)".arg(settingsVM.micMuteShortcut) : qsTr("Muted (%1)").arg(settingsVM.micMuteShortcut))
                                : (micService.recording
                                    ? (settingsVM.micMode === "toggle"
                                        ? (chatVM.sessionLanguage === "uk" ? "Натисніть, щоб зупинити: текст з'явиться в полі" : qsTr("Click to stop: the text goes into the field"))
                                        : (chatVM.sessionLanguage === "uk" ? "Відпустіть: текст з'явиться в полі" : qsTr("Release: the text goes into the field")))
                                    : (settingsVM.micMode === "toggle"
                                        ? (chatVM.sessionLanguage === "uk" ? "Диктувати в поле (%1). Надсилаєте ви самі".arg(settingsVM.micTalkShortcut) : qsTr("Dictate into the field (%1). You send it yourself").arg(settingsVM.micTalkShortcut))
                                        : (chatVM.sessionLanguage === "uk" ? "Тримайте (%1) і диктуйте в поле. Надсилаєте ви самі".arg(settingsVM.micTalkShortcut) : qsTr("Hold (%1) to dictate into the field. You send it yourself").arg(settingsVM.micTalkShortcut))))
                        }
                    }

                    TactileButton {
                        id: sendButton
                        variant: "primary"
                        iconLeft: "send"
                        implicitWidth: 38
                        implicitHeight: 38
                        leftPadding: 0
                        rightPadding: 0
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.rightMargin: 10
                        anchors.bottomMargin: 10
                        enabled: input.text.trim().length > 0 && !chatVM.isBusy && !chatVM.isCompleting && !chatVM.awaitingNextAction
                        opacity: enabled ? 1.0 : 0.35
                        onClicked: page.send()
                        Accessible.name: I18n.t("Надіслати відповідь", "Send answer")
                        AppToolTip {
                            visible: sendButton.hovered
                            text: I18n.t("Надіслати (Enter)", "Send (Enter)")
                        }
                    }
                }

                // Score of the last answer: numbers live here, not in the interviewer's words.
                Rectangle {
                    id: scoreCard
                    visible: chatVM.awaitingNextAction && chatVM.lastScore >= 0
                    Layout.fillWidth: true
                    implicitHeight: scoreCol.implicitHeight + 20
                    Layout.preferredHeight: scoreCol.implicitHeight + 20
                    radius: Theme.radiusMd
                    color: Theme.surfaceCard
                    border.width: 1
                    border.color: Theme.borderGlass

                    function toneColor(value) {
                        return value >= 75 ? Theme.emerald400 : (value >= 50 ? Theme.amber400 : Theme.rose400)
                    }

                    ColumnLayout {
                        id: scoreCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            MonoText {
                                Layout.fillWidth: true
                                caps: true
                                text: chatVM.sessionLanguage === "uk" ? "Оцінка відповіді" : qsTr("Answer score")
                                color: Theme.zinc400
                                font.pixelSize: Typography.tiny
                            }
                            MonoText {
                                text: chatVM.lastScore + "/100"
                                color: scoreCard.toneColor(chatVM.lastScore)
                                font.pixelSize: Typography.sm
                                font.weight: Typography.semibold
                            }
                        }

                        Repeater {
                            model: chatVM.lastCriteria
                            RowLayout {
                                id: criterionRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Text {
                                    Layout.preferredWidth: 96
                                    text: criterionRow.modelData.name
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.tiny
                                    elide: Text.ElideRight
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: 4
                                    radius: 2
                                    color: Theme.alpha(Theme.zinc700, 0.6)
                                    Rectangle {
                                        width: parent.width * Math.max(0, Math.min(100, criterionRow.modelData.score)) / 100
                                        height: parent.height
                                        radius: 2
                                        color: scoreCard.toneColor(criterionRow.modelData.score)
                                    }
                                }
                                MonoText {
                                    Layout.preferredWidth: 26
                                    horizontalAlignment: Text.AlignRight
                                    text: criterionRow.modelData.score
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.tiny
                                }
                            }
                        }
                    }
                }

                // Post-Answer AI Reactions & Next Question
                Rectangle {
                    id: actionCard
                    visible: chatVM.awaitingNextAction
                    Layout.fillWidth: true
                    implicitHeight: actionCol.implicitHeight + 16
                    Layout.preferredHeight: actionCol.implicitHeight + 16
                    radius: Theme.radiusMd
                    color: Theme.surfaceCard
                    border.width: 1
                    border.color: Theme.borderGlass

                    readonly property bool ukSession: chatVM.sessionLanguage === "uk"

                    Connections {
                        target: chatVM
                        function onActionStateChanged() {
                            if (!chatVM.awaitingNextAction && page.active && page.chatOpen) {
                                avatarHost.focusHostWindow()
                                input.area.forceActiveFocus()
                            }
                        }
                    }

                    ColumnLayout {
                        id: actionCol
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 8

                        TactileButton {
                            visible: chatVM.suggestedActions.indexOf("explain_reference") >= 0
                            Layout.fillWidth: true
                            variant: "secondary"
                            text: actionCard.ukSession
                                ? "Поясни еталонну відповідь"
                                : qsTr("Explain reference answer")
                            iconLeft: "book-open"
                            iconSize: 14
                            fontSize: Typography.xs
                            implicitHeight: 36
                            enabled: !chatVM.isBusy && !chatVM.isCompleting
                            onClicked: chatVM.triggerFollowUpAction("explain_reference")
                        }

                        TactileButton {
                            visible: chatVM.suggestedActions.indexOf("explain_answer") >= 0
                            Layout.fillWidth: true
                            variant: "secondary"
                            text: actionCard.ukSession
                                ? "Поясни мою відповідь і бал"
                                : qsTr("Explain my answer & score")
                            iconLeft: "info"
                            iconSize: 14
                            fontSize: Typography.xs
                            implicitHeight: 36
                            enabled: !chatVM.isBusy && !chatVM.isCompleting
                            onClicked: chatVM.triggerFollowUpAction("explain_answer")
                        }

                        TactileButton {
                            visible: chatVM.suggestedActions.indexOf("next_question") >= 0
                            Layout.fillWidth: true
                            variant: "primary"
                            text: actionCard.ukSession
                                ? qsTr("Наступне питання")
                                : qsTr("Next question")
                            iconRight: "arrow-right"
                            iconSize: 14
                            fontSize: Typography.xs
                            implicitHeight: 38
                            enabled: !chatVM.isBusy && !chatVM.isCompleting
                            onClicked: chatVM.triggerFollowUpAction("next_question")
                        }

                        // After the last answer: just finish, the interviewer does not say goodbye.
                        TactileButton {
                            visible: chatVM.suggestedActions.indexOf("finish") >= 0
                            Layout.fillWidth: true
                            variant: "success"
                            text: chatVM.isCompleting
                                ? (actionCard.ukSession ? "Формуємо звіт..." : qsTr("Generating..."))
                                : (actionCard.ukSession ? "Завершити" : qsTr("Finish"))
                            iconLeft: chatVM.isCompleting ? "" : "circle-check-big"
                            busy: chatVM.isCompleting
                            iconSize: 14
                            fontSize: Typography.xs
                            implicitHeight: 38
                            enabled: !chatVM.isBusy && !chatVM.isCompleting
                            onClicked: chatVM.triggerFollowUpAction("finish")
                        }
                    }
                }
            }
        }

        // Resizable vertical divider + centered Chat ↔ Sidebar toggle pill on right edge of chat
        Item {
            Layout.preferredWidth: 16
            Layout.fillHeight: true

            // Resize handle (active when chat is open)
            MouseArea {
                visible: page.chatOpen
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                property real startX: 0
                property int startWidth: 390
                onPressed: (mouse) => {
                    startX = mapToGlobal(mouse.x, 0).x
                    startWidth = page.chatDrawerWidth
                }
                onPositionChanged: (mouse) => {
                    if (pressed) {
                        const dx = mapToGlobal(mouse.x, 0).x - startX
                        page.chatDrawerWidth = Math.max(300, Math.min(580, Math.round(startWidth + dx)))
                        Qt.callLater(page.syncAvatarViewport)
                    }
                }
            }

            AbstractButton {
                id: edgeSwapBtn
                anchors.centerIn: parent
                width: hovered ? 22 : 14
                height: hovered ? 58 : 44
                Behavior on width { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                Behavior on height { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                hoverEnabled: true
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                onClicked: page.chatOpen = !page.chatOpen
                z: 5

                background: Rectangle {
                    radius: width / 2
                    color: edgeSwapBtn.hovered ? Theme.blue600 : Theme.alpha(Theme.zinc700, 0.75)
                    border.width: 1
                    border.color: edgeSwapBtn.hovered ? Theme.blue400 : Theme.borderStrong
                    Behavior on color { ColorAnimation { duration: 150 } }
                }
                contentItem: Icon {
                    anchors.centerIn: parent
                    name: "arrow-left-right"
                    size: 13
                    color: edgeSwapBtn.hovered ? Theme.textOnAccent : Theme.zinc200
                    rotation: page.chatOpen ? 0 : 180
                    Behavior on rotation { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                }
                AppToolTip {
                    side: "left"
                    delay: 180
                    visible: edgeSwapBtn.hovered
                    text: page.chatOpen
                        ? I18n.t("Сховати чат і показати меню (Esc)", "Hide chat and show sidebar (Esc)")
                        : I18n.t("Відкрити чат і сховати меню", "Open chat and hide sidebar")
                }
            }
        }

        // RIGHT: 3D Interviewer Tile
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 12

                // Tile 1: 3D AI Interviewer (Vladyslav)
                Rectangle {
                    id: interviewerTile
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    radius: Theme.radiusLg
                    color: "#0c111b"
                    border.width: page.aiTurnActive ? 2 : 1
                    border.color: page.aiTurnActive ? Theme.alpha(Theme.blue400, 0.85) : Theme.borderGlass
                    Behavior on border.color { ColorAnimation { duration: 350; easing.type: Easing.InOutCubic } }
                    clip: true

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        // Top Participant Label
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            PulseDot {
                                color: avatarHost.ready ? Theme.emerald500 : Theme.amber500
                                pingColor: avatarHost.ready ? Theme.emerald400 : Theme.amber400
                                pinging: !avatarHost.ready
                            }
                            AppText {
                                Layout.fillWidth: true
                                text: chatVM.avatarGender === "Female"
                                    ? I18n.t("AI-інтерв'ювер", "AI Interviewer")
                                    : I18n.t("Владислав · AI-інтерв'ювер", "Vladyslav · AI Interviewer")
                                font.pixelSize: Typography.xs
                                font.weight: Typography.semibold
                                color: Theme.zinc200
                                elide: Text.ElideRight
                            }
                        }

                        // Native WebView2 3D Face Slot
                        Rectangle {
                            id: avatarSlot
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Theme.radiusMd
                            color: "#0c111b"
                            border.width: 1
                            border.color: Theme.borderFaint
                            clip: true

                            onXChanged: Qt.callLater(page.syncAvatarViewport)
                            onYChanged: Qt.callLater(page.syncAvatarViewport)
                            onWidthChanged: Qt.callLater(page.syncAvatarViewport)
                            onHeightChanged: Qt.callLater(page.syncAvatarViewport)

                            Image {
                                anchors.fill: parent
                                visible: avatarHost.snapshotUrl !== ""
                                source: avatarHost.snapshotUrl
                                fillMode: Image.PreserveAspectCrop
                                smooth: true
                                cache: false
                            }

                            ColumnLayout {
                                anchors.centerIn: parent
                                visible: !avatarHost.ready && avatarHost.snapshotUrl === ""
                                spacing: 10

                                Spinner {
                                    Layout.alignment: Qt.AlignHCenter
                                    size: 26
                                }
                                AppText {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: backendVM.isOffline
                                        ? I18n.t("Підготовка інтерв'юера…", "Preparing interviewer…")
                                        : (avatarHost.available
                                            ? I18n.t("Завантаження інтерв'юера…", "Loading interviewer…")
                                            : I18n.t("Підключення…", "Connecting…"))
                                    color: Theme.textMuted
                                    font.pixelSize: Typography.xs
                                }
                            }
                        }

                        // Subtitles: the interviewer's current line, or what speech recognition heard from the candidate.
                        // The avatar is a native window over avatarSlot, so they sit right under it, never over the face.
                        // Hidden while the chat is open: the same text is there.
                        // Once an answer is scored, the chat's follow-up buttons show on the right too,
                        // so the interview goes on without opening the chat.
                        Rectangle {
                            id: subtitles
                            readonly property bool uk: chatVM.sessionLanguage === "uk"
                            Layout.fillWidth: true
                            readonly property bool candidate: page.heldAnswer !== ""
                            readonly property bool actions: chatVM.awaitingNextAction && chatVM.suggestedActions.length > 0
                            visible: !page.chatOpen && (chatVM.subtitleText !== "" || candidate || actions)
                            implicitHeight: Math.max(subtitleCol.implicitHeight, actions ? subtitleActions.implicitHeight : 0) + 16
                            radius: Theme.radiusMd
                            color: Theme.alpha("#000000", 0.6)
                            border.width: 1
                            border.color: Theme.borderFaint

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: subtitles.actions ? 8 : 14
                                anchors.topMargin: 8
                                anchors.bottomMargin: 8
                                spacing: 12

                                ColumnLayout {
                                    id: subtitleCol
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 2

                                    AppText {
                                        id: subtitleLine
                                        Layout.fillWidth: true
                                        text: subtitles.candidate
                                            ? (subtitles.uk ? "Ви: " : "You: ") + page.heldAnswer
                                            : chatVM.subtitleText
                                        color: subtitles.candidate ? Theme.blue200 : Theme.zinc100
                                        font.pixelSize: Typography.sm
                                        lineHeight: Typography.leadingRelaxed
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        maximumLineCount: 3
                                        elide: Text.ElideRight
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        visible: subtitleLine.truncated
                                        text: subtitles.uk ? "Повністю — у чаті" : "Full text in the chat"
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.tiny
                                        horizontalAlignment: Text.AlignHCenter
                                    }
                                }

                                // The same actions and the same availability as the chat's action card.
                                ColumnLayout {
                                    id: subtitleActions
                                    visible: subtitles.actions
                                    Layout.alignment: Qt.AlignVCenter
                                    // The buttons fill this column; without these the column would stretch over the text too.
                                    Layout.fillWidth: false
                                    Layout.preferredWidth: 196
                                    Layout.maximumWidth: 196
                                    spacing: 4

                                    TactileButton {
                                        visible: chatVM.suggestedActions.indexOf("explain_reference") >= 0
                                        Layout.fillWidth: true
                                        variant: "secondary"
                                        text: (subtitles.uk ? "Поясни еталонну відповідь" : "Explain reference answer")
                                        iconLeft: "book-open"
                                        iconSize: 12
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        enabled: !chatVM.isBusy && !chatVM.isCompleting
                                        onClicked: chatVM.triggerFollowUpAction("explain_reference")
                                    }
                                    TactileButton {
                                        visible: chatVM.suggestedActions.indexOf("explain_answer") >= 0
                                        Layout.fillWidth: true
                                        variant: "secondary"
                                        text: (subtitles.uk ? "Поясни мою відповідь і бал" : "Explain my answer & score")
                                        iconLeft: "info"
                                        iconSize: 12
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        enabled: !chatVM.isBusy && !chatVM.isCompleting
                                        onClicked: chatVM.triggerFollowUpAction("explain_answer")
                                    }
                                    TactileButton {
                                        visible: chatVM.suggestedActions.indexOf("next_question") >= 0
                                        Layout.fillWidth: true
                                        variant: "primary"
                                        text: (subtitles.uk ? "Наступне питання" : "Next question")
                                        iconRight: "arrow-right"
                                        iconSize: 12
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        enabled: !chatVM.isBusy && !chatVM.isCompleting
                                        onClicked: chatVM.triggerFollowUpAction("next_question")
                                    }
                                    TactileButton {
                                        visible: chatVM.suggestedActions.indexOf("finish") >= 0
                                        Layout.fillWidth: true
                                        variant: "success"
                                        text: chatVM.isCompleting
                                            ? (subtitles.uk ? "Формуємо звіт..." : "Generating...")
                                            : (subtitles.uk ? "Завершити" : "Finish")
                                        iconLeft: chatVM.isCompleting ? "" : "circle-check-big"
                                        busy: chatVM.isCompleting
                                        iconSize: 12
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        enabled: !chatVM.isBusy && !chatVM.isCompleting
                                        onClicked: chatVM.triggerFollowUpAction("finish")
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        visible: chatVM.voiceCommandWords !== ""
                                        text: (subtitles.uk ? "або скажіть: " : "or say: ") + chatVM.voiceCommandWords
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.tiny
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Zoom Bottom Toolbar (Mute / Stop / VOL / Sound Mode + Sound Cycler / voice status / Mic / Devices / ⋮ / Open Chat)
            Rectangle {
                id: toolbar
                Layout.fillWidth: true
                implicitHeight: 52
                Layout.preferredHeight: 52
                radius: Theme.radiusLg
                color: "#11151f"
                border.width: 1
                border.color: Theme.borderGlass

                // A narrow window (or the chat open) first moves the rare controls (volume, sounds,
                // the sound picker) into the «⋮» menu, then leaves Devices / Chat with only their icons,
                // so no button is cut off. rareWidth and labelsWidth are what those take when shown;
                // adding them back gives the full width, which tells when they fit again.
                property bool rareInMenu: false
                property bool compact: false
                readonly property real statusRoom: 140
                readonly property real rareWidth: volumeLabel.implicitWidth + volumeSlider.Layout.preferredWidth + 32
                    + beepToggleBtn.implicitWidth + 4 * toolbarRow.spacing
                    + (chatVM.avatarOutputMode === "sound" ? soundCycleBtn.implicitWidth + toolbarRow.spacing : 0)
                readonly property real labelsWidth: devicesLabel.advanceWidth + devicesBtn.spacing + 8
                function fit() {
                    const full = toolbarRow.implicitWidth + 24 + statusRoom
                        + (rareInMenu ? rareWidth : 0) + (compact ? labelsWidth : 0)
                    rareInMenu = full > width
                    compact = full - rareWidth > width
                }
                onWidthChanged: fit()
                onRareWidthChanged: fit()
                onLabelsWidthChanged: fit()

                TextMetrics {
                    id: devicesLabel
                    font.family: Theme.fontSans
                    font.pixelSize: Typography.xs
                    font.weight: Typography.semibold
                    text: chatVM.sessionLanguage === "uk" ? "Пристрої" : qsTr("Devices")
                }
                // The mic button keeps the width of its longest label, so the panel does not
                // jump (or push controls into «⋮») when the label changes while recording.
                TextMetrics {
                    id: micLabelIdle
                    font: devicesLabel.font
                    text: chatVM.sessionLanguage === "uk" ? "Утримуйте · Голос" : qsTr("Hold · Mic")
                }
                TextMetrics {
                    id: micLabelRecording
                    font: devicesLabel.font
                    text: settingsVM.micMode === "toggle"
                        ? (chatVM.sessionLanguage === "uk" ? "Стоп & Надіслати" : qsTr("Stop & Send"))
                        : (chatVM.sessionLanguage === "uk" ? "Говоріть… (відпустіть)" : qsTr("Speaking… (Release)"))
                }

                RowLayout {
                    id: toolbarRow
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8
                    onImplicitWidthChanged: toolbar.fit()

                    TactileButton {
                        variant: chatVM.avatarMuted ? "danger" : "secondary"
                        text: chatVM.avatarMuted ? I18n.t("Без звуку", "Muted") : I18n.t("Вимкнути звук", "Mute")
                        fontSize: Typography.xs
                        leftPadding: 10
                        rightPadding: 10
                        implicitHeight: 34
                        onClicked: chatVM.toggleAvatarMute()
                    }

                    TactileButton {
                        variant: "secondary"
                        text: I18n.t("Стоп", "Stop")
                        fontSize: Typography.xs
                        leftPadding: 10
                        rightPadding: 10
                        implicitHeight: 34
                        onClicked: chatVM.stopAvatarSpeech()
                    }

                    MonoText {
                        id: volumeLabel
                        visible: !toolbar.rareInMenu
                        text: I18n.t("ГУЧН.", "VOL")
                        color: Theme.textMuted
                        font.pixelSize: Typography.micro
                    }

                    Slider {
                        id: volumeSlider
                        visible: !toolbar.rareInMenu
                        Layout.preferredWidth: 96
                        Layout.maximumWidth: 140
                        from: 0.0
                        to: 1.0
                        stepSize: 0.05
                        value: chatVM.avatarVolume
                        opacity: chatVM.avatarMuted ? 0.45 : 1.0
                        onMoved: chatVM.setAvatarVolume(value)

                        background: Rectangle {
                            x: volumeSlider.leftPadding
                            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                            width: volumeSlider.availableWidth
                            height: 5
                            radius: 3
                            color: Theme.zinc800

                            Rectangle {
                                width: volumeSlider.visualPosition * parent.width
                                height: parent.height
                                radius: 3
                                color: chatVM.avatarMuted ? Theme.zinc500 : Theme.blue500
                            }
                        }

                        handle: Rectangle {
                            x: volumeSlider.leftPadding + volumeSlider.visualPosition * (volumeSlider.availableWidth - width)
                            y: volumeSlider.topPadding + volumeSlider.availableHeight / 2 - height / 2
                            width: 14
                            height: 14
                            radius: 7
                            color: volumeSlider.pressed ? Theme.blue400 : Theme.zinc100
                            border.width: 1
                            border.color: Theme.blue500
                        }
                    }

                    MonoText {
                        visible: !toolbar.rareInMenu
                        Layout.preferredWidth: 32
                        text: Math.round(chatVM.avatarVolume * 100) + "%"
                        color: Theme.zinc300
                        font.pixelSize: Typography.micro
                    }

                    TactileButton {
                        id: beepToggleBtn
                        visible: !toolbar.rareInMenu
                        variant: chatVM.avatarOutputMode === "sound" ? "primary" : "secondary"
                        text: chatVM.avatarOutputMode === "sound"
                            ? (chatVM.sessionLanguage === "uk" ? "Звук ✓" : qsTr("Sounds ✓"))
                            : (chatVM.sessionLanguage === "uk" ? "Звуки" : qsTr("Sounds"))
                        fontSize: Typography.xs
                        leftPadding: 10
                        rightPadding: 10
                        implicitHeight: 34
                        onClicked: chatVM.toggleAvatarOutputMode()
                        AppToolTip {
                            visible: beepToggleBtn.hovered
                            text: chatVM.sessionLanguage === "uk"
                                ? "Перемкнути: жива мова ↔ звуки-затички під губи"
                                : qsTr("Toggle Voice speech ↔ lip-synced sound effects")
                        }
                    }

                    TactileButton {
                        id: soundCycleBtn
                        visible: chatVM.avatarOutputMode === "sound" && !toolbar.rareInMenu
                        variant: "soft"
                        text: page.activeSoundShortName()
                        fontSize: Typography.micro
                        leftPadding: 10
                        rightPadding: 10
                        implicitHeight: 32
                        onClicked: chatVM.cycleAvatarSoundEffect()
                        AppToolTip {
                            visible: soundCycleBtn.hovered
                            text: I18n.t("Натисніть, щоб змінити звук", "Click to cycle sound effect")
                        }
                    }

                    // Voice status: listening with the input level, recognising, then the recognised text
                    // or the problem. Empty when nothing happens; it takes the free room, so the panel never jumps.
                    Item {
                        id: voiceStatus
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        implicitWidth: 0
                        clip: true
                        readonly property bool uk: chatVM.sessionLanguage === "uk"
                        readonly property string text: micService.recording
                            ? (uk ? "Слухаю…" : "Listening…")
                            : (micService.transcribing ? (uk ? "Розпізнаю…" : "Recognising…") : page.voiceResult)

                        RowLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 6
                            spacing: 8

                            PulseDot {
                                visible: micService.recording
                                color: Theme.red500
                                pingColor: Theme.red400
                            }
                            Spinner {
                                visible: micService.transcribing
                                size: 14
                            }
                            AppText {
                                Layout.fillWidth: !micService.recording
                                text: voiceStatus.text
                                color: !micService.recording && !micService.transcribing && page.voiceResultIsProblem
                                    ? Theme.amber400 : Theme.zinc300
                                font.pixelSize: Typography.xs
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                            // Input level while listening: shows the mic hears you.
                            Rectangle {
                                visible: micService.recording
                                Layout.preferredWidth: 56
                                Layout.preferredHeight: 6
                                radius: 3
                                color: Theme.zinc800
                                Rectangle {
                                    width: Math.max(4, Math.min(1, micService.inputLevel) * parent.width)
                                    height: parent.height
                                    radius: 3
                                    color: Theme.emerald500
                                    Behavior on width { NumberAnimation { duration: 80 } }
                                }
                            }
                            Item { visible: micService.recording; Layout.fillWidth: true }
                        }
                    }

                    TactileButton {
                        id: micToolbarBtn
                        variant: micService.recording ? "danger" : (micService.transcribing ? "soft" : "secondary")
                        busy: micService.transcribing
                        iconLeft: (micService.muted || !micService.permissionGranted || !micService.osPermissionAllowed) ? "mic-off" : "mic"
                        iconSize: 15
                        text: micService.muted
                            ? (chatVM.sessionLanguage === "uk" ? "Мікрофон (Mute)" : qsTr("Mic (Muted)"))
                            : (micService.recording
                                ? (settingsVM.micMode === "toggle"
                                    ? (chatVM.sessionLanguage === "uk" ? "Стоп & Надіслати" : qsTr("Stop & Send"))
                                    : (chatVM.sessionLanguage === "uk" ? "Говоріть… (відпустіть)" : qsTr("Speaking… (Release)")))
                                : (micService.transcribing
                                    ? (chatVM.sessionLanguage === "uk" ? "Розпізнаю…" : qsTr("Transcribing…"))
                                    : (settingsVM.micMode === "toggle"
                                        ? (chatVM.sessionLanguage === "uk" ? "Натисніть · Голос" : qsTr("Toggle · Mic"))
                                        : (chatVM.sessionLanguage === "uk" ? "Утримуйте · Голос" : qsTr("Hold · Mic")))))
                        fontSize: Typography.xs
                        leftPadding: 12
                        rightPadding: 12
                        implicitHeight: 34
                        Layout.preferredWidth: Math.ceil(Math.max(micLabelIdle.advanceWidth, micLabelRecording.advanceWidth))
                            + iconSize + spacing + leftPadding + rightPadding + 4
                        down: toolbarMicHold.pressed
                        enabled: !chatVM.isBusy && !chatVM.isCompleting && !micService.transcribing

                        MouseArea {
                            id: toolbarMicHold
                            anchors.fill: parent
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: parent.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onPressed: {
                                if (micService.muted) {
                                    micService.setMuted(false)
                                } else {
                                    page.handleMicPress("send")
                                }
                            }
                            onReleased: page.handleMicRelease()
                            onCanceled: page.handleMicRelease()
                        }

                        AppToolTip {
                            visible: toolbarMicHold.containsMouse
                            text: micService.muted
                                ? (chatVM.sessionLanguage === "uk" ? "Натисніть щоб зняти мут мікрофона (%1)".arg(settingsVM.micMuteShortcut) : qsTr("Click to unmute mic (%1)").arg(settingsVM.micMuteShortcut))
                                : (micService.recording
                                    ? (settingsVM.micMode === "toggle"
                                        ? (chatVM.sessionLanguage === "uk" ? "Натисніть щоб завершити запис і надіслати (%1)".arg(settingsVM.micTalkShortcut) : qsTr("Click to stop & send (%1)").arg(settingsVM.micTalkShortcut))
                                        : (chatVM.sessionLanguage === "uk" ? "Відпустіть щоб надіслати відповідь моделі" : qsTr("Release to send answer to AI model")))
                                    : (settingsVM.micMode === "toggle"
                                        ? (chatVM.sessionLanguage === "uk" ? "Режим Toggle: натисніть (%1) щоб почати говорити".arg(settingsVM.micTalkShortcut) : qsTr("Toggle mode: click (%1) to start speaking").arg(settingsVM.micTalkShortcut))
                                        : (chatVM.sessionLanguage === "uk" ? "Утримуйте кнопку чи %1 поки говорите".arg(settingsVM.micTalkShortcut) : qsTr("Hold button or %1 while speaking").arg(settingsVM.micTalkShortcut))))
                        }
                    }

                    TactileButton {
                        id: devicesBtn
                        variant: (!micService.permissionGranted || !micService.osPermissionAllowed)
                            ? "soft"
                            : "secondary"
                        iconLeft: "sliders-horizontal"
                        iconSize: 14
                        text: toolbar.compact ? "" : (chatVM.sessionLanguage === "uk" ? "Пристрої" : qsTr("Devices"))
                        Accessible.name: chatVM.sessionLanguage === "uk" ? "Пристрої" : qsTr("Devices")
                        fontSize: Typography.xs
                        leftPadding: 10
                        rightPadding: 10
                        implicitHeight: 34
                        onClicked: {
                            deviceSettings.pendingAction = ""
                            deviceSettings.open = true
                        }
                        AppToolTip {
                            visible: devicesBtn.hovered
                            text: chatVM.sessionLanguage === "uk"
                                ? "Вибір мікрофона та дозволи"
                                : qsTr("Select microphone and permissions")
                        }
                    }

                    // «⋮»: the mic mute, and the rare controls when the panel has no room for them.
                    TactileButton {
                        id: moreBtn
                        variant: moreMenu.visible ? "soft" : "secondary"
                        iconLeft: "ellipsis-vertical"
                        iconSize: 16
                        implicitWidth: 34
                        implicitHeight: 34
                        leftPadding: 0
                        rightPadding: 0
                        Accessible.name: chatVM.sessionLanguage === "uk" ? "Ще" : "More"
                        onClicked: moreMenu.visible ? moreMenu.close() : moreMenu.open()
                        AppToolTip {
                            visible: moreBtn.hovered && !moreMenu.visible
                            text: chatVM.sessionLanguage === "uk" ? "Мікрофон, гучність і звуки" : "Mic, volume and sounds"
                        }

                        Popup {
                            id: moreMenu
                            readonly property bool uk: chatVM.sessionLanguage === "uk"
                            width: 250
                            x: moreBtn.width - width
                            y: -height - 8
                            padding: 10
                            onVisibleChanged: Qt.callLater(page.syncAvatarViewport)
                            background: Rectangle {
                                radius: Theme.radiusMd
                                color: Theme.zinc900
                                border.width: 1
                                border.color: Theme.zinc700
                            }

                            contentItem: ColumnLayout {
                                spacing: 6

                                TactileButton {
                                    Layout.fillWidth: true
                                    variant: micService.muted ? "danger" : "ghost"
                                    iconLeft: micService.muted ? "mic-off" : "mic"
                                    iconSize: 15
                                    text: micService.muted
                                        ? (moreMenu.uk ? "Увімкнути мікрофон (%1)" : "Unmute mic (%1)").arg(settingsVM.micMuteShortcut)
                                        : (moreMenu.uk ? "Вимкнути мікрофон (%1)" : "Mute mic (%1)").arg(settingsVM.micMuteShortcut)
                                    fontSize: Typography.xs
                                    implicitHeight: 34
                                    onClicked: micService.toggleMuted()
                                }

                                RowLayout {
                                    visible: toolbar.rareInMenu
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 6
                                    Layout.rightMargin: 6
                                    spacing: 8
                                    MonoText {
                                        text: I18n.t("ГУЧН.", "VOL")
                                        color: Theme.textMuted
                                        font.pixelSize: Typography.micro
                                    }
                                    Slider {
                                        id: menuVolume
                                        Layout.fillWidth: true
                                        from: 0.0
                                        to: 1.0
                                        stepSize: 0.05
                                        value: chatVM.avatarVolume
                                        opacity: chatVM.avatarMuted ? 0.45 : 1.0
                                        onMoved: chatVM.setAvatarVolume(value)
                                        background: Rectangle {
                                            x: menuVolume.leftPadding
                                            y: menuVolume.topPadding + menuVolume.availableHeight / 2 - height / 2
                                            width: menuVolume.availableWidth
                                            height: 5
                                            radius: 3
                                            color: Theme.zinc800
                                            Rectangle {
                                                width: menuVolume.visualPosition * parent.width
                                                height: parent.height
                                                radius: 3
                                                color: chatVM.avatarMuted ? Theme.zinc500 : Theme.blue500
                                            }
                                        }
                                        handle: Rectangle {
                                            x: menuVolume.leftPadding + menuVolume.visualPosition * (menuVolume.availableWidth - width)
                                            y: menuVolume.topPadding + menuVolume.availableHeight / 2 - height / 2
                                            width: 14
                                            height: 14
                                            radius: 7
                                            color: menuVolume.pressed ? Theme.blue400 : Theme.zinc100
                                            border.width: 1
                                            border.color: Theme.blue500
                                        }
                                    }
                                    MonoText {
                                        Layout.preferredWidth: 32
                                        text: Math.round(chatVM.avatarVolume * 100) + "%"
                                        color: Theme.zinc300
                                        font.pixelSize: Typography.micro
                                    }
                                }

                                TactileButton {
                                    visible: toolbar.rareInMenu
                                    Layout.fillWidth: true
                                    variant: chatVM.avatarOutputMode === "sound" ? "primary" : "ghost"
                                    text: chatVM.avatarOutputMode === "sound"
                                        ? (moreMenu.uk ? "Звуки замість мови ✓" : "Sounds instead of speech ✓")
                                        : (moreMenu.uk ? "Звуки замість мови" : "Sounds instead of speech")
                                    fontSize: Typography.xs
                                    implicitHeight: 34
                                    onClicked: chatVM.toggleAvatarOutputMode()
                                }

                                TactileButton {
                                    visible: toolbar.rareInMenu && chatVM.avatarOutputMode === "sound"
                                    Layout.fillWidth: true
                                    variant: "soft"
                                    text: (moreMenu.uk ? "Звук: " : "Sound: ") + page.activeSoundShortName()
                                    fontSize: Typography.xs
                                    implicitHeight: 32
                                    onClicked: chatVM.cycleAvatarSoundEffect()
                                }
                            }
                        }
                    }

                }
            }
        }
    }

    DeviceSettingsOverlay {
        id: deviceSettings
        isUk: chatVM.sessionLanguage === "uk"
        // The press that opened this dialog is not lost: once the mic is allowed, toggle mode
        // starts recording, hold mode asks to hold the button again (it was released meanwhile).
        onApprovedAction: function(action) {
            if (action !== "mic" || !micService.permissionGranted || !micService.osPermissionAllowed)
                return
            if (settingsVM.micMode === "toggle") {
                page.handleMicPress(page.chatOpen && input.enabled ? "input" : "send")
            } else {
                page.chatOpen = true
                chatVM.showVoiceNotice("mic_ready")
            }
        }
        onOpenChanged: {
            Qt.callLater(page.syncAvatarViewport)
            if (!open) {
                pendingAction = ""
                micService.stopMicTest()
            }
        }
    }
}
