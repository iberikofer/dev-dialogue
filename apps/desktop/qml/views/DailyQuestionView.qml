pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Daily Question screen: one deterministic technical question per local calendar day,
// free-form answer input, reference answer + authoritative documentation link,
// self-assessment once per day, and consecutive day streak tracking.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: qsTr("Daily question")
    subtitle: qsTr("Answer one curated question each day to maintain your learning streak.")
    badgeText: dailyVM.todayDateText

    onActiveChanged: {
        if (active)
            dailyVM.refreshForToday()
    }

    // Streak & activity tiles
    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Current streak")
            description: qsTr("Consecutive calendar days")
            iconName: "trending-up"
            iconColor: dailyVM.streakCount > 0 ? Theme.emerald400 : Theme.zinc400
            valueColor: dailyVM.streakCount > 0 ? Theme.emerald400 : Theme.textPrimary
            value: dailyVM.streakCount
            valueSuffix: qsTr("days")
        }

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Best streak")
            description: qsTr("Personal record")
            iconName: "trophy"
            iconColor: Theme.amber400
            value: dailyVM.bestStreak
            valueSuffix: qsTr("days")
        }

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("Total answered")
            description: qsTr("Days completed overall")
            iconName: "circle-check-big"
            iconColor: Theme.blue400
            value: dailyVM.totalAnsweredDays
        }
    }

    // Main daily question card
    DarkCard {
        Layout.fillWidth: true
        padding: 28
        fillColor: Theme.alpha(Theme.zinc900, 0.78)
        strokeColor: dailyVM.hasAnsweredToday ? Theme.alpha(Theme.emerald500, 0.35) : Theme.borderGlass

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Badge {
                    tone: "blue"
                    text: dailyVM.card.directionTitle || ""
                }
                Badge {
                    tone: "neutral"
                    text: dailyVM.card.levelTitle || ""
                }
                AppText {
                    Layout.fillWidth: true
                    text: dailyVM.card.topicTitle || ""
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    elide: Text.ElideRight
                }
                Badge {
                    tone: dailyVM.hasAnsweredToday ? "emerald" : "amber"
                    dot: true
                    text: dailyVM.hasAnsweredToday ? qsTr("Completed today") : qsTr("Today's challenge")
                }
            }

            AppText {
                Layout.fillWidth: true
                text: dailyVM.card.question || ""
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
                lineHeight: Typography.leadingRelaxed
                wrapMode: Text.WordWrap
            }

            // Answer input area
            ColumnLayout {
                visible: !dailyVM.hasAnsweredToday || dailyVM.userAnswerText !== ""
                Layout.fillWidth: true
                spacing: 8

                MonoText {
                    caps: true
                    text: qsTr("Your answer")
                    color: Theme.zinc400
                    font.weight: Typography.semibold
                }

                DarkTextArea {
                    id: answerInput
                    Layout.fillWidth: true
                    Layout.preferredHeight: 110
                    enabled: !dailyVM.answerRevealed && !dailyVM.hasAnsweredToday
                    placeholderText: qsTr("Write your answer here before checking the reference explanation (optional)...")
                    Component.onCompleted: text = dailyVM.userAnswerText
                    onTextChanged: dailyVM.userAnswerText = text
                    Connections {
                        target: dailyVM
                        function onUserAnswerTextChanged() {
                            if (answerInput.text !== dailyVM.userAnswerText)
                                answerInput.text = dailyVM.userAnswerText
                        }
                    }
                }
            }

            TactileButton {
                visible: !dailyVM.answerRevealed && !dailyVM.hasAnsweredToday
                Layout.fillWidth: true
                text: qsTr("Submit & reveal answer")
                iconRight: "arrow-right"
                implicitHeight: 44
                glow: true
                onClicked: dailyVM.submitAnswerAndReveal()
            }

            // Revealed Answer + Study Link + Daily Verdict
            ColumnLayout {
                visible: dailyVM.answerRevealed || dailyVM.hasAnsweredToday
                Layout.fillWidth: true
                spacing: 14

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.borderGlass
                }

                MonoText {
                    caps: true
                    text: qsTr("Reference answer")
                    color: Theme.emerald400
                    font.weight: Typography.semibold
                }

                AppText {
                    Layout.fillWidth: true
                    text: dailyVM.card.answer || ""
                    color: Theme.zinc200
                    font.pixelSize: Typography.base
                    lineHeight: Typography.leadingRelaxed
                    wrapMode: Text.WordWrap
                }

                // Study material card (always available after answering)
                ColumnLayout {
                    visible: (dailyVM.card.resourceUrl || "") !== ""
                    Layout.fillWidth: true
                    spacing: 6

                    MonoText {
                        caps: true
                        text: qsTr("Learn more in documentation")
                        color: Theme.blue400
                        font.weight: Typography.semibold
                    }

                    ResourceLinkRow {
                        Layout.fillWidth: true
                        cardRadius: Theme.radiusMd
                        title: dailyVM.card.resourceTitle || dailyVM.card.resourceUrl || ""
                        url: dailyVM.card.resourceUrl || ""
                    }
                }

                // The user's note to this question
                NoteEditor {
                    visible: (dailyVM.card.id || "") !== ""
                    Layout.fillWidth: true
                    kind: "question"
                    itemId: dailyVM.card.id || ""
                }

                // Self-assessment buttons (once per day)
                ColumnLayout {
                    visible: !dailyVM.hasAnsweredToday
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    spacing: 10

                    AppText {
                        text: qsTr("Record today's result (once per day):")
                        color: Theme.zinc300
                        font.pixelSize: Typography.sm
                        font.weight: Typography.medium
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        TactileButton {
                            Layout.fillWidth: true
                            variant: "success"
                            text: qsTr("I knew it")
                            iconLeft: "circle-check"
                            implicitHeight: 44
                            glow: true
                            onClicked: dailyVM.markTodayResult(true)
                        }
                        TactileButton {
                            Layout.fillWidth: true
                            variant: "secondary"
                            text: qsTr("Didn't know")
                            iconLeft: "book-open"
                            implicitHeight: 44
                            onClicked: dailyVM.markTodayResult(false)
                        }
                    }
                }

                // Completed banner
                AlertBox {
                    visible: dailyVM.hasAnsweredToday
                    Layout.fillWidth: true
                    tone: "success"
                    text: qsTr("You have completed today's question. Come back tomorrow to grow your streak!")
                }
            }
        }
    }
}
