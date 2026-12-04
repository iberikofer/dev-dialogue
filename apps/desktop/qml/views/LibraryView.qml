pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Library: study materials of every preparation topic, by direction and
// topic. Links open in the browser, copy to the clipboard and can be saved.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: qsTr("Library")
    subtitle: libraryVM.savedOnly
        ? qsTr("Links you saved, across all directions.")
        : qsTr("Study materials for every topic, by direction.")

    readonly property var directionModel: [
        { value: "frontend", label: "Frontend" },
        { value: "backend", label: "Backend" },
        { value: "devops", label: "DevOps" },
        { value: "qa", label: "QA" },
        { value: "pm", label: "PM" }
    ]

    // One entry of the topic list.
    component TopicButton: AbstractButton {
        id: topicButton
        property string topicId
        property string label
        property string detail
        readonly property bool selected: libraryVM.topicId === topicId

        width: parent ? parent.width : 0
        leftPadding: 10
        rightPadding: 10
        topPadding: 7
        bottomPadding: 7
        hoverEnabled: true
        onClicked: libraryVM.topicId = topicId
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        Accessible.name: label

        background: Rectangle {
            radius: Theme.radiusSm
            color: topicButton.selected
                ? Theme.alpha(Theme.blue500, 0.14)
                : (topicButton.hovered ? Theme.alpha(Theme.zinc800, 0.6) : "transparent")
            border.width: topicButton.selected ? 1 : 0
            border.color: Theme.alpha(Theme.blue400, 0.35)
        }
        contentItem: ColumnLayout {
            id: topicText
            spacing: 1
            AppText {
                Layout.fillWidth: true
                text: topicButton.label
                font.pixelSize: Typography.xs
                font.weight: topicButton.selected ? Typography.semibold : Typography.medium
                color: topicButton.selected ? Theme.blue200 : Theme.zinc200
                wrapMode: Text.WordWrap
            }
            MonoText {
                visible: topicButton.detail !== ""
                text: topicButton.detail
                color: Theme.textMuted
                font.pixelSize: Typography.tiny
            }
        }
    }

    actions: [
        SegmentedControl {
            compact: true
            model: [
                { value: "all", label: qsTr("All materials") },
                { value: "saved", label: qsTr("Saved · %1").arg(libraryVM.bookmarkCount) }
            ]
            currentValue: libraryVM.savedOnly ? "saved" : "all"
            onActivated: (value) => libraryVM.savedOnly = (value === "saved")
        }
    ]

    SegmentedControl {
        visible: !libraryVM.savedOnly
        Layout.fillWidth: true
        model: page.directionModel
        currentValue: libraryVM.direction
        onActivated: (value) => libraryVM.direction = value
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        // ------------------------------------------------------- Topic list
        DarkCard {
            visible: !libraryVM.savedOnly
            Layout.preferredWidth: 280
            Layout.alignment: Qt.AlignTop
            padding: 8

            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 2

                TopicButton {
                    topicId: ""
                    label: qsTr("All topics")
                    detail: qsTr("%1 topics").arg(libraryVM.topics.length)
                }
                Repeater {
                    model: libraryVM.topics
                    TopicButton {
                        required property var modelData
                        topicId: modelData.id
                        label: modelData.title
                        detail: modelData.category
                    }
                }
            }
        }

        // -------------------------------------------------------- Materials
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 12

            // Nothing saved yet
            DarkCard {
                visible: libraryVM.savedOnly && libraryVM.sections.length === 0
                Layout.fillWidth: true
                padding: 36

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10
                    Icon {
                        Layout.alignment: Qt.AlignHCenter
                        name: "bookmark"
                        size: 28
                        color: Theme.zinc600
                    }
                    AppText {
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("No saved links yet")
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    AppText {
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("Use the bookmark button next to a link to keep it here.")
                        color: Theme.zinc400
                    }
                    TactileButton {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 6
                        variant: "secondary"
                        text: qsTr("Browse materials")
                        iconLeft: "library"
                        onClicked: libraryVM.savedOnly = false
                    }
                }
            }

            Repeater {
                model: libraryVM.sections

                DarkCard {
                    id: sectionCard
                    required property var modelData
                    Layout.fillWidth: true
                    padding: 16

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            AppText {
                                Layout.fillWidth: true
                                text: sectionCard.modelData.title
                                font.pixelSize: Typography.sm
                                font.weight: Typography.semibold
                                wrapMode: Text.WordWrap
                            }
                            MonoText {
                                text: libraryVM.savedOnly
                                    ? sectionCard.modelData.directionTitle + "  ·  " + sectionCard.modelData.category
                                    : sectionCard.modelData.category
                                color: Theme.textMuted
                                font.pixelSize: Typography.tiny
                            }
                        }

                        NoteEditor {
                            Layout.fillWidth: true
                            kind: "topic"
                            itemId: sectionCard.modelData.topicId
                        }

                        Repeater {
                            model: sectionCard.modelData.links
                            ResourceLinkRow {
                                required property var modelData
                                Layout.fillWidth: true
                                title: modelData.title
                                url: modelData.url
                                bookmarkable: true
                                bookmarked: modelData.bookmarked
                                onBookmarkToggled: libraryVM.toggleBookmark(modelData.url)
                            }
                        }
                    }
                }
            }
        }
    }
}
