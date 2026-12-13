// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// Hover and press feedback laid over a control's background.
Rectangle {
    property bool hovered: false
    property bool pressed: false
    property color tint: Theme.text

    anchors.fill: parent
    color: tint
    opacity: pressed ? 0.14 : (hovered ? 0.08 : 0)

    Behavior on opacity {
        NumberAnimation { duration: Theme.durationShort }
    }
}
