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
    readonly property var lastTx: backend && backend.lastTxJson.length ? JSON.parse(backend.lastTxJson) : null
    readonly property var preview: backend && backend.previewJson.length ? JSON.parse(backend.previewJson) : null

    // The claim awaiting confirmation.
    property var pending: null

    function labelOf(id) {
        const found = accounts.find(a => a.id === id);
        return found && found.labels && found.labels.length ? found.labels[0] : theme.shortId(id);
    }

    function askClaim(entry, amount, privateAccount) {
        const isPrivate = privateAccount !== "";
        const beneficiary = entry.schedule.beneficiary;
        page.pending = { entry: entry, amount: amount, privateAccount: privateAccount };
        confirm.title = isPrivate ? qsTr("Claim privately") : qsTr("Claim");
        confirm.lines = [
            [qsTr("Schedule"), entry.id],
            [qsTr("Amount"), theme.amount(amount)],
            [qsTr("To"), isPrivate ? qsTr("a fresh one-time address of %1").arg(labelOf(privateAccount))
                                   : qsTr("%1's public holding").arg(labelOf(beneficiary))],
            [qsTr("Signed and paid by"), labelOf(beneficiary) + qsTr(" (public)")]
        ];
        confirm.previewKind = isPrivate ? "" : "claim_public";
        confirm.note = isPrivate
            ? qsTr("Proven on this machine (a few minutes, about 9 GiB of memory) before it is sent. The fee is about 5.6M, paid in the clear by the beneficiary. The claim pays a fresh one-time address; your private account's id is never published.")
            : "";
        confirm.confirmText = isPrivate ? qsTr("Prove and send") : qsTr("Send claim");
        confirm.accent = isPrivate ? theme.privateAccent : theme.accent;
        if (!isPrivate) backend.previewClaim(entry.id, beneficiary, amount, beneficiary);
        confirm.open();
    }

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

            SendProgress { Layout.fillWidth: true; backend: page.backend }

            Text {
                visible: page.backend && !page.backend.busy && page.backend.progressStage === "error"
                text: page.backend ? theme.errorText(page.backend.lastError) : ""
                color: theme.error
                font.pixelSize: 13
            }

            TxResult {
                Layout.fillWidth: true
                tx: page.lastTx && (page.lastTx.kind === "claim_public" || page.lastTx.kind === "claim_private") ? page.lastTx : null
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
                    onClaimPublic: (amount, openHolding) => page.askClaim(modelData, amount, "")
                    onClaimPrivate: (amount, privateAccount, openHolding) => page.askClaim(modelData, amount, privateAccount)
                }
            }
        }
    }

    ConfirmDialog {
        id: confirm
        preview: page.preview
        onConfirmed: {
            const p = page.pending;
            const beneficiary = p.entry.schedule.beneficiary;
            if (p.privateAccount !== "")
                page.backend.claimPrivate(p.entry.id, beneficiary, p.amount, p.privateAccount, false);
            else
                page.backend.claimPublic(p.entry.id, beneficiary, p.amount, beneficiary, false);
            page.pending = null;
        }
        onClosed: if (page.backend) page.backend.clearPreview()
    }
}
