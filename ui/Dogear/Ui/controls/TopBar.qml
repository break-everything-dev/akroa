// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Page header: optional back button, title, trailing actions.
Item {
    id: root

    property string title
    property bool showBack: false
    property string titleRole: "title"
    default property alias actions: actionsRow.data

    signal backClicked()

    implicitHeight: Math.max(Theme.topBarHeight, titleText.implicitHeight + Theme.spaceL)

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.showBack ? Theme.spaceXs : Adaptive.pageMargin
        anchors.rightMargin: Theme.spaceXs
        spacing: Theme.spaceXs
        IconButton {
            visible: root.showBack
            iconName: "back"
            text: qsTr("Back")
            shortcutHint: "Esc"
            onClicked: root.backClicked()
        }
        UiText {
            id: titleText
            Layout.fillWidth: true
            text: root.title
            role: root.titleRole
            elide: Text.ElideRight
            wrapMode: Text.Wrap
            maximumLineCount: 2
            Accessible.role: Accessible.Heading
        }
        Row {
            id: actionsRow
            spacing: 0
        }
    }
}
