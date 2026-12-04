import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Full-window modal layer: dimmed backdrop, centred dialog card with the
// fade-in-up entrance, closes on Escape or a click outside the card.
// It can be declared anywhere; when opened it moves itself to the window's
// content item so it also covers the navbar.
Item {
    id: overlay

    default property alias content: cardBody.data
    property bool open: false
    property int dialogWidth: 512
    property int dialogPadding: 28
    property int dialogRadius: Theme.radiusLg
    property color dialogColor: Theme.zinc900
    property color dialogBorder: Theme.borderStrong
    property real backdropOpacity: 0.8
    property bool closeOnBackdrop: true
    property bool dockRight: false
    property int dockRightMargin: 16
    property bool pinned: false
    property real pinnedX: -1
    property real pinnedY: -1
    // Height available to the dialog body (the card is capped at 90% of the window).
    readonly property real maxBodyHeight: Math.max(120, height * 0.9 - dialogPadding * 2)
    signal closeRequested()

    function togglePinned() {
        if (!pinned) {
            pinnedX = card.x
            pinnedY = card.y
            pinned = true
        } else {
            pinned = false
        }
    }

    // Plain geometry instead of anchors: the dialog may be declared inside a
    // layout, where it stays hidden until it is moved to the window root.
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    z: 1000
    visible: open || (!pinned && backdrop.opacity > 0.01)
    enabled: open

    onOpenChanged: {
        if (open) {
            const host = overlay.ApplicationWindow.contentItem
                ? overlay.ApplicationWindow.contentItem : overlay.Window.contentItem
            if (host && overlay.parent !== host)
                overlay.parent = host
            if (!overlay.pinned)
                forceActiveFocus()
            cardEntrance.restart()
        }
    }

    Keys.onEscapePressed: {
        if (!overlay.pinned)
            closeRequested()
    }

    Rectangle {
        id: backdrop
        anchors.fill: parent
        visible: !overlay.pinned
        color: "#000000"
        opacity: (overlay.open && !overlay.pinned) ? overlay.backdropOpacity : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
    }

    // Swallows clicks, wheel and hover when unpinned; passes through when pinned.
    MouseArea {
        anchors.fill: parent
        visible: !overlay.pinned
        enabled: !overlay.pinned
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (wheel) => wheel.accepted = true
        onClicked: if (overlay.closeOnBackdrop) overlay.closeRequested()
    }

    Rectangle {
        id: card
        width: Math.min(overlay.dialogWidth, overlay.width - 32)
        height: Math.min(cardBody.implicitHeight + overlay.dialogPadding * 2, overlay.height - 32)
        x: overlay.pinned && overlay.pinnedX >= 0
            ? Math.max(8, Math.min(overlay.width - width - 8, overlay.pinnedX))
            : (overlay.dockRight
                ? Math.max(16, overlay.width - width - overlay.dockRightMargin)
                : (overlay.width - width) / 2)
        y: (overlay.pinned && overlay.pinnedY >= 0
            ? Math.max(8, Math.min(overlay.height - height - 8, overlay.pinnedY))
            : (overlay.height - height) / 2) + entranceOffset
        property real entranceOffset: 0
        radius: overlay.dialogRadius
        color: overlay.dialogColor
        border.width: 1
        border.color: overlay.pinned ? Theme.alpha(Theme.blue500, 0.55) : overlay.dialogBorder
        opacity: overlay.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        // Top drag handle bar shown when pinned so the user can drag the window by its top border.
        Rectangle {
            id: dragHandleLine
            visible: overlay.pinned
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
            visible: overlay.pinned
            enabled: overlay.pinned
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Math.max(18, overlay.dialogPadding)
            hoverEnabled: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            z: 2
            property real startMouseX: 0
            property real startMouseY: 0
            property real startCardX: 0
            property real startCardY: 0
            onPressed: (mouse) => {
                const pt = mapToItem(overlay, mouse.x, mouse.y)
                startMouseX = pt.x
                startMouseY = pt.y
                startCardX = card.x
                startCardY = card.y
            }
            onPositionChanged: (mouse) => {
                if (!pressed) return
                const pt = mapToItem(overlay, mouse.x, mouse.y)
                overlay.pinnedX = Math.max(8, Math.min(overlay.width - card.width - 8, startCardX + (pt.x - startMouseX)))
                overlay.pinnedY = Math.max(8, Math.min(overlay.height - card.height - 8, startCardY + (pt.y - startMouseY)))
            }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => wheel.accepted = true
        }

        ColumnLayout {
            id: cardBody
            x: overlay.dialogPadding
            y: overlay.dialogPadding
            width: parent.width - overlay.dialogPadding * 2
            spacing: 0
        }
    }

    NumberAnimation {
        id: cardEntrance
        target: card; property: "entranceOffset"; from: 8; to: 0
        duration: Theme.durationEnter; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeSpring
    }
}
