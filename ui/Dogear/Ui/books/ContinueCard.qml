// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Backend
import Dogear.Ui

// A book in Continue listening. One tap on the button resumes; the card
// itself opens the book page. `featured` is the large first entry.
Card {
    id: card

    required property int bookId
    required property string title
    required property string authors
    required property url coverUrl
    required property real progress
    required property real remainingMs
    property bool featured: false

    readonly property bool isCurrent: Player.hasBook && Player.bookId === bookId
    readonly property bool isPlaying: isCurrent && Player.playing
    readonly property real coverSize: featured ? (Adaptive.compact ? 116 : 148) : 64

    padding: featured ? Theme.spaceL : Theme.spaceM
    onClicked: Router.openBook(bookId)
    Accessible.name: qsTr("%1 by %2, %3").arg(title).arg(authors).arg(Format.left(remainingMs))

    contentItem: GridLayout {
        // Large text on a narrow card: put the cover above the words.
        columns: card.featured && Adaptive.compact && Theme.textScale > 1.3 ? 1 : 3
        columnSpacing: Theme.spaceL
        rowSpacing: Theme.spaceM
        Cover {
            Layout.preferredWidth: card.coverSize
            Layout.preferredHeight: card.coverSize
            Layout.alignment: Qt.AlignTop
            source: card.coverUrl
            title: card.title
            author: card.authors
            dogEar: true
            matte: Theme.surface
            decorative: true
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: card.featured ? Theme.spaceS : 2
            UiText {
                Layout.fillWidth: true
                text: card.title
                role: card.featured ? "title" : "bodyStrong"
                wrapMode: Text.Wrap
                maximumLineCount: card.featured ? 3 : 2
                elide: Text.ElideRight
            }
            UiText {
                Layout.fillWidth: true
                text: card.authors
                role: "bodySmall"
                muted: true
                elide: Text.ElideRight
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: card.featured ? Theme.spaceXs : 2
                spacing: Theme.spaceS
                LinearProgress {
                    Layout.fillWidth: true
                    Layout.maximumWidth: card.featured ? 200 : 120
                    value: card.progress
                }
                UiText {
                    text: Format.left(card.remainingMs)
                    role: "bodySmall"
                    muted: true
                }
            }
            Button {
                visible: card.featured
                Layout.topMargin: Theme.spaceS
                kind: "filled"
                iconName: card.isPlaying ? "pause" : "play"
                text: card.isPlaying ? qsTr("Pause") : qsTr("Resume")
                filledIcon: true
                onClicked: card.isCurrent ? Player.toggle() : Player.playBook(card.bookId)
            }
        }
        IconButton {
            visible: !card.featured
            kind: "tonal"
            iconName: card.isPlaying ? "pause" : "play"
            filledIcon: true
            text: card.isPlaying ? qsTr("Pause") : qsTr("Resume %1").arg(card.title)
            onClicked: card.isCurrent ? Player.toggle() : Player.playBook(card.bookId)
        }
    }
}
