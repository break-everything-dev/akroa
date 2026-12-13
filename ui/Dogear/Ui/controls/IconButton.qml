// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// Round icon button with a 48 dp (or larger) target. `text` is the
// accessible name and the tooltip; it is not drawn. `badge` draws a short
// label inside the icon (the seconds on skip buttons).
T.Button {
    id: control

    property string iconName
    property string kind: "plain"   // plain | filled | tonal
    property real iconSize: Theme.iconSize
    property real visualSize: Theme.touchTarget
    property bool filledIcon: false
    property string badge: ""
    property string shortcutHint: ""
    readonly property color fillColor: kind === "filled" ? Theme.accent
                                      : kind === "tonal" ? Theme.accentSoft : "transparent"
    property color iconColor: kind === "filled" ? Theme.textOnAccent
                             : kind === "tonal" ? Theme.textOnAccentSoft : Theme.text

    implicitWidth: Math.max(Theme.touchTarget, visualSize)
    implicitHeight: Math.max(Theme.touchTarget, visualSize)
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.38
    Accessible.name: text

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: control.iconColor
            filled: control.filledIcon
        }
        Text {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: 1
            visible: control.badge !== ""
            text: control.badge
            color: control.iconColor
            font.family: Theme.sansFamily
            font.weight: Font.DemiBold
            font.pixelSize: Math.round(control.iconSize * 0.3)
        }
    }

    background: Item {
        Rectangle {
            id: circle
            anchors.centerIn: parent
            width: control.visualSize
            height: control.visualSize
            radius: width / 2
            color: control.fillColor
            StateLayer {
                radius: circle.radius
                tint: control.iconColor
                hovered: control.hovered
                pressed: control.down
            }
            FocusRing {
                radius: circle.radius + 3
                shown: control.visualFocus
            }
        }
    }

    Loader {
        active: control.hovered && !Adaptive.touch && control.text !== ""
        sourceComponent: ToolTip {
            parent: control
            visible: true
            text: control.shortcutHint !== "" ? control.text + "   " + control.shortcutHint : control.text
        }
    }
}
