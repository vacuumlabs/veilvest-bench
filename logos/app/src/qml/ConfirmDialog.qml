import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Confirms a send: what it does, line by line, and the fee its dry run estimates (when there is one).
Popup {
    id: dialog

    property string title: ""
    property var lines: []                 // [[label, value], ...]
    property string previewKind: ""        // "" when the send has no dry run
    property var preview: null             // parsed previewJson
    property string note: ""
    property string confirmText: qsTr("Confirm")
    property color accent: theme.accent
    property bool blocked: false           // the preview shows the send would do nothing
    property Style theme: Style {}
    signal confirmed()

    readonly property bool previewMatches: previewKind.length > 0 && preview !== null && preview.kind === previewKind
    readonly property bool previewPending: previewMatches && preview.pending === true
    readonly property string previewError: previewMatches && preview.error ? preview.error : ""

    modal: true
    focus: true
    width: 520
    padding: 24
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        color: theme.surface
        radius: 10
        border.color: dialog.accent
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Text {
            text: dialog.title
            color: theme.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }
        Repeater {
            model: dialog.lines
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Text {
                    text: modelData[0]
                    color: theme.textSecondary
                    font.pixelSize: 13
                    Layout.preferredWidth: 140
                }
                Text {
                    text: modelData[1]
                    color: theme.text
                    font.pixelSize: 13
                    Layout.fillWidth: true
                    wrapMode: Text.WrapAnywhere
                }
            }
        }
        RowLayout {
            visible: dialog.previewKind.length > 0
            Layout.fillWidth: true
            Text {
                text: qsTr("Fee (dry run)")
                color: theme.textSecondary
                font.pixelSize: 13
                Layout.preferredWidth: 140
            }
            Text {
                text: dialog.previewPending ? qsTr("simulating…")
                      : dialog.previewError.length ? theme.errorText(dialog.previewError)
                      : dialog.previewMatches ? qsTr("%1 at the current head, applies").arg(theme.amount(dialog.preview.feeAtHead))
                      : ""
                color: dialog.previewError.length ? theme.error : theme.text
                font.pixelSize: 13
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }
        Text {
            visible: dialog.note.length > 0
            text: dialog.note
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: theme.textSecondary
            font.pixelSize: 12
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Back")
                onClicked: dialog.close()
            }
            Button {
                text: dialog.confirmText
                enabled: !dialog.blocked
                         && (dialog.previewKind.length === 0
                             || (dialog.previewMatches && !dialog.previewPending && dialog.previewError.length === 0))
                palette.button: dialog.accent
                onClicked: {
                    // Before closing: closing clears the preview the handler may still read.
                    dialog.confirmed();
                    dialog.close();
                }
            }
        }
    }
}
