// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Keyboard shortcuts (? or F1), listed from Keymap — the table Main.qml
// dispatches from.
Sheet {
    id: sheet

    title: qsTr("Keyboard shortcuts")
    readonly property var groups: [Keymap.playing, Keymap.moving]

    Repeater {
        model: sheet.groups
        delegate: Column {
            id: group
            required property string modelData
            width: sheet.innerWidth
            spacing: Theme.spaceXs
            UiText {
                width: parent.width
                text: group.modelData
                role: "titleSmall"
                topPadding: Theme.spaceS
                bottomPadding: Theme.spaceXs
                Accessible.role: Accessible.Heading
            }
            Repeater {
                model: Keymap.entries.filter(e => !e.hidden && e.group === group.modelData)
                delegate: RowLayout {
                    required property var modelData
                    width: parent.width
                    spacing: Theme.spaceL
                    Accessible.role: Accessible.StaticText
                    Accessible.name: modelData.text + ", " + modelData.keys
                    UiText {
                        Layout.fillWidth: true
                        text: modelData.text
                        wrapMode: Text.Wrap
                    }
                    Rectangle {
                        implicitWidth: keyText.implicitWidth + Theme.spaceL
                        implicitHeight: Math.max(32, keyText.implicitHeight + Theme.spaceS)
                        radius: Theme.radiusSmall
                        color: Theme.surfaceAlt
                        border.width: 1
                        border.color: Theme.outlineStrong
                        UiText {
                            id: keyText
                            anchors.centerIn: parent
                            text: modelData.keys
                            role: "label"
                        }
                    }
                }
            }
        }
    }
    UiText {
        width: sheet.innerWidth
        text: qsTr("Letter keys and arrows work when no text field has the focus.")
        role: "bodySmall"
        muted: true
        wrapMode: Text.Wrap
    }
}
