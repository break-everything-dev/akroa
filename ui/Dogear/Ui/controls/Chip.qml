// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

// Filter or choice chip: 36 dp pill inside a 48 dp target; a check mark
// shows the selected state.
T.Button {
    id: control

    property string iconName: ""

    checkable: true
    implicitWidth: Math.max(Theme.touchTarget, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.touchTarget, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: Theme.spaceL
    rightPadding: Theme.spaceL
    topPadding: Theme.spaceS
    bottomPadding: Theme.spaceS
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45
    Accessible.role: checkable ? Accessible.CheckBox : Accessible.Button
    Accessible.checked: checked

    contentItem: RowLayout {
        spacing: 6
        Icon {
            visible: control.checked || control.iconName !== ""
            name: control.checked ? "check" : control.iconName
            size: 18
            color: control.checked ? Theme.textOnAccentSoft : Theme.text
        }
        UiText {
            text: control.text
            role: "label"
            color: control.checked ? Theme.textOnAccentSoft : Theme.text
        }
    }

    background: Item {
        implicitHeight: Theme.touchTarget
        Rectangle {
            id: pill
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: Math.max(36, parent.height - 12)
            radius: height / 2
            color: control.checked ? Theme.accentSoft : "transparent"
            border.width: control.checked ? 0 : 1
            border.color: Theme.outlineStrong
            StateLayer {
                radius: pill.radius
                hovered: control.hovered
                pressed: control.down
            }
            FocusRing {
                radius: pill.radius + 3
                shown: control.visualFocus
            }
        }
    }
}
