// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import "SampleData.js" as SampleData

// Mock of BookDetails: everything the book page shows about one book.
QtObject {
    id: details

    property int bookId: 0

    property string title
    property string subtitle
    property string authors
    property string narrators
    property string seriesName
    property real seriesSequence
    property url coverUrl
    property real durationMs
    property real positionMs
    property real progress
    property int readingStatus: ReadingStatus.NotStarted
    property bool available: true
    property int sourceKind: SourceKind.Folder
    property bool isDownload: false
    property var addedAt
    property var lastPlayedAt
    property real remainingMs
    property string description
    property string language
    property string publisher
    property int year
    property real sizeBytes
    property string locationText
    property var genres: []
    property var topics: []
    property string ageGroup
    readonly property ListModel tags: ListModel {}
    readonly property ListModel authorsModel: ListModel {}
    readonly property ListModel narratorsModel: ListModel {}
    property int seriesId
    readonly property ListModel chapters: ListModel {}
    readonly property ListModel bookmarks: ListModel {}
    readonly property ListModel links: ListModel {}
    property var fieldSources: ({})
    property int timesFinished
    property var startedAt
    property var finishedAt
    property var nextInSeries: ({ available: false })
    property var previousInSeries: ({ available: false })
    property bool hasCustomCover: false
    property int status: LoadStatus.Idle

    onBookIdChanged: _fill()

    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { details._fill() }
    }

    function _seriesRef(b) {
        return b ? { available: true, bookId: b.id, providerId: "", bookKey: "", title: b.title,
                     coverUrl: b.coverUrl, sequence: b.seriesSequence, isLocal: true }
                 : { available: false }
    }
    function _fill() {
        const b = Library._book(bookId)
        if (!b || b.removed) {
            status = bookId > 0 ? LoadStatus.Error : LoadStatus.Idle
            return
        }
        const r = Library._roles(b)
        for (const k in r) {
            if (k !== "bookId")
                details[k] = r[k]
        }
        description = b.description
        language = b.language
        publisher = "LibriVox"
        year = b.year
        sizeBytes = Math.round(b.durationMs / 1000 * 8000)
        const folder = b.authors.split(", ")[0] + "/" + b.title
        locationText = ["/home/listener/Audiobooks/" + folder, "/home/listener/Audiobooks/" + folder + ".zip",
                        "/home/listener/Audiobooks/" + folder + ".m4b", "LibriVox (streaming)"][b.sourceKind]
        genres = b.genres
        topics = []
        ageGroup = b.genres.indexOf("Children") >= 0 ? qsTr("Children") : ""
        seriesId = b.seriesId
        timesFinished = b.timesFinished
        startedAt = b.status !== ReadingStatus.NotStarted ? b.addedAt : undefined
        finishedAt = b.status === ReadingStatus.Finished ? b.lastPlayedAt : undefined
        hasCustomCover = !!b.coverChosen
        tags.clear()
        b.tags.forEach(t => tags.append(t))
        authorsModel.clear()
        b.authorIds.forEach(id => authorsModel.append({ personId: id, name: SampleData.personName(id) }))
        narratorsModel.clear()
        b.narratorIds.forEach(id => narratorsModel.append({ personId: id, name: SampleData.personName(id) }))
        chapters.clear()
        const playing = Player.hasBook && Player.bookId === b.id
        b.chapters.forEach(function (c, i) {
            chapters.append({ index: i, title: c.title, startMs: c.startMs, durationMs: c.durationMs,
                              isCurrent: playing ? i === Player.chapterIndex
                                                 : b.positionMs >= c.startMs && b.positionMs < c.startMs + c.durationMs && b.status === ReadingStatus.InProgress,
                              isPlayed: c.startMs + c.durationMs <= b.positionMs })
        })
        bookmarks.clear()
        b.bookmarks.forEach(m => bookmarks.append(m))
        links.clear()
        if (b.language === "English") {
            const slug = b.title.replace(/ /g, "_")
            links.append({ kind: LinkKind.Wikipedia, url: "https://en.wikipedia.org/wiki/" + slug, label: qsTr("Wikipedia") })
            links.append({ kind: LinkKind.ProjectGutenberg, url: "https://www.gutenberg.org/ebooks/search/?query=" + encodeURIComponent(b.title), label: qsTr("Read the text on Project Gutenberg") })
            links.append({ kind: LinkKind.LibriVox, url: "https://librivox.org/search?q=" + encodeURIComponent(b.title), label: qsTr("LibriVox catalogue page") })
        }
        fieldSources = {
            title: qsTr("from file tags"), authors: qsTr("from file tags"),
            narrators: b.narrators ? qsTr("from the folder’s reader.txt") : "",
            series: b.seriesName ? qsTr("from folder names") : "",
            description: qsTr("from LibriVox"), cover: b.coverChosen ? qsTr("chosen by you") : (b.coverUrl ? qsTr("from cover.jpg in the folder") : qsTr("generated"))
        }
        nextInSeries = _seriesRef(Library._next(b))
        let previous = null
        Library._books.forEach(function (o) {
            if (b.seriesId && o.seriesId === b.seriesId && !o.removed && o.seriesSequence < b.seriesSequence
                    && (!previous || o.seriesSequence > previous.seriesSequence))
                previous = o
        })
        previousInSeries = _seriesRef(previous)
        status = LoadStatus.Ready
    }
}
