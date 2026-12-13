// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport
import "SampleData.js" as SampleData

// Mock of SeriesDetails: the series' books in order and the gaps between
// them, with a catalogue entry where a free source has the missing book.
QtObject {
    id: details

    property int seriesId: 0

    property string name
    property string description
    readonly property var books: MockListModel {}
    property int finishedCount: 0
    property int totalCount: 0
    readonly property var links: MockListModel {}
    property var gaps: []
    property int status: LoadStatus.Idle

    onSeriesIdChanged: _fill()
    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { details._fill() }
    }

    function _fill() {
        const s = SampleData.series.find(x => x.id === seriesId)
        if (!s) {
            status = seriesId > 0 ? LoadStatus.Error : LoadStatus.Idle
            return
        }
        name = s.name
        description = { 1: qsTr("The cases of the consulting detective, told by Dr Watson."),
                        2: qsTr("Anne Shirley grows up on Prince Edward Island."),
                        3: qsTr("Dorothy and her friends in the land of Oz.") }[seriesId] || ""
        const list = Library._books.filter(b => !b.removed && b.seriesId === seriesId)
                                   .sort((a, b) => a.seriesSequence - b.seriesSequence)
        books._setRows(list.map(Library._roles))
        finishedCount = list.filter(b => b.status === ReadingStatus.Finished).length
        const found = []
        Catalog._entries.forEach(function (e) {
            const highest = list.length ? list[list.length - 1].seriesSequence : 0
            if (e.seriesName === s.name && e.seriesSequence > 0 && e.seriesSequence <= highest + 1
                    && !list.some(b => b.seriesSequence === e.seriesSequence))
                found.push({ sequence: e.seriesSequence, title: e.title, providerId: "librivox", bookKey: e.key })
        })
        gaps = found
        totalCount = list.length + found.length
        links._setRows([{ kind: LinkKind.Wikipedia, url: "https://en.wikipedia.org/wiki/" + s.name.replace(/ /g, "_"), label: qsTr("Wikipedia") }])
        status = LoadStatus.Ready
    }
}
