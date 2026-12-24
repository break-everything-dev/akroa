// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Downloads: progress, pause/resume/cancel/retry, storage used against the
// budget, and Export… (a byte-identical copy to a folder the user picks).
FocusScope {
    id: page
    objectName: "downloadsPage"

    property string exportingId: ""

    function sizeText(bytes) {
        return bytes >= 1073741824 ? qsTr("%1\u00a0GB").arg((bytes / 1073741824).toFixed(1))
                                   : qsTr("%1\u00a0MB").arg(Math.round(bytes / 1048576))
    }
    function stateLine(state, progress, received, total, speed, statusText, errorText) {
        switch (state) {
        case DownloadState.Downloading:
            return qsTr("%1\u00a0%, %2 of %3, %4/s").arg(Math.round(progress * 100)).arg(sizeText(received)).arg(sizeText(total)).arg(sizeText(speed))
        case DownloadState.Failed:
            return errorText !== "" ? errorText : qsTr("Stopped. Retry continues where it left off.")
        case DownloadState.Completed:
            return statusText !== "" ? statusText : qsTr("Downloaded, %1").arg(sizeText(total))
        case DownloadState.Paused:
            return qsTr("Paused at %1 %").arg(Math.round(progress * 100))
        default:
            return statusText !== "" ? statusText : qsTr("Waiting")
        }
    }

    Connections {
        target: App
        function onFolderPicked(purpose, location) {
            if (purpose === "export" && page.exportingId !== "")
                Downloads.exportTo(page.exportingId, location)
            page.exportingId = ""
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        model: Downloads.items
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        bottomMargin: Theme.spaceXl
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Downloads")
        T.ScrollBar.vertical: ScrollBar {}

        header: ColumnLayout {
            width: list.width
            spacing: Theme.spaceM
            UiText {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceL
                Layout.leftMargin: Adaptive.pageMargin
                text: qsTr("Downloads")
                role: "headline"
                Accessible.role: Accessible.Heading
            }
            Card {
                Layout.fillWidth: true
                Layout.leftMargin: Adaptive.pageMargin
                Layout.rightMargin: Adaptive.pageMargin
                Layout.bottomMargin: Theme.spaceS
                interactive: false
                contentItem: ColumnLayout {
                    spacing: Theme.spaceS
                    RowLayout {
                        Layout.fillWidth: true
                        Icon { name: "storage"; color: Theme.textMuted }
                        UiText {
                            Layout.fillWidth: true
                            text: qsTr("%1 of %2 used").arg(page.sizeText(Downloads.usedBytes)).arg(page.sizeText(Downloads.budgetBytes))
                            role: "bodyStrong"
                            wrapMode: Text.Wrap
                        }
                    }
                    LinearProgress {
                        Layout.fillWidth: true
                        value: Downloads.budgetBytes > 0 ? Downloads.usedBytes / Downloads.budgetBytes : 0
                        color: Downloads.usedBytes > Downloads.budgetBytes * 0.9 ? Theme.warning : Theme.accent
                    }
                    UiText {
                        Layout.fillWidth: true
                        text: Downloads.metered ? qsTr("You are on mobile data. Downloads wait for Wi-Fi unless you allow them.")
                                                : qsTr("Downloads are kept by Akroa and played as they are. Export makes an identical copy.")
                        role: "bodySmall"
                        muted: true
                        wrapMode: Text.Wrap
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        Button {
                            visible: Downloads.activeCount > 0
                            kind: "tonal"
                            iconName: "pause"
                            text: qsTr("Pause all")
                            onClicked: Downloads.pauseAll()
                        }
                        Button {
                            kind: "text"
                            iconName: "play"
                            text: qsTr("Resume all")
                            onClicked: Downloads.resumeAll()
                        }
                        Button {
                            kind: "text"
                            iconName: "settings"
                            text: qsTr("Download settings")
                            onClicked: Router.openSettings("downloads")
                        }
                    }
                }
            }
        }

        delegate: rowComponent

        EmptyState {
            anchors.fill: parent
            anchors.topMargin: list.headerItem ? list.headerItem.height : 0
            visible: list.count === 0
            iconName: "downloads"
            title: qsTr("No downloads")
            message: qsTr("Download free audiobooks from Discover to listen offline. They play straight from the download.")
            Button {
                Layout.alignment: Qt.AlignHCenter
                kind: "tonal"
                iconName: "discover"
                text: qsTr("Find a free audiobook")
                onClicked: Router.navigate("discover")
            }
        }
    }

    Component {
        id: rowComponent
    T.ItemDelegate {
        id: row
        objectName: "downloadRow"
        required property string downloadId
        required property int bookId
        required property string title
        required property string authors
        required property url coverUrl
        required property int state
        required property real receivedBytes
        required property real totalBytes
        required property real progress
        required property real bytesPerSecond
        required property string errorText
        required property string statusText

        readonly property bool active: state === DownloadState.Downloading || state === DownloadState.Queued
        width: ListView.view.width
        implicitHeight: Math.max(84, implicitContentHeight + topPadding + bottomPadding)
        leftPadding: Adaptive.pageMargin
        rightPadding: Adaptive.pageMargin - Theme.spaceS
        topPadding: Theme.spaceM
        bottomPadding: Theme.spaceM
        hoverEnabled: true
        enabled: true
        onClicked: if (bookId > 0) Router.openBook(bookId)
        Accessible.name: title + ", " + stateText.text

        contentItem: RowLayout {
            spacing: Theme.spaceL
            Cover {
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                Layout.alignment: Qt.AlignTop
                source: row.coverUrl
                title: row.title
                decorative: true
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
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
                LinearProgress {
                    visible: row.state !== DownloadState.Completed
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    value: row.progress
                    indeterminate: row.state === DownloadState.Queued
                    color: row.state === DownloadState.Failed ? Theme.danger : (row.state === DownloadState.Paused ? Theme.textMuted : Theme.accent)
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceXs
                    Icon {
                        visible: row.state === DownloadState.Failed || row.state === DownloadState.Completed
                        name: row.state === DownloadState.Failed ? "error" : "check-circle"
                        size: 16
                        color: row.state === DownloadState.Failed ? Theme.danger : Theme.success
                    }
                    UiText {
                        id: stateText
                        Layout.fillWidth: true
                        text: page.stateLine(row.state, row.progress, row.receivedBytes, row.totalBytes, row.bytesPerSecond, row.statusText, row.errorText)
                        role: "bodySmall"
                        color: row.state === DownloadState.Failed ? Theme.danger : Theme.textMuted
                        wrapMode: Text.Wrap
                    }
                }
            }
            IconButton {
                visible: row.state !== DownloadState.Completed
                iconName: row.active ? "pause" : (row.state === DownloadState.Failed ? "restart" : "play")
                filledIcon: !row.active && row.state !== DownloadState.Failed
                text: row.active ? qsTr("Pause") : (row.state === DownloadState.Failed ? qsTr("Retry") : qsTr("Resume"))
                onClicked: row.active ? Downloads.pause(row.downloadId)
                                      : (row.state === DownloadState.Failed ? Downloads.retry(row.downloadId) : Downloads.resume(row.downloadId))
            }
            IconButton {
                id: more
                iconName: "more"
                text: qsTr("More for %1").arg(row.title)
                onClicked: menu.open()
                Menu {
                    id: menu
                    y: more.height
                    x: more.width - width
                    MenuItem {
                        visible: row.bookId > 0
                        height: visible ? implicitHeight : 0
                        text: qsTr("Open book")
                        iconName: "book"
                        onTriggered: Router.openBook(row.bookId)
                    }
                    MenuItem {
                        text: qsTr("Export a copy…")
                        iconName: "export"
                        enabled: row.state === DownloadState.Completed
                        onTriggered: { page.exportingId = row.downloadId; App.pickFolder("export") }
                    }
                    MenuItem {
                        visible: row.state !== DownloadState.Completed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Cancel download")
                        iconName: "close"
                        onTriggered: Downloads.cancel(row.downloadId)
                    }
                    MenuItem {
                        visible: row.state === DownloadState.Completed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Remove download…")
                        iconName: "delete"
                        destructive: true
                        onTriggered: Router.openSheet("confirm", {
                            title: qsTr("Remove the download of “%1”?").arg(row.title),
                            message: qsTr("This frees %1. Your place in the book and your bookmarks are kept, and you can download it again.").arg(page.sizeText(row.totalBytes)),
                            confirmText: qsTr("Remove download"), danger: true,
                            action: function () { Downloads.remove(row.downloadId) } })
                    }
                }
            }
        }

        background: Rectangle {
            color: "transparent"
            StateLayer { hovered: row.hovered && row.bookId > 0; pressed: row.down && row.bookId > 0 }
            FocusRing { anchors.margins: 2; radius: Theme.radiusSmall; shown: row.visualFocus }
        }
    }
    }
}
