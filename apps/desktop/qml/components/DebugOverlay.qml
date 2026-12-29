pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import DevDialogue.App

// Live developer debug inspector (F12 / Ctrl+D):
// Hosted in a dedicated frameless Tool Window owned by the main window so it renders above
// native WebView2 child HWNDs while dropping behind other apps when Dev Dialogue loses focus.
Window {
    id: root

    property bool open: false
    property bool dockRight: false
    property bool pinned: false
    property bool hasCustomPosition: false
    property bool hasCustomSize: false
    property int customWidth: 600
    property int customHeight: 740
    property int savedX: 0
    property int savedY: 0
    readonly property int minWinWidth: 440
    readonly property int minWinHeight: 380
    readonly property int dialogPadding: 18
    readonly property var ownerWin: transientParent
    readonly property int ownerW: ownerWin ? ownerWin.width : 1280
    readonly property int ownerH: ownerWin ? ownerWin.height : 820
    readonly property real maxBodyHeight: Math.max(120, height - headerBar.implicitHeight - dialogPadding * 2 - 20)

    Settings {
        category: "debugWindow"
        property alias savedWidth: root.customWidth
        property alias savedHeight: root.customHeight
        property alias savedX: root.savedX
        property alias savedY: root.savedY
        property alias hasCustomSize: root.hasCustomSize
        property alias hasCustomPosition: root.hasCustomPosition
    }

    signal closeRequested()
    signal aiSettingsChosen(string provider, bool bypassLocalModels)

    function togglePinned() {
        pinned = !pinned
        if (pinned) {
            hasCustomPosition = true
        } else {
            hasCustomPosition = false
            positionRelativeToOwner()
        }
    }

    function positionRelativeToOwner() {
        const ow = ownerWin ? ownerWin.width : 1280
        const oh = ownerWin ? ownerWin.height : 820
        const ox = ownerWin ? ownerWin.x : 0
        const oy = ownerWin ? ownerWin.y : 0
        if (dockRight) {
            x = Math.round(ox + Math.max(16, ow - width - 16))
            y = Math.round(oy + Math.max(16, (oh - height) / 2))
        } else {
            x = Math.round(ox + (ow - width) / 2)
            y = Math.round(oy + (oh - height) / 2)
        }
    }

    function ensureVisibleOnScreen() {
        const sx = screen ? screen.virtualX : 0
        const sy = screen ? screen.virtualY : 0
        const sw = screen ? screen.desktopAvailableWidth : 1920
        const sh = screen ? screen.desktopAvailableHeight : 1080
        const visW = Math.max(0, Math.min(x + width, sx + sw) - Math.max(x, sx))
        const visH = Math.max(0, Math.min(y + height, sy + sh) - Math.max(y, sy))
        const totalArea = Math.max(1, width * height)
        if (visW * visH < totalArea * 0.05) {
            const minVisibleW = Math.min(140, Math.round(width * 0.3))
            x = Math.max(sx - width + minVisibleW, Math.min(sx + sw - minVisibleW, x))
            y = Math.max(sy, Math.min(sy + sh - 60, y))
        }
    }

    Timer {
        id: screenClampTimer
        interval: 120
        onTriggered: root.ensureVisibleOnScreen()
    }

    onXChanged: {
        if (open) {
            savedX = x
            screenClampTimer.restart()
        }
    }
    onYChanged: {
        if (open) {
            savedY = y
            screenClampTimer.restart()
        }
    }
    onWidthChanged: {
        if (open && width >= minWinWidth) {
            customWidth = width
            hasCustomSize = true
        }
    }
    onHeightChanged: {
        if (open && height >= minWinHeight) {
            customHeight = height
            hasCustomSize = true
        }
    }

    visible: open
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    minimumWidth: minWinWidth
    minimumHeight: minWinHeight
    width: hasCustomSize ? Math.max(minWinWidth, Math.min(customWidth, ownerW + 200))
                         : Math.min(dockRight ? Math.min(580, Math.max(460, Math.round(ownerW * 0.44))) : 820, ownerW - 32)
    height: hasCustomSize ? Math.max(minWinHeight, Math.min(customHeight, ownerH + 200))
                          : Math.min(720, ownerH - 32)

    onOpenChanged: {
        if (open) {
            backendVM.refreshDebugInfo()
            if (hasCustomPosition) {
                x = savedX
                y = savedY
                ensureVisibleOnScreen()
            } else {
                positionRelativeToOwner()
            }
            raise()
            requestActivate()
        }
    }

    onActiveChanged: {
        if (!active && open && !pinned)
            closeRequested()
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.open && !root.pinned
        onActivated: root.closeRequested()
    }

    readonly property var db: backendVM.debugDatabase || ({})
    readonly property var ai: backendVM.debugAi || ({})
    readonly property color blobColor: Theme.alpha(Theme.zinc800, 0.78)
    readonly property color blobBorderColor: Theme.borderStrong
    property bool traceExpanded: false

    Rectangle {
        id: card
        anchors.fill: parent
        radius: Theme.radiusLg
        color: Theme.zinc900
        border.width: 1
        border.color: root.pinned ? Theme.alpha(Theme.blue500, 0.55) : Theme.borderStrong

        // Top drag handle bar shown when pinned so the user can drag the window by its top border.
        Rectangle {
            id: dragHandleLine
            visible: root.pinned
            anchors.top: parent.top
            anchors.topMargin: 7
            anchors.horizontalCenter: parent.horizontalCenter
            width: 54
            height: 4
            radius: 2
            z: 2
            color: topDragArea.containsMouse || topDragArea.pressed ? Theme.blue400 : Theme.zinc600
        }

        MouseArea {
            id: topDragArea
            visible: root.pinned
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 18
            z: 2
            hoverEnabled: true
            cursorShape: Qt.SizeAllCursor
            onPressed: {
                root.hasCustomPosition = true
                root.startSystemMove()
            }
        }

        ColumnLayout {
            id: mainCol
            anchors.fill: parent
            anchors.margins: root.dialogPadding
            spacing: 12

        // ------------------------------------------------------------- Fixed Header
        RowLayout {
            id: headerBar
            Layout.fillWidth: true
            spacing: 8

            Icon { name: "code-xml"; size: 17; color: Theme.blue400 }

            AppText {
                Layout.fillWidth: true
                Layout.minimumWidth: 80
                text: root.dockRight ? qsTr("Debug Inspector") : qsTr("Debug Inspector — DB & Avatar Studio")
                font.pixelSize: Typography.base
                font.weight: Typography.bold
                elide: Text.ElideRight
            }

            Badge {
                tone: root.db.encrypted ? "emerald" : "amber"
                mono: true
                text: root.db.encrypted ? "SQLCipher AES-256" : (root.db.mode || "Offline")
                fontSize: Typography.micro
            }

            TactileButton {
                variant: "secondary"
                text: backendVM.isDebugLoading ? qsTr("...") : qsTr("Refresh")
                iconLeft: "refresh-cw"
                iconSize: 12
                fontSize: Typography.xs
                leftPadding: 10
                rightPadding: 10
                implicitHeight: 30
                enabled: !backendVM.isDebugLoading
                onClicked: backendVM.refreshDebugInfo()
            }

            TactileButton {
                id: pinBtn
                variant: root.pinned ? "primary" : "ghost"
                iconLeft: "pin"
                iconSize: 14
                leftPadding: 8
                rightPadding: 8
                implicitWidth: 32
                implicitHeight: 30
                onClicked: root.togglePinned()
                AppToolTip {
                    visible: pinBtn.hovered
                    text: root.pinned
                        ? qsTr("Відкріпити вікно (повернути модальний режим)")
                        : qsTr("Закріпити поверх інтерфейсу (не закривається при кліку)")
                }
            }

            TactileButton {
                id: closeBtn
                variant: "ghost"
                iconLeft: "x"
                iconSize: 15
                leftPadding: 8
                rightPadding: 8
                implicitWidth: 32
                implicitHeight: 30
                onClicked: root.closeRequested()
                AppToolTip {
                    visible: closeBtn.hovered
                    text: qsTr("Закрити (F12)")
                }
            }
        }

        // ------------------------------------------------------------- Scrollable Body
        Flickable {
            id: debugScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: debugContentCol.implicitHeight + 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThemedScrollBar {}

            ColumnLayout {
                id: debugContentCol
                x: 10
                y: 4
                width: Math.max(200, debugScroll.width - 30)
                spacing: 16

                // ------------------------------------------- DB & AI Summary
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        implicitHeight: dbCol.implicitHeight + 20
                        radius: Theme.radiusMd
                        color: root.blobColor
                        border.width: 1
                        border.color: root.blobBorderColor

                        ColumnLayout {
                            id: dbCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 10
                            spacing: 4

                            MonoText { caps: true; text: "DATABASE"; color: Theme.textMuted; font.pixelSize: Typography.micro }
                            AppText {
                                Layout.fillWidth: true
                                text: backendVM.isOffline
                                    ? qsTr("Server offline (demo fallback)")
                                    : ("%1 · CanConnect: %2".arg(root.db.provider || "-").arg(root.db.canConnect ? "true" : "false"))
                                font.pixelSize: Typography.xs
                                font.weight: Typography.medium
                                elide: Text.ElideRight
                            }
                            MonoText {
                                Layout.fillWidth: true
                                text: "Pool: %1 | Interviews: %2 | Users: %3"
                                    .arg(root.db.questionsCount !== undefined ? root.db.questionsCount : 0)
                                    .arg(root.db.interviewsCount !== undefined ? root.db.interviewsCount : 0)
                                    .arg(root.db.usersCount !== undefined ? root.db.usersCount : 0)
                                color: Theme.emerald400
                                font.pixelSize: Typography.tiny
                                elide: Text.ElideRight
                            }
                            MonoText {
                                Layout.fillWidth: true
                                text: root.db.sqliteFile || ""
                                visible: text !== ""
                                color: Theme.zinc400
                                font.pixelSize: Typography.micro
                                elide: Text.ElideMiddle
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        implicitHeight: aiCol.implicitHeight + 20
                        radius: Theme.radiusMd
                        color: root.blobColor
                        border.width: 1
                        border.color: root.blobBorderColor

                        ColumnLayout {
                            id: aiCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 4

                            MonoText { caps: true; text: "AI & SESSION"; color: Theme.textMuted; font.pixelSize: Typography.micro }
                            AppText {
                                Layout.fillWidth: true
                                text: "%1 (%2)".arg(root.ai.provider || "Mock").arg(root.ai.model || "-")
                                font.pixelSize: Typography.xs
                                font.weight: Typography.medium
                                elide: Text.ElideRight
                            }
                            MonoText {
                                Layout.fillWidth: true
                                text: "%1/%2 (%3) | Awaiting: %4"
                                    .arg(chatVM.currentDirection || "-")
                                    .arg(chatVM.currentLevel || "-")
                                    .arg(chatVM.sessionLanguage || "-")
                                    .arg(chatVM.awaitingNextAction ? "true" : "false")
                                color: Theme.blue400
                                font.pixelSize: Typography.tiny
                                elide: Text.ElideRight
                            }
                            MonoText {
                                Layout.fillWidth: true
                                text: "Shortcut: Delete / F12 / Ctrl+D · F11 Fullscreen"
                                color: Theme.zinc400
                                font.pixelSize: Typography.micro
                                elide: Text.ElideRight
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                spacing: 6

                                TactileButton {
                                    variant: backendVM.aiProvider === "Cloud" ? "primary" : "secondary"
                                    text: qsTr("Cloud API")
                                    fontSize: Typography.micro
                                    leftPadding: 8
                                    rightPadding: 8
                                    implicitHeight: 26
                                    enabled: !backendVM.isOffline && !backendVM.isSwitchingAi
                                    onClicked: {
                                        backendVM.switchAiMode("Cloud", true)
                                        root.aiSettingsChosen("Cloud", true)
                                    }
                                }

                                TactileButton {
                                    variant: backendVM.aiProvider === "Ollama" ? "primary" : "secondary"
                                    text: qsTr("Ollama")
                                    fontSize: Typography.micro
                                    leftPadding: 8
                                    rightPadding: 8
                                    implicitHeight: 26
                                    enabled: !backendVM.isOffline && !backendVM.isSwitchingAi
                                    onClicked: {
                                        backendVM.switchAiMode("Ollama", backendVM.bypassLocalModels)
                                        root.aiSettingsChosen("Ollama", backendVM.bypassLocalModels)
                                    }
                                }

                                TactileButton {
                                    variant: backendVM.aiProvider === "Mock" ? "primary" : "secondary"
                                    text: qsTr("Mock")
                                    fontSize: Typography.micro
                                    leftPadding: 8
                                    rightPadding: 8
                                    implicitHeight: 26
                                    enabled: !backendVM.isOffline && !backendVM.isSwitchingAi
                                    onClicked: {
                                        backendVM.switchAiMode("Mock", true)
                                        root.aiSettingsChosen("Mock", true)
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                TactileButton {
                                    variant: backendVM.bypassLocalModels ? "primary" : "secondary"
                                    text: backendVM.bypassLocalModels
                                        ? qsTr("Без локальних моделей: УВІМК")
                                        : qsTr("Без локальних моделей: ВИМК")
                                    fontSize: Typography.micro
                                    leftPadding: 8
                                    rightPadding: 8
                                    implicitHeight: 26
                                    enabled: !backendVM.isOffline && !backendVM.isSwitchingAi
                                    onClicked: {
                                        const nextBypass = !backendVM.bypassLocalModels
                                        backendVM.toggleBypassLocalModels()
                                        root.aiSettingsChosen(backendVM.aiProvider, nextBypass)
                                    }
                                }

                                Badge {
                                    visible: backendVM.aiProvider === "Cloud"
                                    tone: backendVM.hasCloudApiKey ? "emerald" : "amber"
                                    mono: true
                                    text: backendVM.hasCloudApiKey ? "Key ✓" : "No Key"
                                    fontSize: Typography.micro
                                }
                            }
                        }
                    }
                }

                // ------------------------------------------- Error & Warning Console (before 3D Avatar Studio)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: consoleCol.implicitHeight + 20
                    radius: Theme.radiusMd
                    color: root.blobColor
                    border.width: 1
                    border.color: backendVM.consoleErrorCount > 0 ? Theme.alpha(Theme.red500, 0.45) : root.blobBorderColor

                    ColumnLayout {
                        id: consoleCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            MonoText {
                                Layout.fillWidth: true
                                caps: true
                                text: I18n.t("Консоль помилок і попереджень (%1)", "Errors & Warnings Console (%1)").arg(backendVM.consoleLogs.length)
                                color: Theme.zinc200
                                font.pixelSize: Typography.micro
                                font.weight: Typography.semibold
                                elide: Text.ElideRight
                            }
                            Badge {
                                visible: backendVM.consoleErrorCount > 0
                                tone: "red"
                                mono: true
                                text: backendVM.consoleErrorCount
                                fontSize: Typography.micro
                            }
                            TactileButton {
                                variant: "secondary"
                                text: I18n.t("Скопіювати", "Copy")
                                fontSize: Typography.micro
                                leftPadding: 8
                                rightPadding: 8
                                implicitHeight: 24
                                enabled: backendVM.consoleLogs.length > 0
                                onClicked: backendVM.copyConsoleLogs()
                            }
                            TactileButton {
                                variant: "secondary"
                                text: I18n.t("Очистити", "Clear")
                                fontSize: Typography.micro
                                leftPadding: 8
                                rightPadding: 8
                                implicitHeight: 24
                                enabled: backendVM.consoleLogs.length > 0
                                onClicked: backendVM.clearConsoleLogs()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 130
                            radius: Theme.radiusSm
                            color: Theme.alpha("#090b10", 0.9)
                            border.width: 1
                            border.color: Theme.borderFaint
                            clip: true

                            AppText {
                                anchors.centerIn: parent
                                visible: backendVM.consoleLogs.length === 0
                                text: I18n.t("Помилок і попереджень немає", "No errors or warnings")
                                color: Theme.zinc500
                                font.pixelSize: Typography.xs
                            }

                            ListView {
                                id: consoleList
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 4
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                model: backendVM.consoleLogs
                                ScrollBar.vertical: ScrollBar {
                                    policy: ScrollBar.AsNeeded
                                    implicitWidth: 10
                                    contentItem: Rectangle {
                                        radius: 4
                                        color: Theme.zinc600
                                    }
                                    background: Rectangle { color: Qt.rgba(1, 1, 1, 0.04); radius: 4 }
                                }

                                delegate: RowLayout {
                                    required property var modelData
                                    width: ListView.view.width - 10
                                    spacing: 6
                                    MonoText {
                                        text: modelData.time || ""
                                        color: Theme.zinc500
                                        font.pixelSize: Typography.micro
                                    }
                                    Badge {
                                        tone: modelData.level === "error" ? "red" : (modelData.level === "warn" || modelData.level === "warning" ? "amber" : "blue")
                                        mono: true
                                        text: (modelData.level || "info").toUpperCase()
                                        fontSize: Typography.micro
                                    }
                                    MonoText {
                                        text: "[" + (modelData.source || "App") + "]"
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.micro
                                    }
                                    MonoText {
                                        Layout.fillWidth: true
                                        text: modelData.message || ""
                                        color: modelData.level === "error" ? Theme.red200 : Theme.zinc200
                                        font.pixelSize: Typography.micro
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }

                            // Keep wheel scrolling confined to the console instead of scrolling debugScroll.
                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.NoButton
                                z: 2
                                onWheel: (wheel) => {
                                    const dy = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y
                                    const maxY = Math.max(0, consoleList.contentHeight - consoleList.height)
                                    if (maxY > 0) {
                                        consoleList.contentY = Math.max(0, Math.min(maxY, consoleList.contentY - dy * 0.45))
                                    }
                                    wheel.accepted = true
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: avatarStudioCol.implicitHeight + 22
                    radius: Theme.radiusMd
                    color: root.blobColor
                    border.width: 1
                    border.color: root.blobBorderColor

                    ColumnLayout {
                        id: avatarStudioCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            MonoText {
                                Layout.fillWidth: true
                                caps: true
                                text: qsTr("3D Avatar Studio — Voice, Beeps & Wardrobe")
                                color: Theme.textMuted
                                font.pixelSize: Typography.micro
                                elide: Text.ElideRight
                            }
                            Badge {
                                tone: avatarHost.ready ? "emerald" : "amber"
                                mono: true
                                text: avatarHost.ready ? "WebView2 Ready" : "Standby"
                                fontSize: Typography.micro
                            }
                        }

                        // Row 1: Output Mode (Voice vs Blip Sound Stub) + Sound Effect Selector
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.preferredWidth: 185
                                spacing: 4
                                MonoText { text: qsTr("Audio Mode"); color: Theme.zinc400; font.pixelSize: Typography.micro }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    TactileButton {
                                        variant: chatVM.avatarOutputMode === "voice" ? "primary" : "secondary"
                                        text: qsTr("Voice (TTS)")
                                        fontSize: Typography.xs
                                        leftPadding: 8
                                        rightPadding: 8
                                        implicitHeight: 36
                                        Layout.fillWidth: true
                                        onClicked: chatVM.setAvatarOutputMode("voice")
                                    }
                                    TactileButton {
                                        variant: chatVM.avatarOutputMode === "sound" ? "primary" : "secondary"
                                        text: qsTr("Beeps")
                                        fontSize: Typography.xs
                                        leftPadding: 8
                                        rightPadding: 8
                                        implicitHeight: 36
                                        Layout.fillWidth: true
                                        onClicked: chatVM.setAvatarOutputMode("sound")
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                MonoText { text: qsTr("Blip / Sound Effect"); color: Theme.zinc400; font.pixelSize: Typography.micro }
                                SelectBox {
                                    Layout.fillWidth: true
                                    textRole: "label"
                                    valueRole: "id"
                                    model: chatVM.availableSoundEffects
                                    currentIndex: {
                                        const list = chatVM.availableSoundEffects
                                        for (let i = 0; i < list.length; ++i) {
                                            if (list[i].id === chatVM.avatarSoundEffect) return i
                                        }
                                        return 0
                                    }
                                    onActivated: (idx) => {
                                        const list = chatVM.availableSoundEffects
                                        if (idx >= 0 && idx < list.length) {
                                            chatVM.setAvatarSoundEffect(list[idx].id)
                                            chatVM.setAvatarOutputMode("sound")
                                        }
                                    }
                                }
                            }
                        }

                        // Row 2: Neural Voice + Appearance + Model Gender
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                MonoText { text: qsTr("Neural Voice"); color: Theme.zinc400; font.pixelSize: Typography.micro }
                                SelectBox {
                                    Layout.fillWidth: true
                                    textRole: "label"
                                    valueRole: "id"
                                    model: chatVM.availableVoices
                                    currentIndex: {
                                        const list = chatVM.availableVoices
                                        for (let i = 0; i < list.length; ++i) {
                                            if (list[i].id === chatVM.avatarVoice) return i
                                        }
                                        return 0
                                    }
                                    onActivated: (idx) => {
                                        const list = chatVM.availableVoices
                                        if (idx >= 0 && idx < list.length) {
                                            chatVM.setAvatarVoice(list[idx].id)
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.preferredWidth: 136
                                spacing: 4
                                MonoText { text: qsTr("Appearance"); color: Theme.zinc400; font.pixelSize: Typography.micro }
                                SelectBox {
                                    Layout.fillWidth: true
                                    textRole: "label"
                                    valueRole: "id"
                                    model: chatVM.availablePresets
                                    currentIndex: {
                                        const list = chatVM.availablePresets
                                        for (let i = 0; i < list.length; ++i) {
                                            if (list[i].id === chatVM.avatarPreset) return i
                                        }
                                        return 0
                                    }
                                    onActivated: (idx) => {
                                        const list = chatVM.availablePresets
                                        if (idx >= 0 && idx < list.length) {
                                            chatVM.setAvatarPreset(list[idx].id)
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.preferredWidth: 128
                                spacing: 4
                                MonoText { text: qsTr("Model"); color: Theme.zinc400; font.pixelSize: Typography.micro }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    TactileButton {
                                        variant: chatVM.avatarGender === "Male" ? "primary" : "secondary"
                                        text: qsTr("Male")
                                        fontSize: Typography.xs
                                        leftPadding: 8
                                        rightPadding: 8
                                        implicitHeight: 36
                                        Layout.fillWidth: true
                                        onClicked: chatVM.setAvatarGender("Male")
                                    }
                                    TactileButton {
                                        variant: chatVM.avatarGender === "Female" ? "primary" : "secondary"
                                        text: qsTr("Female")
                                        fontSize: Typography.xs
                                        leftPadding: 8
                                        rightPadding: 8
                                        implicitHeight: 36
                                        Layout.fillWidth: true
                                        onClicked: chatVM.setAvatarGender("Female")
                                    }
                                }
                            }
                        }

                        // Clothing & Accessories
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            MonoText { text: qsTr("Clothing & Accessories"); color: Theme.zinc400; font.pixelSize: Typography.micro }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                TactileButton {
                                    variant: chatVM.glassesVisible ? "primary" : "secondary"
                                    text: qsTr("Glasses")
                                    fontSize: Typography.xs
                                    leftPadding: 12; rightPadding: 12
                                    implicitHeight: 30
                                    onClicked: chatVM.toggleAccessory("Glasses")
                                }
                                TactileButton {
                                    variant: chatVM.tieVisible ? "primary" : "secondary"
                                    text: qsTr("Tie")
                                    fontSize: Typography.xs
                                    leftPadding: 12; rightPadding: 12
                                    implicitHeight: 30
                                    onClicked: chatVM.toggleAccessory("Tie")
                                }
                                TactileButton {
                                    variant: chatVM.hatVisible ? "primary" : "secondary"
                                    text: qsTr("Hat")
                                    fontSize: Typography.xs
                                    leftPadding: 12; rightPadding: 12
                                    implicitHeight: 30
                                    onClicked: chatVM.toggleAccessory("Hat")
                                }
                                TactileButton {
                                    variant: chatVM.hornsVisible ? "primary" : "secondary"
                                    text: qsTr("Horns")
                                    fontSize: Typography.xs
                                    leftPadding: 12; rightPadding: 12
                                    implicitHeight: 30
                                    onClicked: chatVM.toggleAccessory("Horns")
                                }
                                TactileButton {
                                    variant: chatVM.haloVisible ? "primary" : "secondary"
                                    text: qsTr("Halo")
                                    fontSize: Typography.xs
                                    leftPadding: 12; rightPadding: 12
                                    implicitHeight: 30
                                    onClicked: chatVM.toggleAccessory("Halo")
                                }
                            }
                        }

                        // Test Expressions
                        ColumnLayout {
                            id: testExprCol
                            Layout.fillWidth: true
                            spacing: 6

                            readonly property var expressions: ["smile", "laugh", "thinking", "skeptical", "surprise", "anger", "wink", "speaking"]
                            readonly property int speakingDurationMs: 5000
                            readonly property int expressionDurationMs: 4200
                            readonly property int loopPauseMs: 500
                            property string loopMode: "single" // "off" | "single" | "all"
                            property string activeExpr: ""
                            property int cycleIndex: 0
                            property bool waitingPause: false

                            function triggerExpr(expr) {
                                activeExpr = expr
                                waitingPause = false
                                exprLoopTimer.stop()
                                speakingStopTimer.stop()
                                chatVM.triggerTestEmotion(expr)
                                if (expr === "speaking") {
                                    speakingStopTimer.restart()
                                }
                                if (loopMode !== "off") {
                                    exprLoopTimer.interval = (expr === "speaking") ? speakingDurationMs : expressionDurationMs
                                    exprLoopTimer.restart()
                                }
                            }

                            function stopLoop() {
                                exprLoopTimer.stop()
                                speakingStopTimer.stop()
                                waitingPause = false
                                activeExpr = ""
                                chatVM.stopAvatarSpeech()
                            }

                            Timer {
                                id: speakingStopTimer
                                interval: testExprCol.speakingDurationMs
                                repeat: false
                                onTriggered: chatVM.stopAvatarSpeech()
                            }

                            Timer {
                                id: exprLoopTimer
                                repeat: false
                                onTriggered: {
                                    if (!root.visible || testExprCol.loopMode === "off") {
                                        testExprCol.waitingPause = false
                                        return
                                    }
                                    if (!testExprCol.waitingPause) {
                                        // 500ms pause between loops so clips reset/transition cleanly.
                                        testExprCol.waitingPause = true
                                        interval = testExprCol.loopPauseMs
                                        restart()
                                        return
                                    }
                                    if (testExprCol.loopMode === "all") {
                                        testExprCol.cycleIndex = (testExprCol.cycleIndex + 1) % testExprCol.expressions.length
                                        testExprCol.triggerExpr(testExprCol.expressions[testExprCol.cycleIndex])
                                    } else if (testExprCol.activeExpr !== "") {
                                        testExprCol.triggerExpr(testExprCol.activeExpr)
                                    }
                                }
                            }

                            Connections {
                                target: root
                                function onVisibleChanged() {
                                    if (!root.visible)
                                        testExprCol.stopLoop()
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                MonoText {
                                    Layout.fillWidth: true
                                    text: qsTr("Test Expressions")
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.micro
                                }
                                TactileButton {
                                    variant: testExprCol.loopMode === "single" ? "primary" : "secondary"
                                    text: testExprCol.loopMode === "single" ? qsTr("Loop: On") : qsTr("Loop: Off")
                                    fontSize: Typography.micro
                                    leftPadding: 8; rightPadding: 8
                                    implicitHeight: 24
                                    onClicked: {
                                        if (testExprCol.loopMode === "single") {
                                            testExprCol.loopMode = "off"
                                            exprLoopTimer.stop()
                                            testExprCol.waitingPause = false
                                        } else {
                                            testExprCol.loopMode = "single"
                                            if (testExprCol.activeExpr !== "")
                                                testExprCol.triggerExpr(testExprCol.activeExpr)
                                        }
                                    }
                                }
                                TactileButton {
                                    variant: testExprCol.loopMode === "all" ? "primary" : "secondary"
                                    text: testExprCol.loopMode === "all" ? qsTr("Stop Cycle") : qsTr("Cycle All")
                                    fontSize: Typography.micro
                                    leftPadding: 8; rightPadding: 8
                                    implicitHeight: 24
                                    onClicked: {
                                        if (testExprCol.loopMode === "all") {
                                            testExprCol.loopMode = "off"
                                            testExprCol.stopLoop()
                                        } else {
                                            testExprCol.loopMode = "all"
                                            testExprCol.cycleIndex = 0
                                            testExprCol.triggerExpr(testExprCol.expressions[0])
                                        }
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: testExprCol.expressions
                                    TactileButton {
                                        required property string modelData
                                        variant: chatVM.avatarEmotion === modelData ? "primary" : "secondary"
                                        text: modelData === "speaking"
                                            ? qsTr("Speaking (5s)")
                                            : (modelData.charAt(0).toUpperCase() + modelData.slice(1))
                                        fontSize: Typography.micro
                                        leftPadding: 10; rightPadding: 10
                                        implicitHeight: 28
                                        onClicked: {
                                            const idx = testExprCol.expressions.indexOf(modelData)
                                            if (idx >= 0) testExprCol.cycleIndex = idx
                                            testExprCol.triggerExpr(modelData)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ------------------------------------------- Visual Camera Evaluation (hidden when webcamService is unavailable)
                Loader {
                    Layout.fillWidth: true
                    active: typeof webcamService !== "undefined" && webcamService !== null
                    visible: active
                    sourceComponent: Rectangle {
                        width: parent ? parent.width : 0
                        implicitHeight: visionCol.implicitHeight + 24
                        radius: Theme.radiusMd
                        color: root.blobColor
                        border.width: 1
                        border.color: webcamService.active && webcamService.hasFrame
                            ? Theme.alpha(Theme.emerald500, 0.45)
                            : root.blobBorderColor

                        ColumnLayout {
                            id: visionCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Icon { name: "video"; size: 15; color: Theme.blue400 }
                                AppText {
                                    Layout.fillWidth: true
                                    text: (!backendVM.bypassLocalModels && backendVM.aiProvider === "Ollama")
                                        ? qsTr("Оцінка візуалу (Камера · 30 FPS CV + %1)").arg(webcamService.visionModelName)
                                        : qsTr("Оцінка візуалу (Камера · 30 FPS CV)")
                                    font.pixelSize: Typography.xs
                                    font.weight: Typography.bold
                                    elide: Text.ElideRight
                                }
                                Badge {
                                    tone: webcamService.personPresent ? "blue" : "rose"
                                    mono: true
                                    text: webcamService.detectedEmotionLabel
                                    fontSize: Typography.micro
                                }
                                Badge {
                                    tone: webcamService.visualScore >= 75 ? "emerald" : (webcamService.visualScore >= 45 ? "amber" : "rose")
                                    mono: true
                                    text: webcamService.visualScore + "/100"
                                    fontSize: Typography.micro
                                }
                                MonoText {
                                    text: "%1 FPS · %2 VLM".arg(webcamService.visionFps).arg(webcamService.visionSamplesCount)
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.micro
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 3
                                columnSpacing: 10
                                rowSpacing: 6

                                Repeater {
                                    model: [
                                        { label: qsTr("Наявність"), score: webcamService.presenceScore },
                                        { label: qsTr("Руки"), score: webcamService.handsScore },
                                        { label: qsTr("Освітлення"), score: webcamService.lightingScore },
                                        { label: qsTr("Вигляд"), score: webcamService.appearanceScore },
                                        { label: qsTr("Постава"), score: webcamService.postureScore },
                                        { label: qsTr("Емоції"), score: webcamService.emotionScore }
                                    ]
                                    ColumnLayout {
                                        id: vCell
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            MonoText {
                                                Layout.fillWidth: true
                                                text: vCell.modelData.label
                                                color: Theme.zinc400
                                                font.pixelSize: Typography.micro
                                                elide: Text.ElideRight
                                            }
                                            MonoText {
                                                text: vCell.modelData.score
                                                color: Theme.scoreColor(vCell.modelData.score)
                                                font.pixelSize: Typography.micro
                                                font.weight: Typography.bold
                                            }
                                        }
                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 4
                                            radius: 2
                                            color: Theme.zinc800
                                            Rectangle {
                                                width: parent.width * Math.max(0, Math.min(100, vCell.modelData.score)) / 100
                                                height: parent.height
                                                radius: 2
                                                color: Theme.scoreColor(vCell.modelData.score)
                                            }
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                AppText {
                                    Layout.fillWidth: true
                                    text: qsTr("Враховувати камеру при оцінці відповіді агентом (15% ваги)")
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.micro
                                }
                                ToggleSwitch {
                                    checked: webcamService.includeInScore
                                    onToggled: webcamService.includeInScore = !webcamService.includeInScore
                                }
                            }

                            AppText {
                                visible: webcamService.visualSummary.length > 0
                                Layout.fillWidth: true
                                text: webcamService.visualSummary
                                color: Theme.zinc300
                                font.pixelSize: Typography.micro
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                // ------------------------------------------- Selection Trace Log
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    MonoText {
                        Layout.fillWidth: true
                        caps: true
                        text: I18n.t("Консоль дій агента (%1)", "Agent Activity Log (%1)").arg(backendVM.debugTrace.length)
                        color: Theme.textMuted
                        font.pixelSize: Typography.micro
                        elide: Text.ElideRight
                    }

                    TactileButton {
                        variant: "secondary"
                        text: root.traceExpanded ? qsTr("Згорнути") : qsTr("Розгорнути")
                        iconLeft: root.traceExpanded ? "minimize-2" : "maximize-2"
                        iconSize: 11
                        fontSize: Typography.micro
                        leftPadding: 8
                        rightPadding: 8
                        implicitHeight: 24
                        onClicked: root.traceExpanded = !root.traceExpanded
                    }
                }

                Rectangle {
                    id: traceBox
                    Layout.fillWidth: true
                    implicitHeight: root.traceExpanded ? 340 : 125
                    Behavior on implicitHeight {
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }
                    radius: Theme.radiusMd
                    color: root.blobColor
                    border.width: 1
                    border.color: root.blobBorderColor
                    clip: true

                    ListView {
                        id: traceList
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 6
                        boundsBehavior: Flickable.StopAtBounds
                        model: backendVM.debugTrace
                        ScrollBar.vertical: ThemedScrollBar {}

                        delegate: RowLayout {
                            id: traceRow
                            required property var modelData
                            width: ListView.view.width - 8
                            spacing: 8

                            Badge {
                                tone: traceRow.modelData.stage.indexOf("Error") >= 0 ? "red"
                                    : (traceRow.modelData.stage.indexOf("DB") >= 0 ? "emerald" : "blue")
                                mono: true
                                text: traceRow.modelData.stage || ""
                                fontSize: Typography.micro
                            }
                            MonoText {
                                Layout.fillWidth: true
                                text: traceRow.modelData.detail || ""
                                color: Theme.zinc300
                                font.pixelSize: Typography.tiny
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // Keep wheel scrolling confined to traceList instead of scrolling debugScroll.
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        z: 2
                        onWheel: (wheel) => {
                            const dy = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y
                            const maxY = Math.max(0, traceList.contentHeight - traceList.height)
                            if (maxY > 0) {
                                traceList.contentY = Math.max(0, Math.min(maxY, traceList.contentY - dy * 0.45))
                            }
                            wheel.accepted = true
                        }
                    }
                }

                // ------------------------------------------- Full Question Pool
                MonoText {
                    caps: true
                    text: qsTr("Questions Pool in Active DB (%1)").arg(backendVM.debugQuestionsPool.length)
                    color: Theme.textMuted
                    font.pixelSize: Typography.micro
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 190
                    radius: Theme.radiusMd
                    color: root.blobColor
                    border.width: 1
                    border.color: root.blobBorderColor
                    clip: true

                    ListView {
                        id: poolList
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 8
                        boundsBehavior: Flickable.StopAtBounds
                        model: backendVM.debugQuestionsPool
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AlwaysOn
                            implicitWidth: 11
                            padding: 1
                            contentItem: Rectangle {
                                radius: 5
                                color: parent.pressed || parent.hovered ? Theme.zinc400 : Theme.zinc600
                                Behavior on color { ColorAnimation { duration: 120 } }
                            }
                            background: Rectangle {
                                radius: 5
                                color: Qt.rgba(1, 1, 1, 0.06)
                            }
                        }

                        delegate: Rectangle {
                            id: qRow
                            required property var modelData
                            width: ListView.view.width - 8
                            implicitHeight: qCol.implicitHeight + 14
                            radius: Theme.radiusSm
                            color: Theme.alpha(Theme.zinc700, 0.55)
                            border.width: 1
                            border.color: Theme.borderGlass

                            ColumnLayout {
                                id: qCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 8
                                spacing: 4

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Badge { tone: "blue"; mono: true; caps: true; text: qRow.modelData.direction || ""; fontSize: Typography.micro }
                                    Badge { tone: "neutral"; mono: true; text: qRow.modelData.level || ""; fontSize: Typography.micro }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: qRow.modelData.topic || ""
                                        color: Theme.zinc300
                                        font.pixelSize: Typography.xs
                                        font.weight: Typography.medium
                                        elide: Text.ElideRight
                                    }
                                    Badge {
                                        tone: qRow.modelData.hasExpectedAnswer ? "emerald" : "amber"
                                        mono: true
                                        text: qRow.modelData.hasExpectedAnswer ? "Ref ✓" : "No Ref"
                                        fontSize: Typography.micro
                                    }
                                }

                                AppText {
                                    Layout.fillWidth: true
                                    text: qRow.modelData.questionText || ""
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.xs
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }

                    // Keep wheel scrolling confined to poolList instead of scrolling debugScroll.
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        z: 2
                        onWheel: (wheel) => {
                            const dy = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y
                            const maxY = Math.max(0, poolList.contentHeight - poolList.height)
                            if (maxY > 0) {
                                poolList.contentY = Math.max(0, Math.min(maxY, poolList.contentY - dy * 0.45))
                            }
                            wheel.accepted = true
                        }
                    }
                }
            }
        }
        }

        // Right-edge resize handle
        MouseArea {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            width: 6
            z: 5
            cursorShape: Qt.SizeHorCursor
            onPressed: root.startSystemResize(Qt.RightEdge)
        }

        // Bottom-edge resize handle
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 12
            height: 6
            z: 5
            cursorShape: Qt.SizeVerCursor
            onPressed: root.startSystemResize(Qt.BottomEdge)
        }

        // Bottom-right corner resize grip
        MouseArea {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 14
            height: 14
            z: 6
            cursorShape: Qt.SizeFDiagCursor
            onPressed: root.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
        }
    }
}
