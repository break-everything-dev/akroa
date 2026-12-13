// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.MockSupport
import "SampleData.js" as SampleData

// Mock of the Library singleton. Members starting with "_" are mock
// internals shared with the other mock types; the UI never uses them.
QtObject {
    id: library

    readonly property int bookCount: _count
    readonly property bool isEmpty: _count === 0
    property bool scanning: false
    property real scanProgress: -1
    property string scanStatusText: ""
    property bool missingPromptPending: false
    property var lastScanSummary: ({ newCount: 0, updatedCount: 0, relocatedCount: 0, missingCount: 0, failedCount: 0, failures: [] })
    signal scanFailed(var summary)
    readonly property var roots: MockListModel {}
    readonly property var continueListening: MockListModel {}
    readonly property var recentlyAdded: MockListModel {}
    readonly property var recentlyFinished: MockListModel {}
    readonly property var missingBooks: MockListModel {}

    function addRoot(location) {
        roots._append({ rootId: roots.count + 1, url: String(location), displayName: "Audiobooks",
                       bookCount: 0, lastScanAt: new Date(), isDownloads: false, reachable: true })
        if (_books.length === 0)
            _pending = SampleData.books(_coverBase)
        rescan()
    }
    function removeRoot(rootId) {
        for (let i = 0; i < roots.count; ++i) {
            if (roots._get(i).rootId === rootId) {
                roots._remove(i)
                break
            }
        }
        _books.forEach(b => { if (b.rootId === rootId) b.removed = true })
        _refresh()
    }
    function rescanRoot(rootId) { rescan() }
    function rescan() {
        scanning = true
        scanProgress = -1
        _scanSteps = 0
        _countBefore = _books.length
        scanStatusText = qsTr("Looking for books…")
        _scanTimer.start()
    }
    function cancelScan() {
        _scanTimer.stop()
        scanning = false
        scanStatusText = ""
    }
    function resolveMissing(bookIds, keepHistory) {
        const ids = bookIds && bookIds.length ? bookIds : _books.filter(b => !b.available && !b.removed).map(b => b.id)
        if (!keepHistory)
            _books.forEach(b => { if (ids.indexOf(b.id) >= 0) b.removed = true })
        missingPromptPending = false
        App._post(NoticeKind.Success, keepHistory ? qsTr("Kept the listening history of %1 book%2.").arg(ids.length).arg(ids.length === 1 ? "" : "s")
                                                  : qsTr("Deleted the listening history of %1 book%2.").arg(ids.length).arg(ids.length === 1 ? "" : "s"), "", null)
        _refresh()
    }
    function markFinished(bookId) {
        const b = _book(bookId)
        if (!b) return
        const before = { status: b.status, position: b.positionMs }
        b.status = ReadingStatus.Finished
        b.timesFinished += 1
        _refresh()
        App._post(NoticeKind.Success, qsTr("Marked “%1” as finished.").arg(b.title), qsTr("Undo"), function () {
            b.status = before.status; b.timesFinished -= 1; library._refresh()
        })
    }
    function markUnfinished(bookId) {
        const b = _book(bookId)
        if (!b) return
        b.status = b.positionMs > 0 && b.positionMs < b.durationMs ? ReadingStatus.InProgress : ReadingStatus.NotStarted
        if (b.positionMs >= b.durationMs) b.positionMs = 0
        _refresh()
    }
    function restart(bookId) {
        const b = _book(bookId)
        if (!b) return
        const before = { status: b.status, position: b.positionMs }
        b.positionMs = 0
        b.status = ReadingStatus.InProgress
        b.lastPlayedAt = new Date()
        if (Player.bookId === bookId)
            Player._reload()
        _refresh()
        App._post(NoticeKind.Info, qsTr("“%1” starts from the beginning.").arg(b.title), qsTr("Undo"), function () {
            b.status = before.status; b.positionMs = before.position
            if (Player.bookId === bookId) Player._reload()
            library._refresh()
        })
    }
    function removeBook(bookId, deleteHistory) {
        const b = _book(bookId)
        if (!b) return
        b.removed = true
        _refresh()
        App._post(NoticeKind.Info, qsTr("Removed “%1” from your library. Its files are untouched.").arg(b.title), qsTr("Undo"), function () {
            b.removed = false; library._refresh()
        })
    }
    function setCover(bookId, imageUrl) {
        const b = _book(bookId)
        if (b) { b.coverUrl = String(imageUrl); b.coverChosen = true; _refresh() }
    }
    function resetCover(bookId) {
        const b = _book(bookId)
        if (b) { b.coverUrl = b.originalCoverUrl; b.coverChosen = false; _refresh() }
    }
    function updateBook(bookId, changes) {
        const b = _book(bookId)
        if (!b) return
        for (const k in changes) {
            const v = changes[k]
            if (k === "authors" || k === "narrators") b[k] = v.join(", ")
            else b[k] = v
        }
        _refresh()
    }
    function addTag(bookId, kind, name) {
        const b = _book(bookId)
        if (b) { b.tags.push({ tagId: Date.now() % 100000, kind: kind, name: name }); _refresh() }
    }
    function removeTag(bookId, tagId) {
        const b = _book(bookId)
        if (b) { b.tags = b.tags.filter(t => t.tagId !== tagId); _refresh() }
    }

    // ---- mock internals ----
    property var _books: []
    property var _pending: []
    property int revision: 0
    property int _count: 0
    property int _scanSteps: 0
    property int _countBefore: 0
    property var _offlineRoots: []
    readonly property string _coverBase: Qt.resolvedUrl("covers/")

    readonly property Timer _scanTimer: Timer {
        interval: 450
        repeat: true
        onTriggered: library._scanStep()
    }
    readonly property Connections _scenario: Connections {
        target: MockScenario
        function onNameChanged() { library._load() }
    }

    function _load() {
        const s = MockScenario.name
        _scanTimer.stop()
        scanning = false
        _pending = []
        _books = s === "empty" ? [] : SampleData.books(_coverBase)
        _offlineRoots = s === "problems" ? [2] : []
        roots._clear()
        if (s !== "empty") {
            roots._append({ rootId: 1, url: "file:///home/listener/Audiobooks", displayName: "Audiobooks",
                            bookCount: _books.filter(b => b.rootId === 1).length, lastScanAt: new Date(Date.now() - 3600000),
                            isDownloads: false, reachable: true, offline: false })
            roots._append({ rootId: 2, url: "file:///media/listener/Archive%20drive", displayName: "Archive drive",
                            bookCount: _books.filter(b => b.rootId === 2).length, lastScanAt: new Date(Date.now() - 5 * 86400000),
                            isDownloads: false, reachable: _offlineRoots.length === 0, offline: _offlineRoots.length > 0 })
            roots._append({ rootId: 3, url: "file:///home/listener/.local/share/Dogear/downloads", displayName: "Downloads",
                            bookCount: 2, lastScanAt: new Date(), isDownloads: true, reachable: true, offline: false })
        }
        missingPromptPending = s === "missing" || s === "problems"
        _refresh()
        if (s === "problems")
            _failTimer.start()
    }
    function _scanStep() {
        _scanSteps += 1
        if (_pending.length > 0) {
            const batch = _pending.splice(0, 4)
            _books = _books.concat(batch)
            scanStatusText = qsTr("Found %1 books so far").arg(_books.length)
            _refresh()
            return
        }
        if (_scanSteps < 6) {
            scanProgress = _scanSteps / 6
            scanStatusText = qsTr("Checking %1 of %2 books…").arg(Math.round(_books.length * _scanSteps / 6)).arg(_books.length)
            return
        }
        _scanTimer.stop()
        scanning = false
        scanProgress = -1
        scanStatusText = ""
        // Routine "nothing changed" results raise no notice (QA-9).
        const found = _books.length - _countBefore
        lastScanSummary = { newCount: Math.max(0, found), updatedCount: 0, relocatedCount: 0, missingCount: 0, failedCount: 0, failures: [] }
        if (found > 0)
            App._post(NoticeKind.Success, qsTr("Found %1 new books.").arg(found), "", null)
    }
    readonly property Timer _failTimer: Timer {
        interval: 300
        onTriggered: {
            library.lastScanSummary = { newCount: 0, updatedCount: 2, relocatedCount: 0, missingCount: 2, failedCount: 2,
                failures: [{ name: "corrupt.zip", reason: qsTr("The archive is damaged and can’t be read.") },
                           { name: "Dracula (disc 2)", reason: qsTr("The folder has no audio Dogear can play.") }] }
            library.scanFailed(library.lastScanSummary)
        }
    }
    function _book(bookId) {
        for (let i = 0; i < _books.length; ++i) {
            if (_books[i].id === bookId)
                return _books[i]
        }
        return null
    }
    function _roles(b) {
        return {
            bookId: b.id, title: b.title, subtitle: b.subtitle, authors: b.authors,
            narrators: b.narrators, seriesName: b.seriesName, seriesSequence: b.seriesSequence,
            coverUrl: b.coverUrl, durationMs: b.durationMs, positionMs: b.positionMs,
            progress: b.durationMs > 0 ? b.positionMs / b.durationMs : 0,
            readingStatus: b.status, available: b.available, sourceKind: b.sourceKind,
            isDownload: b.isDownload, addedAt: b.addedAt, lastPlayedAt: b.lastPlayedAt,
            remainingMs: Math.max(0, b.durationMs - b.positionMs) / (b.speed || 1),
            offline: _offlineRoots.indexOf(b.rootId) >= 0, formatText: b.formatText, locationHint: b.locationHint
        }
    }
    function _fill(model, list) {
        model._setRows(list.map(_roles))
    }
    function _fold(s) {
        return String(s).normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase()
    }
    // Filter and sort for BookListModel. opts mirrors BookListModel's inputs.
    function _query(opts) {
        const needle = _fold(opts.filterText || "").trim()
        let list = _books.filter(function (b) {
            if (b.removed) return false
            if (opts.missingOnly && b.available) return false
            if (!opts.includeMissing && !b.available) return false
            if (opts.readingStatusFilter >= 0 && b.status !== opts.readingStatusFilter) return false
            if (opts.seriesId > 0 && b.seriesId !== opts.seriesId) return false
            if (opts.personId > 0 && b.authorIds.indexOf(opts.personId) < 0 && b.narratorIds.indexOf(opts.personId) < 0) return false
            if (opts.sourceFilter === 0 && b.isDownload) return false
            if (opts.sourceFilter === 1 && !b.isDownload) return false
            if (opts.facetKind >= 0 && opts.facetValue !== "" && _facetValues(b, opts.facetKind).indexOf(opts.facetValue) < 0) return false
            if (needle === "") return true
            return _fold([b.title, b.subtitle, b.authors, b.narrators, b.seriesName].join(" ")).indexOf(needle) >= 0
        })
        const key = {
            [BookSort.Title]: b => _fold(b.title).replace(/^(the|a|an) /, ""),
            [BookSort.Author]: b => _fold(b.authors.split(" ").pop() + " " + b.title),
            [BookSort.DateAdded]: b => b.addedAt.getTime(),
            [BookSort.LastPlayed]: b => b.lastPlayedAt.getTime(),
            [BookSort.Duration]: b => b.durationMs,
            [BookSort.Progress]: b => b.durationMs > 0 ? b.positionMs / b.durationMs : 0,
            [BookSort.Series]: b => (b.seriesName ? _fold(b.seriesName) : "~") + String(b.seriesSequence).padStart(4, "0")
        }[opts.sort] || (b => b.id)
        list.sort(function (a, b) {
            const ka = key(a), kb = key(b)
            const c = ka < kb ? -1 : ka > kb ? 1 : a.id - b.id
            return opts.descending ? -c : c
        })
        return list.map(_roles)
    }
    function _facetValues(b, kind) {
        switch (kind) {
        case FacetKind.Authors: return b.authors.split(", ")
        case FacetKind.Narrators: return b.narrators ? b.narrators.split(", ") : []
        case FacetKind.Series: return b.seriesName ? [b.seriesName] : []
        case FacetKind.Genres: return b.genres
        case FacetKind.Languages: return [b.language]
        case FacetKind.Tags: return b.tags.map(t => t.name)
        }
        return []
    }
    function _savePosition(bookId, positionMs) {
        const b = _book(bookId)
        if (!b) return
        b.positionMs = positionMs
        if (b.status === ReadingStatus.NotStarted && positionMs > 10000)
            b.status = ReadingStatus.InProgress
        _refresh()
    }
    function _markPlayed(bookId) {
        const b = _book(bookId)
        if (!b) return
        b.lastPlayedAt = new Date()
        if (b.status === ReadingStatus.Finished) {
            b.positionMs = 0
            b.status = ReadingStatus.InProgress
        }
        _refresh()
    }
    function _finish(bookId) {
        const b = _book(bookId)
        if (!b) return
        b.positionMs = b.durationMs
        b.status = ReadingStatus.Finished
        b.timesFinished += 1
        _refresh()
    }
    function _next(b) {
        if (!b || !b.seriesId) return null
        let best = null
        _books.forEach(function (o) {
            if (o.seriesId === b.seriesId && !o.removed && o.seriesSequence > b.seriesSequence
                    && (!best || o.seriesSequence < best.seriesSequence))
                best = o
        })
        return best
    }
    function _refresh() {
        const live = _books.filter(b => !b.removed)
        _count = live.length
        _fill(continueListening, live.filter(b => b.status === ReadingStatus.InProgress && b.available)
              .sort((a, b) => b.lastPlayedAt - a.lastPlayedAt))
        _fill(recentlyAdded, live.slice().sort((a, b) => b.addedAt - a.addedAt).slice(0, 12))
        _fill(recentlyFinished, live.filter(b => b.status === ReadingStatus.Finished)
              .sort((a, b) => b.lastPlayedAt - a.lastPlayedAt))
        _fill(missingBooks, live.filter(b => !b.available))
        revision += 1
    }

    Component.onCompleted: _load()
}
