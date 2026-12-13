// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Discover: free public-domain audiobooks from LibriVox. Search (LibriVox
// matches title beginnings and author surnames), or browse newest, popular
// and by genre. Nothing is downloaded to look around (OB-22).
FocusScope {
    id: page

    property string browseKind: "newest"
    property string genre: ""
    readonly property bool searching: search.text.trim() !== ""
    readonly property var activeModel: searching ? results : browse
    readonly property int columns: Math.max(2, Math.floor((column.width + Theme.spaceL) / (Adaptive.compact ? 124 : 172)))
    readonly property real cell: Math.floor((column.width - (columns - 1) * Theme.spaceL) / columns)

    function providerHint() {
        for (let i = 0; i < hints.count; ++i) {
            const item = hints.itemAt(i)
            if (item && item.providerId === "librivox")
                return item.searchHint
        }
        return ""
    }

    CatalogSearch {
        id: results
        providerId: "librivox"
        query: search.text
    }
    CatalogBrowse {
        id: browse
        providerId: "librivox"
        kind: page.genre !== "" ? "genre" : page.browseKind
        value: page.genre
    }
    CatalogGenres {
        id: genres
        providerId: "librivox"
    }
    // Reads the provider's search hint through its roles.
    Repeater {
        id: hints
        model: Catalog.providers
        delegate: Item {
            required property string providerId
            required property string searchHint
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceHuge
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        T.ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: column
            width: Math.min(flick.width, Adaptive.contentMaxWidth) - 2 * Adaptive.pageMargin
            x: (flick.width - width) / 2
            spacing: Theme.spaceM

            UiText {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceL
                text: qsTr("Discover")
                role: "headline"
                Accessible.role: Accessible.Heading
            }
            UiText {
                Layout.fillWidth: true
                text: qsTr("Free public-domain audiobooks from LibriVox, read by volunteers. Look around and listen before you download anything.")
                muted: true
                wrapMode: Text.Wrap
            }
            SearchField {
                id: search
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceS
                placeholderText: qsTr("Title or author’s surname")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                Icon { name: "info"; size: 18; color: Theme.textMuted; Layout.alignment: Qt.AlignTop }
                UiText {
                    Layout.fillWidth: true
                    text: page.providerHint()
                    role: "bodySmall"
                    muted: true
                    wrapMode: Text.Wrap
                }
            }

            // Browse choices.
            Flow {
                visible: !page.searching && Catalog.online
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceS
                spacing: Theme.spaceS
                Chip {
                    text: qsTr("Newest")
                    checkable: false
                    checked: page.genre === "" && page.browseKind === "newest"
                    onClicked: { page.genre = ""; page.browseKind = "newest" }
                }
                Chip {
                    text: qsTr("Popular")
                    checkable: false
                    checked: page.genre === "" && page.browseKind === "popular"
                    onClicked: { page.genre = ""; page.browseKind = "popular" }
                }
                Repeater {
                    model: genres
                    delegate: Chip {
                        required property string name
                        text: name
                        checkable: false
                        checked: page.genre === name
                        onClicked: page.genre = name
                    }
                }
            }

            SectionHeader {
                visible: page.activeModel.count > 0
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceS
                title: page.searching ? qsTr("Results") : (page.genre !== "" ? page.genre : (page.browseKind === "newest" ? qsTr("New on LibriVox") : qsTr("Popular on LibriVox")))
            }

            // Results grid.
            Grid {
                Layout.fillWidth: true
                columns: page.columns
                columnSpacing: Theme.spaceL
                rowSpacing: Theme.spaceM
                Repeater {
                    model: page.activeModel
                    delegate: Item {
                        id: cellItem
                        required property string providerId
                        required property string bookKey
                        required property string title
                        required property string authors
                        required property url coverUrl
                        required property real durationMs
                        required property bool inLibrary
                        required property int downloadState
                        required property real downloadProgress
                        width: page.cell
                        height: page.cell + Theme.tileTextHeight + Theme.fonts.bodySmall.pixelSize * 1.4
                        CatalogTile {
                            coverSize: page.cell
                            providerId: cellItem.providerId
                            bookKey: cellItem.bookKey
                            title: cellItem.title
                            authors: cellItem.authors
                            coverUrl: cellItem.coverUrl
                            durationMs: cellItem.durationMs
                            inLibrary: cellItem.inLibrary
                            downloadState: cellItem.downloadState
                            downloadProgress: cellItem.downloadProgress
                        }
                    }
                }
            }

            // Loading, empty and offline states.
            Grid {
                visible: page.activeModel.status === LoadStatus.Loading
                Layout.fillWidth: true
                columns: page.columns
                spacing: Theme.spaceL
                Repeater {
                    model: page.columns * 2
                    delegate: Skeleton {
                        width: page.cell
                        height: width
                        radius: Theme.radiusCover
                    }
                }
            }
            EmptyState {
                visible: page.searching && results.status === LoadStatus.Empty
                Layout.fillWidth: true
                iconName: "search"
                title: qsTr("Nothing on LibriVox starts with “%1”").arg(search.text.trim())
                message: qsTr("Try the first word of the title, or just the author’s surname, such as “Austen”.")
            }
            EmptyState {
                visible: !Catalog.online || page.activeModel.status === LoadStatus.Error
                Layout.fillWidth: true
                iconName: "offline"
                title: qsTr("You are offline")
                message: page.activeModel.errorText !== "" ? page.activeModel.errorText
                                                           : qsTr("Connect to the internet to look for free audiobooks. Your own books still play.")
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    kind: "tonal"
                    text: qsTr("Try again")
                    onClicked: page.activeModel.refresh()
                }
            }
        }
    }
}
