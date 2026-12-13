// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// On/off switch. The thumb carries a check mark when on, so the state is
// not shown by colour alone.
T.Switch {
    id: control

    implicitWidth: Math.max(Theme.touchTarget, indicator.width + (text !== "" ? spacing + implicitContentWidth : 0) + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.touchTarget, implicitContentHeight + topPadding + bottomPadding)
    padding: 0
    spacing: Theme.spaceM
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45
    Accessible.name: text

    indicator: Rectangle {
        id: track
        width: 52
        height: 32
        radius: 16
        x: control.text === "" ? (control.width - width) / 2
                               : (control.mirrored ? control.leftPadding : control.width - width - control.rightPadding)
        y: (control.height - height) / 2
        color: control.checked ? Theme.accent : Theme.surfaceAlt
        border.width: control.checked ? 0 : 2
        border.color: Theme.outlineStrong

        Rectangle {
            id: thumb
            readonly property real d: control.checked || control.down ? 24 : 16
            width: d
            height: d
            radius: d / 2
            y: (track.height - d) / 2
            x: (control.checked !== control.mirrored) ? track.width - d - 4 : (control.checked ? 4 : 8)
            color: control.checked ? Theme.textOnAccent : Theme.outlineStrong
            Behavior on x { NumberAnimation { duration: Theme.durationShort; easing.type: Theme.easing } }
            Behavior on width { NumberAnimation { duration: Theme.durationShort } }
            Icon {
                anchors.centerIn: parent
                visible: control.checked
                name: "check"
                size: 16
                color: Theme.accent
            }
        }
        Rectangle {
            anchors.centerIn: thumb
            width: 40
            height: 40
            radius: 20
            color: Theme.text
            opacity: control.down ? 0.14 : (control.hovered ? 0.08 : 0)
        }
        FocusRing {
            radius: track.radius + 3
            shown: control.visualFocus
        }
    }

    contentItem: UiText {
        visible: control.text !== ""
        text: control.text
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.mirrored ? track.width + control.spacing : 0
        rightPadding: control.mirrored ? 0 : track.width + control.spacing
    }
}
