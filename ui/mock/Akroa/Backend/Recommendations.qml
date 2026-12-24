// SPDX-License-Identifier: MIT
pragma Singleton
import QtQuick
import Akroa.MockSupport

// Mock of the Recommendations singleton: "up next in series" is the next
// unstarted book after the last finished one, "for you" the other unstarted
// books, with an invented reason.
QtObject {
    id: recommendations

    readonly property var forYou: MockListModel {}
    readonly property var upNextInSeries: MockListModel {}
    readonly property bool personalised: true
    property var _dismissed: []
    readonly property int status: LoadStatus.Ready

    function refresh() { _rebuild() }
    function dismiss(providerId, bookKey) {
        _dismissed = _dismissed.concat([providerId + "/" + bookKey])
        _rebuild()
    }

    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { recommendations._rebuild() }
    }

    function _rebuild() {
        upNextInSeries._clear()
        const books = Library._books.filter(b => !b.removed && b.seriesId > 0)
        const bySeries = {}
        books.forEach(b => { (bySeries[b.seriesId] = bySeries[b.seriesId] || []).push(b) })
        for (const id in bySeries) {
            const list = bySeries[id].sort((a, b) => a.seriesSequence - b.seriesSequence)
            let lastFinished = -1
            list.forEach((b, i) => { if (b.status === ReadingStatus.Finished) lastFinished = i })
            const next = list[lastFinished + 1]
            if (lastFinished >= 0 && next && next.status === ReadingStatus.NotStarted && next.available) {
                const row = Library._roles(next)
                row.reasonText = qsTr("Next in %1").arg(next.seriesName)
                upNextInSeries._append(row)
            }
        }
        forYou._clear()
        const next = []
        for (let i = 0; i < upNextInSeries.count; ++i)
            next.push(upNextInSeries._get(i).bookId)
        Library._books.filter(b => !b.removed && b.available && b.status === ReadingStatus.NotStarted && next.indexOf(b.id) < 0)
            .slice(0, 6).forEach(b => {
                const row = Library._roles(b)
                row.providerId = ""
                row.bookKey = "book:" + b.id
                row.reasonText = qsTr("More by %1").arg(row.authors)
                if (_dismissed.indexOf("/" + row.bookKey) < 0)
                    forYou._append(row)
            })
    }

    Component.onCompleted: _rebuild()
}
