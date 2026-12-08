import QtQuick
import DevDialogue.App

// Vivid multicolored 3D-styled achievement badge rendered procedurally on Canvas
// with metallic bevel, specular gleam, and distinct geometric emblem per achievement.
Item {
    id: root

    property string shape: "trophy"
    property color primaryColor: "#fbbf24"
    property color secondaryColor: "#38bdf8"
    property bool unlocked: true
    property int size: 56

    implicitWidth: size
    implicitHeight: size

    onShapeChanged: canvas.requestPaint()
    onPrimaryColorChanged: canvas.requestPaint()
    onSecondaryColorChanged: canvas.requestPaint()
    onUnlockedChanged: canvas.requestPaint()
    onSizeChanged: canvas.requestPaint()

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

            const c1 = root.unlocked ? root.primaryColor.toString() : "#3f3f46"
            const c2 = root.unlocked ? root.secondaryColor.toString() : "#27272a"

            // Soft outer halo for unlocked badges
            if (root.unlocked) {
                const halo = ctx.createRadialGradient(cx, cy, r * 0.35, cx, cy, r * 1.15)
                halo.addColorStop(0, Qt.rgba(root.primaryColor.r, root.primaryColor.g, root.primaryColor.b, 0.32).toString())
                halo.addColorStop(1, "rgba(0,0,0,0)")
                ctx.fillStyle = halo
                ctx.beginPath()
                ctx.arc(cx, cy, r * 1.15, 0, Math.PI * 2)
                ctx.fill()
            }

            // 3D extruded shadow rim (bottom-right offset)
            ctx.fillStyle = root.unlocked ? "#0f172a" : "#18181b"
            ctx.beginPath()
            ctx.arc(cx, cy + r * 0.09, r, 0, Math.PI * 2)
            ctx.fill()

            // Metallic outer ring bevel
            const rimGrad = ctx.createLinearGradient(cx - r, cy - r, cx + r, cy + r)
            if (root.unlocked) {
                rimGrad.addColorStop(0.0, "#ffffff")
                rimGrad.addColorStop(0.28, c1)
                rimGrad.addColorStop(0.72, c2)
                rimGrad.addColorStop(1.0, "#0f172a")
            } else {
                rimGrad.addColorStop(0.0, "#52525b")
                rimGrad.addColorStop(1.0, "#18181b")
            }
            ctx.fillStyle = rimGrad
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.fill()

            // Inner recessed jewel disc
            const innerR = r * 0.80
            const discGrad = ctx.createRadialGradient(cx - innerR * 0.28, cy - innerR * 0.28, innerR * 0.08, cx, cy, innerR)
            if (root.unlocked) {
                discGrad.addColorStop(0.0, c1)
                discGrad.addColorStop(0.65, c2)
                discGrad.addColorStop(1.0, "#09090b")
            } else {
                discGrad.addColorStop(0.0, "#27272a")
                discGrad.addColorStop(1.0, "#121215")
            }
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

            // Emboss shadow + bright foreground fill
            ctx.fillStyle = "rgba(0,0,0,0.45)"
            ctx.save()
            ctx.translate(0, er * 0.1)
            ctx.fill()
            ctx.restore()

            const embGrad = ctx.createLinearGradient(-er, -er, er, er)
            if (root.unlocked) {
                embGrad.addColorStop(0.0, "#ffffff")
                embGrad.addColorStop(0.55, c1)
                embGrad.addColorStop(1.0, c2)
            } else {
                embGrad.addColorStop(0.0, "#71717a")
                embGrad.addColorStop(1.0, "#3f3f46")
            }
            ctx.fillStyle = embGrad
            ctx.fill()

            ctx.lineWidth = Math.max(1, r * 0.05)
            ctx.strokeStyle = root.unlocked ? "rgba(255,255,255,0.75)" : "rgba(255,255,255,0.16)"
            ctx.stroke()
            ctx.restore()

            // Specular glass highlight arc on top-left
            const shineGrad = ctx.createLinearGradient(cx - r * 0.6, cy - r * 0.8, cx, cy)
            shineGrad.addColorStop(0.0, root.unlocked ? "rgba(255,255,255,0.48)" : "rgba(255,255,255,0.10)")
            shineGrad.addColorStop(1.0, "rgba(255,255,255,0.0)")
            ctx.fillStyle = shineGrad
            ctx.beginPath()
            ctx.ellipse(cx - r * 0.12, cy - r * 0.34, r * 0.56, r * 0.28, -0.32, 0, Math.PI * 2)
            ctx.fill()
        }
    }
}
