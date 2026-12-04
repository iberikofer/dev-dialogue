import QtQuick
import DevDialogue.App

// Line chart of interview scores (0-100), one point per interview, oldest on
// the left. Hovering a point shows its score, date and direction.
// points: [{ score, dateText, directionTitle }]
Item {
    id: chart

    property var points: []
    property color lineColor: Theme.blue400

    readonly property int count: points ? points.length : 0
    readonly property int axisWidth: 30
    readonly property int topPad: 10
    readonly property int bottomPad: 26
    readonly property real plotLeft: axisWidth + 8
    readonly property real plotRight: width - 12
    readonly property real plotTop: topPad
    readonly property real plotBottom: height - bottomPad
    readonly property int hoveredIndex: hover.hovered ? nearestIndex(hover.point.position.x) : -1

    implicitHeight: 220

    function xFor(index) {
        if (count <= 1)
            return (plotLeft + plotRight) / 2
        return plotLeft + (plotRight - plotLeft) * index / (count - 1)
    }
    function yFor(score) {
        const clamped = Math.max(0, Math.min(100, score))
        return plotBottom - (plotBottom - plotTop) * clamped / 100
    }
    function nearestIndex(x) {
        let best = -1
        for (let i = 0; i < count; ++i) {
            if (best < 0 || Math.abs(xFor(i) - x) < Math.abs(xFor(best) - x))
                best = i
        }
        return best
    }
    function datePart(text) {
        return text ? text.split("  ")[0] : ""
    }

    onPointsChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    // Score axis: 0, 50, 100 with faint grid lines.
    Repeater {
        model: [0, 50, 100]
        Item {
            id: tick
            required property int modelData
            anchors.left: parent.left
            anchors.right: parent.right
            y: chart.yFor(modelData)

            MonoText {
                width: chart.axisWidth
                anchors.verticalCenter: parent.top
                horizontalAlignment: Text.AlignRight
                text: tick.modelData
                color: Theme.textMuted
                font.pixelSize: Typography.tiny
            }
            Rectangle {
                x: chart.plotLeft
                width: chart.plotRight - chart.plotLeft
                height: 1
                color: Theme.borderFaint
            }
        }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (chart.count === 0)
                return

            // Soft fill under the line.
            ctx.beginPath()
            ctx.moveTo(chart.xFor(0), chart.plotBottom)
            for (let i = 0; i < chart.count; ++i)
                ctx.lineTo(chart.xFor(i), chart.yFor(chart.points[i].score))
            ctx.lineTo(chart.xFor(chart.count - 1), chart.plotBottom)
            ctx.closePath()
            const fill = ctx.createLinearGradient(0, chart.plotTop, 0, chart.plotBottom)
            fill.addColorStop(0, Theme.alpha(chart.lineColor, 0.18))
            fill.addColorStop(1, Theme.alpha(chart.lineColor, 0.0))
            ctx.fillStyle = fill
            ctx.fill()

            ctx.beginPath()
            for (let j = 0; j < chart.count; ++j) {
                const x = chart.xFor(j)
                const y = chart.yFor(chart.points[j].score)
                if (j === 0)
                    ctx.moveTo(x, y)
                else
                    ctx.lineTo(x, y)
            }
            ctx.lineWidth = 2
            ctx.lineJoin = "round"
            ctx.strokeStyle = chart.lineColor
            ctx.stroke()

            for (let k = 0; k < chart.count; ++k) {
                ctx.beginPath()
                ctx.arc(chart.xFor(k), chart.yFor(chart.points[k].score), 3.5, 0, Math.PI * 2)
                ctx.fillStyle = Theme.zinc950
                ctx.fill()
                ctx.lineWidth = 2
                ctx.strokeStyle = chart.lineColor
                ctx.stroke()
            }
        }
    }

    // First and last date under the plot.
    MonoText {
        visible: chart.count > 0
        x: chart.count > 1 ? chart.plotLeft : chart.xFor(0) - width / 2
        y: chart.plotBottom + 8
        text: chart.count > 0 ? chart.datePart(chart.points[0].dateText) : ""
        color: Theme.textMuted
        font.pixelSize: Typography.tiny
    }
    MonoText {
        visible: chart.count > 1
        x: chart.plotRight - width
        y: chart.plotBottom + 8
        text: chart.count > 1 ? chart.datePart(chart.points[chart.count - 1].dateText) : ""
        color: Theme.textMuted
        font.pixelSize: Typography.tiny
    }

    HoverHandler {
        id: hover
    }

    // Hovered point and its details.
    Rectangle {
        id: marker
        visible: chart.hoveredIndex >= 0 && chart.hoveredIndex < chart.count
        readonly property var point: visible ? chart.points[chart.hoveredIndex] : null
        width: 10
        height: 10
        radius: 5
        color: chart.lineColor
        border.width: 2
        border.color: Theme.zinc950
        x: visible ? chart.xFor(chart.hoveredIndex) - width / 2 : 0
        y: visible ? chart.yFor(point.score) - height / 2 : 0
    }
    Rectangle {
        visible: marker.visible
        width: detail.implicitWidth + 20
        height: detail.implicitHeight + 12
        radius: Theme.radiusSm
        color: Theme.zinc850
        border.width: 1
        border.color: Theme.borderStrong
        x: Math.max(0, Math.min(chart.width - width, marker.x + marker.width / 2 - width / 2))
        y: marker.y > height + 12 ? marker.y - height - 8 : marker.y + marker.height + 8

        Column {
            id: detail
            anchors.centerIn: parent
            spacing: 2
            AppText {
                text: marker.point ? marker.point.score + "%  ·  " + marker.point.directionTitle : ""
                font.pixelSize: Typography.xs
                font.weight: Typography.semibold
            }
            MonoText {
                text: marker.point ? marker.point.dateText : ""
                color: Theme.textMuted
                font.pixelSize: Typography.tiny
            }
        }
    }
}
