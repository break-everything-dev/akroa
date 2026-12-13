// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Book details: cover and the one primary action first, then progress,
// chapters, bookmarks, the description, details with where each came from,
// links and the next book in the series.
FocusScope {
    id: page

    required property int bookId

    readonly property bool wide: width >= 720
    readonly property real sideWidth: Math.min(300, width * 0.36)
    readonly property bool isCurrent: Player.hasBook && Player.bookId === bookId
    readonly property bool inProgress: book.readingStatus === ReadingStatus.InProgress
    readonly property bool finished: book.readingStatus === ReadingStatus.Finished
    property bool allChapters: false
    property bool fullDescription: false
    property bool pickingCover: false

    BookDetails {
        id: book
        bookId: page.bookId
    }

    Connections {
        target: App
        function onImagePicked(location) {
            if (page.pickingCover)
                Library.setCover(page.bookId, location)
            page.pickingCover = false
        }
    }

    function sizeText(bytes) {
        return bytes >= 1073741824 ? qsTr("%1\u00a0GB").arg((bytes / 1073741824).toFixed(1))
                                   : qsTr("%1\u00a0MB").arg(Math.round(bytes / 1048576))
    }
    // A file URL for the location text (paths on Linux/Windows; URLs pass through).
    function locationUrl(text) {
        if (/^[a-z][a-z0-9+.-]*:\/\//i.test(text)) return text
        if (/^[A-Za-z]:[\\/]/.test(text)) return "file:///" + encodeURI(text.replace(/\\/g, "/"))
        return "file://" + encodeURI(text)
    }
    function primaryText() {
        if (page.isCurrent && Player.playing) return qsTr("Pause")
        if (page.finished) return qsTr("Listen again")
        if (page.inProgress || book.positionMs > 0) return qsTr("Resume")
        return qsTr("Play")
    }
    function primaryAction() {
        if (page.isCurrent) Player.toggle()
        else Player.playBook(page.bookId)
    }
    function statusText() {
        if (book.offline) return qsTr("Storage offline. The book comes back, at your place, when its folder is reachable again.")
        if (!book.available) return qsTr("Files missing. Your place is saved.")
        if (page.finished) return book.timesFinished > 1 ? qsTr("Finished %1 times").arg(book.timesFinished) : qsTr("Finished")
        if (page.inProgress) return qsTr("%1 of %2").arg(Format.left(book.remainingMs)).arg(Format.shortDuration(book.durationMs))
        return qsTr("Not started, %1").arg(Format.shortDuration(book.durationMs))
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: flick.contentY > 120 ? book.title : ""
            onBackClicked: Router.back()
            IconButton {
                id: moreButton
                iconName: "more"
                text: qsTr("More actions")
                onClicked: moreMenu.open()
                Menu {
                    id: moreMenu
                    y: moreButton.height
                    x: moreButton.width - width
                    MenuItem {
                        text: qsTr("Edit details")
                        iconName: "edit"
                        onTriggered: Router.openEditDetails(page.bookId)
                    }
                    MenuItem {
                        text: qsTr("Choose a cover image…")
                        iconName: "image"
                        onTriggered: { page.pickingCover = true; App.pickImage() }
                    }
                    MenuItem {
                        text: qsTr("Use the original cover")
                        iconName: "restart"
                        enabled: book.hasCustomCover
                        onTriggered: Library.resetCover(page.bookId)
                    }
                    MenuItem {
                        text: qsTr("Remove from library…")
                        iconName: "delete"
                        destructive: true
                        onTriggered: Router.openSheet("confirm", {
                            title: qsTr("Remove “%1”?").arg(book.title),
                            message: qsTr("The book disappears from your library. Dogear never deletes your files; they stay where they are, and you can add the book back later."),
                            confirmText: qsTr("Remove from library"),
                            danger: true,
                            optionText: qsTr("Keep my listening history"),
                            optionChecked: true,
                            action: function (keepHistory) {
                                Library.removeBook(page.bookId, !keepHistory)
                                Router.back()
                            }
                        })
                    }
                }
            }
        }

        Flickable {
            id: flick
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

                // ---- identity and primary action ----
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
                            author: book.authors
                            dogEar: page.inProgress
                            radius: Theme.radiusSmall
                        }
                        ColumnLayout {
                            visible: !page.wide
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: Theme.spaceS
                            Loader {
                                Layout.fillWidth: true
                                active: !page.wide
                                sourceComponent: identityBlock
                            }
                        }
                    }
                    Button {
                        Layout.fillWidth: true
                        kind: "filled"
                        enabled: book.available && !book.offline
                        iconName: page.isCurrent && Player.playing ? "pause" : "play"
                        filledIcon: true
                        text: page.primaryText()
                        onClicked: page.primaryAction()
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        LinearProgress {
                            visible: page.inProgress
                            Layout.fillWidth: true
                            value: book.progress
                        }
                        RowLayout {
                            spacing: Theme.spaceS
                            Icon {
                                visible: page.finished || !book.available || book.offline
                                name: book.offline ? "offline" : (book.available ? "check-circle" : "warning")
                                size: Theme.iconSmall
                                color: book.offline ? Theme.textMuted : (book.available ? Theme.success : Theme.warning)
                            }
                            UiText {
                                Layout.fillWidth: true
                                text: page.statusText()
                                role: "bodySmall"
                                muted: true
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        Button {
                            kind: "outlined"
                            iconName: page.finished ? "restart" : "check"
                            text: page.finished ? qsTr("Mark as unfinished") : qsTr("Mark as finished")
                            onClicked: page.finished ? Library.markUnfinished(page.bookId) : Library.markFinished(page.bookId)
                        }
                        Button {
                            visible: page.inProgress
                            kind: "outlined"
                            iconName: "restart"
                            text: qsTr("Start over")
                            onClicked: Library.restart(page.bookId)
                        }
                    }
                }

                // ---- everything else ----
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spaceXl

                    Loader {
                        Layout.fillWidth: true
                        active: page.wide
                        visible: active
                        sourceComponent: identityBlock
                    }

                    // Description
                    ColumnLayout {
                        visible: book.description !== ""
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        UiText {
                            Layout.fillWidth: true
                            Layout.maximumWidth: Theme.sp(640)
                            text: book.description
                            wrapMode: Text.Wrap
                            maximumLineCount: page.fullDescription ? 1000 : 4
                            elide: Text.ElideRight
                        }
                    }

                    // Next in series
                    Card {
                        visible: book.nextInSeries.available === true
                        Layout.fillWidth: true
                        Layout.maximumWidth: 560
                        onClicked: Router.openBook(book.nextInSeries.bookId)
                        contentItem: RowLayout {
                            spacing: Theme.spaceL
                            Cover {
                                Layout.preferredWidth: 56
                                Layout.preferredHeight: 56
                                source: book.nextInSeries.coverUrl || ""
                                title: book.nextInSeries.title || ""
                                matte: Theme.surface
                                decorative: true
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                UiText {
                                    text: qsTr("Next in %1").arg(book.seriesName)
                                    role: "caption"
                                    color: Theme.accent
                                }
                                UiText {
                                    Layout.fillWidth: true
                                    text: book.nextInSeries.title || ""
                                    role: "bodyStrong"
                                    wrapMode: Text.Wrap
                                }
                            }
                            Icon { name: "chevron-right"; color: Theme.textMuted }
                        }
                    }

                    // Chapters
                    ColumnLayout {
                        visible: book.chapters.count > 0
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Chapters")
                            actionText: book.chapters.count > 6 ? (page.allChapters ? qsTr("Show fewer") : qsTr("All %1").arg(book.chapters.count)) : ""
                            onActionClicked: page.allChapters = !page.allChapters
                        }
                        Repeater {
                            model: book.chapters
                            delegate: ListRow {
                                required property int index
                                required property string title
                                required property real durationMs
                                required property bool isCurrent
                                required property bool isPlayed
                                visible: page.allChapters || index < 6
                                Layout.fillWidth: true
                                leadingText: String(index + 1)
                                text: title
                                valueText: isPlayed ? qsTr("Played") : Format.clock(durationMs)
                                highlighted: isCurrent
                                enabled: book.available
                                onClicked: {
                                    if (!page.isCurrent)
                                        Player.playBook(page.bookId)
                                    Player.goToChapter(index)
                                }
                            }
                        }
                    }

                    // Bookmarks
                    ColumnLayout {
                        visible: book.bookmarks.count > 0
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Bookmarks")
                        }
                        Repeater {
                            model: book.bookmarks
                            delegate: ListRow {
                                required property int bookmarkId
                                required property real positionMs
                                required property string note
                                required property string chapterTitle
                                required property bool isAutomatic
                                Layout.fillWidth: true
                                iconName: isAutomatic ? "sleep" : "bookmark"
                                text: note !== "" ? note : (isAutomatic ? qsTr("Where the sleep timer stopped") : chapterTitle)
                                subtitle: Format.clock(positionMs) + "  " + chapterTitle
                                enabled: book.available
                                onClicked: {
                                    if (!page.isCurrent)
                                        Player.playBook(page.bookId)
                                    Player.goToBookmark(bookmarkId)
                                }
                            }
                        }
                    }

                    // Details, with where each one came from.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        SectionHeader {
                            Layout.fillWidth: true
                            title: qsTr("Details")
                        }
                        Repeater {
                            model: [
                                { label: qsTr("Length"), value: Format.shortDuration(book.durationMs), source: "" },
                                { label: qsTr("Format"), value: book.formatText, source: "" },
                                { label: qsTr("Size"), value: book.sizeBytes > 0 ? page.sizeText(book.sizeBytes) : "", source: "" },
                                { label: qsTr("Read by"), value: book.narrators, source: book.fieldSources.narrators || "" },
                                { label: qsTr("Language"), value: book.language, source: "" },
                                { label: qsTr("Published"), value: book.year > 0 ? String(book.year) : "", source: "" },
                                { label: qsTr("Genres"), value: book.genres.join(", "), source: "" },
                                { label: qsTr("Title and author"), value: qsTr("As shown above"), source: book.fieldSources.title || "" },
                                { label: qsTr("Cover"), value: "", source: book.fieldSources.cover || "" },
                                { label: qsTr("Description"), value: "", source: book.fieldSources.description || "" }
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                visible: modelData.value !== "" || modelData.source !== ""
                                Layout.fillWidth: true
                                spacing: Theme.spaceL
                                UiText {
                                    Layout.preferredWidth: Theme.sp(132)
                                    Layout.alignment: Qt.AlignTop
                                    text: modelData.label
                                    role: "bodySmall"
                                    muted: true
                                    wrapMode: Text.Wrap
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    UiText {
                                        Layout.fillWidth: true
                                        visible: modelData.value !== ""
                                        text: modelData.value
                                        role: "bodySmall"
                                        wrapMode: Text.Wrap
                                    }
                                    UiText {
                                        Layout.fillWidth: true
                                        visible: modelData.source !== ""
                                        text: modelData.source
                                        role: "caption"
                                        muted: true
                                        font.italic: true
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceL
                            UiText {
                                Layout.preferredWidth: Theme.sp(132)
                                Layout.alignment: Qt.AlignTop
                                text: qsTr("Location")
                                role: "bodySmall"
                                muted: true
                            }
                            TextEdit {
                                Layout.fillWidth: true
                                text: book.locationText
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.WrapAnywhere
                                font: Theme.fonts.bodySmall
                                color: Theme.text
                                selectionColor: Theme.accentSoft
                                selectedTextColor: Theme.textOnAccentSoft
                                Accessible.name: qsTr("Location: %1").arg(text)
                            }
                        }
                        Button {
                            visible: book.canShowInFileManager
                            Layout.leftMargin: Theme.sp(132) + Theme.spaceL - Theme.spaceM
                            kind: "text"
                            iconName: "folder"
                            text: qsTr("Show in file manager")
                            onClicked: App.showInFileManager(page.locationUrl(book.locationText))
                        }
                    }

                    // Links
                    ColumnLayout {
                        visible: book.links.count > 0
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
        id: identityBlock
        ColumnLayout {
            spacing: Theme.spaceS
            UiText {
                Layout.fillWidth: true
                text: book.title
                role: page.wide ? "display" : "title"
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
            UiText {
                Layout.fillWidth: true
                visible: book.subtitle !== ""
                text: book.subtitle
                role: page.wide ? "title" : "body"
                muted: true
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spaceXs
                Repeater {
                    model: book.authorsModel
                    delegate: T.AbstractButton {
                        id: personLink
                        required property int personId
                        required property string name
                        text: name
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        implicitHeight: Math.max(Theme.touchTarget * 0.75, nameText.implicitHeight)
                        implicitWidth: nameText.implicitWidth
                        onClicked: Router.openPerson(personId, name)
                        Accessible.role: Accessible.Link
                        contentItem: UiText {
                            id: nameText
                            text: personLink.text
                            role: "bodyStrong"
                            color: Theme.accent
                            font.underline: personLink.hovered
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: FocusRing { shown: personLink.visualFocus; radius: Theme.radiusSmall }
                    }
                }
            }
            UiText {
                Layout.fillWidth: true
                visible: book.narrators !== ""
                text: qsTr("Read by %1").arg(book.narrators)
                role: "bodySmall"
                muted: true
                wrapMode: Text.Wrap
            }
            T.AbstractButton {
                id: seriesLink
                visible: book.seriesName !== ""
                text: qsTr("Book %1 of %2").arg(book.seriesSequence).arg(book.seriesName)
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                implicitHeight: Math.max(Theme.touchTarget * 0.75, seriesText.implicitHeight)
                implicitWidth: seriesText.implicitWidth
                onClicked: Router.openSeries(book.seriesId, book.seriesName)
                Accessible.role: Accessible.Link
                contentItem: Row {
                    spacing: Theme.spaceXs
                    Icon { name: "series"; size: 18; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                    UiText {
                        id: seriesText
                        anchors.verticalCenter: parent.verticalCenter
                        text: seriesLink.text
                        role: "bodySmall"
                        color: Theme.accent
                        font.underline: seriesLink.hovered
                    }
                }
                background: FocusRing { shown: seriesLink.visualFocus; radius: Theme.radiusSmall }
            }
        }
    }
}
