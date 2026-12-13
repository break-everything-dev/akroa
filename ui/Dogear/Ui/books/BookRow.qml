// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// A book as a list row: cover, title, author, status, and a play button.
T.ItemDelegate {
    id: row

    required property int bookId
    required property string title
    required property string authors
    required property string narrators
    required property url coverUrl
    required property real progress
    required property int readingStatus
    required property bool available
    required property real remainingMs
    required property real durationMs
    required property bool offline
    required property string locationHint

    property color matte: Theme.bg
    readonly property bool inProgress: readingStatus === ReadingStatus.InProgress
    readonly property string statusLine: offline ? qsTr("Storage offline")
                                       : !available ? qsTr("Files missing")
                                       : inProgress ? Format.left(remainingMs)
                                       : readingStatus === ReadingStatus.Finished ? qsTr("Finished")
                                       : Format.shortDuration(durationMs)

    implicitHeight: Math.max(80, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: Adaptive.pageMargin
    rightPadding: Adaptive.pageMargin - Theme.spaceXs
    topPadding: Theme.spaceS
    bottomPadding: Theme.spaceS
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    onClicked: Router.openBook(bookId)
    Accessible.name: title + ", " + authors + ", " + statusLine

    contentItem: RowLayout {
        spacing: Theme.spaceL
        Cover {
            Layout.preferredWidth: 60
            Layout.preferredHeight: 60
            source: row.coverUrl
            title: row.title
            author: row.authors
            dogEar: row.inProgress
            matte: row.hovered ? Qt.tint(row.matte, Theme.hover) : row.matte
            decorative: true
            opacity: row.available ? 1 : 0.55
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            UiText {
                Layout.fillWidth: true
                text: row.title
                role: "bodyStrong"
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            UiText {
                Layout.fillWidth: true
                text: row.authors
                role: "bodySmall"
                muted: true
                elide: Text.ElideRight
            }
            UiText {
                Layout.fillWidth: true
                visible: row.locationHint !== ""
                text: row.locationHint
                role: "caption"
                muted: true
                elide: Text.ElideMiddle
            }
            RowLayout {
                spacing: Theme.spaceS
                Icon {
                    visible: row.offline || !row.available || row.readingStatus === ReadingStatus.Finished
                    name: row.offline ? "offline" : (row.available ? "check-circle" : "warning")
                    size: 16
                    color: row.offline ? Theme.textMuted : (row.available ? Theme.success : Theme.warning)
                }
                LinearProgress {
                    visible: row.inProgress
                    Layout.preferredWidth: 64
                    implicitHeight: 3
                    value: row.progress
                }
                UiText {
                    text: row.statusLine
                    role: "bodySmall"
                    muted: true
                }
            }
        }
        IconButton {
            visible: row.available && !row.offline
            iconName: "play"
            filledIcon: true
            kind: "tonal"
            visualSize: 40
            iconSize: Theme.iconSmall
            text: qsTr("Play %1").arg(row.title)
            onClicked: Player.playBook(row.bookId)
        }
    }

    background: Rectangle {
        color: "transparent"
        StateLayer {
            hovered: row.hovered
            pressed: row.down
        }
        FocusRing {
            anchors.margins: 2
            shown: row.visualFocus
            radius: Theme.radiusSmall
        }
    }
}
