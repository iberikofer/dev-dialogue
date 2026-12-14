pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

AppPage {
    id: page

    active: StackLayout.isCurrentItem
    scrollable: true
    title: I18n.t("Тренування", "Training")
    subtitle: I18n.t(
        "Усього %1 карток · %2 вивчено · %3 не знаю · %4 нових",
        "%1 cards total · %2 known · %3 review · %4 new"
    ).arg(trainingVM.totalBankCount)
     .arg(trainingVM.knownBankCount)
     .arg(trainingVM.reviewBankCount)
     .arg(trainingVM.unseenBankCount)

    readonly property bool aiReady: !backendVM.localModelRequired || backendVM.modelLoadedInContext
    readonly property string aiNotReadyText: backendVM.readinessStage === "llm_missing"
        ? I18n.t("Спочатку завантажте модель у Профілі", "Download a model in Profile first")
        : I18n.t("Зачекайте, модель готується…", "Please wait, model is preparing…")

    // Active sub-tab: "start" | "vault" | "catalog"
    property string activeTab: "start"
    property string openBoxId: ""
    property string openBoxName: ""
    property string openBoxDesc: ""
    property string vaultSearch: ""
    property var openBoxCards: []

    // Catalog ("Усі картки") filters
    property string catDirection: "all"
    property string catLevel: "all"
    property string catStatus: "all"
    property string catSearch: ""
    property var catalogCards: []

    // Modals (all solid opaque)
    property bool aiModalOpen: false
    property bool folderModalOpen: false
    property bool boxPickerOpen: false
    property string boxPickerCardId: ""
    property string boxPickerCardTitle: ""
    property string noteEditCardId: ""
    property string noteEditText: ""
    property bool noteModalOpen: false

    // AI generation modal fields
    property string genDirection: "backend"
    property string genLevel: "middle"
    property string genTopic: ""
    property string genKind: "any"
    property int genCount: 5
    property var genSelectedIndices: ({})
    property string genTargetFolderId: ""

    // New folder modal fields
    property string newFolderName: ""
    property string newFolderColor: "#3b82f6"
    property string newFolderDesc: ""

    function statusAccent(status) {
        if (status === "known") return "#10b981"
        if (status === "review") return "#ef4444"
        return "#3b82f6"
    }

    function refreshOpenBox() {
        if (openBoxId !== "") {
            openBoxCards = trainingVM.cardsForBox(openBoxId)
        }
    }

    function refreshCatalog() {
        catalogCards = trainingVM.allCatalogCards(catDirection, catLevel, catStatus, catSearch)
    }

    function openBox(boxId, boxName, boxDesc) {
        openBoxId = boxId
        openBoxName = boxName
        openBoxDesc = boxDesc
        vaultSearch = ""
        openBoxCards = trainingVM.cardsForBox(boxId)
    }

    function openBoxPicker(cardId, questionText) {
        boxPickerCardId = cardId
        boxPickerCardTitle = questionText
        boxPickerOpen = true
    }

    function openNoteEditor(cardId, existingNote) {
        noteEditCardId = cardId
        noteEditText = existingNote || ""
        noteModalOpen = true
    }

    Component.onCompleted: refreshCatalog()

    Connections {
        target: trainingVM
        function onVaultChanged() {
            page.refreshOpenBox()
            page.refreshCatalog()
        }
        function onGenerationChanged() {
            const drafts = trainingVM.generatedDraftCards
            const map = {}
            for (let i = 0; i < drafts.length; ++i) map[i] = true
            page.genSelectedIndices = map
        }
    }

    // =========================================================================
    // REUSABLE 3D DECK BOX COMPONENT (True 3D Perspective + Hinged Back Lid)
    // Zero overlap: closed cards stay inside; open lid rotates behind cards.
    // =========================================================================
    component DeckBox3D: Item {
        id: boxRoot
        property string boxId: ""
        property string boxName: ""
        property string boxDesc: ""
        property int cardCount: 0
        property color accentColor: "#3b82f6"
        property bool canDelete: false
        signal boxClicked()
        signal deleteClicked()

        implicitHeight: 222

        property bool hovered: boxMouse.containsMouse
        property real lidOpen: hovered ? 1.0 : 0.0
        Behavior on lidOpen { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }

        Rectangle {
            id: boxCard
            anchors.fill: parent
            radius: Theme.radiusMd
            color: boxRoot.hovered ? "#151a27" : "#111520"
            border.width: 1
            border.color: boxRoot.hovered ? Theme.alpha(boxRoot.accentColor, 0.58) : Theme.borderGlass
            Behavior on color { ColorAnimation { duration: 180 } }
            Behavior on border.color { ColorAnimation { duration: 200 } }

            // True 3D Perspective Canvas Stage with generous headroom
            Canvas {
                id: boxCanvas
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 140
                property real anim: boxRoot.lidOpen
                onAnimChanged: requestPaint()
                onWidthChanged: requestPaint()
                Component.onCompleted: requestPaint()

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)

                    const t = anim
                    const ac = boxRoot.accentColor.toString()

                    // 3D Camera & Perspective Projection Helpers
                    const cx = width * 0.5
                    const cy = 94 - t * 4
                    const fov = 340
                    const yaw = -0.34 + t * 0.16    // subtle turn on hover
                    const pitch = 0.28 - t * 0.05   // studio 3/4 view
                    const cosY = Math.cos(yaw), sinY = Math.sin(yaw)
                    const cosP = Math.cos(pitch), sinP = Math.sin(pitch)

                    function project(x, y, z) {
                        // Rotate Y (yaw)
                        const rx = x * cosY - z * sinY
                        const rz1 = x * sinY + z * cosY
                        // Rotate X (pitch)
                        const ry = y * cosP - rz1 * sinP
                        const rz = y * sinP + rz1 * cosP
                        const scale = fov / (fov + rz + 120)
                        return { x: cx + rx * scale, y: cy + ry * scale, z: rz, s: scale }
                    }

                    function drawQuad(pts, fill, stroke, lineW) {
                        ctx.beginPath()
                        ctx.moveTo(pts[0].x, pts[0].y)
                        for (let i = 1; i < pts.length; ++i) ctx.lineTo(pts[i].x, pts[i].y)
                        ctx.closePath()
                        if (fill) { ctx.fillStyle = fill; ctx.fill() }
                        if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = lineW || 1; ctx.stroke() }
                    }

                    // Box half-dimensions (3D units)
                    const hx = 44, hy = 24, hz = 22

                    // 1. Soft studio ground shadow
                    ctx.save()
                    ctx.fillStyle = "rgba(0, 0, 0, 0.44)"
                    ctx.beginPath()
                    ctx.ellipse(cx - 56, cy + 23, 112, 18, 0, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.restore()

                    // Compute 8 corners of the collector box body
                    // y: -hy is TOP rim, +hy is BOTTOM base; z: -hz is BACK, +hz is FRONT
                    const bTL = project(-hx, -hy, -hz)
                    const bTR = project( hx, -hy, -hz)
                    const bBL = project(-hx,  hy, -hz)
                    const bBR = project( hx,  hy, -hz)
                    const fTL = project(-hx, -hy,  hz)
                    const fTR = project( hx, -hy,  hz)
                    const fBL = project(-hx,  hy,  hz)
                    const fBR = project( hx,  hy,  hz)

                    // Hinged lid vertices: rotates BACKWARD around back-top hinge (y = -hy, z = -hz)
                    // Closed angle = 0 (lid lies flat from z=-hz to z=+hz at y=-hy)
                    // Open angle = 112 deg backward (lid swings UP and BACK behind the cards!)
                    const lidAngle = t * 1.92
                    const lidDepth = hz * 2
                    const lidThick = 5
                    function lidPt(x, localY, localZ) {
                        // Pivot at (x, -hy, -hz); localZ runs 0 (hinge) -> lidDepth (front edge)
                        // Rotate backward: y' = -localZ * sin(a) + localY * cos(a)
                        //                  z' =  localZ * cos(a) + localY * sin(a)
                        const ca = Math.cos(lidAngle), sa = Math.sin(lidAngle)
                        const wy = -hy - localZ * sa + localY * ca
                        const wz = -hz + localZ * ca + localY * sa
                        return project(x, wy, wz)
                    }

                    const lidBackL = lidPt(-hx, -lidThick, 0)
                    const lidBackR = lidPt( hx, -lidThick, 0)
                    const lidFrontL = lidPt(-hx, -lidThick, lidDepth)
                    const lidFrontR = lidPt( hx, -lidThick, lidDepth)
                    const lidUnderBackL = lidPt(-hx, 0, 0)
                    const lidUnderBackR = lidPt( hx, 0, 0)
                    const lidUnderFrontL = lidPt(-hx, 0, lidDepth)
                    const lidUnderFrontR = lidPt( hx, 0, lidDepth)

                    // 2. If lid is opening (t > 0.08), draw lid BEHIND the cavity & cards (true z-order!)
                    if (t > 0.08) {
                        // Outer top of lid (tilted back)
                        drawQuad([lidBackL, lidBackR, lidFrontR, lidFrontL], "#1b2232", "rgba(255,255,255,0.14)", 1)
                        // Inner underside of lid (facing user as it opens)
                        const lidInnerGrad = ctx.createLinearGradient(lidUnderBackL.x, lidUnderFrontL.y, lidUnderFrontR.x, lidUnderBackR.y)
                        lidInnerGrad.addColorStop(0, "#242d42")
                        lidInnerGrad.addColorStop(1, "#141926")
                        drawQuad([lidUnderBackL, lidUnderBackR, lidUnderFrontR, lidUnderFrontL], lidInnerGrad, "rgba(255,255,255,0.18)", 1)
                        // Accent edge along front lip of lid
                        ctx.strokeStyle = ac
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        ctx.moveTo(lidUnderFrontL.x, lidUnderFrontL.y)
                        ctx.lineTo(lidUnderFrontR.x, lidUnderFrontR.y)
                        ctx.stroke()
                    }

                    // 3. Recessed interior cavity (back wall + cavity opening)
                    drawQuad([bTL, bTR, fTR, fTL], "#090c12", "rgba(255,255,255,0.06)", 1)
                    drawQuad([bTL, bTR, bBR, bBL], "#0d111a", null, 0)

                    // 4. 5 Fanned 3D Cards emerging strictly FROM INSIDE the cavity (invisible when closed!)
                    if (t > 0.04) {
                        const fanEase = Math.min(1.0, (t - 0.04) / 0.96)
                        const fanCount = 5
                        for (let i = 0; i < fanCount; ++i) {
                            const rel = (i - 2) / 2.0 // -1 .. +1
                            const cardLift = fanEase * (30 - Math.abs(rel) * 5)
                            const cardX = rel * (18 * fanEase)
                            const cardZ = -4 + Math.abs(rel) * 3
                            const rot = rel * 0.22 * fanEase
                            const cPos = project(cardX, -hy + 4 - cardLift, cardZ)

                            ctx.save()
                            ctx.globalAlpha = Math.min(1.0, fanEase * 1.45)
                            ctx.translate(cPos.x, cPos.y)
                            ctx.rotate(rot)
                            const cw = 34 * cPos.s
                            const ch = 44 * cPos.s
                            const cGrad = ctx.createLinearGradient(-cw / 2, -ch / 2, cw / 2, ch / 2)
                            cGrad.addColorStop(0, i === 2 ? "#242c40" : "#1a2030")
                            cGrad.addColorStop(1, "#121622")
                            ctx.fillStyle = cGrad
                            ctx.strokeStyle = i === 2 ? ac : "rgba(255,255,255,0.22)"
                            ctx.lineWidth = i === 2 ? 1.4 : 1.0
                            ctx.beginPath()
                            ctx.roundedRect(-cw / 2, -ch / 2, cw, ch, 4, 4)
                            ctx.fill()
                            ctx.stroke()

                            // Card micro-details (accent strip + clean text bars)
                            ctx.fillStyle = ac
                            ctx.fillRect(-cw / 2 + 5, -ch / 2 + 6, cw * 0.42, 2.2)
                            ctx.fillStyle = "rgba(255,255,255,0.26)"
                            ctx.fillRect(-cw / 2 + 5, -ch / 2 + 13, cw - 10, 2)
                            ctx.fillRect(-cw / 2 + 5, -ch / 2 + 19, cw - 14, 2)
                            ctx.restore()
                        }
                    }

                    // 5. Box 3D Side Face (Right side visible due to negative yaw)
                    const sideGrad = ctx.createLinearGradient(fTR.x, fTR.y, bBR.x, bBR.y)
                    sideGrad.addColorStop(0, "#151a28")
                    sideGrad.addColorStop(1, "#0d111a")
                    drawQuad([fTR, bTR, bBR, fBR], sideGrad, "rgba(255,255,255,0.09)", 1)

                    // 6. Box 3D Front Matte Graphite Face (occludes lower part of rising cards!)
                    const frontGrad = ctx.createLinearGradient(fTL.x, fTL.y, fBR.x, fBR.y)
                    frontGrad.addColorStop(0, "#232b3e")
                    frontGrad.addColorStop(0.55, "#171d2c")
                    frontGrad.addColorStop(1, "#111520")
                    drawQuad([fTL, fTR, fBR, fBL], frontGrad, "rgba(255,255,255,0.14)", 1)

                    // Metallic accent trim strip along front top rim
                    const rimBL = project(-hx, -hy + 4.5, hz)
                    const rimBR = project( hx, -hy + 4.5, hz)
                    drawQuad([fTL, fTR, rimBR, rimBL], ac, null, 0)

                    // Subtle recessed front clasp notch
                    const notchTL = project(-10, -hy + 9, hz)
                    const notchTR = project( 10, -hy + 9, hz)
                    const notchBR = project( 10, -hy + 14, hz)
                    const notchBL = project(-10, -hy + 14, hz)
                    drawQuad([notchTL, notchTR, notchBR, notchBL], "rgba(0,0,0,0.34)", "rgba(255,255,255,0.08)", 1)

                    // 7. When lid is closed (t <= 0.08), draw sealed glossy lid cleanly ON TOP
                    if (t <= 0.08) {
                        const lidTopGrad = ctx.createLinearGradient(lidBackL.x, lidBackL.y, lidFrontR.x, lidFrontR.y)
                        lidTopGrad.addColorStop(0, "#2b344b")
                        lidTopGrad.addColorStop(1, "#1a2132")
                        drawQuad([lidBackL, lidBackR, lidFrontR, lidFrontL], lidTopGrad, "rgba(255,255,255,0.18)", 1)
                        // Lid front bevel lip
                        drawQuad([lidFrontL, lidFrontR, lidUnderFrontR, lidUnderFrontL], "#1c2334", "rgba(255,255,255,0.14)", 1)
                        // Lid right bevel lip
                        drawQuad([lidFrontR, lidBackR, lidUnderBackR, lidUnderFrontR], "#131825", "rgba(255,255,255,0.08)", 1)
                    }
                }
            }

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.bottomMargin: 13
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        width: 7; height: 7; radius: 4
                        color: boxRoot.accentColor
                    }
                    AppText {
                        Layout.fillWidth: true
                        text: boxRoot.boxName
                        font.pixelSize: Typography.sm
                        font.weight: Typography.semibold
                        elide: Text.ElideRight
                    }
                    MonoText {
                        text: boxRoot.cardCount
                        color: Theme.zinc300
                        font.pixelSize: Typography.xs
                        font.weight: Typography.bold
                    }
                }

                AppText {
                    Layout.fillWidth: true
                    text: boxRoot.boxDesc
                    color: Theme.zinc400
                    font.pixelSize: Typography.micro
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    wrapMode: Text.WordWrap
                    opacity: boxRoot.hovered ? 1.0 : 0.72
                    Behavior on opacity { NumberAnimation { duration: 180 } }
                }
            }

            MouseArea {
                id: boxMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: boxRoot.boxClicked()
            }

            // Delete button for custom boxes
            AbstractButton {
                visible: boxRoot.canDelete && boxRoot.hovered
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                width: 26; height: 26
                z: 4
                onClicked: boxRoot.deleteClicked()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Theme.alpha(Theme.red500, 0.22) : Theme.alpha(Theme.zinc900, 0.85)
                    border.width: 1
                    border.color: Theme.borderGlass
                }
                contentItem: Icon {
                    anchors.centerIn: parent
                    name: "trash-2"
                    size: 12
                    color: Theme.zinc300
                }
            }
        }
    }

    // =========================================================================
    // APPROVED DESIGN 4: ISOMETRIC 3D SHOWCASE CARD
    // Strictly 3 colors: green (#10b981), blue (#3b82f6), red (#ef4444)
    // Zero cursor glare, zero emojis, 3D flip, integrated note, discreet export
    // =========================================================================
    component ShowcaseCard3D: Item {
        id: cardRoot
        required property var cardData
        property bool flipped: false
        property bool exportMenuOpen: false
        readonly property string status: cardData.status || "unseen"
        readonly property color accent: page.statusAccent(status)
        readonly property var foldersList: cardData.folders || []
        readonly property string noteText: cardData.note || ""

        implicitHeight: 206

        // Gentle isometric 3D rest tilt -> straightens on hover (zero glare!)
        property bool hovered: cardHover.hovered
        transform: [
            Rotation {
                origin.x: cardRoot.width / 2
                origin.y: cardRoot.height / 2
                axis { x: 1; y: 0; z: 0 }
                angle: cardRoot.hovered || cardRoot.flipped ? 0 : 4
                Behavior on angle { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
            },
            Rotation {
                origin.x: cardRoot.width / 2
                origin.y: cardRoot.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: cardRoot.flipped ? 180 : (cardRoot.hovered ? 0 : -3)
                Behavior on angle { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
            }
        ]

        HoverHandler { id: cardHover }

        // Front Face (visible when angle <= 90)
        Rectangle {
            id: frontFace
            anchors.fill: parent
            visible: !cardRoot.flipped
            radius: Theme.radiusMd
            color: cardRoot.hovered ? "#161b28" : "#121622"
            border.width: 1
            border.color: cardRoot.hovered ? Theme.alpha(cardRoot.accent, 0.55) : Theme.borderGlass
            Behavior on color { ColorAnimation { duration: 160 } }
            Behavior on border.color { ColorAnimation { duration: 180 } }

            // Clean inset top status accent bar (never protrudes past rounded corners)
            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.radiusMd
                anchors.rightMargin: Theme.radiusMd
                height: 2
                radius: 1
                color: cardRoot.accent
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                // Minimalist monochrome meta row + discreet export icon
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Rectangle {
                        width: 6; height: 6; radius: 3
                        color: cardRoot.accent
                    }

                    MonoText {
                        Layout.fillWidth: true
                        text: (cardRoot.cardData.directionTitle || "").toUpperCase()
                              + " / " + (cardRoot.cardData.levelLabel || "").toUpperCase()
                              + (cardRoot.cardData.isCustom ? " / ШІ" : "")
                        color: Theme.zinc400
                        font.pixelSize: Typography.tiny
                        elide: Text.ElideRight
                    }

                    // Discreet per-card PNG/PDF export trigger
                    AbstractButton {
                        id: moreBtn
                        width: 24; height: 24
                        opacity: cardRoot.hovered || cardRoot.exportMenuOpen ? 0.88 : 0.24
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        onClicked: cardRoot.exportMenuOpen = !cardRoot.exportMenuOpen
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 6
                            color: moreBtn.hovered ? Qt.rgba(1, 1, 1, 0.09) : "transparent"
                        }
                        contentItem: AppText {
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            text: "⋯"
                            color: Theme.zinc300
                            font.pixelSize: 13
                        }
                    }
                }

                // Question body (click flips card in 3D)
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    AppText {
                        anchors.fill: parent
                        text: cardRoot.cardData.question || ""
                        font.pixelSize: Typography.sm
                        font.weight: Typography.semibold
                        lineHeight: 1.4
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                        maximumLineCount: 3
                        color: Theme.textPrimary
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            cardRoot.exportMenuOpen = false
                            cardRoot.flipped = true
                        }
                    }
                }

                // Interactive note pill (clear hover state so clicking is immediately intuitive)
                AbstractButton {
                    id: noteRowBtn
                    Layout.fillWidth: true
                    implicitHeight: 30
                    hoverEnabled: true
                    onClicked: page.openNoteEditor(cardRoot.cardData.id, cardRoot.noteText)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }

                    background: Rectangle {
                        radius: 7
                        color: noteRowBtn.hovered
                            ? "#1c2334"
                            : (cardRoot.noteText !== "" ? Theme.alpha(Theme.blue500, 0.08) : "#0e121b")
                        border.width: 1
                        border.color: noteRowBtn.hovered
                            ? Theme.alpha(Theme.blue400, 0.5)
                            : (cardRoot.noteText !== "" ? Theme.alpha(Theme.blue400, 0.24) : Theme.borderFaint)
                        Behavior on color { ColorAnimation { duration: 140 } }
                        Behavior on border.color { ColorAnimation { duration: 140 } }
                    }

                    contentItem: RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        spacing: 7

                        Icon {
                            name: "sticky-note"
                            size: 12
                            color: noteRowBtn.hovered || cardRoot.noteText !== "" ? Theme.blue400 : Theme.zinc400
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: cardRoot.noteText !== ""
                                ? cardRoot.noteText
                                : I18n.t("Додати нотатку…", "Add note…")
                            color: noteRowBtn.hovered
                                ? Theme.textPrimary
                                : (cardRoot.noteText !== "" ? Theme.zinc200 : Theme.zinc400)
                            font.pixelSize: Typography.tiny
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                        Icon {
                            name: "pencil"
                            size: 11
                            color: Theme.zinc400
                            opacity: noteRowBtn.hovered ? 0.95 : 0.35
                            Behavior on opacity { NumberAnimation { duration: 140 } }
                        }
                    }
                }

                // Bottom action row: Known / Review / Box Picker (properly centered text)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    AbstractButton {
                        id: knownBtn
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        hoverEnabled: true
                        onClicked: trainingVM.setCardStatusDirect(cardRoot.cardData.id, "known")
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 7
                            color: cardRoot.status === "known"
                                ? Theme.alpha("#10b981", 0.22)
                                : (knownBtn.hovered ? Theme.zinc800 : Theme.zinc900)
                            border.width: 1
                            border.color: cardRoot.status === "known" ? "#10b981" : Theme.borderGlass
                        }
                        contentItem: AppText {
                            text: I18n.t("Знаю", "Known")
                            font.pixelSize: Typography.tiny
                            font.weight: Typography.medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: cardRoot.status === "known" ? "#6ee7b7" : Theme.zinc300
                        }
                    }

                    AbstractButton {
                        id: reviewBtn
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        hoverEnabled: true
                        onClicked: trainingVM.setCardStatusDirect(cardRoot.cardData.id, "review")
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 7
                            color: cardRoot.status === "review"
                                ? Theme.alpha("#ef4444", 0.22)
                                : (reviewBtn.hovered ? Theme.zinc800 : Theme.zinc900)
                            border.width: 1
                            border.color: cardRoot.status === "review" ? "#ef4444" : Theme.borderGlass
                        }
                        contentItem: AppText {
                            text: I18n.t("Не знаю", "Review")
                            font.pixelSize: Typography.tiny
                            font.weight: Typography.medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: cardRoot.status === "review" ? "#fca5a5" : Theme.zinc300
                        }
                    }

                    Item { Layout.fillWidth: true }

                    AbstractButton {
                        id: boxBtn
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        hoverEnabled: true
                        onClicked: page.openBoxPicker(cardRoot.cardData.id, cardRoot.cardData.question)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            radius: 7
                            color: cardRoot.foldersList.length > 0
                                ? Theme.alpha("#3b82f6", 0.16)
                                : (boxBtn.hovered ? Theme.zinc800 : Theme.zinc900)
                            border.width: 1
                            border.color: cardRoot.foldersList.length > 0 ? Theme.alpha("#3b82f6", 0.5) : Theme.borderGlass
                        }
                        contentItem: AppText {
                            text: cardRoot.foldersList.length > 0
                                ? I18n.t("Коробки (%1)", "Boxes (%1)").arg(cardRoot.foldersList.length)
                                : I18n.t("+ У коробку", "+ Box")
                            font.pixelSize: Typography.tiny
                            font.weight: Typography.medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: cardRoot.foldersList.length > 0 ? "#93c5fd" : Theme.zinc300
                        }
                    }
                }
            }

            // Solid discreet export popover
            Rectangle {
                visible: cardRoot.exportMenuOpen
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: 36
                anchors.rightMargin: 12
                width: 152
                implicitHeight: exportCol.implicitHeight + 10
                radius: 8
                color: "#141925"
                border.width: 1
                border.color: Theme.borderGlass
                z: 20

                ColumnLayout {
                    id: exportCol
                    anchors.fill: parent
                    anchors.margins: 5
                    spacing: 2

                    AbstractButton {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        onClicked: {
                            cardRoot.exportMenuOpen = false
                            const p = trainingVM.exportCardPng(cardRoot.cardData.id)
                            if (p !== "") toast.show(I18n.t("Збережено PNG у Завантаження", "Saved PNG to Downloads"), "success")
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 6; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                        contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Зберегти .PNG", "Save .PNG"); font.pixelSize: Typography.tiny }
                    }
                    AbstractButton {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        onClicked: {
                            cardRoot.exportMenuOpen = false
                            const p = trainingVM.exportCardPdf(cardRoot.cardData.id)
                            if (p !== "") toast.show(I18n.t("Збережено PDF у Завантаження", "Saved PDF to Downloads"), "success")
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 6; color: parent.hovered ? Qt.rgba(1,1,1,0.07) : "transparent" }
                        contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Зберегти .PDF", "Save .PDF"); font.pixelSize: Typography.tiny }
                    }
                    AbstractButton {
                        visible: Boolean(cardRoot.cardData.isCustom)
                        Layout.fillWidth: true
                        implicitHeight: 28
                        onClicked: {
                            cardRoot.exportMenuOpen = false
                            trainingVM.deleteCustomCard(cardRoot.cardData.id)
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 6; color: parent.hovered ? Theme.alpha("#ef4444", 0.16) : "transparent" }
                        contentItem: AppText { leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: I18n.t("Видалити картку", "Delete card"); color: "#fca5a5"; font.pixelSize: Typography.tiny }
                    }
                }
            }
        }

        // Back Face (Answer — counter-rotated 180 so text reads cleanly)
        Rectangle {
            id: backFace
            anchors.fill: parent
            visible: cardRoot.flipped
            radius: Theme.radiusMd
            color: "#0f1420"
            border.width: 1
            border.color: Theme.alpha(cardRoot.accent, 0.55)
            transform: Rotation {
                origin.x: backFace.width / 2
                origin.y: backFace.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: 180
            }

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.radiusMd
                anchors.rightMargin: Theme.radiusMd
                height: 2
                radius: 1
                color: cardRoot.accent
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 13
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    MonoText {
                        text: I18n.t("ВІДПОВІДЬ", "ANSWER")
                        color: Theme.blue400
                        font.pixelSize: Typography.tiny
                        font.weight: Typography.bold
                    }
                    Item { Layout.fillWidth: true }
                    Icon { name: "rotate-ccw"; size: 12; color: Theme.zinc400 }
                }

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: ansLabel.implicitHeight
                    clip: true
                    AppText {
                        id: ansLabel
                        width: parent.width
                        text: cardRoot.cardData.answer || ""
                        color: Theme.zinc200
                        font.pixelSize: Typography.xs
                        lineHeight: 1.44
                        wrapMode: Text.WordWrap
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: cardRoot.flipped = false
            }
        }
    }

    // =========================================================================
    // TOP ACTIONS BAR
    // =========================================================================
    actions: [
        TactileButton {
            visible: !trainingVM.sessionActive
            variant: "secondary"
            iconLeft: "bot"
            iconSize: 14
            text: page.aiReady
                ? I18n.t("Створити з ШІ", "Create with AI")
                : page.aiNotReadyText
            fontSize: Typography.xs
            implicitHeight: 34
            enabled: page.aiReady
            opacity: enabled ? 1.0 : 0.48
            onClicked: {
                trainingVM.clearGeneratedDraft()
                page.aiModalOpen = true
            }
        }
    ]

    // =========================================================================
    // PROMINENT 3-MODE NAVIGATION: Старт | Коробочки | Усі картки
    // =========================================================================
    RowLayout {
        visible: !trainingVM.sessionActive
        Layout.fillWidth: true
        spacing: 10

        Repeater {
            model: [
                {
                    value: "start",
                    icon: "refresh-cw",
                    title: I18n.t("Старт тренування", "Start training"),
                    sub: I18n.t("Налаштувати та запустити сесію", "Configure and run a session")
                },
                {
                    value: "vault",
                    icon: "book-open",
                    title: I18n.t("Коробочки", "Boxes"),
                    sub: I18n.t("Сховище за статусом, стеком і власними", "Status, track & custom decks")
                },
                {
                    value: "catalog",
                    icon: "library",
                    title: I18n.t("Усі картки (%1)", "All cards (%1)").arg(trainingVM.totalBankCount),
                    sub: I18n.t("Повний каталог із фільтрами та пошуком", "Full searchable card catalog")
                }
            ]

            AbstractButton {
                id: modeTabBtn
                required property var modelData
                readonly property bool selected: page.activeTab === modelData.value
                Layout.fillWidth: true
                implicitHeight: 58
                hoverEnabled: true
                onClicked: {
                    page.activeTab = modelData.value
                    if (modelData.value === "vault") page.openBoxId = ""
                    if (modelData.value === "catalog") page.refreshCatalog()
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }

                background: Rectangle {
                    radius: Theme.radiusMd
                    color: modeTabBtn.selected
                        ? Theme.alpha(Theme.blue500, 0.14)
                        : (modeTabBtn.hovered ? "#161c2a" : "#111520")
                    border.width: 1
                    border.color: modeTabBtn.selected
                        ? Theme.alpha(Theme.blue400, 0.65)
                        : (modeTabBtn.hovered ? Theme.borderGlass : Theme.borderFaint)
                    Behavior on color { ColorAnimation { duration: 160 } }
                    Behavior on border.color { ColorAnimation { duration: 160 } }
                }

                contentItem: RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 12

                    Rectangle {
                        width: 34; height: 34; radius: 9
                        color: modeTabBtn.selected ? Theme.alpha(Theme.blue500, 0.24) : Theme.zinc900
                        border.width: 1
                        border.color: modeTabBtn.selected ? Theme.alpha(Theme.blue400, 0.5) : Theme.borderFaint
                        Icon {
                            anchors.centerIn: parent
                            name: modeTabBtn.modelData.icon
                            size: 16
                            color: modeTabBtn.selected ? Theme.blue300 : Theme.zinc400
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        AppText {
                            Layout.fillWidth: true
                            text: modeTabBtn.modelData.title
                            font.pixelSize: Typography.sm
                            font.weight: Typography.semibold
                            color: modeTabBtn.selected ? Theme.textPrimary : Theme.zinc200
                            elide: Text.ElideRight
                        }
                        AppText {
                            Layout.fillWidth: true
                            text: modeTabBtn.modelData.sub
                            font.pixelSize: Typography.tiny
                            color: modeTabBtn.selected ? Theme.blue200 : Theme.zinc400
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        TactileButton {
            visible: page.activeTab === "vault" && page.openBoxId === ""
            variant: "secondary"
            iconLeft: "plus"
            iconSize: 13
            text: I18n.t("Нова коробка", "New box")
            fontSize: Typography.xs
            implicitHeight: 58
            leftPadding: 16
            rightPadding: 16
            onClicked: {
                page.newFolderName = ""
                page.newFolderDesc = ""
                page.newFolderColor = "#3b82f6"
                page.folderModalOpen = true
            }
        }
    }

    // =========================================================================
    // TAB 1: MINIMALIST START SESSION
    // =========================================================================
    DarkCard {
        visible: !trainingVM.sessionActive && page.activeTab === "start"
        Layout.fillWidth: true
        padding: 22

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 16

            // Direction
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppText {
                    Layout.preferredWidth: 132
                    text: I18n.t("Напрям", "Track")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [
                            { value: "all", label: I18n.t("Усі", "All") },
                            { value: "frontend", label: "Frontend" },
                            { value: "backend", label: "Backend" },
                            { value: "devops", label: "DevOps" },
                            { value: "qa", label: "QA" },
                            { value: "pm", label: "PM" }
                        ]
                        TactileButton {
                            required property var modelData
                            variant: trainingVM.direction === modelData.value ? "primary" : "secondary"
                            text: modelData.label
                            fontSize: Typography.xs
                            implicitHeight: 32
                            onClicked: trainingVM.direction = modelData.value
                        }
                    }
                }
            }

            // Difficulty
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppText {
                    Layout.preferredWidth: 132
                    text: I18n.t("Складність", "Level")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [
                            { value: "all", label: I18n.t("Усі", "All") },
                            { value: "junior", label: "Junior" },
                            { value: "middle", label: "Middle" },
                            { value: "senior", label: "Senior" }
                        ]
                        TactileButton {
                            required property var modelData
                            variant: trainingVM.level === modelData.value ? "primary" : "secondary"
                            text: modelData.label
                            fontSize: Typography.xs
                            implicitHeight: 32
                            onClicked: trainingVM.level = modelData.value
                        }
                    }
                }
            }

            // Question Kind
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppText {
                    Layout.preferredWidth: 132
                    text: I18n.t("Вид питань", "Question type")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [
                            { value: "any", label: I18n.t("Будь-який", "Any"), needsAi: false },
                            { value: "classic", label: I18n.t("Питання з бази", "Classic"), needsAi: false },
                            { value: "cases", label: I18n.t("Практичні кейси", "Cases"), needsAi: false },
                            { value: "transform", label: I18n.t("Кейс із бази (ШІ)", "AI Case"), needsAi: true }
                        ]
                        TactileButton {
                            required property var modelData
                            variant: trainingVM.questionKind === modelData.value ? "primary" : "secondary"
                            text: modelData.label
                            fontSize: Typography.xs
                            implicitHeight: 32
                            enabled: !modelData.needsAi || page.aiReady
                            opacity: enabled ? 1.0 : 0.45
                            onClicked: trainingVM.questionKind = modelData.value
                        }
                    }
                }
            }

            // Custom boxes include/exclude filter
            RowLayout {
                visible: trainingVM.customFolders.length > 0
                Layout.fillWidth: true
                spacing: 12
                AppText {
                    Layout.preferredWidth: 132
                    text: I18n.t("Коробки", "Boxes")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { value: "all", label: I18n.t("Усі картки", "All cards") },
                                { value: "only", label: I18n.t("Тільки з обраних", "Only selected") },
                                { value: "exclude", label: I18n.t("Усі, окрім обраних", "Exclude selected") }
                            ]
                            TactileButton {
                                required property var modelData
                                variant: trainingVM.folderFilterMode === modelData.value ? "primary" : "secondary"
                                text: modelData.label
                                fontSize: Typography.xs
                                implicitHeight: 30
                                onClicked: trainingVM.folderFilterMode = modelData.value
                            }
                        }
                    }
                    Flow {
                        visible: trainingVM.folderFilterMode !== "all"
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: trainingVM.customFolders
                            TactileButton {
                                required property var modelData
                                readonly property bool chosen: trainingVM.selectedFolderIds.indexOf(modelData.id) >= 0
                                variant: chosen ? "primary" : "ghost"
                                text: modelData.name + " (" + modelData.count + ")"
                                fontSize: Typography.tiny
                                implicitHeight: 28
                                onClicked: trainingVM.toggleSelectedFolder(modelData.id)
                            }
                        }
                    }
                }
            }

            // Session size
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                AppText {
                    Layout.preferredWidth: 132
                    text: I18n.t("Кількість карток", "Card count")
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [
                            { value: 5, label: "5" },
                            { value: 10, label: "10" },
                            { value: 15, label: "15" },
                            { value: 20, label: "20" },
                            { value: 0, label: I18n.t("Усі", "All") }
                        ]
                        TactileButton {
                            required property var modelData
                            variant: trainingVM.sessionLimit === modelData.value ? "primary" : "secondary"
                            text: modelData.label
                            fontSize: Typography.xs
                            implicitHeight: 32
                            onClicked: trainingVM.sessionLimit = modelData.value
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                AppText {
                    Layout.fillWidth: true
                    text: I18n.t("Знайдено %1 карток · у сесію піде %2", "Found %1 cards · %2 in session")
                              .arg(trainingVM.deckTotalCount).arg(trainingVM.sessionPlannedCount)
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                }

                TactileButton {
                    variant: "primary"
                    text: I18n.t("Почати тренування", "Start training")
                    iconRight: "arrow-right"
                    implicitHeight: 40
                    enabled: trainingVM.sessionPlannedCount > 0
                    onClicked: trainingVM.startSession()
                }
            }
        }
    }

    // =========================================================================
    // TAB 2: 3D DECK BOXES VAULT (Status + Auto-Stack + Custom Boxes)
    // =========================================================================
    ColumnLayout {
        visible: !trainingVM.sessionActive && page.activeTab === "vault" && page.openBoxId === ""
        Layout.fillWidth: true
        spacing: 20

        // Status boxes
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10
            MonoText { caps: true; text: I18n.t("За статусом", "By status"); color: Theme.zinc400; font.pixelSize: Typography.tiny; font.weight: Typography.bold }
            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(2, Math.min(5, Math.floor(page.width / 230)))
                columnSpacing: 12
                rowSpacing: 12
                Repeater {
                    model: trainingVM.systemBoxes
                    DeckBox3D {
                        required property var modelData
                        Layout.fillWidth: true
                        boxId: modelData.id
                        boxName: modelData.name
                        boxDesc: modelData.description
                        cardCount: modelData.count
                        accentColor: modelData.color
                        canDelete: false
                        onBoxClicked: page.openBox(modelData.id, modelData.name, modelData.description)
                    }
                }
            }
        }

        // Stack boxes (auto-grouped)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10
            MonoText { caps: true; text: I18n.t("За стеком", "By track"); color: Theme.zinc400; font.pixelSize: Typography.tiny; font.weight: Typography.bold }
            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(2, Math.min(5, Math.floor(page.width / 230)))
                columnSpacing: 12
                rowSpacing: 12
                Repeater {
                    model: trainingVM.stackBoxes
                    DeckBox3D {
                        required property var modelData
                        Layout.fillWidth: true
                        boxId: modelData.id
                        boxName: modelData.name
                        boxDesc: modelData.description
                        cardCount: modelData.count
                        accentColor: modelData.color
                        canDelete: false
                        onBoxClicked: page.openBox(modelData.id, modelData.name, modelData.description)
                    }
                }
            }
        }

        // Custom user boxes (NO duplicate "+ Створити папку" card!)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10
            MonoText { caps: true; text: I18n.t("Мої коробки", "My boxes"); color: Theme.zinc400; font.pixelSize: Typography.tiny; font.weight: Typography.bold }

            AppText {
                visible: trainingVM.customFolders.length === 0
                text: I18n.t("Власних коробок поки немає. Створіть першу кнопкою «Нова коробка» зверху.", "No custom boxes yet. Create one using the New box button above.")
                color: Theme.zinc500
                font.pixelSize: Typography.xs
            }

            Flow {
                visible: trainingVM.customFolders.length > 0
                Layout.fillWidth: true
                spacing: 12
                readonly property int cols: Math.max(2, Math.min(5, Math.floor(page.width / 230)))
                readonly property real cardWidth: Math.max(196, (width - spacing * (cols - 1)) / cols)

                Repeater {
                    model: trainingVM.customFolders
                    DeckBox3D {
                        required property var modelData
                        width: parent.cardWidth
                        boxId: modelData.id
                        boxName: modelData.name
                        boxDesc: modelData.description !== "" ? modelData.description : I18n.t("Власна добірка карток", "Custom card collection")
                        cardCount: modelData.count
                        accentColor: modelData.color || "#3b82f6"
                        canDelete: true
                        onBoxClicked: page.openBox(modelData.id, modelData.name, modelData.description)
                        onDeleteClicked: trainingVM.deleteFolder(modelData.id)
                    }
                }
            }
        }
    }

    // Opened Box View (Design 4 3D Cards Grid)
    ColumnLayout {
        visible: !trainingVM.sessionActive && page.activeTab === "vault" && page.openBoxId !== ""
        Layout.fillWidth: true
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            TactileButton {
                variant: "secondary"
                iconLeft: "rotate-ccw"
                iconSize: 13
                text: I18n.t("Усі коробочки", "All boxes")
                fontSize: Typography.xs
                implicitHeight: 34
                onClicked: page.openBoxId = ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                AppText {
                    text: page.openBoxName + " (" + page.openBoxCards.length + ")"
                    font.pixelSize: Typography.base
                    font.weight: Typography.semibold
                }
                AppText {
                    visible: page.openBoxDesc !== ""
                    text: page.openBoxDesc
                    color: Theme.zinc400
                    font.pixelSize: Typography.micro
                }
            }

            DarkTextField {
                Layout.preferredWidth: 220
                appearance: "solid"
                placeholderText: I18n.t("Пошук у коробці…", "Search in box…")
                text: page.vaultSearch
                onTextChanged: page.vaultSearch = text
            }

            TactileButton {
                variant: "primary"
                text: I18n.t("Тренувати коробку", "Practice box")
                iconRight: "arrow-right"
                fontSize: Typography.xs
                implicitHeight: 34
                enabled: page.openBoxCards.length > 0
                onClicked: trainingVM.startSessionForBox(page.openBoxId)
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(1, Math.min(3, Math.floor(page.width / 320)))
            columnSpacing: 14
            rowSpacing: 14

            Repeater {
                model: page.openBoxCards.filter(c => {
                    const q = page.vaultSearch.trim().toLowerCase()
                    if (!q) return true
                    return (c.question || "").toLowerCase().indexOf(q) >= 0 || (c.answer || "").toLowerCase().indexOf(q) >= 0
                })
                ShowcaseCard3D {
                    required property var modelData
                    Layout.fillWidth: true
                    cardData: modelData
                }
            }
        }
    }

    // =========================================================================
    // TAB 3: FULL CATALOG ("Усі картки") — SAME DESIGN 4 3D CARDS + FILTERS
    // =========================================================================
    ColumnLayout {
        visible: !trainingVM.sessionActive && page.activeTab === "catalog"
        Layout.fillWidth: true
        spacing: 14

        DarkCard {
            Layout.fillWidth: true
            padding: 14

            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: [
                                { value: "all", label: I18n.t("Усі стеки", "All tracks") },
                                { value: "frontend", label: "Frontend" },
                                { value: "backend", label: "Backend" },
                                { value: "devops", label: "DevOps" },
                                { value: "qa", label: "QA" },
                                { value: "pm", label: "PM" }
                            ]
                            TactileButton {
                                required property var modelData
                                variant: page.catDirection === modelData.value ? "primary" : "secondary"
                                text: modelData.label
                                fontSize: Typography.tiny
                                implicitHeight: 28
                                onClicked: { page.catDirection = modelData.value; page.refreshCatalog() }
                            }
                        }
                    }

                    DarkTextField {
                        Layout.preferredWidth: 230
                        appearance: "solid"
                        placeholderText: I18n.t("Пошук карток…", "Search cards…")
                        text: page.catSearch
                        onTextChanged: { page.catSearch = text; page.refreshCatalog() }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    Flow {
                        spacing: 6
                        Repeater {
                            model: [
                                { value: "all", label: I18n.t("Усі рівні", "All levels") },
                                { value: "junior", label: "Junior" },
                                { value: "middle", label: "Middle" },
                                { value: "senior", label: "Senior" }
                            ]
                            TactileButton {
                                required property var modelData
                                variant: page.catLevel === modelData.value ? "primary" : "ghost"
                                text: modelData.label
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: { page.catLevel = modelData.value; page.refreshCatalog() }
                            }
                        }
                    }

                    Rectangle { width: 1; height: 18; color: Theme.borderFaint }

                    Flow {
                        spacing: 6
                        Repeater {
                            model: [
                                { value: "all", label: I18n.t("Будь-який статус", "Any status") },
                                { value: "known", label: I18n.t("Вивчені", "Known") },
                                { value: "review", label: I18n.t("Не знаю", "Review") },
                                { value: "unseen", label: I18n.t("Нові", "New") }
                            ]
                            TactileButton {
                                required property var modelData
                                variant: page.catStatus === modelData.value ? "primary" : "ghost"
                                text: modelData.label
                                fontSize: Typography.tiny
                                implicitHeight: 26
                                onClicked: { page.catStatus = modelData.value; page.refreshCatalog() }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    MonoText {
                        text: I18n.t("Показано: %1", "Shown: %1").arg(page.catalogCards.length)
                        color: Theme.zinc400
                        font.pixelSize: Typography.tiny
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(1, Math.min(3, Math.floor(page.width / 320)))
            columnSpacing: 14
            rowSpacing: 14

            Repeater {
                model: page.catalogCards
                ShowcaseCard3D {
                    required property var modelData
                    Layout.fillWidth: true
                    cardData: modelData
                }
            }
        }
    }

    // =========================================================================
    // ACTIVE FLASHCARD SESSION VIEW (3D Flip + Inline Note)
    // =========================================================================
    ColumnLayout {
        visible: trainingVM.sessionActive && !trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.maximumWidth: 760
        Layout.alignment: Qt.AlignHCenter
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            TactileButton {
                variant: "ghost"
                iconLeft: "x"
                iconSize: 13
                text: I18n.t("Вийти", "Exit")
                fontSize: Typography.xs
                implicitHeight: 32
                onClicked: trainingVM.exitSession()
            }
            Item { Layout.fillWidth: true }
            MonoText {
                text: (trainingVM.currentIndex + 1) + " / " + trainingVM.totalCount
                color: Theme.zinc300
                font.pixelSize: Typography.xs
            }
            TactileButton {
                variant: "secondary"
                text: I18n.t("+ У коробку", "+ Box")
                fontSize: Typography.tiny
                implicitHeight: 28
                onClicked: page.openBoxPicker(trainingVM.currentCard.id || "", trainingVM.currentCard.question || "")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 5
            radius: 3
            color: Theme.zinc800
            Rectangle {
                height: parent.height
                radius: 3
                color: Theme.blue500
                width: parent.width * (trainingVM.totalCount > 0 ? Math.min(1.0, (trainingVM.currentIndex + 1) / trainingVM.totalCount) : 0)
                Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            }
        }

        // Active 3D Flip Card (explicit id so Rotation origin stays strictly centered)
        Item {
            id: activeFlipCard
            Layout.fillWidth: true
            implicitHeight: 320

            readonly property string st: trainingVM.currentCard && trainingVM.currentCard.status ? trainingVM.currentCard.status : "unseen"
            readonly property color accent: page.statusAccent(st)

            transform: Rotation {
                id: activeFlipRot
                origin.x: activeFlipCard.width / 2
                origin.y: activeFlipCard.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: trainingVM.answerRevealed ? 180 : 0
                Behavior on angle { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
            }

            // Question side
            Rectangle {
                anchors.fill: parent
                visible: activeFlipRot.angle < 90
                radius: Theme.radiusLg
                color: "#121622"
                border.width: 1
                border.color: Theme.alpha(activeFlipCard.accent, 0.5)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle { width: 7; height: 7; radius: 4; color: activeFlipCard.accent }
                        MonoText {
                            text: ((trainingVM.currentCard.directionTitle || "") + " / " + (trainingVM.currentCard.levelLabel || "")).toUpperCase()
                            color: Theme.zinc400
                            font.pixelSize: Typography.xs
                        }
                        Item { Layout.fillWidth: true }
                        Spinner { visible: trainingVM.isTransformingCase; size: 14 }
                    }

                    Item { Layout.fillHeight: true }
                    AppText {
                        Layout.fillWidth: true
                        text: trainingVM.currentCard.question || ""
                        font.pixelSize: Typography.lg
                        font.weight: Typography.semibold
                        lineHeight: 1.4
                        wrapMode: Text.WordWrap
                    }
                    Item { Layout.fillHeight: true }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: trainingVM.toggleFlip()
                }
            }

            // Answer side
            Rectangle {
                id: activeBack
                anchors.fill: parent
                visible: activeFlipRot.angle >= 90
                radius: Theme.radiusLg
                color: "#0f1420"
                border.width: 1
                border.color: Theme.alpha(activeFlipCard.accent, 0.55)
                transform: Rotation {
                    origin.x: activeBack.width / 2
                    origin.y: activeBack.height / 2
                    axis { x: 0; y: 1; z: 0 }
                    angle: 180
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 12

                    MonoText {
                        text: I18n.t("ВІДПОВІДЬ", "ANSWER")
                        color: Theme.blue400
                        font.pixelSize: Typography.xs
                        font.weight: Typography.bold
                    }

                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: activeAns.implicitHeight
                        clip: true
                        AppText {
                            id: activeAns
                            width: parent.width
                            text: trainingVM.currentCard.answer || ""
                            color: Theme.zinc100
                            font.pixelSize: Typography.base
                            lineHeight: 1.5
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: trainingVM.toggleFlip()
                }
            }
        }

        // Inline session note
        DarkCard {
            Layout.fillWidth: true
            padding: 12
            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10
                Icon { name: "sticky-note"; size: 14; color: Theme.blue400 }
                DarkTextField {
                    Layout.fillWidth: true
                    appearance: "solid"
                    placeholderText: I18n.t("Нотатка до цієї картки…", "Note for this card…")
                    text: trainingVM.currentCard.note || ""
                    onEditingFinished: trainingVM.saveCardNote(trainingVM.currentCard.id || "", text)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            TactileButton {
                variant: "ghost"
                text: I18n.t("Назад", "Back")
                enabled: trainingVM.canGoBack
                onClicked: trainingVM.previousCard()
            }
            TactileButton {
                variant: "secondary"
                iconLeft: "rotate-ccw"
                text: trainingVM.answerRevealed ? I18n.t("Питання", "Question") : I18n.t("Показати відповідь", "Show answer")
                onClicked: trainingVM.toggleFlip()
            }
            Item { Layout.fillWidth: true }
            TactileButton {
                variant: "secondary"
                text: I18n.t("Не знаю", "Needs review")
                onClicked: trainingVM.markForReview()
            }
            TactileButton {
                variant: "primary"
                text: I18n.t("Знаю", "I know")
                onClicked: trainingVM.markKnown()
            }
        }
    }

    // Session Completed Summary
    DarkCard {
        visible: trainingVM.sessionActive && trainingVM.sessionCompleted
        Layout.fillWidth: true
        Layout.maximumWidth: 620
        Layout.alignment: Qt.AlignHCenter
        padding: 28

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 14

            AppText {
                text: I18n.t("Сесію завершено", "Session completed")
                font.pixelSize: Typography.xl
                font.weight: Typography.bold
            }
            AppText {
                text: I18n.t("Знаю: %1 · Повторити: %2", "Known: %1 · Review: %2")
                          .arg(trainingVM.knownInSessionCount).arg(trainingVM.reviewInSessionCount)
                color: Theme.zinc300
                font.pixelSize: Typography.base
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                TactileButton {
                    visible: trainingVM.hardCardsCount > 0
                    variant: "secondary"
                    text: I18n.t("Повторити складні (%1)", "Retry hard (%1)").arg(trainingVM.hardCardsCount)
                    onClicked: trainingVM.retryHardCards()
                }
                Item { Layout.fillWidth: true }
                TactileButton {
                    variant: "primary"
                    text: I18n.t("Готово", "Done")
                    onClicked: trainingVM.exitSession()
                }
            }
        }
    }

    // =========================================================================
    // SOLID OPAQUE MODAL 1: NEW BOX ("Нова коробка")
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.folderModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.84)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.folderModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 440)
            implicitHeight: folderModalCol.implicitHeight + 44
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: folderModalCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 22
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Нова коробка для карток", "New card box")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    TactileButton {
                        variant: "ghost"
                        iconLeft: "x"
                        iconSize: 14
                        implicitHeight: 28
                        onClicked: page.folderModalOpen = false
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    AppText { text: I18n.t("Назва коробки", "Box name"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    DarkTextField {
                        Layout.fillWidth: true
                        appearance: "solid"
                        placeholderText: I18n.t("Напр.: Перед співбесідою в Google", "e.g., Interview prep")
                        text: page.newFolderName
                        onTextChanged: page.newFolderName = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    AppText { text: I18n.t("Опис (необов'язково)", "Description (optional)"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    DarkTextField {
                        Layout.fillWidth: true
                        appearance: "solid"
                        placeholderText: I18n.t("Короткий опис добірки", "Short description")
                        text: page.newFolderDesc
                        onTextChanged: page.newFolderDesc = text
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppText { text: I18n.t("Акцент:", "Accent:"); color: Theme.zinc400; font.pixelSize: Typography.xs }
                    Repeater {
                        model: ["#3b82f6", "#10b981", "#ef4444"]
                        Rectangle {
                            required property string modelData
                            width: 24; height: 24; radius: 12
                            color: modelData
                            border.width: page.newFolderColor === modelData ? 2 : 0
                            border.color: "#ffffff"
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.newFolderColor = modelData
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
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
                        enabled: page.newFolderName.trim().length > 0
                        onClicked: {
                            if (trainingVM.createFolder(page.newFolderName, page.newFolderColor, page.newFolderDesc)) {
                                page.folderModalOpen = false
                                toast.show(I18n.t("Коробку створено", "Box created"), "success")
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID OPAQUE MODAL 2: AI CARD GENERATOR ("Створити власні картки з ШІ")
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.aiModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.86)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.aiModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 620)
            height: Math.min(parent.height - 60, aiModalScroll.contentHeight + 48)
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            Flickable {
                id: aiModalScroll
                anchors.fill: parent
                anchors.margins: 22
                contentHeight: aiModalCol.implicitHeight
                clip: true

                ColumnLayout {
                    id: aiModalCol
                    width: aiModalScroll.width
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        AppText {
                            Layout.fillWidth: true
                            text: I18n.t("Створити власні картки з ШІ", "Create custom cards with AI")
                            font.pixelSize: Typography.base
                            font.weight: Typography.bold
                        }
                        TactileButton {
                            variant: "ghost"
                            iconLeft: "x"
                            iconSize: 14
                            implicitHeight: 28
                            onClicked: page.aiModalOpen = false
                        }
                    }

                    // Track
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        MonoText { caps: true; text: I18n.t("Напрям", "Track"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: ["backend", "frontend", "devops", "qa", "pm"]
                                TactileButton {
                                    required property string modelData
                                    variant: page.genDirection === modelData ? "primary" : "secondary"
                                    text: modelData.toUpperCase()
                                    fontSize: Typography.tiny
                                    implicitHeight: 30
                                    onClicked: page.genDirection = modelData
                                }
                            }
                        }
                    }

                    // Topic / stack
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        MonoText { caps: true; text: I18n.t("Тема або стек (необов'язково)", "Topic or stack (optional)"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        DarkTextField {
                            Layout.fillWidth: true
                            appearance: "solid"
                            placeholderText: I18n.t("Напр.: FastAPI, Docker мережі, індекси PostgreSQL…", "e.g., FastAPI, Docker networking…")
                            text: page.genTopic
                            onTextChanged: page.genTopic = text
                        }
                    }

                    // Level & Count
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            MonoText { caps: true; text: I18n.t("Складність", "Level"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                            Flow {
                                spacing: 6
                                Repeater {
                                    model: [
                                        { value: "all", label: I18n.t("Усі", "All") },
                                        { value: "junior", label: "Junior" },
                                        { value: "middle", label: "Middle" },
                                        { value: "senior", label: "Senior" }
                                    ]
                                    TactileButton {
                                        required property var modelData
                                        variant: page.genLevel === modelData.value ? "primary" : "secondary"
                                        text: modelData.label
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        onClicked: page.genLevel = modelData.value
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            spacing: 6
                            MonoText { caps: true; text: I18n.t("Кількість (макс. 20)", "Count (max 20)"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                            RowLayout {
                                spacing: 6
                                Repeater {
                                    model: [5, 10, 15, 20]
                                    TactileButton {
                                        required property int modelData
                                        variant: page.genCount === modelData ? "primary" : "secondary"
                                        text: String(modelData)
                                        fontSize: Typography.tiny
                                        implicitHeight: 28
                                        onClicked: page.genCount = modelData
                                    }
                                }
                            }
                        }
                    }

                    // Kind
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        MonoText { caps: true; text: I18n.t("Вид питань", "Question type"); color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: [
                                    { value: "any", label: I18n.t("Будь-який", "Any") },
                                    { value: "classic", label: I18n.t("Питання з бази", "Classic") },
                                    { value: "cases", label: I18n.t("Практичні кейси", "Cases") },
                                    { value: "transform", label: I18n.t("Кейс із бази (ШІ)", "AI Case") }
                                ]
                                TactileButton {
                                    required property var modelData
                                    variant: page.genKind === modelData.value ? "primary" : "secondary"
                                    text: modelData.label
                                    fontSize: Typography.tiny
                                    implicitHeight: 28
                                    onClicked: page.genKind = modelData.value
                                }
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
                            text: !page.aiReady
                                ? page.aiNotReadyText
                                : (trainingVM.isGeneratingCards ? I18n.t("Генерація…", "Generating…") : I18n.t("Згенерувати картки", "Generate cards"))
                            busy: trainingVM.isGeneratingCards
                            enabled: page.aiReady && !trainingVM.isGeneratingCards
                            implicitHeight: 36
                            onClicked: trainingVM.generateAiCards(page.genDirection, page.genLevel, page.genTopic, page.genKind, page.genCount)
                        }
                        Item { Layout.fillWidth: true }
                    }

                    // Generated drafts preview
                    ColumnLayout {
                        visible: trainingVM.generatedDraftCards.length > 0
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.borderFaint }
                        AppText {
                            text: I18n.t("Згенеровано %1 карток — оберіть для збереження:", "Generated %1 cards — select to save:").arg(trainingVM.generatedDraftCards.length)
                            color: Theme.zinc300
                            font.pixelSize: Typography.xs
                            font.weight: Typography.semibold
                        }

                        Repeater {
                            model: trainingVM.generatedDraftCards
                            Rectangle {
                                required property var modelData
                                required property int index
                                readonly property bool checked: Boolean(page.genSelectedIndices[index])
                                Layout.fillWidth: true
                                implicitHeight: draftRow.implicitHeight + 16
                                radius: Theme.radiusSm
                                color: checked ? Theme.alpha("#3b82f6", 0.14) : "#171c28"
                                border.width: 1
                                border.color: checked ? Theme.alpha("#3b82f6", 0.5) : Theme.borderGlass

                                RowLayout {
                                    id: draftRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    spacing: 10
                                    Icon {
                                        name: checked ? "circle-check" : "circle-plus"
                                        size: 16
                                        color: checked ? "#60a5fa" : Theme.zinc500
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        AppText { Layout.fillWidth: true; text: modelData.question || ""; font.pixelSize: Typography.xs; font.weight: Typography.medium; wrapMode: Text.WordWrap }
                                        AppText { Layout.fillWidth: true; text: modelData.answer || ""; color: Theme.zinc400; font.pixelSize: Typography.micro; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        const next = Object.assign({}, page.genSelectedIndices)
                                        next[index] = !checked
                                        page.genSelectedIndices = next
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Item { Layout.fillWidth: true }
                            TactileButton {
                                variant: "primary"
                                text: I18n.t("Зберегти обрані", "Save selected")
                                implicitHeight: 36
                                onClicked: {
                                    const idxs = []
                                    for (let i = 0; i < trainingVM.generatedDraftCards.length; ++i) {
                                        if (page.genSelectedIndices[i]) idxs.push(i)
                                    }
                                    const saved = trainingVM.saveGeneratedDraftCards(idxs, page.genTargetFolderId)
                                    if (saved > 0) {
                                        page.aiModalOpen = false
                                        toast.show(I18n.t("Збережено карток: %1", "Saved cards: %1").arg(saved), "success")
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID OPAQUE MODAL 3: CUSTOM BOX PICKER ("Додати у власну коробку")
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.boxPickerOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.84)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.boxPickerOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 420)
            implicitHeight: pickerCol.implicitHeight + 40
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: pickerCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 20
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    AppText {
                        Layout.fillWidth: true
                        text: I18n.t("Додати у власні коробки", "Add to custom boxes")
                        font.pixelSize: Typography.base
                        font.weight: Typography.bold
                    }
                    TactileButton {
                        variant: "ghost"
                        iconLeft: "x"
                        iconSize: 14
                        implicitHeight: 28
                        onClicked: page.boxPickerOpen = false
                    }
                }

                AppText {
                    Layout.fillWidth: true
                    text: page.boxPickerCardTitle
                    color: Theme.zinc400
                    font.pixelSize: Typography.xs
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    wrapMode: Text.WordWrap
                }

                AppText {
                    visible: trainingVM.customFolders.length === 0
                    Layout.fillWidth: true
                    text: I18n.t("У вас ще немає власних коробок. Створіть першу нижче.", "No custom boxes yet. Create one below.")
                    color: Theme.zinc500
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }

                Repeater {
                    model: trainingVM.customFolders
                    Rectangle {
                        required property var modelData
                        readonly property var cardMatch: page.catalogCards.find(c => c.id === page.boxPickerCardId)
                        readonly property bool inBox: cardMatch ? (cardMatch.folders || []).indexOf(modelData.id) >= 0 : false
                        Layout.fillWidth: true
                        implicitHeight: 38
                        radius: Theme.radiusSm
                        color: inBox ? Theme.alpha("#3b82f6", 0.16) : "#171c28"
                        border.width: 1
                        border.color: inBox ? Theme.alpha("#3b82f6", 0.55) : Theme.borderGlass

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10
                            Icon { name: inBox ? "circle-check" : "circle-plus"; size: 15; color: inBox ? "#60a5fa" : Theme.zinc500 }
                            AppText { Layout.fillWidth: true; text: modelData.name; font.pixelSize: Typography.xs }
                            MonoText { text: modelData.count; color: Theme.zinc400; font.pixelSize: Typography.tiny }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: trainingVM.toggleCardInFolder(page.boxPickerCardId, modelData.id)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    TactileButton {
                        variant: "secondary"
                        iconLeft: "plus"
                        iconSize: 12
                        text: I18n.t("Нова коробка", "New box")
                        fontSize: Typography.xs
                        implicitHeight: 32
                        onClicked: {
                            page.boxPickerOpen = false
                            page.newFolderName = ""
                            page.newFolderDesc = ""
                            page.folderModalOpen = true
                        }
                    }
                    Item { Layout.fillWidth: true }
                    TactileButton {
                        variant: "primary"
                        text: I18n.t("Готово", "Done")
                        fontSize: Typography.xs
                        implicitHeight: 32
                        onClicked: page.boxPickerOpen = false
                    }
                }
            }
        }
    }

    // =========================================================================
    // SOLID OPAQUE MODAL 4: INLINE CARD NOTE EDITOR
    // =========================================================================
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: page.noteModalOpen
        color: Qt.rgba(0.02, 0.03, 0.05, 0.84)
        z: 100

        MouseArea { anchors.fill: parent; onClicked: page.noteModalOpen = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 440)
            implicitHeight: noteCol.implicitHeight + 40
            radius: Theme.radiusLg
            color: "#131722"
            border.width: 1
            border.color: Theme.alpha(Theme.zinc400, 0.22)

            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: noteCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 20
                spacing: 12

                AppText {
                    text: I18n.t("Нотатка до картки", "Card note")
                    font.pixelSize: Typography.base
                    font.weight: Typography.bold
                }
                DarkTextArea {
                    id: cardNoteInput
                    Layout.fillWidth: true
                    implicitHeight: 110
                    text: page.noteEditText
                    onTextChanged: page.noteEditText = text
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Item { Layout.fillWidth: true }
                    TactileButton { variant: "ghost"; text: I18n.t("Скасувати", "Cancel"); implicitHeight: 32; onClicked: page.noteModalOpen = false }
                    TactileButton {
                        variant: "primary"
                        text: I18n.t("Зберегти", "Save")
                        implicitHeight: 32
                        onClicked: {
                            trainingVM.saveCardNote(page.noteEditCardId, page.noteEditText)
                            page.noteModalOpen = false
                            toast.show(I18n.t("Нотатку збережено", "Note saved"), "success")
                        }
                    }
                }
            }
        }
    }
}
