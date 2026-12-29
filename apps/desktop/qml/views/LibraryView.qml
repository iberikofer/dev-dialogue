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
    scrollable: false
    title: I18n.t("Бібліотека", "Library")
    subtitle: libraryVM.savedOnly
        ? I18n.t("Збережені посилання з усіх напрямів.", "Links you saved, across all directions.")
        : I18n.t("Матеріали до кожної теми за напрямами.", "Study materials for every topic, by direction.")

    // Too narrow for two columns: the topic list becomes a drop-down.
    readonly property bool narrow: bodyWidth < 800
    readonly property string allTopicsLabel: I18n.t("Усі теми", "All topics")

    readonly property var directionModel: [
        { value: "frontend", label: "Frontend" },
        { value: "backend", label: "Backend" },
        { value: "devops", label: "DevOps" },
        { value: "qa", label: "QA" },
        { value: "pm", label: "PM" }
    ]

    // The selected topic of the list, which the bar on the card edge follows.
    property Item activeTopic: null
    // True while the materials appear after the user picked something else.
    property bool switching: false

    // Every switch of this page goes through here, so that only a switch (not a
    // bookmark, a note or a new window width) plays the animation.
    function show(savedOnly, direction, topicId) {
        if (libraryVM.savedOnly === savedOnly && libraryVM.direction === direction && libraryVM.topicId === topicId)
            return
        switching = true
        materials.opacity = 0
        materialsScroller.contentY = 0
        libraryVM.savedOnly = savedOnly
        libraryVM.direction = direction
        libraryVM.topicId = topicId
        // Later: the new cards are ready by then, and the animation keeps its start.
        Qt.callLater(playEntrance)
    }
    function playEntrance() {
        entrance.restart()
        // Restarting a running animation reports a stop first.
        switching = true
    }

    // Same entrance as AppPage plays when the sidebar switches pages.
    ParallelAnimation {
        id: entrance
        onStopped: page.switching = false
        NumberAnimation {
            target: materials; property: "opacity"; from: 0; to: 1
            duration: Theme.durationEnter; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeSpring
        }
        NumberAnimation {
            target: materialsShift; property: "y"; from: 8; to: 0
            duration: Theme.durationEnter; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeSpring
        }
    }

    // One entry of the topic list. Looks and reacts like SidebarItem, but the
    // title may take several lines.
    component TopicButton: AbstractButton {
        id: topicButton
        property string topicId
        property string label
        property string detail
        readonly property bool selected: libraryVM.topicId === topicId

        width: parent ? parent.width : 0
        leftPadding: 14
        rightPadding: 12
        topPadding: 8
        bottomPadding: 8
        hoverEnabled: true
        onClicked: page.show(false, libraryVM.direction, topicId)
        onSelectedChanged: if (selected) page.activeTopic = topicButton
        Component.onCompleted: if (selected) page.activeTopic = topicButton
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        Accessible.name: label

        background: Item {
            Loader {
                anchors.fill: parent
                active: topicButton.selected
                sourceComponent: SoftGlow {
                    color: Theme.blue500
                    radius: pill.radius
                    blur: 12
                    offsetY: 0
                    strength: 0.24
                }
            }
            Rectangle {
                id: pill
                anchors.fill: parent
                // The sidebar pill's radius; taller entries keep it, so the corners stay clear of the text.
                radius: Math.min(height / 2, 22)
                color: !topicButton.selected && topicButton.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"
                border.width: topicButton.visualFocus ? 2 : (topicButton.selected ? 1 : 0)
                border.color: topicButton.visualFocus ? Theme.focusRing : Theme.alpha(Theme.blue400, 0.45)
                gradient: topicButton.selected ? selectedFill : null
                Behavior on color { ColorAnimation { duration: Theme.durationFast } }

                Gradient {
                    id: selectedFill
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.alpha(Theme.blue600, 0.55) }
                    GradientStop { position: 0.55; color: Theme.alpha(Theme.blue600, 0.18) }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.03) }
                }
            }
        }
        contentItem: ColumnLayout {
            id: topicText
            spacing: 1
            AppText {
                Layout.fillWidth: true
                text: topicButton.label
                font.pixelSize: Typography.xs
                font.weight: topicButton.selected ? Typography.semibold : Typography.medium
                color: topicButton.selected ? Theme.textOnAccent : (topicButton.hovered ? Theme.zinc100 : Theme.zinc300)
                wrapMode: Text.WordWrap
            }
            MonoText {
                visible: topicButton.detail !== ""
                text: topicButton.detail
                color: topicButton.selected ? Theme.zinc300 : Theme.textMuted
                font.pixelSize: Typography.tiny
            }
        }
    }

    actions: [
        SegmentedControl {
            compact: true
            model: [
                { value: "all", label: I18n.t("Усі матеріали", "All materials") },
                { value: "saved", label: I18n.t("Збережені · %1", "Saved · %1").arg(libraryVM.bookmarkCount) }
            ]
            currentValue: libraryVM.savedOnly ? "saved" : "all"
            onActivated: (value) => page.show(value === "saved", libraryVM.direction, libraryVM.topicId)
        }
    ]

    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 16

        SegmentedControl {
            visible: !libraryVM.savedOnly
            Layout.fillWidth: true
            model: page.directionModel
            currentValue: libraryVM.direction
            onActivated: (value) => page.show(false, value, value === libraryVM.direction ? libraryVM.topicId : "")
        }

        SelectBox {
            visible: page.narrow && !libraryVM.savedOnly
            Layout.fillWidth: true
            model: [{ value: "", label: page.allTopicsLabel }].concat(
                libraryVM.topics.map(topic => ({ value: topic.id, label: topic.title })))
            currentIndex: libraryVM.topics.findIndex(topic => topic.id === libraryVM.topicId) + 1
            Accessible.name: I18n.t("Тема", "Topic")
            onActivated: page.show(false, libraryVM.direction, currentValue)
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16

            // --------------------------------------------------- Topic list (sticky, stretched to bottom)
            DarkCard {
                visible: !page.narrow && !libraryVM.savedOnly
                Layout.preferredWidth: 280
                Layout.fillHeight: true
                padding: 8

                Flickable {
                    anchors.fill: parent
                    clip: true
                    contentWidth: width
                    contentHeight: topicContainer.height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Item {
                        id: topicContainer
                        width: parent.width
                        height: topicColumn.implicitHeight

                        Column {
                            id: topicColumn
                            width: parent.width
                            spacing: 4

                            TopicButton {
                                topicId: ""
                                label: page.allTopicsLabel
                                detail: I18n.t("Тем: %1", "%1 topics").arg(libraryVM.topics.length)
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

                        // Bar on the card edge next to the selected topic, as in Sidebar.
                        Rectangle {
                            property real target: page.activeTopic ? page.activeTopic.y + (page.activeTopic.height - height) / 2 : 0
                            x: -8
                            // Stays on the card when the next direction has a shorter list.
                            y: Math.min(target, parent.height - height)
                            width: 3
                            height: 20
                            radius: 2
                            color: Theme.blue400
                            visible: page.activeTopic !== null
                            Behavior on target {
                                enabled: page.switching
                                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                            }

                            SoftGlow {
                                anchors.fill: parent
                                color: Theme.blue400
                                radius: 2
                                blur: 10
                                offsetY: 0
                                strength: 0.9
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------- Materials (independently scrollable)
            Flickable {
                id: materialsScroller
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: materials.implicitHeight + 8
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: materials
                    width: parent.width
                    spacing: 12
                    transform: Translate { id: materialsShift }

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
                        text: I18n.t("Збережених посилань ще немає", "No saved links yet")
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    AppText {
                        Layout.alignment: Qt.AlignHCenter
                        text: I18n.t("Натисніть закладку біля посилання, і воно з’явиться тут.", "Use the bookmark button next to a link to keep it here.")
                        color: Theme.zinc400
                    }
                    TactileButton {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 6
                        variant: "secondary"
                        text: I18n.t("До матеріалів", "Browse materials")
                        iconLeft: "library"
                        onClicked: page.show(false, libraryVM.direction, libraryVM.topicId)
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
                                bookmarked: libraryVM.bookmarkCount > 0 && libraryVM.isBookmarked(modelData.url)
                                onBookmarkToggled: libraryVM.toggleBookmark(modelData.url)
                            }
                        }
                    }
                }
            }
            }
        }
    }
}
}
