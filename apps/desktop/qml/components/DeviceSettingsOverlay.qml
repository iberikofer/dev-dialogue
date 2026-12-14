pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Google Meet / Microsoft Teams style permission & device picker modal:
// lets the user grant microphone permission, inspect Windows Privacy
// status, pick any detected microphone, and test audio live.
ModalOverlay {
    id: root

    property string pendingAction: ""
    property bool isUk: true

    signal approvedAction(string action)

    dialogWidth: 620
    dialogPadding: 22
    backdropOpacity: 0.78

    onOpenChanged: {
        if (open) {
            micService.refreshDevices()
        } else {
            pendingAction = ""
            micService.stopMicTest()
        }
    }

    onCloseRequested: {
        pendingAction = ""
        open = false
    }

    function permissionStatusLabel(granted, osAllowed) {
        if (!osAllowed) {
            return root.isUk ? "Заблоковано Windows" : qsTr("Blocked in Windows")
        }
        if (granted) {
            return root.isUk ? "Дозволено ✓" : qsTr("Allowed ✓")
        }
        return root.isUk ? "Потрібен дозвіл" : qsTr("Permission required")
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 14

        // ------------------------------------------------------------- Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                implicitWidth: 34
                implicitHeight: 34
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.blue500, 0.14)
                border.width: 1
                border.color: Theme.alpha(Theme.blue500, 0.35)

                Icon {
                    anchors.centerIn: parent
                    name: "shield-check"
                    size: 18
                    color: Theme.blue400
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                AppText {
                    text: root.isUk
                        ? "Мікрофон і дозволи"
                        : qsTr("Microphone & Permissions")
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                    color: Theme.textPrimary
                    elide: Text.ElideRight
                }
                AppText {
                    Layout.fillWidth: true
                    text: root.pendingAction === "mic"
                        ? (root.isUk ? "Оберіть мікрофон та надайте доступ перед записом голосу" : qsTr("Grant access and select a microphone before recording"))
                        : (root.isUk ? "Оберіть мікрофон і перевірте, як вас чути" : qsTr("Choose a microphone and check how you sound"))
                    font.pixelSize: Typography.xs
                    color: Theme.textMuted
                    elide: Text.ElideRight
                }
            }

            TactileButton {
                variant: "secondary"
                iconLeft: "refresh-cw"
                iconSize: 13
                text: root.isUk ? "Оновити" : qsTr("Refresh")
                fontSize: Typography.xs
                implicitHeight: 32
                leftPadding: 10
                rightPadding: 10
                onClicked: micService.refreshDevices()
            }

            TactileButton {
                variant: "ghost"
                iconLeft: "x"
                iconSize: 15
                implicitWidth: 32
                implicitHeight: 32
                leftPadding: 0
                rightPadding: 0
                onClicked: root.closeRequested()
            }
        }

        // --------------------------------------------- OS Privacy Block Alert
        Rectangle {
            visible: !micService.osPermissionAllowed
            Layout.fillWidth: true
            implicitHeight: osAlertRow.implicitHeight + 20
            radius: Theme.radiusMd
            color: Theme.alpha(Theme.rose500, 0.12)
            border.width: 1
            border.color: Theme.alpha(Theme.rose500, 0.4)

            RowLayout {
                id: osAlertRow
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10

                Icon {
                    name: "triangle-alert"
                    size: 16
                    color: Theme.rose400
                }

                AppText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: Typography.xs
                    color: Theme.zinc200
                    text: root.isUk
                        ? "Доступ до мікрофона вимкнено в налаштуваннях конфіденційності Windows. Відкрийте параметри Windows і дозвольте доступ для класичних програм."
                        : qsTr("Microphone access is disabled in Windows Privacy Settings. Enable desktop app access to continue.")
                }

                TactileButton {
                    variant: "danger"
                    iconLeft: "external-link"
                    iconSize: 13
                    text: root.isUk ? "Параметри Windows" : qsTr("Windows Privacy")
                    fontSize: Typography.micro
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: micService.openPrivacySettings()
                }
            }
        }

        // ----------------------------------------------------- Microphone Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: micCol.implicitHeight + 24
            radius: Theme.radiusLg
            color: "#111622"
            border.width: 1
            border.color: root.pendingAction === "mic"
                ? Theme.alpha(Theme.blue500, 0.55)
                : Theme.borderGlass

            ColumnLayout {
                id: micCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Icon {
                        name: "mic"
                        size: 15
                        color: Theme.blue400
                    }

                    AppText {
                        text: root.isUk ? "Мікрофон (Parakeet STT)" : qsTr("Microphone (Parakeet STT)")
                        font.pixelSize: Typography.sm
                        font.weight: Typography.semibold
                        color: Theme.textPrimary
                    }

                    Badge {
                        tone: !micService.osPermissionAllowed ? "rose" : (micService.permissionGranted ? "emerald" : "amber")
                        text: root.permissionStatusLabel(micService.permissionGranted, micService.osPermissionAllowed)
                        fontSize: Typography.micro
                    }

                    Item { Layout.fillWidth: true }

                    TactileButton {
                        variant: micService.permissionGranted ? "secondary" : "primary"
                        text: micService.permissionGranted
                            ? (root.isUk ? "Заборонити" : qsTr("Revoke"))
                            : (root.isUk ? "Дозволити доступ" : qsTr("Allow Mic"))
                        fontSize: Typography.micro
                        implicitHeight: 28
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: {
                            if (micService.permissionGranted) {
                                micService.setPermissionGranted(false)
                            } else {
                                micService.grantPermission()
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    SelectBox {
                        id: micSelect
                        Layout.fillWidth: true
                        enabled: micService.availableMicrophones.length > 0
                        model: micService.availableMicrophones.length > 0
                            ? micService.availableMicrophones
                            : [{ value: -1, label: root.isUk ? "Мікрофони не знайдено" : qsTr("No microphones detected") }]
                        currentIndex: micService.availableMicrophones.length > 0
                            ? Math.max(0, Math.min(micService.selectedMicrophoneIndex, micService.availableMicrophones.length - 1))
                            : 0
                        onActivated: (idx) => {
                            if (micService.availableMicrophones.length > 0) {
                                micService.selectMicrophone(idx)
                            }
                        }
                    }

                    TactileButton {
                        variant: micService.testingMic ? "danger" : "soft"
                        enabled: micService.availableMicrophones.length > 0 && micService.osPermissionAllowed && !micService.recording
                        iconLeft: micService.testingMic ? "mic-off" : "mic"
                        iconSize: 14
                        text: micService.testingMic
                            ? (root.isUk ? "Стоп тест" : qsTr("Stop Test"))
                            : (root.isUk ? "Перевірити" : qsTr("Test Mic"))
                        fontSize: Typography.xs
                        implicitHeight: 36
                        leftPadding: 12
                        rightPadding: 12
                        onClicked: {
                            if (!micService.permissionGranted) {
                                micService.grantPermission()
                            }
                            micService.toggleMicTest()
                        }
                    }
                }

                // Live Meet-style audio level bar
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    MonoText {
                        text: root.isUk ? "РІВЕНЬ" : "LEVEL"
                        font.pixelSize: Typography.micro
                        color: Theme.textMuted
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 8
                        radius: 4
                        color: Theme.zinc800
                        border.width: 1
                        border.color: Theme.zinc700

                        Rectangle {
                            width: parent.width * Math.min(1.0, Math.max(0.0, micService.inputLevel))
                            height: parent.height
                            radius: 4
                            color: micService.inputLevel > 0.72
                                ? Theme.amber400
                                : (micService.testingMic || micService.recording ? Theme.emerald500 : Theme.blue500)
                            Behavior on width { NumberAnimation { duration: 70 } }
                        }
                    }

                    MonoText {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(micService.inputLevel * 100) + "%"
                        font.pixelSize: Typography.micro
                        color: Theme.zinc300
                    }
                }
            }
        }

        // -------------------------------------------------------------- Footer
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            MonoText {
                Layout.fillWidth: true
                font.pixelSize: Typography.micro
                color: Theme.textMuted
                text: root.isUk
                    ? "Знайдено мікрофонів: %1".arg(micService.availableMicrophones.length)
                    : qsTr("Detected: %1 mic(s)").arg(micService.availableMicrophones.length)
            }

            TactileButton {
                variant: "secondary"
                text: root.isUk ? "Закрити" : qsTr("Cancel")
                fontSize: Typography.xs
                implicitHeight: 36
                leftPadding: 14
                rightPadding: 14
                onClicked: root.closeRequested()
            }

            TactileButton {
                variant: "primary"
                glow: true
                iconLeft: "circle-check-big"
                iconSize: 15
                text: !micService.permissionGranted
                    ? (root.isUk ? "Дозволити та продовжити" : qsTr("Allow & Continue"))
                    : (root.isUk ? "Готово" : qsTr("Done"))
                fontSize: Typography.xs
                implicitHeight: 36
                leftPadding: 16
                rightPadding: 16
                onClicked: {
                    if (!micService.permissionGranted) {
                        micService.grantPermission()
                    }
                    const nextAction = root.pendingAction
                    root.pendingAction = ""
                    root.open = false
                    if (nextAction.length > 0) {
                        root.approvedAction(nextAction)
                    }
                }
            }
        }
    }
}
