// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Library filters beyond status (QA-5): where the books are, whether to
// include missing ones, and browsing by author, reader, series, genre,
// language or tag. Changes apply at once through `apply(changes)`.
Sheet {
    id: sheet

    property int facetKind: -1
    property string facetValue: ""
    property int sourceFilter: -1
    property bool includeMissing: true
    property bool missingByDefault: true
    property var apply: null
    property int browsing: -1          // the FacetKind being picked, or -1

    readonly property var kinds: [
        { kind: FacetKind.Authors, label: qsTr("Author"), icon: "person", find: qsTr("Find an author") },
        { kind: FacetKind.Narrators, label: qsTr("Read by"), icon: "narrator", find: qsTr("Find a reader") },
        { kind: FacetKind.Series, label: qsTr("Series"), icon: "series", find: qsTr("Find a series") },
        { kind: FacetKind.Genres, label: qsTr("Genre"), icon: "book", find: qsTr("Find a genre") },
        { kind: FacetKind.Languages, label: qsTr("Language"), icon: "language", find: qsTr("Find a language") },
        { kind: FacetKind.Tags, label: qsTr("Tag"), icon: "tag", find: qsTr("Find a tag") }
    ]
    function kindInfo(k) { return kinds.find(x => x.kind === k) || kinds[0] }
    function commit(changes) {
        for (const key in changes)
            sheet[key] = changes[key]
        if (apply)
            apply(changes)
    }
    readonly property bool anyFilter: facetKind >= 0 || sourceFilter !== -1 || includeMissing !== missingByDefault

    title: browsing >= 0 ? kindInfo(browsing).label : qsTr("Filter books")
    preferredHeight: browsing >= 0 && parent ? parent.height * 0.8 : -1

    FacetModel {
        id: facets
        kind: sheet.browsing >= 0 ? sheet.browsing : FacetKind.Authors
        filterText: facetSearch.text
    }

    // ---- overview ----
    UiText {
        visible: sheet.browsing < 0
        width: sheet.innerWidth
        text: qsTr("Books on")
        role: "titleSmall"
    }
    SegmentedControl {
        visible: sheet.browsing < 0
        width: sheet.innerWidth
        accessibleName: qsTr("Books on")
        options: [
            { value: -1, label: qsTr("Everywhere") },
            { value: 0, label: qsTr("Your folders") },
            { value: 1, label: qsTr("Downloads") }
        ]
        currentValue: sheet.sourceFilter
        onActivated: (value) => sheet.commit({ sourceFilter: value })
    }
    Switch {
        visible: sheet.browsing < 0
        width: sheet.innerWidth
        text: qsTr("Include books whose files are missing")
        checked: sheet.includeMissing
        onToggled: {
            sheet.commit({ includeMissing: checked })
            checked = Qt.binding(() => sheet.includeMissing)
        }
    }
    UiText {
        visible: sheet.browsing < 0
        width: sheet.innerWidth
        text: qsTr("Browse by")
        role: "titleSmall"
    }
    Column {
        visible: sheet.browsing < 0
        width: sheet.innerWidth
        Repeater {
            model: sheet.kinds
            delegate: ListRow {
                required property var modelData
                width: parent.width
                iconName: modelData.icon
                text: modelData.label
                valueText: sheet.facetKind === modelData.kind ? sheet.facetValue : ""
                highlighted: sheet.facetKind === modelData.kind
                chevron: true
                onClicked: sheet.browsing = modelData.kind
            }
        }
    }
    Button {
        visible: sheet.browsing < 0 && sheet.anyFilter
        kind: "text"
        iconName: "undo"
        text: qsTr("Clear filters")
        onClicked: {
            sheet.commit({ facetKind: -1, facetValue: "", sourceFilter: -1, includeMissing: sheet.missingByDefault })
            sheet.close()
        }
    }

    // ---- picking a value ----
    Button {
        visible: sheet.browsing >= 0
        kind: "text"
        iconName: "back"
        text: qsTr("All filters")
        onClicked: { facetSearch.clear(); sheet.browsing = -1 }
    }
    SearchField {
        id: facetSearch
        visible: sheet.browsing >= 0
        width: sheet.innerWidth
        placeholderText: sheet.browsing >= 0 ? sheet.kindInfo(sheet.browsing).find : ""
    }
    ListView {
        visible: sheet.browsing >= 0
        width: sheet.innerWidth
        height: Math.max(160, sheet.bodyHeight - 2 * Theme.touchTarget - 3 * Theme.spaceL)
        clip: true
        model: facets
        boundsBehavior: Flickable.StopAtBounds
        Accessible.role: Accessible.List
        T.ScrollBar.vertical: ScrollBar {}
        delegate: ListRow {
            required property string name
            required property int bookCount
            width: ListView.view.width
            text: name
            valueText: String(bookCount)
            highlighted: sheet.facetKind === sheet.browsing && sheet.facetValue === name
            onClicked: {
                sheet.commit({ facetKind: sheet.browsing, facetValue: name })
                sheet.close()
            }
        }
    }
}
