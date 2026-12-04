import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Veilvest: token vesting on LEZ. Creator and beneficiary sides over veilvest_module.
Rectangle {
    id: root

    readonly property var backend: logos.module("veilvest_ui")
    property bool ready: false
    property Style theme: Style {}

    readonly property var chain: ready && backend ? JSON.parse(backend.chainJson) : ({})
    readonly property var deployment: ready && backend ? JSON.parse(backend.deploymentJson) : ({})

    color: theme.background

    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "veilvest_ui")
                root.ready = isReady && root.backend !== null;
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("veilvest_ui")

    // Keep reads current while idle (one block is about a minute).
    Timer {
        interval: 20000
        repeat: true
        running: root.ready && root.backend && root.backend.connected
        onTriggered: root.backend.refresh()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Navbar
        RowLayout {
            Layout.fillWidth: true
            spacing: 14
            Text {
                text: "Veilvest"
                color: theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            Text {
                text: qsTr("preview · LEZ testnet")
                color: theme.textSecondary
                font.pixelSize: 12
            }
            TabBar {
                id: tabs
                Layout.leftMargin: 20
                TabButton { text: qsTr("Beneficiary"); width: implicitWidth + 20 }
                TabButton { text: qsTr("Creator"); width: implicitWidth + 20 }
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: root.chain.blockId !== undefined
                text: qsTr("block %1 · %2").arg(root.chain.blockId).arg(theme.time(root.chain.timestamp))
                color: theme.textSecondary
                font.pixelSize: 12
            }
            Button {
                text: !root.ready ? qsTr("Starting…")
                      : root.backend.connected ? qsTr("Wallet connected") : qsTr("Connect wallet")
                enabled: root.ready && !root.backend.connected
                onClicked: connectDialog.open()
            }
            Button {
                text: qsTr("Refresh")
                enabled: root.ready && root.backend.connected && !root.backend.busy
                onClicked: root.backend.refresh()
            }
        }

        Text {
            visible: root.deployment.vesting !== undefined
            text: qsTr("Vesting program %1 · token program %2 · binaries match their image ids")
                  .arg(theme.shortId(root.deployment.vesting)).arg(theme.shortId(root.deployment.token))
            color: theme.textSecondary
            font.pixelSize: 11
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            BeneficiaryPage { backend: root.ready ? root.backend : null }
            Item {
                Text {
                    anchors.centerIn: parent
                    text: qsTr("Creator side: next")
                    color: theme.textSecondary
                }
            }
        }
    }

    ConnectDialog {
        id: connectDialog
        backend: root.ready ? root.backend : null
        onSubmitted: password => root.backend.connectWallet(password)
    }
}
