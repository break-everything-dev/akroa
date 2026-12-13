// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// The folded page corner — Dogear's mark for "you are partway through".
// Sits in the top-trailing corner of a cover; `matte` must match what is
// behind the cover, `fold` is the turned-down paper.
Item {
    id: root

    property real size: 16
    property color matte: Theme.bg
    property color fold: Theme.accent

    width: size
    height: size
    clip: true

    transform: Scale {
        origin.x: root.size / 2
        xScale: Theme.rtl ? -1 : 1
    }

    Rectangle {
        anchors.fill: parent
        color: root.fold
    }
    // Cut-away triangle above the diagonal.
    Rectangle {
        width: root.size * Math.SQRT2
        height: width
        x: root.size - width / 2
        y: -width / 2
        rotation: 45
        antialiasing: true
        color: root.matte
    }
}
