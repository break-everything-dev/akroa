// SPDX-License-Identifier: MIT
import QtQuick
import Akroa.Ui

// Keyboard focus indicator: a 2 dp ring just outside its parent.
Rectangle {
    property bool shown: false

    anchors.fill: parent
    anchors.margins: -3
    visible: shown
    color: "transparent"
    border.width: Theme.focusRingWidth
    border.color: Theme.focusRing
}
