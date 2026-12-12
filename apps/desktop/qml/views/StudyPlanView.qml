pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: studyPlanVM.creatingPlan || studyPlanVM.studyPlansCount === 0
    title: I18n.t("План навчання", "Study plan")
    subtitle: studyPlanVM.creatingPlan
        ? I18n.t("Опишіть свій досвід і ціль — сформуємо персональний план підготовки.", "Describe your experience and goal to generate a tailored plan.")
        : I18n.t("Питання, флеш-картки, матеріали та співбесіда під вашу вакансію.", "Questions, flashcards, materials and interview for your target role.")

    readonly property bool aiReady: !backendVM.localModelRequired || backendVM.modelLoadedInContext
    readonly property string aiNotReadyText: backendVM.readinessStage === "llm_missing"
        ? I18n.t("Спочатку завантажте модель у Профілі", "Download a model in Profile first")
        : I18n.t("Зачекайте, модель готується…", "Please wait, model is preparing…")

    readonly property var plan: studyPlanVM.selectedPlan || ({})
    readonly property bool hasPlans: studyPlanVM.studyPlansCount > 0 && !studyPlanVM.creatingPlan

    // Dashboard interactive state
    property string rightTab: "gaps" // "gaps" | "known" | "library"
    property bool chatOpen: false
    property bool notesCollapsed: false
    property bool exportMenuOpen: false
    property bool editingMeta: false
    property string editTitleText: ""
    property string editDescText: ""

    // Spotlight Answer Modal state
    property bool answerModalOpen: false
    property string selectedQuestionId: ""
    property bool selectedQuestionIsGap: true
    property var selectedQuestionObj: ({})
    property bool spotlightExportOpen: false

    // Interview Confirmation Modal state
    property bool interviewModalOpen: false
    property string interviewPromptText: ""

    // Session Confirm Modal
    property bool sessionModalOpen: false
    property var activeSessionObj: ({})

    function openQuestionSpotlight(qObj, isGap) {
        selectedQuestionObj = qObj || ({})
        selectedQuestionId = qObj ? (qObj.id || "") : ""
        selectedQuestionIsGap = isGap
        spotlightExportOpen = false
        answerModalOpen = true
    }

    function stepSpotlight(delta) {
        const list = selectedQuestionIsGap ? (plan.gapQuestions || []) : (plan.knownQuestions || [])
        if (list.length === 0) return
        let idx = -1
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === selectedQuestionId) { idx = i; break }
        }
        const nextIdx = (idx + delta + list.length) % list.length
        openQuestionSpotlight(list[nextIdx], selectedQuestionIsGap)
    }

    function openInterviewModal() {
        interviewPromptText = studyPlanVM.buildInterviewPrompt(plan.id || "")
        interviewModalOpen = true
    }

    function syncSpotlightFromPlan() {
        if (!answerModalOpen || selectedQuestionId === "") return
        const list = selectedQuestionIsGap ? (plan.gapQuestions || []) : (plan.knownQuestions || [])
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === selectedQuestionId) {
                selectedQuestionObj = list[i]
                return
            }
        }
        answerModalOpen = false
    }

    Connections {
        target: studyPlanVM
        function onSelectedPlanChanged() {
            page.syncSpotlightFromPlan()
            if (page.interviewModalOpen) {
                page.interviewPromptText = studyPlanVM.buildInterviewPrompt(page.plan.id || "")
            }
        }
    }

    Connections {
        target: preparationVM
        function onPlanCreated(planId) {
            studyPlanVM.selectPlan(planId)
            toast.show(I18n.t("План навчання створено", "Study plan created"), "success")
        }
    }

    // Inline HelpTip component (self-contained)
    component HelpTip: Item {
        id: tipRoot
        property string tipText: ""
        implicitWidth: 18
        implicitHeight: 18
        Rectangle {
            anchors.fill: parent
            radius: 9
            color: tipHover.hovered ? Theme.alpha(Theme.blue500, 0.22) : Theme.zinc800
            border.width: 1
            border.color: tipHover.hovered ? Theme.blue400 : Theme.borderGlass
            AppText {
                anchors.centerIn: parent
                text: "?"
                color: tipHover.hovered ? Theme.blue300 : Theme.zinc400
                font.pixelSize: 11
                font.weight: Typography.bold
            }
            HoverHandler { id: tipHover; cursorShape: Qt.PointingHandCursor }
            AppToolTip {
                visible: tipHover.hovered
                text: tipRoot.tipText
            }
        }
    }

    // =========================================================================
    // TOP ACTIONS BAR
    // =========================================================================
    actions: [
        Item {
            visible: page.hasPlans
            implicitWidth: exportBtn.implicitWidth
            implicitHeight: 34

            TactileButton {
                id: exportBtn
                variant: "secondary"
                iconLeft: "book-open"
                iconSize: 13
                text: I18n.t("Експорт плану", "Export plan")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: page.exportMenuOpen = !page.exportMenuOpen
            }

            Rectangle {
                visible: page.exportMenuOpen
                anchors.top: exportBtn.bottom
                anchors.right: exportBtn.right
                anchors.topMargin: 6
                width: 186
                implicitHeight: expCol.implicitHeight + 10
                radius: 8
                color: "#131722"
                border.width: 1
                border.color: Theme.borderGlass
                z: 40

                ColumnLayout {
                    id: expCol
                    anchors.fill: parent
                    anchors.margins: 5
                    spacing: 2

                    AbstractButton {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        onClicked: {
                            page.exportMenuOpen = false
                            const p = studyPlanVM.exportPlanMarkdown(page.plan.id || "")
                            if (p !== "") toast.show(I18n.t("Збережено .MD у Завантаження", "Saved .MD to Downloads"), "success")
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 6; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                        contentItem: AppText { leftPadding: 10; verticalAlignment: Text.AlignVCenter; text: I18n.t("Завантажити .MD", "Download .MD"); font.pixelSize: Typography.xs }
                    }
                    AbstractButton {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        onClicked: {
                            page.exportMenuOpen = false
                            const p = studyPlanVM.exportPlanPdf(page.plan.id || "")
                            if (p !== "") toast.show(I18n.t("Збережено .PDF у Завантаження", "Saved .PDF to Downloads"), "success")
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 6; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                        contentItem: AppText { leftPadding: 10; verticalAlignment: Text.AlignVCenter; text: I18n.t("Завантажити .PDF", "Download .PDF"); font.pixelSize: Typography.xs }
                    }
                }
            }
        },
        TactileButton {
            visible: page.hasPlans
            variant: "secondary"
            iconLeft: "plus"
            iconSize: 13
            text: I18n.t("Новий план", "New plan")
            fontSize: Typography.xs
            implicitHeight: 34
            onClicked: {
                page.exportMenuOpen = false
                studyPlanVM.openCreatePlan()
            }
        },
        TactileButton {
            visible: studyPlanVM.creatingPlan && studyPlanVM.studyPlansCount > 0
            variant: "ghost"
            iconLeft: "rotate-ccw"
            iconSize: 13
            text: I18n.t("До моїх планів", "Back to plans")
            fontSize: Typography.xs
            implicitHeight: 34
            onClicked: studyPlanVM.closeCreatePlan()
        }
    ]

    // =========================================================================
    // 1. EMPTY STATE (No robot icon, calm product styling, concise split copy)
    // =========================================================================
    DarkCard {
        visible: studyPlanVM.studyPlansCount === 0 && !studyPlanVM.creatingPlan
        Layout.fillWidth: true
        Layout.maximumWidth: 540
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 44
        padding: 36

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                width: 48; height: 48; radius: 12
                color: Theme.zinc800
                border.width: 1
                border.color: Theme.borderGlass
                Icon {
                    anchors.centerIn: parent
                    name: "book-open"
                    size: 22
                    color: Theme.blue400
                }
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("Планів навчання ще немає", "No study plans yet")
                font.pixelSize: Typography.lg
                font.weight: Typography.bold
            }

            ColumnLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 3
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("Оберіть напрям та опишіть свій досвід —", "Choose a track and describe your background —")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                AppText {
                    Layout.alignment: Qt.AlignHCenter
                    text: I18n.t("зберемо питання, флеш-картки й план під вашу вакансію.", "we'll assemble questions, flashcards, and a focused plan.")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
            }

            TactileButton {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 6
                variant: "primary"
                iconLeft: "plus"
                iconSize: 14
                text: I18n.t("Створити план навчання", "Create study plan")
                implicitHeight: 40
                leftPadding: 20
                rightPadding: 20
                onClicked: studyPlanVM.openCreatePlan()
            }
        }
    }

    // =========================================================================
    // 2. CREATE PLAN FORM (AI Readiness Gated — never runs silent offline)
    // =========================================================================
    DarkCard {
        visible: studyPlanVM.creatingPlan
        Layout.fillWidth: true
        Layout.maximumWidth: 780
        Layout.alignment: Qt.AlignHCenter
        padding: 24

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                AppText { text: I18n.t("Назва плану (необов'язково)", "Plan title (optional)"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                DarkTextField {
                    Layout.fillWidth: true
                    appearance: "solid"
                    placeholderText: I18n.t("Напр.: Junior Python Developer", "e.g., Junior Python Developer")
                    text: preparationVM.planTitle
                    onTextChanged: preparationVM.planTitle = text
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    AppText { text: I18n.t("Напрям", "Track"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [
                            { value: "frontend", label: "Frontend" },
                            { value: "backend", label: "Backend" },
                            { value: "devops", label: "DevOps" },
                            { value: "qa", label: "QA" },
                            { value: "pm", label: "PM" }
                        ]
                        currentValue: preparationVM.direction
                        onActivated: (v) => preparationVM.direction = v
                    }
                }

                ColumnLayout {
                    Layout.preferredWidth: 230
                    spacing: 6
                    AppText { text: I18n.t("Рівень", "Level"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [
                            { value: "junior", label: "Junior" },
                            { value: "middle", label: "Middle" },
                            { value: "senior", label: "Senior" }
                        ]
                        currentValue: preparationVM.level
                        onActivated: (v) => preparationVM.level = v
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppText {
                        text: I18n.t("Ваші навички, досвід і цільова вакансія", "Your skills, experience, and target vacancy")
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        font.weight: Typography.medium
                    }
                    HelpTip {
                        tipText: I18n.t(
                            "Вкажіть бажану вакансію, фреймворки й бібліотеки, з якими вже працювали, а також теми, у яких ще не впевнені.",
                            "Mention your target role, frameworks you already use, and topics you want to strengthen."
                        )
                    }
                    Item { Layout.fillWidth: true }
                    TactileButton {
                        visible: backendVM.hasUserProfile
                        variant: "ghost"
                        iconLeft: "sticky-note"
                        iconSize: 12
                        text: I18n.t("Підтягнути з профілю", "Fill from profile")
                        fontSize: Typography.tiny
                        implicitHeight: 26
                        onClicked: {
                            const txt = backendVM.userProfileSummaryText()
                            if (txt !== "") preparationVM.userDescription = txt
                        }
                    }
                }

                DarkTextArea {
                    Layout.fillWidth: true
                    implicitHeight: 130
                    placeholderText: I18n.t(
                        "Напр.: Претендую на Junior Python Developer. Знаю Python, FastAPI, базовий SQL та Git. Ще не працював із Docker, Pytest та оптимізацією PostgreSQL…",
                        "e.g., Targeting Junior Python Developer. Comfortable with Python, FastAPI, SQL, Git. Need practice with Docker, Pytest, PostgreSQL indexing…"
                    )
                    text: preparationVM.userDescription
                    onTextChanged: preparationVM.userDescription = text
                }
            }

            AlertBox {
                visible: preparationVM.errorMessage !== ""
                Layout.fillWidth: true
                text: preparationVM.errorMessage
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "primary"
                    text: !page.aiReady
                        ? page.aiNotReadyText
                        : (preparationVM.isAnalyzing ? I18n.t("Формуємо план…", "Building plan…") : I18n.t("Згенерувати план навчання", "Generate study plan"))
                    busy: preparationVM.isAnalyzing
                    enabled: page.aiReady && preparationVM.isValidInput && !preparationVM.isAnalyzing
                    opacity: enabled ? 1.0 : 0.48
                    implicitHeight: 40
                    leftPadding: 18
                    rightPadding: 18
                    onClicked: preparationVM.analyze()
                }
            }
        }
    }

    // =========================================================================
    // 3. SINGLE-SCREEN DASHBOARD (Left Tracker + Right Tabs + Bottom Notes + AI Chat)
    // =========================================================================
    ColumnLayout {
        visible: page.hasPlans
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 12

        // Plan Switcher Row (only when multiple plans exist)
        RowLayout {
            visible: studyPlanVM.studyPlansCount > 1
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: studyPlanVM.studyPlans
                TactileButton {
                    required property var modelData
                    variant: modelData.id === page.plan.id ? "primary" : "secondary"
                    text: modelData.title
                    fontSize: Typography.xs
                    implicitHeight: 30
                    onClicked: studyPlanVM.selectPlan(modelData.id)
                }
            }
            Item { Layout.fillWidth: true }
        }

        // Main Split Row
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            // -----------------------------------------------------------------
            // LEFT TRACKER (~308px)
            // -----------------------------------------------------------------
            Rectangle {
                Layout.preferredWidth: 308
                Layout.fillHeight: true
                radius: Theme.radiusMd
                color: Theme.backgroundCard
                border.width: 1
                border.color: Theme.borderGlass

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 14

                    // Progress ring + Plan title + Edit/Delete
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Canvas {
                            id: ringCanvas
                            width: 56; height: 56
                            property real pct: page.plan.progressPercent || 0
                            Behavior on pct { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
                            onPctChanged: requestPaint()
                            Component.onCompleted: requestPaint()

                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                const cx = width / 2, cy = height / 2, r = 22
                                ctx.lineWidth = 5
                                ctx.strokeStyle = "rgba(255,255,255,0.08)"
                                ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke()
                                ctx.strokeStyle = pct >= 100 ? "#10b981" : "#3b82f6"
                                ctx.lineCap = "round"
                                ctx.beginPath()
                                ctx.arc(cx, cy, r, -Math.PI / 2, -Math.PI / 2 + (Math.PI * 2 * Math.min(100, pct) / 100))
                                ctx.stroke()
                            }

                            MonoText {
                                anchors.centerIn: parent
                                text: Math.round(ringCanvas.pct) + "%"
                                font.pixelSize: Typography.xs
                                font.weight: Typography.bold
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            MonoText {
                                text: ((page.plan.directionLabel || "") + " · " + (page.plan.levelLabel || "")).toUpperCase()
                                color: Theme.zinc400
                                font.pixelSize: Typography.tiny
                            }
                            AppText {
                                Layout.fillWidth: true
                                text: page.plan.title || ""
                                font.pixelSize: Typography.base
                                font.weight: Typography.bold
                                elide: Text.ElideRight
                            }
                        }

                        AbstractButton {
                            width: 26; height: 26
                            onClicked: {
                                page.editTitleText = page.plan.title || ""
                                page.editDescText = page.plan.description || ""
                                page.editingMeta = !page.editingMeta
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            background: Rectangle { radius: 6; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                            contentItem: Icon { anchors.centerIn: parent; name: "pencil"; size: 13; color: Theme.zinc400 }
                        }

                        AbstractButton {
                            width: 26; height: 26
                            onClicked: studyPlanVM.deleteStudyPlan(page.plan.id || "")
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            background: Rectangle { radius: 6; color: parent.hovered ? Theme.alpha("#ef4444", 0.16) : "transparent" }
                            contentItem: Icon { anchors.centerIn: parent; name: "trash-2"; size: 13; color: Theme.zinc400 }
                        }
                    }

                    // Inline edit title/summary
                    ColumnLayout {
                        visible: page.editingMeta
                        Layout.fillWidth: true
                        spacing: 6
                        DarkTextField { Layout.fillWidth: true; appearance: "solid"; text: page.editTitleText; onTextChanged: page.editTitleText = text }
                        DarkTextArea { Layout.fillWidth: true; implicitHeight: 68; text: page.editDescText; onTextChanged: page.editDescText = text }
                        RowLayout {
                            Layout.fillWidth: true
                            Item { Layout.fillWidth: true }
                            TactileButton { variant: "ghost"; text: I18n.t("Скасувати", "Cancel"); fontSize: Typography.tiny; implicitHeight: 26; onClicked: page.editingMeta = false }
                            TactileButton {
                                variant: "primary"
                                text: I18n.t("Зберегти", "Save")
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: {
                                    studyPlanVM.updatePlanMeta(page.plan.id || "", page.editTitleText, page.editDescText)
                                    page.editingMeta = false
                                }
                            }
                        }
                    }

                    // Concise 1-paragraph plan summary
                    AppText {
                        visible: !page.editingMeta && (page.plan.description || "") !== ""
                        Layout.fillWidth: true
                        text: page.plan.description || ""
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                        lineHeight: 1.45
                        wrapMode: Text.WordWrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                    }

                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }

                    // AI Flashcard Sessions List
                    MonoText {
                        caps: true
                        text: I18n.t("Сесії флеш-карток", "Flashcard sessions")
                        color: Theme.zinc500
                        font.pixelSize: Typography.tiny
                    }

                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: sessCol.implicitHeight
                        clip: true

                        ColumnLayout {
                            id: sessCol
                            width: parent.width
                            spacing: 8

                            Repeater {
                                model: page.plan.sessions || []
                                Rectangle {
                                    id: sessCard
                                    required property var modelData
                                    readonly property bool done: Boolean(modelData.completed)
                                    readonly property bool highlighted: studyPlanVM.lastEditedId === modelData.id
                                    Layout.fillWidth: true
                                    implicitHeight: 54
                                    radius: Theme.radiusSm
                                    color: done ? Theme.alpha("#10b981", 0.08) : (sessHover.hovered ? Theme.zinc800 : "#161b26")
                                    border.width: 1
                                    border.color: highlighted ? "#3b82f6" : (done ? Theme.alpha("#10b981", 0.4) : Theme.borderGlass)
                                    Behavior on color { ColorAnimation { duration: 150 } }

                                    HoverHandler { id: sessHover; cursorShape: Qt.PointingHandCursor }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        anchors.topMargin: 8
                                        anchors.bottomMargin: 8
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            AppText {
                                                Layout.fillWidth: true
                                                text: sessCard.modelData.name || ""
                                                font.pixelSize: Typography.xs
                                                font.weight: Typography.semibold
                                                elide: Text.ElideRight
                                            }
                                            MonoText {
                                                text: sessCard.done ? I18n.t("Готово", "Done") : ("+" + (sessCard.modelData.progressWeight || 20) + "%")
                                                color: sessCard.done ? "#6ee7b7" : "#93c5fd"
                                                font.pixelSize: Typography.tiny
                                                font.weight: Typography.bold
                                            }
                                        }
                                        AppText {
                                            text: I18n.t("%1 карток", "%1 cards").arg(sessCard.modelData.cardCount || 5)
                                            color: Theme.zinc400
                                            font.pixelSize: Typography.tiny
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            page.activeSessionObj = sessCard.modelData
                                            page.sessionModalOpen = true
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Interview CTA
                    TactileButton {
                        Layout.fillWidth: true
                        variant: "primary"
                        implicitHeight: 44
                        iconRight: "arrow-right"
                        enabled: page.aiReady
                        opacity: enabled ? 1.0 : 0.48
                        text: !page.aiReady
                            ? page.aiNotReadyText
                            : (page.plan.pinnedGapCount > 0
                                ? I18n.t("Співбесіда за планом (%1 пит.)", "Plan interview (%1 q.)").arg(page.plan.pinnedGapCount)
                                : I18n.t("Співбесіда за планом", "Interview by plan"))
                        onClicked: page.openInterviewModal()
                    }
                }
            }

            // -----------------------------------------------------------------
            // RIGHT WORKSPACE (Top 3 Tabs + Cards + Bottom Notes Dock)
            // -----------------------------------------------------------------
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radiusMd
                color: Theme.backgroundCard
                border.width: 1
                border.color: Theme.borderGlass
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    // Tabs Header + AI Chat Trigger
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        spacing: 8

                        SegmentedControl {
                            compact: true
                            model: [
                                { value: "gaps", label: I18n.t("Не знаю (%1)", "Gaps (%1)").arg((page.plan.gapQuestions || []).length) },
                                { value: "known", label: I18n.t("Маю знати (%1)", "Known (%1)").arg((page.plan.knownQuestions || []).length) },
                                { value: "library", label: I18n.t("Бібліотека (%1)", "Library (%1)").arg((page.plan.topics || []).length) }
                            ]
                            currentValue: page.rightTab
                            onActivated: (v) => page.rightTab = v
                        }

                        Item { Layout.fillWidth: true }

                        TactileButton {
                            variant: page.chatOpen ? "primary" : "secondary"
                            iconLeft: "send"
                            iconSize: 12
                            text: page.chatOpen ? I18n.t("Сховати чат", "Hide chat") : I18n.t("Чат із ШІ", "AI chat")
                            fontSize: Typography.xs
                            implicitHeight: 32
                            enabled: page.aiReady
                            opacity: enabled ? 1.0 : 0.48
                            onClicked: page.chatOpen = !page.chatOpen
                        }
                    }

                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }

                    // Cards Grid Area (Scrollable inside top pane)
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: cardsWrap.implicitHeight + 28
                        clip: true

                        Item {
                            id: cardsWrap
                            width: parent.width
                            implicitHeight: Math.max(gapsGrid.visible ? gapsGrid.implicitHeight : 0,
                                                     knownGrid.visible ? knownGrid.implicitHeight : 0,
                                                     libGrid.visible ? libGrid.implicitHeight : 0)

                            // TAB 1: GAP QUESTIONS
                            GridLayout {
                                id: gapsGrid
                                visible: page.rightTab === "gaps"
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                columns: Math.max(1, Math.min(2, Math.floor(width / 290)))
                                columnSpacing: 10
                                rowSpacing: 10

                                Repeater {
                                    model: page.plan.gapQuestions || []
                                    Rectangle {
                                        id: gapCard
                                        required property var modelData
                                        readonly property bool pinned: Boolean(modelData.pinnedToPrompt)
                                        readonly property bool edited: studyPlanVM.lastEditedId === modelData.id
                                        property bool menuOpen: false
                                        Layout.fillWidth: true
                                        implicitHeight: 112
                                        radius: Theme.radiusSm
                                        color: pinned ? Theme.alpha("#3b82f6", 0.08) : (gapHover.hovered ? "#1a2030" : "#141925")
                                        border.width: 1
                                        border.color: edited ? "#10b981" : (pinned ? Theme.alpha("#3b82f6", 0.5) : Theme.borderGlass)
                                        Behavior on color { ColorAnimation { duration: 150 } }
                                        Behavior on border.color { ColorAnimation { duration: 220 } }

                                        HoverHandler { id: gapHover }

                                        // Subtle left blue accent bar when pinned to interview
                                        Rectangle {
                                            visible: gapCard.pinned
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.topMargin: 8
                                            anchors.bottomMargin: 8
                                            width: 3
                                            radius: 2
                                            color: "#3b82f6"
                                        }

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            anchors.leftMargin: gapCard.pinned ? 15 : 12
                                            spacing: 7

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6
                                                Rectangle { width: 6; height: 6; radius: 3; color: "#ef4444" }
                                                MonoText {
                                                    Layout.fillWidth: true
                                                    text: (gapCard.modelData.tag || "").toUpperCase()
                                                    color: Theme.zinc400
                                                    font.pixelSize: Typography.tiny
                                                    elide: Text.ElideRight
                                                }
                                                AbstractButton {
                                                    id: pinBtn
                                                    width: 26; height: 26
                                                    hoverEnabled: true
                                                    onClicked: studyPlanVM.toggleGapPinned(page.plan.id || "", gapCard.modelData.id)
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle {
                                                        radius: 6
                                                        color: gapCard.pinned
                                                            ? Theme.alpha("#3b82f6", 0.22)
                                                            : (pinBtn.hovered ? Qt.rgba(1,1,1,0.08) : "transparent")
                                                        border.width: 1
                                                        border.color: gapCard.pinned
                                                            ? Theme.alpha("#3b82f6", 0.65)
                                                            : (pinBtn.hovered ? Theme.borderGlass : "transparent")
                                                    }
                                                    contentItem: Icon {
                                                        anchors.centerIn: parent
                                                        name: "pin"
                                                        size: 13
                                                        color: gapCard.pinned ? "#60a5fa" : (pinBtn.hovered ? Theme.zinc200 : Theme.zinc500)
                                                    }
                                                    AppToolTip {
                                                        visible: pinBtn.hovered
                                                        text: gapCard.pinned
                                                            ? I18n.t("Додано у співбесіду", "Added to interview")
                                                            : I18n.t("Додати у співбесіду", "Add to interview")
                                                    }
                                                }
                                                AbstractButton {
                                                    width: 24; height: 24
                                                    opacity: gapHover.hovered || gapCard.menuOpen ? 0.85 : 0.22
                                                    Behavior on opacity { NumberAnimation { duration: 150 } }
                                                    onClicked: gapCard.menuOpen = !gapCard.menuOpen
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.08) : "transparent" }
                                                    contentItem: AppText { horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: "⋯"; color: Theme.zinc300; font.pixelSize: 13 }
                                                }
                                            }

                                            AppText {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                text: gapCard.modelData.question || ""
                                                font.pixelSize: Typography.xs
                                                font.weight: Typography.medium
                                                lineHeight: 1.38
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 3
                                                elide: Text.ElideRight
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: page.openQuestionSpotlight(gapCard.modelData, true)
                                                }
                                            }
                                        }

                                        // Discreet export popover
                                        Rectangle {
                                            visible: gapCard.menuOpen
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            anchors.topMargin: 34
                                            anchors.rightMargin: 10
                                            width: 144
                                            implicitHeight: 66
                                            radius: 8
                                            color: "#131722"
                                            border.width: 1
                                            border.color: Theme.borderGlass
                                            z: 10
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 4
                                                spacing: 2
                                                AbstractButton {
                                                    Layout.fillWidth: true; implicitHeight: 27
                                                    onClicked: {
                                                        gapCard.menuOpen = false
                                                        const p = studyPlanVM.exportPlanCardPng(page.plan.id || "", gapCard.modelData.id)
                                                        if (p !== "") toast.show(I18n.t("Збережено PNG у Завантаження", "Saved PNG to Downloads"), "success")
                                                    }
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                                                    contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Картка .PNG", "Card .PNG"); font.pixelSize: Typography.tiny }
                                                }
                                                AbstractButton {
                                                    Layout.fillWidth: true; implicitHeight: 27
                                                    onClicked: {
                                                        gapCard.menuOpen = false
                                                        const p = studyPlanVM.exportPlanCardPdf(page.plan.id || "", gapCard.modelData.id)
                                                        if (p !== "") toast.show(I18n.t("Збережено PDF у Завантаження", "Saved PDF to Downloads"), "success")
                                                    }
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                                                    contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Картка .PDF", "Card .PDF"); font.pixelSize: Typography.tiny }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // TAB 2: KNOWN QUESTIONS
                            GridLayout {
                                id: knownGrid
                                visible: page.rightTab === "known"
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                columns: Math.max(1, Math.min(2, Math.floor(width / 290)))
                                columnSpacing: 10
                                rowSpacing: 10

                                Repeater {
                                    model: page.plan.knownQuestions || []
                                    Rectangle {
                                        id: knownCard
                                        required property var modelData
                                        readonly property bool edited: studyPlanVM.lastEditedId === modelData.id
                                        property bool menuOpen: false
                                        Layout.fillWidth: true
                                        implicitHeight: 110
                                        radius: Theme.radiusSm
                                        color: kHover.hovered ? "#1a2030" : "#141925"
                                        border.width: 1
                                        border.color: edited ? "#10b981" : Theme.borderGlass
                                        Behavior on color { ColorAnimation { duration: 150 } }

                                        HoverHandler { id: kHover }

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 7

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6
                                                Rectangle { width: 6; height: 6; radius: 3; color: "#10b981" }
                                                MonoText {
                                                    Layout.fillWidth: true
                                                    text: (knownCard.modelData.tag || "").toUpperCase()
                                                    color: Theme.zinc400
                                                    font.pixelSize: Typography.tiny
                                                    elide: Text.ElideRight
                                                }
                                                AbstractButton {
                                                    width: 22; height: 22
                                                    opacity: kHover.hovered || knownCard.menuOpen ? 0.85 : 0.2
                                                    Behavior on opacity { NumberAnimation { duration: 150 } }
                                                    onClicked: knownCard.menuOpen = !knownCard.menuOpen
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.08) : "transparent" }
                                                    contentItem: AppText { horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: "⋯"; color: Theme.zinc300; font.pixelSize: 13 }
                                                }
                                            }

                                            AppText {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                text: knownCard.modelData.question || ""
                                                font.pixelSize: Typography.xs
                                                font.weight: Typography.medium
                                                lineHeight: 1.38
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 3
                                                elide: Text.ElideRight
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: page.openQuestionSpotlight(knownCard.modelData, false)
                                                }
                                            }
                                        }

                                        Rectangle {
                                            visible: knownCard.menuOpen
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            anchors.topMargin: 34
                                            anchors.rightMargin: 10
                                            width: 144
                                            implicitHeight: 66
                                            radius: 8
                                            color: "#131722"
                                            border.width: 1
                                            border.color: Theme.borderGlass
                                            z: 10
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 4
                                                spacing: 2
                                                AbstractButton {
                                                    Layout.fillWidth: true; implicitHeight: 27
                                                    onClicked: {
                                                        knownCard.menuOpen = false
                                                        const p = studyPlanVM.exportPlanCardPng(page.plan.id || "", knownCard.modelData.id)
                                                        if (p !== "") toast.show(I18n.t("Збережено PNG у Завантаження", "Saved PNG to Downloads"), "success")
                                                    }
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                                                    contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Картка .PNG", "Card .PNG"); font.pixelSize: Typography.tiny }
                                                }
                                                AbstractButton {
                                                    Layout.fillWidth: true; implicitHeight: 27
                                                    onClicked: {
                                                        knownCard.menuOpen = false
                                                        const p = studyPlanVM.exportPlanCardPdf(page.plan.id || "", knownCard.modelData.id)
                                                        if (p !== "") toast.show(I18n.t("Збережено PDF у Завантаження", "Saved PDF to Downloads"), "success")
                                                    }
                                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                    background: Rectangle { radius: 5; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                                                    contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Картка .PDF", "Card .PDF"); font.pixelSize: Typography.tiny }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // TAB 3: LIBRARY DIRECT JUMP LINKS
                            GridLayout {
                                id: libGrid
                                visible: page.rightTab === "library"
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                columns: Math.max(1, Math.min(2, Math.floor(width / 290)))
                                columnSpacing: 10
                                rowSpacing: 10

                                Repeater {
                                    model: page.plan.topics || []
                                    Rectangle {
                                        id: libCard
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 82
                                        radius: Theme.radiusSm
                                        color: lHover.hovered ? "#1a2030" : "#141925"
                                        border.width: 1
                                        border.color: lHover.hovered ? Theme.alpha("#3b82f6", 0.5) : Theme.borderGlass
                                        Behavior on color { ColorAnimation { duration: 150 } }

                                        HoverHandler { id: lHover; cursorShape: Qt.PointingHandCursor }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 14
                                            spacing: 12

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 3
                                                RowLayout {
                                                    spacing: 6
                                                    Rectangle { width: 6; height: 6; radius: 3; color: "#3b82f6" }
                                                    MonoText {
                                                        text: (libCard.modelData.category || "").toUpperCase()
                                                        color: Theme.zinc400
                                                        font.pixelSize: Typography.tiny
                                                    }
                                                }
                                                AppText {
                                                    Layout.fillWidth: true
                                                    text: libCard.modelData.title || ""
                                                    font.pixelSize: Typography.sm
                                                    font.weight: Typography.semibold
                                                    elide: Text.ElideRight
                                                }
                                            }

                                            Icon { name: "external-link"; size: 15; color: Theme.blue400 }
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                libraryVM.savedOnly = false
                                                libraryVM.direction = page.plan.direction || "frontend"
                                                libraryVM.topicId = libCard.modelData.topicId || ""
                                                navVM.navigateToLibrary()
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // BOTTOM NOTES DOCK (Always accessible below cards)
                    // ---------------------------------------------------------
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: page.notesCollapsed ? 38 : 164
                        color: "#0e121a"
                        Behavior on Layout.preferredHeight { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

                        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.borderFaint }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 38
                                Layout.leftMargin: 14
                                Layout.rightMargin: 14
                                spacing: 8

                                Icon { name: "sticky-note"; size: 13; color: Theme.blue400 }
                                MonoText {
                                    caps: true
                                    text: I18n.t("Нотатки до плану", "Plan notes")
                                    color: Theme.zinc400
                                    font.pixelSize: Typography.tiny
                                    font.weight: Typography.bold
                                }
                                Item { Layout.fillWidth: true }
                                TactileButton {
                                    variant: "ghost"
                                    text: page.notesCollapsed ? I18n.t("Розгорнути", "Expand") : I18n.t("Згорнути", "Collapse")
                                    fontSize: Typography.tiny
                                    implicitHeight: 24
                                    onClicked: page.notesCollapsed = !page.notesCollapsed
                                }
                            }

                            Item {
                                visible: !page.notesCollapsed
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.leftMargin: 14
                                Layout.rightMargin: 14
                                Layout.bottomMargin: 10

                                DarkTextArea {
                                    id: planNotesArea
                                    anchors.fill: parent
                                    placeholderText: I18n.t("Власні нотатки, конспект або чек-лист повторення…", "Personal notes or review checklist…")
                                    text: page.plan.notes || ""
                                    onTextChanged: {
                                        if (text !== (page.plan.notes || "")) {
                                            noteSaveDebounce.restart()
                                        }
                                    }
                                }

                                Timer {
                                    id: noteSaveDebounce
                                    interval: 450
                                    repeat: false
                                    onTriggered: studyPlanVM.updatePlanNotes(page.plan.id || "", planNotesArea.text)
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // ANIMATED AI MENTOR CHAT DRAWER (Smooth Width & Opacity Slide)
            // -----------------------------------------------------------------
            Rectangle {
                id: chatDrawer
                Layout.preferredWidth: page.chatOpen ? 326 : 0
                Layout.fillHeight: true
                visible: Layout.preferredWidth > 2
                opacity: page.chatOpen ? 1.0 : 0.0
                radius: Theme.radiusMd
                color: "#10141e"
                border.width: page.chatOpen ? 1 : 0
                border.color: Theme.alpha("#3b82f6", 0.3)
                clip: true

                Behavior on Layout.preferredWidth { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: 12
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            AppText { text: I18n.t("Ментор по плану", "Plan mentor"); font.pixelSize: Typography.xs; font.weight: Typography.bold }
                            AppText { text: I18n.t("Поради та редагування наживо", "Advice & live plan edits"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        }
                        TactileButton {
                            variant: "ghost"
                            iconLeft: "x"
                            iconSize: 13
                            implicitHeight: 26
                            onClicked: page.chatOpen = false
                        }
                    }

                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }

                    ListView {
                        id: chatListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.margins: 10
                        spacing: 8
                        clip: true
                        model: studyPlanVM.chatMessages
                        onCountChanged: Qt.callLater(() => positionViewAtEnd())

                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool isUser: modelData.role === "user"
                            width: Math.min(chatListView.width - 14, msgCol.implicitWidth + 22)
                            x: isUser ? chatListView.width - width : 0
                            implicitHeight: msgCol.implicitHeight + 16
                            radius: 10
                            color: isUser ? Theme.alpha("#3b82f6", 0.22) : "#171c28"
                            border.width: 1
                            border.color: isUser ? Theme.alpha("#3b82f6", 0.45) : Theme.borderGlass

                            ColumnLayout {
                                id: msgCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 5
                                AppText {
                                    Layout.maximumWidth: chatListView.width - 36
                                    text: modelData.text || ""
                                    font.pixelSize: Typography.xs
                                    lineHeight: 1.42
                                    wrapMode: Text.WordWrap
                                }
                                Rectangle {
                                    visible: (modelData.action || "") !== ""
                                    implicitWidth: actTxt.implicitWidth + 12
                                    implicitHeight: 20
                                    radius: 5
                                    color: Theme.alpha("#10b981", 0.16)
                                    border.width: 1
                                    border.color: Theme.alpha("#10b981", 0.4)
                                    AppText {
                                        id: actTxt
                                        anchors.centerIn: parent
                                        text: "✓ " + (modelData.action || "")
                                        color: "#6ee7b7"
                                        font.pixelSize: Typography.tiny
                                        font.weight: Typography.semibold
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        visible: studyPlanVM.chatBusy
                        Layout.leftMargin: 12
                        Layout.bottomMargin: 6
                        spacing: 6
                        Spinner { size: 12 }
                        AppText { text: I18n.t("Модель думає…", "Thinking…"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                    }

                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: 10
                        spacing: 6

                        DarkTextField {
                            id: chatInput
                            Layout.fillWidth: true
                            appearance: "solid"
                            placeholderText: I18n.t("Попросіть змінити план…", "Ask to edit the plan…")
                            enabled: page.aiReady && !studyPlanVM.chatBusy
                            Keys.onReturnPressed: {
                                if (text.trim().length > 0) {
                                    studyPlanVM.sendChatMessage(text)
                                    text = ""
                                }
                            }
                        }
                        TactileButton {
                            variant: "primary"
                            iconLeft: "send"
                            iconSize: 13
                            implicitHeight: 34
                            enabled: page.aiReady && !studyPlanVM.chatBusy && chatInput.text.trim().length > 0
                            onClicked: {
                                studyPlanVM.sendChatMessage(chatInput.text)
                                chatInput.text = ""
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID MODAL 1: SPOTLIGHT QUESTION ANSWER READER (Never stretches grid!)
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.answerModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.84)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.answerModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, Math.max(580, spotCol.implicitWidth + 44))
            implicitHeight: spotCol.implicitHeight + 44
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: spotCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 22
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle { width: 7; height: 7; radius: 4; color: page.selectedQuestionIsGap ? "#ef4444" : "#10b981" }
                    MonoText {
                        Layout.fillWidth: true
                        text: ((page.selectedQuestionObj.tag || "") + " · "
                              + (page.selectedQuestionIsGap ? I18n.t("Не знаю", "Gap") : I18n.t("Маю знати", "Known"))).toUpperCase()
                        color: Theme.zinc400
                        font.pixelSize: Typography.tiny
                    }
                    // Discreet export PNG / PDF inside spotlight
                    TactileButton {
                        variant: "ghost"
                        text: "PNG"
                        fontSize: Typography.tiny
                        implicitHeight: 24
                        opacity: 0.65
                        onClicked: {
                            const p = studyPlanVM.exportPlanCardPng(page.plan.id || "", page.selectedQuestionId)
                            if (p !== "") toast.show(I18n.t("Збережено PNG у Завантаження", "Saved PNG to Downloads"), "success")
                        }
                    }
                    TactileButton {
                        variant: "ghost"
                        text: "PDF"
                        fontSize: Typography.tiny
                        implicitHeight: 24
                        opacity: 0.65
                        onClicked: {
                            const p = studyPlanVM.exportPlanCardPdf(page.plan.id || "", page.selectedQuestionId)
                            if (p !== "") toast.show(I18n.t("Збережено PDF у Завантаження", "Saved PDF to Downloads"), "success")
                        }
                    }
                    TactileButton {
                        variant: "ghost"
                        iconLeft: "x"
                        iconSize: 14
                        implicitHeight: 28
                        onClicked: page.answerModalOpen = false
                    }
                }

                AppText {
                    Layout.fillWidth: true
                    text: page.selectedQuestionObj.question || ""
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                    lineHeight: 1.38
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: spotAnsTxt.implicitHeight + 26
                    radius: Theme.radiusSm
                    color: "#0c1018"
                    border.width: 1
                    border.color: Theme.alpha("#3b82f6", 0.25)

                    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 3; radius: 2; color: "#3b82f6" }

                    AppText {
                        id: spotAnsTxt
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 14
                        anchors.topMargin: 12
                        anchors.bottomMargin: 12
                        text: page.selectedQuestionObj.answer || ""
                        color: Theme.zinc200
                        font.pixelSize: Typography.xs
                        lineHeight: 1.52
                        wrapMode: Text.WordWrap
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    TactileButton { variant: "secondary"; text: "← " + I18n.t("Попереднє", "Prev"); fontSize: Typography.xs; implicitHeight: 32; onClicked: page.stepSpotlight(-1) }
                    TactileButton { variant: "secondary"; text: I18n.t("Наступне", "Next") + " →"; fontSize: Typography.xs; implicitHeight: 32; onClicked: page.stepSpotlight(1) }
                    Item { Layout.fillWidth: true }
                    TactileButton {
                        visible: page.selectedQuestionIsGap
                        variant: "secondary"
                        text: I18n.t("Знаю ✓", "Know ✓")
                        fontSize: Typography.xs
                        implicitHeight: 32
                        onClicked: {
                            studyPlanVM.markGapAsKnown(page.plan.id || "", page.selectedQuestionId)
                            page.answerModalOpen = false
                            toast.show(I18n.t("Перенесено у «Маю знати»", "Moved to Known"), "success")
                        }
                    }
                    TactileButton {
                        visible: page.selectedQuestionIsGap
                        variant: Boolean(page.selectedQuestionObj.pinnedToPrompt) ? "primary" : "secondary"
                        text: Boolean(page.selectedQuestionObj.pinnedToPrompt)
                            ? I18n.t("✓ У співбесіді", "✓ In interview")
                            : I18n.t("+ У співбесіду", "+ Interview")
                        fontSize: Typography.xs
                        implicitHeight: 32
                        onClicked: studyPlanVM.toggleGapPinned(page.plan.id || "", page.selectedQuestionId)
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID MODAL 2: INTERVIEW CONFIRMATION + GAP QUESTION PROMPT BUILDER
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.interviewModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.86)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.interviewModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 600)
            height: Math.min(parent.height - 60, ivCol.implicitHeight + 48)
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            Flickable {
                anchors.fill: parent
                anchors.margins: 22
                contentHeight: ivCol.implicitHeight
                clip: true

                ColumnLayout {
                    id: ivCol
                    width: parent.width
                    spacing: 12

                    AppText {
                        text: I18n.t("Розпочати співбесіду за планом", "Start interview from plan")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { k: I18n.t("Напрям", "Track"), v: page.plan.directionLabel || "" },
                                { k: I18n.t("Рівень", "Level"), v: page.plan.levelLabel || "" },
                                { k: I18n.t("План", "Plan"), v: page.plan.title || "" }
                            ]
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 46
                                radius: 8
                                color: "#191f2e"
                                border.width: 1
                                border.color: Theme.borderGlass
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 1
                                    MonoText { text: modelData.k.toUpperCase(); color: Theme.zinc500; font.pixelSize: 9 }
                                    AppText { Layout.fillWidth: true; text: modelData.v; font.pixelSize: Typography.xs; font.weight: Typography.semibold; elide: Text.ElideRight }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        MonoText { caps: true; text: I18n.t("Питання з «Не знаю» для перевірки", "Gap questions to include"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        Item { Layout.fillWidth: true }
                        TactileButton { variant: "ghost"; text: I18n.t("Усі", "All"); fontSize: Typography.tiny; implicitHeight: 24; onClicked: studyPlanVM.setAllGapsPinned(page.plan.id || "", true) }
                        TactileButton { variant: "ghost"; text: I18n.t("Очистити", "Clear"); fontSize: Typography.tiny; implicitHeight: 24; onClicked: studyPlanVM.setAllGapsPinned(page.plan.id || "", false) }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: page.plan.gapQuestions || []
                            Rectangle {
                                required property var modelData
                                readonly property bool checked: Boolean(modelData.pinnedToPrompt)
                                Layout.fillWidth: true
                                implicitHeight: gpRow.implicitHeight + 14
                                radius: 8
                                color: checked ? Theme.alpha("#3b82f6", 0.14) : "#181e2c"
                                border.width: 1
                                border.color: checked ? Theme.alpha("#3b82f6", 0.5) : Theme.borderGlass
                                RowLayout {
                                    id: gpRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 9
                                    spacing: 8
                                    Icon { name: checked ? "circle-check" : "circle-plus"; size: 14; color: checked ? "#60a5fa" : Theme.zinc500 }
                                    AppText { Layout.fillWidth: true; text: "[" + (modelData.tag || "") + "] " + (modelData.question || ""); font.pixelSize: Typography.xs; wrapMode: Text.WordWrap }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: studyPlanVM.toggleGapPinned(page.plan.id || "", modelData.id)
                                }
                            }
                        }
                    }

                    MonoText { caps: true; text: I18n.t("Контекст для інтерв'юера (можна редагувати)", "Interviewer context (editable)"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                    DarkTextArea {
                        Layout.fillWidth: true
                        implicitHeight: 108
                        text: page.interviewPromptText
                        onTextChanged: page.interviewPromptText = text
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Item { Layout.fillWidth: true }
                        TactileButton { variant: "ghost"; text: I18n.t("Скасувати", "Cancel"); implicitHeight: 34; onClicked: page.interviewModalOpen = false }
                        TactileButton {
                            variant: "primary"
                            text: I18n.t("Почати співбесіду", "Start interview")
                            iconRight: "arrow-right"
                            implicitHeight: 34
                            enabled: page.aiReady
                            onClicked: {
                                page.interviewModalOpen = false
                                studyPlanVM.markInterviewCompleted(page.plan.id || "")
                                setupVM.startWithContext(
                                    page.plan.direction || "frontend",
                                    page.plan.level || "junior",
                                    settingsVM.modelLanguage || "uk",
                                    page.interviewPromptText
                                )
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID MODAL 3: FLASHCARD SESSION LAUNCH / COMPLETE
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.sessionModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.84)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.sessionModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, Math.max(540, smCol.implicitWidth + 44))
            implicitHeight: smCol.implicitHeight + 44
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: smCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 21
                spacing: 12

                AppText {
                    text: page.activeSessionObj.name || I18n.t("Сесія флеш-карток", "Flashcard session")
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                }
                AppText {
                    Layout.fillWidth: true
                    text: Boolean(page.activeSessionObj.completed)
                        ? I18n.t("Цю сесію вже пройдено. Можна повторити картки ще раз.", "This session is already completed. You can practice it again.")
                        : I18n.t("Пройдіть картки цієї сесії, щоб додати +%1% до прогресу плану.", "Practice this session's flashcards to add +%1% to your plan progress.")
                              .arg(page.activeSessionObj.progressWeight || 20)
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    TactileButton {
                        variant: "ghost"
                        text: I18n.t("Скасувати", "Cancel")
                        implicitHeight: 34
                        onClicked: page.sessionModalOpen = false
                    }
                    Item { Layout.fillWidth: true }
                    TactileButton {
                        variant: "secondary"
                        visible: !Boolean(page.activeSessionObj.completed)
                        text: I18n.t("Позначити пройденою", "Mark done")
                        fontSize: Typography.xs
                        implicitHeight: 34
                        onClicked: {
                            studyPlanVM.markSessionCompleted(page.plan.id || "", page.activeSessionObj.id || "")
                            page.sessionModalOpen = false
                            toast.show(I18n.t("Прогрес плану оновлено", "Plan progress updated"), "success")
                        }
                    }
                    TactileButton {
                        variant: "primary"
                        text: I18n.t("Почати картки", "Start cards")
                        iconRight: "arrow-right"
                        fontSize: Typography.xs
                        implicitHeight: 34
                        onClicked: {
                            const fId = page.plan.folderId || ""
                            studyPlanVM.markSessionCompleted(page.plan.id || "", page.activeSessionObj.id || "")
                            page.sessionModalOpen = false
                            if (fId !== "") {
                                trainingVM.startSessionForFolder(fId)
                            } else {
                                trainingVM.direction = page.plan.direction || "all"
                                trainingVM.level = page.plan.level || "all"
                                trainingVM.startSession()
                            }
                            navVM.navigateToTraining()
                        }
                    }
                }
            }
        }
    }
}
