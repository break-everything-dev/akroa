// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// Serif section title with an optional trailing text action.
RowLayout {
    id: root

    property string title
    property string actionText: ""

    signal actionClicked()

    spacing: Theme.spaceS

    UiText {
        Layout.fillWidth: true
        text: root.title
        role: "title"
        wrapMode: Text.Wrap
        Accessible.role: Accessible.Heading
    }
    Button {
        visible: root.actionText !== ""
        kind: "text"
        text: root.actionText
        onClicked: root.actionClicked()
    }
}
