pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Minimalistic, high-signal interview report:
// Hero verdict & pacing overview, side-by-side strengths/gaps,
// per-question timing + criteria breakdown, and targeted study links.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    onActiveChanged: if (active) reportVM.load(navVM.activeInterviewId)
    Connections {
        target: backendVM
        function onStatusChanged() {
            if (backendVM.isOffline && reportVM.loading)
                reportVM.load(navVM.activeInterviewId)
            else if (!backendVM.isOffline && page.active && page.failed)
                reportVM.load(navVM.activeInterviewId)
        }
    }

    readonly property bool ready: !reportVM.loading && reportVM.hasReport
    readonly property bool failed: !reportVM.loading && reportVM.errorMessage !== ""

    function trackName(direction) {
        switch (direction) {
        case "frontend": return "Frontend"
        case "backend": return "Backend"
        case "devops": return "DevOps"
        case "qa": return qsTr("Quality Assurance")
        case "pm": return qsTr("Project Management")
        default: return ""
        }
    }

    function formatSeconds(sec) {
        if (sec <= 0) return "—"
        if (sec < 60) return sec + I18n.t(" с", "s")
        const m = Math.floor(sec / 60)
        const r = sec % 60
        return r === 0 ? (m + I18n.t(" хв", "m")) : (m + I18n.t(" хв ", "m ") + r + I18n.t(" с", "s"))
    }

    readonly property string context: {
        const parts = [trackName(reportVM.direction),
                       reportVM.level.charAt(0).toUpperCase() + reportVM.level.slice(1),
                       reportVM.adaptiveMode ? I18n.t("Адаптивний режим", "Adaptive mode") : "",
                       reportVM.dateText]
        return parts.filter(part => part !== "").join("  ·  ")
    }

    title: I18n.t("Звіт про співбесіду", "Interview report")
    subtitle: ready ? (context !== "" ? context : I18n.t("Підсумок відповідей і темпу співбесіди.", "AI performance summary & pacing overview."))
                    : failed ? I18n.t("Звіт зараз недоступний.", "The report is not available right now.")
                    : I18n.t("Аналізуємо відповіді й готуємо звіт…", "Analyzing answers and preparing the report…")
    badgeText: ""
    scrollable: true

    actions: [
        Badge {
            visible: page.ready && reportVM.syncStatus !== ""
            Layout.alignment: Qt.AlignVCenter
            tone: reportVM.syncStatus === "synced" ? "emerald"
                : (reportVM.syncStatus === "failed" ? "red"
                    : (reportVM.syncStatus === "not_eligible" ? "neutral" : "amber"))
            text: reportVM.syncStatus === "synced"
                ? I18n.t("Синхронізовано з хмарою", "Synced to cloud")
                : (reportVM.syncStatus === "failed"
                    ? I18n.t("Помилка синхронізації", "Sync failed")
                    : (reportVM.syncStatus === "not_eligible"
                        ? I18n.t("Не синхронізується", "Not eligible")
                        : I18n.t("Очікує синхронізації", "Pending sync")))
        },
        TactileButton {
            visible: page.ready && (reportVM.syncStatus === "pending" || reportVM.syncStatus === "failed")
            variant: "secondary"
            text: cloudSyncVM.syncing
                ? I18n.t("Синхронізація...", "Syncing...")
                : I18n.t("Синхронізувати", "Sync")
            iconLeft: "refresh-cw"
            implicitHeight: 40
            enabled: !cloudSyncVM.syncing
            onClicked: reportVM.syncNow()
        },
        TactileButton {
            visible: page.ready
            variant: "secondary"
            text: I18n.t("Експорт PDF", "Export PDF")
            iconLeft: "book-open"
            implicitHeight: 40
            onClicked: reportVM.exportPdf()
        },
        TactileButton {
            variant: "secondary"
            text: I18n.t("На головну", "Back to Home")
            iconLeft: "layout-dashboard"
            implicitHeight: 40
            onClicked: navVM.navigateToDashboard()
        },
        TactileButton {
            text: I18n.t("Нова співбесіда", "New interview")
            iconLeft: "rotate-ccw"
            implicitHeight: 40
            glow: true
            onClicked: navVM.navigateToSetup()
        }
    ]

    // ------------------------------------------------------------ Loading
    Item {
        visible: !page.ready && !page.failed
        Layout.fillWidth: true
        implicitHeight: 360
        Spinner {
            anchors.centerIn: parent
            size: 28
            color: Theme.blue400
        }
    }

    // -------------------------------------------------------------- Error
    ColumnLayout {
        visible: page.failed
        Layout.fillWidth: true
        Layout.topMargin: 96
        spacing: 14

        Icon {
            Layout.alignment: Qt.AlignHCenter
            name: "circle-alert"
            size: 32
            color: Theme.amber400
        }
        AppText {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: 460
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: reportVM.errorMessage
            color: Theme.zinc300
        }
        TactileButton {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 6
            variant: "secondary"
            text: backendVM.isChecking ? I18n.t("Перевіряємо…", "Checking...") : I18n.t("Спробувати ще", "Try again")
            iconLeft: "refresh-cw"
            iconSize: 14
            implicitHeight: 36
            enabled: !backendVM.isChecking
            onClicked: backendVM.isOffline ? backendVM.checkHealth() : reportVM.load(navVM.activeInterviewId)
        }
    }

    // -------------------------------------------------------------- Content
    // At most 1080 px wide and centred, so a wide window has equal space on both sides.
    ColumnLayout {
        visible: page.ready
        Layout.fillWidth: true
        Layout.maximumWidth: 1080
        Layout.alignment: Qt.AlignHCenter
        spacing: 18

        AlertBox {
            visible: reportVM.isUnsyncedDraft
            Layout.fillWidth: true
            tone: "warning"
            text: I18n.t("Чернетка не синхронізована із сервером (оцінка з'явиться після відправки)",
                         "Draft not synced with the server (score will appear after submission)")
        }

        AlertBox {
            visible: !reportVM.isUnsyncedDraft
                     && (reportVM.syncStatus === "failed" || reportVM.syncStatus === "pending" || reportVM.syncStatus === "not_eligible")
                     && reportVM.syncError !== ""
            Layout.fillWidth: true
            tone: reportVM.syncStatus === "failed" ? "error" : "warning"
            text: reportVM.syncStatus === "not_eligible"
                ? reportVM.syncError
                : I18n.t("Помилка синхронізації з хмарою: %1", "Cloud sync error: %1").arg(reportVM.syncError)
        }

        // 1. Minimalistic Hero Overview Card
        DarkCard {
            Layout.fillWidth: true
            padding: 24
            fillColor: Theme.alpha(Theme.zinc900, 0.72)

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 28

                ScoreGauge {
                    id: gauge
                    visible: !reportVM.isUnsyncedDraft
                    Layout.alignment: Qt.AlignVCenter
                    score: reportVM.score
                    suffix: qsTr("/ 100")
                    Connections {
                        target: page
                        function onReadyChanged() { if (page.ready) gauge.restart() }
                    }
                }

                Rectangle {
                    visible: reportVM.isUnsyncedDraft
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 112
                    implicitHeight: 112
                    radius: 56
                    color: Theme.alpha(Theme.amber500, 0.08)
                    border.width: 2
                    border.color: Theme.alpha(Theme.amber400, 0.45)

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 2
                        MonoText {
                            Layout.alignment: Qt.AlignHCenter
                            text: "—"
                            font.pixelSize: 28
                            font.weight: Typography.bold
                            color: Theme.amber400
                        }
                        MonoText {
                            Layout.alignment: Qt.AlignHCenter
                            caps: true
                            text: I18n.t("Чернетка", "Draft")
                            font.pixelSize: Typography.tiny
                            color: Theme.amber300
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Repeater {
                            model: [
                                { label: I18n.t("Питань", "Questions"), value: String(reportVM.questionScores.length) },
                                { label: I18n.t("Середня відповідь", "Avg response"), value: page.formatSeconds(reportVM.averageResponseSeconds) },
                                { label: I18n.t("Тривалість", "Session time"), value: page.formatSeconds(reportVM.totalDurationSeconds) }
                            ]
                            Rectangle {
                                id: statPill
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: Theme.radiusMd
                                color: Theme.alpha(Theme.zinc950, 0.65)
                                border.width: 1
                                border.color: Theme.borderGlass

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 2

                                    MonoText {
                                        caps: true
                                        text: statPill.modelData.label
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.tiny
                                    }
                                    MonoText {
                                        text: statPill.modelData.value
                                        color: Theme.zinc100
                                        font.pixelSize: Typography.base
                                        font.weight: Typography.bold
                                    }
                                }
                            }
                        }
                    }

                    AppText {
                        Layout.fillWidth: true
                        text: reportVM.summary
                        color: Theme.zinc200
                        lineHeight: Typography.leadingRelaxed
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {
                        visible: reportVM.timingAnalysis !== ""
                        Layout.fillWidth: true
                        spacing: 8

                        Icon {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 2
                            name: "clock"
                            size: 14
                            color: Theme.blue400
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: reportVM.timingAnalysis
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                            lineHeight: Typography.leadingNormal
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // 2. Side-by-side Strengths & Gaps
        component VerdictCard: DarkCard {
            id: verdict
            property string heading
            property string iconName
            property color tone
            property color toneText
            property var items: []

            visible: items.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            padding: 20
            fillColor: Qt.tint(Theme.zinc950, Theme.alpha(tone, 0.05))
            strokeColor: Theme.alpha(tone, 0.22)

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                RowLayout {
                    spacing: 8
                    Icon { name: verdict.iconName; size: 16; color: verdict.toneText }
                    AppText {
                        text: verdict.heading
                        color: verdict.toneText
                        font.weight: Typography.bold
                    }
                }

                Repeater {
                    model: verdict.items
                    RowLayout {
                        id: point
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 10
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 7
                            implicitWidth: 5
                            implicitHeight: 5
                            radius: 3
                            color: verdict.toneText
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: point.modelData
                            color: Theme.zinc300
                            font.pixelSize: Typography.sm
                            lineHeight: Typography.leadingSnug
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        RowLayout {
            visible: reportVM.strengths.length > 0 || reportVM.weaknesses.length > 0
            Layout.fillWidth: true
            spacing: 16

            VerdictCard {
                heading: I18n.t("Сильні сторони", "Strengths")
                iconName: "circle-check"
                tone: Theme.emerald500
                toneText: Theme.emerald400
                items: reportVM.strengths
            }
            VerdictCard {
                heading: I18n.t("Що покращити", "Areas to improve")
                iconName: "triangle-alert"
                tone: Theme.amber500
                toneText: Theme.amber400
                items: reportVM.weaknesses
            }
        }

        // 3. Per-question Breakdown
        DarkCard {
            visible: reportVM.questionScores.length > 0
            Layout.fillWidth: true
            padding: 22

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Розбір питань", "Question breakdown")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    MonoText {
                        text: I18n.t("Оцінено: %1", "%1 evaluated").arg(reportVM.questionScores.length)
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                    }
                }

                Repeater {
                    model: reportVM.questionScores
                    Rectangle {
                        id: question
                        required property int index
                        required property var modelData
                        // A long answer is folded to three lines until the candidate opens it.
                        property bool answerOpen: false
                        Layout.fillWidth: true
                        implicitHeight: questionColumn.implicitHeight + 28
                        radius: Theme.radiusMd
                        color: Theme.alpha(Theme.zinc950, 0.55)
                        border.width: 1
                        border.color: Theme.borderGlass

                        ColumnLayout {
                            id: questionColumn
                            x: 16
                            y: 14
                            width: parent.width - 32
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                AppText {
                                    Layout.fillWidth: true
                                    text: (question.index + 1) + ". " + question.modelData.question
                                    font.weight: Typography.semibold
                                    wrapMode: Text.WordWrap
                                }

                                Rectangle {
                                    visible: question.modelData.responseSeconds > 0
                                    implicitWidth: timeRow.implicitWidth + 16
                                    implicitHeight: 24
                                    radius: 6
                                    color: Theme.backgroundCard
                                    border.width: 1
                                    border.color: Theme.borderSubtle

                                    RowLayout {
                                        id: timeRow
                                        anchors.centerIn: parent
                                        spacing: 4
                                        Icon { name: "clock"; size: 11; color: Theme.zinc400 }
                                        MonoText {
                                            text: page.formatSeconds(question.modelData.responseSeconds)
                                            color: Theme.zinc300
                                            font.pixelSize: Typography.tiny
                                        }
                                    }
                                }

                                MonoText {
                                    text: question.modelData.score + "/100"
                                    color: Theme.scoreColor(question.modelData.score)
                                    font.pixelSize: Typography.sm
                                    font.weight: Typography.bold
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 3
                                radius: 2
                                color: Theme.zinc800
                                Rectangle {
                                    width: parent.width * Math.max(0, Math.min(100, question.modelData.score)) / 100
                                    height: parent.height
                                    radius: 2
                                    color: Theme.scoreColor(question.modelData.score)
                                }
                            }

                            MonoText {
                                visible: question.modelData.hasCriteria === true
                                Layout.fillWidth: true
                                text: I18n.t("Точність %1  ·  Повнота %2  ·  Термінологія %3  ·  Ясність %4",
                                            "Accuracy %1  ·  Completeness %2  ·  Terminology %3  ·  Clarity %4")
                                    .arg(question.modelData.accuracy)
                                    .arg(question.modelData.completeness)
                                    .arg(question.modelData.terminology)
                                    .arg(question.modelData.clarity)
                                color: Theme.blue300
                                font.pixelSize: Typography.tiny
                                wrapMode: Text.WordWrap
                            }

                            AppText {
                                id: answerText
                                visible: question.modelData.userAnswer !== undefined && question.modelData.userAnswer !== ""
                                Layout.fillWidth: true
                                text: I18n.t("Ваша відповідь: «%1»", "Your answer: “%1”").arg(question.modelData.userAnswer)
                                color: Theme.zinc400
                                font.pixelSize: Typography.xs
                                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                maximumLineCount: question.answerOpen ? 10000 : 3
                                elide: Text.ElideRight
                            }

                            TactileButton {
                                visible: answerText.visible && (answerText.truncated || question.answerOpen)
                                variant: "soft"
                                text: question.answerOpen ? I18n.t("Згорнути", "Show less")
                                                          : I18n.t("Показати повністю", "Show full answer")
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: question.answerOpen = !question.answerOpen
                            }

                            AppText {
                                Layout.fillWidth: true
                                text: question.modelData.comment
                                color: Theme.zinc300
                                font.pixelSize: Typography.xs
                                lineHeight: Typography.leadingRelaxed
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }
        }

        // 4. Tips: what to study, how to answer, behaviour and preparation.
        DarkCard {
            id: tips
            visible: reportVM.hasReport
            Layout.fillWidth: true
            padding: 20

            component TipsHeading: AppText {
                Layout.fillWidth: true
                Layout.topMargin: 6
                color: Theme.zinc400
                font.pixelSize: Typography.xs
                font.weight: Typography.semibold
            }

            component TipList: ColumnLayout {
                id: tipList
                property var items: []
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: tipList.items
                    RowLayout {
                        id: tipRow
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 8
                        AppText {
                            Layout.alignment: Qt.AlignTop
                            text: "•"
                            color: Theme.zinc500
                            font.pixelSize: Typography.xs
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: tipRow.modelData
                            color: Theme.zinc300
                            font.pixelSize: Typography.xs
                            lineHeight: Typography.leadingRelaxed
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 8

                RowLayout {
                    spacing: 8
                    Icon { name: "book-open"; size: 16; color: Theme.blue400 }
                    AppText {
                        text: I18n.t("Поради", "Tips")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                }

                // 1. Topics to study
                TipsHeading {
                    visible: reportVM.recommendations.length > 0 || reportVM.weakTopics.length > 0
                    text: "1 · " + reportVM.tips.titles.study
                }
                Repeater {
                    model: reportVM.recommendations
                    ResourceLinkRow {
                        id: resource
                        required property var modelData
                        Layout.fillWidth: true
                        cardRadius: Theme.radiusMd
                        title: resource.modelData.topic
                        url: resource.modelData.resource
                    }
                }
                // Weak topics of this interview open in the Library.
                Repeater {
                    model: reportVM.weakTopics
                    AbstractButton {
                        id: topicLink
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 44
                        leftPadding: 10
                        rightPadding: 12
                        hoverEnabled: true
                        Accessible.name: topicTitle.text
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        onClicked: {
                            libraryVM.savedOnly = false
                            libraryVM.direction = reportVM.direction
                            libraryVM.topicId = modelData.id
                            navVM.navigateToLibrary()
                        }
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()

                        background: Rectangle {
                            property color hoverStroke: Theme.alpha(Theme.blue400, topicLink.hovered ? 0.45 : 0.22)
                            radius: Theme.radiusMd
                            color: topicLink.hovered ? Theme.alpha(Theme.blue500, 0.14) : Theme.alpha(Theme.blue500, 0.07)
                            border.width: topicLink.visualFocus ? 2 : 1
                            border.color: topicLink.visualFocus ? Theme.focusRing : hoverStroke
                            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                            Behavior on hoverStroke { ColorAnimation { duration: Theme.durationFast } }
                        }
                        contentItem: RowLayout {
                            spacing: 10
                            Icon { name: "library"; size: 14; color: Theme.blue400 }
                            AppText {
                                id: topicTitle
                                Layout.fillWidth: true
                                text: I18n.t(topicLink.modelData.titleUk, topicLink.modelData.titleEn)
                                font.pixelSize: Typography.xs
                                font.weight: Typography.medium
                                elide: Text.ElideRight
                            }
                            AppText {
                                text: I18n.t("Матеріали в бібліотеці", "Materials in the Library")
                                color: Theme.blue300
                                font.pixelSize: Typography.tiny
                            }
                            Icon { name: "chevron-right"; size: 14; color: Theme.blue400 }
                        }
                    }
                }

                // 2. How to answer: the weakest criteria
                TipsHeading {
                    visible: reportVM.weakCriteria.length > 0
                    text: "2 · " + reportVM.tips.titles.answer
                }
                GridLayout {
                    visible: reportVM.weakCriteria.length > 0
                    Layout.fillWidth: true
                    columns: tips.width > 620 ? 2 : 1
                    columnSpacing: 10
                    rowSpacing: 10
                    Repeater {
                        model: reportVM.weakCriteria
                        Rectangle {
                            id: weak
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: weakColumn.implicitHeight + 20
                            radius: Theme.radiusMd
                            color: Theme.alpha(Theme.amber400, 0.08)
                            border.width: 1
                            border.color: Theme.alpha(Theme.amber400, 0.25)

                            ColumnLayout {
                                id: weakColumn
                                x: 12
                                y: 10
                                width: parent.width - 24
                                spacing: 4
                                AppText {
                                    text: reportVM.tips.criteria[weak.modelData.key].name + " · " + weak.modelData.score
                                    color: Theme.amber400
                                    font.pixelSize: Typography.xs
                                    font.weight: Typography.semibold
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: reportVM.tips.criteria[weak.modelData.key].tip
                                    color: Theme.zinc300
                                    font.pixelSize: Typography.xs
                                    lineHeight: Typography.leadingRelaxed
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }

                // 3. Behaviour and 4. Preparation
                GridLayout {
                    Layout.fillWidth: true
                    columns: tips.width > 620 ? 2 : 1
                    columnSpacing: 20
                    rowSpacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        spacing: 6
                        TipsHeading { text: "3 · " + reportVM.tips.titles.behaviour }
                        TipList { items: reportVM.tips.behaviour }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        spacing: 6
                        TipsHeading { text: "4 · " + reportVM.tips.titles.preparation }
                        TipList { items: reportVM.tips.preparation }
                    }
                }
            }
        }
    }
}
