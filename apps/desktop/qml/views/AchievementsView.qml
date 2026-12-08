pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Achievements screen: clean 2-column grid of collectible milestone badges
// unlocked across interviews, practice, study plan, and daily quizzes.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: I18n.t("Досягнення", "Achievements")
    subtitle: I18n.t("Нагороди за співбесіди, практику, план навчання та щоденний квіз.", "Milestones unlocked through interviews, practice, study plan, and daily quizzes.")
    badgeText: I18n.t("%1 / %2 відкрито", "%1 / %2 unlocked")
        .arg(achievementsVM.unlockedCount)
        .arg(achievementsVM.totalCount)

    // Summary progress strip
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: summaryRow.implicitHeight + 32
        radius: Theme.radiusLg
        color: Theme.surfaceCard
        border.width: 1
        border.color: Theme.borderGlass

        RowLayout {
            id: summaryRow
            anchors.fill: parent
            anchors.margins: 18
            spacing: 18

            ProgressRing {
                size: 48
                thickness: 5
                value: achievementsVM.totalCount > 0 ? achievementsVM.unlockedCount / achievementsVM.totalCount : 0
                progressColor: Theme.amber400
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Відкрито %1 із %2 досягнень", "Unlocked %1 of %2 achievements")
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

    // Achievements badge grid — explicit container geometry avoids Pane collapse/overlap
    GridLayout {
        Layout.fillWidth: true
        columns: page.bodyWidth >= 780 ? 2 : 1
        columnSpacing: 14
        rowSpacing: 14

        Repeater {
            model: achievementsVM.achievements

            Rectangle {
                id: badgeCard
                required property var modelData
                readonly property bool isUnlocked: modelData.unlocked === true
                readonly property color accent1: isUnlocked && modelData.accentPrimary
                    ? modelData.accentPrimary : Theme.amber400

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 112
                implicitHeight: Math.max(112, cardRow.implicitHeight + 36)
                radius: Theme.radiusLg
                clip: true
                opacity: isUnlocked ? 1.0 : 0.72
                color: cardMouse.containsMouse
                    ? Theme.alpha(Theme.zinc800, 0.85)
                    : (isUnlocked ? Qt.tint(Theme.zinc900, Theme.alpha(accent1, 0.08)) : Theme.surfaceCard)
                border.width: 1
                border.color: cardMouse.containsMouse
                    ? Theme.alpha(isUnlocked ? accent1 : Theme.blue400, 0.68)
                    : (isUnlocked ? Theme.alpha(accent1, 0.42) : Theme.borderGlass)

                Behavior on color { ColorAnimation { duration: 140 } }
                Behavior on border.color { ColorAnimation { duration: 140 } }

                // Subtle holographic top sheen for unlocked cards
                Rectangle {
                    visible: badgeCard.isUnlocked
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 2
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 0.5; color: badgeCard.accent1 }
                        GradientStop { position: 1.0; color: "transparent" }
                    }
                    opacity: cardMouse.containsMouse ? 0.9 : 0.45
                }

                RowLayout {
                    id: cardRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 18
                    spacing: 14

                    AchievementBadge3D {
                        Layout.alignment: Qt.AlignVCenter
                        size: 54
                        scale: cardMouse.containsMouse ? 1.08 : 1.0
                        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                        shape: badgeCard.modelData.shape || "trophy"
                        primaryColor: badgeCard.modelData.accentPrimary || "#fbbf24"
                        secondaryColor: badgeCard.modelData.accentSecondary || "#38bdf8"
                        unlocked: badgeCard.isUnlocked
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
                                elide: Text.ElideRight
                            }
                            Badge {
                                tone: badgeCard.isUnlocked ? "emerald" : "neutral"
                                dot: badgeCard.isUnlocked
                                text: badgeCard.isUnlocked
                                    ? (badgeCard.modelData.unlockedDateText !== ""
                                        ? badgeCard.modelData.unlockedDateText
                                        : I18n.t("Отримано", "Unlocked"))
                                    : (badgeCard.modelData.currentCount + " / " + badgeCard.modelData.targetCount)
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
                            implicitHeight: 4
                            radius: 2
                            color: Theme.zinc800

                            Rectangle {
                                readonly property real ratio: badgeCard.modelData.targetCount > 0
                                    ? Math.min(1.0, badgeCard.modelData.currentCount / badgeCard.modelData.targetCount)
                                    : 0.0
                                width: parent.width * ratio
                                height: parent.height
                                radius: 2
                                color: Theme.blue400
                            }
                        }
                    }
                }

                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rootWindow.inspectAchievement(badgeCard.modelData)
                }
            }
        }
    }
}
