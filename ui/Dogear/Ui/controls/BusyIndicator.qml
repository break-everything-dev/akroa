// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// Spinning indicator for short waits (animated on the render thread).
Icon {
    id: root

    property bool running: true

    name: "spinner"
    visible: running
    Accessible.ignored: false
    Accessible.role: Accessible.Animation
    Accessible.name: qsTr("Loading")

    RotationAnimator on rotation {
        running: root.running && root.visible
        from: 0
        to: 360
        duration: Theme.reducedMotion ? 2400 : 900
        loops: Animation.Infinite
    }
}
