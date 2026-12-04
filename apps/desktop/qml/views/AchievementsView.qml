pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Achievements screen: local milestone badges unlocked automatically across
// Practice, Preparation, Study plan, and Daily question.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: qsTr("Achievements")
    subtitle: qsTr("Milestones unlocked locally through consistent practice and daily streaks.")
    badgeText: qsTr("%1 / %2 unlocked").arg(achievementsVM.unlockedCount).arg(achievementsVM.totalCount)

    // Summary progress card
    DarkCard {
        Layout.fillWidth: true
        padding: 20

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 18

            ProgressRing {
                size: 52
                thickness: 5
                value: achievementsVM.totalCount > 0 ? achievementsVM.unlockedCount / achievementsVM.totalCount : 0
                progressColor: Theme.amber400
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: qsTr("Unlocked %1 of %2 achievements")
                            .arg(achievementsVM.unlockedCount)
                            .arg(achievementsVM.totalCount)
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    MonoText {
                        text: achievementsVM.completionPercent + "%"
                        color: Theme.amber400
                        font.weight: Typography.semibold
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: Theme.zinc800

                    Rectangle {
                        width: parent.width * (achievementsVM.completionPercent / 100.0)
                        height: parent.height
                        radius: 3
                        color: Theme.amber400
                        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }
    }

    // Achievements badge grid
    GridLayout {
        Layout.fillWidth: true
        columns: page.bodyWidth >= 780 ? 2 : 1
        columnSpacing: 14
        rowSpacing: 14

        Repeater {
            model: achievementsVM.achievements

            DarkCard {
                id: badgeCard
                required property var modelData
                readonly property bool isUnlocked: modelData.unlocked === true

                Layout.fillWidth: true
                padding: 18
                opacity: isUnlocked ? 1.0 : 0.7
                fillColor: isUnlocked
                    ? Qt.tint(Theme.zinc900, Theme.alpha(Theme.amber500, 0.06))
                    : Theme.surfaceCard
                strokeColor: isUnlocked
                    ? Theme.alpha(Theme.amber400, 0.45)
                    : Theme.borderGlass

                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 14

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        Layout.alignment: Qt.AlignTop
                        radius: Theme.radiusMd
                        color: badgeCard.isUnlocked
                            ? Theme.alpha(Theme.amber500, 0.16)
                            : Theme.zinc800
                        border.width: 1
                        border.color: badgeCard.isUnlocked
                            ? Theme.alpha(Theme.amber400, 0.35)
                            : Theme.borderFaint

                        Icon {
                            anchors.centerIn: parent
                            name: badgeCard.modelData.iconName || "trophy"
                            size: 20
                            color: badgeCard.isUnlocked ? Theme.amber400 : Theme.zinc500
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            AppText {
                                Layout.fillWidth: true
                                text: badgeCard.modelData.title || ""
                                font.pixelSize: Typography.base
                                font.weight: Typography.semibold
                                color: badgeCard.isUnlocked ? Theme.textPrimary : Theme.zinc300
                                elide: Text.ElideRight
                            }

                            Badge {
                                tone: badgeCard.isUnlocked ? "emerald" : "neutral"
                                iconName: badgeCard.isUnlocked ? "circle-check" : ""
                                text: badgeCard.isUnlocked
                                    ? (badgeCard.modelData.unlockedDateText || qsTr("Unlocked"))
                                    : (badgeCard.modelData.currentCount + " / " + badgeCard.modelData.targetCount)
                                fontSize: Typography.tiny
                            }
                        }

                        AppText {
                            Layout.fillWidth: true
                            text: badgeCard.modelData.description || ""
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                            lineHeight: Typography.leadingNormal
                            wrapMode: Text.WordWrap
                        }

                        Rectangle {
                            visible: !badgeCard.isUnlocked && badgeCard.modelData.targetCount > 1
                            Layout.fillWidth: true
                            Layout.topMargin: 2
                            implicitHeight: 4
                            radius: 2
                            color: Theme.zinc800

                            Rectangle {
                                width: badgeCard.modelData.targetCount > 0
                                    ? parent.width * (badgeCard.modelData.currentCount / badgeCard.modelData.targetCount)
                                    : 0
                                height: parent.height
                                radius: 2
                                color: Theme.blue500
                            }
                        }
                    }
                }
            }
        }
    }
}
