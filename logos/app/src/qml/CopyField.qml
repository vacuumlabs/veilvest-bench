import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A label, a value (selectable) and a Copy button.
RowLayout {
    id: field

    property string label: ""
    property string value: ""
    property Style theme: Style {}

    spacing: 8

    Text {
        text: field.label
        color: theme.textSecondary
        font.pixelSize: 12
        Layout.preferredWidth: 110
    }
    TextEdit {
        id: valueText
        text: field.value
        readOnly: true
        selectByMouse: true
        color: theme.text
        font.family: "monospace"
        font.pixelSize: 12
        Layout.fillWidth: true
        wrapMode: TextEdit.WrapAnywhere
    }
    Button {
        text: qsTr("Copy")
        visible: field.value.length > 0
        font.pixelSize: 11
        onClicked: {
            valueText.selectAll();
            valueText.copy();
            valueText.deselect();
        }
    }
}
