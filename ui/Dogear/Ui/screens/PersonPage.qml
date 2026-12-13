// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// An author or narrator: who they were, links from an identified record
// (ADR-022), their books in your library and free ones on LibriVox.
FocusScope {
    id: page

    required property int personId
    property string name: ""

    readonly property string displayName: person.name !== "" ? person.name : name

    PersonDetails {
        id: person
        personId: page.personId
    }
    CatalogBrowse {
        id: free
        providerId: "librivox"
        kind: "author"
        value: page.displayName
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
                width: Math.min(flick.width, Adaptive.contentMaxWidth)
                x: (flick.width - width) / 2
                spacing: Theme.spaceXl

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Adaptive.pageMargin
                    Layout.rightMargin: Adaptive.pageMargin
                    spacing: Theme.spaceL
                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: Adaptive.compact ? 72 : 96
                        implicitHeight: implicitWidth
                        radius: width / 2
                        color: Theme.accentSoft
                        UiText {
                            anchors.centerIn: parent
                            text: page.displayName.split(" ").filter(w => w.length > 0).map(w => w[0]).slice(-2).join("")
                            role: "headline"
                            color: Theme.textOnAccentSoft
                            Accessible.ignored: true
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceXs
                        UiText {
                            Layout.fillWidth: true
                            text: page.displayName
                            role: Adaptive.compact ? "headline" : "display"
                            wrapMode: Text.Wrap
                            Accessible.role: Accessible.Heading
                        }
                        UiText {
                            visible: person.birthYear > 0
                            text: person.deathYear > 0 ? qsTr("%1 – %2").arg(person.birthYear).arg(person.deathYear) : String(person.birthYear)
                            muted: true
                        }
                    }
                }
                UiText {
                    visible: text !== ""
                    Layout.fillWidth: true
                    Layout.maximumWidth: Theme.sp(680)
                    Layout.leftMargin: Adaptive.pageMargin
                    Layout.rightMargin: Adaptive.pageMargin
                    text: person.biography
                    wrapMode: Text.Wrap
                }
                Flow {
                    visible: person.links.count > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Adaptive.pageMargin
                    Layout.rightMargin: Adaptive.pageMargin
                    spacing: Theme.spaceS
                    Repeater {
                        model: person.links
                        delegate: Button {
                            required property string url
                            required property string label
                            kind: "outlined"
                            iconName: "external"
                            text: label
                            onClicked: App.openExternal(url)
                        }
                    }
                }
                Shelf {
                    visible: person.written.count > 0
                    Layout.fillWidth: true
                    title: qsTr("In your library")
                    model: person.written
                }
                Shelf {
                    visible: person.narrated.count > 0
                    Layout.fillWidth: true
                    title: qsTr("Read by %1").arg(page.displayName)
                    model: person.narrated
                }
                Shelf {
                    visible: free.count > 0
                    Layout.fillWidth: true
                    title: qsTr("Free on LibriVox")
                    model: free
                    delegate: Component {
                        CatalogTile {
                            coverSize: Adaptive.compact ? 124 : 148
                        }
                    }
                }
                EmptyState {
                    visible: person.written.count === 0 && person.narrated.count === 0 && free.count === 0
                    Layout.fillWidth: true
                    iconName: "person"
                    message: qsTr("No books by %1 yet.").arg(page.displayName)
                }
            }
        }
    }
}
