pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Flashcard practice screen: filter deck by track, topic, and level,
// flip cards to inspect reference answers, mark Known / Review again,
// and retry difficult cards at the end of the session.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    title: I18n.t("Тренування питань", "Practice")
    subtitle: trainingVM.sessionActive
        ? (trainingVM.sessionCompleted
            ? I18n.t("Підсумок сесії та повторення складних карток.", "Review your session summary and repeat difficult cards.")
            : I18n.t("Прочитайте питання, відкрийте еталонну відповідь і оцініть себе.", "Read the question, reveal the reference answer, and rate your recall."))
        : I18n.t("Оберіть напрям, тему та складність для тренування за картками.", "Choose a track, topic, and difficulty to practice with flashcards.")
    badgeText: ""

    readonly property var directionMeta: ({
        "frontend": { icon: "code-xml", title: "Frontend", desc: qsTr("HTML/CSS, JS/TS, React, Next.js, State") },
        "backend":  { icon: "server", title: "Backend", desc: qsTr("C#, ASP.NET Core, SQL, EF Core, Async") },
        "devops":   { icon: "cloud-cog", title: "DevOps", desc: qsTr("Linux, Docker, Kubernetes, CI/CD, Nginx") },
        "qa":       { icon: "circle-check", title: "QA", desc: qsTr("Test design, Bug reports, API, Playwright, SQL") },
        "pm":       { icon: "briefcase", title: "PM", desc: qsTr("Scrum/Kanban, Stories, Planning, Risks, Metrics") }
    })

    readonly property var levels: [
        { id: "all",    title: I18n.t("Усі рівні", "All levels"), subtitle: I18n.t("Повний мікс: Junior, Middle та Senior", "Full mix across Junior, Middle & Senior") },
        { id: "junior", title: "Junior",                          subtitle: I18n.t("Базові принципи, синтаксис та API", "Core fundamentals, syntax & APIs") },
        { id: "middle", title: "Middle",                          subtitle: I18n.t("Практична розробка, патерни та деталі", "Practical development, patterns & internals") },
        { id: "senior", title: "Senior",                          subtitle: I18n.t("Архітектура, edge cases та trade-offs", "Architecture, edge cases & trade-offs") }
    ]

    function metaForDirection(dirId) {
        return directionMeta[dirId] !== undefined ? directionMeta[dirId] : { icon: "code-xml", title: dirId, desc: "" }
    }

    function labelForLevel(lvlId) {
        for (let i = 0; i < levels.length; ++i) {
            if (levels[i].id === lvlId)
                return levels[i].title
        }
        return lvlId
    }

    actions: [
        TactileButton {
            visible: trainingVM.sessionActive
            variant: "secondary"
            text: qsTr("Change deck")
            iconLeft: "rotate-ccw"
            implicitHeight: 40
            onClicked: trainingVM.exitSession()
        }
    ]

    component SectionLabel: MonoText {
        Layout.fillWidth: true
        caps: true
        font.weight: Typography.semibold
    }

    // ------------------------------------------------------------------
    // STATE 1: Deck Filter & Launch
    // ------------------------------------------------------------------
    RowLayout {
        visible: !trainingVM.sessionActive
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 24

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: filterCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ThemedScrollBar {
                visible: filterCol.implicitHeight > parent.height
            }

            ColumnLayout {
                id: filterCol
                width: parent.width - 14
                spacing: 0

                SectionLabel { text: qsTr("1. Choose track") }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    columns: width >= 540 ? 2 : 1
                    columnSpacing: 14
                    rowSpacing: 14

                    Repeater {
                        model: trainingVM.directions
                        SelectCard {
                            id: dirCard
                            required property string modelData
                            readonly property var meta: page.metaForDirection(modelData)

                            Layout.fillWidth: true
                            selected: trainingVM.direction === modelData
                            onClicked: trainingVM.direction = modelData

                            contentItem: RowLayout {
                                spacing: 14
                                Rectangle {
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    radius: Theme.radiusMd
                                    color: dirCard.selected ? Theme.primary : Theme.zinc800
                                    Icon {
                                        anchors.centerIn: parent
                                        name: dirCard.meta.icon
                                        size: 18
                                        color: dirCard.selected ? Theme.textOnAccent : Theme.zinc300
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    AppText {
                                        Layout.fillWidth: true
                                        text: dirCard.meta.title
                                        font.weight: Typography.semibold
                                        color: dirCard.selected ? Theme.textOnAccent : Theme.zinc200
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: dirCard.meta.desc
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.xs
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }
                    }
                }

                SectionLabel { Layout.topMargin: 24; text: qsTr("2. Topic (optional)") }

                SelectBox {
                    id: topicBox
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    model: trainingVM.availableTopics

                    function syncIndex() {
                        const idx = indexOfValue(trainingVM.topicId)
                        currentIndex = idx >= 0 ? idx : 0
                    }

                    Component.onCompleted: syncIndex()
                    onModelChanged: Qt.callLater(syncIndex)
                    Connections {
                        target: trainingVM
                        function onFilterChanged() { topicBox.syncIndex() }
                    }
                    onActivated: {
                        if (currentValue !== undefined)
                            trainingVM.topicId = currentValue
                    }
                }

                SectionLabel { Layout.topMargin: 24; text: qsTr("3. Difficulty level") }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    columns: width >= 540 ? 2 : 1
                    columnSpacing: 14
                    rowSpacing: 12

                    Repeater {
                        model: page.levels
                        SelectCard {
                            id: lvlCard
                            required property var modelData

                            Layout.fillWidth: true
                            selected: trainingVM.level === modelData.id
                            onClicked: trainingVM.level = modelData.id

                            contentItem: ColumnLayout {
                                spacing: 4
                                AppText {
                                    text: lvlCard.modelData.title
                                    font.weight: Typography.semibold
                                    color: lvlCard.selected ? Theme.blue300 : Theme.zinc200
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: lvlCard.modelData.subtitle
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.xs
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }

                Item { implicitHeight: 16 }
            }
        }

        // Right summary card
        DarkCard {
            Layout.preferredWidth: 320
            Layout.alignment: Qt.AlignTop
            padding: 24
            fillColor: Theme.alpha(Theme.zinc900, 0.7)

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                MonoText {
                    caps: true
                    text: qsTr("Deck overview")
                    font.weight: Typography.semibold
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 16
                    AppText { Layout.fillWidth: true; text: qsTr("Track"); color: Theme.zinc400 }
                    AppText { text: page.metaForDirection(trainingVM.direction).title; font.weight: Typography.semibold }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    AppText { Layout.fillWidth: true; text: qsTr("Level"); color: Theme.zinc400 }
                    AppText { text: page.labelForLevel(trainingVM.level); font.weight: Typography.semibold }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    AppText { Layout.fillWidth: true; text: qsTr("Cards in deck"); color: Theme.zinc400 }
                    MonoText {
                        text: trainingVM.deckTotalCount
                        color: Theme.textPrimary
                        font.weight: Typography.semibold
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 18
                    Layout.bottomMargin: 18
                    implicitHeight: 1
                    color: Theme.borderFaint
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    ProgressRing {
                        size: 48
                        thickness: 5
                        value: trainingVM.deckTotalCount > 0 ? trainingVM.deckKnownCount / trainingVM.deckTotalCount : 0
                        progressColor: Theme.emerald400
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        AppText {
                            text: qsTr("Known: %1 / %2").arg(trainingVM.deckKnownCount).arg(trainingVM.deckTotalCount)
                            font.weight: Typography.semibold
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: qsTr("Progress persists locally between app restarts.")
                            color: Theme.textMuted
                            font.pixelSize: Typography.xs
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                TactileButton {
                    Layout.fillWidth: true
                    Layout.topMargin: 22
                    text: trainingVM.deckTotalCount > 0
                        ? qsTr("Start session (%1 cards)").arg(trainingVM.deckTotalCount)
                        : qsTr("No matching cards")
                    iconRight: "arrow-right"
                    implicitHeight: 44
                    glow: trainingVM.deckTotalCount > 0
                    enabled: trainingVM.deckTotalCount > 0
                    onClicked: trainingVM.startSession()
                }

                TactileButton {
                    visible: trainingVM.deckKnownCount > 0
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    variant: "ghost"
                    text: qsTr("Reset known status")
                    iconLeft: "rotate-ccw"
                    implicitHeight: 38
                    onClicked: trainingVM.resetKnownForCurrentDeck()
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // STATE 2: Active Flashcard Session
    // ------------------------------------------------------------------
    Flickable {
        visible: trainingVM.sessionActive && !trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: cardSessionCol.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ThemedScrollBar {
            visible: cardSessionCol.implicitHeight > parent.height
        }

        ColumnLayout {
            id: cardSessionCol
            width: Math.min(parent.width - 14, 820)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 16

            // Progress bar row
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                MonoText {
                    text: qsTr("Card %1 of %2").arg(trainingVM.currentIndex + 1).arg(Math.max(1, trainingVM.totalCount))
                    color: Theme.textPrimary
                    font.weight: Typography.semibold
                }
                Item { Layout.fillWidth: true }
                Badge {
                    visible: trainingVM.currentCard.directionTitle !== undefined
                    tone: "blue"
                    text: trainingVM.currentCard.directionTitle || ""
                }
                Badge {
                    visible: trainingVM.currentCard.levelTitle !== undefined
                    tone: "neutral"
                    text: trainingVM.currentCard.levelTitle || ""
                }
                Badge {
                    visible: trainingVM.currentCard.isKnown === true
                    tone: "emerald"
                    iconName: "circle-check"
                    text: qsTr("Known")
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 6
                radius: 3
                color: Theme.zinc800

                Rectangle {
                    width: trainingVM.totalCount > 0
                        ? parent.width * ((trainingVM.currentIndex + 1) / trainingVM.totalCount)
                        : 0
                    height: parent.height
                    radius: 3
                    color: Theme.blue500
                    Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                }
            }

            // Flashcard Body
            DarkCard {
                Layout.fillWidth: true
                padding: 28
                fillColor: Theme.alpha(Theme.zinc900, 0.78)

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 16

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        MonoText {
                            caps: true
                            text: qsTr("Question")
                            color: Theme.blue400
                            font.weight: Typography.semibold
                        }
                        AppText {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: trainingVM.currentCard.topicTitle || ""
                            color: Theme.textMuted
                            font.pixelSize: Typography.xs
                            elide: Text.ElideRight
                        }
                    }

                    AppText {
                        Layout.fillWidth: true
                        text: trainingVM.currentCard.question || ""
                        font.pixelSize: Typography.xl
                        font.weight: Typography.semibold
                        lineHeight: Typography.leadingRelaxed
                        wrapMode: Text.WordWrap
                    }

                    // Reference answer (revealed side)
                    ColumnLayout {
                        visible: trainingVM.answerRevealed
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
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
                            text: trainingVM.currentCard.answer || ""
                            color: Theme.zinc200
                            font.pixelSize: Typography.base
                            lineHeight: Typography.leadingRelaxed
                            wrapMode: Text.WordWrap
                        }

                        ResourceLinkRow {
                            visible: (trainingVM.currentCard.resourceUrl || "") !== ""
                            Layout.fillWidth: true
                            title: trainingVM.currentCard.resourceTitle || trainingVM.currentCard.resourceUrl || ""
                            url: trainingVM.currentCard.resourceUrl || ""
                        }
                    }
                }
            }

            // Action bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                TactileButton {
                    variant: "secondary"
                    text: qsTr("Previous")
                    iconLeft: "rotate-ccw"
                    implicitHeight: 44
                    enabled: trainingVM.canGoBack
                    onClicked: trainingVM.previousCard()
                }

                TactileButton {
                    visible: !trainingVM.answerRevealed
                    Layout.fillWidth: true
                    text: qsTr("Show answer")
                    iconRight: "chevron-right"
                    implicitHeight: 44
                    glow: true
                    onClicked: trainingVM.revealAnswer()
                }

                TactileButton {
                    visible: trainingVM.answerRevealed
                    Layout.fillWidth: true
                    variant: "secondary"
                    text: qsTr("Needs review")
                    iconLeft: "refresh-cw"
                    implicitHeight: 44
                    onClicked: trainingVM.markForReview()
                }

                TactileButton {
                    visible: trainingVM.answerRevealed
                    Layout.fillWidth: true
                    variant: "success"
                    text: qsTr("I know this")
                    iconLeft: "circle-check"
                    implicitHeight: 44
                    glow: true
                    onClicked: trainingVM.markKnown()
                }
            }

            // The user's notes to this question and to its topic
            NoteEditor {
                Layout.fillWidth: true
                kind: "question"
                itemId: trainingVM.currentCard.id || ""
            }
            NoteEditor {
                Layout.fillWidth: true
                kind: "topic"
                itemId: trainingVM.currentCard.topicId || ""
            }

            Item { implicitHeight: 16 }
        }
    }

    // ------------------------------------------------------------------
    // STATE 3: Session Summary & Study Materials for Missed Questions
    // ------------------------------------------------------------------
    Flickable {
        visible: trainingVM.sessionActive && trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: summaryCol.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ThemedScrollBar {
            visible: summaryCol.implicitHeight > parent.height
        }

        ColumnLayout {
            id: summaryCol
            width: Math.min(parent.width - 14, 760)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 20

            DarkCard {
                Layout.fillWidth: true
                padding: 28
                fillColor: Theme.alpha(Theme.zinc900, 0.85)

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 18

                    RowLayout {
                        spacing: 12
                        Rectangle {
                            Layout.preferredWidth: 44
                            Layout.preferredHeight: 44
                            radius: Theme.radiusMd
                            color: Theme.alpha(Theme.emerald500, 0.14)
                            border.width: 1
                            border.color: Theme.alpha(Theme.emerald500, 0.3)
                            Icon { anchors.centerIn: parent; name: "circle-check-big"; size: 22; color: Theme.emerald400 }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            AppText {
                                text: qsTr("Session complete")
                                font.pixelSize: Typography.xl
                                font.weight: Typography.bold
                            }
                            AppText {
                                text: qsTr("Reviewed %1 cards in %2").arg(trainingVM.totalCount).arg(page.metaForDirection(trainingVM.direction).title)
                                color: Theme.zinc400
                                font.pixelSize: Typography.xs
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 74
                            radius: Theme.radiusMd
                            color: Theme.alpha(Theme.emerald500, 0.1)
                            border.width: 1
                            border.color: Theme.alpha(Theme.emerald500, 0.25)

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                AppText {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: trainingVM.knownInSessionCount
                                    color: Theme.emerald400
                                    font.pixelSize: Typography.xl2
                                    font.weight: Typography.bold
                                }
                                AppText {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Known")
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 74
                            radius: Theme.radiusMd
                            color: Theme.alpha(Theme.amber500, 0.1)
                            border.width: 1
                            border.color: Theme.alpha(Theme.amber500, 0.25)

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                AppText {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: trainingVM.reviewInSessionCount
                                    color: Theme.amber400
                                    font.pixelSize: Typography.xl2
                                    font.weight: Typography.bold
                                }
                                AppText {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("To repeat")
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                }
                            }
                        }
                    }

                    TactileButton {
                        visible: trainingVM.hardCardsCount > 0
                        Layout.fillWidth: true
                        text: qsTr("Review hard cards only (%1)").arg(trainingVM.hardCardsCount)
                        iconLeft: "refresh-cw"
                        implicitHeight: 44
                        glow: true
                        onClicked: trainingVM.retryHardCards()
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        TactileButton {
                            Layout.fillWidth: true
                            variant: "secondary"
                            text: qsTr("Repeat full deck")
                            iconLeft: "rotate-ccw"
                            implicitHeight: 42
                            onClicked: trainingVM.startSession()
                        }
                        TactileButton {
                            Layout.fillWidth: true
                            variant: "ghost"
                            text: qsTr("Back to filters")
                            implicitHeight: 42
                            onClicked: trainingVM.exitSession()
                        }
                    }
                }
            }

            // Materials for missed / hard questions
            DarkCard {
                visible: trainingVM.reviewMaterials.length > 0
                Layout.fillWidth: true
                padding: 24

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Icon { name: "book-open"; size: 18; color: Theme.amber400 }
                        AppText {
                            Layout.fillWidth: true
                            text: qsTr("Study materials for questions to review")
                            font.pixelSize: Typography.base
                            font.weight: Typography.bold
                        }
                        Badge {
                            tone: "amber"
                            text: qsTr("%1 resources").arg(trainingVM.reviewMaterials.length)
                        }
                    }

                    Repeater {
                        model: trainingVM.reviewMaterials

                        Rectangle {
                            id: reviewMatCard
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: reviewMatCol.implicitHeight + 24
                            radius: Theme.radiusMd
                            color: Theme.alpha(Theme.zinc950, 0.6)
                            border.width: 1
                            border.color: Theme.borderGlass

                            ColumnLayout {
                                id: reviewMatCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 8

                                MonoText {
                                    Layout.fillWidth: true
                                    caps: true
                                    text: reviewMatCard.modelData.topicTitle || ""
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.micro
                                    elide: Text.ElideRight
                                }

                                AppText {
                                    Layout.fillWidth: true
                                    text: reviewMatCard.modelData.questionsSummary || ""
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                    lineHeight: Typography.leadingNormal
                                    wrapMode: Text.WordWrap
                                }

                                ResourceLinkRow {
                                    Layout.fillWidth: true
                                    title: reviewMatCard.modelData.title || ""
                                    url: reviewMatCard.modelData.url || ""
                                }
                            }
                        }
                    }
                }
            }

            Item { implicitHeight: 16 }
        }
    }
}
