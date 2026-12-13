// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// A surface that groups content. Interactive cards are buttons.
T.AbstractButton {
    id: control

    property bool interactive: true
    property color color: Theme.surface
    property real radius: Theme.radiusCard

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight, implicitContentHeight + topPadding + bottomPadding)
    padding: Theme.spaceL
    hoverEnabled: interactive
    focusPolicy: interactive ? Qt.StrongFocus : Qt.NoFocus
    Accessible.role: interactive ? Accessible.Button : Accessible.Grouping

    background: Rectangle {
        color: control.color
        radius: control.radius
        border.width: Theme.highContrast || !Theme.dark ? 1 : 0
        border.color: Theme.outline
        StateLayer {
            visible: control.interactive
            radius: parent.radius
            hovered: control.hovered
            pressed: control.down
        }
        FocusRing {
            radius: parent.radius + 3
            shown: control.visualFocus
        }
    }
}
