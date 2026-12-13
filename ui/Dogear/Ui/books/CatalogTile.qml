// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// A catalogue book (LibriVox …) in a grid or shelf. Opens its catalogue page.
T.AbstractButton {
    id: tile

    required property string providerId
    required property string bookKey
    required property string title
    required property string authors
    required property url coverUrl
    required property real durationMs
    required property bool inLibrary
    required property int downloadState
    required property real downloadProgress

    property real coverSize: 140

    readonly property string statusLine: inLibrary ? qsTr("In your library")
                                       : downloadState === DownloadState.Downloading ? qsTr("Downloading %1 %").arg(Math.round(downloadProgress * 100))
                                       : downloadState === DownloadState.Queued ? qsTr("Waiting for Wi-Fi")
                                       : downloadState === DownloadState.Completed ? qsTr("Downloaded")
                                       : Format.shortDuration(durationMs)

    implicitWidth: coverSize
    implicitHeight: coverSize + Theme.tileTextHeight
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    onClicked: Router.openCatalogBook(providerId, bookKey)
    Accessible.role: Accessible.Button
    Accessible.name: title + ", " + authors + ", " + statusLine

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
        Rectangle {
            visible: tile.inLibrary || tile.downloadState === DownloadState.Completed
            anchors.right: cover.right
            anchors.top: cover.top
            anchors.margins: Theme.spaceS
            width: 28
            height: 28
            radius: 14
            color: Theme.surface
            Icon {
                anchors.centerIn: parent
                name: "check"
                size: 18
                color: Theme.success
            }
        }
        LinearProgress {
            visible: tile.downloadState === DownloadState.Downloading
            anchors.top: cover.bottom
            anchors.topMargin: Theme.spaceS
            width: tile.coverSize
            implicitHeight: 3
            value: tile.downloadProgress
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
            id: authorText
            anchors.top: titleText.bottom
            anchors.topMargin: 2
            width: tile.coverSize
            text: tile.authors
            role: "bodySmall"
            muted: true
            elide: Text.ElideRight
        }
        UiText {
            anchors.top: authorText.bottom
            width: tile.coverSize
            text: tile.statusLine
            role: "bodySmall"
            muted: true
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
