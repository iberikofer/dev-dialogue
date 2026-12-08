import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Minimalistic Pokemon-style Collectible Holographic Achievement Card:
// Floats directly over the dimmed scrim, tilts gently in 3D (±18 deg) following
// pointer movement with smooth spring-back, and renders an iridescent prism foil
// sheen + moving specular glare across the card surface.
Item {
    id: modal

    property var achievement: null
    readonly property bool open: achievement !== null
    signal closeRequested()

    // Normalized pointer coordinates in [-1, 1] relative to card center
    property real pointerNx: 0.0
    property real pointerNy: 0.0
    property bool pointerActive: false

    // Smoothed tilt angles (degrees) — strictly limited tilt, never 360 spin
    property real tiltX: pointerActive ? (-pointerNy * 18.0) : 0.0
    property real tiltY: pointerActive ? (pointerNx * 18.0) : 0.0
    Behavior on tiltX { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    Behavior on tiltY { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    onTiltXChanged: holoCanvas.requestPaint()
    onTiltYChanged: holoCanvas.requestPaint()

    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    z: 1200
    visible: open || backdrop.opacity > 0.01
    enabled: open

    onOpenChanged: {
        if (open) {
            const host = modal.ApplicationWindow.contentItem
                ? modal.ApplicationWindow.contentItem : modal.Window.contentItem
            if (host && modal.parent !== host)
                modal.parent = host
            pointerActive = false
            pointerNx = 0.0
            pointerNy = 0.0
            forceActiveFocus()
            entranceAnim.restart()
            holoCanvas.requestPaint()
        }
    }

    Keys.onEscapePressed: modal.closeRequested()

    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "#000000"
        opacity: modal.open ? 0.74 : 0.0
        Behavior on opacity { NumberAnimation { duration: 180 } }
    }

    // Backdrop click / wheel catcher closes the card
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (wheel) => wheel.accepted = true
        onClicked: modal.closeRequested()
    }

    // Dynamic ambient shadow behind the floating Holo card
    Rectangle {
        width: holoCard.width
        height: holoCard.height
        x: holoCard.x - modal.tiltY * 1.15
        y: holoCard.y + 18 + modal.tiltX * 0.95
        radius: holoCard.radius
        color: "#000000"
        opacity: modal.open ? 0.58 : 0.0
        scale: modal.open ? 0.96 : 0.88
        Behavior on opacity { NumberAnimation { duration: 180 } }
    }

    // Collectible Holographic Card (280 x 390)
    Rectangle {
        id: holoCard

        readonly property bool unlocked: modal.achievement && modal.achievement.unlocked === true
        readonly property color accent1: unlocked && modal.achievement && modal.achievement.accentPrimary
            ? modal.achievement.accentPrimary : "#71717a"
        readonly property color accent2: unlocked && modal.achievement && modal.achievement.accentSecondary
            ? modal.achievement.accentSecondary : "#3f3f46"

        width: 280
        height: 390
        anchors.centerIn: parent
        radius: 20
        color: "#0c0f18"
        clip: true
        opacity: modal.open ? 1.0 : 0.0
        scale: 1.0

        ParallelAnimation {
            id: entranceAnim
            NumberAnimation { target: holoCard; property: "scale"; from: 0.88; to: 1.0; duration: 240; easing.type: Easing.OutBack }
        }

        Behavior on opacity { NumberAnimation { duration: 180 } }

        transform: [
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 1; y: 0; z: 0 }
                angle: modal.tiltX
            },
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: modal.tiltY
            }
        ]

        // Swallow clicks inside the card itself & track pointer for holo tilt/glare
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onEntered: (mouse) => updatePointer(mouse.x, mouse.y)
            onPositionChanged: (mouse) => updatePointer(mouse.x, mouse.y)
            onExited: {
                modal.pointerActive = false
                modal.pointerNx = 0.0
                modal.pointerNy = 0.0
                holoCanvas.requestPaint()
            }
            onClicked: (mouse) => { mouse.accepted = true }

            function updatePointer(px, py) {
                modal.pointerActive = true
                modal.pointerNx = Math.max(-1.0, Math.min(1.0, (px / holoCard.width - 0.5) * 2.0))
                modal.pointerNy = Math.max(-1.0, Math.min(1.0, (py / holoCard.height - 0.5) * 2.0))
                holoCanvas.requestPaint()
            }
        }

        // Procedural Holographic Foil & Specular Glare Layer
        Canvas {
            id: holoCanvas
            anchors.fill: parent
            renderStrategy: Canvas.Cooperative

            onPaint: {
                const ctx = getContext("2d")
                const w = width
                const h = height
                if (w <= 0 || h <= 0) return
                ctx.reset()

                const unlocked = holoCard.unlocked
                const c1 = holoCard.accent1
                const c2 = holoCard.accent2
                const nx = modal.tiltY / 18.0
                const ny = -modal.tiltX / 18.0

                // 1. Card metallic dark base gradient
                const baseGrad = ctx.createLinearGradient(0, 0, w, h)
                if (unlocked) {
                    baseGrad.addColorStop(0.0, Qt.rgba(c1.r * 0.22, c1.g * 0.22, c1.b * 0.26, 1.0).toString())
                    baseGrad.addColorStop(0.5, "#0d111a")
                    baseGrad.addColorStop(1.0, Qt.rgba(c2.r * 0.24, c2.g * 0.24, c2.b * 0.28, 1.0).toString())
                } else {
                    baseGrad.addColorStop(0.0, "#1c1c22")
                    baseGrad.addColorStop(0.5, "#111116")
                    baseGrad.addColorStop(1.0, "#18181f")
                }
                ctx.fillStyle = baseGrad
                ctx.fillRect(0, 0, w, h)

                // 2. Holographic iridescent rainbow foil bands (unlocked cards)
                if (unlocked) {
                    const shift = nx * w * 0.55 + ny * h * 0.28
                    const holoGrad = ctx.createLinearGradient(
                        -w * 0.35 + shift, -h * 0.15,
                        w * 1.25 + shift, h * 1.05
                    )
                    const foilAlpha = modal.pointerActive ? 0.34 : 0.19
                    holoGrad.addColorStop(0.00, "rgba(255, 255, 255, 0.0)")
                    holoGrad.addColorStop(0.18, "rgba(244, 114, 182, " + foilAlpha + ")")
                    holoGrad.addColorStop(0.32, "rgba(250, 204, 21, " + foilAlpha + ")")
                    holoGrad.addColorStop(0.46, "rgba(52, 211, 153, " + (foilAlpha * 1.05) + ")")
                    holoGrad.addColorStop(0.60, "rgba(56, 189, 248, " + (foilAlpha * 1.1) + ")")
                    holoGrad.addColorStop(0.74, "rgba(167, 139, 250, " + foilAlpha + ")")
                    holoGrad.addColorStop(0.90, "rgba(255, 255, 255, 0.0)")
                    ctx.fillStyle = holoGrad
                    ctx.fillRect(0, 0, w, h)

                    // Subtle diagonal prism scan-lines
                    ctx.strokeStyle = modal.pointerActive ? "rgba(255, 255, 255, 0.07)" : "rgba(255, 255, 255, 0.035)"
                    ctx.lineWidth = 1
                    const step = 12
                    const lineShift = ((nx + ny) * 24) % step
                    for (let pos = -h + lineShift; pos < w + h; pos += step) {
                        ctx.beginPath()
                        ctx.moveTo(pos, 0)
                        ctx.lineTo(pos - h * 0.45, h)
                        ctx.stroke()
                    }
                }

                // 3. Moving specular spotlight glare tracking the pointer
                const gx = w * (0.5 + nx * 0.42)
                const gy = h * (0.42 + ny * 0.38)
                const glare = ctx.createRadialGradient(gx, gy, 8, gx, gy, w * 0.85)
                const glareStrength = unlocked
                    ? (modal.pointerActive ? 0.36 : 0.18)
                    : (modal.pointerActive ? 0.16 : 0.07)
                glare.addColorStop(0.0, "rgba(255, 255, 255, " + glareStrength + ")")
                glare.addColorStop(0.45, unlocked ? Qt.rgba(c2.r, c2.g, c2.b, glareStrength * 0.35).toString() : "rgba(255,255,255,0.03)")
                glare.addColorStop(1.0, "rgba(255, 255, 255, 0.0)")
                ctx.fillStyle = glare
                ctx.fillRect(0, 0, w, h)

                // 4. Fine foil sparkle specks for unlocked cards
                if (unlocked) {
                    const pts = [
                        [0.18, 0.22], [0.82, 0.19], [0.25, 0.64], [0.76, 0.58],
                        [0.48, 0.14], [0.62, 0.72], [0.15, 0.44], [0.86, 0.39]
                    ]
                    for (let i = 0; i < pts.length; i++) {
                        const sx = pts[i][0] * w + nx * (i % 2 === 0 ? 6 : -6)
                        const sy = pts[i][1] * h + ny * (i % 2 === 0 ? -5 : 5)
                        const dist = Math.hypot(sx - gx, sy - gy) / (w * 0.75)
                        const alpha = Math.max(0.08, 0.65 - dist * 0.6)
                        ctx.fillStyle = "rgba(255, 255, 255, " + alpha + ")"
                        ctx.beginPath()
                        ctx.arc(sx, sy, (i % 3 === 0) ? 1.8 : 1.1, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }

                // 5. Inner foil framing border
                const rim = ctx.createLinearGradient(0, 0, w, h)
                if (unlocked) {
                    rim.addColorStop(0.0, Qt.rgba(c1.r, c1.g, c1.b, 0.85).toString())
                    rim.addColorStop(0.5, "rgba(255, 255, 255, 0.55)")
                    rim.addColorStop(1.0, Qt.rgba(c2.r, c2.g, c2.b, 0.85).toString())
                } else {
                    rim.addColorStop(0.0, "rgba(161, 161, 170, 0.32)")
                    rim.addColorStop(1.0, "rgba(63, 63, 70, 0.4)")
                }
                ctx.strokeStyle = rim
                ctx.lineWidth = 3
                ctx.strokeRect(8, 8, w - 16, h - 16)
            }
        }

        // Card outer border highlight
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 2
            border.color: holoCard.unlocked
                ? Theme.alpha(holoCard.accent1, 0.72)
                : Theme.alpha(Theme.zinc500, 0.38)
        }

        // Minimalistic card contents: Centered emblem + Title + Subtle date/status pill
        Item {
            anchors.fill: parent
            anchors.margins: 24

            // Center emblem with subtle parallax offset
            AchievementBadge3D {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: -36
                transform: Translate {
                    x: modal.pointerActive ? modal.pointerNx * 7 : 0
                    y: modal.pointerActive ? modal.pointerNy * 7 : 0
                    Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                    Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                }
                size: 138
                shape: modal.achievement ? (modal.achievement.shape || "trophy") : "trophy"
                primaryColor: holoCard.accent1
                secondaryColor: holoCard.accent2
                unlocked: holoCard.unlocked
            }

            // Minimal footer: Title + subtle date or Locked pill
            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 6
                spacing: 10

                AppText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: modal.achievement ? (modal.achievement.title || "") : ""
                    font.pixelSize: Typography.lg
                    font.weight: Typography.bold
                    color: holoCard.unlocked ? Theme.textPrimary : Theme.zinc400
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: statusText.implicitWidth + 20
                    implicitHeight: 24
                    radius: 12
                    color: holoCard.unlocked
                        ? Theme.alpha(Theme.emerald500, 0.16)
                        : Theme.alpha(Theme.zinc800, 0.72)
                    border.width: 1
                    border.color: holoCard.unlocked
                        ? Theme.alpha(Theme.emerald400, 0.45)
                        : Theme.alpha(Theme.zinc600, 0.45)

                    MonoText {
                        id: statusText
                        anchors.centerIn: parent
                        text: holoCard.unlocked
                            ? (modal.achievement && modal.achievement.unlockedDateText !== ""
                                ? modal.achievement.unlockedDateText
                                : I18n.t("Отримано", "Unlocked"))
                            : I18n.t("Закрито", "Locked")
                        color: holoCard.unlocked ? Theme.emerald300 : Theme.zinc400
                        font.pixelSize: Typography.micro
                        font.weight: Typography.semibold
                    }
                }
            }
        }
    }
}
