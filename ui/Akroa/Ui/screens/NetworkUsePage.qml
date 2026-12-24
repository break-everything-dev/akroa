// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// What Akroa sends over the network, to whom and when. The README has the
// same list ("Network use and privacy"): change both together, and with them
// NetworkPolicy::servedHosts() (ADR-030).
FocusScope {
    id: page

    readonly property var services: [
        {
            name: qsTr("LibriVox"), host: "librivox.org",
            purpose: qsTr("The catalogue of free audiobooks."),
            when: qsTr("When you open Discover, search or browse there, open one of its books, or press “Look for free books on LibriVox” on an author’s page. With “Include free books from LibriVox” switched on, also each time Akroa starts."),
            sent: qsTr("What you search for: a title, a genre, an author’s name or a book’s number. For suggestions, up to three authors or genres you listen to."),
            policy: "https://librivox.org/pages/about-librivox/", policyLabel: qsTr("About LibriVox")
        },
        {
            name: qsTr("Internet Archive"), host: "archive.org",
            purpose: qsTr("Stores LibriVox’s recordings: the audio you stream or download, and the covers."),
            when: qsTr("When covers from the catalogue are on screen, when you play a book without downloading it, and while a book downloads."),
            sent: qsTr("The address of the cover, recording or archive."),
            policy: "https://archive.org/about/terms", policyLabel: qsTr("Internet Archive terms and privacy")
        },
        {
            name: qsTr("Wikidata"), host: "wikidata.org",
            purpose: qsTr("Links about an author, such as Wikipedia pages."),
            when: qsTr("Only while “Find author links on Wikidata” is switched on, when you open a LibriVox book or one of its authors."),
            sent: qsTr("The author’s LibriVox number."),
            policy: "https://meta.wikimedia.org/wiki/Privacy_policy", policyLabel: qsTr("Wikimedia privacy policy")
        }
    ]

    component Fact: ColumnLayout {
        id: fact
        property string label
        property string value
        Layout.fillWidth: true
        spacing: 0
        UiText {
            Layout.fillWidth: true
            text: fact.label
            role: "caption"
            muted: true
        }
        UiText {
            Layout.fillWidth: true
            text: fact.value
            role: "bodySmall"
            wrapMode: Text.Wrap
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: qsTr("Network use")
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
                width: Math.min(flick.width - 2 * Adaptive.pageMargin, 760)
                x: (flick.width - width) / 2
                spacing: Theme.spaceL

                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Playing your own books needs no network. Akroa has no account, no analytics, no crash reports and no update check, and sends nothing to its makers. It contacts only the services below, over encrypted connections.")
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: page.services
                    delegate: Card {
                        id: service
                        required property var modelData
                        Layout.fillWidth: true
                        interactive: false
                        contentItem: ColumnLayout {
                            spacing: Theme.spaceS
                            UiText {
                                Layout.fillWidth: true
                                text: qsTr("%1 (%2)").arg(service.modelData.name).arg(service.modelData.host)
                                role: "titleSmall"
                                wrapMode: Text.Wrap
                                Accessible.role: Accessible.Heading
                            }
                            UiText {
                                Layout.fillWidth: true
                                text: service.modelData.purpose
                                wrapMode: Text.Wrap
                            }
                            Fact { label: qsTr("When"); value: service.modelData.when }
                            Fact { label: qsTr("What is sent"); value: service.modelData.sent }
                            Button {
                                kind: "text"
                                iconName: "external"
                                text: service.modelData.policyLabel
                                onClicked: App.openExternal(service.modelData.policy)
                            }
                        }
                    }
                }

                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Like any website, each service also sees your internet address, and that the request comes from Akroa and which version. Links marked with an arrow open in your browser, outside Akroa.")
                    wrapMode: Text.Wrap
                }
                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Offline mode in Settings › Privacy stops all of it: streaming, downloads, covers and searches.")
                    wrapMode: Text.Wrap
                }
                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Akroa is an independent project. It is not affiliated with, endorsed by or sponsored by LibriVox, the Internet Archive, Wikidata, the Wikimedia Foundation or any site it links to. Their names belong to their owners and are used here only to say where things come from.")
                    muted: true
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
