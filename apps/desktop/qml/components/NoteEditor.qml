import QtQuick
import QtQuick.Layouts
import DevDialogue.App

// The user's own note to a topic or a question: shows the note, and lets
// the user write, change or delete it. The same note appears wherever the
// topic or question does, because it is keyed by kind and id.
Rectangle {
    id: root

    property string kind: "topic"      // "topic" | "question"
    property string itemId
    property string label: kind === "question" ? I18n.t("Моя нотатка до питання", "My note to this question") : I18n.t("Моя нотатка до теми", "My note to this topic")

    readonly property string noteText: {
        void(notesVM.revision)
        return notesVM.noteText(kind, itemId)
    }
    readonly property string dateText: {
        void(notesVM.revision)
        return notesVM.noteDateText(kind, itemId)
    }
    readonly property bool hasNote: noteText !== ""
    property bool editing: false

    function startEditing() {
        editor.text = noteText
        editing = true
        appear.restart()
        editor.area.forceActiveFocus()
        editor.area.cursorPosition = editor.text.length
    }
    function save() {
        notesVM.saveNote(kind, itemId, editor.text)
        stopEditing()
    }
    // Hands the keyboard focus back, as the editor that had it is hidden now.
    function stopEditing() {
        editing = false
        editButton.forceActiveFocus()
    }

    // A different topic or card closes the editor without saving.
    onItemIdChanged: editing = false

    NumberAnimation {
        id: appear
        targets: [editor, editorButtons]
        property: "opacity"; from: 0; to: 1
        duration: Theme.durationFast
    }

    implicitHeight: column.implicitHeight + 20
    radius: Theme.radiusSm
    color: Theme.alpha(Theme.amber500, hasNote || editing ? 0.05 : 0.0)
    border.width: 1
    border.color: hasNote || editing ? Theme.alpha(Theme.amber400, 0.25) : Theme.borderFaint

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Icon {
                name: "sticky-note"
                size: 13
                color: root.hasNote ? Theme.amber400 : Theme.zinc500
            }
            MonoText {
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth) + 1
                text: root.label
                elide: Text.ElideRight
                caps: true
                color: root.hasNote ? Theme.amber300 : Theme.textMuted
                font.pixelSize: Typography.tiny
                font.weight: Typography.semibold
            }
            MonoText {
                visible: root.hasNote && !root.editing && root.dateText !== ""
                text: "·  " + root.dateText
                color: Theme.textMuted
                font.pixelSize: Typography.tiny
            }
            Item { Layout.fillWidth: true }
            TactileButton {
                id: editButton
                visible: !root.editing
                variant: "ghost"
                text: root.hasNote ? I18n.t("Змінити", "Edit") : I18n.t("Додати нотатку", "Add note")
                iconLeft: root.hasNote ? "pencil" : "plus"
                iconSize: 13
                fontSize: Typography.tiny
                implicitHeight: 26
                leftPadding: 8
                rightPadding: 8
                onClicked: root.startEditing()
            }
        }

        AppText {
            visible: root.hasNote && !root.editing
            Layout.fillWidth: true
            text: root.noteText
            color: Theme.zinc200
            font.pixelSize: Typography.xs
            lineHeight: Typography.leadingNormal
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }

        DarkTextArea {
            id: editor
            visible: root.editing
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            // Enter saves, Shift+Enter adds a line, as in the interview chat.
            appearance: "chat"
            placeholderText: I18n.t("Що варто запам’ятати? Enter зберігає, Shift+Enter додає рядок.", "What do you want to remember? Enter saves, Shift+Enter adds a line.")
            onSubmitted: root.save()
            // Tab leaves the note instead of adding a tab character. It skips
            // "Delete note", so that Enter there cannot remove the note by chance.
            Component.onCompleted: {
                area.KeyNavigation.priority = KeyNavigation.BeforeItem
                area.KeyNavigation.tab = cancelButton
            }
        }

        RowLayout {
            id: editorButtons
            visible: root.editing
            Layout.fillWidth: true
            spacing: 8

            TactileButton {
                id: deleteButton
                visible: root.hasNote
                variant: "ghost"
                text: I18n.t("Видалити нотатку", "Delete note")
                iconLeft: "trash-2"
                iconSize: 13
                fontSize: Typography.tiny
                implicitHeight: 30
                onClicked: {
                    notesVM.deleteNote(root.kind, root.itemId)
                    root.stopEditing()
                }
            }
            Item { Layout.fillWidth: true }
            TactileButton {
                id: cancelButton
                KeyNavigation.backtab: root.hasNote ? deleteButton : editor.area
                variant: "secondary"
                text: I18n.t("Скасувати", "Cancel")
                fontSize: Typography.tiny
                implicitHeight: 30
                onClicked: root.stopEditing()
            }
            TactileButton {
                text: I18n.t("Зберегти", "Save")
                iconLeft: "circle-check"
                iconSize: 13
                fontSize: Typography.tiny
                implicitHeight: 30
                onClicked: root.save()
            }
        }
    }
}
