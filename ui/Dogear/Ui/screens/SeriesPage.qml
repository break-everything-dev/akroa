// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// A series in order: what you have finished, the next book to play, and
// gaps — with a link when a free source has the missing book (LR-SER-2).
FocusScope {
    id: page

    required property int seriesId
    property string name: ""

    readonly property string displayName: series.name !== "" ? series.name : name

    SeriesDetails {
        id: series
        seriesId: page.seriesId
    }

    // First book that is not finished: the one to play next.
    function nextIndex() {
        for (let i = 0; i < rows.count; ++i) {
            const r = rows.itemAt(i)
            if (r && r.readingStatus !== ReadingStatus.Finished)
                return i
        }
        return -1
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: flick.contentY > 100 ? page.displayName : ""
            onBackClicked: Router.back()
        }
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: column.implicitHeight + Theme.spaceHuge
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: column
                width: Math.min(flick.width, 860) - 2 * Adaptive.pageMargin
                x: (flick.width - width) / 2
                spacing: Theme.spaceM

                UiText {
                    Layout.fillWidth: true
                    text: page.displayName
                    role: Adaptive.compact ? "headline" : "display"
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                }
                UiText {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: series.description
                    muted: true
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: Theme.spaceM
                    spacing: Theme.spaceM
                    LinearProgress {
                        Layout.preferredWidth: 160
                        value: series.totalCount > 0 ? series.finishedCount / series.totalCount : 0
                    }
                    UiText {
                        Layout.fillWidth: true
                        text: qsTr("%1 of %2 finished").arg(series.finishedCount).arg(series.totalCount)
                        role: "bodySmall"
                        muted: true
                    }
                }

                Repeater {
                    id: rows
                    model: series.books
                    delegate: Card {
                        id: entry
                        required property int index
                        required property int bookId
                        required property string title
                        required property string authors
                        required property url coverUrl
                        required property real seriesSequence
                        required property int readingStatus
                        required property real progress
                        required property real remainingMs
                        required property bool available
                        readonly property bool isNext: index === page.nextIndex()
                        Layout.fillWidth: true
                        padding: Theme.spaceM
                        color: isNext ? Theme.accentSoft : Theme.surface
                        onClicked: Router.openBook(bookId)
                        Accessible.name: qsTr("Book %1, %2, %3").arg(seriesSequence).arg(title).arg(statusText.text)
                        contentItem: RowLayout {
                            spacing: Theme.spaceL
                            UiText {
                                Layout.preferredWidth: Theme.sp(36)
                                text: String(entry.seriesSequence)
                                role: "headline"
                                color: entry.isNext ? Theme.textOnAccentSoft : Theme.textMuted
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Cover {
                                Layout.preferredWidth: 64
                                Layout.preferredHeight: 64
                                source: entry.coverUrl
                                title: entry.title
                                dogEar: entry.readingStatus === ReadingStatus.InProgress
                                matte: entry.isNext ? Theme.accentSoft : Theme.surface
                                decorative: true
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                UiText {
                                    visible: entry.isNext
                                    text: qsTr("Up next")
                                    role: "caption"
                                    color: Theme.textOnAccentSoft
                                }
                                UiText {
                                    Layout.fillWidth: true
                                    text: entry.title
                                    role: "bodyStrong"
                                    color: entry.isNext ? Theme.textOnAccentSoft : Theme.text
                                    wrapMode: Text.Wrap
                                }
                                RowLayout {
                                    spacing: Theme.spaceXs
                                    Icon {
                                        visible: entry.readingStatus === ReadingStatus.Finished || !entry.available
                                        name: entry.available ? "check-circle" : "warning"
                                        size: 16
                                        color: entry.available ? Theme.success : Theme.warning
                                    }
                                    UiText {
                                        id: statusText
                                        text: !entry.available ? qsTr("Files missing")
                                              : entry.readingStatus === ReadingStatus.Finished ? qsTr("Finished")
                                              : entry.readingStatus === ReadingStatus.InProgress ? Format.left(entry.remainingMs)
                                              : qsTr("Not started")
                                        role: "bodySmall"
                                        color: entry.isNext ? Theme.textOnAccentSoft : Theme.textMuted
                                    }
                                }
                            }
                            IconButton {
                                visible: entry.available && entry.readingStatus !== ReadingStatus.Finished
                                kind: entry.isNext ? "filled" : "tonal"
                                iconName: "play"
                                filledIcon: true
                                text: qsTr("Play %1").arg(entry.title)
                                onClicked: Player.playBook(entry.bookId)
                            }
                        }
                    }
                }

                // Gaps: books of the series that are not in the library.
                Repeater {
                    model: series.gaps
                    delegate: Card {
                        id: gap
                        required property var modelData
                        Layout.fillWidth: true
                        padding: Theme.spaceM
                        color: Theme.bg
                        onClicked: gap.modelData.bookKey !== "" ? Router.openCatalogBook(gap.modelData.providerId, gap.modelData.bookKey)
                                                                : Router.navigate("discover")
                        contentItem: RowLayout {
                            spacing: Theme.spaceL
                            UiText {
                                Layout.preferredWidth: Theme.sp(36)
                                text: String(gap.modelData.sequence)
                                role: "headline"
                                color: Theme.textMuted
                                horizontalAlignment: Text.AlignHCenter
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                UiText {
                                    Layout.fillWidth: true
                                    text: gap.modelData.title || qsTr("Book %1").arg(gap.modelData.sequence)
                                    role: "bodyStrong"
                                    wrapMode: Text.Wrap
                                }
                                UiText {
                                    Layout.fillWidth: true
                                    text: gap.modelData.bookKey !== "" ? qsTr("Not in your library. Free on LibriVox.")
                                                                       : qsTr("Not in your library.")
                                    role: "bodySmall"
                                    muted: true
                                    wrapMode: Text.Wrap
                                }
                            }
                            Icon { name: "chevron-right"; color: Theme.textMuted }
                        }
                    }
                }
            }
        }
    }
}
