import QtQuick

// Colours and helpers shared by the Veilvest views.
QtObject {
    readonly property color background: "#14161a"
    readonly property color surface: "#1d2026"
    readonly property color surfaceRaised: "#262a31"
    readonly property color border: "#343943"
    readonly property color text: "#e8eaed"
    readonly property color textSecondary: "#9aa0a6"
    readonly property color accent: "#7c9cff"
    readonly property color privateAccent: "#b48cff"
    readonly property color success: "#56d364"
    readonly property color warning: "#f0b050"
    readonly property color error: "#ff6b6b"

    // A u128 decimal string with thousands separators (never through a JS number).
    function amount(text) {
        const s = String(text === undefined || text === null ? "0" : text);
        return s.replace(/\B(?=(\d{3})+(?!\d))/g, ",");
    }
    function shortId(id) {
        const s = String(id || "");
        return s.length > 12 ? s.slice(0, 6) + "…" + s.slice(-4) : s;
    }
    function time(ms) {
        if (!ms) return "";
        return new Date(Number(ms)).toISOString().replace("T", " ").slice(0, 19) + " UTC";
    }
    function errorText(code) {
        const known = {
            "wrong_password": qsTr("Wrong password."),
            "wallet_not_found": qsTr("No wallet found at LEE_WALLET_HOME_DIR."),
            "config_missing": qsTr("No deployment configured (VEILVEST_DEPLOYMENT)."),
            "config_mismatch": qsTr("The deployment's program binaries do not match their image ids."),
            "not_connected": qsTr("Connect the wallet first."),
            "unknown_account": qsTr("That account is not in the wallet."),
            "exceeds_claimable": qsTr("More than is claimable now."),
            "nothing_claimable": qsTr("Nothing is claimable yet."),
            "not_beneficiary": qsTr("Only the schedule's beneficiary can claim."),
            "not_cancelable": qsTr("This schedule cannot be cancelled."),
            "already_cancelled": qsTr("This schedule is already cancelled."),
            "not_cancel_authority": qsTr("Only the cancel authority can cancel."),
            "insufficient_funds": qsTr("The fee payer cannot cover the fee."),
            "would_revert": qsTr("The program would reject this transaction."),
            "send_failed": qsTr("The sequencer did not accept the transaction."),
            "not_included": qsTr("Submitted, but not yet seen in a block.")
        };
        return known[code] || code;
    }
}
