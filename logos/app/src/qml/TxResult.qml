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
            label: qsTr("Fee")
            value: card.receipt ? theme.amount(card.receipt.feeBase) + qsTr("  (execution gas %1, storage %2)").arg(card.receipt.gasExec).arg(card.receipt.gasStor) : ""
            visible: value.length > 0
            Layout.fillWidth: true
        }
    }
}
