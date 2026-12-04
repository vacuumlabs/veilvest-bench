import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Opens the LEZ wallet through veilvest_module. The password goes to the module and nowhere else.
Popup {
    id: dialog

    property var backend: null
    property Style theme: Style {}
    signal submitted(string password)

    modal: true
    focus: true
    width: 420
    padding: 24
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        color: theme.surface
        radius: 10
        border.color: theme.border
    }

    onOpened: password.forceActiveFocus()

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        Text {
            text: qsTr("Connect wallet")
            color: theme.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: theme.textSecondary
            font.pixelSize: 12
            text: qsTr("The LEZ wallet at LEE_WALLET_HOME_DIR, opened through LEZ's own wallet library. Leave the password empty to use LEE_WALLET_PASSWORD.")
        }
        TextField {
            id: password
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: qsTr("Wallet password")
            color: theme.text
            background: Rectangle {
                color: theme.surfaceRaised
                radius: 6
                border.color: password.activeFocus ? theme.accent : theme.border
            }
            onAccepted: connectButton.clicked()
        }
        Text {
            Layout.fillWidth: true
            visible: dialog.backend && !dialog.backend.busy && !dialog.backend.connected
                     && dialog.backend.lastError.length > 0
            text: dialog.backend ? theme.errorText(dialog.backend.lastError) : ""
            color: theme.error
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }
            Button {
                id: connectButton
                text: dialog.backend && dialog.backend.busy ? qsTr("Connecting…") : qsTr("Connect")
                enabled: dialog.backend && !dialog.backend.busy
                onClicked: {
                    dialog.submitted(password.text);
                    password.text = "";
                }
            }
        }
    }

    Connections {
        target: dialog.backend
        ignoreUnknownSignals: true
        function onConnectedChanged() {
            if (dialog.backend.connected) dialog.close();
        }
    }
}
