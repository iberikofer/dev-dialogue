pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Achievements screen: clean 2-column grid of collectible milestone badges
// unlocked across interviews, practice, study plan, and daily quizzes.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    onActiveChanged: {
        if (active)
            achievementsVM.syncAndRefreshStats()
    }
    scrollable: true
    title: I18n.t("Досягнення", "Achievements")
    subtitle: I18n.t("Нагороди за співбесіди, практику, план навчання та щоденний квіз.", "Milestones unlocked through interviews, practice, study plan, and daily quizzes.")
    badgeText: I18n.t("%1 / %2 відкрито", "%1 / %2 unlocked")
        .arg(achievementsVM.unlockedCount)
        .arg(achievementsVM.totalCount)

    actions: [
        TactileButton {
            variant: "secondary"
            iconLeft: "chevron-left"
            iconSize: 14
            text: I18n.t("До моїх досягнень", "Back to my achievements")
            fontSize: Typography.xs
            implicitHeight: 34
            onClicked: rootWindow.openProfileTab(4)
        }
    ]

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
                        text: achievementsVM.totalActiveUsers > 0
                            ? I18n.t("%1 / %2 очк · %3%", "%1 / %2 pts · %3%")
                                .arg(achievementsVM.totalAchievementPoints)
                                .arg(achievementsVM.maxAchievementPoints)
                                .arg(achievementsVM.completionPercent)
                            : (achievementsVM.completionPercent + "%")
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
                        id: gridBadge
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
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 6

                        AppText {
                            Layout.fillWidth: true
                            text: badgeCard.modelData.title || ""
                            font.pixelSize: Typography.base
                            font.weight: Typography.semibold
                            elide: Text.ElideRight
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

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 4

                        Rectangle {
                            visible: badgeCard.isUnlocked
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: gridDateRow.implicitWidth + 20
                            implicitHeight: Math.max(26, gridDateRow.implicitHeight + 10)
                            radius: height / 2
                            color: Theme.alpha(Theme.emerald500, 0.16)
                            border.width: 1
                            border.color: Theme.alpha(Theme.emerald400, 0.45)

                            RowLayout {
                                id: gridDateRow
                                anchors.centerIn: parent
                                spacing: 5
                                Icon {
                                    Layout.alignment: Qt.AlignVCenter
                                    name: "check"
                                    size: 11
                                    color: Theme.emerald300
                                }
                                MonoText {
                                    Layout.alignment: Qt.AlignVCenter
                                    verticalAlignment: Text.AlignVCenter
                                    text: badgeCard.modelData.unlockedDateText !== ""
                                        ? badgeCard.modelData.unlockedDateText
                                        : I18n.t("Отримано", "Unlocked")
                                    color: Theme.emerald300
                                    font.pixelSize: Typography.tiny
                                    font.weight: Typography.semibold
                                }
                            }
                        }
                        Badge {
                            visible: !badgeCard.isUnlocked
                            Layout.alignment: Qt.AlignHCenter
                            tone: "neutral"
                            text: badgeCard.modelData.currentCount + " / " + badgeCard.modelData.targetCount
                        }
                        Item {
                            id: gridRarityItem
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: gridRarityLabel.implicitWidth
                            implicitHeight: gridRarityLabel.implicitHeight

                            HoverHandler { id: gridRarityHover }

                            MonoText {
                                id: gridRarityLabel
                                text: badgeCard.modelData.hasRarityData === true
                                    ? I18n.t("%1% користувачів мають", "%1% of users have")
                                        .arg(Number(badgeCard.modelData.rarityPercent || 0).toFixed(1))
                                    : I18n.t("—% користувачів мають", "—% of users have")
                                font.pixelSize: Typography.micro
                                color: {
                                    if (badgeCard.modelData.hasRarityData !== true) return Theme.zinc500
                                    const tier = badgeCard.modelData.rarityTier || "common"
                                    if (tier === "epic") return Theme.amber300
                                    if (tier === "rare") return "#c084fc"
                                    if (tier === "uncommon") return Theme.blue300
                                    return Theme.zinc400
                                }
                            }

                            AppToolTip {
                                visible: gridRarityHover.hovered
                                text: badgeCard.modelData.hasRarityData === true
                                    ? I18n.t("Це досягнення є у %1% активних користувачів. Дає +%2 очок у таблиці лідерів.",
                                             "%1% of active users have this badge. Worth +%2 leaderboard pts.")
                                        .arg(Number(badgeCard.modelData.rarityPercent || 0).toFixed(1))
                                        .arg(badgeCard.modelData.rarityPoints || 10)
                                    : I18n.t("Відсоток користувачів з'явиться після синхронізації з оновленим сервером (очки впливають на рейтинг у «Таблиці лідерів»).",
                                             "User rarity % will appear once the updated server is synced (points count toward the Leaderboard).")
                            }
                        }
                    }
                }

                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rootWindow.inspectAchievement(badgeCard.modelData, gridBadge)
                }
            }
        }
    }
}
