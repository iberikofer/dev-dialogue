pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Redesigned Training screen (minimalist within Dev Dialogue Theme):
// - Tab 1 ("Start"): track, level, question kind (Any / Base / Cases / AI Case from Base),
//   custom folder include/exclude filter, session card count.
// - Tab 2 ("Vault"): animated volumetric 3D boxes for system statuses (Known, Review, Unseen, AI)
//   and user custom folders; hovering opens the 3D lid, fans cards out, and reveals description.
// - Active Session: 3D-flippable flashcard with immediately visible inline note & quick folder tags.
// - AI Generator Modal: create up to 20 custom flashcards persisted across app updates.
AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: !trainingVM.sessionActive
    title: I18n.t("Тренування", "Practice")
    subtitle: trainingVM.sessionActive
        ? (trainingVM.sessionCompleted
            ? I18n.t("Підсумок сесії та повторення складних карток.", "Session summary and review of difficult cards.")
            : I18n.t("Перевертайте картку, ведіть нотатку прямо на ній і позначайте свій прогрес.",
                     "Flip the card, edit your note right on it, and mark your recall."))
        : I18n.t("Усього %1 карток · %2 вивчено · %3 не знаю · %4 нових",
                 "%1 total cards · %2 known · %3 review · %4 new")
            .arg(trainingVM.totalBankCount)
            .arg(trainingVM.knownBankCount)
            .arg(trainingVM.reviewBankCount)
            .arg(trainingVM.unseenBankCount)
    badgeText: ""

    property string activeTab: "start" // "start" | "vault"
    property string openedBoxId: ""
    property string openedBoxName: ""
    property string openedBoxDesc: ""
    property bool openedBoxIsCustom: false
    property string vaultSearchText: ""
    property int vaultRefreshRev: 0

    // Modals
    property bool aiModalOpen: false
    property bool folderModalOpen: false

    // AI modal form state
    property string aiTrack: "backend"
    property string aiLevel: "middle"
    property string aiKind: "any"
    property int aiCount: 5
    property string aiTargetFolderId: ""
    property var aiSelectedMap: ({})

    // Folder modal form state
    property string newFolderColor: "#06b6d4"

    Connections {
        target: trainingVM
        function onVaultChanged() {
            page.vaultRefreshRev++
        }
        function onGenerationChanged() {
            const list = trainingVM.generatedDraftCards
            let map = {}
            for (let i = 0; i < list.length; ++i) {
                map[i] = true
            }
            page.aiSelectedMap = map
        }
    }

    readonly property var trackOptions: [
        { id: "all",      label: I18n.t("Усі", "All") },
        { id: "frontend", label: "Frontend" },
        { id: "backend",  label: "Backend" },
        { id: "devops",   label: "DevOps" },
        { id: "qa",       label: "QA" },
        { id: "pm",       label: "PM" }
    ]

    readonly property var levelOptions: [
        { id: "all",    label: I18n.t("Усі", "All") },
        { id: "junior", label: "Junior" },
        { id: "middle", label: "Middle" },
        { id: "senior", label: "Senior" }
    ]

    readonly property var kindOptions: [
        { id: "any",       label: I18n.t("Будь-який", "Any") },
        { id: "classic",   label: I18n.t("Питання з бази", "Base questions") },
        { id: "cases",     label: I18n.t("Практичні кейси", "Practical cases") },
        { id: "transform", label: I18n.t("Кейс із бази (ШІ)", "AI case from base") }
    ]

    readonly property var countOptions: [
        { val: 5,  label: "5" },
        { val: 10, label: "10" },
        { val: 15, label: "15" },
        { val: 20, label: "20" },
        { val: 0,  label: I18n.t("Усі", "All") }
    ]

    readonly property var folderColors: [
        { hex: "#06b6d4", label: I18n.t("Бірюзовий", "Cyan") },
        { hex: "#8b5cf6", label: I18n.t("Фіолетовий", "Violet") },
        { hex: "#10b981", label: I18n.t("Смарагдовий", "Emerald") },
        { hex: "#f59e0b", label: I18n.t("Бурштиновий", "Amber") },
        { hex: "#3b82f6", label: I18n.t("Синій", "Blue") }
    ]

    actions: [
        TactileButton {
            visible: !trainingVM.sessionActive
            variant: "secondary"
            iconLeft: "bot"
            text: I18n.t("Створити з ШІ", "Create with AI")
            implicitHeight: 38
            onClicked: {
                trainingVM.clearGeneratedDraft()
                page.aiModalOpen = true
            }
        },
        TactileButton {
            visible: trainingVM.sessionActive
            variant: "secondary"
            iconLeft: "rotate-ccw"
            text: I18n.t("Назад", "Back")
            implicitHeight: 38
            onClicked: trainingVM.exitSession()
        }
    ]

    // Reusable minimalist filter pill button
    component FilterPill: TactileButton {
        property bool activePill: false
        property bool excludeTone: false
        variant: activePill ? (excludeTone ? "danger" : "primary") : "secondary"
        fontSize: Typography.xs
        implicitHeight: 32
        leftPadding: 13
        rightPadding: 13
    }

    // =========================================================================
    // VOLUMETRIC 3D BOX COMPONENT (isometric canvas crate + animated lid + fanning cards)
    // =========================================================================
    component VaultBox3D: Rectangle {
        id: boxRoot
        property string boxId: ""
        property string boxName: ""
        property string boxDesc: ""
        property string boxColor: "#3b82f6"
        property int boxCount: 0
        property bool isSystem: true
        signal opened()

        property real openAmount: boxHover.hovered ? 1.0 : 0.0
        Behavior on openAmount {
            NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
        }
        onOpenAmountChanged: crateCanvas.requestPaint()
        onBoxColorChanged: crateCanvas.requestPaint()
        onBoxCountChanged: crateCanvas.requestPaint()

        implicitHeight: 224
        radius: Theme.radiusLg
        color: Theme.backgroundCard
        border.width: 1
        border.color: boxHover.hovered ? boxColor : Theme.borderGlass
        scale: boxHover.pressed ? 0.985 : (boxHover.hovered ? 1.015 : 1.0)
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 200 } }

        HoverHandler { id: boxHover }
        TapHandler { onTapped: boxRoot.opened() }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 4

            // Isometric 3D Box Stage
            Canvas {
                id: crateCanvas
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 144
                implicitHeight: 112

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    const t = boxRoot.openAmount
                    const accent = boxRoot.boxColor
                    const cx = width / 2
                    const baseY = 92 - t * 4

                    // 1. Soft colored floor shadow
                    const grad = ctx.createRadialGradient(cx, 100, 6, cx, 100, 48 + t * 8)
                    grad.addColorStop(0, Qt.rgba(0, 0, 0, 0.55))
                    grad.addColorStop(1, "transparent")
                    ctx.fillStyle = grad
                    ctx.beginPath()
                    ctx.ellipse(cx - 50, 86, 100, 24, 0, 0, Math.PI * 2)
                    ctx.fill()

                    // Isometric box geometry
                    const dx = 40
                    const dy = 18
                    const h = 38

                    const topCenterX = cx
                    const topCenterY = baseY - h - dy

                    // 2. Inside dark cavity (visible when lid lifts)
                    ctx.fillStyle = "#0a0d14"
                    ctx.beginPath()
                    ctx.moveTo(cx, baseY - h - 2 * dy)
                    ctx.lineTo(cx + dx, baseY - h - dy)
                    ctx.lineTo(cx, baseY - h)
                    ctx.lineTo(cx - dx, baseY - h - dy)
                    ctx.closePath()
                    ctx.fill()

                    // Inner accent glow when open
                    if (t > 0.05) {
                        const glow = ctx.createRadialGradient(cx, baseY - h - dy, 2, cx, baseY - h - dy, 36)
                        glow.addColorStop(0, accent)
                        glow.addColorStop(1, "transparent")
                        ctx.globalAlpha = 0.35 * t
                        ctx.fillStyle = glow
                        ctx.beginPath()
                        ctx.ellipse(cx - 32, baseY - h - dy - 16, 64, 32, 0, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.globalAlpha = 1.0
                    }

                    // 3. Fanning flashcards rising out of the open box
                    const cardsSpec = [
                        { ox: -14, rot: -0.22 * t, lift: 22 * t, fill: "#1e2638" },
                        { ox: 12,  rot:  0.20 * t, lift: 18 * t, fill: "#263047" },
                        { ox: 0,   rot:  0.03 * t, lift: 29 * t, fill: "#2e3b57" }
                    ]
                    for (let i = 0; i < cardsSpec.length; ++i) {
                        const cs = cardsSpec[i]
                        ctx.save()
                        ctx.translate(cx + cs.ox * (0.4 + 0.6 * t), baseY - h - dy + 4 - cs.lift)
                        ctx.rotate(cs.rot)
                        ctx.fillStyle = cs.fill
                        ctx.strokeStyle = "rgba(255,255,255,0.22)"
                        ctx.lineWidth = 1
                        ctx.beginPath()
                        ctx.roundedRect(-20, -16, 40, 28, 5, 5)
                        ctx.fill()
                        ctx.stroke()
                        // tiny text lines on mini card
                        ctx.fillStyle = i === 2 ? accent : "rgba(255,255,255,0.25)"
                        ctx.fillRect(-13, -8, 18, 2.5)
                        ctx.fillStyle = "rgba(255,255,255,0.16)"
                        ctx.fillRect(-13, -2, 24, 2)
                        ctx.restore()
                    }

                    // 4. Left isometric wall (brighter)
                    const leftGrad = ctx.createLinearGradient(cx - dx, baseY - h - dy, cx, baseY)
                    leftGrad.addColorStop(0, "#1c2233")
                    leftGrad.addColorStop(1, "#121622")
                    ctx.fillStyle = leftGrad
                    ctx.strokeStyle = accent
                    ctx.lineWidth = 1.2
                    ctx.beginPath()
                    ctx.moveTo(cx - dx, baseY - h - dy)
                    ctx.lineTo(cx, baseY - h)
                    ctx.lineTo(cx, baseY)
                    ctx.lineTo(cx - dx, baseY - dy)
                    ctx.closePath()
                    ctx.fill()
                    ctx.globalAlpha = 0.65
                    ctx.stroke()
                    ctx.globalAlpha = 1.0

                    // 5. Right isometric wall (darker shaded)
                    const rightGrad = ctx.createLinearGradient(cx, baseY - h, cx + dx, baseY)
                    rightGrad.addColorStop(0, "#151a27")
                    rightGrad.addColorStop(1, "#0d1018")
                    ctx.fillStyle = rightGrad
                    ctx.beginPath()
                    ctx.moveTo(cx, baseY - h)
                    ctx.lineTo(cx + dx, baseY - h - dy)
                    ctx.lineTo(cx + dx, baseY - dy)
                    ctx.lineTo(cx, baseY)
                    ctx.closePath()
                    ctx.fill()
                    ctx.globalAlpha = 0.45
                    ctx.stroke()
                    ctx.globalAlpha = 1.0

                    // Accent stripe on left front edge
                    ctx.fillStyle = accent
                    ctx.globalAlpha = 0.26 + 0.16 * t
                    ctx.beginPath()
                    ctx.moveTo(cx - dx, baseY - h - dy)
                    ctx.lineTo(cx, baseY - h)
                    ctx.lineTo(cx, baseY - h + 7)
                    ctx.lineTo(cx - dx, baseY - h - dy + 7)
                    ctx.closePath()
                    ctx.fill()
                    ctx.globalAlpha = 1.0

                    // 6. Animated hinged 3D Lid (tilts back along the back-left edge)
                    ctx.save()
                    const lidLiftY = -t * 16
                    const lidShiftX = -t * 7
                    const lidSquash = 1.0 - t * 0.58
                    ctx.translate(cx + lidShiftX, baseY - h - dy + lidLiftY)
                    ctx.scale(1.0, lidSquash)
                    const lidGrad = ctx.createLinearGradient(-dx, -dy, dx, dy)
                    lidGrad.addColorStop(0, "#263047")
                    lidGrad.addColorStop(1, "#181f30")
                    ctx.fillStyle = lidGrad
                    ctx.strokeStyle = accent
                    ctx.lineWidth = 1.3
                    ctx.beginPath()
                    ctx.moveTo(0, -dy - 2)
                    ctx.lineTo(dx + 2, 0)
                    ctx.lineTo(0, dy + 2)
                    ctx.lineTo(-dx - 2, 0)
                    ctx.closePath()
                    ctx.fill()
                    ctx.globalAlpha = 0.85
                    ctx.stroke()
                    ctx.globalAlpha = 1.0
                    ctx.restore()

                    // 7. Count pill badge floating on front corner
                    ctx.fillStyle = "#0e121b"
                    ctx.strokeStyle = accent
                    ctx.lineWidth = 1.2
                    ctx.beginPath()
                    ctx.roundedRect(cx - 18, baseY - 22, 36, 20, 10, 10)
                    ctx.fill()
                    ctx.stroke()
                    ctx.fillStyle = "#ffffff"
                    ctx.font = "bold 11px 'Segoe UI'"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText(String(boxRoot.boxCount), cx, baseY - 11.5)
                }
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                text: boxRoot.boxName
                font.pixelSize: Typography.base
                font.weight: Typography.semibold
            }

            MonoText {
                Layout.alignment: Qt.AlignHCenter
                text: I18n.t("%1 карток", "%1 cards").arg(boxRoot.boxCount)
                color: Theme.zinc400
                font.pixelSize: Typography.tiny
            }

            AppText {
                Layout.fillWidth: true
                Layout.topMargin: 4
                horizontalAlignment: Text.AlignHCenter
                text: boxRoot.boxDesc
                color: Theme.zinc400
                font.pixelSize: Typography.tiny
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                opacity: boxHover.hovered ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 200 } }
            }
        }
    }

    // =========================================================================
    // TOP SEGMENTED SWITCHER (Start vs Vault)
    // =========================================================================
    RowLayout {
        visible: !trainingVM.sessionActive
        Layout.fillWidth: true
        spacing: 8

        Rectangle {
            implicitHeight: 38
            implicitWidth: segRow.implicitWidth + 8
            radius: Theme.radiusMd
            color: Theme.backgroundCard
            border.width: 1
            border.color: Theme.borderGlass

            RowLayout {
                id: segRow
                anchors.centerIn: parent
                spacing: 4

                TactileButton {
                    variant: page.activeTab === "start" ? "primary" : "ghost"
                    text: I18n.t("Старт", "Start")
                    fontSize: Typography.xs
                    implicitHeight: 30
                    leftPadding: 16
                    rightPadding: 16
                    onClicked: page.activeTab = "start"
                }
                TactileButton {
                    variant: page.activeTab === "vault" ? "primary" : "ghost"
                    text: I18n.t("Сховище", "Vault")
                    fontSize: Typography.xs
                    implicitHeight: 30
                    leftPadding: 16
                    rightPadding: 16
                    onClicked: {
                        page.openedBoxId = ""
                        page.activeTab = "vault"
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        TactileButton {
            visible: page.activeTab === "vault" && page.openedBoxId === ""
            variant: "secondary"
            iconLeft: "plus"
            text: I18n.t("Нова папка", "New folder")
            fontSize: Typography.xs
            implicitHeight: 34
            onClicked: page.folderModalOpen = true
        }
    }

    // =========================================================================
    // TAB 1: MINIMALIST RUN SETUP
    // =========================================================================
    DarkCard {
        visible: !trainingVM.sessionActive && page.activeTab === "start"
        Layout.fillWidth: true
        Layout.maximumWidth: 860
        padding: 24

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            // Row 1: Track
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppText {
                    Layout.preferredWidth: 140
                    text: I18n.t("Напрям", "Track")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.trackOptions
                        FilterPill {
                            required property var modelData
                            text: modelData.label
                            activePill: trainingVM.direction === modelData.id
                            onClicked: trainingVM.direction = modelData.id
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

            // Row 2: Level
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppText {
                    Layout.preferredWidth: 140
                    text: I18n.t("Складність", "Level")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.levelOptions
                        FilterPill {
                            required property var modelData
                            text: modelData.label
                            activePill: trainingVM.level === modelData.id
                            onClicked: trainingVM.level = modelData.id
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

            // Row 3: Question Kind
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppText {
                    Layout.preferredWidth: 140
                    text: I18n.t("Вид питань", "Question type")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.kindOptions
                        FilterPill {
                            required property var modelData
                            text: modelData.label
                            activePill: trainingVM.questionKind === modelData.id
                            onClicked: trainingVM.questionKind = modelData.id
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

            // Row 4: Folders filter (All / Only selected / Except selected)
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppText {
                    Layout.preferredWidth: 140
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 6
                    text: I18n.t("Папки", "Folders")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        FilterPill {
                            text: I18n.t("Усі картки", "All cards")
                            activePill: trainingVM.folderFilterMode === "all"
                            onClicked: trainingVM.folderFilterMode = "all"
                        }
                        FilterPill {
                            text: I18n.t("Тільки з обраних", "Only selected folders")
                            activePill: trainingVM.folderFilterMode === "only"
                            onClicked: trainingVM.folderFilterMode = "only"
                        }
                        FilterPill {
                            text: I18n.t("Усі, окрім обраних", "All except selected")
                            activePill: trainingVM.folderFilterMode === "except"
                            excludeTone: true
                            onClicked: trainingVM.folderFilterMode = "except"
                        }
                    }

                    Flow {
                        visible: trainingVM.folderFilterMode !== "all"
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: trainingVM.customFolders
                            FilterPill {
                                required property var modelData
                                readonly property bool picked: trainingVM.selectedFolderIds.indexOf(modelData.id) >= 0
                                text: (trainingVM.folderFilterMode === "except" && picked ? "✕ " : "")
                                    + modelData.name + " (" + modelData.count + ")"
                                activePill: picked
                                excludeTone: trainingVM.folderFilterMode === "except"
                                onClicked: trainingVM.toggleSelectedFolder(modelData.id)
                            }
                        }

                        AppText {
                            visible: trainingVM.customFolders.length === 0
                            text: I18n.t("Створіть власну папку у вкладці «Сховище».", "Create a folder in the Vault tab.")
                            color: Theme.zinc500
                            font.pixelSize: Typography.xs
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

            // Row 5: Session count
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                AppText {
                    Layout.preferredWidth: 140
                    text: I18n.t("Кількість карток", "Card count")
                    color: Theme.zinc400
                    font.pixelSize: Typography.sm
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.countOptions
                        FilterPill {
                            required property var modelData
                            text: modelData.label
                            activePill: trainingVM.sessionLimit === modelData.val
                            onClicked: trainingVM.sessionLimit = modelData.val
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

            // Footer summary + Launch CTA
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Знайдено %1 карток · у сесію піде %2", "Found %1 cards · %2 in session")
                        .arg(trainingVM.deckTotalCount)
                        .arg(trainingVM.sessionPlannedCount)
                    color: Theme.zinc300
                    font.pixelSize: Typography.sm
                }

                TactileButton {
                    variant: "primary"
                    iconRight: "arrow-right"
                    text: I18n.t("Почати тренування", "Start training")
                    implicitHeight: 42
                    leftPadding: 20
                    rightPadding: 20
                    glow: true
                    enabled: trainingVM.sessionPlannedCount > 0
                    onClicked: trainingVM.startSession()
                }
            }
        }
    }

    // =========================================================================
    // TAB 2: ANIMATED 3D BOXES VAULT & OPENED BOX VIEW
    // =========================================================================
    ColumnLayout {
        visible: !trainingVM.sessionActive && page.activeTab === "vault"
        Layout.fillWidth: true
        spacing: 20

        // Overview: System 3D Boxes + Custom Folder 3D Boxes
        ColumnLayout {
            visible: page.openedBoxId === ""
            Layout.fillWidth: true
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                MonoText {
                    caps: true
                    text: I18n.t("Системні коробочки", "System boxes")
                    font.weight: Typography.semibold
                }
                Item { Layout.fillWidth: true }
                AppText {
                    text: I18n.t("Наведіть для опису · клікніть, щоб відкрити", "Hover for description · click to open")
                    color: Theme.zinc500
                    font.pixelSize: Typography.tiny
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: width > 860 ? 4 : (width > 540 ? 2 : 1)
                columnSpacing: 16
                rowSpacing: 16

                Repeater {
                    model: trainingVM.systemBoxes
                    VaultBox3D {
                        required property var modelData
                        Layout.fillWidth: true
                        boxId: modelData.id
                        boxName: modelData.name
                        boxDesc: modelData.description
                        boxColor: modelData.color
                        boxCount: modelData.count
                        isSystem: true
                        onOpened: {
                            page.openedBoxId = modelData.id
                            page.openedBoxName = modelData.name
                            page.openedBoxDesc = modelData.description
                            page.openedBoxIsCustom = false
                            page.vaultSearchText = ""
                        }
                    }
                }
            }

            MonoText {
                Layout.topMargin: 8
                caps: true
                text: I18n.t("Мої папки", "My folders")
                font.weight: Typography.semibold
            }

            GridLayout {
                Layout.fillWidth: true
                columns: width > 860 ? 4 : (width > 540 ? 2 : 1)
                columnSpacing: 16
                rowSpacing: 16

                Repeater {
                    model: trainingVM.customFolders
                    VaultBox3D {
                        required property var modelData
                        Layout.fillWidth: true
                        boxId: modelData.id
                        boxName: modelData.name
                        boxDesc: modelData.description
                        boxColor: modelData.color
                        boxCount: modelData.count
                        isSystem: false
                        onOpened: {
                            page.openedBoxId = modelData.id
                            page.openedBoxName = modelData.name
                            page.openedBoxDesc = modelData.description
                            page.openedBoxIsCustom = true
                            page.vaultSearchText = ""
                        }
                    }
                }

                // "+ Create Folder" card
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 224
                    radius: Theme.radiusLg
                    color: addFolderHover.hovered ? Theme.alpha(Theme.blue500, 0.08) : "transparent"
                    border.width: 1.5
                    border.color: addFolderHover.hovered ? Theme.blue400 : Theme.borderGlass

                    HoverHandler { id: addFolderHover }
                    TapHandler { onTapped: page.folderModalOpen = true }

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 8
                        Icon {
                            Layout.alignment: Qt.AlignHCenter
                            name: "plus"
                            size: 26
                            color: addFolderHover.hovered ? Theme.blue400 : Theme.zinc400
                        }
                        AppText {
                            Layout.alignment: Qt.AlignHCenter
                            text: I18n.t("Створити папку", "Create folder")
                            font.weight: Typography.semibold
                            color: addFolderHover.hovered ? Theme.textPrimary : Theme.zinc300
                        }
                        AppText {
                            Layout.alignment: Qt.AlignHCenter
                            text: I18n.t("Згрупуйте потрібні картки", "Group selected flashcards")
                            color: Theme.zinc500
                            font.pixelSize: Typography.tiny
                        }
                    }
                }
            }
        }

        // Inside an Opened Box
        ColumnLayout {
            visible: page.openedBoxId !== ""
            Layout.fillWidth: true
            spacing: 14

            readonly property var boxCards: {
                void(page.vaultRefreshRev)
                if (page.openedBoxId === "") return []
                const all = trainingVM.cardsForBox(page.openedBoxId)
                const q = page.vaultSearchText.trim().toLowerCase()
                if (q === "") return all
                let res = []
                for (let i = 0; i < all.length; ++i) {
                    const c = all[i]
                    if ((c.question || "").toLowerCase().indexOf(q) >= 0
                        || (c.answer || "").toLowerCase().indexOf(q) >= 0
                        || (c.note || "").toLowerCase().indexOf(q) >= 0) {
                        res.push(c)
                    }
                }
                return res
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                TactileButton {
                    variant: "secondary"
                    iconLeft: "rotate-ccw"
                    text: I18n.t("Усі коробочки", "All boxes")
                    fontSize: Typography.xs
                    implicitHeight: 34
                    onClicked: page.openedBoxId = ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    AppText {
                        text: page.openedBoxName + " (" + parent.parent.parent.boxCards.length + ")"
                        font.pixelSize: Typography.lg
                        font.weight: Typography.bold
                    }
                    AppText {
                        text: page.openedBoxDesc
                        color: Theme.zinc400
                        font.pixelSize: Typography.xs
                    }
                }

                DarkTextField {
                    Layout.preferredWidth: 220
                    text: page.vaultSearchText
                    onTextChanged: page.vaultSearchText = text
                    placeholderText: I18n.t("Пошук у коробці…", "Search box…")
                }

                TactileButton {
                    variant: "primary"
                    iconRight: "arrow-right"
                    text: I18n.t("Тренувати коробку", "Train this box")
                    fontSize: Typography.xs
                    implicitHeight: 36
                    enabled: parent.parent.boxCards.length > 0
                    onClicked: trainingVM.startSessionForBox(page.openedBoxId)
                }

                TactileButton {
                    visible: page.openedBoxIsCustom
                    variant: "danger"
                    iconLeft: "trash-2"
                    text: ""
                    implicitWidth: 36
                    implicitHeight: 36
                    onClicked: {
                        const fid = page.openedBoxId
                        page.openedBoxId = ""
                        trainingVM.deleteFolder(fid)
                    }
                }
            }

            DarkCard {
                visible: parent.boxCards.length === 0
                Layout.fillWidth: true
                padding: 28
                AppText {
                    anchors.centerIn: parent
                    text: I18n.t("У цій коробочці поки немає карток.", "No cards in this box yet.")
                    color: Theme.zinc400
                }
            }

            Repeater {
                model: parent.boxCards
                DarkCard {
                    id: vaultRowCard
                    required property var modelData
                    Layout.fillWidth: true
                    padding: 16

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            AppText {
                                Layout.fillWidth: true
                                text: vaultRowCard.modelData.baseQuestion || vaultRowCard.modelData.question
                                font.weight: Typography.semibold
                                font.pixelSize: Typography.sm
                                wrapMode: Text.WordWrap
                            }

                            TactileButton {
                                variant: vaultRowCard.modelData.status === "known" ? "primary" : "secondary"
                                text: I18n.t("Знаю", "Known")
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: trainingVM.setCardStatusDirect(vaultRowCard.modelData.id, "known")
                            }

                            TactileButton {
                                variant: vaultRowCard.modelData.status === "review" ? "danger" : "secondary"
                                text: I18n.t("Не знаю", "Review")
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: trainingVM.setCardStatusDirect(vaultRowCard.modelData.id, "review")
                            }

                            TactileButton {
                                visible: vaultRowCard.modelData.isCustom === true
                                variant: "ghost"
                                iconLeft: "trash-2"
                                iconSize: 13
                                text: ""
                                implicitWidth: 28
                                implicitHeight: 26
                                onClicked: trainingVM.deleteCustomCard(vaultRowCard.modelData.id)
                            }
                        }

                        AppText {
                            Layout.fillWidth: true
                            text: vaultRowCard.modelData.answer || ""
                            color: Theme.zinc300
                            font.pixelSize: Typography.xs
                            wrapMode: Text.WordWrap
                        }

                        Rectangle {
                            visible: (vaultRowCard.modelData.note || "") !== ""
                            Layout.fillWidth: true
                            implicitHeight: notePreviewTxt.implicitHeight + 12
                            radius: Theme.radiusSm
                            color: Theme.alpha(Theme.zinc800, 0.5)
                            border.width: 1
                            border.color: Theme.borderSubtle
                            AppText {
                                id: notePreviewTxt
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 8
                                text: I18n.t("Нотатка: ", "Note: ") + (vaultRowCard.modelData.note || "")
                                color: Theme.zinc200
                                font.pixelSize: Typography.tiny
                                wrapMode: Text.WordWrap
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Badge { tone: "blue"; text: vaultRowCard.modelData.directionTitle || ""; fontSize: Typography.tiny }
                            Badge { tone: "neutral"; text: vaultRowCard.modelData.levelLabel || ""; fontSize: Typography.tiny }
                            Badge {
                                visible: vaultRowCard.modelData.isCustom === true
                                tone: "emerald"
                                text: I18n.t("Моя (ШІ)", "My AI card")
                                fontSize: Typography.tiny
                            }

                            Repeater {
                                model: trainingVM.customFolders
                                TactileButton {
                                    required property var modelData
                                    readonly property bool inFolder: (vaultRowCard.modelData.folders || []).indexOf(modelData.id) >= 0
                                    variant: inFolder ? "primary" : "ghost"
                                    text: (inFolder ? "✓ " : "+ ") + modelData.name
                                    fontSize: Typography.tiny
                                    implicitHeight: 24
                                    leftPadding: 8
                                    rightPadding: 8
                                    onClicked: trainingVM.toggleCardInFolder(vaultRowCard.modelData.id, modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // ACTIVE SESSION: 3D FLIP FLASHCARD + INLINE VISIBLE NOTE
    // =========================================================================
    ColumnLayout {
        visible: trainingVM.sessionActive && !trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.maximumWidth: 780
        Layout.alignment: Qt.AlignHCenter
        spacing: 14

        // Progress header
        RowLayout {
            Layout.fillWidth: true
            MonoText {
                text: I18n.t("Картка %1 з %2", "Card %1 of %2")
                    .arg(trainingVM.currentIndex + 1)
                    .arg(trainingVM.totalCount)
                color: Theme.zinc400
                font.pixelSize: Typography.xs
            }
            Item { Layout.fillWidth: true }
            Badge {
                visible: trainingVM.currentCard.showingCase === true
                tone: "blue"
                text: I18n.t("Практичний кейс", "Practical case")
                fontSize: Typography.tiny
            }
            Badge {
                tone: "neutral"
                text: (trainingVM.currentCard.directionTitle || "") + " · " + (trainingVM.currentCard.levelLabel || "")
                fontSize: Typography.tiny
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 4
            radius: 2
            color: Theme.zinc800
            Rectangle {
                width: trainingVM.totalCount > 0 ? parent.width * ((trainingVM.currentIndex + 1) / trainingVM.totalCount) : 0
                height: parent.height
                radius: 2
                color: Theme.blue500
                Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            }
        }

        // 3D Flippable Card Container
        Item {
            id: flipContainer
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 360

            property real flipAngle: trainingVM.answerRevealed ? 180 : 0
            Behavior on flipAngle {
                NumberAnimation { duration: 420; easing.type: Easing.InOutCubic }
            }

            readonly property bool showingBack: flipAngle >= 90

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusLg
                color: flipContainer.showingBack ? Theme.alpha(Theme.blue500, 0.06) : Theme.backgroundCard
                border.width: 1
                border.color: flipContainer.showingBack ? Theme.alpha(Theme.blue400, 0.45) : Theme.borderGlass

                transform: Rotation {
                    origin.x: flipContainer.width / 2
                    origin.y: flipContainer.height / 2
                    axis { x: 0; y: 1; z: 0 }
                    angle: flipContainer.showingBack ? (flipContainer.flipAngle - 180) : flipContainer.flipAngle
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 14

                    // Card Header Row
                    RowLayout {
                        Layout.fillWidth: true
                        Badge {
                            tone: flipContainer.showingBack ? "emerald" : "blue"
                            text: flipContainer.showingBack
                                ? I18n.t("Еталонна відповідь", "Reference answer")
                                : I18n.t("Питання", "Question")
                            fontSize: Typography.tiny
                        }
                        Item { Layout.fillWidth: true }
                        TactileButton {
                            variant: "secondary"
                            iconLeft: "refresh-cw"
                            text: flipContainer.showingBack
                                ? I18n.t("До питання", "Show question")
                                : I18n.t("Обернути картку", "Flip card")
                            fontSize: Typography.xs
                            implicitHeight: 30
                            onClicked: trainingVM.toggleFlip()
                        }
                    }

                    // Main Question / Answer Content
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: width
                        contentHeight: cardContentCol.implicitHeight
                        clip: true

                        ColumnLayout {
                            id: cardContentCol
                            width: parent.width
                            spacing: 10

                            RowLayout {
                                visible: trainingVM.isTransformingCase && !flipContainer.showingBack
                                spacing: 8
                                Spinner { size: 16; color: Theme.blue400 }
                                AppText {
                                    text: I18n.t("ШІ перетворює питання на робочий кейс…", "AI is turning this into a workplace case…")
                                    color: Theme.blue300
                                    font.pixelSize: Typography.xs
                                }
                            }

                            AppText {
                                Layout.fillWidth: true
                                text: flipContainer.showingBack
                                    ? (trainingVM.currentCard.answer || "")
                                    : (trainingVM.currentCard.question || "")
                                font.pixelSize: flipContainer.showingBack ? Typography.base : Typography.lg
                                font.weight: flipContainer.showingBack ? Typography.normal : Typography.semibold
                                color: flipContainer.showingBack ? Theme.zinc200 : Theme.textPrimary
                                lineHeight: Typography.leadingRelaxed
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // Immediately Visible Inline Note right on the card!
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: inlineNoteCol.implicitHeight + 16
                        radius: Theme.radiusMd
                        color: Theme.alpha(Theme.zinc950, 0.7)
                        border.width: 1
                        border.color: Theme.borderSubtle

                        ColumnLayout {
                            id: inlineNoteCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 10
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                MonoText {
                                    caps: true
                                    text: I18n.t("Нотатка до картки", "Card note")
                                    color: Theme.zinc500
                                    font.pixelSize: Typography.micro
                                }
                                Item { Layout.fillWidth: true }
                                TactileButton {
                                    variant: "ghost"
                                    text: I18n.t("Зберегти", "Save")
                                    fontSize: Typography.micro
                                    implicitHeight: 22
                                    onClicked: {
                                        const cid = trainingVM.currentCard.id || ""
                                        if (cid !== "") {
                                            notesVM.saveNote("question", cid, inlineNoteInput.text)
                                        }
                                    }
                                }
                            }

                            TextArea {
                                id: inlineNoteInput
                                Layout.fillWidth: true
                                implicitHeight: 54
                                color: Theme.zinc200
                                font.family: Theme.fontSans
                                font.pixelSize: Typography.xs
                                wrapMode: TextEdit.Wrap
                                placeholderText: I18n.t("Ваша нотатка видно одразу тут — запишіть підказку або приклад…",
                                                        "Your note is always visible here — add a hint or example…")
                                placeholderTextColor: Theme.zinc500
                                background: Item {}
                                text: {
                                    void(notesVM.revision)
                                    const cid = trainingVM.currentCard.id || ""
                                    return cid !== "" ? notesVM.noteText("question", cid) : ""
                                }
                                onEditingFinished: {
                                    const cid = trainingVM.currentCard.id || ""
                                    if (cid !== "") {
                                        notesVM.saveNote("question", cid, text)
                                    }
                                }
                            }
                        }
                    }

                    // Quick Custom Folders Bar directly on card
                    Flow {
                        visible: trainingVM.customFolders.length > 0
                        Layout.fillWidth: true
                        spacing: 6

                        AppText {
                            text: I18n.t("Папки:", "Folders:")
                            color: Theme.zinc500
                            font.pixelSize: Typography.tiny
                        }

                        Repeater {
                            model: trainingVM.customFolders
                            TactileButton {
                                required property var modelData
                                readonly property bool inF: (trainingVM.currentCard.folders || []).indexOf(modelData.id) >= 0
                                variant: inF ? "primary" : "ghost"
                                text: (inF ? "✓ " : "+ ") + modelData.name
                                fontSize: Typography.tiny
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                onClicked: trainingVM.toggleCardInFolder(trainingVM.currentCard.id, modelData.id)
                            }
                        }
                    }
                }
            }
        }

        // Session Controls Row
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            TactileButton {
                visible: trainingVM.canGoBack
                variant: "ghost"
                iconLeft: "rotate-ccw"
                text: I18n.t("Назад", "Prev")
                implicitHeight: 42
                onClicked: trainingVM.previousCard()
            }

            TactileButton {
                Layout.fillWidth: true
                variant: "secondary"
                iconLeft: "rotate-ccw"
                text: I18n.t("Не знаю / Повторити", "Review again")
                implicitHeight: 42
                onClicked: trainingVM.markForReview()
            }

            TactileButton {
                variant: "secondary"
                iconLeft: "refresh-cw"
                text: I18n.t("Обернути", "Flip")
                implicitHeight: 42
                onClicked: trainingVM.toggleFlip()
            }

            TactileButton {
                Layout.fillWidth: true
                variant: "primary"
                iconLeft: "circle-check"
                text: I18n.t("Знаю", "Know it")
                implicitHeight: 42
                glow: true
                onClicked: trainingVM.markKnown()
            }
        }
    }

    // =========================================================================
    // SESSION COMPLETED SUMMARY
    // =========================================================================
    DarkCard {
        visible: trainingVM.sessionActive && trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.maximumWidth: 720
        Layout.alignment: Qt.AlignHCenter
        padding: 28

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            AppText {
                text: I18n.t("Сесію завершено!", "Session complete!")
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Badge { tone: "emerald"; text: I18n.t("Знаю: %1", "Known: %1").arg(trainingVM.knownInSessionCount) }
                Badge { tone: "amber"; text: I18n.t("На повторення: %1", "For review: %1").arg(trainingVM.reviewInSessionCount) }
            }

            Repeater {
                model: trainingVM.reviewMaterials
                ResourceLinkRow {
                    required property var modelData
                    Layout.fillWidth: true
                    title: modelData.title
                    url: modelData.url
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                TactileButton {
                    visible: trainingVM.hardCardsCount > 0
                    variant: "primary"
                    iconLeft: "refresh-cw"
                    text: I18n.t("Повторити складні (%1)", "Retry hard cards (%1)").arg(trainingVM.hardCardsCount)
                    implicitHeight: 42
                    onClicked: trainingVM.retryHardCards()
                }
                TactileButton {
                    variant: "secondary"
                    text: I18n.t("Повернутися", "Done")
                    implicitHeight: 42
                    onClicked: trainingVM.exitSession()
                }
            }
        }
    }

    // =========================================================================
    // MODAL OVERLAY: CREATE NEW FOLDER
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.folderModalOpen
        color: Qt.rgba(0, 0, 0, 0.72)
        z: 90

        MouseArea { anchors.fill: parent; onClicked: page.folderModalOpen = false }

        DarkCard {
            anchors.centerIn: parent
            width: Math.min(440, parent.width - 40)
            padding: 22

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                AppText {
                    text: I18n.t("Нова папка для карток", "New flashcard folder")
                    font.pixelSize: Typography.lg
                    font.weight: Typography.bold
                }

                DarkTextField {
                    id: folderNameInput
                    Layout.fillWidth: true
                    placeholderText: I18n.t("Назва (напр., Перед співбесідою Python)…", "Name (e.g., Python interview)…")
                }

                DarkTextField {
                    id: folderDescInput
                    Layout.fillWidth: true
                    placeholderText: I18n.t("Короткий опис (необов'язково)…", "Short description (optional)…")
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.folderColors
                        FilterPill {
                            required property var modelData
                            text: modelData.label
                            activePill: page.newFolderColor === modelData.hex
                            onClicked: page.newFolderColor = modelData.hex
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    TactileButton {
                        variant: "ghost"
                        text: I18n.t("Скасувати", "Cancel")
                        implicitHeight: 34
                        onClicked: page.folderModalOpen = false
                    }
                    TactileButton {
                        variant: "primary"
                        text: I18n.t("Створити", "Create")
                        implicitHeight: 34
                        onClicked: {
                            if (trainingVM.createFolder(folderNameInput.text, page.newFolderColor, folderDescInput.text)) {
                                folderNameInput.text = ""
                                folderDescInput.text = ""
                                page.folderModalOpen = false
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // MODAL OVERLAY: AI FLASHCARD GENERATOR (UP TO 20 CARDS, PERSISTED)
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.aiModalOpen
        color: Qt.rgba(0, 0, 0, 0.74)
        z: 95

        MouseArea {
            anchors.fill: parent
            onClicked: if (!trainingVM.isGeneratingCards) page.aiModalOpen = false
        }

        DarkCard {
            anchors.centerIn: parent
            width: Math.min(640, parent.width - 40)
            implicitHeight: Math.min(aiModalCol.implicitHeight + 48, parent.height - 60)
            padding: 24

            MouseArea { anchors.fill: parent }

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: aiModalCol.implicitHeight
                clip: true

                ColumnLayout {
                    id: aiModalCol
                    width: parent.width
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Icon { name: "bot"; size: 18; color: Theme.blue400 }
                        AppText {
                            Layout.fillWidth: true
                            text: I18n.t("Створити власні картки з ШІ", "Create custom flashcards with AI")
                            font.pixelSize: Typography.lg
                            font.weight: Typography.bold
                        }
                        TactileButton {
                            variant: "ghost"
                            iconLeft: "x"
                            text: ""
                            implicitWidth: 32
                            implicitHeight: 32
                            enabled: !trainingVM.isGeneratingCards
                            onClicked: page.aiModalOpen = false
                        }
                    }

                    MonoText { caps: true; text: I18n.t("Напрям", "Track"); font.weight: Typography.semibold }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: ["backend", "frontend", "devops", "qa", "pm"]
                            FilterPill {
                                required property string modelData
                                text: modelData.toUpperCase()
                                activePill: page.aiTrack === modelData
                                onClicked: page.aiTrack = modelData
                            }
                        }
                    }

                    MonoText { caps: true; text: I18n.t("Тема або стек (необов'язково)", "Topic or stack (optional)"); font.weight: Typography.semibold }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        DarkTextField {
                            id: aiTopicField
                            Layout.fillWidth: true
                            placeholderText: I18n.t("Напр.: FastAPI, Docker мережі, індекси PostgreSQL…",
                                                    "e.g., FastAPI, Docker networking, PostgreSQL indexes…")
                        }
                        TactileButton {
                            visible: backendVM.hasUserProfile
                            variant: "secondary"
                            text: I18n.t("З профілю", "From profile")
                            fontSize: Typography.xs
                            implicitHeight: 40
                            onClicked: {
                                const p = backendVM.userProfile
                                const skills = (p.unknownSkills || []).concat(p.knownSkills || [])
                                aiTopicField.text = skills.join(", ") || p.targetRole || ""
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            MonoText { caps: true; text: I18n.t("Складність", "Level"); font.weight: Typography.semibold }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: page.levelOptions
                                    FilterPill {
                                        required property var modelData
                                        text: modelData.label
                                        activePill: page.aiLevel === modelData.id
                                        onClicked: page.aiLevel = modelData.id
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            MonoText { caps: true; text: I18n.t("Кількість (макс. 20)", "Count (max 20)"); font.weight: Typography.semibold }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: [5, 10, 15, 20]
                                    FilterPill {
                                        required property int modelData
                                        text: String(modelData)
                                        activePill: page.aiCount === modelData
                                        onClicked: page.aiCount = modelData
                                    }
                                }
                            }
                        }
                    }

                    MonoText { caps: true; text: I18n.t("Вид питань", "Question type"); font.weight: Typography.semibold }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: page.kindOptions
                            FilterPill {
                                required property var modelData
                                text: modelData.label
                                activePill: page.aiKind === modelData.id
                                onClicked: page.aiKind = modelData.id
                            }
                        }
                    }

                    AlertBox {
                        visible: trainingVM.generationError !== ""
                        Layout.fillWidth: true
                        text: trainingVM.generationError
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        TactileButton {
                            variant: "primary"
                            iconLeft: "bot"
                            text: trainingVM.isGeneratingCards
                                ? I18n.t("Генерація карток…", "Generating cards…")
                                : I18n.t("Згенерувати картки", "Generate cards")
                            implicitHeight: 38
                            enabled: !trainingVM.isGeneratingCards
                            onClicked: trainingVM.generateAiCards(page.aiTrack, page.aiLevel, aiTopicField.text, page.aiKind, page.aiCount)
                        }
                        Spinner { visible: trainingVM.isGeneratingCards; size: 18; color: Theme.blue400 }
                    }

                    // Preview generated draft cards before saving
                    ColumnLayout {
                        visible: trainingVM.generatedDraftCards.length > 0
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderSubtle }

                        RowLayout {
                            Layout.fillWidth: true
                            AppText {
                                Layout.fillWidth: true
                                text: I18n.t("Згенеровано %1 карток — оберіть, які зберегти:", "Generated %1 cards — pick which to save:")
                                    .arg(trainingVM.generatedDraftCards.length)
                                font.weight: Typography.semibold
                                font.pixelSize: Typography.sm
                            }
                            TactileButton {
                                variant: "primary"
                                iconLeft: "circle-check"
                                text: I18n.t("Зберегти обрані", "Save selected")
                                fontSize: Typography.xs
                                implicitHeight: 32
                                onClicked: {
                                    let chosen = []
                                    for (let i = 0; i < trainingVM.generatedDraftCards.length; ++i) {
                                        if (page.aiSelectedMap[i] !== false) chosen.push(i)
                                    }
                                    trainingVM.saveGeneratedDraftCards(chosen, page.aiTargetFolderId)
                                    page.aiModalOpen = false
                                }
                            }
                        }

                        Repeater {
                            model: trainingVM.generatedDraftCards
                            Rectangle {
                                id: draftRow
                                required property var modelData
                                required property int index
                                readonly property bool checked: page.aiSelectedMap[index] !== false

                                Layout.fillWidth: true
                                implicitHeight: draftCol.implicitHeight + 16
                                radius: Theme.radiusSm
                                color: checked ? Theme.alpha(Theme.blue500, 0.08) : Theme.alpha(Theme.zinc950, 0.5)
                                border.width: 1
                                border.color: checked ? Theme.alpha(Theme.blue400, 0.45) : Theme.borderSubtle

                                TapHandler {
                                    onTapped: {
                                        let next = Object.assign({}, page.aiSelectedMap)
                                        next[draftRow.index] = !draftRow.checked
                                        page.aiSelectedMap = next
                                    }
                                }

                                ColumnLayout {
                                    id: draftCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    spacing: 4

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Icon {
                                            name: draftRow.checked ? "circle-check" : "circle-plus"
                                            size: 15
                                            color: draftRow.checked ? Theme.blue400 : Theme.zinc500
                                        }
                                        AppText {
                                            Layout.fillWidth: true
                                            text: draftRow.modelData.question
                                            font.weight: Typography.semibold
                                            font.pixelSize: Typography.xs
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                    AppText {
                                        Layout.fillWidth: true
                                        text: draftRow.modelData.answer
                                        color: Theme.zinc400
                                        font.pixelSize: Typography.tiny
                                        wrapMode: Text.WordWrap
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
