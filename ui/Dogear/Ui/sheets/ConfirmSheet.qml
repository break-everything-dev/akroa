// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Confirmation for destructive or far-reaching actions, with an optional
// switch (e.g. "Keep my listening history", on by default).
Sheet {
    id: sheet

    property string message
    property string confirmText: qsTr("Confirm")
    property bool danger: false
    property string optionText: ""
    property bool optionChecked: true
    property var action: null

    UiText {
        width: sheet.innerWidth
        text: sheet.message
        wrapMode: Text.Wrap
    }
    Switch {
        id: option
        visible: sheet.optionText !== ""
        width: sheet.innerWidth
        text: sheet.optionText
        checked: sheet.optionChecked
    }
    Flow {
        width: sheet.innerWidth
        layoutDirection: Theme.rtl ? Qt.LeftToRight : Qt.RightToLeft
        spacing: Theme.spaceS
        Button {
            kind: sheet.danger ? "danger" : "filled"
            text: sheet.confirmText
            onClicked: {
                const act = sheet.action
                const keep = option.checked
                sheet.close()
                if (act)
                    act(keep)
            }
        }
        Button {
            kind: "text"
            text: qsTr("Cancel")
            focus: true
            onClicked: sheet.close()
        }
    }
}
