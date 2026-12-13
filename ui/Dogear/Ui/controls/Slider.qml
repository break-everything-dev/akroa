// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// Horizontal slider with a 48 dp touch height.
T.Slider {
    id: control

    implicitWidth: 200
    implicitHeight: Theme.touchTarget
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45

    background: Item {
        x: control.leftPadding
        y: control.topPadding
        width: control.availableWidth
        height: control.availableHeight
        Rectangle {
            y: (parent.height - height) / 2
            width: parent.width
            height: 6
            radius: 3
            color: Theme.surfaceAlt
            border.width: Theme.highContrast ? 1 : 0
            border.color: Theme.outlineStrong
        }
        Rectangle {
            y: (parent.height - height) / 2
            x: control.mirrored ? control.visualPosition * parent.width : 0
            width: control.mirrored ? parent.width - x : control.visualPosition * parent.width
            height: 6
            radius: 3
            color: Theme.accent
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * control.availableWidth - width / 2
        y: control.topPadding + (control.availableHeight - height) / 2
        width: control.pressed ? 26 : 20
        height: width
        radius: width / 2
        color: Theme.accent
        border.width: 3
        border.color: Theme.surface
        Behavior on width { NumberAnimation { duration: Theme.durationShort } }
        FocusRing {
            radius: parent.radius + 3
            shown: control.visualFocus
        }
    }
}
