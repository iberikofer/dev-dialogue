pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Unified Study Plan Hub (merges former Preparation into Study Plan):
// - When no plans exist: clean empty state with primary "Create study plan" CTA.
// - Creating a plan: AI Preparation form (track, level, optional title, skills/vacancy
//   with ? HelpTip, copy-from-profile button, or adaptive profile).
// - Plan Hub: interactive AI paragraph with clickable inline question links,
//   ready-to-run flashcards session button, "Questions you should know" &
//   "Vacancy gap questions" with answer reveal, Library topics checklist, and
//   direct "Start interview for this plan" button.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: studyPlanVM.creatingPlan
        ? I18n.t("Створити план навчання", "Create study plan")
        : I18n.t("План навчання", "Study plan")
    subtitle: studyPlanVM.creatingPlan
        ? I18n.t("Опишіть свій досвід і бажану вакансію — ШІ збере готовий план, питання та флеш-картки.",
                 "Describe your skills and target role — AI will build your plan, questions, and flashcards.")
        : (studyPlanVM.studyPlansCount > 0
            ? I18n.t("Єдиний центр підготовки: аналіз прогалин, флеш-картки, питання та співбесіда під вакансію.",
                     "Unified preparation hub: gap analysis, flashcards, questions, and tailored interview.")
            : I18n.t("Створіть персональний план підготовки під вашу цільову вакансію.",
                     "Create a personalized preparation plan for your target role."))
    badgeText: (!studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount > 0)
        ? I18n.t("%1% виконано", "%1% completed").arg(studyPlanVM.selectedPlan.progressPercent || 0)
        : ""

    property string highlightedQuestionId: ""
    property bool editingMeta: false

    component HelpTip: Rectangle {
        id: helpTip
        property string tipText: ""
        property bool pinnedOpen: false

        implicitWidth: 18
        implicitHeight: 18
        radius: 9
        color: tipMouse.containsMouse || pinnedOpen ? Theme.alpha(Theme.blue500, 0.24) : Theme.zinc800
        border.width: 1
        border.color: tipMouse.containsMouse || pinnedOpen ? Theme.blue400 : Theme.borderStrong

        MonoText {
            anchors.centerIn: parent
            text: "?"
            color: tipMouse.containsMouse || helpTip.pinnedOpen ? Theme.blue200 : Theme.zinc400
            font.pixelSize: Typography.micro
            font.weight: Typography.bold
        }

        MouseArea {
            id: tipMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: helpTip.pinnedOpen = !helpTip.pinnedOpen
            onExited: helpTip.pinnedOpen = false
        }

        AppToolTip {
            visible: tipMouse.containsMouse || helpTip.pinnedOpen
            text: helpTip.tipText
        }
    }

    readonly property var directions: [
        { id: "frontend", icon: "code-xml", title: "Frontend",
          desc: "React, Next.js, TypeScript, CSS, Browser APIs" },
        { id: "backend", icon: "server", title: "Backend",
          desc: "C#, Python, Node.js, SQL, REST, System Design" },
        { id: "devops", icon: "cloud-cog", title: "DevOps",
          desc: "Docker, CI/CD, Kubernetes, Linux, Cloud" },
        { id: "qa", icon: "circle-check", title: "QA",
          desc: I18n.t("Тест-дизайн, автоматизація, API, регресія", "Test design, automation, API, regression") },
        { id: "pm", icon: "briefcase", title: "PM",
          desc: I18n.t("Agile, беклог, ризики, метрики, команда", "Agile, backlog, risks, metrics, team") }
    ]

    readonly property var levels: [
        { id: "junior", title: "Junior", subtitle: I18n.t("Основи та практика", "Fundamentals & practice") },
        { id: "middle", title: "Middle", subtitle: I18n.t("Архітектура й деталі", "Architecture & internals") },
        { id: "senior", title: "Senior", subtitle: I18n.t("Системний дизайн і масштабування", "System design & scaling") }
    ]

    Connections {
        target: preparationVM
        function onPlanCreated(planId) {
            page.highlightedQuestionId = ""
            page.editingMeta = false
            studyPlanVM.selectPlan(planId)
        }
    }

    actions: [
        TactileButton {
            visible: studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount > 0 && !preparationVM.isAnalyzing
            variant: "secondary"
            iconLeft: "rotate-ccw"
            text: I18n.t("Назад до плану", "Back to plan")
            implicitHeight: 38
            onClicked: studyPlanVM.closeCreatePlan()
        },
        TactileButton {
            visible: !studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount > 0
            variant: "secondary"
            iconLeft: "plus"
            text: I18n.t("Новий план", "New plan")
            implicitHeight: 38
            onClicked: {
                preparationVM.refineDescription()
                studyPlanVM.openCreatePlan()
            }
        }
    ]

    // =========================================================================
    // STATE 1: EMPTY STATE (no study plans yet)
    // =========================================================================
    DarkCard {
        visible: !studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount === 0
        Layout.fillWidth: true
        Layout.topMargin: 24
        padding: 44

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 64
                implicitHeight: 64
                radius: 32
                color: Theme.alpha(Theme.blue500, 0.14)
                border.width: 1
                border.color: Theme.alpha(Theme.blue400, 0.35)

                Icon {
                    anchors.centerIn: parent
                    name: "bot"
                    size: 26
                    color: Theme.blue400
                }
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("У вас ще немає плану навчання", "You don't have a study plan yet")
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                Layout.maximumWidth: 520
                horizontalAlignment: Text.AlignHCenter
                text: I18n.t(
                    "Створіть план під конкретну вакансію — ШІ проаналізує ваш стек, підбере питання, матеріали з бібліотеки та збере готову сесію флеш-карток.",
                    "Create a plan for your target role — AI will analyze your stack, prepare questions, library links, and a ready-to-run flashcard session."
                )
                color: Theme.zinc400
                font.pixelSize: Typography.sm
                lineHeight: Typography.leadingRelaxed
                wrapMode: Text.WordWrap
            }

            TactileButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 8
                variant: "primary"
                iconLeft: "plus"
                text: I18n.t("Створити план навчання", "Create study plan")
                implicitHeight: 46
                leftPadding: 24
                rightPadding: 24
                glow: true
                onClicked: {
                    preparationVM.refineDescription()
                    studyPlanVM.openCreatePlan()
                }
            }
        }
    }

    // =========================================================================
    // STATE 2: CREATE PLAN (embedded Preparation AI analyzer)
    // =========================================================================
    ColumnLayout {
        visible: studyPlanVM.creatingPlan
        Layout.fillWidth: true
        spacing: 16

        // Loading / Analyzing view
        DarkCard {
            visible: preparationVM.isAnalyzing
            Layout.fillWidth: true
            padding: 44

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 14

                Spinner {
                    Layout.alignment: Qt.AlignHCenter
                    size: 32
                    color: Theme.blue400
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("ШІ аналізує ваш профіль і формує план навчання…", "AI is analyzing your background and building your plan…")
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("Підбираємо питання по вакансії, прогалини у стеку та готову сесію флеш-карток.",
                                 "Preparing vacancy questions, stack gaps, and a ready flashcard session.")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
            }
        }

        // Form when not analyzing
        ColumnLayout {
            visible: !preparationVM.isAnalyzing
            Layout.fillWidth: true
            spacing: 16

            AlertBox {
                visible: preparationVM.errorMessage !== ""
                Layout.fillWidth: true
                text: preparationVM.errorMessage
            }

            // Optional Plan Name
            DarkCard {
                Layout.fillWidth: true
                padding: 18

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 8

                    MonoText {
                        caps: true
                        text: I18n.t("Назва плану (необов'язково)", "Plan title (optional)")
                        font.weight: Typography.semibold
                    }
                    DarkTextField {
                        Layout.fillWidth: true
                        text: preparationVM.planTitle
                        onTextChanged: preparationVM.planTitle = text
                        placeholderText: I18n.t("Наприклад: Junior Python Developer, Middle React Frontend…",
                                                "e.g. Junior Python Developer, Middle React Frontend…")
                    }
                }
            }

            // Track selector
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                MonoText {
                    caps: true
                    text: I18n.t("Напрям", "Track")
                    font.weight: Typography.semibold
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: width > 720 ? 3 : 2
                    columnSpacing: 10
                    rowSpacing: 10

                    Repeater {
                        model: page.directions
                        SelectCard {
                            id: dirItem
                            required property var modelData
                            Layout.fillWidth: true
                            selected: preparationVM.direction === modelData.id
                            onClicked: preparationVM.direction = modelData.id

                            contentItem: RowLayout {
                                spacing: 12
                                Rectangle {
                                    implicitWidth: 36; implicitHeight: 36; radius: Theme.radiusMd
                                    color: dirItem.selected ? Theme.primary : Theme.zinc800
                                    Icon {
                                        anchors.centerIn: parent
                                        name: dirItem.modelData.icon
                                        size: 18
                                        color: dirItem.selected ? Theme.textOnAccent : Theme.zinc400
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    AppText { text: dirItem.modelData.title; font.weight: Typography.semibold }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: dirItem.modelData.desc
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.tiny
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Level selector
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                MonoText {
                    caps: true
                    text: I18n.t("Рівень", "Level")
                    font.weight: Typography.semibold
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Repeater {
                        model: page.levels
                        SelectCard {
                            id: lvlItem
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            selected: preparationVM.level === modelData.id
                            onClicked: preparationVM.level = modelData.id

                            contentItem: ColumnLayout {
                                spacing: 2
                                AppText { text: lvlItem.modelData.title; font.weight: Typography.semibold }
                                AppText {
                                    Layout.fillWidth: true
                                    text: lvlItem.modelData.subtitle
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.tiny
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }

            // Skills & Vacancy description with ? HelpTip + Copy from Profile
            DarkCard {
                Layout.fillWidth: true
                padding: 18

                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        MonoText {
                            caps: true
                            text: preparationVM.adaptiveProfileActive
                                ? I18n.t("Адаптивний профіль кандидата", "Adaptive candidate profile")
                                : I18n.t("Ваші навички, стек і цільова вакансія", "Your skills, stack & target vacancy")
                            font.weight: Typography.semibold
                        }

                        HelpTip {
                            tipText: I18n.t(
                                "Що варто вказати для найкращого плану:\n• На яку вакансію та рівень ви претендуєте\n• Які мови, фреймворки та бібліотеки вже знаєте\n• Чого ще не знаєте або хочете підтягнути\n• Вимоги конкретної вакансії (за бажанням)",
                                "What to include for the best plan:\n• Target role and seniority level\n• Languages, frameworks, and libraries you know\n• Gaps or topics you haven't worked with yet\n• Specific job description requirements (optional)"
                            )
                        }

                        Item { Layout.fillWidth: true }

                        TactileButton {
                            visible: backendVM.hasUserProfile && !preparationVM.adaptiveProfileActive
                            variant: "secondary"
                            iconLeft: "sticky-note"
                            iconSize: 13
                            text: I18n.t("Скопіювати з опису профілю", "Copy from profile")
                            fontSize: Typography.xs
                            implicitHeight: 30
                            onClicked: preparationVM.copyFromUserProfile(backendVM.userProfile)
                        }

                        Badge {
                            visible: preparationVM.adaptiveProfileActive
                            tone: "emerald"
                            dot: true
                            text: I18n.t("Підтягнуто з профілю", "Loaded from profile")
                            fontSize: Typography.tiny
                        }
                    }

                    DarkTextArea {
                        Layout.fillWidth: true
                        implicitHeight: 148
                        text: preparationVM.userDescription
                        onTextChanged: preparationVM.userDescription = text
                        placeholderText: I18n.t(
                            "Наприклад: Претендую на Junior Python Developer. Знаю Python, FastAPI, базовий SQL та Git. Ще не працював з Docker, Pytest, Celery та оптимізацією запитів PostgreSQL…",
                            "Example: Targeting Junior Python Developer. Know Python, FastAPI, basic SQL, and Git. Haven't worked with Docker, Pytest, Celery, or PostgreSQL tuning yet…"
                        )
                        invalid: !preparationVM.isValidInput && preparationVM.charCount > 0
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Icon {
                            name: preparationVM.isValidInput ? "circle-check" : "info"
                            size: 14
                            color: preparationVM.isValidInput ? Theme.emerald400 : Theme.zinc500
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: preparationVM.validationMessage
                            color: preparationVM.isValidInput ? Theme.emerald400 : Theme.zinc500
                            font.pixelSize: Typography.tiny
                        }
                        MonoText {
                            text: preparationVM.charCount + " / " + preparationVM.maxCharCount
                            color: Theme.zinc500
                            font.pixelSize: Typography.tiny
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Item { Layout.fillWidth: true }

                TactileButton {
                    variant: "primary"
                    iconLeft: "bot"
                    text: I18n.t("Згенерувати план навчання", "Generate study plan")
                    implicitHeight: 44
                    leftPadding: 22
                    rightPadding: 22
                    glow: true
                    enabled: preparationVM.isValidInput && !preparationVM.isAnalyzing
                    onClicked: preparationVM.analyze()
                }
            }
        }
    }

    // =========================================================================
    // STATE 3: STUDY PLAN HUB (active plan block)
    // =========================================================================
    ColumnLayout {
        visible: !studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount > 0
        Layout.fillWidth: true
        spacing: 18

        readonly property var plan: studyPlanVM.selectedPlan

        // Plan Selector Strip (when multiple plans exist)
        Flow {
            visible: studyPlanVM.studyPlansCount > 1
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: studyPlanVM.studyPlans
                TactileButton {
                    required property var modelData
                    readonly property bool isCurrent: modelData.id === studyPlanVM.selectedPlanId
                    variant: isCurrent ? "primary" : "secondary"
                    text: modelData.title + " · " + (modelData.progressPercent || 0) + "%"
                    fontSize: Typography.xs
                    implicitHeight: 32
                    onClicked: {
                        page.highlightedQuestionId = ""
                        page.editingMeta = false
                        studyPlanVM.selectPlan(modelData.id)
                    }
                }
            }
        }

        // 1. Plan Overview & Primary Action Hub Card
        DarkCard {
            Layout.fillWidth: true
            padding: 22

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            AppText {
                                visible: !page.editingMeta
                                text: studyPlanVM.selectedPlan.title || I18n.t("Мій план навчання", "My study plan")
                                font.pixelSize: Typography.xl
                                font.weight: Typography.bold
                            }
                            Badge {
                                tone: "blue"
                                text: (studyPlanVM.selectedPlan.directionTitle || "") + " · " + (studyPlanVM.selectedPlan.levelTitle || "")
                                fontSize: Typography.tiny
                            }
                            Badge {
                                visible: (studyPlanVM.selectedPlan.analysisSource || "") !== ""
                                tone: "emerald"
                                text: studyPlanVM.selectedPlan.analysisSource || ""
                                fontSize: Typography.tiny
                            }
                        }

                        AppText {
                            visible: !page.editingMeta && (studyPlanVM.selectedPlan.description || "") !== ""
                            Layout.fillWidth: true
                            text: studyPlanVM.selectedPlan.description || ""
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                            wrapMode: Text.WordWrap
                        }
                    }

                    TactileButton {
                        variant: "ghost"
                        iconLeft: page.editingMeta ? "x" : "pencil"
                        iconSize: 13
                        text: page.editingMeta ? I18n.t("Закрити", "Close") : I18n.t("Редагувати", "Edit")
                        fontSize: Typography.xs
                        implicitHeight: 32
                        onClicked: {
                            if (!page.editingMeta) {
                                editPlanTitle.text = studyPlanVM.selectedPlan.title || ""
                                editPlanDesc.text = studyPlanVM.selectedPlan.description || ""
                            }
                            page.editingMeta = !page.editingMeta
                        }
                    }

                    TactileButton {
                        variant: "ghost"
                        iconLeft: "trash-2"
                        iconSize: 13
                        text: ""
                        implicitWidth: 34
                        implicitHeight: 32
                        onClicked: studyPlanVM.deleteStudyPlan(studyPlanVM.selectedPlan.id)
                    }
                }

                // Inline edit title/description
                ColumnLayout {
                    visible: page.editingMeta
                    Layout.fillWidth: true
                    spacing: 8

                    DarkTextField {
                        id: editPlanTitle
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Назва плану", "Plan title")
                    }
                    DarkTextField {
                        id: editPlanDesc
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Короткий опис мети / вакансії", "Short goal / vacancy description")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        TactileButton {
                            variant: "primary"
                            text: I18n.t("Зберегти зміни", "Save changes")
                            fontSize: Typography.xs
                            implicitHeight: 32
                            onClicked: {
                                studyPlanVM.updatePlanMeta(studyPlanVM.selectedPlan.id, editPlanTitle.text, editPlanDesc.text)
                                page.editingMeta = false
                            }
                        }
                    }
                }

                // Progress bar
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 6
                        radius: 3
                        color: Theme.zinc800
                        Rectangle {
                            width: parent.width * ((studyPlanVM.selectedPlan.progressPercent || 0) / 100.0)
                            height: parent.height
                            radius: 3
                            color: Theme.emerald500
                            Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                        }
                    }
                    MonoText {
                        text: I18n.t("%1 / %2 тем (%3%)", "%1 / %2 topics (%3%)")
                            .arg(studyPlanVM.selectedPlan.completedTopics || 0)
                            .arg(studyPlanVM.selectedPlan.totalTopics || 0)
                            .arg(studyPlanVM.selectedPlan.progressPercent || 0)
                        color: Theme.emerald400
                        font.pixelSize: Typography.xs
                    }
                }

                // Main Hub Action Buttons: Start Flashcards + Start Interview
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    TactileButton {
                        Layout.fillWidth: true
                        variant: "primary"
                        iconLeft: "refresh-cw"
                        text: I18n.t("Почати тренування флеш-карток (%1)", "Start flashcards session (%1)")
                            .arg(studyPlanVM.selectedPlan.flashcardCount || 0)
                        implicitHeight: 42
                        glow: true
                        onClicked: {
                            const folderId = studyPlanVM.selectedPlan.folderId || ""
                            if (folderId !== "") {
                                trainingVM.startSessionForFolder(folderId)
                            } else {
                                trainingVM.direction = studyPlanVM.selectedPlan.direction || "all"
                                trainingVM.level = studyPlanVM.selectedPlan.level || "all"
                                trainingVM.startSession()
                            }
                            navVM.navigateToTraining()
                        }
                    }

                    TactileButton {
                        Layout.fillWidth: true
                        variant: "secondary"
                        iconLeft: "bot"
                        iconRight: "arrow-right"
                        text: I18n.t("Розпочати співбесіду за планом", "Start interview for this plan")
                        implicitHeight: 42
                        onClicked: {
                            setupVM.direction = studyPlanVM.selectedPlan.direction || "frontend"
                            setupVM.level = studyPlanVM.selectedPlan.level || "junior"
                            navVM.navigateToSetup()
                        }
                    }
                }
            }
        }

        // 2. Interactive AI Summary Paragraph with Clickable Inline Question Links
        DarkCard {
            visible: (studyPlanVM.selectedPlan.aiParagraphHtml || "") !== ""
            Layout.fillWidth: true
            padding: 20
            fillColor: Theme.alpha(Theme.blue500, 0.06)
            strokeColor: Theme.alpha(Theme.blue400, 0.30)

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Icon { name: "bot"; size: 16; color: Theme.blue400 }
                    AppText {
                        text: I18n.t("Аналіз ШІ та ключові прогалини", "AI analysis & key gaps")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    Item { Layout.fillWidth: true }
                    AppText {
                        text: I18n.t("Натисніть посилання у тексті, щоб перейти до питання", "Click links to highlight the question")
                        color: Theme.zinc500
                        font.pixelSize: Typography.tiny
                    }
                }

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.RichText
                    text: studyPlanVM.selectedPlan.aiParagraphHtml || ""
                    color: Theme.zinc200
                    font.family: Theme.fontSans
                    font.pixelSize: Typography.sm
                    lineHeight: Typography.leadingRelaxed
                    wrapMode: Text.WordWrap
                    onLinkActivated: function(link) {
                        if (link.startsWith("question:")) {
                            page.highlightedQuestionId = link.substring(9)
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        cursorShape: parent.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }
                }

                // Missing frameworks tags
                Flow {
                    visible: (studyPlanVM.selectedPlan.missingFrameworks || []).length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: studyPlanVM.selectedPlan.missingFrameworks || []
                        Badge {
                            required property string modelData
                            tone: "amber"
                            text: modelData
                            fontSize: Typography.tiny
                        }
                    }
                }
            }
        }

        // 3. Vacancy Gap Questions (don't know yet, needed for role)
        DarkCard {
            visible: (studyPlanVM.selectedPlan.gapQuestions || []).length > 0
            Layout.fillWidth: true
            padding: 20

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Icon { name: "circle-alert"; size: 17; color: Theme.amber400 }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Питання по вакансії, яких ви ще не знаєте", "Vacancy questions to study (gaps)")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    Badge {
                        tone: "amber"
                        text: (studyPlanVM.selectedPlan.gapQuestions || []).length
                    }
                }

                Repeater {
                    model: studyPlanVM.selectedPlan.gapQuestions || []
                    Rectangle {
                        id: gapQCard
                        required property var modelData
                        property bool expanded: page.highlightedQuestionId === modelData.id
                        readonly property bool highlighted: page.highlightedQuestionId === modelData.id

                        Layout.fillWidth: true
                        implicitHeight: gapQCol.implicitHeight + 22
                        radius: Theme.radiusMd
                        color: highlighted ? Theme.alpha(Theme.amber500, 0.14) : Theme.alpha(Theme.zinc950, 0.65)
                        border.width: highlighted ? 1.5 : 1
                        border.color: highlighted ? Theme.amber400 : Theme.borderGlass

                        Connections {
                            target: page
                            function onHighlightedQuestionIdChanged() {
                                if (page.highlightedQuestionId === gapQCard.modelData.id) {
                                    gapQCard.expanded = true
                                }
                            }
                        }

                        ColumnLayout {
                            id: gapQCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Badge {
                                    visible: (gapQCard.modelData.tag || "") !== ""
                                    tone: "amber"
                                    text: gapQCard.modelData.tag || ""
                                    fontSize: Typography.tiny
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: gapQCard.modelData.question || ""
                                    font.weight: Typography.medium
                                    font.pixelSize: Typography.sm
                                    wrapMode: Text.WordWrap
                                }
                                TactileButton {
                                    variant: "ghost"
                                    text: gapQCard.expanded ? I18n.t("Сховати", "Hide") : I18n.t("Відповідь", "Answer")
                                    fontSize: Typography.tiny
                                    implicitHeight: 26
                                    onClicked: gapQCard.expanded = !gapQCard.expanded
                                }
                            }

                            Rectangle {
                                visible: gapQCard.expanded && (gapQCard.modelData.answer || "") !== ""
                                Layout.fillWidth: true
                                implicitHeight: gapAnsText.implicitHeight + 16
                                radius: Theme.radiusSm
                                color: Theme.alpha(Theme.emerald500, 0.08)
                                border.width: 1
                                border.color: Theme.alpha(Theme.emerald400, 0.25)

                                AppText {
                                    id: gapAnsText
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    text: gapQCard.modelData.answer || ""
                                    color: Theme.zinc200
                                    font.pixelSize: Typography.xs
                                    lineHeight: Typography.leadingRelaxed
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }
        }

        // 4. Self-Check Questions (already should know)
        DarkCard {
            visible: (studyPlanVM.selectedPlan.knownQuestions || []).length > 0
            Layout.fillWidth: true
            padding: 20

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Icon { name: "circle-check"; size: 17; color: Theme.emerald400 }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Перевірте себе (питання, які ви вже маєте знати)", "Self-check (questions you should already know)")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    Badge {
                        tone: "emerald"
                        text: (studyPlanVM.selectedPlan.knownQuestions || []).length
                    }
                }

                Repeater {
                    model: studyPlanVM.selectedPlan.knownQuestions || []
                    Rectangle {
                        id: knownQCard
                        required property var modelData
                        property bool expanded: page.highlightedQuestionId === modelData.id
                        readonly property bool highlighted: page.highlightedQuestionId === modelData.id

                        Layout.fillWidth: true
                        implicitHeight: knownQCol.implicitHeight + 22
                        radius: Theme.radiusMd
                        color: highlighted ? Theme.alpha(Theme.blue500, 0.16) : Theme.alpha(Theme.zinc950, 0.65)
                        border.width: highlighted ? 1.5 : 1
                        border.color: highlighted ? Theme.blue400 : Theme.borderGlass

                        Connections {
                            target: page
                            function onHighlightedQuestionIdChanged() {
                                if (page.highlightedQuestionId === knownQCard.modelData.id) {
                                    knownQCard.expanded = true
                                }
                            }
                        }

                        ColumnLayout {
                            id: knownQCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Badge {
                                    visible: (knownQCard.modelData.tag || "") !== ""
                                    tone: "blue"
                                    text: knownQCard.modelData.tag || ""
                                    fontSize: Typography.tiny
                                }
                                AppText {
                                    Layout.fillWidth: true
                                    text: knownQCard.modelData.question || ""
                                    font.weight: Typography.medium
                                    font.pixelSize: Typography.sm
                                    wrapMode: Text.WordWrap
                                }
                                TactileButton {
                                    variant: "ghost"
                                    text: knownQCard.expanded ? I18n.t("Сховати", "Hide") : I18n.t("Відповідь", "Answer")
                                    fontSize: Typography.tiny
                                    implicitHeight: 26
                                    onClicked: knownQCard.expanded = !knownQCard.expanded
                                }
                            }

                            Rectangle {
                                visible: knownQCard.expanded && (knownQCard.modelData.answer || "") !== ""
                                Layout.fillWidth: true
                                implicitHeight: knownAnsText.implicitHeight + 16
                                radius: Theme.radiusSm
                                color: Theme.alpha(Theme.emerald500, 0.08)
                                border.width: 1
                                border.color: Theme.alpha(Theme.emerald400, 0.25)

                                AppText {
                                    id: knownAnsText
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    text: knownQCard.modelData.answer || ""
                                    color: Theme.zinc200
                                    font.pixelSize: Typography.xs
                                    lineHeight: Typography.leadingRelaxed
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }
        }

        // 5. Topics & Curated Library Materials Checklist + Manual Add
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
                    Icon { name: "book-open"; size: 17; color: Theme.blue400 }
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Теми та матеріали з Бібліотеки", "Topics & Library materials")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                }

                // Inline manual topic addition
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    DarkTextField {
                        id: newTopicTitle
                        Layout.fillWidth: true
                        placeholderText: I18n.t("Додати власну тему (напр., WebSockets, Pytest)…", "Add custom topic (e.g., WebSockets, Pytest)…")
                        onTextChanged: studyPlanVM.clearError()
                    }
                    DarkTextField {
                        id: newTopicUrl
                        Layout.preferredWidth: 220
                        placeholderText: I18n.t("Посилання (необов'язково)", "Link (optional)")
                        onTextChanged: studyPlanVM.clearError()
                    }
                    TactileButton {
                        variant: "secondary"
                        iconLeft: "plus"
                        text: I18n.t("Додати", "Add")
                        implicitHeight: 40
                        onClicked: {
                            if (studyPlanVM.addManualTopicToPlan(studyPlanVM.selectedPlan.id, newTopicTitle.text, newTopicUrl.text)) {
                                newTopicTitle.text = ""
                                newTopicUrl.text = ""
                            }
                        }
                    }
                }

                AlertBox {
                    visible: studyPlanVM.errorMessage !== ""
                    Layout.fillWidth: true
                    text: studyPlanVM.errorMessage
                }

                Repeater {
                    model: studyPlanVM.selectedPlan.topics || []
                    Rectangle {
                        id: topicRowCard
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: topicRowCol.implicitHeight + 20
                        radius: Theme.radiusMd
                        color: modelData.completed ? Theme.alpha(Theme.emerald500, 0.06) : Theme.alpha(Theme.zinc950, 0.55)
                        border.width: 1
                        border.color: modelData.completed ? Theme.alpha(Theme.emerald400, 0.35) : Theme.borderGlass

                        ColumnLayout {
                            id: topicRowCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                TactileButton {
                                    variant: topicRowCard.modelData.completed ? "primary" : "secondary"
                                    iconLeft: "circle-check"
                                    iconSize: 13
                                    text: ""
                                    implicitWidth: 30
                                    implicitHeight: 30
                                    onClicked: studyPlanVM.togglePlanTopicCompleted(studyPlanVM.selectedPlan.id, topicRowCard.modelData.id)
                                }

                                AppText {
                                    Layout.fillWidth: true
                                    text: topicRowCard.modelData.title || ""
                                    font.weight: Typography.semibold
                                    font.strikeout: topicRowCard.modelData.completed
                                    color: topicRowCard.modelData.completed ? Theme.zinc500 : Theme.textPrimary
                                    wrapMode: Text.WordWrap
                                }

                                Badge {
                                    tone: topicRowCard.modelData.priority === "high" ? "rose"
                                        : (topicRowCard.modelData.priority === "low" ? "blue" : "amber")
                                    text: topicRowCard.modelData.priorityText || ""
                                    fontSize: Typography.tiny
                                }

                                TactileButton {
                                    variant: "ghost"
                                    iconLeft: "trash-2"
                                    iconSize: 13
                                    text: ""
                                    implicitWidth: 30
                                    implicitHeight: 30
                                    onClicked: studyPlanVM.removePlanTopic(studyPlanVM.selectedPlan.id, topicRowCard.modelData.id)
                                }
                            }

                            Repeater {
                                model: topicRowCard.modelData.materials || []
                                ResourceLinkRow {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    title: modelData.title
                                    url: modelData.url
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
