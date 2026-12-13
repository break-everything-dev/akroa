// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

T.MenuItem {
    id: control

    property string iconName: ""
    property bool destructive: false

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.touchTarget, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: Theme.spaceL
    rightPadding: Theme.spaceL
    topPadding: Theme.spaceS
    bottomPadding: Theme.spaceS
    hoverEnabled: true
    opacity: enabled ? 1 : 0.45

    contentItem: RowLayout {
        spacing: Theme.spaceM
        Icon {
            visible: control.checkable || control.iconName !== ""
            name: control.checkable ? (control.checked ? "check" : "") : control.iconName
            size: Theme.iconSmall
            color: control.destructive ? Theme.danger : Theme.textMuted
        }
        UiText {
            Layout.fillWidth: true
            text: control.text
            color: control.destructive ? Theme.danger : Theme.text
            elide: Text.ElideRight
        }
    }

    background: Rectangle {
        implicitWidth: Theme.sp(200)
        radius: Theme.radiusSmall
        color: control.highlighted ? Theme.hover : "transparent"
        StateLayer {
            radius: parent.radius
            pressed: control.down
        }
    }
}
