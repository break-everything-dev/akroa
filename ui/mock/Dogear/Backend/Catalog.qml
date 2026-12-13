// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.MockSupport
import "CatalogData.js" as CatalogData

// Mock of the Catalog singleton (LibriVox and Internet Archive providers).
// --offline starts it offline.
QtObject {
    id: catalog

    readonly property var providers: MockListModel {}
    property bool online: MockScenario.argument("--offline", "no") === "no"

    // ---- mock internals ----
    property var _entries: CatalogData.entries(Qt.resolvedUrl("covers/"))
    property int revision: 0

    function _entry(key) {
        for (let i = 0; i < _entries.length; ++i) {
            if (_entries[i].key === key)
                return _entries[i]
        }
        return null
    }
    function _libraryBookId(e) {
        const books = Library._books
        for (let i = 0; i < books.length; ++i) {
            if (!books[i].removed && CatalogData.fold(books[i].title) === CatalogData.fold(e.title))
                return books[i].id
        }
        return 0
    }
    function _roles(e) {
        const d = Downloads._itemFor("librivox", e.key)
        return {
            providerId: "librivox", bookKey: e.key, title: e.title,
            authors: e.authors.map(a => a.name).join(", "), coverUrl: e.coverUrl,
            durationMs: e.durationMs, language: e.language, year: e.year, summary: e.summary,
            inLibrary: _libraryBookId(e) > 0, downloadState: d ? d.state : DownloadState.None,
            downloadProgress: d ? d.progress : 0, reasonText: ""
        }
    }
    // Entries for a browse/search request, as role objects.
    // language: "" = the device languages (English in the mock), "*" = any.
    function _select(kind, value, query, language) {
        const lang = language === undefined || language === "" ? "English" : language
        let list = _entries.filter(e => lang === "*" || e.language === lang)
        if (kind === "search")
            list = list.filter(e => CatalogData.matches(e, query))
        else if (kind === "genre")
            list = list.filter(e => e.genres.indexOf(value) >= 0)
        else if (kind === "author")
            list = list.filter(e => e.authors.some(a => a.name === value))
        else if (kind === "language")
            list = list.filter(e => e.language === value)
        if (kind === "newest")
            list.sort((a, b) => b.addedAt - a.addedAt)
        else if (kind === "popular")
            list.sort((a, b) => a.popularity - b.popularity)
        return list.map(_roles)
    }

    readonly property Connections _changes: Connections {
        target: Downloads
        function onRevisionChanged() { catalog.revision += 1 }
    }

    Component.onCompleted: {
        providers._append({ providerId: "librivox", name: "LibriVox",
                            summary: qsTr("Free public-domain audiobooks read by volunteers."),
                            homepageUrl: "https://librivox.org", canSearch: true, canStream: true, canDownload: true,
                            searchHint: qsTr("LibriVox finds titles by their first words and authors by surname.") })
        providers._append({ providerId: "internetarchive", name: "Internet Archive",
                            summary: qsTr("Public-domain recordings kept by the Internet Archive."),
                            homepageUrl: "https://archive.org", canSearch: true, canStream: true, canDownload: true,
                            searchHint: qsTr("Searches titles, authors and descriptions.") })
    }
}
