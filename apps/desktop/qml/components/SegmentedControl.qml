pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Tab switcher used for Sign In / Sign Up, the settings tabs and the track
// tabs of the landing preview: dark tray, active segment filled blue.
//
// model: [{ value: "signin", label: qsTr("Sign In"), icon: "user" }, ...]
Rectangle {
    id: control

    property var model: []
    property string currentValue
    // Compact trays hug their content; regular ones stretch segments evenly.
    property bool compact: false
    // Glass blue style matching active SidebarItem pill (gradient + hairline border + subtle glow).
    property bool glassActive: false
    // When true, hovering an inactive segment keeps it completely borderless & transparent (text highlight only).
    property bool quietInactiveHover: false
    signal activated(string value)

    implicitWidth: row.implicitWidth + padding * 2
    implicitHeight: row.implicitHeight + padding * 2
    readonly property int padding: compact ? 3 : 4

    radius: glassActive ? height / 2 : (compact ? Theme.radiusSm : Theme.radiusMd)
    color: Theme.surfaceControl
    border.width: 1
    border.color: Theme.borderGlass

    // Track hover anywhere on the tray (e.g. sidebar language slider) so the opposite
    // inactive label smoothly brightens to crisp white as soon as you point at the slider.
    HoverHandler {
        id: trayHover
        blocking: false
        cursorShape: Qt.PointingHandCursor
    }
    MouseArea {
        id: trayMouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.PointingHandCursor
    }

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: control.padding
        spacing: control.compact ? 4 : 2

        Repeater {
            model: control.model

            Rectangle {
                id: segment
                required property var modelData
                readonly property bool active: modelData.value === control.currentValue

                Layout.fillWidth: !control.compact
                Layout.fillHeight: true
                Layout.preferredWidth: control.compact ? implicitWidth : 100
                implicitWidth: label.implicitWidth + (control.compact ? 24 : 16)
                implicitHeight: control.compact ? 24 : 32
                radius: control.glassActive ? height / 2 : (control.compact ? Theme.radiusXs : Theme.radiusSm)
                color: (active && !control.glassActive)
                    ? Theme.primary
                    : (!active && hover.hovered && !control.quietInactiveHover ? Qt.rgba(1, 1, 1, 0.09) : "transparent")
                gradient: (active && control.glassActive) ? glassFill : null
                border.width: (active && control.glassActive) ? 1 : (!active && hover.hovered && control.glassActive && !control.quietInactiveHover ? 1 : 0)
                border.color: active ? Theme.alpha(Theme.blue400, 0.45) : Theme.alpha(Theme.zinc400, 0.22)
                scale: tap.pressed ? 0.97 : 1.0
                activeFocusOnTab: true

                Gradient {
                    id: glassFill
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.alpha(Theme.blue600, 0.55) }
                    GradientStop { position: 0.55; color: Theme.alpha(Theme.blue600, 0.20) }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.04) }
                }

                SoftGlow {
                    anchors.fill: parent
                    visible: segment.active && control.glassActive
                    color: Theme.blue500
                    radius: segment.radius
                    blur: 10
                    offsetY: 0
                    strength: 0.25
                }

                Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                Behavior on scale {
                    NumberAnimation { duration: Theme.durationFast; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeSpring }
                }

                Keys.onReturnPressed: control.activated(modelData.value)
                Keys.onSpacePressed: control.activated(modelData.value)

                RowLayout {
                    id: label
                    anchors.centerIn: parent
                    spacing: 8

                    Icon {
                        visible: segment.modelData.icon !== undefined && segment.modelData.icon !== ""
                        name: segment.modelData.icon !== undefined ? segment.modelData.icon : ""
                        size: 14
                        color: labelText.color
                    }
                    AppText {
                        id: labelText
                        text: segment.modelData.label
                        font.pixelSize: Typography.xs
                        font.weight: control.compact ? Typography.medium : Typography.semibold
                        color: segment.active
                            ? Theme.textOnAccent
                            : ((hover.hovered || (control.glassActive && (trayHover.hovered || trayMouse.containsMouse))) ? Theme.textOnAccent : Theme.zinc400)
                        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -2
                    radius: parent.radius + 2
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.focusRing
                    visible: segment.activeFocus
                }

                HoverHandler { id: hover; blocking: false; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    id: tap
                    onTapped: control.activated(segment.modelData.value)
                }
            }
        }
    }
}
