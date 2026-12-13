// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// − value + for numbers. Up/Down arrow keys step too.
FocusScope {
    id: root

    property real value: 0
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property string valueText: ""    // shown instead of the bare number
    property string accessibleName: ""

    signal valueModified(real value)

    implicitWidth: row.implicitWidth
    implicitHeight: Theme.touchTarget
    activeFocusOnTab: true

    function nudge(direction) {
        const n = Math.min(to, Math.max(from, Math.round((value + direction * stepSize) * 1000) / 1000))
        if (n !== value)
            valueModified(n)
    }

    Keys.onUpPressed: nudge(1)
    Keys.onDownPressed: nudge(-1)
    Accessible.role: Accessible.SpinBox
    Accessible.name: accessibleName
    Accessible.description: valueText !== "" ? valueText : String(value)
    Accessible.onIncreaseAction: nudge(1)
    Accessible.onDecreaseAction: nudge(-1)

    Rectangle {
        anchors.fill: row
        radius: height / 2
        color: Theme.surfaceAlt
        border.width: root.activeFocus ? 2 : (Theme.highContrast ? 1 : 0)
        border.color: root.activeFocus ? Theme.focusRing : Theme.outlineStrong
    }
    Row {
        id: row
        IconButton {
            iconName: "remove"
            iconSize: Theme.iconSmall
            text: qsTr("Decrease %1").arg(root.accessibleName)
            enabled: root.value > root.from
            autoRepeat: true
            focusPolicy: Qt.NoFocus
            onClicked: root.nudge(-1)
        }
        UiText {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(implicitWidth, Theme.sp(52))
            text: root.valueText !== "" ? root.valueText : String(root.value)
            role: "bodyStrong"
            horizontalAlignment: Text.AlignHCenter
        }
        IconButton {
            iconName: "add"
            iconSize: Theme.iconSmall
            text: qsTr("Increase %1").arg(root.accessibleName)
            enabled: root.value < root.to
            autoRepeat: true
            focusPolicy: Qt.NoFocus
            onClicked: root.nudge(1)
        }
    }
}
