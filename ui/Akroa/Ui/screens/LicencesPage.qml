// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// What this build contains and under which terms (ADR-033). The list comes
// from packaging/licences/components.json.
FocusScope {
    id: page

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: qsTr("Licences")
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
                    text: qsTr("Akroa is free software under the MIT licence. It is built with the work of others, listed here with their licences. Thank you to all of them.")
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: App.licences()
                    delegate: Card {
                        id: component
                        required property var modelData
                        Layout.fillWidth: true
                        interactive: false
                        contentItem: ColumnLayout {
                            spacing: Theme.spaceXs
                            UiText {
                                Layout.fillWidth: true
                                text: component.modelData.name
                                role: "titleSmall"
                                wrapMode: Text.Wrap
                                Accessible.role: Accessible.Heading
                            }
                            UiText {
                                Layout.fillWidth: true
                                text: component.modelData.licence
                                role: "caption"
                                muted: true
                                wrapMode: Text.Wrap
                            }
                            UiText {
                                Layout.fillWidth: true
                                text: component.modelData.about
                                wrapMode: Text.Wrap
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.spaceXs
                                Repeater {
                                    model: component.modelData.texts
                                    delegate: Button {
                                        required property var modelData
                                        kind: "text"
                                        text: modelData.title
                                        Accessible.name: qsTr("%1: %2").arg(component.modelData.name).arg(modelData.title)
                                        onClicked: Router.push(Qt.resolvedUrl("LicenceTextPage.qml"),
                                                               { title: Accessible.name, fileName: modelData.file })
                                    }
                                }
                                Button {
                                    kind: "text"
                                    iconName: "external"
                                    text: qsTr("Website")
                                    Accessible.name: qsTr("%1: website").arg(component.modelData.name)
                                    onClicked: App.openExternal(component.modelData.url)
                                }
                            }                        }
                    }
                }
            }
        }
    }
}
