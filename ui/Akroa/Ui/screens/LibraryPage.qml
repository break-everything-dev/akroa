// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Library: every book as covers or a list, search as you type, sort and a
// status filter. Scanning shows progress without blocking anything.
FocusScope {
    id: page
    objectName: "libraryPage"

    property int statusFilter: -1      // -1 all, ReadingStatus value, or -2 missing
    property int facetKind: -1
    property string facetValue: ""
    property int sourceFilter: -1
    readonly property bool missingByDefault: showMissing.value === true
    property bool includeMissing: missingByDefault
    readonly property bool filtered: search.text !== "" || statusFilter !== -1 || facetKind >= 0 || sourceFilter !== -1 || !includeMissing
    readonly property int extraFilters: (facetKind >= 0 ? 1 : 0) + (sourceFilter !== -1 ? 1 : 0) + (includeMissing !== missingByDefault ? 1 : 0)
    readonly property var facetLabels: ({ [FacetKind.Authors]: qsTr("Author"), [FacetKind.Narrators]: qsTr("Read by"),
                                          [FacetKind.Series]: qsTr("Series"), [FacetKind.Genres]: qsTr("Genre"),
                                          [FacetKind.Languages]: qsTr("Language"), [FacetKind.Tags]: qsTr("Tag") })

    function openFilters() {
        Router.openSheet("libraryFilters", {
            facetKind: page.facetKind, facetValue: page.facetValue, sourceFilter: page.sourceFilter,
            includeMissing: page.includeMissing, missingByDefault: page.missingByDefault,
            apply: function (changes) {
                for (const key in changes)
                    page[key] = changes[key]
            }
        })
    }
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
        function onLibraryFiltersRequested() { page.openFilters() }
    }

    Setting { id: viewSetting; key: "library/view" }
    Setting { id: showMissing; key: "library/showMissing" }
    Setting { id: sortSetting; key: "library/sort" }

    BookListModel {
        id: books
        filterText: search.text
        readingStatusFilter: page.statusFilter >= 0 ? page.statusFilter : -1
        missingOnly: page.statusFilter === -2
        includeMissing: page.includeMissing || page.statusFilter === -2
        facetKind: page.facetKind
        facetValue: page.facetValue
        sourceFilter: page.sourceFilter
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

            ScanFailureBanner {
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Library")
                    role: "headline"
                    Accessible.role: Accessible.Heading
                }
                UiText {
                    text: page.filtered ? qsTr("%1 of %2").arg(books.count).arg(Format.plural(Library.bookCount, qsTr("%1 book"), qsTr("%1 books")))
                                        : Format.plural(Library.bookCount, qsTr("%1 book"), qsTr("%1 books"))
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
                IconButton {
                    id: libraryMore
                    iconName: "more"
                    text: qsTr("More library options")
                    onClicked: libraryMenu.open()
                    Menu {
                        id: libraryMenu
                        y: libraryMore.height
                        x: libraryMore.width - width
                        MenuItem { text: qsTr("Filters…"); iconName: "filter"; onTriggered: page.openFilters() }
                        MenuItem { text: qsTr("Library folders"); iconName: "folder"; onTriggered: Router.push(Qt.resolvedUrl("LibraryFoldersPage.qml"), {}) }
                        MenuItem { text: qsTr("Rescan all folders"); iconName: "restart"; enabled: !Library.scanning; onTriggered: Library.rescan() }
                    }
                }
            }
            // One line of chips that scrolls sideways, so no chip is ever left
            // alone on a second row (QA-24).
            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: chipRow.height
                contentWidth: chipRow.width
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                Row {
                id: chipRow
                spacing: Theme.spaceS
                Chip {
                    iconName: "filter"
                    checkable: false
                    checked: page.extraFilters > 0
                    text: page.extraFilters > 0 ? qsTr("Filters (%1)").arg(page.extraFilters) : qsTr("Filters")
                    onClicked: page.openFilters()
                }
                Chip {
                    visible: page.facetKind >= 0
                    checkable: false
                    checked: true
                    text: qsTr("%1: %2").arg(page.facetLabels[page.facetKind] || "").arg(page.facetValue)
                    Accessible.description: qsTr("Activate to remove this filter")
                    onClicked: { page.facetKind = -1; page.facetValue = "" }
                }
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
                message: qsTr("Add the folder where you keep your audiobooks. Akroa only reads it.")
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
