// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Says why something is empty and offers the next step. Put Buttons inside
// (they stack, centred).
Item {
    id: root

    property string iconName: ""
    property bool logo: false
    property string title
    property string message
    property string footnote
    default property alias actions: actionColumn.data

    implicitWidth: 360
    implicitHeight: column.implicitHeight + 2 * Theme.spaceXl

    ColumnLayout {
        id: column
        width: Math.min(root.width - 2 * Adaptive.pageMargin, 480)
        x: (root.width - width) / 2
        y: Math.max(Theme.spaceXl, (root.height - implicitHeight) / 2)
        spacing: Theme.spaceL

        Logo {
            visible: root.logo
            size: 64
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: Theme.spaceS
        }
        Rectangle {
            visible: !root.logo && root.iconName !== ""
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 72
            implicitHeight: 72
            radius: 36
            color: Theme.accentSoft
            Icon {
                anchors.centerIn: parent
                name: root.iconName
                size: 32
                color: Theme.textOnAccentSoft
            }
        }
        UiText {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.title
            role: "headline"
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Accessible.role: Accessible.Heading
        }
        UiText {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.message
            muted: true
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
        ColumnLayout {
            id: actionColumn
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Theme.spaceS
            spacing: Theme.spaceM
        }
        UiText {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.footnote
            role: "bodySmall"
            muted: true
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
