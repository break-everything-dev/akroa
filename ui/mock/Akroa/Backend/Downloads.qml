// SPDX-License-Identifier: MIT
pragma Singleton
import QtQuick
import Akroa.MockSupport

// Mock of the Downloads singleton. A timer advances active downloads.
// --metered simulates mobile data.
QtObject {
    id: downloads

    readonly property var items: MockListModel {}
    readonly property int activeCount: _active
    readonly property real usedBytes: _used
    readonly property real budgetBytes: Number(_budget.value) * 1073741824
    property bool metered: MockScenario.argument("--metered", "no") !== "no"

    signal exportFinished(string downloadId, bool ok, string message)

    function pause(id) { _update(id, { state: DownloadState.Paused, bytesPerSecond: 0, statusText: qsTr("Paused") }) }
    function resume(id) {
        const d = _find(id)
        if (d) _update(id, _wifiBlocked(false) ? _waiting() : { state: DownloadState.Downloading, statusText: "", errorText: "" })
    }
    function cancel(id) { _drop(id) }
    function retry(id) { resume(id) }
    function pauseAll() { _list.forEach(d => { if (d.state === DownloadState.Downloading || d.state === DownloadState.Queued) pause(d.downloadId) }) }
    function resumeAll() { _list.forEach(d => { if (d.state === DownloadState.Paused || d.state === DownloadState.Failed) resume(d.downloadId) }) }
    function remove(id) {
        const d = _find(id)
        if (!d) return
        _drop(id)
        App._post(NoticeKind.Info, qsTr("Removed the download of “%1”. Your listening history is kept.").arg(d.title), "", null)
    }
    function exportTo(id, folderUrl) {
        const d = _find(id)
        Qt.callLater(function () {
            const ok = !!d && d.state === DownloadState.Completed
            const message = ok ? qsTr("Exported “%1”. The copy is identical to LibriVox's file.").arg(d.title)
                               : qsTr("Only finished downloads can be exported.")
            downloads.exportFinished(id, ok, message)
            App._post(ok ? NoticeKind.Success : NoticeKind.Error, message, "", null)
        })
    }

    // ---- mock internals ----
    property var _list: []
    property int revision: 0
    property int _active: 0
    property real _used: 0
    property int _nextId: 10
    readonly property Setting _budget: Setting { key: "downloads/storageBudgetGb" }
    readonly property Setting _wifiOnly: Setting { key: "downloads/wifiOnly" }
    readonly property Timer _tick: Timer {
        interval: 500
        repeat: true
        running: downloads._active > 0
        onTriggered: downloads._advance()
    }

    function _waiting() { return { state: DownloadState.Queued, bytesPerSecond: 0, statusText: qsTr("Waiting for Wi-Fi") } }
    function _wifiBlocked(allowMetered) { return metered && _wifiOnly.value === true && !allowMetered }
    function _find(id) { return _list.find(d => d.downloadId === id) || null }
    function _itemFor(providerId, bookKey) { return _list.find(d => d.providerId === providerId && d.bookKey === bookKey) || null }
    function _update(id, changes) {
        const d = _find(id)
        if (!d) return
        Object.assign(d, changes)
        _publish()
    }
    function _drop(id) {
        _list = _list.filter(d => d.downloadId !== id)
        _publish()
    }
    function _publish() {
        _active = _list.filter(d => d.state === DownloadState.Downloading).length
        _used = _list.reduce((sum, d) => sum + d.receivedBytes, 0)
        items._setRows(_list.map(d => Object.assign({}, d)))
        revision += 1
    }
    function _start(providerId, bookKey, allowMetered) {
        if (_itemFor(providerId, bookKey)) return
        const e = Catalog._entry(bookKey)
        if (!e) return
        const d = Object.assign({ downloadId: "mock-" + _nextId++, providerId: providerId, bookKey: bookKey, bookId: 0,
                                  title: e.title, authors: e.authors.map(a => a.name).join(", "), coverUrl: e.coverUrl,
                                  receivedBytes: 0, totalBytes: e.sizeBytes > 0 ? e.sizeBytes : 1.6 * 1073741824, progress: 0, bytesPerSecond: 0, errorText: "" },
                                _wifiBlocked(allowMetered) ? _waiting() : { state: DownloadState.Downloading, statusText: "" })
        _list = _list.concat([d])
        _publish()
        App._post(NoticeKind.Info, d.state === DownloadState.Queued ? qsTr("“%1” will download on Wi-Fi.").arg(d.title)
                                                                    : qsTr("Downloading “%1”.").arg(d.title), "", null)
    }
    function _advance() {
        _list.forEach(function (d) {
            if (d.state !== DownloadState.Downloading) return
            d.bytesPerSecond = 2.4 * 1048576
            d.receivedBytes = Math.min(d.totalBytes, d.receivedBytes + d.bytesPerSecond * 0.5)
            d.progress = d.receivedBytes / d.totalBytes
            if (d.progress >= 1) {
                d.state = DownloadState.Completed
                d.bytesPerSecond = 0
                d.statusText = qsTr("Ready to play offline")
            }
        })
        _publish()
    }
    function _load() {
        const gb = 1073741824, mb = 1048576
        const base = { providerId: "librivox", bookId: 0, coverUrl: "", bytesPerSecond: 0, errorText: "", statusText: "" }
        _list = MockScenario.name === "empty" ? [] : [
            Object.assign({}, base, { downloadId: "mock-1", bookKey: "return-of-sherlock-holmes", title: "The Return of Sherlock Holmes", authors: "Arthur Conan Doyle",
                                      state: DownloadState.Downloading, receivedBytes: 144 * mb, totalBytes: 412 * mb, progress: 0.35, bytesPerSecond: 2.4 * mb }),
            Object.assign({}, base, { downloadId: "mock-2", bookKey: "treasure-island", title: "Treasure Island", authors: "Robert Louis Stevenson",
                                      state: DownloadState.Queued, receivedBytes: 0, totalBytes: 194 * mb, progress: 0, statusText: qsTr("Waiting for Wi-Fi") }),
            Object.assign({}, base, { downloadId: "mock-3", bookKey: "jane-eyre", title: "Jane Eyre", authors: "Charlotte Brontë",
                                      state: DownloadState.Paused, receivedBytes: 327 * mb, totalBytes: 527 * mb, progress: 0.62, statusText: qsTr("Paused") }),
            Object.assign({}, base, { downloadId: "mock-4", bookKey: "invisible-man", title: "The Invisible Man", authors: "H. G. Wells",
                                      state: DownloadState.Failed, receivedBytes: 61 * mb, totalBytes: 139 * mb, progress: 0.44,
                                      errorText: qsTr("The connection was lost. Retry continues where it stopped.") }),
            Object.assign({}, base, { downloadId: "mock-5", bookKey: "marvelous-land-of-oz", bookId: 16, title: "The Marvelous Land of Oz", authors: "L. Frank Baum",
                                      coverUrl: Qt.resolvedUrl("covers/marvelous-land-of-oz.jpg"), state: DownloadState.Completed,
                                      receivedBytes: 131 * mb, totalBytes: 131 * mb, progress: 1, statusText: qsTr("In your library") }),
            Object.assign({}, base, { downloadId: "mock-6", bookKey: "twenty-thousand-leagues", bookId: 20, title: "Twenty Thousand Leagues Under the Seas", authors: "Jules Verne",
                                      coverUrl: Qt.resolvedUrl("covers/twenty-thousand-leagues.jpg"), state: DownloadState.Completed,
                                      receivedBytes: 0.4 * gb, totalBytes: 0.4 * gb, progress: 1, statusText: qsTr("In your library") })
        ]
        _publish()
    }

    readonly property Connections _scenario: Connections {
        target: MockScenario
        function onNameChanged() { downloads._load() }
    }
    Component.onCompleted: _load()
}
