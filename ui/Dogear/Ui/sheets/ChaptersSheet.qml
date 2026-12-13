// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Chapters (current one highlighted and in view) and bookmarks.
Sheet {
    id: sheet

    property int initialTab: 0
    property int tab: initialTab
    readonly property real listHeight: Math.max(160, sheet.bodyHeight - tabs.height - Theme.spaceL)

    title: tab === 0 ? qsTr("Chapters") : qsTr("Bookmarks")
    preferredHeight: parent ? parent.height * (bottomSheet ? 0.86 : 0.8) : 600

    SegmentedControl {
        id: tabs
        width: sheet.innerWidth
        accessibleName: qsTr("Show")
        options: [
            { value: 0, label: qsTr("Chapters") },
            { value: 1, label: qsTr("Bookmarks (%1)").arg(Player.bookmarks.count) }
        ]
        currentValue: sheet.tab
        onActivated: (value) => sheet.tab = value
    }

    ListView {
        id: chapterList
        visible: sheet.tab === 0
        width: sheet.innerWidth
        height: sheet.listHeight
        clip: true
        model: Player.chapters
        boundsBehavior: Flickable.StopAtBounds
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Chapters")
        T.ScrollBar.vertical: ScrollBar {}
        delegate: ListRow {
            required property int index
            required property string title
            required property real durationMs
            required property bool isCurrent
            required property bool isPlayed
            width: ListView.view.width
            leadingText: String(index + 1)
            text: title
            valueText: Format.clock(durationMs)
            subtitle: isCurrent ? qsTr("Playing now") : (isPlayed ? qsTr("Played") : "")
            highlighted: isCurrent
            onClicked: {
                Player.goToChapter(index)
                sheet.close()
            }
        }
        Component.onCompleted: positionViewAtIndex(Math.max(0, Player.chapterIndex), ListView.Center)
    }

    Column {
        visible: sheet.tab === 1
        width: sheet.innerWidth
        spacing: Theme.spaceS
        Button {
            kind: "tonal"
            iconName: "bookmark"
            text: qsTr("Add a bookmark at %1").arg(Format.clock(Player.positionMs))
            onClicked: Player.addBookmark("")
        }
        ListView {
            visible: Player.bookmarks.count > 0
            width: parent.width
            height: sheet.listHeight - Theme.touchTarget - Theme.spaceS
            clip: true
            model: Player.bookmarks
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Bookmarks")
            delegate: ListRow {
                id: mark
                required property int bookmarkId
                required property real positionMs
                required property string note
                required property string chapterTitle
                required property bool isAutomatic
                width: ListView.view.width
                iconName: isAutomatic ? "sleep" : "bookmark"
                text: note !== "" ? note : (isAutomatic ? qsTr("Where the sleep timer stopped") : chapterTitle)
                subtitle: Format.clock(positionMs) + "  " + chapterTitle
                onClicked: {
                    Player.goToBookmark(bookmarkId)
                    sheet.close()
                }
                trailing: Component {
                    IconButton {
                        iconName: "delete"
                        iconSize: Theme.iconSmall
                        text: qsTr("Delete bookmark")
                        onClicked: Player.removeBookmark(mark.bookmarkId)
                    }
                }
            }
        }
        EmptyState {
            visible: Player.bookmarks.count === 0
            width: parent.width
            iconName: "bookmarks"
            title: qsTr("No bookmarks yet")
            message: qsTr("Press Bookmark while listening to mark a moment. You can add a note later.")
        }
    }
}
