import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The beneficiary's side: their schedules and claims, public or to a one-time address.
Item {
    id: page

    property var backend: null
    property Style theme: Style {}

    readonly property var schedules: backend ? JSON.parse(backend.beneficiarySchedulesJson) : []
    readonly property var accounts: backend ? JSON.parse(backend.accountsJson) : []
    readonly property var privateBalances: backend ? JSON.parse(backend.privateBalancesJson) : ({})
    // Labelled private accounts first: unlabelled ones are usually spare accounts.
    readonly property var privateAccounts: accounts.filter(a => !a.isPublic)
        .sort((a, b) => (b.labels && b.labels.length ? 1 : 0) - (a.labels && a.labels.length ? 1 : 0))
        .map(a => ({ id: a.id, label: (a.labels && a.labels.length ? a.labels[0] : theme.shortId(a.id)) }))

    function labelOf(id) {
        const found = accounts.find(a => a.id === id);
        return found && found.labels && found.labels.length ? found.labels[0] : theme.shortId(id);
    }
    readonly property var lastTx: backend && backend.lastTxJson.length ? JSON.parse(backend.lastTxJson) : null
    readonly property bool proving: backend && backend.busy && backend.progressStage === "proving"
    readonly property bool submitting: backend && backend.busy && backend.progressStage === "submitting"

    function holdingFor(beneficiary) { return beneficiary; }  // the beneficiary's own public holding

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 12

            // Private balances, from the wallet's synced private state.
            Repeater {
                model: page.privateAccounts
                delegate: Text {
                    required property var modelData
                    text: qsTr("Private account %1: %2").arg(modelData.label).arg(theme.amount(page.privateBalances[modelData.id] || "0"))
                    color: theme.privateAccent
                    font.pixelSize: 13
                }
            }

            // A send in progress.
            Rectangle {
                Layout.fillWidth: true
                visible: page.proving || page.submitting
                color: theme.surface
                radius: 8
                border.color: page.proving ? theme.privateAccent : theme.accent
                implicitHeight: progressColumn.implicitHeight + 28
                ColumnLayout {
                    id: progressColumn
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 6
                    RowLayout {
                        BusyIndicator { running: parent.visible; implicitWidth: 28; implicitHeight: 28 }
                        Text {
                            text: page.proving ? qsTr("Claim privately — proving and submitting on this machine")
                                               : qsTr("Submitting and waiting for the block")
                            color: theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: {
                                const t = page.backend ? page.backend.progressSeconds : 0;
                                return Math.floor(t / 60) + ":" + String(t % 60).padStart(2, "0");
                            }
                            color: theme.textSecondary
                            font.pixelSize: 14
                            font.family: "monospace"
                        }
                    }
                    Text {
                        visible: page.proving
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("The claim pays a fresh one-time address; your private account's id is never published.")
                        color: theme.textSecondary
                        font.pixelSize: 12
                    }
                }
            }

            Text {
                visible: page.backend && !page.backend.busy && page.backend.progressStage === "error"
                text: page.backend ? theme.errorText(page.backend.lastError) : ""
                color: theme.error
                font.pixelSize: 13
            }

            TxResult {
                Layout.fillWidth: true
                tx: page.lastTx
            }

            Text {
                visible: page.schedules.length === 0
                text: page.backend && page.backend.connected ? qsTr("No schedules pay a wallet account.") : qsTr("Connect the wallet to see your schedules.")
                color: theme.textSecondary
                font.pixelSize: 13
            }

            Repeater {
                model: page.schedules
                delegate: ScheduleRow {
                    required property var modelData
                    Layout.fillWidth: true
                    entry: modelData
                    beneficiaryLabel: page.labelOf(modelData.schedule.beneficiary)
                    privateAccounts: page.privateAccounts
                    sendsEnabled: page.backend && page.backend.connected && !page.backend.busy
                    onClaimPublic: (amount, openHolding) => page.backend.claimPublic(
                        modelData.id, modelData.schedule.beneficiary, amount, page.holdingFor(modelData.schedule.beneficiary), openHolding)
                    onClaimPrivate: (amount, privateAccount, openHolding) => page.backend.claimPrivate(
                        modelData.id, modelData.schedule.beneficiary, amount, privateAccount, openHolding)
                }
            }
        }
    }
}
