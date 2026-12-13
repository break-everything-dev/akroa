// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport

// Mock of CatalogSearch: LibriVox-style matching, with a short simulated
// network delay (status Loading, then Ready or Empty; Error when offline).
MockListModel {
    id: model

    property string providerId: ""
    property string query: ""
    property string genre: ""
    property string author: ""
    property string language: ""
    property int status: LoadStatus.Idle
    property string errorText: ""
    readonly property bool canFetchMore: false

    function fetchMore() {}
    function refresh() { _schedule() }

    onQueryChanged: _schedule()
    onGenreChanged: _schedule()
    onAuthorChanged: _schedule()
    onLanguageChanged: _schedule()

    readonly property Timer _delay: Timer {
        interval: 250
        onTriggered: model._run()
    }
    function _schedule() {
        if (query.trim() === "" && genre === "" && author === "") {
            _clear()
            status = LoadStatus.Idle
            return
        }
        status = LoadStatus.Loading
        _delay.restart()
    }
    function _run() {
        if (!Catalog.online) {
            _clear()
            errorText = qsTr("Dogear can’t reach LibriVox right now. Your own books still play.")
            status = LoadStatus.Error
            return
        }
        let rows = Catalog._select("search", "", query, language)
        if (genre !== "") rows = rows.filter(r => Catalog._entry(r.bookKey).genres.indexOf(genre) >= 0)
        if (author !== "") rows = rows.filter(r => r.authors.indexOf(author) >= 0)
        _setRows(rows)
        errorText = ""
        status = rows.length > 0 ? LoadStatus.Ready : LoadStatus.Empty
    }
}
