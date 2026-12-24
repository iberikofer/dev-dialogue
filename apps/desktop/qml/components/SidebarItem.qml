import QtQuick
import QtQuick.Controls.Basic
import DevDialogue.App

// One navigation entry of the sidebar.
// Icon stays pinned to the exact center of the 48px collapsed inner rail (x = 14 for 20px icon),
// so neither collapsing nor expanding causes any horizontal jitter.
AbstractButton {
    id: item

    property string iconName
    property bool active: false
    property bool expanded: true
    property int badgeCount: 0
    property bool live: false
    property string shortcutHint
    property real trailingReserve: 0
    property bool resizing: false

    implicitHeight: 44
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus

    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    AppToolTip {
        side: "right"
        delay: 300
        visible: item.hovered && !item.expanded
        text: item.shortcutHint !== "" ? item.text + "  ·  " + item.shortcutHint : item.text
    }

    background: Item {
        SoftGlow {
            anchors.fill: pill
            visible: item.active
            color: Theme.blue500
            radius: pill.radius
            blur: 12
            offsetY: 0
            strength: 0.24
        }

        Rectangle {
            id: pill
            anchors.fill: parent
            radius: height / 2
            color: item.active ? "transparent" : (item.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent")
            border.width: item.active || item.visualFocus ? 1 : 0
            border.color: item.visualFocus && !item.active ? Theme.focusRing : Theme.alpha(Theme.blue400, 0.45)
            gradient: item.active ? activeFill : null
            Behavior on color { ColorAnimation { duration: Theme.durationFast } }

            Gradient {
                id: activeFill
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Theme.alpha(Theme.blue600, 0.55) }
                GradientStop { position: 0.55; color: Theme.alpha(Theme.blue600, 0.18) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.03) }
            }
        }
    }

    contentItem: Item {
        clip: true

        // Centered when collapsed (at any icon-only width); left-pinned when expanded.
        Icon {
            id: glyph
            x: item.expanded ? 14 : Math.round((parent.width - width) / 2)
            Behavior on x { enabled: !item.resizing; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            anchors.verticalCenter: parent.verticalCenter
            name: item.iconName
            size: 20
            color: item.active ? Theme.textOnAccent : (item.hovered ? Theme.zinc200 : Theme.zinc400)
        }

        Rectangle {
            visible: item.live
            width: 8
            height: 8
            radius: 4
            color: Theme.emerald400
            border.width: 2
            border.color: Theme.zinc900
            x: glyph.x + glyph.width - 4
            y: glyph.y - 2
        }

        AppText {
            x: 46
            width: Math.max(0, parent.width - 46 - (badge.visible && item.expanded ? badge.width + 18 : (item.trailingReserve > 0 && item.expanded ? item.trailingReserve : 12)))
            anchors.verticalCenter: parent.verticalCenter
            text: item.text
            color: item.active ? Theme.textOnAccent : (item.hovered ? Theme.zinc100 : Theme.zinc300)
            font.weight: item.active ? Typography.semibold : Typography.medium
            elide: Text.ElideRight
            opacity: item.expanded ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: item.expanded ? 190 : 100; easing.type: Easing.OutCubic } }
        }

        Rectangle {
            id: badge
            visible: item.badgeCount > 0
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(22, badgeText.implicitWidth + 12)
            height: 20
            radius: 10
            color: "transparent"
            border.width: 1
            border.color: Theme.borderStrong
            opacity: item.expanded ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: item.expanded ? 170 : 90; easing.type: Easing.OutCubic } }

            MonoText {
                id: badgeText
                anchors.centerIn: parent
                text: item.badgeCount
                color: Theme.zinc300
                font.pixelSize: Typography.tiny
            }
        }
    }
}
