pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Progress: interview scores over time, the topics that go well and badly
// across all feedback, and the daily question streak.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true

    // Load when the page is shown; if the server turns out to be
    // unreachable meanwhile, switch to demo data at once.
    readonly property bool live: active && authVM.isAuthenticated
    onLiveChanged: {
        if (live) {
            analyticsVM.refresh()
            dailyVM.refreshForToday()
        }
    }
    Connections {
        target: backendVM
        function onStatusChanged() {
            if (backendVM.isOffline && analyticsVM.loading)
                analyticsVM.refresh()
        }
    }

    readonly property bool empty: !analyticsVM.loading && analyticsVM.completedCount === 0

    title: qsTr("Progress")
    subtitle: qsTr("How your interview results change over time.")
    badgeText: analyticsVM.isDemoData ? I18n.t("Локальні дані", "Local data") : ""

    // ------------------------------------------------------------ KPI tiles
    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Interviews")
            iconName: "history"
            value: analyticsVM.completedCount
            description: qsTr("Finished interviews")
            loading: analyticsVM.loading
        }
        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Average score")
            iconName: "chart-line"
            iconColor: Theme.emerald400
            value: analyticsVM.averageScoreText !== "" ? analyticsVM.averageScoreText + "%" : "—"
            description: qsTr("Across scored interviews")
            loading: analyticsVM.loading
        }
        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Daily streak")
            iconName: "trending-up"
            iconColor: Theme.amber400
            value: dailyVM.streakCount
            valueSuffix: dailyVM.streakCount === 1 ? qsTr("day") : qsTr("days")
            description: qsTr("Best: %1 · Daily question").arg(dailyVM.bestStreak)
        }
    }

    // ---------------------------------------------------------- Empty state
    DarkCard {
        visible: page.empty
        Layout.fillWidth: true
        padding: 36

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            Icon {
                Layout.alignment: Qt.AlignHCenter
                name: "chart-line"
                size: 32
                color: Theme.zinc600
            }
            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("No finished interviews yet")
                font.pixelSize: Typography.base
                font.weight: Typography.semibold
            }
            AppText {
                Layout.alignment: Qt.AlignHCenter
                Layout.maximumWidth: 460
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Finish an interview to see your score over time and which topics go well or need work.")
                color: Theme.zinc400
            }
            TactileButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 6
                text: qsTr("Start an interview")
                iconLeft: "circle-plus"
                onClicked: navVM.navigateToSetup()
            }
        }
    }

    // --------------------------------------------------------- Score chart
    DarkCard {
        visible: !page.empty
        Layout.fillWidth: true
        padding: 20

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                AppText {
                    Layout.fillWidth: true
                    text: qsTr("Score over time")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                MonoText {
                    visible: !analyticsVM.loading
                    text: qsTr("Scored: %1").arg(analyticsVM.scorePoints.length)
                    color: Theme.textMuted
                    font.pixelSize: Typography.tiny
                }
            }

            Skeleton {
                visible: analyticsVM.loading
                Layout.fillWidth: true
                Layout.preferredHeight: 220
            }
            ScoreChart {
                visible: !analyticsVM.loading && analyticsVM.scorePoints.length > 0
                Layout.fillWidth: true
                points: analyticsVM.scorePoints
            }
            AppText {
                visible: !analyticsVM.loading && analyticsVM.scorePoints.length === 0
                Layout.fillWidth: true
                text: qsTr("Finished interviews have no score yet.")
                color: Theme.zinc400
            }
        }
    }

    // -------------------------------------------------------------- Topics
    component TopicList: DarkCard {
        id: topicCard

        property string heading
        property string iconName
        property color accent
        property var topics: []
        property string emptyText
        // "good" or "weak": which count leads each row.
        property string lead

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.alignment: Qt.AlignTop
        padding: 20

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Icon {
                    name: topicCard.iconName
                    size: 16
                    color: topicCard.accent
                }
                AppText {
                    Layout.fillWidth: true
                    text: topicCard.heading
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
            }

            AppText {
                visible: topicCard.topics.length === 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: topicCard.emptyText
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }

            Repeater {
                model: topicCard.topics

                Rectangle {
                    id: row
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: rowLayout.implicitHeight + 16
                    radius: Theme.radiusSm
                    color: Theme.alpha(Theme.zinc900, 0.4)
                    border.width: 1
                    border.color: Theme.borderFaint

                    RowLayout {
                        id: rowLayout
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            AppText {
                                Layout.fillWidth: true
                                text: row.modelData.title
                                font.pixelSize: Typography.xs
                                font.weight: Typography.medium
                                elide: Text.ElideRight
                            }
                            MonoText {
                                text: row.modelData.directionTitle
                                color: Theme.textMuted
                                font.pixelSize: Typography.tiny
                            }
                        }
                        Badge {
                            tone: topicCard.lead === "good" ? "emerald" : "rose"
                            mono: true
                            text: topicCard.lead === "good"
                                ? qsTr("%1 good").arg(row.modelData.good)
                                : qsTr("%1 weak").arg(row.modelData.weak)
                            fontSize: Typography.tiny
                        }
                        Badge {
                            visible: (topicCard.lead === "good" ? row.modelData.weak : row.modelData.good) > 0
                            tone: "neutral"
                            mono: true
                            text: topicCard.lead === "good"
                                ? qsTr("%1 weak").arg(row.modelData.weak)
                                : qsTr("%1 good").arg(row.modelData.good)
                            fontSize: Typography.tiny
                        }
                    }
                }
            }
        }
    }

    GridLayout {
        visible: !page.empty && !analyticsVM.loading
        Layout.fillWidth: true
        columns: page.bodyWidth >= 780 ? 2 : 1
        columnSpacing: 16
        rowSpacing: 16

        TopicList {
            heading: qsTr("Going well")
            iconName: "circle-check"
            accent: Theme.emerald400
            lead: "good"
            topics: analyticsVM.strongTopics
            emptyText: qsTr("No topic stands out yet. Strengths and well-scored answers will show up here.")
        }
        TopicList {
            heading: qsTr("Needs work")
            iconName: "triangle-alert"
            accent: Theme.rose400
            lead: "weak"
            topics: analyticsVM.weakTopics
            emptyText: qsTr("No weak topics found in your feedback.")
        }
    }

    AppText {
        visible: !page.empty && !analyticsVM.loading
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Topics are found by keywords in the strengths, weaknesses and question scores of the reports (%1 read). A question scored %2% or more counts as good, below %3% as weak.")
            .arg(analyticsVM.reportCount).arg(analyticsVM.goodQuestionScore).arg(analyticsVM.weakQuestionScore)
        color: Theme.textMuted
        font.pixelSize: Typography.tiny
    }
}
