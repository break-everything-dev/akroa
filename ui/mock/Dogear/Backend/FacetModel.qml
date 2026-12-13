// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport

// Mock of FacetModel (authors, narrators, series, genres …).
MockListModel {
    id: model

    property int kind: FacetKind.Authors
    property string filterText: ""

    onKindChanged: _rebuild()
    onFilterTextChanged: _rebuild()

    function _rebuild() {
        _clear()
        const counts = {}
        const covers = {}
        Library._books.filter(b => !b.removed).forEach(function (b) {
            let names = []
            if (kind === FacetKind.Authors) names = b.authors.split(", ")
            else if (kind === FacetKind.Narrators) names = b.narrators ? b.narrators.split(", ") : []
            else if (kind === FacetKind.Series) names = b.seriesName ? [b.seriesName] : []
            else if (kind === FacetKind.Genres) names = b.genres
            else if (kind === FacetKind.Languages) names = [b.language]
            else if (kind === FacetKind.Tags) names = b.tags.map(t => t.name)
            names.forEach(function (n) {
                counts[n] = (counts[n] || 0) + 1
                if (!covers[n] && b.coverUrl) covers[n] = b.coverUrl
            })
        })
        const needle = filterText.toLowerCase()
        Object.keys(counts).sort().forEach(function (n, i) {
            if (needle === "" || n.toLowerCase().indexOf(needle) >= 0)
                _append({ facetId: i + 1, name: n, bookCount: counts[n], coverUrl: covers[n] || "" })
        })
    }

    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { model._rebuild() }
    }

    Component.onCompleted: _rebuild()
}
