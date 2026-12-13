// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.Backend

// Size classes and primary input. Main.qml feeds the window size; screens
// adapt through these properties only (never through the platform name).
//   compact  < 600 dp wide (phones in portrait)
//   medium   600 – 1023 dp (tablets in portrait, phones in landscape)
//   expanded ≥ 1024 dp (tablets in landscape, laptops, desktops)
QtObject {
    property real windowWidth: 1280
    property real windowHeight: 800

    // Last pointer kind seen: true after a touch, false after mouse movement.
    // Starts from the backend's hint.
    property bool touch: App.touchPrimary

    readonly property int sizeClass: windowWidth < 600 ? 0 : (windowWidth < 1024 ? 1 : 2)
    readonly property bool compact: sizeClass === 0
    readonly property bool medium: sizeClass === 1
    readonly property bool expanded: sizeClass === 2
    readonly property bool shortHeight: windowHeight < 520   // phones in landscape

    readonly property real pageMargin: compact ? 16 : 24
    readonly property real contentMaxWidth: 1180
}
