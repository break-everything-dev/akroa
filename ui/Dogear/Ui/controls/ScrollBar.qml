// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// Scroll bar: a thin, draggable bar for pointers; a fading indicator for touch.
T.ScrollBar {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
    padding: 3
    visible: policy !== T.ScrollBar.AlwaysOff && size < 1.0
    interactive: !Adaptive.touch
    minimumSize: orientation === Qt.Horizontal ? height / Math.max(1, width) : width / Math.max(1, height)

    contentItem: Rectangle {
        implicitWidth: Adaptive.touch ? 4 : 8
        implicitHeight: Adaptive.touch ? 4 : 8
        radius: Math.min(width, height) / 2
        color: control.pressed ? Theme.textMuted : Theme.outlineStrong
        opacity: control.active ? 0.9 : (Adaptive.touch ? 0 : 0.4)
        Behavior on opacity { NumberAnimation { duration: Theme.durationMedium } }
    }
}
