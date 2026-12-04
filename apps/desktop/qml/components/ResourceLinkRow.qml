pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Clickable documentation link row with an integrated one-click copy URL button.
// With `bookmarkable` it also shows a bookmark toggle; the owner keeps the
// state in `bookmarked` and handles `bookmarkToggled`.
Rectangle {
    id: root

    property string title
    property string url
    property int cardRadius: Theme.radiusSm
    property bool copied: false
    property bool bookmarkable: false
    property bool bookmarked: false
    signal bookmarkToggled()

    implicitHeight: Math.max(44, linkCol.implicitHeight + 14)
    radius: cardRadius
    color: openBtn.hovered ? Theme.zinc900 : Theme.alpha(Theme.zinc950, 0.55)
    border.width: 1
    border.color: openBtn.hovered || copyBtn.hovered || bookmarkBtn.hovered
        ? Theme.alpha(Theme.blue500, 0.45)
        : Theme.borderFaint

    Timer {
        id: copiedResetTimer
        interval: 1800
        onTriggered: root.copied = false
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 8
        spacing: 8

        AbstractButton {
            id: openBtn
            Layout.fillWidth: true
            Layout.fillHeight: true
            hoverEnabled: true
            onClicked: Qt.openUrlExternally(root.url)
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.name: root.title !== "" ? root.title : root.url
            AppToolTip {
                visible: openBtn.hovered
                text: qsTr("Open in browser")
            }

            contentItem: RowLayout {
                spacing: 10

                Icon {
                    name: "external-link"
                    size: 14
                    color: openBtn.hovered ? Theme.blue400 : Theme.zinc500
                }
                ColumnLayout {
                    id: linkCol
                    Layout.fillWidth: true
                    spacing: 1

                    AppText {
                        Layout.fillWidth: true
                        text: root.title !== "" ? root.title : root.url
                        font.pixelSize: Typography.xs
                        font.weight: Typography.medium
                        color: openBtn.hovered ? Theme.blue300 : Theme.zinc200
                        elide: Text.ElideRight
                    }
                    AppText {
                        Layout.fillWidth: true
                        visible: root.url !== ""
                        text: root.url
                        font.pixelSize: Typography.tiny
                        color: Theme.textMuted
                        elide: Text.ElideRight
                    }
                }
            }
        }

        AbstractButton {
            id: bookmarkBtn
            visible: root.bookmarkable && root.url !== ""
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: 28
            implicitHeight: 28
            hoverEnabled: true
            onClicked: root.bookmarkToggled()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.name: root.bookmarked ? qsTr("Remove from saved") : qsTr("Save link")
            AppToolTip {
                visible: bookmarkBtn.hovered
                text: root.bookmarked ? qsTr("Remove from saved") : qsTr("Save link")
            }

            background: Rectangle {
                radius: Theme.radiusXs
                color: root.bookmarked
                    ? Theme.alpha(Theme.amber500, 0.14)
                    : (bookmarkBtn.hovered ? Theme.zinc800 : Theme.alpha(Theme.zinc900, 0.85))
                border.width: 1
                border.color: root.bookmarked
                    ? Theme.alpha(Theme.amber400, 0.45)
                    : (bookmarkBtn.hovered ? Theme.borderHover : Theme.borderFaint)
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    name: "bookmark"
                    size: 13
                    color: root.bookmarked ? Theme.amber400 : (bookmarkBtn.hovered ? Theme.textPrimary : Theme.zinc400)
                }
            }
        }

        AbstractButton {
            id: copyBtn
            visible: root.url !== ""
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: copyRow.implicitWidth + 16
            implicitHeight: 28
            hoverEnabled: true
            onClicked: {
                navVM.copyToClipboard(root.url)
                root.copied = true
                copiedResetTimer.restart()
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.name: root.copied ? qsTr("Copied") : qsTr("Copy link")
            AppToolTip {
                visible: copyBtn.hovered
                text: root.copied ? qsTr("Copied to clipboard") : qsTr("Copy link")
            }

            background: Rectangle {
                radius: Theme.radiusXs
                color: root.copied
                    ? Theme.alpha(Theme.emerald500, 0.16)
                    : (copyBtn.hovered ? Theme.zinc800 : Theme.alpha(Theme.zinc900, 0.85))
                border.width: 1
                border.color: root.copied
                    ? Theme.alpha(Theme.emerald500, 0.45)
                    : (copyBtn.hovered ? Theme.borderHover : Theme.borderFaint)
            }

            contentItem: RowLayout {
                id: copyRow
                anchors.centerIn: parent
                spacing: 5

                Icon {
                    visible: root.copied
                    name: "circle-check"
                    size: 12
                    color: Theme.emerald400
                }
                AppText {
                    text: root.copied ? qsTr("Copied") : qsTr("Copy")
                    font.pixelSize: Typography.tiny
                    font.weight: Typography.medium
                    color: root.copied ? Theme.emerald300 : (copyBtn.hovered ? Theme.textPrimary : Theme.zinc300)
                }
            }
        }
    }
}
