// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// A book in a shelf or grid: cover, title, one line of status. Opens the
// book page; on pointer devices a play button appears on hover.
T.AbstractButton {
    id: tile

    required property int bookId
    required property string title
    required property string authors
    required property url coverUrl
    required property real progress
    required property int readingStatus
    required property bool available
    required property real remainingMs
    required property string seriesName
    required property real seriesSequence
    required property bool offline

    property real coverSize: 140
    property string caption: ""
    property color matte: Theme.bg

    readonly property bool inProgress: readingStatus === ReadingStatus.InProgress
    // Status is a badge on the cover; the line under the title stays the author (QA-20).
    readonly property string badgeText: offline ? qsTr("Storage offline")
                                      : !available ? qsTr("Missing")
                                      : readingStatus === ReadingStatus.Finished ? qsTr("Finished") : ""
    readonly property string statusLine: caption !== "" ? caption : authors

    implicitWidth: coverSize
    implicitHeight: coverSize + Theme.tileTextHeight
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    onClicked: Router.openBook(bookId)
    Accessible.role: Accessible.Button
    Accessible.name: [title, authors, badgeText !== "" ? badgeText : (inProgress ? Format.left(remainingMs) : "")].filter(s => s !== "").join(", ")

    contentItem: Item {
        Cover {
            id: cover
            width: tile.coverSize
            height: tile.coverSize
            source: tile.coverUrl
            title: tile.title
            author: tile.authors
            dogEar: tile.inProgress
            matte: tile.matte
            decorative: true
            opacity: tile.available && !tile.offline ? 1 : 0.55
        }
        Rectangle {
            visible: tile.badgeText !== ""
            anchors.left: cover.left
            anchors.bottom: cover.bottom
            anchors.margins: Theme.spaceS
            width: Math.min(tile.coverSize - 2 * Theme.spaceS, badgeRow.implicitWidth + Theme.spaceM)
            height: badgeRow.implicitHeight + Theme.spaceXs * 2
            radius: height / 2
            color: Theme.surface
            Row {
                id: badgeRow
                anchors.centerIn: parent
                spacing: 4
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: tile.offline ? "offline" : (!tile.available ? "warning" : "check")
                    size: 16
                    color: tile.offline ? Theme.textMuted : (!tile.available ? Theme.warning : Theme.success)
                }
                UiText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: tile.badgeText
                    role: "caption"
                }
            }
        }
        IconButton {
            visible: tile.available && !tile.offline && !Adaptive.touch && (tile.hovered || hovered)
            anchors.right: cover.right
            anchors.bottom: cover.bottom
            anchors.margins: Theme.spaceXs
            kind: "filled"
            iconName: "play"
            filledIcon: true
            text: qsTr("Play %1").arg(tile.title)
            onClicked: Player.playBook(tile.bookId)
        }
        LinearProgress {
            id: bar
            visible: tile.inProgress
            anchors.top: cover.bottom
            anchors.topMargin: Theme.spaceS
            width: tile.coverSize
            implicitHeight: 3
            value: tile.progress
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
            text: tile.statusLine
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
