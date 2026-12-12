pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// Daily Question / AI Quiz:
// - Idle: minimalistic Best Streak + "Start quiz" button.
// - Active: Best Streak hides; shows Current Streak + Total Answered, question badges
//   (level, track, topic), answer input with smooth send animation, and "Finish quiz".
// - Evaluating: local model checks all answers.
// - Results: average score + clickable mini-reports (question, your answer, reference, AI comment).
AppPage {
    id: page

    property var selectedReport: null

    active: StackLayout.isCurrentItem
    scrollable: true
    title: I18n.t("Щоденний квіз", "Daily quiz")
    subtitle: I18n.t("Короткий щоденний квіз для перевірки технічних знань.", "Short daily quiz to test your technical knowledge.")
    badgeText: dailyVM.todayDateText

    onActiveChanged: {
        if (active && dailyVM.quizPhase === "idle") {
            dailyVM.refreshForToday()
        }
    }

    Connections {
        target: dailyVM
        function onAnswerSubmitted() {
            sendPulse.restart()
        }
    }

    // -------------------------------------------------------------------------
    // 1. IDLE STATE (Minimalistic: Best streak + Start quiz)
    // -------------------------------------------------------------------------
    ColumnLayout {
        visible: dailyVM.quizPhase === "idle"
        Layout.fillWidth: true
        Layout.topMargin: 24
        spacing: 16

        DarkCard {
            Layout.alignment: Qt.AlignHCenter
            Layout.fillWidth: true
            Layout.maximumWidth: 460
            padding: 32
            fillColor: Theme.alpha(Theme.zinc900, 0.78)

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 20

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 14

                    Rectangle {
                        implicitWidth: 48
                        implicitHeight: 48
                        radius: Theme.radiusMd
                        color: Theme.alpha(Theme.amber500, 0.14)
                        border.width: 1
                        border.color: Theme.alpha(Theme.amber400, 0.35)

                        Icon {
                            anchors.centerIn: parent
                            name: "trophy"
                            size: 22
                            color: Theme.amber400
                        }
                    }

                    ColumnLayout {
                        spacing: 2
                        MonoText {
                            caps: true
                            text: I18n.t("Best streak", "Best streak")
                            color: Theme.zinc400
                            font.pixelSize: Typography.micro
                        }
                        AppText {
                            text: dailyVM.bestStreak + " " + I18n.t("дн.", "days")
                            font.pixelSize: Typography.xxl
                            font.weight: Typography.bold
                            color: Theme.amber400
                        }
                    }
                }

                AlertBox {
                    visible: dailyVM.quizError !== ""
                    Layout.fillWidth: true
                    text: dailyVM.quizError
                }

                AlertBox {
                    visible: backendVM.localModelChecked && !backendVM.localModelReady
                    Layout.fillWidth: true
                    text: I18n.t(
                        "Для оцінки відповідей потрібна завантажена модель (%1).",
                        "A downloaded model (%1) is required to evaluate your answers."
                    ).arg(backendVM.localModelName)
                }

                TactileButton {
                    Layout.fillWidth: true
                    text: I18n.t("Почати квіз", "Start quiz")
                    iconRight: "arrow-right"
                    implicitHeight: 46
                    glow: true
                    onClicked: {
                        answerInput.text = ""
                        dailyVM.startQuiz()
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 2. ACTIVE QUIZ STATE (Current streak + Total answered + Question + Send anim)
    // -------------------------------------------------------------------------
    RowLayout {
        visible: dailyVM.quizPhase === "active"
        Layout.fillWidth: true
        spacing: 16

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Current streak", "Current streak")
            description: I18n.t("Поточна щоденна серія", "Consecutive daily streak")
            iconName: "trending-up"
            iconColor: dailyVM.currentStreak > 0 ? Theme.emerald400 : Theme.zinc400
            valueColor: dailyVM.currentStreak > 0 ? Theme.emerald400 : Theme.textPrimary
            value: dailyVM.currentStreak
            valueSuffix: I18n.t("дн.", "days")
        }

        KpiTile {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: I18n.t("Total answered", "Total answered")
            description: I18n.t("Відповідей у цьому квізі", "Answers in this quiz")
            iconName: "circle-check-big"
            iconColor: Theme.blue400
            value: dailyVM.sessionAnsweredCount
        }
    }

    DarkCard {
        id: questionCard
        visible: dailyVM.quizPhase === "active"
        Layout.fillWidth: true
        padding: 28
        fillColor: Theme.alpha(Theme.zinc900, 0.8)
        strokeColor: Theme.borderGlass

        transform: Translate { id: cardSlide; y: 0 }

        SequentialAnimation {
            id: sendPulse
            ParallelAnimation {
                NumberAnimation { target: questionCard; property: "opacity"; from: 1.0; to: 0.35; duration: 130; easing.type: Easing.InQuad }
                NumberAnimation { target: cardSlide; property: "y"; from: 0; to: -12; duration: 130; easing.type: Easing.InQuad }
            }
            PropertyAction { target: cardSlide; property: "y"; value: 14 }
            ParallelAnimation {
                NumberAnimation { target: questionCard; property: "opacity"; from: 0.35; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
                NumberAnimation { target: cardSlide; property: "y"; from: 14; to: 0; duration: 220; easing.type: Easing.OutCubic }
            }
        }

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Badge {
                    tone: "blue"
                    text: dailyVM.currentQuestion.levelTitle || ""
                }
                Badge {
                    tone: "neutral"
                    text: dailyVM.currentQuestion.directionTitle || ""
                }
                AppText {
                    Layout.fillWidth: true
                    text: dailyVM.currentQuestion.topicTitle || ""
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    elide: Text.ElideRight
                }
            }

            AppText {
                Layout.fillWidth: true
                text: dailyVM.currentQuestion.question || ""
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
                lineHeight: Typography.leadingRelaxed
                wrapMode: Text.WordWrap
            }

            AlertBox {
                visible: dailyVM.quizError !== ""
                Layout.fillWidth: true
                text: dailyVM.quizError
            }

            DarkTextArea {
                id: answerInput
                Layout.fillWidth: true
                Layout.preferredHeight: 140
                placeholderText: I18n.t("Напишіть вашу відповідь...", "Write your answer...")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                TactileButton {
                    Layout.fillWidth: true
                    text: I18n.t("Надіслати відповідь", "Submit answer")
                    iconLeft: "send"
                    implicitHeight: 42
                    enabled: answerInput.text.trim().length > 0
                    opacity: enabled ? 1.0 : 0.45
                    onClicked: {
                        const ans = answerInput.text
                        answerInput.text = ""
                        dailyVM.submitQuizAnswer(ans)
                        answerInput.area.forceActiveFocus()
                    }
                }

                TactileButton {
                    variant: "secondary"
                    iconLeft: "circle-check-big"
                    implicitHeight: 42
                    leftPadding: 18
                    rightPadding: 18
                    readonly property bool aiReady: !backendVM.localModelRequired || backendVM.modelLoadedInContext
                    enabled: dailyVM.sessionAnsweredCount > 0 && aiReady
                    opacity: enabled ? 1.0 : 0.45
                    text: !aiReady
                        ? (backendVM.readinessStage === "llm_missing"
                            ? I18n.t("Спочатку завантажте модель у Профілі", "Download a model in Profile first")
                            : I18n.t("Зачекайте, модель готується…", "Please wait, model is preparing…"))
                        : I18n.t("Закінчити квіз", "Finish quiz")
                    onClicked: dailyVM.finishQuiz()
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. EVALUATING STATE
    // -------------------------------------------------------------------------
    DarkCard {
        visible: dailyVM.quizPhase === "evaluating"
        Layout.alignment: Qt.AlignHCenter
        Layout.fillWidth: true
        Layout.maximumWidth: 460
        Layout.topMargin: 32
        padding: 36

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            Spinner {
                Layout.alignment: Qt.AlignHCenter
                size: 32
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("Модель перевіряє ваші відповіді...", "Model is evaluating your answers...")
                font.pixelSize: Typography.base
                font.weight: Typography.semibold
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("Оцінено питань: %1", "Questions submitted: %1").arg(dailyVM.sessionAnsweredCount)
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. RESULTS STATE (Average score + clickable mini-reports)
    // -------------------------------------------------------------------------
    ColumnLayout {
        visible: dailyVM.quizPhase === "results"
        Layout.fillWidth: true
        spacing: 16

        DarkCard {
            Layout.fillWidth: true
            padding: 22
            fillColor: Theme.alpha(Theme.zinc900, 0.78)

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    MonoText {
                        caps: true
                        text: I18n.t("Результат квізу", "Quiz summary")
                        color: Theme.zinc400
                        font.pixelSize: Typography.micro
                    }
                    AppText {
                        text: I18n.t("Середня оцінка: %1%", "Average score: %1%").arg(dailyVM.quizAverageScore)
                        font.pixelSize: Typography.xl
                        font.weight: Typography.bold
                        color: dailyVM.quizAverageScore >= 70 ? Theme.emerald400 : (dailyVM.quizAverageScore >= 50 ? Theme.amber400 : Theme.red400)
                    }
                }

                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Назад", "Back")
                    implicitHeight: 38
                    onClicked: dailyVM.resetQuiz()
                }

                TactileButton {
                    text: I18n.t("Новий квіз", "New quiz")
                    iconLeft: "refresh-cw"
                    implicitHeight: 38
                    onClicked: {
                        answerInput.text = ""
                        dailyVM.startQuiz()
                    }
                }
            }
        }

        Repeater {
            model: dailyVM.quizResults

            Rectangle {
                id: resultRow
                required property var modelData
                readonly property int scoreVal: modelData.score !== undefined ? modelData.score : 0

                Layout.fillWidth: true
                implicitHeight: Math.max(58, resultRowLayout.implicitHeight + 28)
                radius: Theme.radiusMd
                color: rowMouse.containsMouse ? Theme.alpha(Theme.zinc800, 0.82) : Theme.surfaceCard
                border.width: 1
                border.color: rowMouse.containsMouse ? Theme.alpha(Theme.blue500, 0.55) : Theme.borderGlass
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on border.color { ColorAnimation { duration: 120 } }

                RowLayout {
                    id: resultRowLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 14
                    spacing: 12

                    Badge {
                        tone: "blue"
                        text: resultRow.modelData.levelTitle || ""
                    }
                    Badge {
                        tone: "neutral"
                        text: resultRow.modelData.directionTitle || ""
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: resultRow.modelData.question || ""
                        font.weight: Typography.medium
                        elide: Text.ElideRight
                    }
                    Badge {
                        tone: resultRow.scoreVal >= 70 ? "emerald" : (resultRow.scoreVal >= 50 ? "amber" : "red")
                        mono: true
                        text: resultRow.scoreVal + "%"
                    }
                    Icon {
                        name: "chevron-right"
                        size: 16
                        color: rowMouse.containsMouse ? Theme.blue300 : Theme.zinc400
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    z: 10
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: page.selectedReport = resultRow.modelData
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // MINI-REPORT MODAL
    // -------------------------------------------------------------------------
    ModalOverlay {
        id: miniReportModal
        open: page.selectedReport !== null
        dialogWidth: 620
        onCloseRequested: page.selectedReport = null

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Badge {
                    tone: "blue"
                    text: page.selectedReport ? (page.selectedReport.levelTitle || "") : ""
                }
                Badge {
                    tone: "neutral"
                    text: page.selectedReport ? (page.selectedReport.directionTitle || "") : ""
                }
                Item { Layout.fillWidth: true }
                Badge {
                    readonly property int s: page.selectedReport && page.selectedReport.score !== undefined ? page.selectedReport.score : 0
                    tone: s >= 70 ? "emerald" : (s >= 50 ? "amber" : "red")
                    mono: true
                    text: s + "%"
                }
            }

            AppText {
                Layout.fillWidth: true
                text: page.selectedReport ? (page.selectedReport.question || "") : ""
                font.pixelSize: Typography.base
                font.weight: Typography.bold
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: userAnsCol.implicitHeight + 20
                radius: Theme.radiusMd
                color: Theme.backgroundCard
                border.width: 1
                border.color: Theme.borderFaint

                ColumnLayout {
                    id: userAnsCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    spacing: 4
                    MonoText {
                        caps: true
                        text: I18n.t("Твоя відповідь", "Your answer")
                        color: Theme.zinc400
                        font.pixelSize: Typography.micro
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: page.selectedReport ? (page.selectedReport.userAnswer || "") : ""
                        wrapMode: Text.WordWrap
                        font.pixelSize: Typography.sm
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: expAnsCol.implicitHeight + 20
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.emerald500, 0.08)
                border.width: 1
                border.color: Theme.alpha(Theme.emerald500, 0.25)

                ColumnLayout {
                    id: expAnsCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    spacing: 4
                    MonoText {
                        caps: true
                        text: I18n.t("Еталонна відповідь", "Reference answer")
                        color: Theme.emerald400
                        font.pixelSize: Typography.micro
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: page.selectedReport ? (page.selectedReport.expectedAnswer || "") : ""
                        wrapMode: Text.WordWrap
                        font.pixelSize: Typography.sm
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: commentCol.implicitHeight + 20
                radius: Theme.radiusMd
                color: Theme.alpha(Theme.blue500, 0.08)
                border.width: 1
                border.color: Theme.alpha(Theme.blue500, 0.28)

                ColumnLayout {
                    id: commentCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    spacing: 4
                    MonoText {
                        caps: true
                        text: I18n.t("Коментар моделі", "Model feedback")
                        color: Theme.blue300
                        font.pixelSize: Typography.micro
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: page.selectedReport ? (page.selectedReport.comment || "") : ""
                        wrapMode: Text.WordWrap
                        font.pixelSize: Typography.sm
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Закрити", "Close")
                    implicitHeight: 34
                    onClicked: page.selectedReport = null
                }
            }
        }
    }
}
