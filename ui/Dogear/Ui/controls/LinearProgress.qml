// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// Thin progress bar; determinate (value 0..1) or indeterminate.
Item {
    id: root

    property real value: 0
    property bool indeterminate: false
    property color color: Theme.accent
    property color trackColor: Theme.surfaceAlt

    implicitWidth: 120
    implicitHeight: 4
    clip: indeterminate
    Accessible.role: Accessible.ProgressBar
    Accessible.name: indeterminate ? qsTr("In progress") : qsTr("%1 percent").arg(Math.round(value * 100))

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.trackColor
    }
    Rectangle {
        visible: !root.indeterminate
        height: parent.height
        radius: height / 2
        color: root.color
        width: parent.width * Math.max(0, Math.min(1, root.value))
        x: Theme.rtl ? parent.width - width : 0
    }
    Rectangle {
        id: runner
        visible: root.indeterminate
        width: parent.width * 0.3
        height: parent.height
        radius: height / 2
        color: root.color
        NumberAnimation on x {
            running: root.indeterminate && root.visible && !Theme.reducedMotion
            from: -runner.width
            to: root.width
            duration: 1400
            loops: Animation.Infinite
        }
    }
}
