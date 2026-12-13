// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.MockSupport

// Mock of the Player singleton. A 250 ms timer advances the position at the
// chosen speed; the sleep timer counts down in playing time. Nothing plays
// by itself: the last book is loaded paused (LR-RES-4).
QtObject {
    id: player

    property bool hasBook: false
    property int bookId: 0
    property string providerId: ""
    property string bookKey: ""
    property bool isStream: false
    property string title: ""
    property string authors: ""
    property string narrators: ""
    property url coverUrl: ""
    property bool playing: false
    property bool buffering: false
    property bool loading: false
    property string errorText: ""
    property bool errorCanSkip: false
    property real positionMs: 0
    property real durationMs: 0
    readonly property real progress: durationMs > 0 ? positionMs / durationMs : 0
    readonly property real remainingMs: Math.max(0, durationMs - positionMs) / (_timeLeftAtSpeed.value === false ? 1 : speed)
    property int chapterCount: 0
    property int chapterIndex: -1
    property string chapterTitle: ""
    readonly property real chapterPositionMs: positionMs - _chapterStart
    property real chapterDurationMs: 0
    readonly property var chapters: MockListModel {}
    readonly property var bookmarks: MockListModel {}
    property real speed: 1.0
    readonly property real minSpeed: 0.5
    readonly property real maxSpeed: 4.0
    readonly property bool pitchCorrected: MockScenario.argument("--pitch-correction=", "on") !== "off"
    property real volume: 1.0
    readonly property real skipForwardMs: Number(_skipForward.value) * 1000
    readonly property real skipBackMs: Number(_skipBack.value) * 1000
    property int sleepMode: SleepMode.Off
    property real sleepRemainingMs: 0
    property real sleepDurationMs: 0
    property bool canUndoSeek: false
    property real undoSeekTargetMs: 0
    property var nextInSeries: ({ available: false })

    signal bookFinished(int bookId)
    signal sleepTimerFired()

    function playBook(id) {
        if (hasBook && bookId !== id)
            _save()
        if (bookId !== id || !hasBook) {
            Library._markPlayed(id)
            _load(id)
        }
        play()
    }
    function playCatalogBook(provider, key, sectionIndex) {
        const e = Catalog._entry(key)
        if (!e) return
        if (hasBook && !isStream) _save()
        bookId = 0; providerId = provider; bookKey = key; isStream = true
        title = e.title
        authors = e.authors.map(a => a.name).join(", ")
        narrators = e.readers.length > 3 ? qsTr("LibriVox volunteers") : e.readers.join(", ")
        coverUrl = e.coverUrl
        speed = 1
        errorText = ""
        let start = 0
        const rows = []
        _starts = []
        e.sections.forEach(function (s) {
            _starts.push(start)
            rows.push({ index: s.index, title: s.title, startMs: start, durationMs: s.durationMs, isCurrent: false, isPlayed: false })
            start += s.durationMs
        })
        chapters._setRows(rows)
        durationMs = start
        chapterCount = rows.length
        chapterIndex = -1
        positionMs = _starts[Math.max(0, Math.min(sectionIndex, _starts.length - 1))] || 0
        _updateChapter()
        bookmarks._clear()
        nextInSeries = { available: false }
        hasBook = true
        playing = true
    }
    function play() { if (hasBook) { playing = true; Library._markPlayed(bookId) } }
    function pause() { if (playing) { playing = false; _save() } }
    function toggle() { if (playing) pause(); else play() }
    function stop() { pause() }
    function seek(ms) { _jump(ms) }
    function skipForward() { _move(positionMs + skipForwardMs) }
    function skipBack() { _move(positionMs - skipBackMs) }
    function skipBy(deltaMs) { _move(positionMs + deltaMs) }
    function nextChapter() {
        if (chapterIndex + 1 < chapterCount)
            _jump(_starts[chapterIndex + 1])
    }
    function previousChapter() {
        if (chapterPositionMs > 3000 || chapterIndex <= 0)
            _jump(_chapterStart)
        else
            _jump(_starts[chapterIndex - 1])
    }
    function goToChapter(index) {
        if (index >= 0 && index < chapterCount)
            _jump(_starts[index])
    }
    function startSleepTimer(minutes) {
        sleepMode = SleepMode.Duration
        sleepDurationMs = minutes * 60000
        sleepRemainingMs = sleepDurationMs
        Settings.setValue("sleep/defaultMinutes", minutes)
        App._post(NoticeKind.Info, qsTr("Sleep timer set for %1 min.").arg(minutes), "", null)
    }
    function sleepAtEndOfChapter() {
        if (chapterCount < 2) return
        sleepMode = SleepMode.EndOfChapter
        sleepRemainingMs = (chapterDurationMs - chapterPositionMs) / speed
        sleepDurationMs = sleepRemainingMs
    }
    function extendSleepTimer(minutes) {
        if (sleepMode === SleepMode.EndOfChapter) {
            startSleepTimer(minutes)
            return
        }
        sleepRemainingMs += minutes * 60000
        sleepDurationMs += minutes * 60000
    }
    function cancelSleepTimer() {
        sleepMode = SleepMode.Off
        sleepRemainingMs = 0
        sleepDurationMs = 0
    }
    function undoSeek() {
        if (!canUndoSeek) return
        positionMs = undoSeekTargetMs
        canUndoSeek = false
        _save()
    }
    function addBookmark(note) {
        const b = Library._book(bookId)
        if (!b) return
        const mark = { bookmarkId: _nextBookmark++, positionMs: Math.round(positionMs), note: note,
                       createdAt: new Date(), chapterTitle: chapterTitle, isAutomatic: false }
        b.bookmarks.push(mark)
        bookmarks._append(mark)
        App._post(NoticeKind.Success, qsTr("Bookmark added at %1.").arg(_clock(positionMs)), "", null)
    }
    function updateBookmark(id, note) {
        const b = Library._book(bookId)
        if (!b) return
        b.bookmarks.forEach(m => { if (m.bookmarkId === id) m.note = note })
        _loadBookmarks(b)
    }
    function removeBookmark(id) {
        const b = Library._book(bookId)
        if (!b) return
        const removed = b.bookmarks.filter(m => m.bookmarkId === id)
        b.bookmarks = b.bookmarks.filter(m => m.bookmarkId !== id)
        _loadBookmarks(b)
        App._post(NoticeKind.Info, qsTr("Bookmark deleted."), qsTr("Undo"), function () {
            b.bookmarks = b.bookmarks.concat(removed).sort((x, y) => x.positionMs - y.positionMs)
            player._loadBookmarks(b)
        })
    }
    function goToBookmark(id) {
        for (let i = 0; i < bookmarks.count; ++i) {
            if (bookmarks._get(i).bookmarkId === id)
                _jump(bookmarks._get(i).positionMs)
        }
    }
    function skipFailedTrack() {
        errorText = ""
        errorCanSkip = false
        nextChapter()
    }
    function playNextInSeries() {
        if (nextInSeries.available)
            playBook(nextInSeries.bookId)
    }

    // ---- mock internals ----
    property var _starts: []
    property real _chapterStart: 0
    property int _nextBookmark: 100
    readonly property Setting _skipForward: Setting { key: "playback/skipForwardSeconds" }
    readonly property Setting _skipBack: Setting { key: "playback/skipBackSeconds" }
    readonly property Setting _timeLeftAtSpeed: Setting { key: "playback/timeLeftReflectsSpeed" }
    readonly property Timer _tick: Timer {
        interval: 250
        repeat: true
        running: player.playing
        onTriggered: player._advance(interval)
    }
    readonly property Timer _undoTimer: Timer {
        interval: 10000
        onTriggered: player.canUndoSeek = false
    }
    readonly property Connections _scenario: Connections {
        target: MockScenario
        function onNameChanged() { Qt.callLater(player._initial) }
    }

    onSpeedChanged: {
        const b = Library._book(bookId)
        if (b) b.speed = speed
        if (sleepMode === SleepMode.EndOfChapter)
            sleepRemainingMs = (chapterDurationMs - chapterPositionMs) / speed
    }
    onPositionMsChanged: _updateChapter()

    function _clock(ms) {
        const s = Math.floor(ms / 1000), h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60)
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : m) + ":" + String(s % 60).padStart(2, "0")
    }
    function _initial() {
        playing = false
        cancelSleepTimer()
        canUndoSeek = false
        const list = Library.continueListening
        if (list.count > 0) {
            _load(list._get(0).bookId)
            playing = MockScenario.argument("--playing", "no") !== "no"
            if (MockScenario.name === "problems") {
                errorText = qsTr("Chapter %1 (%2 - %3.mp3) could not be played. Your place is saved.")
                            .arg(chapterIndex + 1).arg(String(chapterIndex + 1).padStart(2, "0")).arg(chapterTitle)
                errorCanSkip = true
            }
        }
        else {
            hasBook = false
            bookId = 0
        }
    }
    function _load(id) {
        const b = Library._book(id)
        if (!b) return
        bookId = id
        isStream = false
        providerId = ""
        bookKey = ""
        title = b.title
        authors = b.authors
        narrators = b.narrators
        coverUrl = b.coverUrl
        durationMs = b.durationMs
        speed = b.speed || 1
        errorText = b.available ? "" : qsTr("The files of “%1” can’t be found. Your place is saved.").arg(b.title)
        errorCanSkip = false
        chapters._clear()
        _starts = b.chapters.map(c => c.startMs)
        chapterCount = b.chapters.length
        chapterIndex = -1
        for (let i = 0; i < b.chapters.length; ++i)
            chapters._append({ index: i, title: b.chapters[i].title, startMs: b.chapters[i].startMs,
                              durationMs: b.chapters[i].durationMs, isCurrent: false, isPlayed: false })
        positionMs = b.positionMs >= b.durationMs ? 0 : b.positionMs
        _updateChapter()
        _loadBookmarks(b)
        const n = Library._next(b)
        nextInSeries = n ? { available: true, bookId: n.id, providerId: "", bookKey: "", title: n.title,
                             coverUrl: n.coverUrl, sequence: n.seriesSequence, isLocal: true }
                         : { available: false }
        hasBook = true
    }
    function _reload() {
        const b = Library._book(bookId)
        if (b) positionMs = b.positionMs
    }
    function _loadBookmarks(b) {
        bookmarks._clear()
        b.bookmarks.forEach(m => bookmarks._append(m))
    }
    function _save() {
        if (hasBook)
            Library._savePosition(bookId, Math.round(positionMs))
    }
    function _move(ms) {
        positionMs = Math.max(0, Math.min(durationMs, ms))
    }
    function _jump(ms) {
        undoSeekTargetMs = positionMs
        canUndoSeek = true
        _undoTimer.restart()
        _move(ms)
        _save()
    }
    function _updateChapter() {
        let i = chapterCount - 1
        while (i > 0 && _starts[i] > positionMs) --i
        if (i === chapterIndex || i < 0) return
        if (chapterIndex >= 0 && chapterIndex < chapters.count)
            chapters._set(chapterIndex, "isCurrent", false)
        for (let k = 0; k < chapters.count; ++k)
            chapters._set(k, "isPlayed", k < i)
        chapterIndex = i
        chapters._set(i, "isCurrent", true)
        const c = chapters._get(i)
        chapterTitle = c.title
        chapterDurationMs = c.durationMs
        _chapterStart = c.startMs
    }
    function _advance(dt) {
        _move(positionMs + dt * speed)
        if (sleepMode === SleepMode.Duration) {
            sleepRemainingMs -= dt
            if (sleepRemainingMs <= 0) {
                cancelSleepTimer()
                pause()
                sleepTimerFired()
            }
        } else if (sleepMode === SleepMode.EndOfChapter) {
            sleepRemainingMs = Math.max(0, (chapterDurationMs - chapterPositionMs) / speed)
            if (sleepRemainingMs <= dt * speed) {
                cancelSleepTimer()
                pause()
                sleepTimerFired()
            }
        }
        if (positionMs >= durationMs) {
            playing = false
            cancelSleepTimer()
            Library._finish(bookId)
            bookFinished(bookId)
        }
    }

    Component.onCompleted: Qt.callLater(_initial)
}
