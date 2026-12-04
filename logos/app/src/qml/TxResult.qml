import QtQuick
import QtQuick.Layouts

// The last transaction: what it did, its hash, block, time and fee, from the sequencer's receipt.
Rectangle {
    id: card

    property var tx: null          // parsed lastTxJson
    property Style theme: Style {}

    visible: tx !== null
    color: theme.surface
    radius: 8
    border.color: tx && tx.receipt && tx.receipt.success ? theme.success : theme.border
    implicitHeight: content.implicitHeight + 28

    readonly property var receipt: tx && tx.receipt ? tx.receipt : null

    function duration(ms) {
        const t = Math.round(Number(ms) / 1000);
        return Math.floor(t / 60) + ":" + String(t % 60).padStart(2, "0");
    }
    readonly property string title: {
        if (!tx) return "";
        switch (tx.kind) {
        case "claim_public": return qsTr("Claimed %1 publicly").arg(theme.amount(tx.amount));
        case "claim_private": return qsTr("Claimed %1 privately").arg(theme.amount(tx.amount));
        case "create_batch": return qsTr("Created batch %1").arg(tx.batch);
        case "cancel": return qsTr("Cancelled: %1 stays vested, %2 refunded").arg(theme.amount(tx.staysVested)).arg(theme.amount(tx.refund));
        }
        return tx.kind;
    }

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 14
        spacing: 6

        Text {
            text: card.title + (card.receipt ? (card.receipt.success ? qsTr("  ·  included") : qsTr("  ·  failed")) : "")
            color: theme.text
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
        CopyField { label: qsTr("Transaction"); value: card.tx ? (card.tx.transactionId || "") : ""; Layout.fillWidth: true }
        CopyField {
            label: qsTr("One-time address")
            value: card.tx && card.tx.oneTimeAddress ? card.tx.oneTimeAddress : ""
            visible: value.length > 0
            Layout.fillWidth: true
        }
        CopyField {
            label: qsTr("Block")
            value: card.receipt && card.receipt.block !== null && card.receipt.block !== undefined
                   ? String(card.receipt.block) + (card.receipt.blockTime ? "  (" + theme.time(card.receipt.blockTime) + ")" : "")
                   : ""
            visible: value.length > 0
            Layout.fillWidth: true
        }
        CopyField {
            // As the user waited: from the click that sent it to its result, not sped up.
            label: qsTr("Time")
            value: {
                if (!card.tx || card.tx.elapsedMs === undefined) return "";
                const t = card.duration(card.tx.elapsedMs);
                if (!card.receipt) return qsTr("%1 waited, not yet seen in a block").arg(t);
                return card.tx.kind === "claim_private"
                    ? qsTr("%1 from Prove and send to inclusion, proving included").arg(t)
                    : qsTr("%1 from Send to inclusion").arg(t);
            }
            visible: value.length > 0
            Layout.fillWidth: true
        }
        CopyField {
            label: qsTr("Fee")
            value: card.receipt ? theme.amount(card.receipt.feeBase) + qsTr("  (execution gas %1, storage %2)").arg(card.receipt.gasExec).arg(card.receipt.gasStor) : ""
            visible: value.length > 0
            Layout.fillWidth: true
        }
    }
}
