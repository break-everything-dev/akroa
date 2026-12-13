// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// A titled page with an explanation, for screens the second UI engineer
// builds next (Discover, Downloads, Person, Series, Edit details …).
FocusScope {
    id: page

    property string title
    property string iconName: "book"
    property string message
    property bool showBack: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TopBar {
            Layout.fillWidth: true
            visible: page.showBack
            showBack: true
            title: page.title
            onBackClicked: Router.back()
        }
        UiText {
            visible: !page.showBack
            Layout.fillWidth: true
            Layout.leftMargin: Adaptive.pageMargin
            Layout.topMargin: Theme.spaceL
            text: page.title
            role: "headline"
            Accessible.role: Accessible.Heading
        }
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: Math.max(height, empty.implicitHeight)
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            EmptyState {
                id: empty
                width: parent.width
                height: Math.max(parent.height, implicitHeight)
                iconName: page.iconName
                message: page.message
            }
        }
    }
}
