// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// A catalogue book: everything about it without downloading (OB-22). Play
// any section by streaming, or download it (size shown first; on mobile
// data the default is to wait for Wi-Fi).
FocusScope {
    id: page

    required property string providerId
    required property string bookKey
    property bool autoDownload: false     // used by tests and uishot routes

    readonly property bool wide: width >= 720
    readonly property real sideWidth: Math.min(300, width * 0.36)
    readonly property bool downloading: book.downloadState === DownloadState.Downloading
                                        || book.downloadState === DownloadState.Queued
                                        || book.downloadState === DownloadState.Verifying
                                        || book.downloadState === DownloadState.Paused
    property bool fullDescription: false

    CatalogBookDetails {
        id: book
        providerId: page.providerId
        bookKey: page.bookKey
    }
    Setting { id: wifiOnly; key: "downloads/wifiOnly" }
    Setting { id: showLinks; key: "privacy/showLinks" }

    function sizeText(bytes) {
        if (bytes < 0)
            return qsTr("size unknown")
        return bytes >= 1073741824 ? qsTr("%1\u00a0GB").arg((bytes / 1073741824).toFixed(1))
                                   : qsTr("%1\u00a0MB").arg(Math.round(bytes / 1048576))
    }
    function readersText() {
        const r = book.readers || []
        if (r.length === 0) return ""
        if (r.length > 3) return qsTr("Read by a group of %1 volunteers").arg(r.length)
        return qsTr("Read by %1").arg(r.join(", "))
    }
    function requestDownload() {
        if (Downloads.metered && wifiOnly.value === true) {
            Router.openSheet("confirm", {
                title: book.sizeBytes > 0 ? qsTr("%1 on mobile data?").arg(page.sizeText(book.sizeBytes)) : qsTr("Download on mobile data?"),
                message: qsTr("You are on mobile data. Downloads normally wait for Wi-Fi, so this won’t use your data allowance unless you choose to."),
                confirmText: qsTr("Wait for Wi-Fi"),
                action: function () { book.download(false) },
                alternativeText: qsTr("Use mobile data now"),
                alternativeAction: function () { book.download(true) }
            })
        } else {
            book.download(false)
        }
    }
    Component.onCompleted: if (autoDownload) Qt.callLater(requestDownload)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: flick.contentY > 120 ? book.title : ""
            onBackClicked: Router.back()
        }

        EmptyState {
            visible: book.status === LoadStatus.Error
            Layout.fillWidth: true
            Layout.fillHeight: true
            iconName: Catalog.online ? "error" : "offline"
            title: Catalog.online ? qsTr("This book could not be loaded") : qsTr("You are offline")
            message: book.errorText
            Button {
                Layout.alignment: Qt.AlignHCenter
                kind: "tonal"
                iconName: "restart"
                text: qsTr("Try again")
                onClicked: book.retry()
            }
        }
        Flickable {
            id: flick
            visible: book.status !== LoadStatus.Error
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: layout.implicitHeight + Theme.spaceHuge
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ScrollBar {}

            GridLayout {
                id: layout
                width: Math.min(flick.width, Adaptive.contentMaxWidth) - 2 * Adaptive.pageMargin
                x: (flick.width - width) / 2
                columns: page.wide ? 2 : 1
                columnSpacing: Theme.spaceXxl
                rowSpacing: Theme.spaceXl

                // ---- cover, identity, actions ----
                ColumnLayout {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: page.wide ? page.sideWidth : -1
                    Layout.maximumWidth: page.wide ? page.sideWidth : 100000
                    Layout.fillWidth: !page.wide
                    spacing: Theme.spaceL

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceL
                        Cover {
                            Layout.preferredWidth: page.wide ? page.sideWidth : Math.min(150, layout.width * 0.4)
                            Layout.preferredHeight: Layout.preferredWidth
                            Layout.alignment: Qt.AlignTop
                            source: book.coverUrl
                            title: book.title
                                                        radius: Theme.radiusSmall
                        }
                        Loader {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            active: !page.wide
                            visible: active
                            sourceComponent: identity
                        }
                    }

                    // Primary actions.
                    Button {
                        visible: book.inLibrary
                        Layout.fillWidth: true
                        kind: "filled"
                        iconName: "play"
                        filledIcon: true
                        text: qsTr("Open in your library")
                        onClicked: Router.openBook(book.libraryBookId)
                    }
                    Button {
                        visible: !book.inLibrary && !page.downloading && book.downloadState !== DownloadState.Completed
                        Layout.fillWidth: true
                        kind: "filled"
                        iconName: "downloads"
                        enabled: Catalog.online
                        text: qsTr("Download (%1)").arg(page.sizeText(book.sizeBytes))
                        onClicked: page.requestDownload()
                    }
                    Button {
                        visible: !book.inLibrary
                        Layout.fillWidth: true
                        kind: "tonal"
                        iconName: "play"
                        filledIcon: true
                        enabled: Catalog.online
                        text: qsTr("Listen now without downloading")
                        onClicked: book.stream(0)
                    }
                    ColumnLayout {
                        visible: page.downloading || book.downloadState === DownloadState.Completed
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        LinearProgress {
                            Layout.fillWidth: true
                            value: book.downloadProgress
                            indeterminate: book.downloadState === DownloadState.Queued
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            UiText {
                                Layout.fillWidth: true
                                text: book.downloadState === DownloadState.Queued ? qsTr("Waiting for Wi-Fi")
                                      : book.downloadState === DownloadState.Completed ? qsTr("Downloaded. Ready to play offline.")
                                      : book.downloadState === DownloadState.Paused ? qsTr("Paused at %1 %").arg(Math.round(book.downloadProgress * 100))
                                      : qsTr("Downloading, %1 %").arg(Math.round(book.downloadProgress * 100))
                                role: "bodySmall"
                                muted: true
                                wrapMode: Text.Wrap
                            }
                            Button {
                                visible: page.downloading
                                kind: "text"
                                text: qsTr("Cancel")
                                onClicked: book.cancelDownload()
                            }
                        }
                    }
                    UiText {
                        Layout.fillWidth: true
                        visible: !book.inLibrary && book.audioHost !== ""
                        text: qsTr("Plays and downloads from the Internet Archive (%1).").arg(book.audioHost)
                        role: "bodySmall"
                        muted: true
                        wrapMode: Text.Wrap
                    }
                    UiText {
                        Layout.fillWidth: true
                        text: book.sizeBytes > 0 ? qsTr("%1, %2 to download").arg(Format.shortDuration(book.durationMs)).arg(page.sizeText(book.sizeBytes))
                                                 : qsTr("%1. The size is known once the download starts.").arg(Format.shortDuration(book.durationMs))
                        role: "bodySmall"
                        muted: true
                        wrapMode: Text.Wrap
                    }
                }

                // ---- details ----
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spaceXl

                    Loader {
                        Layout.fillWidth: true
                        active: page.wide
                        visible: active
                        sourceComponent: identity
                    }
                    UiText {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Theme.sp(640)
                        visible: text !== ""
                        text: book.description
                        wrapMode: Text.Wrap
                    }

                    // Sections: each can be streamed.
                    ColumnLayout {
                        visible: book.sections.count > 0
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Sections")
                            actionText: book.sections.count > 6 ? (page.fullDescription ? qsTr("Show fewer") : qsTr("All %1").arg(book.sections.count)) : ""
                            onActionClicked: page.fullDescription = !page.fullDescription
                        }
                        Repeater {
                            model: book.sections
                            delegate: ListRow {
                                id: section
                                required property int index
                                required property string title
                                required property real durationMs
                                required property string reader
                                visible: page.fullDescription || index < 6
                                Layout.fillWidth: true
                                leadingText: String(index + 1)
                                text: title
                                subtitle: (book.readers || []).length > 1 ? qsTr("Read by %1").arg(reader) : ""
                                valueText: Format.clock(durationMs)
                                enabled: Catalog.online || book.inLibrary
                                onClicked: book.stream(index)
                                Accessible.name: qsTr("Play section %1, %2").arg(index + 1).arg(title)
                                trailing: Component {
                                    Icon { name: "play"; filled: true; size: Theme.iconSmall; color: Theme.accent }
                                }
                            }
                        }
                    }

                    // Details.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Details")
                        }
                        Repeater {
                            model: [
                                { label: qsTr("Length"), value: Format.shortDuration(book.durationMs) },
                                { label: qsTr("Download size"), value: book.sizeBytes > 0 ? page.sizeText(book.sizeBytes) : qsTr("Not known before downloading") },
                                { label: qsTr("Language"), value: book.language },
                                { label: qsTr("First published"), value: book.year > 0 ? String(book.year) : "" },
                                { label: qsTr("Genres"), value: (book.genres || []).join(", ") },
                                { label: qsTr("Catalogue"), value: qsTr("LibriVox (librivox.org). Public domain in the USA.") },
                                { label: qsTr("Audio and download"), value: book.audioHost !== "" ? qsTr("Internet Archive (%1)").arg(book.audioHost) : "" }
                            ]
                            delegate: RowLayout {
                                id: detailRow
                                required property var modelData
                                visible: modelData.value !== ""
                                Layout.fillWidth: true
                                spacing: Theme.spaceL
                                UiText {
                                    Layout.preferredWidth: Theme.sp(132)
                                    Layout.alignment: Qt.AlignTop
                                    text: detailRow.modelData.label
                                    role: "bodySmall"
                                    muted: true
                                    wrapMode: Text.Wrap
                                }
                                UiText {
                                    Layout.fillWidth: true
                                    text: detailRow.modelData.value
                                    role: "bodySmall"
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }

                    // Links: the book's encyclopaedia page and its text.
                    ColumnLayout {
                        visible: book.links.count > 0 && showLinks.value === true
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Links")
                        }
                        Repeater {
                            model: book.links
                            delegate: ListRow {
                                required property string url
                                required property string label
                                Layout.fillWidth: true
                                iconName: "globe"
                                text: label
                                trailing: Component { Icon { name: "external"; size: Theme.iconSmall; color: Theme.textMuted } }
                                onClicked: App.openExternal(url)
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: identity
        ColumnLayout {
            spacing: Theme.spaceS
            UiText {
                Layout.fillWidth: true
                text: book.title
                role: page.wide ? "display" : "title"
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
            Repeater {
                model: book.authorsModel
                delegate: ColumnLayout {
                    id: authorBlock
                    required property string name
                    required property var links
                    required property int personId
                    Layout.fillWidth: true
                    spacing: 2
                    T.AbstractButton {
                        id: authorLink
                        text: authorBlock.name
                        enabled: authorBlock.personId > 0
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        implicitHeight: Math.max(Theme.touchTarget * 0.75, authorText.implicitHeight)
                        implicitWidth: authorText.implicitWidth
                        onClicked: Router.openPerson(authorBlock.personId, authorBlock.name)
                        Accessible.role: authorBlock.personId > 0 ? Accessible.Link : Accessible.StaticText
                        contentItem: UiText {
                            id: authorText
                            text: authorLink.text
                            role: "bodyStrong"
                            color: authorBlock.personId > 0 ? Theme.accent : Theme.text
                            font.underline: authorLink.hovered
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: FocusRing { shown: authorLink.visualFocus; radius: Theme.radiusSmall }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        Repeater {
                            model: authorBlock.links
                            delegate: Button {
                                required property var modelData
                                kind: "text"
                                iconName: "external"
                                text: modelData.label
                                Accessible.name: qsTr("%1 on %2").arg(authorBlock.name).arg(modelData.label)
                                onClicked: App.openExternal(modelData.url)
                            }
                        }
                    }
                }
            }
            UiText {
                Layout.fillWidth: true
                visible: text !== ""
                text: page.readersText()
                role: "bodySmall"
                muted: true
                wrapMode: Text.Wrap
            }
        }
    }
}
