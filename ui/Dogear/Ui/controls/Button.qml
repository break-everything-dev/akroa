// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

// Text button. kind: "filled" (the one primary action), "tonal",
// "outlined", "text", or "danger" (filled, destructive).
T.Button {
    id: control

    property string kind: "filled"
    property string iconName: ""
    property bool filledIcon: false
    property color contentColor: {
        switch (kind) {
        case "filled": return Theme.textOnAccent
        case "danger": return Theme.textOnDanger
        case "tonal": return Theme.textOnAccentSoft
        default: return Theme.accent
        }
    }
    readonly property color fillColor: kind === "filled" ? Theme.accent
                                      : kind === "danger" ? Theme.danger
                                      : kind === "tonal" ? Theme.accentSoft : "transparent"

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.touchTarget, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: kind === "text" ? Theme.spaceM : (iconName !== "" ? Theme.spaceL : Theme.spaceXl)
    rightPadding: kind === "text" ? Theme.spaceM : Theme.spaceXl
    topPadding: Theme.spaceS
    bottomPadding: Theme.spaceS
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font: Theme.fonts.label
    opacity: enabled ? 1 : 0.45

    contentItem: RowLayout {
        spacing: Theme.spaceS
        Icon {
            visible: control.iconName !== ""
            name: control.iconName
            filled: control.filledIcon
            size: Theme.iconSmall
            color: control.contentColor
        }
        Text {
            Layout.fillWidth: true
            text: control.text
            font: control.font
            color: control.contentColor
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    background: Rectangle {
        implicitWidth: 64
        implicitHeight: Theme.touchTarget
        radius: height / 2
        color: control.fillColor
        border.width: control.kind === "outlined" ? 1 : 0
        border.color: Theme.outlineStrong

        StateLayer {
            radius: parent.radius
            tint: control.contentColor
            hovered: control.hovered
            pressed: control.down
        }
        FocusRing {
            radius: parent.radius + 3
            shown: control.visualFocus
        }
    }
}
