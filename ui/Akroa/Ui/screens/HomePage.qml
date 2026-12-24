// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Home: Continue listening first (one tap resumes), then up next in a
// series, recently added and suggestions. An empty library leads into
// adding books.
FocusScope {
    id: page

    Setting { id: suggestions; key: "series/suggestionsOnHome" }
    Setting { id: libriVoxSuggestions; key: "series/suggestionsFromLibriVox" }

    readonly property int continueCount: Library.continueListening.count
    readonly property int continueColumns: Adaptive.compact ? 1 : (width > 1100 ? 3 : 2)
    readonly property int continueLimit: Adaptive.compact ? 4 : 1 + 2 * continueColumns

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: content.implicitHeight + Theme.spaceHuge
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            width: Math.min(flick.width, Adaptive.contentMaxWidth)
            x: (flick.width - width) / 2
            spacing: Theme.spaceXl

            // Header
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceL
                Layout.leftMargin: Adaptive.pageMargin
                Layout.rightMargin: Adaptive.pageMargin - Theme.spaceS
                spacing: Theme.spaceM
                Logo {
                    visible: Adaptive.compact
                    size: 28
                }
                UiText {
                    Layout.fillWidth: true
                    text: Adaptive.compact ? "Akroa" : qsTr("Home")
                    role: "headline"
                    Accessible.role: Accessible.Heading
                    Accessible.name: qsTr("Home")
                }
                Row {
                    visible: Library.scanning
                    spacing: Theme.spaceS
                    BusyIndicator {
                        anchors.verticalCenter: parent.verticalCenter
                        size: Theme.iconSmall
                        color: Theme.textMuted
                    }
                    UiText {
                        visible: !Adaptive.compact
                        anchors.verticalCenter: parent.verticalCenter
                        text: Library.scanStatusText
                        role: "bodySmall"
                        muted: true
                    }
                }
                IconButton {
                    visible: !Library.isEmpty
                    iconName: "search"
                    text: qsTr("Search your library")
                    shortcutHint: "Ctrl+F"
                    onClicked: Router.focusSearch()
                }
            }

            ScanFailureBanner {
                Layout.fillWidth: true
                Layout.leftMargin: Adaptive.pageMargin
                Layout.rightMargin: Adaptive.pageMargin
            }

            // Missing books: one quiet, non-modal banner (OB-10).
            Card {
                visible: Library.missingPromptPending && Library.missingBooks.count > 0
                Layout.fillWidth: true
                Layout.leftMargin: Adaptive.pageMargin
                Layout.rightMargin: Adaptive.pageMargin
                interactive: false
                color: Theme.surfaceAlt
                contentItem: RowLayout {
                    spacing: Theme.spaceM
                    Icon {
                        Layout.alignment: Qt.AlignTop
                        name: "warning"
                        color: Theme.warning
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        UiText {
                            Layout.fillWidth: true
                            text: Format.plural(Library.missingBooks.count, qsTr("%1 book is no longer in your folders"), qsTr("%1 books are no longer in your folders"))
                            role: "bodyStrong"
                            wrapMode: Text.Wrap
                        }
                        UiText {
                            Layout.fillWidth: true
                            text: qsTr("Their listening history is kept until you decide.")
                            role: "bodySmall"
                            muted: true
                            wrapMode: Text.Wrap
                        }
                    }
                    Button {
                        kind: "tonal"
                        text: qsTr("Review")
                        onClicked: Router.openSheet("missing", {})
                    }
                    IconButton {
                        iconName: "close"
                        text: qsTr("Keep their history and dismiss")
                        onClicked: Library.resolveMissing([], true)
                    }
                }
            }

            // First run / empty library.
            EmptyState {
                visible: Library.isEmpty
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(implicitHeight, flick.height * 0.75)
                logo: true
                title: qsTr("Your audiobooks, and where you left\u00a0off")
                message: qsTr("Akroa plays audiobooks from your own folders and remembers your place in every one.")
                footnote: qsTr("Akroa only reads your files. It never changes them.")
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    kind: "filled"
                    iconName: "folder-add"
                    text: qsTr("Add my audiobooks")
                    onClicked: App.pickFolder("library")
                }
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    kind: "tonal"
                    iconName: "discover"
                    text: qsTr("Find a free audiobook")
                    onClicked: Router.navigate("discover")
                }
                Row {
                    Layout.alignment: Qt.AlignHCenter
                    visible: Library.scanning
                    spacing: Theme.spaceS
                    BusyIndicator { size: Theme.iconSmall; color: Theme.textMuted }
                    UiText { text: Library.scanStatusText; role: "bodySmall"; muted: true }
                }
            }

            // Continue listening.
            ColumnLayout {
                visible: page.continueCount > 0
                Layout.fillWidth: true
                Layout.leftMargin: Adaptive.pageMargin
                Layout.rightMargin: Adaptive.pageMargin
                spacing: Theme.spaceM
                SectionHeader {
                    Layout.fillWidth: true
                    title: qsTr("Continue listening")
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: page.continueColumns
                    columnSpacing: Theme.spaceM
                    rowSpacing: Theme.spaceM
                    Repeater {
                        model: Library.continueListening
                        delegate: ContinueCard {
                            required property int index
                            visible: index < page.continueLimit
                            featured: index === 0
                            Layout.columnSpan: featured ? page.continueColumns : 1
                            Layout.fillWidth: true
                            Layout.preferredWidth: featured ? page.continueColumns : 1
                            Layout.alignment: Qt.AlignTop
                        }
                    }
                }
            }

            Shelf {
                objectName: "upNextShelf"
                visible: suggestions.value === true && Recommendations.upNextInSeries.count > 0
                Layout.fillWidth: true
                title: qsTr("Up next in your series")
                model: Recommendations.upNextInSeries
                seriesCaptions: true
            }

            Shelf {
                visible: !Library.isEmpty
                Layout.fillWidth: true
                title: qsTr("Recently added")
                model: Library.recentlyAdded
                actionText: qsTr("All books")
                onActionClicked: Router.navigate("library")
            }

            // Unplayed books like the ones enjoyed. Only once there is
            // something to go by, or when the listener asked for LibriVox's.
            Shelf {
                objectName: "suggestionsShelf"
                visible: suggestions.value === true && Recommendations.forYou.count > 0
                         && (Recommendations.personalised || libriVoxSuggestions.value === true)
                Layout.fillWidth: true
                title: qsTr("Suggestions for you")
                model: Recommendations.forYou
                delegate: Component {
                    SuggestionTile {
                        coverSize: Adaptive.compact ? 124 : 148
                    }
                }
            }
        }
    }
}
