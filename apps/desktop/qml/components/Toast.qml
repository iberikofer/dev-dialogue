pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Top-right stacked notification center.
// Important notifications (persistent: true, or errors / updates / missing model)
// stay on screen until the user clicks the × button. Minor confirmations auto-dismiss.
Item {
    id: root

    property int nextId: 1
    ListModel { id: notificationsModel }

    // Callbacks stored by id because ListModel cannot safely keep JS closures in all Qt versions.
    property var primaryCallbacks: ({})
    property var secondaryCallbacks: ({})

    function show(message, messageTone, actionLabel, onAction, options) {
        const opts = options || ({})
        const tone = messageTone !== undefined ? messageTone : "info"
        const isPersistent = opts.persistent !== undefined
            ? opts.persistent
            : (tone === "error" || tone === "warning")
        const autoCloseMs = opts.duration !== undefined
            ? opts.duration
            : ((actionLabel && actionLabel !== "") ? 5500 : 4200)
        const id = nextId++
        const key = String(id)

        // Prevent exact duplicate persistent notifications from piling up.
        if (opts.dedupeKey && opts.dedupeKey !== "") {
            for (let i = 0; i < notificationsModel.count; ++i) {
                if (notificationsModel.get(i).dedupeKey === opts.dedupeKey) {
                    notificationsModel.remove(i)
                    break
                }
            }
        }

        if (onAction) {
            primaryCallbacks[key] = onAction
        }
        if (opts.onSecondaryAction) {
            secondaryCallbacks[key] = opts.onSecondaryAction
        }

        // Newest on top (index 0).
        notificationsModel.insert(0, {
            notifId: id,
            message: message,
            tone: tone,
            actionText: actionLabel || "",
            secondaryActionText: opts.secondaryActionLabel || "",
            persistent: isPersistent,
            autoCloseMs: autoCloseMs,
            dedupeKey: opts.dedupeKey || ""
        })

        // Keep stack manageable.
        while (notificationsModel.count > 8) {
            const oldest = notificationsModel.get(notificationsModel.count - 1)
            delete primaryCallbacks[String(oldest.notifId)]
            delete secondaryCallbacks[String(oldest.notifId)]
            notificationsModel.remove(notificationsModel.count - 1)
        }
    }

    function dismissById(id) {
        const key = String(id)
        delete primaryCallbacks[key]
        delete secondaryCallbacks[key]
        for (let i = 0; i < notificationsModel.count; ++i) {
            if (notificationsModel.get(i).notifId === id) {
                notificationsModel.remove(i)
                return
            }
        }
    }

    function dismissByKey(dedupeKey) {
        for (let i = notificationsModel.count - 1; i >= 0; --i) {
            if (notificationsModel.get(i).dedupeKey === dedupeKey) {
                const id = notificationsModel.get(i).notifId
                dismissById(id)
            }
        }
    }

    anchors.bottom: parent ? parent.bottom : undefined
    anchors.right: parent ? parent.right : undefined
    anchors.bottomMargin: 20
    anchors.rightMargin: 20
    width: Math.min(400, parent ? Math.max(280, parent.width - 40) : 380)
    height: notifList.contentHeight
    z: 999

    ListView {
        id: notifList
        anchors.fill: parent
        interactive: false
        spacing: 10
        verticalLayoutDirection: ListView.BottomToTop
        model: notificationsModel

        add: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 200; easing.type: Easing.OutCubic }
                NumberAnimation { property: "x"; from: 36; to: 0; duration: 220; easing.type: Easing.OutCubic }
            }
        }
        remove: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; to: 0; duration: 180; easing.type: Easing.InCubic }
                NumberAnimation { property: "x"; to: 36; duration: 180; easing.type: Easing.InCubic }
            }
        }
        displaced: Transition {
            NumberAnimation { properties: "y"; duration: 220; easing.type: Easing.OutCubic }
        }

        delegate: Rectangle {
            id: card
            required property int notifId
            required property string message
            required property string tone
            required property string actionText
            required property string secondaryActionText
            required property bool persistent
            required property int autoCloseMs

            readonly property color accent: tone === "success"
                ? Theme.emerald400
                : (tone === "error"
                    ? Theme.red400
                    : (tone === "warning" ? Theme.amber400 : Theme.blue400))

            width: notifList.width
            implicitHeight: cardCol.implicitHeight + 22
            radius: Theme.radiusMd
            color: Theme.alpha(Theme.zinc900, 0.75)
            border.width: 1
            border.color: Theme.alpha(card.accent, 0.48)

            Timer {
                id: autoTimer
                interval: Math.max(1500, card.autoCloseMs)
                running: !card.persistent
                onTriggered: root.dismissById(card.notifId)
            }

            ColumnLayout {
                id: cardCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Icon {
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: 2
                        name: card.tone === "success" ? "circle-check" : (card.tone === "error" || card.tone === "warning" ? "circle-alert" : "info")
                        size: 16
                        color: card.accent
                    }

                    AppText {
                        Layout.fillWidth: true
                        text: card.message
                        color: Theme.zinc100
                        font.pixelSize: Typography.xs
                        wrapMode: Text.WordWrap
                        lineHeight: 1.28
                    }

                    AbstractButton {
                        id: closeBtn
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: 22
                        implicitHeight: 22
                        hoverEnabled: true
                        Accessible.name: I18n.t("Закрити сповіщення", "Dismiss notification")
                        onClicked: root.dismissById(card.notifId)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: closeBtn.hovered ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                        }
                        contentItem: AppText {
                            text: "×"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: closeBtn.hovered ? Theme.zinc100 : Theme.zinc400
                            font.pixelSize: Typography.base
                            font.weight: Typography.medium
                        }
                    }
                }

                RowLayout {
                    visible: card.actionText !== "" || card.secondaryActionText !== ""
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    spacing: 8

                    AbstractButton {
                        id: primaryBtn
                        visible: card.actionText !== ""
                        implicitWidth: primaryLabel.implicitWidth + 18
                        implicitHeight: 26
                        hoverEnabled: true
                        onClicked: {
                            const key = String(card.notifId)
                            const fn = root.primaryCallbacks[key]
                            root.dismissById(card.notifId)
                            if (fn) fn()
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: primaryBtn.hovered ? Theme.alpha(card.accent, 0.28) : Theme.alpha(card.accent, 0.16)
                            border.width: 1
                            border.color: Theme.alpha(card.accent, 0.4)
                        }
                        contentItem: AppText {
                            id: primaryLabel
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            text: card.actionText
                            color: card.accent
                            font.pixelSize: Typography.micro
                            font.weight: Typography.semibold
                        }
                    }

                    AbstractButton {
                        id: secondaryBtn
                        visible: card.secondaryActionText !== ""
                        implicitWidth: secondaryLabel.implicitWidth + 16
                        implicitHeight: 26
                        hoverEnabled: true
                        onClicked: {
                            const key = String(card.notifId)
                            const fn = root.secondaryCallbacks[key]
                            root.dismissById(card.notifId)
                            if (fn) fn()
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: secondaryBtn.hovered ? Qt.rgba(1, 1, 1, 0.10) : "transparent"
                            border.width: 1
                            border.color: Theme.borderStrong
                        }
                        contentItem: AppText {
                            id: secondaryLabel
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            text: card.secondaryActionText
                            color: Theme.zinc300
                            font.pixelSize: Typography.micro
                        }
                    }
                }
            }
        }
    }
}
