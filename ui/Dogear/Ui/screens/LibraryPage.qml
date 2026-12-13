// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Library: every book as covers or a list, search as you type, sort and a
// status filter. Scanning shows progress without blocking anything.
FocusScope {
    id: page

    property int statusFilter: -1      // -1 all, ReadingStatus value, or -2 missing
    readonly property bool grid: viewSetting.value !== "list"
    readonly property var sortOptions: [
        { value: "lastPlayed", label: qsTr("Recently played"), sort: BookSort.LastPlayed, descending: true },
        { value: "dateAdded", label: qsTr("Recently added"), sort: BookSort.DateAdded, descending: true },
        { value: "title", label: qsTr("Title"), sort: BookSort.Title, descending: false },
        { value: "author", label: qsTr("Author"), sort: BookSort.Author, descending: false },
        { value: "series", label: qsTr("Series"), sort: BookSort.Series, descending: false },
        { value: "duration", label: qsTr("Length"), sort: BookSort.Duration, descending: false },
        { value: "progress", label: qsTr("Progress"), sort: BookSort.Progress, descending: true }
    ]
    readonly property var currentSort: sortOptions.find(o => o.value === sortSetting.value) || sortOptions[0]

    Connections {
        target: Router
        function onSearchFieldFocusRequested() { search.forceActiveFocus() }
    }

    Setting { id: viewSetting; key: "library/view" }
    Setting { id: sortSetting; key: "library/sort" }

    BookListModel {
        id: books
        filterText: search.text
        readingStatusFilter: page.statusFilter >= 0 ? page.statusFilter : -1
        missingOnly: page.statusFilter === -2
        includeMissing: true
        sort: page.currentSort.sort
        descending: page.currentSort.descending
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: Adaptive.contentMaxWidth
            Layout.alignment: Qt.AlignHCenter
            Layout.leftMargin: Adaptive.pageMargin
            Layout.rightMargin: Adaptive.pageMargin
            Layout.topMargin: Theme.spaceL
            spacing: Theme.spaceM

            RowLayout {
                Layout.fillWidth: true
                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Library")
                    role: "headline"
                    Accessible.role: Accessible.Heading
                }
                UiText {
                    text: Format.plural(Library.bookCount, qsTr("%1 book"), qsTr("%1 books"))
                    role: "bodySmall"
                    muted: true
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                SearchField {
                    id: search
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search titles, authors, narrators, series")
                }
                IconButton {
                    id: sortButton
                    iconName: "sort"
                    text: qsTr("Sort: %1").arg(page.currentSort.label)
                    onClicked: sortMenu.open()
                    Menu {
                        id: sortMenu
                        y: sortButton.height
                        x: sortButton.width - width
                        Repeater {
                            model: page.sortOptions
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.label
                                checkable: true
                                checked: sortSetting.value === modelData.value
                                onTriggered: sortSetting.value = modelData.value
                            }
                        }
                    }
                }
                SegmentedControl {
                    visible: !Adaptive.compact
                    accessibleName: qsTr("Show books as")
                    options: [
                        { value: "grid", label: "", icon: "grid", accessibleName: qsTr("Covers") },
                        { value: "list", label: "", icon: "list", accessibleName: qsTr("List") }
                    ]
                    currentValue: page.grid ? "grid" : "list"
                    onActivated: (value) => viewSetting.value = value
                }
                IconButton {
                    visible: Adaptive.compact
                    iconName: page.grid ? "list" : "grid"
                    text: page.grid ? qsTr("Show as a list") : qsTr("Show as covers")
                    onClicked: viewSetting.value = page.grid ? "list" : "grid"
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                Repeater {
                    model: [
                        { value: -1, label: qsTr("All") },
                        { value: ReadingStatus.InProgress, label: qsTr("In progress") },
                        { value: ReadingStatus.NotStarted, label: qsTr("Not started") },
                        { value: ReadingStatus.Finished, label: qsTr("Finished") },
                        { value: -2, label: qsTr("Missing") }
                    ]
                    delegate: Chip {
                        required property var modelData
                        visible: modelData.value !== -2 || Library.missingBooks.count > 0
                        text: modelData.label
                        checkable: false
                        checked: page.statusFilter === modelData.value
                        onClicked: page.statusFilter = modelData.value
                    }
                }
            }
            RowLayout {
                visible: Library.scanning
                Layout.fillWidth: true
                spacing: Theme.spaceM
                LinearProgress {
                    Layout.preferredWidth: 96
                    indeterminate: Library.scanProgress < 0
                    value: Math.max(0, Library.scanProgress)
                }
                UiText {
                    Layout.fillWidth: true
                    text: Library.scanStatusText
                    role: "bodySmall"
                    muted: true
                    elide: Text.ElideRight
                }
                Button {
                    kind: "text"
                    text: qsTr("Stop")
                    onClicked: Library.cancelScan()
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: Theme.spaceS

            Loader {
                anchors.fill: parent
                active: books.count > 0
                sourceComponent: page.grid ? gridView : listView
            }

            EmptyState {
                anchors.fill: parent
                visible: books.count === 0 && !Library.isEmpty && books.status !== LoadStatus.Loading
                iconName: "search"
                title: search.text !== "" ? qsTr("No books match “%1”").arg(search.text) : qsTr("No books here")
                message: search.text !== "" ? qsTr("Try another spelling, or search free audiobooks in Discover.")
                                            : qsTr("No books have this status yet.")
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: search.text !== "" || page.statusFilter !== -1
                    kind: "tonal"
                    text: qsTr("Show all books")
                    onClicked: { search.clear(); page.statusFilter = -1 }
                }
            }
            EmptyState {
                anchors.fill: parent
                visible: Library.isEmpty
                iconName: "folder-add"
                title: qsTr("No books yet")
                message: qsTr("Add the folder where you keep your audiobooks. Dogear only reads it.")
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    kind: "filled"
                    iconName: "folder-add"
                    text: qsTr("Add my audiobooks")
                    onClicked: App.pickFolder("library")
                }
            }
        }
    }

    Component {
        id: gridView
        GridView {
            id: grid
            readonly property real available: width - 2 * Adaptive.pageMargin + Theme.spaceL
            readonly property int columns: Math.max(2, Math.floor(available / (Adaptive.compact ? 124 : 172)))
            leftMargin: Adaptive.pageMargin
            rightMargin: Adaptive.pageMargin - Theme.spaceL
            topMargin: Theme.spaceS
            bottomMargin: Theme.spaceXl
            cellWidth: Math.floor(available / columns)
            cellHeight: cellWidth - Theme.spaceL + Theme.tileTextHeight + Theme.spaceL
            model: books
            reuseItems: true
            cacheBuffer: 400
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            keyNavigationEnabled: true
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Books")
            T.ScrollBar.vertical: ScrollBar {}
            delegate: BookTile {
                coverSize: grid.cellWidth - Theme.spaceL
            }
        }
    }
    Component {
        id: listView
        ListView {
            model: books
            reuseItems: true
            cacheBuffer: 400
            bottomMargin: Theme.spaceXl
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Books")
            T.ScrollBar.vertical: ScrollBar {}
            delegate: BookRow {
                width: ListView.view.width
            }
        }
    }
}
