// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Discover: free public-domain audiobooks from LibriVox. Search (LibriVox
// matches title beginnings and author surnames), or browse newest, popular
// and by genre. Nothing is downloaded to look around (OB-22).
FocusScope {
    id: page

    property string browseKind: "newest"
    property string genre: ""
    property string language: ""        // "" = the device's languages, "*" = all
    readonly property var languages: [
        { value: "", label: qsTr("Your languages") }, { value: "*", label: qsTr("All languages") },
        { value: "English", label: "English" }, { value: "Français", label: "Français" },
        { value: "Deutsch", label: "Deutsch" }, { value: "Español", label: "Español" },
        { value: "Italiano", label: "Italiano" }, { value: "Русский", label: "Русский" }
    ]
    readonly property string languageLabel: (languages.find(l => l.value === language) || languages[0]).label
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
        language: page.language
    }
    CatalogBrowse {
        id: browse
        providerId: "librivox"
        kind: page.genre !== "" ? "genre" : page.browseKind
        value: page.genre
        language: page.language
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
                text: qsTr("Free public-domain audiobooks from LibriVox, read by volunteers. Covers, audio and downloads come from the Internet Archive (archive.org). Look around and listen before you download anything.")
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

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Akroa is independent and not affiliated with LibriVox or the Internet Archive.")
                    role: "caption"
                    muted: true
                    wrapMode: Text.Wrap
                }
                Button {
                    kind: "text"
                    text: qsTr("What is sent")
                    onClicked: Router.push(Qt.resolvedUrl("NetworkUsePage.qml"), {})
                }
            }

            // Language, then browse choices.
            Flow {
                visible: Catalog.online
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceS
                spacing: Theme.spaceS
                Chip {
                    id: languageChip
                    iconName: "language"
                    checkable: false
                    checked: page.language !== ""
                    text: page.languageLabel
                    Accessible.name: qsTr("Language: %1").arg(page.languageLabel)
                    onClicked: languageMenu.open()
                    Menu {
                        id: languageMenu
                        y: languageChip.height
                        Repeater {
                            model: page.languages
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.label
                                checkable: true
                                checked: page.language === modelData.value
                                onTriggered: page.language = modelData.value
                            }
                        }
                    }
                }
                Chip {
                    visible: !page.searching
                    text: qsTr("Newest")
                    checkable: false
                    checked: page.genre === "" && page.browseKind === "newest"
                    onClicked: { page.genre = ""; page.browseKind = "newest" }
                }
                Chip {
                    visible: !page.searching
                    text: qsTr("Popular")
                    checkable: false
                    checked: page.genre === "" && page.browseKind === "popular"
                    onClicked: { page.genre = ""; page.browseKind = "popular" }
                }
                Repeater {
                    model: genres
                    delegate: Chip {
                        required property string name
                        visible: !page.searching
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
