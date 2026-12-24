// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// A suggested book on Home: one from the library (providerId is empty) or a
// free one from a catalogue. Says why it is suggested, and can be dismissed.
T.AbstractButton {
    id: tile

    required property int bookId
    required property string providerId
    required property string bookKey
    required property string title
    required property string authors
    required property url coverUrl
    required property string reasonText

    property real coverSize: 140
    readonly property bool fromCatalogue: providerId !== ""

    implicitWidth: coverSize
    implicitHeight: coverSize + Theme.tileTextHeight
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    onClicked: fromCatalogue ? Router.openCatalogBook(providerId, bookKey) : Router.openBook(bookId)
    Accessible.role: Accessible.Button
    Accessible.name: [title, authors, reasonText, fromCatalogue ? qsTr("Free on LibriVox") : ""].filter(s => s !== "").join(", ")

    contentItem: Item {
        Cover {
            id: cover
            width: tile.coverSize
            height: tile.coverSize
            source: tile.coverUrl
            title: tile.title
            author: tile.authors
            decorative: true
        }
        IconButton {
            id: dismiss
            visible: Adaptive.touch || tile.hovered || hovered || visualFocus || tile.visualFocus
            anchors.right: cover.right
            anchors.top: cover.top
            kind: "filled"
            iconName: "close"
            iconSize: Theme.iconSmall
            text: qsTr("Not interested in %1").arg(tile.title)
            onClicked: Recommendations.dismiss(tile.providerId, tile.bookKey)
        }
        UiText {
            id: titleText
            anchors.top: cover.bottom
            anchors.topMargin: Theme.spaceS + 7
            width: tile.coverSize
            text: tile.title
            role: "bodyStrong"
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        UiText {
            anchors.top: titleText.bottom
            anchors.topMargin: 2
            width: tile.coverSize
            text: tile.reasonText !== "" ? tile.reasonText : tile.authors
            role: "bodySmall"
            muted: true
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }

    background: Item {
        FocusRing {
            radius: Theme.radiusSmall
            shown: tile.visualFocus
        }
    }
}
