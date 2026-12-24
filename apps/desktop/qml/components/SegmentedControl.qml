pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Glass tab switcher used across the entire app: dark tray, glass-blue active pill,
// and crisp white hover highlight with pointing-hand cursor on inactive segments.
Rectangle {
    id: control

    property var model: []
    property string currentValue
    // Compact trays hug their content; regular ones stretch segments evenly.
    property bool compact: false
    // Glass blue style matching active SidebarItem pill (gradient + hairline border + subtle glow).
    property bool glassActive: true
    // When true, hovering an inactive segment keeps it completely borderless & transparent (text highlight only).
    property bool quietInactiveHover: true
    // When true (2-option language switchers), hovering anywhere on the tray brightens inactive labels to crisp white.
    property bool brightenAllOnTrayHover: false
    // Track hovered segment index directly without any z-order-blocking MouseArea.
    property int hoveredSegmentIndex: -1
    signal activated(string value)

    implicitWidth: row.implicitWidth + padding * 2
    implicitHeight: row.implicitHeight + padding * 2
    readonly property int padding: compact ? 3 : 4

    radius: glassActive ? height / 2 : (compact ? Theme.radiusSm : Theme.radiusMd)
    color: Theme.surfaceControl
    border.width: 1
    border.color: Theme.borderGlass

    // Track pointer inside the tray padding itself (non-blocking).
    HoverHandler {
        id: trayHover
        blocking: false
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
                required property int index
                readonly property bool active: modelData.value === control.currentValue
                readonly property bool isHovered: segHover.hovered
                readonly property bool brightenText: active
                    || isHovered
                    || (control.brightenAllOnTrayHover && (control.hoveredSegmentIndex >= 0 || trayHover.hovered))

                Layout.fillWidth: !control.compact
                Layout.fillHeight: true
                Layout.preferredWidth: control.compact ? implicitWidth : 100
                implicitWidth: label.implicitWidth + (control.compact ? 24 : 16)
                implicitHeight: control.compact ? 24 : 32
                radius: control.glassActive ? height / 2 : (control.compact ? Theme.radiusXs : Theme.radiusSm)
                color: (active && !control.glassActive)
                    ? Theme.primary
                    : (!active && isHovered && !control.quietInactiveHover ? Qt.rgba(1, 1, 1, 0.09) : "transparent")
                gradient: (active && control.glassActive) ? glassFill : null
                border.width: (active && control.glassActive) ? 1 : (!active && isHovered && control.glassActive && !control.quietInactiveHover ? 1 : 0)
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
                        color: segment.brightenText ? "#ffffff" : Theme.zinc400
                        Behavior on color { ColorAnimation { duration: 140 } }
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

                HoverHandler {
                    id: segHover
                    blocking: false
                    cursorShape: Qt.PointingHandCursor
                    onHoveredChanged: {
                        if (hovered) {
                            control.hoveredSegmentIndex = segment.index
                        } else if (control.hoveredSegmentIndex === segment.index) {
                            control.hoveredSegmentIndex = -1
                        }
                    }
                }
                TapHandler {
                    id: tap
                    onTapped: control.activated(segment.modelData.value)
                }
            }
        }
    }
}
