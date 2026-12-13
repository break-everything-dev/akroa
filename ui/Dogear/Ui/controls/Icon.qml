// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// A tintable icon from the bundled icon font (crisp at any density).
// `name` is a design-system name from Icons.qml.
Text {
    id: icon

    property string name
    property real size: Theme.iconSize
    property bool filled: false

    readonly property bool mirrored: Theme.rtl && Icons.mirroredInRtl.indexOf(name) >= 0

    width: size
    height: size
    text: Icons.glyph(name)
    color: Theme.text
    font.family: filled ? Theme.iconFillFamily : Theme.iconFamily
    font.pixelSize: size
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText
    Accessible.ignored: true

    transform: Scale {
        origin.x: icon.width / 2
        xScale: icon.mirrored ? -1 : 1
    }
}
