// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Brief message with an optional action. timeout 0 keeps it until the
// owner hides it.
Rectangle {
    id: root

    property string message
    property string actionText: ""
    property int timeout: 6000

    signal actionTriggered()
    signal dismissed()

    implicitWidth: 480
    implicitHeight: Math.max(Theme.touchTarget + Theme.spaceS, row.implicitHeight + Theme.spaceM)
    radius: Theme.radiusMedium
    color: Theme.inverseSurface
    Accessible.role: Accessible.AlertMessage
    Accessible.name: message

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: Theme.spaceL
        anchors.rightMargin: Theme.spaceS
        spacing: Theme.spaceS
        UiText {
            Layout.fillWidth: true
            text: root.message
            color: Theme.inverseText
            wrapMode: Text.Wrap
            Layout.topMargin: Theme.spaceS
            Layout.bottomMargin: Theme.spaceS
        }
        Button {
            visible: root.actionText !== ""
            kind: "text"
            text: root.actionText
            contentColor: Theme.inverseAccent
            onClicked: root.actionTriggered()
        }
        IconButton {
            iconName: "close"
            iconSize: Theme.iconSmall
            iconColor: Theme.inverseText
            text: qsTr("Dismiss")
            onClicked: root.dismissed()
        }
    }

    Timer {
        running: root.visible && root.timeout > 0
        interval: root.timeout
        onTriggered: root.dismissed()
    }
}
