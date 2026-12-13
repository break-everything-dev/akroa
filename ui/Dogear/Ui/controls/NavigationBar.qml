// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Bottom navigation for compact windows.
// destinations: [{ key, label, icon }]
Rectangle {
    id: root

    required property var destinations
    property string currentKey

    signal activated(string key)

    implicitHeight: Math.max(Theme.navBarHeight, 32 + 4 + Theme.navLabel.pixelSize * 1.4 + Theme.spaceL) + App.insetBottom
    color: Theme.surface
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Main sections")

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.outline
    }

    RowLayout {
        anchors.fill: parent
        anchors.bottomMargin: App.insetBottom
        spacing: 0
        Repeater {
            model: root.destinations
            delegate: T.AbstractButton {
                id: item
                required property var modelData
                readonly property bool current: root.currentKey === modelData.key
                Layout.fillWidth: true
                Layout.fillHeight: true
                text: modelData.label
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                onClicked: root.activated(modelData.key)
                Accessible.role: Accessible.PageTab
                Accessible.name: text
                Accessible.selected: current

                contentItem: Item {
                    Column {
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
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(implicitWidth, item.width - 4)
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
                background: Item {
                    FocusRing {
                        anchors.margins: 4
                        radius: Theme.radiusMedium
                        shown: item.visualFocus
                    }
                }
            }
        }
    }
}
