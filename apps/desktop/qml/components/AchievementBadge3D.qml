import QtQuick
import DevDialogue.App

// Vivid multicolored 3D-styled achievement badge rendered procedurally on Canvas
// with metallic bevel, specular gleam, and distinct geometric emblem per achievement.
Item {
    id: root

    property string shape: "trophy"
    property color primaryColor: "#fbbf24"
    property color secondaryColor: "#38bdf8"
    property color tertiaryColor: "transparent"
    readonly property color effectiveTertiaryColor: tertiaryColor.a > 0
        ? tertiaryColor
        : Qt.rgba(
            Math.min(1, primaryColor.r * 0.55 + secondaryColor.r * 0.45 + 0.18),
            Math.min(1, primaryColor.g * 0.25 + secondaryColor.g * 0.35 + 0.05),
            Math.min(1, primaryColor.b * 0.45 + secondaryColor.b * 0.55 + 0.22),
            1.0)
    property real glowStrength: 0.42
    property real colorMix: 1.0 // 0.0 = matte monochrome, 1.0 = full vibrant colors (smoothly animated!)
    property bool unlocked: true
    property int size: 56
    property real sheenProgress: -1.0 // -1 = off, 0..1 = diagonal top-left -> bottom-right gloss sweep

    function triggerReturnSheen() {
        sheenAnim.restart()
    }

    NumberAnimation {
        id: sheenAnim
        target: root
        property: "sheenProgress"
        from: 0.0
        to: 1.0
        duration: 520
        easing.type: Easing.OutCubic
        onFinished: root.sheenProgress = -1.0
    }

    implicitWidth: size
    implicitHeight: size

    onShapeChanged: canvas.requestPaint()
    onPrimaryColorChanged: canvas.requestPaint()
    onSecondaryColorChanged: canvas.requestPaint()
    onTertiaryColorChanged: canvas.requestPaint()
    onGlowStrengthChanged: canvas.requestPaint()
    onColorMixChanged: canvas.requestPaint()
    onUnlockedChanged: canvas.requestPaint()
    onSizeChanged: canvas.requestPaint()
    onSheenProgressChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        renderStrategy: Canvas.Cooperative

        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            if (w <= 0 || h <= 0) return
            ctx.reset()

            const cx = w / 2
            const cy = h / 2
            const r = Math.min(w, h) * 0.44

            const mix = root.unlocked ? Math.max(0.0, Math.min(1.0, root.colorMix)) : 0.0
            const lerpCol = (cA, cB, t) => Qt.rgba(
                cA.r + (cB.r - cA.r) * t,
                cA.g + (cB.g - cA.g) * t,
                cA.b + (cB.b - cA.b) * t,
                1.0
            ).toString()

            const c1 = lerpCol(Qt.color("#3f3f46"), root.primaryColor, mix)
            const c2 = lerpCol(Qt.color("#27272a"), root.secondaryColor, mix)
            const c3 = lerpCol(Qt.color("#27272a"), root.effectiveTertiaryColor, mix)

            // Clean blue/primary outer halo fading in smoothly with colorMix
            const effGlow = root.glowStrength * mix
            if (effGlow > 0.005) {
                const halo = ctx.createRadialGradient(cx, cy, r * 0.30, cx, cy, r * 1.20)
                halo.addColorStop(0.0, Qt.rgba(root.primaryColor.r, root.primaryColor.g, root.primaryColor.b, Math.min(0.45, effGlow)).toString())
                halo.addColorStop(0.55, Qt.rgba(root.secondaryColor.r, root.secondaryColor.g, root.secondaryColor.b, Math.min(0.24, effGlow * 0.45)).toString())
                halo.addColorStop(1.0, "rgba(0,0,0,0)")
                ctx.fillStyle = halo
                ctx.beginPath()
                ctx.arc(cx, cy, r * 1.24, 0, Math.PI * 2)
                ctx.fill()
            }

            // Metallic outer ring bevel smoothly blending from matte gray to vibrant colors
            const rimGrad = ctx.createLinearGradient(cx - r, cy - r, cx + r, cy + r)
            rimGrad.addColorStop(0.0, lerpCol(Qt.color("#52525b"), Qt.color("#ffffff"), mix))
            rimGrad.addColorStop(0.28, lerpCol(Qt.color("#3f3f46"), root.primaryColor, mix))
            rimGrad.addColorStop(0.62, c3)
            rimGrad.addColorStop(1.0, c2)
            ctx.fillStyle = rimGrad
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.fill()

            // Inner recessed jewel disc with crisp dark inner halo rim for depth (smoothly blended!)
            const innerR = r * 0.80
            const discGrad = ctx.createRadialGradient(cx, cy, innerR * 0.14, cx, cy, innerR)
            discGrad.addColorStop(0.0, lerpCol(Qt.color("#27272a"), root.primaryColor, mix))
            discGrad.addColorStop(0.56, lerpCol(Qt.color("#1e1e24"), root.secondaryColor, mix))
            discGrad.addColorStop(0.84, lerpCol(Qt.color("#18181d"), root.effectiveTertiaryColor, mix))
            discGrad.addColorStop(1.0, lerpCol(Qt.color("#121215"), Qt.color("#09090b"), mix))
            ctx.fillStyle = discGrad
            ctx.beginPath()
            ctx.arc(cx, cy, innerR, 0, Math.PI * 2)
            ctx.fill()

            // Emblem polygon in the center
            ctx.save()
            ctx.translate(cx, cy)
            const er = innerR * 0.62

            const drawStar = (pts, outer, inner) => {
                ctx.beginPath()
                for (let i = 0; i < pts * 2; i++) {
                    const ang = (i * Math.PI) / pts - Math.PI / 2
                    const rad = (i % 2 === 0) ? outer : inner
                    const px = Math.cos(ang) * rad
                    const py = Math.sin(ang) * rad
                    if (i === 0) ctx.moveTo(px, py)
                    else ctx.lineTo(px, py)
                }
                ctx.closePath()
            }

            if (root.shape === "gem") {
                ctx.beginPath()
                ctx.moveTo(0, -er)
                ctx.lineTo(er * 0.82, -er * 0.18)
                ctx.lineTo(0, er)
                ctx.lineTo(-er * 0.82, -er * 0.18)
                ctx.closePath()
            } else if (root.shape === "shield") {
                ctx.beginPath()
                ctx.moveTo(0, -er)
                ctx.lineTo(er * 0.82, -er * 0.55)
                ctx.lineTo(er * 0.65, er * 0.35)
                ctx.lineTo(0, er)
                ctx.lineTo(-er * 0.65, er * 0.35)
                ctx.lineTo(-er * 0.82, -er * 0.55)
                ctx.closePath()
            } else if (root.shape === "crown") {
                ctx.beginPath()
                ctx.moveTo(-er * 0.85, er * 0.6)
                ctx.lineTo(-er * 0.9, -er * 0.45)
                ctx.lineTo(-er * 0.35, er * 0.05)
                ctx.lineTo(0, -er * 0.78)
                ctx.lineTo(er * 0.35, er * 0.05)
                ctx.lineTo(er * 0.9, -er * 0.45)
                ctx.lineTo(er * 0.85, er * 0.6)
                ctx.closePath()
            } else if (root.shape === "bolt") {
                ctx.beginPath()
                ctx.moveTo(er * 0.15, -er)
                ctx.lineTo(-er * 0.55, er * 0.08)
                ctx.lineTo(0, er * 0.08)
                ctx.lineTo(-er * 0.18, er)
                ctx.lineTo(er * 0.58, -er * 0.1)
                ctx.lineTo(er * 0.05, -er * 0.1)
                ctx.closePath()
            } else if (root.shape === "flame") {
                ctx.beginPath()
                ctx.moveTo(0, -er)
                ctx.quadraticCurveTo(er * 0.85, -er * 0.15, er * 0.45, er * 0.72)
                ctx.quadraticCurveTo(0, er * 1.05, -er * 0.45, er * 0.72)
                ctx.quadraticCurveTo(-er * 0.85, -er * 0.15, 0, -er)
                ctx.closePath()
            } else if (root.shape === "compass") {
                drawStar(4, er, er * 0.34)
            } else if (root.shape === "trophy") {
                ctx.beginPath()
                ctx.moveTo(-er * 0.72, -er * 0.78)
                ctx.lineTo(er * 0.72, -er * 0.78)
                ctx.lineTo(er * 0.48, er * 0.18)
                ctx.lineTo(er * 0.18, er * 0.38)
                ctx.lineTo(er * 0.42, er * 0.78)
                ctx.lineTo(-er * 0.42, er * 0.78)
                ctx.lineTo(-er * 0.18, er * 0.38)
                ctx.lineTo(-er * 0.48, er * 0.18)
                ctx.closePath()
            } else if (root.shape === "book") {
                ctx.beginPath()
                ctx.moveTo(-er * 0.8, -er * 0.65)
                ctx.lineTo(0, -er * 0.42)
                ctx.lineTo(er * 0.8, -er * 0.65)
                ctx.lineTo(er * 0.8, er * 0.58)
                ctx.lineTo(0, er * 0.82)
                ctx.lineTo(-er * 0.8, er * 0.58)
                ctx.closePath()
            } else {
                drawStar(5, er, er * 0.44)
            }

            // Clean foreground emblem fill (smoothly lerped with zero pop!)
            const embGrad = ctx.createLinearGradient(-er, -er, er, er)
            embGrad.addColorStop(0.0, lerpCol(Qt.color("#71717a"), Qt.color("#ffffff"), mix))
            embGrad.addColorStop(0.55, lerpCol(Qt.color("#52525b"), root.primaryColor, mix))
            embGrad.addColorStop(1.0, lerpCol(Qt.color("#3f3f46"), root.secondaryColor, mix))
            ctx.fillStyle = embGrad
            ctx.fill()

            ctx.lineWidth = Math.max(1, r * 0.05)
            ctx.strokeStyle = "rgba(255,255,255," + (0.16 + 0.59 * mix) + ")"
            ctx.stroke()
            ctx.restore()

            // Subtle top gloss sheen smoothly fading in
            const shineGrad = ctx.createLinearGradient(cx - r * 0.55, cy - r * 0.78, cx, cy)
            shineGrad.addColorStop(0.0, "rgba(255,255,255," + (0.08 + 0.14 * mix) + ")")
            shineGrad.addColorStop(1.0, "rgba(255,255,255,0.0)")
            ctx.fillStyle = shineGrad
            ctx.beginPath()
            ctx.ellipse(cx - r * 0.12, cy - r * 0.34, r * 0.56, r * 0.28, -0.32, 0, Math.PI * 2)
            ctx.fill()

            // Optional diagonal return sheen sweeping top-left -> bottom-right inside badge circle
            if (root.sheenProgress >= 0.0 && root.sheenProgress <= 1.0) {
                ctx.save()
                ctx.beginPath()
                ctx.arc(cx, cy, r, 0, Math.PI * 2)
                ctx.clip()

                const p = root.sheenProgress
                const offset = -r * 1.9 + p * r * 3.8
                const band = r * 0.52
                const fade = Math.sin(p * Math.PI)
                const sheenGrad = ctx.createLinearGradient(
                    cx + offset - band, cy + offset - band,
                    cx + offset + band, cy + offset + band
                )
                sheenGrad.addColorStop(0.0, "rgba(255,255,255,0.0)")
                sheenGrad.addColorStop(0.45, "rgba(255,255,255," + (0.62 * fade) + ")")
                sheenGrad.addColorStop(0.55, "rgba(255,255,255," + (0.62 * fade) + ")")
                sheenGrad.addColorStop(1.0, "rgba(255,255,255,0.0)")
                ctx.fillStyle = sheenGrad
                ctx.fillRect(cx - r * 1.1, cy - r * 1.1, r * 2.2, r * 2.2)
                ctx.restore()
            }
        }
    }
}
