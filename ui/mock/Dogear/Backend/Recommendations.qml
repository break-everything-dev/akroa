// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.MockSupport

// Mock of the Recommendations singleton: only "up next in series" is
// simulated (the next unstarted book after the last finished one).
QtObject {
    id: recommendations

    readonly property var forYou: MockListModel {}
    readonly property var upNextInSeries: MockListModel {}
    readonly property bool personalised: false
    readonly property int status: LoadStatus.Ready

    function refresh() { _rebuild() }
    function dismiss(providerId, bookKey) {}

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
    }

    Component.onCompleted: _rebuild()
}
