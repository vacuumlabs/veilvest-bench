import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The creator's side: a batch of schedules from CSV, funded from a token holding, and cancelling.
Item {
    id: page

    property var backend: null
    property Style theme: Style {}

    readonly property var accounts: backend ? JSON.parse(backend.accountsJson) : []
    readonly property var publicAccounts: accounts.filter(a => a.isPublic && a.labels && a.labels.length)
        .map(a => ({ id: a.id, label: a.labels[0] }))
        .sort((a, b) => a.label.localeCompare(b.label))
    readonly property var schedules: backend ? JSON.parse(backend.creatorSchedulesJson) : []
    readonly property var lastTx: backend && backend.lastTxJson.length ? JSON.parse(backend.lastTxJson) : null
    readonly property var preview: backend && backend.previewJson.length ? JSON.parse(backend.previewJson) : null
    readonly property var batchPreview: preview && preview.kind === "create_batch" ? preview : null
    readonly property bool sendsEnabled: backend && backend.connected && !backend.busy

    // The CSV the shown preview was made from: Create sends exactly that.
    property string previewedCsv: ""
    property string previewedCreator: ""
    property string previewedSource: ""
    // Create sends exactly what was previewed: same schedules, creator and funding holding.
    readonly property bool previewIsCurrent: previewedCsv === csvField.text
        && previewedCreator === selected(creatorBox, publicAccounts)
        && previewedSource === selected(sourceBox, publicAccounts)
    property var pendingCancel: null

    readonly property string exampleCsv:
        "# beneficiary,total,shape,cancelable,transferable\n" +
        "vv-bob,30000,linear:now:now+30m,true,false\n" +
        "vv-carol,20000,cliff:now:now+5m:now+20m,true,false\n" +
        "vv-bob,10000,linear:now:now+10m,false,false\n"

    function labelOf(id) {
        const found = accounts.find(a => a.id === id);
        return found && found.labels && found.labels.length ? found.labels[0] : theme.shortId(id);
    }
    function indexOfLabel(list, label) {
        const i = list.findIndex(a => a.label === label);
        return i < 0 ? 0 : i;
    }
    // The CSV's rows, for display only; veilvest_module parses and checks them.
    function csvRows(text) {
        return text.split("\n").map(l => l.trim()).filter(l => l.length && !l.startsWith("#")).map(l => {
            const f = l.split(",").map(x => x.trim());
            return { beneficiary: f[0] || "", total: f[1] || "", shape: f[2] || "", cancelable: f[3] || "", transferable: f[4] || "" };
        });
    }
    function selected(combo, list) {
        return list.length ? list[combo.currentIndex].id : "";
    }

    function askCancel(entry) {
        page.pendingCancel = entry;
        cancelConfirm.lines = [
            [qsTr("Schedule"), entry.id],
            [qsTr("Beneficiary"), labelOf(entry.schedule.beneficiary)],
            [qsTr("Total"), theme.amount(entry.schedule.total)],
            [qsTr("Signed and paid by"), labelOf(entry.schedule.cancel_authority) + qsTr(" (cancel authority)")]
        ];
        backend.previewCancel(entry.id, entry.schedule.cancel_authority);
        cancelConfirm.open();
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 12

            SendProgress { Layout.fillWidth: true; backend: page.backend }

            Text {
                visible: page.backend && !page.backend.busy && page.backend.progressStage === "error"
                text: page.backend ? theme.errorText(page.backend.lastError) : ""
                color: theme.error
                font.pixelSize: 13
            }

            TxResult {
                Layout.fillWidth: true
                tx: page.lastTx && (page.lastTx.kind === "create_batch" || page.lastTx.kind === "cancel") ? page.lastTx : null
            }

            // New batch
            Rectangle {
                Layout.fillWidth: true
                color: theme.surface
                radius: 8
                border.color: theme.border
                implicitHeight: batchColumn.implicitHeight + 28

                ColumnLayout {
                    id: batchColumn
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Text {
                        text: qsTr("New batch")
                        color: theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        spacing: 10
                        Text { text: qsTr("Creator"); color: theme.textSecondary; font.pixelSize: 13 }
                        ComboBox {
                            id: creatorBox
                            Layout.preferredWidth: 200
                            model: page.publicAccounts.map(a => a.label)
                            currentIndex: page.indexOfLabel(page.publicAccounts, "vv-creator")
                        }
                        Text { text: qsTr("Funded from"); color: theme.textSecondary; font.pixelSize: 13; Layout.leftMargin: 12 }
                        ComboBox {
                            id: sourceBox
                            Layout.preferredWidth: 200
                            model: page.publicAccounts.map(a => a.label)
                            currentIndex: page.indexOfLabel(page.publicAccounts, "vv-source")
                        }
                        Text {
                            text: qsTr("(a token holding; its token is the one vested)")
                            color: theme.textSecondary
                            font.pixelSize: 11
                        }
                    }
                    Text {
                        text: qsTr("Schedules: beneficiary (label or id), total, shape (linear:start:end, cliff:start:cliff:end, times as now, now+30m or ms), cancelable, transferable")
                        color: theme.textSecondary
                        font.pixelSize: 11
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    TextArea {
                        id: csvField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 110
                        text: page.exampleCsv
                        font.family: "monospace"
                        font.pixelSize: 12
                        color: theme.text
                        background: Rectangle { color: theme.surfaceRaised; radius: 6; border.color: csvField.activeFocus ? theme.accent : theme.border }
                    }

                    // Rows as entered.
                    GridLayout {
                        columns: 5
                        columnSpacing: 22
                        rowSpacing: 4
                        Repeater {
                            model: [qsTr("Beneficiary"), qsTr("Total"), qsTr("Shape"), qsTr("Cancelable"), qsTr("Transferable")]
                            delegate: Text { required property var modelData; text: modelData; color: theme.textSecondary; font.pixelSize: 12 }
                        }
                        Repeater {
                            model: page.csvRows(csvField.text).reduce((cells, r) => cells.concat([
                                r.beneficiary, theme.amount(r.total), r.shape, r.cancelable, r.transferable]), [])
                            delegate: Text { required property var modelData; text: modelData; color: theme.text; font.pixelSize: 12 }
                        }
                    }

                    RowLayout {
                        spacing: 10
                        Button {
                            text: qsTr("Preview")
                            enabled: page.sendsEnabled
                            onClicked: {
                                page.previewedCsv = csvField.text;
                                page.previewedCreator = page.selected(creatorBox, page.publicAccounts);
                                page.previewedSource = page.selected(sourceBox, page.publicAccounts);
                                page.backend.previewBatch(page.previewedCreator, page.previewedSource, page.previewedCsv);
                            }
                        }
                        Button {
                            text: qsTr("Create batch")
                            enabled: page.sendsEnabled && page.batchPreview !== null && !page.batchPreview.pending
                                     && !page.batchPreview.error && page.previewIsCurrent
                            palette.button: theme.accent
                            onClicked: page.backend.createBatch(page.previewedCreator, page.previewedSource, page.previewedCsv)
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: page.batchPreview && page.batchPreview.error ? theme.error : theme.text
                            text: {
                                const p = page.batchPreview;
                                if (!p) return qsTr("Preview runs the batch as a dry run: nothing is sent.");
                                if (p.pending) return qsTr("Simulating…");
                                if (p.error) return theme.errorText(p.error);
                                if (!page.previewIsCurrent) return qsTr("The batch changed: preview again.");
                                return qsTr("Batch %1 · %2 schedules · escrow %3 · fee %4 at the current head, applies")
                                    .arg(p.batch).arg(p.schedules.length).arg(theme.shortId(p.escrow)).arg(theme.amount(p.feeAtHead));
                            }
                        }
                    }
                }
            }

            Text {
                text: qsTr("Schedules you created")
                color: theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.topMargin: 6
            }
            Text {
                visible: page.schedules.length === 0
                text: page.backend && page.backend.connected ? qsTr("No schedules yet.") : qsTr("Connect the wallet to see your schedules.")
                color: theme.textSecondary
                font.pixelSize: 13
            }

            Repeater {
                model: page.schedules
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property var s: modelData.schedule
                    readonly property real total: Number(s.total || 0)
                    readonly property bool cancelled: s.cancelled_at !== null && s.cancelled_at !== undefined
                    Layout.fillWidth: true
                    color: theme.surface
                    radius: 8
                    border.color: theme.border
                    implicitHeight: rowColumn.implicitHeight + 24

                    ColumnLayout {
                        id: rowColumn
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: theme.shortId(row.modelData.id); color: theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                            Text { text: qsTr("to %1").arg(page.labelOf(row.s.beneficiary)); color: theme.text; font.pixelSize: 12 }
                            Text { text: qsTr("batch %1").arg(row.modelData.batch); color: theme.textSecondary; font.pixelSize: 12 }
                            Text {
                                text: row.cancelled ? qsTr("cancelled") : row.s.cancelable ? qsTr("cancelable") : qsTr("not cancelable")
                                color: row.cancelled ? theme.warning : theme.textSecondary
                                font.pixelSize: 12
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: qsTr("vested %1 · claimed %2 of %3").arg(theme.amount(row.modelData.vested))
                                      .arg(theme.amount(row.s.claimed)).arg(theme.amount(row.s.total))
                                color: theme.text
                                font.pixelSize: 12
                            }
                            Button {
                                text: qsTr("Cancel…")
                                visible: row.s.cancelable && !row.cancelled && Number(row.modelData.vested) < row.total
                                enabled: page.sendsEnabled
                                onClicked: page.askCancel(row.modelData)
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 6
                            radius: 3
                            color: theme.surfaceRaised
                            Rectangle {
                                width: parent.width * (row.total > 0 ? Number(row.modelData.vested) / row.total : 0)
                                height: parent.height
                                radius: 3
                                color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
                            }
                            Rectangle {
                                width: parent.width * (row.total > 0 ? Number(row.s.claimed) / row.total : 0)
                                height: parent.height
                                radius: 3
                                color: theme.accent
                            }
                        }
                    }
                }
            }
        }
    }

    ConfirmDialog {
        id: cancelConfirm
        title: qsTr("Cancel schedule")
        previewKind: "cancel"
        preview: page.preview
        accent: theme.warning
        confirmText: qsTr("Send cancel")
        // A schedule that fully vests before the split has nothing to refund: the cancel would
        // only cost its fee.
        readonly property bool nothingToRefund: {
            const p = page.preview;
            return !!p && p.kind === "cancel" && !p.pending && !p.error && String(p.refund) === "0";
        }
        blocked: nothingToRefund
        note: {
            const p = page.preview;
            if (!p || p.kind !== "cancel" || p.pending || p.error) return "";
            if (nothingToRefund)
                return qsTr("Nothing would go back: the schedule is fully vested by %1 (ten minutes after the last block), so a cancel would only cost its fee.")
                    .arg(theme.time(p.until));
            return qsTr("Vesting stops at %1 (ten minutes after the last block). %2 stays vested for the beneficiary; %3 goes back to the funding holding.")
                .arg(theme.time(p.until)).arg(theme.amount(p.staysVested)).arg(theme.amount(p.refund));
        }
        onConfirmed: {
            const p = page.preview;
            page.backend.cancel(page.pendingCancel.id, page.pendingCancel.schedule.cancel_authority, Number(p.until));
            page.pendingCancel = null;
        }
        onClosed: if (page.backend && !page.backend.busy) page.backend.clearPreview()
    }
}
