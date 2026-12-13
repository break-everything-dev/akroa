// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

// A titled, horizontally scrolling row of books.
ColumnLayout {
    id: shelf

    property string title
    property var model
    property bool seriesCaptions: false
    property string actionText: ""
    property Component delegate: null     // default: BookTile for local books
    readonly property real coverSize: Adaptive.compact ? 124 : 148

    signal actionClicked()

    spacing: Theme.spaceM

    SectionHeader {
        Layout.fillWidth: true
        Layout.leftMargin: Adaptive.pageMargin
        Layout.rightMargin: Adaptive.pageMargin - Theme.spaceM
        title: shelf.title
        actionText: shelf.actionText
        onActionClicked: shelf.actionClicked()
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: shelf.coverSize + Theme.tileTextHeight + (Adaptive.touch ? 0 : 14)
        orientation: ListView.Horizontal
        leftMargin: Adaptive.pageMargin
        rightMargin: Adaptive.pageMargin
        spacing: Theme.spaceL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: shelf.model
        reuseItems: true
        Accessible.role: Accessible.List
        Accessible.name: shelf.title
        T.ScrollBar.horizontal: ScrollBar {}

        delegate: shelf.delegate !== null ? shelf.delegate : bookTile
    }
    Component {
        id: bookTile
        BookTile {
            coverSize: shelf.coverSize
            caption: shelf.seriesCaptions && seriesName !== ""
                     ? qsTr("Book %1 of %2").arg(seriesSequence).arg(seriesName) : ""
        }
    }
}
