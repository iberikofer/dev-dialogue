import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// One chat message. The interviewer sits on the left in a dark bubble with
// a bot avatar, the candidate on the right in the blue accent
// gradient bubble with a user avatar.
Item {
    id: root

    property string senderRole: "assistant"
    property string content
    property string timestamp
    property bool animateTyping: false
    property int visibleChars: animateTyping ? 0 : content.length
    readonly property bool isTyping: animateTyping && visibleChars < content.length
    readonly property string shownContent: isTyping ? content.slice(0, visibleChars) : content
    readonly property bool isAssistant: senderRole !== "user"
    // Bubbles never exceed 82% of the row, like the web client.
    readonly property real maxBubbleWidth: Math.max(160, (width - 44) * 0.82)

    implicitHeight: row.implicitHeight

    // Plain text as HTML, so the selectable text keeps the relaxed line height.
    // A ``` block becomes monospace code that keeps its line breaks and indents.
    function asHtml(text, showCursor) {
        const escape = s => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        const prose = "<div style=\"line-height:" + Math.round(Typography.leadingRelaxed * 100) + "%\">"
        const cursor = showCursor ? "<span style=\"color:#60a5fa\">▍</span>" : ""
        const parts = text.split("```")
        let html = ""
        for (let i = 0; i < parts.length; ++i) {
            if (i % 2 === 1) {
                // The first line of a block may name the language ("js"). Long lines wrap
                // instead of being cut off at the bubble's edge.
                const code = parts[i].replace(/^[\w+#.-]*\n/, "").replace(/\n+$/, "")
                html += "<pre style=\"white-space:pre-wrap; font-family:'" + Theme.fontMono + "'; background-color:" + Theme.zinc900 + "\">"
                        + escape(code) + "</pre>"
            } else {
                let part = parts[i]
                if (i > 0) part = part.replace(/^\n+/, "")
                if (i < parts.length - 1) part = part.replace(/\n+$/, "")
                if (part.length > 0 || i === parts.length - 1)
                    html += prose + escape(part).replace(/\n/g, "<br>") + (i === parts.length - 1 ? cursor : "") + "</div>"
            }
        }
        return html
    }

    onContentChanged: {
        if (animateTyping && content.length > 0) {
            visibleChars = 0
            typeTimer.restart()
        } else {
            typeTimer.stop()
            visibleChars = content.length
        }
    }

    onAnimateTypingChanged: {
        if (!animateTyping) {
            typeTimer.stop()
            visibleChars = content.length
        } else if (visibleChars < content.length) {
            typeTimer.restart()
        }
    }

    Timer {
        id: typeTimer
        interval: 22
        repeat: true
        running: root.animateTyping && root.visibleChars < root.content.length
        onTriggered: {
            const step = root.content.length > 320 ? 3 : (root.content.length > 180 ? 2 : 1)
            root.visibleChars = Math.min(root.content.length, root.visibleChars + step)
            if (root.visibleChars >= root.content.length) {
                stop()
            }
        }
    }

    // Entrance: fade-in-up for each new message.
    opacity: 0
    transform: Translate { id: shift; y: 8 }
    Component.onCompleted: entrance.start()
    ParallelAnimation {
        id: entrance
        NumberAnimation { target: root; property: "opacity"; to: 1; duration: Theme.durationEnter }
        NumberAnimation {
            target: shift; property: "y"; to: 0
            duration: Theme.durationEnter; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeSpring
        }
    }

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 12
        layoutDirection: root.isAssistant ? Qt.LeftToRight : Qt.RightToLeft

        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 32
            implicitHeight: 32
            radius: Theme.radiusMd
            color: Theme.backgroundCard
            border.width: 1
            border.color: Theme.borderGlass

            Icon {
                anchors.centerIn: parent
                name: root.isAssistant ? "bot" : "user"
                size: 16
                color: root.isAssistant ? Theme.sky300 : Theme.blue300
            }
        }

        Rectangle {
            id: bubble
            Layout.alignment: Qt.AlignTop
            implicitWidth: Math.min(root.maxBubbleWidth, Math.max(body.implicitWidth, time.implicitWidth) + 32)
            implicitHeight: bubbleColumn.implicitHeight + 24
            radius: Theme.radiusLg
            color: root.isAssistant ? Theme.alpha(Theme.zinc800, 0.85) : "transparent"
            border.width: root.isAssistant ? 1 : 0
            border.color: Theme.borderGlass

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                visible: !root.isAssistant
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.blue600 }
                    GradientStop { position: 0.5; color: Theme.blue500 }
                    GradientStop { position: 1.0; color: Theme.indigo500 }
                }
            }

            ColumnLayout {
                id: bubbleColumn
                x: 16
                y: 12
                width: parent.width - 32
                spacing: 6

                TextEdit {
                    id: body
                    Layout.fillWidth: true
                    text: root.asHtml(root.shownContent, root.isTyping)
                    textFormat: TextEdit.RichText
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: root.isAssistant ? Theme.zinc200 : Theme.textOnAccent
                    selectionColor: root.isAssistant ? Theme.alpha(Theme.blue500, 0.45) : Theme.alpha(Theme.zinc950, 0.45)
                    selectedTextColor: Theme.textOnAccent
                    font.family: Theme.fontSans
                    font.pixelSize: Typography.sm
                    Accessible.name: root.content
                    HoverHandler { cursorShape: Qt.IBeamCursor }
                }
                MonoText {
                    id: time
                    text: root.timestamp
                    color: root.isAssistant ? Theme.textMuted : Theme.alpha(Theme.blue100, 0.75)
                    font.pixelSize: Typography.micro
                }
            }
        }

        Item { Layout.fillWidth: true }
    }
}
