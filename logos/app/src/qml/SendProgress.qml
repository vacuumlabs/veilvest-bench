import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A send in progress, with its running time.
Rectangle {
    id: panel

    property var backend: null
    property Style theme: Style {}

    readonly property bool proving: backend && backend.busy && backend.progressStage === "proving"
    readonly property bool submitting: backend && backend.busy && backend.progressStage === "submitting"

    visible: proving || submitting
    color: theme.surface
    radius: 8
    border.color: proving ? theme.privateAccent : theme.accent
    implicitHeight: column.implicitHeight + 28

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 14
        spacing: 6
        RowLayout {
            BusyIndicator { running: panel.visible; implicitWidth: 28; implicitHeight: 28 }
            Text {
                text: panel.proving ? qsTr("Claim privately — proving and submitting on this machine")
                                    : qsTr("Submitting and waiting for the block")
                color: theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            Text {
                text: {
                    const t = panel.backend ? panel.backend.progressSeconds : 0;
                    return Math.floor(t / 60) + ":" + String(t % 60).padStart(2, "0");
                }
                color: theme.textSecondary
                font.pixelSize: 14
                font.family: "monospace"
            }
        }
        Text {
            visible: panel.proving
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("The claim pays a fresh one-time address; your private account's id is never published.")
            color: theme.textSecondary
            font.pixelSize: 12
        }
    }
}
