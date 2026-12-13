// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// Placeholder block shown while content loads; pulses unless motion is reduced.
Rectangle {
    id: root

    radius: Theme.radiusSmall
    color: Theme.surfaceAlt
    Accessible.ignored: true

    SequentialAnimation on opacity {
        running: root.visible && !Theme.reducedMotion
        loops: Animation.Infinite
        OpacityAnimator { from: 1; to: 0.45; duration: 700; easing.type: Easing.InOutSine }
        OpacityAnimator { from: 0.45; to: 1; duration: 700; easing.type: Easing.InOutSine }
    }
}
