// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// The Dogear mark: a page with its corner turned down.
Item {
    id: root

    property real size: 32
    property color matte: Theme.bg

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        radius: root.size * 0.14
        color: Theme.accent
    }
    Rectangle {
        x: root.size * 0.2
        y: root.size * 0.48
        width: root.size * 0.5
        height: Math.max(1.5, root.size * 0.06)
        radius: height / 2
        color: Theme.textOnAccent
        opacity: 0.7
    }
    Rectangle {
        x: root.size * 0.2
        y: root.size * 0.66
        width: root.size * 0.36
        height: Math.max(1.5, root.size * 0.06)
        radius: height / 2
        color: Theme.textOnAccent
        opacity: 0.7
    }
    DogEar {
        anchors.top: parent.top
        anchors.right: parent.right
        size: root.size * 0.38
        matte: root.matte
        fold: Theme.accentSoft
    }
}
