// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

// Side navigation: a rail (icons over labels) in medium windows, a sidebar
// with the wordmark in expanded ones.
Rectangle {
    id: root

    required property var destinations
    property string currentKey
    property bool sidebar: false

    signal activated(string key)

    implicitWidth: sidebar ? Theme.sidebarWidth : Theme.railWidth
    color: Theme.bg
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Main sections")

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.outline
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: Theme.spaceL
        anchors.leftMargin: root.sidebar ? Theme.spaceM : 0
        anchors.rightMargin: root.sidebar ? Theme.spaceM + 1 : 1
        spacing: root.sidebar ? 2 : Theme.spaceS

        Row {
            Layout.alignment: root.sidebar ? Qt.AlignLeft : Qt.AlignHCenter
            Layout.leftMargin: root.sidebar ? Theme.spaceM : 0
            Layout.bottomMargin: Theme.spaceXl
            spacing: Theme.spaceM
            Logo {
                anchors.verticalCenter: parent.verticalCenter
                size: 30
            }
            UiText {
                visible: root.sidebar
                anchors.verticalCenter: parent.verticalCenter
                text: "Dogear"
                role: "title"
                Accessible.ignored: true
            }
        }

        Repeater {
            model: root.destinations
            delegate: T.AbstractButton {
                id: item
                required property var modelData
                readonly property bool current: root.currentKey === modelData.key
                Layout.fillWidth: true
                implicitHeight: root.sidebar ? Math.max(Theme.touchTarget + 4, label.implicitHeight + Theme.spaceL)
                                             : column.implicitHeight + Theme.spaceS
                text: modelData.label
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                onClicked: root.activated(modelData.key)
                Accessible.role: Accessible.PageTab
                Accessible.name: text
                Accessible.selected: current

                background: Rectangle {
                    visible: root.sidebar
                    radius: height / 2
                    color: item.current ? Theme.accentSoft : (item.hovered ? Theme.hover : "transparent")
                    FocusRing {
                        radius: parent.radius + 3
                        shown: item.visualFocus && root.sidebar
                    }
                }
                contentItem: Item {
                    // Sidebar: icon and label in a row.
                    Row {
                        visible: root.sidebar
                        anchors.verticalCenter: parent.verticalCenter
                        x: Theme.spaceL
                        spacing: Theme.spaceM
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: item.modelData.icon
                            filled: item.current
                            color: item.current ? Theme.textOnAccentSoft : Theme.textMuted
                        }
                        UiText {
                            id: label
                            anchors.verticalCenter: parent.verticalCenter
                            text: item.text
                            role: item.current ? "bodyStrong" : "body"
                            color: item.current ? Theme.textOnAccentSoft : Theme.text
                        }
                    }
                    // Rail: icon pill over a small label.
                    Column {
                        id: column
                        visible: !root.sidebar
                        anchors.centerIn: parent
                        spacing: 4
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 56
                            height: 32
                            radius: 16
                            color: item.current ? Theme.accentSoft : (item.hovered ? Theme.hover : "transparent")
                            Icon {
                                anchors.centerIn: parent
                                name: item.modelData.icon
                                filled: item.current
                                color: item.current ? Theme.textOnAccentSoft : Theme.textMuted
                            }
                            FocusRing {
                                radius: parent.radius + 3
                                shown: item.visualFocus
                            }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(implicitWidth, root.width - 8)
                            text: item.text
                            font: Theme.navLabel
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 10
                            color: item.current ? Theme.text : Theme.textMuted
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }
                }
            }
        }
        Item { Layout.fillHeight: true }
    }
}
