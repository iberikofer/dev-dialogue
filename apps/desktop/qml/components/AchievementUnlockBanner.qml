import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Celebratory animated banner shown at top-center whenever an achievement unlocks.
Item {
    id: banner

    property var achievement: null
    signal inspectRequested(var achievementData)

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.top: parent.top
    anchors.topMargin: 20
    width: Math.min(460, parent.width - 48)
    height: card.implicitHeight
    visible: opacity > 0.01
    opacity: 0
    scale: 0.88
    z: 2100

    function show(ach) {
        achievement = ach
        showAnim.restart()
        hideTimer.restart()
    }

    Timer {
        id: hideTimer
        interval: 5200
        onTriggered: hideAnim.restart()
    }

    ParallelAnimation {
        id: showAnim
        NumberAnimation { target: banner; property: "opacity"; from: 0; to: 1; duration: 240; easing.type: Easing.OutCubic }
        NumberAnimation { target: banner; property: "scale"; from: 0.82; to: 1.0; duration: 360; easing.type: Easing.OutBack }
        NumberAnimation { target: badgeGlow; property: "scale"; from: 0.6; to: 1.35; duration: 750; easing.type: Easing.OutCubic }
        NumberAnimation { target: badgeGlow; property: "opacity"; from: 0.75; to: 0.0; duration: 750; easing.type: Easing.OutCubic }
    }

    ParallelAnimation {
        id: hideAnim
        NumberAnimation { target: banner; property: "opacity"; to: 0; duration: 220; easing.type: Easing.InCubic }
        NumberAnimation { target: banner; property: "scale"; to: 0.94; duration: 220; easing.type: Easing.InCubic }
        onStopped: banner.achievement = null
    }

    Rectangle {
        id: card
        width: parent.width
        implicitHeight: row.implicitHeight + 28
        radius: Theme.radiusLg
        color: "#11131a"
        border.width: 1
        border.color: Theme.alpha(Theme.amber400, 0.55)

        SoftGlow {
            anchors.fill: parent
            color: Theme.amber400
            radius: Theme.radiusLg
            blur: 22
            strength: 0.35
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                hideTimer.stop()
                const data = banner.achievement
                hideAnim.restart()
                if (data) banner.inspectRequested(data)
            }
        }

        RowLayout {
            id: row
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 14

            Item {
                implicitWidth: 52
                implicitHeight: 52

                Rectangle {
                    id: badgeGlow
                    anchors.centerIn: parent
                    width: 56
                    height: 56
                    radius: 28
                    color: Theme.amber400
                    opacity: 0
                }

                AchievementBadge3D {
                    anchors.centerIn: parent
                    size: 52
                    shape: banner.achievement ? (banner.achievement.shape || "trophy") : "trophy"
                    primaryColor: banner.achievement ? (banner.achievement.accentPrimary || "#fbbf24") : "#fbbf24"
                    secondaryColor: banner.achievement ? (banner.achievement.accentSecondary || "#38bdf8") : "#38bdf8"
                    unlocked: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                MonoText {
                    caps: true
                    text: I18n.t("Нове досягнення!", "Achievement unlocked!")
                    color: Theme.amber400
                    font.pixelSize: Typography.micro
                    font.weight: Typography.bold
                }
                AppText {
                    Layout.fillWidth: true
                    text: banner.achievement ? (banner.achievement.title || "") : ""
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                    elide: Text.ElideRight
                }
                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Натисніть, щоб оглянути у 3D", "Click to inspect in 3D")
                    color: Theme.zinc400
                    font.pixelSize: Typography.micro
                }
            }
        }
    }
}
