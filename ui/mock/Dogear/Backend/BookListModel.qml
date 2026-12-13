// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport

// Mock of BookListModel: a filtered, sorted list of local books.
MockListModel {
    id: model

    property string filterText: ""
    property int readingStatusFilter: -1
    property int sort: BookSort.LastPlayed
    property bool descending: true
    property int personId: 0
    property int seriesId: 0
    property int tagId: 0
    property int facetKind: -1
    property string facetValue: ""
    property bool includeMissing: true
    property bool missingOnly: false
    property int sourceFilter: -1
    property int status: LoadStatus.Idle

    onFilterTextChanged: _schedule()
    onReadingStatusFilterChanged: _schedule()
    onSortChanged: _schedule()
    onDescendingChanged: _schedule()
    onPersonIdChanged: _schedule()
    onSeriesIdChanged: _schedule()
    onIncludeMissingChanged: _schedule()
    onMissingOnlyChanged: _schedule()
    onSourceFilterChanged: _schedule()
    onFacetKindChanged: _schedule()
    onFacetValueChanged: _schedule()

    property bool _queued: false
    function _schedule() {
        if (_queued) return
        _queued = true
        Qt.callLater(_rebuild)
    }
    function _rebuild() {
        _queued = false
        const rows = Library._query({
            filterText: filterText, readingStatusFilter: readingStatusFilter, sort: sort,
            descending: descending, personId: personId, seriesId: seriesId,
            includeMissing: includeMissing, missingOnly: missingOnly, sourceFilter: sourceFilter,
            facetKind: facetKind, facetValue: facetValue
        })
        _setRows(rows)
        status = rows.length > 0 ? LoadStatus.Ready : LoadStatus.Empty
    }

    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { model._schedule() }
    }

    Component.onCompleted: _rebuild()
}
