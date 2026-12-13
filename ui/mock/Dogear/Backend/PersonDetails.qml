// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport
import "SampleData.js" as SampleData

// Mock of PersonDetails: an author or narrator with their books and links.
QtObject {
    id: details

    property int personId: 0

    property string name
    property string biography
    property int birthYear
    property int deathYear
    property url portraitUrl
    readonly property var links: MockListModel {}
    readonly property var written: MockListModel {}
    readonly property var narrated: MockListModel {}
    property int status: LoadStatus.Idle

    readonly property var _bios: ({
        1: qsTr("English novelist of manners, money and marriage in the Regency gentry."),
        2: qsTr("The most popular English novelist of the Victorian era, champion of the poor."),
        3: qsTr("Scottish physician and writer, creator of Sherlock Holmes."),
        4: qsTr("Canadian author of the Anne of Green Gables books."),
        5: qsTr("American author of The Wonderful Wizard of Oz and thirteen sequels."),
        6: qsTr("English writer who helped invent science fiction."),
        7: qsTr("French novelist of extraordinary voyages."),
        8: qsTr("English novelist; wrote Frankenstein at nineteen."),
        9: qsTr("Irish author and theatre manager, best known for Dracula.")
    })

    onPersonIdChanged: _fill()
    readonly property Connections _library: Connections {
        target: Library
        function onRevisionChanged() { details._fill() }
    }

    function _fill() {
        const p = SampleData.people.find(x => x.id === personId)
        if (!p) {
            status = personId > 0 ? LoadStatus.Error : LoadStatus.Idle
            return
        }
        name = p.name
        birthYear = p.birth || 0
        deathYear = p.death || 0
        biography = _bios[personId] || (personId > 100 ? qsTr("A LibriVox volunteer reader.") : "")
        links._clear()
        if (personId < 100 && p.birth) {
            const slug = p.name.replace(/ /g, "_")
            links._append({ kind: LinkKind.Wikipedia, url: "https://en.wikipedia.org/wiki/" + slug, label: qsTr("Wikipedia") })
            links._append({ kind: LinkKind.Wikidata, url: "https://www.wikidata.org/w/index.php?search=" + encodeURIComponent(p.name), label: qsTr("Wikidata") })
            links._append({ kind: LinkKind.ProjectGutenberg, url: "https://www.gutenberg.org/ebooks/author/search?query=" + encodeURIComponent(p.name), label: qsTr("Texts on Project Gutenberg") })
        }
        const books = Library._books.filter(b => !b.removed)
        written._setRows(books.filter(b => b.authorIds.indexOf(personId) >= 0).map(Library._roles))
        narrated._setRows(books.filter(b => b.narratorIds.indexOf(personId) >= 0).map(Library._roles))
        status = LoadStatus.Ready
    }
}
