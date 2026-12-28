pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Clickable documentation link row with open-in-browser and copy-URL buttons.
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

    component LinkButton: AbstractButton {
        id: linkButton
        property string label
        property string iconName
        property bool done: false
        Layout.alignment: Qt.AlignVCenter
        implicitWidth: buttonRow.implicitWidth + 16
        implicitHeight: 28
        hoverEnabled: true
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        background: Rectangle {
            radius: Theme.radiusXs
            color: linkButton.done
                ? Theme.alpha(Theme.emerald500, 0.16)
                : (linkButton.hovered ? Theme.zinc800 : Theme.alpha(Theme.zinc900, 0.85))
            border.width: linkButton.visualFocus ? 2 : 1
            border.color: linkButton.visualFocus
                ? Theme.focusRing
                : linkButton.done ? Theme.alpha(Theme.emerald500, 0.45)
                : (linkButton.hovered ? Theme.borderHover : Theme.borderFaint)
        }
        contentItem: Item {
            implicitWidth: buttonRow.implicitWidth
            implicitHeight: buttonRow.implicitHeight
            Row {
                id: buttonRow
                anchors.centerIn: parent
                spacing: 5
                Icon {
                    visible: linkButton.iconName !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    name: linkButton.iconName
                    size: 12
                    color: linkButton.done ? Theme.emerald400 : (linkButton.hovered ? Theme.blue300 : Theme.zinc400)
                }
                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: linkButton.label
                    font.pixelSize: Typography.tiny
                    font.weight: Typography.medium
                    color: linkButton.done ? Theme.emerald300 : (linkButton.hovered ? Theme.textPrimary : Theme.zinc300)
                }
            }
        }
    }

    implicitHeight: Math.max(44, linkCol.implicitHeight + 14)
    radius: cardRadius
    color: openBtn.hovered ? Theme.zinc900 : Theme.alpha(Theme.zinc950, 0.55)
    border.width: openBtn.visualFocus ? 2 : 1
    // The focus ring appears at once, only the hover fades.
    border.color: openBtn.visualFocus ? Theme.focusRing : hoverStroke
    property color hoverStroke: openBtn.hovered || openLinkBtn.hovered || copyBtn.hovered || bookmarkBtn.hovered
        ? Theme.alpha(Theme.blue500, 0.45)
        : Theme.borderFaint
    Behavior on color { ColorAnimation { duration: Theme.durationCard } }
    Behavior on hoverStroke { ColorAnimation { duration: Theme.durationCard } }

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
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.name: root.title !== "" ? root.title : root.url
            // Created on hover: the Library shows many rows at once.
            Loader {
                anchors.fill: parent
                active: openBtn.hovered
                sourceComponent: Item {
                    AppToolTip {
                        visible: true
                        text: I18n.t("Відкрити в браузері", "Open in browser")
                    }
                }
            }

            contentItem: RowLayout {
                spacing: 10

                Icon {
                    name: "book-open"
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
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.name: root.bookmarked ? I18n.t("Прибрати зі збережених", "Remove from saved") : I18n.t("Зберегти посилання", "Save link")
            Loader {
                anchors.fill: parent
                active: bookmarkBtn.hovered
                sourceComponent: Item {
                    AppToolTip {
                        visible: true
                        text: root.bookmarked ? I18n.t("Прибрати зі збережених", "Remove from saved") : I18n.t("Зберегти посилання", "Save link")
                    }
                }
            }

            background: Rectangle {
                radius: Theme.radiusXs
                color: root.bookmarked
                    ? Theme.alpha(Theme.amber500, 0.14)
                    : (bookmarkBtn.hovered ? Theme.zinc800 : Theme.alpha(Theme.zinc900, 0.85))
                border.width: bookmarkBtn.visualFocus ? 2 : 1
                border.color: bookmarkBtn.visualFocus
                    ? Theme.focusRing
                    : root.bookmarked ? Theme.alpha(Theme.amber400, 0.45)
                    : (bookmarkBtn.hovered ? Theme.borderHover : Theme.borderFaint)
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    name: "bookmark"
                    size: 13
                    color: root.bookmarked ? Theme.amber400 : (bookmarkBtn.hovered ? Theme.textPrimary : Theme.zinc400)
                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                }
            }
        }

        // Open and copy sit side by side, same size and style, so both read as actions of this link.
        LinkButton {
            id: openLinkBtn
            visible: root.url !== ""
            label: root.width >= 520 ? I18n.t("Відкрити в браузері", "Open in browser") : I18n.t("Відкрити", "Open")
            iconName: "external-link"
            Accessible.name: I18n.t("Відкрити в браузері", "Open in browser")
            onClicked: Qt.openUrlExternally(root.url)
        }

        LinkButton {
            id: copyBtn
            visible: root.url !== ""
            done: root.copied
            label: root.copied ? I18n.t("Скопійовано", "Copied") : I18n.t("Копіювати", "Copy")
            iconName: root.copied ? "circle-check" : ""
            Accessible.name: root.copied ? I18n.t("Скопійовано", "Copied") : I18n.t("Копіювати посилання", "Copy link")
            onClicked: {
                navVM.copyToClipboard(root.url)
                root.copied = true
                copiedResetTimer.restart()
            }
        }
    }
}
