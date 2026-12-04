pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Personal learning checklist built from Preparation recommendations and custom topics.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: qsTr("Study plan")
    subtitle: qsTr("Checklist of topics to study with curated documentation and progress tracking.")
    badgeText: studyPlanVM.totalCount > 0
        ? qsTr("%1% completed").arg(studyPlanVM.progressPercent)
        : ""

    readonly property var trackOptions: [
        { value: "frontend", label: "Frontend" },
        { value: "backend",  label: "Backend" },
        { value: "devops",   label: "DevOps" },
        { value: "qa",       label: "QA" },
        { value: "pm",       label: "PM" }
    ]

    actions: [
        TactileButton {
            visible: studyPlanVM.totalCount > 0
            text: qsTr("Start interview for track")
            iconRight: "arrow-right"
            implicitHeight: 40
            glow: true
            onClicked: {
                setupVM.direction = studyPlanVM.preferredDirection
                navVM.navigateToSetup()
            }
        }
    ]

    // Progress overview card
    DarkCard {
        visible: studyPlanVM.totalCount > 0
        Layout.fillWidth: true
        padding: 20

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 18

            ProgressRing {
                size: 52
                thickness: 5
                value: studyPlanVM.totalCount > 0 ? studyPlanVM.completedCount / studyPlanVM.totalCount : 0
                progressColor: Theme.emerald400
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: qsTr("Learning progress: %1 of %2 topics completed")
                            .arg(studyPlanVM.completedCount)
                            .arg(studyPlanVM.totalCount)
                        font.pixelSize: Typography.base
                        font.weight: Typography.semibold
                    }
                    MonoText {
                        text: studyPlanVM.progressPercent + "%"
                        color: Theme.emerald400
                        font.weight: Typography.semibold
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: Theme.zinc800

                    Rectangle {
                        width: parent.width * (studyPlanVM.progressPercent / 100.0)
                        height: parent.height
                        radius: 3
                        color: Theme.emerald500
                        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                }
            }
        }
    }

    // Add manual topic card
    DarkCard {
        Layout.fillWidth: true
        padding: 20

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Icon { name: "plus"; size: 16; color: Theme.blue400 }
                AppText {
                    Layout.fillWidth: true
                    text: qsTr("Add custom study topic")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                SelectBox {
                    id: manualTrackBox
                    Layout.preferredWidth: 130
                    model: page.trackOptions
                    currentIndex: 0
                }

                DarkTextField {
                    id: manualTitleField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Topic title (e.g., WebSockets & SignalR)")
                    onTextChanged: studyPlanVM.clearError()
                }

                DarkTextField {
                    id: manualUrlField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Optional link (https://...)")
                    onTextChanged: studyPlanVM.clearError()
                }

                TactileButton {
                    text: qsTr("Add")
                    iconLeft: "plus"
                    implicitHeight: 42
                    onClicked: {
                        const track = manualTrackBox.currentValue ? manualTrackBox.currentValue : "frontend"
                        if (studyPlanVM.addManualTopic(manualTitleField.text, manualUrlField.text, track)) {
                            manualTitleField.text = ""
                            manualUrlField.text = ""
                        }
                    }
                }
            }

            AlertBox {
                visible: studyPlanVM.errorMessage !== ""
                Layout.fillWidth: true
                tone: "error"
                text: studyPlanVM.errorMessage
            }
        }
    }

    // Empty state
    DarkCard {
        visible: studyPlanVM.totalCount === 0
        Layout.fillWidth: true
        padding: 36

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 52
                Layout.preferredHeight: 52
                radius: Theme.radiusLg
                color: Theme.alpha(Theme.blue500, 0.12)
                border.width: 1
                border.color: Theme.alpha(Theme.blue500, 0.25)
                Icon { anchors.centerIn: parent; name: "book-open"; size: 24; color: Theme.blue400 }
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Your study plan is empty")
                font.pixelSize: Typography.lg
                font.weight: Typography.bold
            }

            AppText {
                Layout.fillWidth: true
                Layout.maximumWidth: 520
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Run a skill analysis in the Preparation tab and click \"Add to study plan\" next to any recommended topic, or add a custom topic above.")
                color: Theme.zinc400
                font.pixelSize: Typography.sm
                lineHeight: Typography.leadingNormal
                wrapMode: Text.WordWrap
            }

            TactileButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 4
                text: qsTr("Go to Preparation")
                iconRight: "arrow-right"
                implicitHeight: 42
                glow: true
                onClicked: navVM.navigateToPreparation()
            }
        }
    }

    // Checklist items
    Repeater {
        model: studyPlanVM.items

        DarkCard {
            id: planCard
            required property var modelData
            Layout.fillWidth: true
            padding: 18
            strokeColor: modelData.completed ? Theme.alpha(Theme.emerald500, 0.35) : Theme.borderGlass

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    // Completion toggle button
                    AbstractButton {
                        id: checkBtn
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        hoverEnabled: true
                        onClicked: studyPlanVM.toggleCompleted(planCard.modelData.id)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        Accessible.name: planCard.modelData.completed ? qsTr("Mark incomplete") : qsTr("Mark completed")

                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: planCard.modelData.completed
                                ? Theme.alpha(Theme.emerald500, 0.18)
                                : (checkBtn.hovered ? Theme.zinc800 : Theme.zinc900)
                            border.width: 1
                            border.color: planCard.modelData.completed
                                ? Theme.alpha(Theme.emerald500, 0.5)
                                : Theme.borderStrong
                        }
                        contentItem: Icon {
                            anchors.centerIn: parent
                            name: planCard.modelData.completed ? "circle-check-big" : "circle-check"
                            size: 16
                            color: planCard.modelData.completed ? Theme.emerald400 : Theme.zinc500
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        AppText {
                            Layout.fillWidth: true
                            text: planCard.modelData.title
                            font.pixelSize: Typography.base
                            font.weight: Typography.semibold
                            color: planCard.modelData.completed ? Theme.zinc400 : Theme.textPrimary
                            font.strikeout: planCard.modelData.completed
                            wrapMode: Text.WordWrap
                        }

                        RowLayout {
                            spacing: 6
                            Badge {
                                tone: "blue"
                                text: planCard.modelData.directionTitle || planCard.modelData.direction
                                fontSize: Typography.tiny
                            }
                            Badge {
                                visible: (planCard.modelData.category || "") !== ""
                                tone: "neutral"
                                text: planCard.modelData.category || ""
                                fontSize: Typography.tiny
                            }
                            Badge {
                                visible: !planCard.modelData.isManual
                                tone: planCard.modelData.priority === "high" ? "rose"
                                    : (planCard.modelData.priority === "medium" ? "amber" : "blue")
                                text: planCard.modelData.priorityText || ""
                                fontSize: Typography.tiny
                            }
                        }
                    }

                    TactileButton {
                        variant: "ghost"
                        text: qsTr("Interview")
                        iconRight: "arrow-right"
                        implicitHeight: 34
                        onClicked: {
                            setupVM.direction = planCard.modelData.direction
                            navVM.navigateToSetup()
                        }
                    }

                    AbstractButton {
                        id: removeBtn
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        hoverEnabled: true
                        onClicked: studyPlanVM.removeItem(planCard.modelData.id)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        Accessible.name: qsTr("Remove topic")

                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: removeBtn.hovered ? Theme.alpha(Theme.red500, 0.16) : "transparent"
                        }
                        contentItem: Icon {
                            anchors.centerIn: parent
                            name: "trash-2"
                            size: 15
                            color: removeBtn.hovered ? Theme.red400 : Theme.zinc500
                        }
                    }
                }

                // Materials list
                ColumnLayout {
                    visible: planCard.modelData.materials && planCard.modelData.materials.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 44
                    spacing: 6

                    Repeater {
                        model: planCard.modelData.materials
                        ResourceLinkRow {
                            id: linkBtn
                            required property var modelData
                            Layout.fillWidth: true
                            title: linkBtn.modelData.title
                            url: linkBtn.modelData.url
                        }
                    }
                }
            }
        }
    }
}
