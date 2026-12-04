import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One vesting schedule as its beneficiary sees it, with the two ways to claim.
Rectangle {
    id: row

    property var entry: ({})               // {id, batch, schedule, vested, claimable}
    property var privateAccounts: []       // [{id, label}]
    property string beneficiaryLabel: ""
    property bool sendsEnabled: true
    property Style theme: Style {}
    signal claimPublic(string amount, bool openHolding)
    signal claimPrivate(string amount, string privateAccount, bool openHolding)

    readonly property var s: entry.schedule || ({})
    readonly property real total: Number(s.total || 0)
    readonly property real fractionVested: total > 0 ? Number(entry.vested || 0) / total : 0
    readonly property real fractionClaimed: total > 0 ? Number(s.claimed || 0) / total : 0
    readonly property bool claimable: Number(entry.claimable || 0) > 0

    color: theme.surface
    radius: 8
    border.color: theme.border
    implicitHeight: layout.implicitHeight + 28

    // The amount typed, or everything claimable now, as an exact number (never an implicit "all").
    function chosenAmount() {
        return amountField.text.length ? amountField.text.replace(/^0+(?=\d)/, "") : String(entry.claimable);
    }

    function shapeText() {
        const shape = s.shape || {};
        if (shape.kind === "linear") return qsTr("Linear %1 → %2").arg(theme.time(shape.start)).arg(theme.time(shape.end));
        if (shape.kind === "cliff") return qsTr("Cliff at %1, linear to %2").arg(theme.time(shape.cliff)).arg(theme.time(shape.end));
        if (shape.kind === "milestones") return qsTr("Milestones");
        return shape.kind || "";
    }

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("Schedule %1").arg(theme.shortId(entry.id))
                color: theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Text {
                text: qsTr("to %1").arg(row.beneficiaryLabel)
                color: theme.text
                font.pixelSize: 12
            }
            Text {
                text: qsTr("batch %1").arg(entry.batch)
                color: theme.textSecondary
                font.pixelSize: 12
            }
            Text {
                visible: s.cancelled_at !== null && s.cancelled_at !== undefined
                text: qsTr("cancelled")
                color: theme.warning
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("%1 total").arg(theme.amount(s.total))
                color: theme.textSecondary
                font.pixelSize: 12
            }
        }
        Text {
            text: shapeText()
            color: theme.textSecondary
            font.pixelSize: 12
        }

        // Claimed (solid) inside vested (light) inside total.
        Rectangle {
            Layout.fillWidth: true
            height: 8
            radius: 4
            color: theme.surfaceRaised
            Rectangle {
                width: parent.width * row.fractionVested
                height: parent.height
                radius: 4
                color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
            }
            Rectangle {
                width: parent.width * row.fractionClaimed
                height: parent.height
                radius: 4
                color: theme.accent
            }
        }
        RowLayout {
            spacing: 18
            Text { text: qsTr("Vested %1").arg(theme.amount(entry.vested)); color: theme.text; font.pixelSize: 12 }
            Text { text: qsTr("Claimed %1").arg(theme.amount(s.claimed)); color: theme.text; font.pixelSize: 12 }
            Text { text: qsTr("Claimable %1").arg(theme.amount(entry.claimable)); color: row.claimable ? theme.success : theme.textSecondary; font.pixelSize: 12 }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: row.claimable
            TextField {
                id: amountField
                Layout.preferredWidth: 170
                placeholderText: qsTr("all: %1").arg(theme.amount(entry.claimable))
                validator: RegularExpressionValidator { regularExpression: /[0-9]*/ }
                color: theme.text
                placeholderTextColor: theme.textSecondary
                background: Rectangle { color: theme.surfaceRaised; radius: 6; border.color: theme.border }
            }
            Button {
                text: qsTr("Claim")
                enabled: row.sendsEnabled
                onClicked: row.claimPublic(row.chosenAmount(), false)
            }
            Item { width: 12 }
            ComboBox {
                id: privateTarget
                Layout.preferredWidth: 190
                visible: row.privateAccounts.length > 0
                model: row.privateAccounts.map(a => a.label)
            }
            Button {
                text: qsTr("Claim privately")
                visible: row.privateAccounts.length > 0
                enabled: row.sendsEnabled
                palette.button: theme.privateAccent
                onClicked: row.claimPrivate(row.chosenAmount(), row.privateAccounts[privateTarget.currentIndex].id, false)
            }
            Item { Layout.fillWidth: true }
        }
    }
}
