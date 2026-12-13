// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// A small set of mutually exclusive options.
// options: [{ value, label, icon? }]; label may be empty for icon-only.
Rectangle {
    id: root

    property var options: []
    property var currentValue
    property string accessibleName: ""

    signal activated(var value)

    implicitHeight: Theme.touchTarget
    implicitWidth: row.implicitWidth + 8
    radius: height / 2
    color: Theme.surfaceAlt
    border.width: Theme.highContrast ? 1 : 0
    border.color: Theme.outlineStrong
    Accessible.role: Accessible.PageTabList
    Accessible.name: accessibleName

    Row {
        id: row
        anchors.fill: parent
        anchors.margins: 4
        Repeater {
            model: root.options
            delegate: T.AbstractButton {
                id: segment
                required property var modelData
                readonly property bool current: root.currentValue === modelData.value
                width: Math.max(implicitWidth, row.width / Math.max(1, root.options.length))
                height: row.height
                implicitWidth: label.implicitWidth + (glyph.visible ? glyph.width + 6 : 0) + 2 * Theme.spaceL
                text: modelData.label || ""
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                checkable: false
                onClicked: root.activated(modelData.value)
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData.accessibleName || text
                Accessible.selected: current

                background: Rectangle {
                    radius: height / 2
                    color: segment.current ? Theme.surface : "transparent"
                    border.width: segment.current && Theme.highContrast ? 2 : 0
                    border.color: Theme.text
                    StateLayer {
                        radius: parent.radius
                        hovered: segment.hovered && !segment.current
                        pressed: segment.down
                    }
                    FocusRing {
                        radius: parent.radius + 3
                        shown: segment.visualFocus
                    }
                }
                contentItem: Item {
                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Icon {
                            id: glyph
                            visible: (segment.modelData.icon || "") !== ""
                            name: segment.modelData.icon || ""
                            size: Theme.iconSmall
                            color: segment.current ? Theme.text : Theme.textMuted
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        UiText {
                            id: label
                            visible: text !== ""
                            text: segment.text
                            role: "label"
                            color: segment.current ? Theme.text : Theme.textMuted
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }
    }
}
