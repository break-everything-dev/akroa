// SPDX-License-Identifier: MIT
import QtQuick
import Akroa.MockSupport

// Mock of CatalogBookDetails: everything about a catalogue book, available
// without downloading it (OB-22).
QtObject {
    id: details

    property string providerId: "librivox"
    property string bookKey: ""

    property string title
    readonly property var authorsModel: MockListModel {}
    property var readers: []
    property string description
    property string language
    property int year
    property real durationMs
    property real sizeBytes
    property var genres: []
    property string audioHost: ""
    property url coverUrl
    readonly property var sections: MockListModel {}
    readonly property var links: MockListModel {}
    property bool inLibrary: false
    property int libraryBookId: 0
    property int downloadState: DownloadState.None
    property real downloadProgress: 0
    property int status: LoadStatus.Idle
    property string errorText: ""

    function retry() { _fill() }
    function stream(sectionIndex) { Player.playCatalogBook(providerId, bookKey, sectionIndex) }
    function download(allowMetered) { Downloads._start(providerId, bookKey, allowMetered === true) }
    function cancelDownload() {
        const d = Downloads._itemFor(providerId, bookKey)
        if (d) Downloads.cancel(d.downloadId)
    }

    onBookKeyChanged: _fill()
    readonly property Connections _catalog: Connections {
        target: Catalog
        // The page that owns this object may already be going away.
        function onRevisionChanged() { if (typeof details._refreshState === "function") details._refreshState() }
    }

    function _refreshState() {
        const e = Catalog._entry(bookKey)
        if (!e) return
        const r = Catalog._roles(e)
        libraryBookId = Catalog._libraryBookId(e)
        inLibrary = libraryBookId > 0
        downloadState = r.downloadState
        downloadProgress = r.downloadProgress
    }
    function _fill() {
        if (!Catalog.online) {
            status = LoadStatus.Error
            errorText = qsTr("Akroa can’t reach LibriVox right now. Check your connection and try again.")
            return
        }
        const e = Catalog._entry(bookKey)
        if (!e) {
            status = bookKey !== "" ? LoadStatus.Error : LoadStatus.Idle
            errorText = bookKey !== "" ? qsTr("This book is no longer in the catalogue.") : ""
            return
        }
        title = e.title
        authorsModel._setRows(e.authors.map(a => ({ name: a.name, authorKey: a.authorKey, links: a.links, personId: a.personId })))
        readers = e.readers
        description = e.summary
        language = e.language
        year = e.year
        durationMs = e.durationMs
        sizeBytes = e.sizeBytes
        genres = e.genres
        audioHost = "www.archive.org"
        coverUrl = e.coverUrl
        sections._setRows(e.sections)
        links._setRows(e.links)
        _refreshState()
        status = LoadStatus.Ready
    }
}
